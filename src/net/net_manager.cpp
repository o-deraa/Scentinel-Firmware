#include "net_manager.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "esp_wifi.h"

#include <string.h>
#include <time.h>

#include "scentinel_profile.h"

#if __has_include("scentinel_secrets.h")
#include "scentinel_secrets.h"
#define SCENTINEL_HAVE_SECRETS 1
#else
#define SCENTINEL_HAVE_SECRETS 0
#endif

#ifndef SCENTINEL_WIFI_TX_POWER
#define SCENTINEL_WIFI_TX_POWER WIFI_POWER_8_5dBm
#endif
#ifndef SCENTINEL_WIFI_COUNTRY_CODE
#define SCENTINEL_WIFI_COUNTRY_CODE "ID"
#endif
#ifndef SCENTINEL_WIFI_RETRY_MS
#define SCENTINEL_WIFI_RETRY_MS 15000UL
#endif

namespace {

SampleBuffer g_buffer(SCENTINEL_NET_BUFFER_SAMPLES);
RetryPolicy g_retry{1000, 60000, 0};
NetStatus g_status;
uint32_t g_next_attempt_ms = 0;
uint32_t g_next_heartbeat_ms = 0;
bool g_started = false;
bool g_has_fresh_response = false;
ActuatorCommand g_last_cmd;

// Every POST to the funnel pays a full TLS handshake, measured at ~6 s on this
// board, and the proxy closes the connection so reuse is impossible. Sending
// several samples per request is the only way to get more than ~9 samples/min
// across that link. 3 samples = 3 x the 2 s sample interval = one round trip.
// Ceiling: whole queue is sent as a batch with no compression; upgrade path is
// a real batching task if the link ever needs more.
static constexpr uint8_t kBatchSamples = 3;
static char g_batch_json[kBatchSamples * kMaxTelemetryJson + 64];

const char* backend_base() {
#if SCENTINEL_HAVE_SECRETS
  return SCENTINEL_BACKEND_URL;
#else
  return SCENTINEL_NET_BACKEND_BASE_URL;
#endif
}

const char* device_key() {
#if SCENTINEL_HAVE_SECRETS
  return SCENTINEL_DEVICE_KEY;
#else
  return "";  // no key, no transmission; heartbeats may still work
#endif
}

const char* device_id() {
#if SCENTINEL_HAVE_SECRETS
  return SCENTINEL_DEVICE_ID;
#else
  return SCENTINEL_NET_DEVICE_ID;
#endif
}

bool url_is_https(const char* url) {
  return url != nullptr && strncmp(url, "https://", 8) == 0;
}

bool g_clock_attempted = false;
bool g_ca_installed = false;
bool g_dns_fixed = false;
uint32_t g_wifi_attempt_ms = 0;
volatile uint8_t g_last_disc_reason = 0;

const char* wifi_reason_text(uint8_t r) {
  switch (r) {
    case 2:   return "auth expire";
    case 8:   return "assoc leave";
    case 15:  return "4way timeout (pass/WPA3?)";
    case 201: return "SSID not found";
    case 202: return "auth failed (password?)";
    case 203: return "assoc failed";
    case 204: return "handshake timeout";
    case 205: return "connection fail";
    default:  return "-";
  }
}

void on_wifi_event(arduino_event_id_t event, arduino_event_info_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    g_last_disc_reason = info.wifi_sta_disconnected.reason;
    g_dns_fixed = false;
    Serial.printf("[WiFi] disconnected, reason=%u (%s)\n",
                  g_last_disc_reason, wifi_reason_text(g_last_disc_reason));
  } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    Serial.printf("[WiFi] got IP: %s  RSSI=%d\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }
}

void wifi_prepare() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  esp_wifi_set_country_code(SCENTINEL_WIFI_COUNTRY_CODE, true);
  WiFi.setTxPower(SCENTINEL_WIFI_TX_POWER);
}

void wifi_start(uint32_t now_ms) {
#if SCENTINEL_HAVE_SECRETS
  wifi_prepare();
  WiFi.begin(SCENTINEL_WIFI_SSID, SCENTINEL_WIFI_PASSWORD);
  WiFi.setTxPower(SCENTINEL_WIFI_TX_POWER);
  g_wifi_attempt_ms = now_ms;
  Serial.printf("wifi: begin('%s') status=%d\n", SCENTINEL_WIFI_SSID, WiFi.status());
#else
  (void)now_ms;
#endif
}

void dns_ensure() {
  if (g_dns_fixed || WiFi.status() != WL_CONNECTED) return;
  IPAddress ip;
  if (WiFi.hostByName("pool.ntp.org", ip) == 1) {
    g_dns_fixed = true;
    return;
  }
  Serial.println(F("wifi: DNS lookup failed -> falling back to 8.8.8.8 / 1.1.1.1"));
  WiFi.config(WiFi.localIP(), WiFi.gatewayIP(), WiFi.subnetMask(),
              IPAddress(8, 8, 8, 8), IPAddress(1, 1, 1, 1));
  g_dns_fixed = true;
}

// TLS verification needs a correct clock: an unset RTC sees 1970 and every
// certificate looks expired. SNTP is started once Wi-Fi is up.
bool ensure_clock(uint32_t timeout_ms) {
  if (g_status.clock_ready) return true;
  dns_ensure();
  if (!g_clock_attempted) {
    configTime(0, 0, "pool.ntp.org", "time.google.com", "162.159.200.1");
    g_clock_attempted = true;
  }
  const uint32_t deadline = millis() + timeout_ms;
  while (millis() < deadline) {
    const time_t now = time(nullptr);
    if (now > 1700000000) {  // after 2023-11; before that the clock is wrong
      g_status.clock_ready = true;
      return true;
    }
    delay(100);
  }
  return false;
}

[[maybe_unused]] bool tls_ca_looks_real() {
#if SCENTINEL_HAVE_SECRETS
  return strstr(SCENTINEL_TLS_CA_PEM, "REPLACE_WITH_CA_PEM") == nullptr;
#else
  return false;
#endif
}

// One POST of a buffered payload. Returns the classified outcome.
// One HTTPClient and one socket for the whole run. setReuse(true) keeps the
// connection alive, so a sample pays one round trip instead of a fresh DNS
// lookup plus TLS handshake every time. Without it every POST cost ~5-6 s on
// the funnel and the sample period collapsed to 5 s. Verified against the
// funnel: the second request on the same socket takes 7 ms.
HTTPClient& http_client() {
  static HTTPClient http;
  static bool configured = false;
  if (!configured) {
    http.setReuse(true);
    http.setTimeout(SCENTINEL_NET_TIMEOUT_MS);
    http.setConnectTimeout(SCENTINEL_NET_TIMEOUT_MS);
    configured = true;
  }
  return http;
}

HttpOutcome post_payload(const char* json, uint16_t length, bool buffered) {
  char url[192];
  const int n = snprintf(url, sizeof(url), "%s/api/v1/devices/%s/telemetry",
                         backend_base(), device_id());
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(url)) {
    g_status.detail = "url_too_long";
    return HttpOutcome::NetworkError;
  }

  HTTPClient& http = http_client();

  bool begun = false;
  if (url_is_https(url)) {
    if (!g_status.tls_ready) {
      g_status.detail = "tls_ca_missing";
      return HttpOutcome::NetworkError;  // never setInsecure()
    }
    static WiFiClientSecure client;
    if (!g_ca_installed) {
#if SCENTINEL_HAVE_SECRETS
      client.setCACert(SCENTINEL_TLS_CA_PEM);  // never setInsecure()
      g_ca_installed = true;
#endif
    }
    if (!ensure_clock(SCENTINEL_NET_TIMEOUT_MS)) {
      g_status.detail = "clock_not_ready";
      return HttpOutcome::NetworkError;
    }
    begun = http.begin(client, url);
  } else {
    static WiFiClient client;
    begun = http.begin(client, url);
  }
  if (!begun) {
    g_status.detail = "http_begin_failed";
    return HttpOutcome::NetworkError;
  }

  // replace=true: headers survive on a reused client, so overwrite instead of
  // stacking duplicates.
  http.addHeader("Content-Type", "application/json", false, true);
  const char* key = device_key();
  if (key == nullptr || key[0] == 0) {
    g_status.detail = "device_key_missing";
    http.end();
    return HttpOutcome::Unauthorized;  // never send an unauthenticated sample
  }
  http.addHeader("X-Device-Key", key, false, true);
  if (buffered) http.addHeader("X-Scentinel-Buffered", "1");

  const int status = http.POST(reinterpret_cast<uint8_t*>(const_cast<char*>(json)),
                               static_cast<size_t>(length));
  String body;
  if (status > 0) body = http.getString();
  http.end();

  const HttpOutcome outcome = classify_http(status, body.c_str());
  if (!buffered && outcome == HttpOutcome::Accepted) {
    g_last_cmd = parse_actuator_command(body.c_str());
    g_has_fresh_response = true;
  }
  return outcome;
}

bool heartbeat() {
  char url[192];
  const int n = snprintf(url, sizeof(url), "%s/api/v1/health", backend_base());
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(url)) return false;
  // Same client as the posts: the heartbeat rides the existing connection
  // instead of paying a second handshake every 30 s.
  HTTPClient& http = http_client();
  bool begun = false;
  if (url_is_https(url)) {
    static WiFiClientSecure client;
    if (!g_status.tls_ready) return false;
#if SCENTINEL_HAVE_SECRETS
    client.setCACert(SCENTINEL_TLS_CA_PEM);
#endif
    if (!ensure_clock(SCENTINEL_NET_TIMEOUT_MS)) {
      g_status.detail = "clock_not_ready";
      return false;
    }
    begun = http.begin(client, url);
  } else {
    static WiFiClient client;
    begun = http.begin(client, url);
  }
  if (!begun) return false;
  const int status = http.GET();
  http.end();
  return status == 200;
}

void apply_outcome(HttpOutcome outcome, uint32_t now_ms, bool* delivered) {
  g_status.last_outcome = outcome;
  *delivered = false;
  switch (outcome) {
    case HttpOutcome::Accepted:
    case HttpOutcome::Duplicate:  // backend already had it: idempotent success
      g_status.backend_reachable = true;
      g_status.last_ok_ms = now_ms;
      g_status.sent++;
      retry_on_success(g_retry);
      g_status.detail = http_outcome_name(outcome);
      *delivered = true;
      break;
    case HttpOutcome::Unauthorized:
      g_status.failures++;
      g_status.last_error_ms = now_ms;
      g_status.detail = "device_key_rejected";
      retry_on_failure(g_retry);  // keep retrying slowly; key may be fixed
      break;
    case HttpOutcome::Conflict:
    case HttpOutcome::Rejected:
      // A rejected payload will never become valid by retrying.
      g_status.failures++;
      g_status.last_error_ms = now_ms;
      g_status.detail = http_outcome_name(outcome);
      retry_on_success(g_retry);
      *delivered = true;  // drop it, but count the failure
      break;
    case HttpOutcome::Malformed:
    case HttpOutcome::ServerError:
    case HttpOutcome::NetworkError:
    default:
      g_status.failures++;
      g_status.last_error_ms = now_ms;
      g_status.backend_reachable = false;
      g_status.detail = http_outcome_name(outcome);
      retry_on_failure(g_retry);
      break;
  }
  g_status.backoff_ms = retry_delay_ms(g_retry);
}

}  // namespace

bool net_begin() {
#if !SCENTINEL_NET_ENABLED
  g_status.detail = "net_disabled_in_profile";
  return false;
#elif !SCENTINEL_HAVE_SECRETS
  g_status.detail = "no_secrets_header";
  return false;
#else
  g_status.tls_ready = !url_is_https(backend_base()) || tls_ca_looks_real();
  g_status.clock_ready = !url_is_https(backend_base());

  WiFi.onEvent(on_wifi_event);
  wifi_start(millis());
  g_status.detail = "wifi_connecting";
  g_started = true;
  g_next_heartbeat_ms = millis() + SCENTINEL_NET_HEARTBEAT_MS;
  return true;
#endif
}

void net_loop(uint32_t now_ms) {
  if (!g_started) return;
  g_status.wifi_connected = WiFi.status() == WL_CONNECTED;

  if (!g_status.wifi_connected) {
    if (static_cast<int32_t>(now_ms - g_wifi_attempt_ms) >=
        static_cast<int32_t>(SCENTINEL_WIFI_RETRY_MS)) {
      Serial.printf("wifi: retry (status=%d, reason=%u %s)\n",
                    WiFi.status(), g_last_disc_reason,
                    wifi_reason_text(g_last_disc_reason));
      WiFi.disconnect(false, false);
      delay(100);
      wifi_start(now_ms);
      g_status.detail = "wifi_reconnecting";
    }
    return;
  }

  if (!g_status.backend_reachable &&
      static_cast<int32_t>(now_ms - g_next_attempt_ms) < 0) {
    return;  // still in backoff
  }

  const uint8_t pending = g_buffer.count();
  if (pending > 0) {
    const uint8_t n = pending >= kBatchSamples ? kBatchSamples : pending;
    const BufferedSample* head = g_buffer.peek();
    bool delivered = false;
    HttpOutcome outcome;
    if (n == 1) {
      outcome = post_payload(head->json, head->length, /*buffered=*/head->attempts > 0);
    } else {
      const size_t len = build_batch_json(g_batch_json, sizeof(g_batch_json), g_buffer, n);
      if (len == 0) {
        g_status.detail = "batch_buffer_too_small";
        return;
      }
      outcome = post_payload(g_batch_json, static_cast<uint16_t>(len), /*buffered=*/false);
    }
    apply_outcome(outcome, now_ms, &delivered);
    if (delivered) {
      for (uint8_t i = 0; i < n; ++i) g_buffer.pop();
    } else {
      g_next_attempt_ms = now_ms + g_status.backoff_ms;
      return;
    }
  }

  if (static_cast<int32_t>(now_ms - g_next_heartbeat_ms) >= 0) {
    g_next_heartbeat_ms = now_ms + SCENTINEL_NET_HEARTBEAT_MS;
    g_status.backend_reachable = heartbeat();
    if (g_status.backend_reachable) {
      g_status.last_ok_ms = now_ms;
      g_status.detail = "heartbeat_ok";
    } else {
      g_status.detail = "heartbeat_failed";
    }
  }
}

bool net_online() { return g_status.wifi_connected && g_status.backend_reachable; }

const char* net_device_id() { return device_id(); }
const char* net_backend_url() { return backend_base(); }

bool net_queue(const char* json, uint16_t length) {
  if (!g_started) return false;
  if (!g_buffer.push(json, length)) return false;
  g_status.dropped += (g_buffer.count() == g_buffer.capacity()) ? 1 : 0;
  return true;
}

NetStatus net_status() { return g_status; }

void net_print_status() {
  Serial.print(F("net: wifi="));
  Serial.print(g_status.wifi_connected ? F("up") : F("down"));
  if (g_status.wifi_connected) {
    Serial.print(F(" ip="));
    Serial.print(WiFi.localIP());
    Serial.print(F(" rssi="));
    Serial.print(WiFi.RSSI());
  } else if (g_last_disc_reason != 0) {
    Serial.print(F(" disc_reason="));
    Serial.print(g_last_disc_reason);
    Serial.print(F(" ("));
    Serial.print(wifi_reason_text(g_last_disc_reason));
    Serial.print(')');
  }
  Serial.print(F(" backend="));
  Serial.print(g_status.backend_reachable ? F("up") : F("down"));
  Serial.print(F(" tls="));
  Serial.print(g_status.tls_ready ? F("ok") : F("unverified"));
  Serial.print(F(" clock="));
  Serial.print(g_status.clock_ready ? F("set") : F("unset"));
  Serial.print(F(" buffered="));
  Serial.print(g_buffer.count());
  Serial.print('/');
  Serial.print(g_buffer.capacity());
  Serial.print(F(" sent="));
  Serial.print(g_status.sent);
  Serial.print(F(" fail="));
  Serial.print(g_status.failures);
  Serial.print(F(" backoff_ms="));
  Serial.print(g_status.backoff_ms);
  Serial.print(F(" last="));
  Serial.print(http_outcome_name(g_status.last_outcome));
  Serial.print(F(" detail="));
  Serial.println(g_status.detail);
}

void net_wifi_scan() {
  Serial.println(F("wifi: scanning..."));
  const int n = WiFi.scanNetworks();
  bool found = false;
  for (int i = 0; i < n; ++i) {
#if SCENTINEL_HAVE_SECRETS
    const bool hit = (WiFi.SSID(i) == SCENTINEL_WIFI_SSID);
#else
    const bool hit = false;
#endif
    Serial.printf("  %s%-24s ch=%2d rssi=%d auth=%d\n", hit ? "*" : " ",
                  WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i),
                  static_cast<int>(WiFi.encryptionType(i)));
    if (hit) found = true;
  }
  WiFi.scanDelete();
#if SCENTINEL_HAVE_SECRETS
  if (!found) {
    Serial.printf("  !! configured SSID '%s' not visible (check 2.4GHz / distance)\n",
                  SCENTINEL_WIFI_SSID);
  }
#else
  (void)found;
#endif
}

bool net_take_actuator_command(ActuatorCommand* out) {
  if (!g_has_fresh_response || out == nullptr) return false;
  *out = g_last_cmd;
  g_has_fresh_response = false;
  return true;
}
