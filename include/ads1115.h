#pragma once
#include <stdint.h>

#include "scentinel_types.h"

// ADS1115 wrapper around Adafruit_ADS1X15. Two instances are supported (one per
// address on the bus). Gain and data rate come from the profile; averaging is
// done here so the raw codes survive.
class Ads1115Reader {
 public:
  bool begin(uint8_t address, bool gain_twothirds, uint16_t data_rate_sps);
  bool is_ok() const { return ok_; }
  uint8_t address() const { return address_; }
  AdcSample read_averaged(uint8_t channel, uint8_t samples);

 private:
  uint8_t address_ = 0;
  bool ok_ = false;
};
