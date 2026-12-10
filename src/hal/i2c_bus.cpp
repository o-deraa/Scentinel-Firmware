#include "i2c_bus.h"

#include <Arduino.h>
#include <Wire.h>

bool i2c_bus_begin(uint8_t sda_gpio, uint8_t scl_gpio, uint32_t clock_hz) {
  if (sda_gpio == 0xFF || scl_gpio == 0xFF) return false;
  if (!Wire.begin(sda_gpio, scl_gpio, clock_hz)) return false;
  Wire.setTimeOut(50);
  return true;
}

bool i2c_bus_reassert(uint8_t sda_gpio, uint8_t scl_gpio, uint32_t clock_hz) {
  if (sda_gpio == 0xFF || scl_gpio == 0xFF) return false;
  Wire.begin(sda_gpio, scl_gpio, clock_hz);
  Wire.setTimeOut(50);
  return true;
}

bool i2c_probe(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void i2c_scan(I2cScanResult* out) {
  out->count = 0;
  for (uint8_t addr = 0x08; addr <= 0x77 && out->count < 16; ++addr) {
    if (i2c_probe(addr)) out->addresses[out->count++] = addr;
  }
}
