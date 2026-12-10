#pragma once
#include <stdint.h>

struct DhtSample {
  bool valid = false;
  float temperature_c = 0.0f;
  float humidity_rh = 0.0f;
  const char* detail = "not_initialized";
};

bool dht_begin(uint8_t gpio);  // false when the GPIO is unconfigured
DhtSample dht_read();
