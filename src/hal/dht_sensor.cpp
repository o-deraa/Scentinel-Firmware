#include "dht_sensor.h"

#include "scentinel_profile.h"

#if SCENTINEL_DHT_ENABLED
#include <DHT.h>
#include <math.h>

namespace {
constexpr uint32_t kDhtMinIntervalMs = 2000;
constexpr uint32_t kDhtMaxStaleMs = 10000;
constexpr uint8_t kDhtMaxTransientFailures = 2;

DHT dht(SCENTINEL_DHT_GPIO, DHT11);
bool ready = false;
bool has_reading = false;
uint32_t last_poll_ms = 0;
uint32_t last_ok_ms = 0;
float last_temp_c = 0.0f;
float last_hum_rh = 0.0f;
uint8_t consecutive_failures = 0;

DhtSample cached_sample(uint32_t now_ms, const char* detail) {
  DhtSample s;
  s.enabled = true;
  s.valid = true;
  s.status = SensorStatus::Ok;
  s.temperature_c = last_temp_c;
  s.humidity_rh = last_hum_rh;
  s.age_ms = now_ms - last_ok_ms;
  s.detail = detail;
  return s;
}
}  // namespace

bool dht_begin(uint8_t gpio) {
  if (gpio == 0xFF) return false;
  dht.begin();
  ready = true;
  has_reading = false;
  last_poll_ms = 0;
  last_ok_ms = 0;
  consecutive_failures = 0;
  return true;
}

DhtSample dht_read(uint32_t now_ms) {
  DhtSample s;
  s.enabled = true;
  if (!ready) {
    s.status = SensorStatus::Missing;
    s.detail = "not_initialized";
    return s;
  }

  if (has_reading && (now_ms - last_poll_ms) < kDhtMinIntervalMs) {
    return cached_sample(now_ms, "cached");
  }

  last_poll_ms = now_ms;
  const float t = dht.readTemperature();
  const float h = dht.readHumidity();
  const bool in_range = !isnan(t) && !isnan(h) &&
                        t >= -10.0f && t <= 80.0f &&
                        h >= 0.0f && h <= 100.0f;
  if (in_range) {
    last_temp_c = t;
    last_hum_rh = h;
    last_ok_ms = now_ms;
    has_reading = true;
    consecutive_failures = 0;
    return cached_sample(now_ms, "ok");
  }

  if (consecutive_failures < 0xFF) consecutive_failures++;
  if (has_reading &&
      consecutive_failures <= kDhtMaxTransientFailures &&
      (now_ms - last_ok_ms) <= kDhtMaxStaleMs) {
    return cached_sample(now_ms, "cached_retry");
  }

  s.valid = false;
  s.status = SensorStatus::Missing;
  s.age_ms = 0;
  s.detail = "read_failed";
  return s;
}

#else

// GPIO is unconfigured: the pin is never touched.
bool dht_begin(uint8_t) { return false; }
DhtSample dht_read(uint32_t) {
  DhtSample s;
  s.enabled = false;
  s.status = SensorStatus::Unverified;
  s.detail = "unconfigured";
  return s;
}

#endif
