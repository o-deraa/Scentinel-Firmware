#include "ads1115.h"

#include <Adafruit_ADS1X15.h>
#include <Arduino.h>
#include <Wire.h>

#include "i2c_bus.h"
#include "scentinel_profile.h"

namespace {

Adafruit_ADS1115 g_chip1;
Adafruit_ADS1115 g_chip2;

}  // namespace

bool Ads1115Reader::begin(uint8_t address, bool gain_twothirds, uint16_t data_rate_sps) {
  address_ = address;
  ok_ = false;

  const uint16_t rate =
      data_rate_sps == 860 ? RATE_ADS1115_860SPS
      : data_rate_sps == 475 ? RATE_ADS1115_475SPS
      : data_rate_sps == 250 ? RATE_ADS1115_250SPS
      : data_rate_sps == 128 ? RATE_ADS1115_128SPS
      : data_rate_sps == 64  ? RATE_ADS1115_64SPS
      : data_rate_sps == 32  ? RATE_ADS1115_32SPS
      : data_rate_sps == 16  ? RATE_ADS1115_16SPS
                             : RATE_ADS1115_8SPS;

  // Pick the object by address so both chips stay independent.
  Adafruit_ADS1115* chip = (address == 0x48) ? &g_chip1 : &g_chip2;
  if (address != 0x48 && address != 0x49) return false;

  if (!chip->begin(address, &Wire)) {
    // Adafruit_I2CDevice::begin() re-runs Wire.begin() with default pins.
    i2c_bus_reassert(SCENTINEL_I2C_SDA_GPIO, SCENTINEL_I2C_SCL_GPIO,
                     SCENTINEL_I2C_CLOCK_HZ);
    return false;
  }
  i2c_bus_reassert(SCENTINEL_I2C_SDA_GPIO, SCENTINEL_I2C_SCL_GPIO,
                   SCENTINEL_I2C_CLOCK_HZ);

  chip->setGain(gain_twothirds ? GAIN_TWOTHIRDS : GAIN_ONE);
  chip->setDataRate(rate);

  // A conversion that returns a saturated code is a valid answer, but 0xFFFF
  // from a dead chip is not distinguishable, so only presence is checked here.
  ok_ = i2c_probe(address);
  return ok_;
}

AdcSample Ads1115Reader::read_averaged(uint8_t channel, uint8_t samples) {
  AdcSample s;
  if (!ok_ || channel > 3) return s;
  if (samples == 0) samples = 1;

  Adafruit_ADS1115* chip = (address_ == 0x48) ? &g_chip1 : &g_chip2;
  int32_t sum = 0;
  int16_t lo = 32767;
  int16_t hi = -32768;

  for (uint8_t i = 0; i < samples; ++i) {
    const int16_t v = chip->readADC_SingleEnded(channel);
    if (i == 0) {
      lo = v;
      hi = v;
    } else {
      if (v < lo) lo = v;
      if (v > hi) hi = v;
    }
    sum += v;
  }

  s.valid = true;
  s.samples = samples;
  s.raw_min = lo;
  s.raw_max = hi;
  s.raw = static_cast<int16_t>(sum / static_cast<int32_t>(samples));
  return s;
}
