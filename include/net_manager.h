#pragma once
#include <stdint.h>

#include "scentinel_net.h"

struct NetStatus {
  bool wifi_connected = false;
  bool backend_reachable = false;
  bool tls_ready = false;
  bool clock_ready = false;
  uint32_t last_ok_ms = 0;
  uint32_t last_error_ms = 0;
  uint32_t backoff_ms = 0;
  uint16_t sent = 0;
  uint16_t dropped = 0;
  uint16_t failures = 0;
  HttpOutcome last_outcome = HttpOutcome::NetworkError;
  const char* detail = "not_started";
};

// Device identity used in the telemetry payload (secrets override, else profile).
const char* net_device_id();
// The URL actually used for posts: the secrets override when present, otherwise
// the profile default. Printing the profile macro at boot was misleading.
const char* net_backend_url();

// Starts Wi-Fi only when the compiled profile has networking enabled AND a
// secrets header provided credentials. Returns false otherwise, and the caller
// keeps sensing.
bool net_begin();
void net_loop(uint32_t now_ms);
bool net_online();
bool net_queue(const char* json, uint16_t length);
NetStatus net_status();
void net_print_status();
void net_wifi_scan();
// Consumes the latest fresh (non-buffered, Accepted) actuator command, if any.
bool net_take_actuator_command(ActuatorCommand* out);
