#pragma once
#include <stdint.h>

#include "scentinel_types.h"

struct DhtSample {
  bool enabled = false;
  bool valid = false;
  SensorStatus status = SensorStatus::Unverified;
  float temperature_c = 0.0f;
  float humidity_rh = 0.0f;
  uint32_t age_ms = 0;
  const char* detail = "not_initialized";
};

bool dht_begin(uint8_t gpio);  // false when the GPIO is unconfigured
DhtSample dht_read(uint32_t now_ms);
