#pragma once
#include <stdint.h>

// Returns false when SDA/SCL are not configured; no pin is touched then.
bool i2c_bus_begin(uint8_t sda_gpio, uint8_t scl_gpio, uint32_t clock_hz);

// Adafruit_I2CDevice::begin() calls Wire.begin() with default pins, which would
// undo a custom SDA/SCL assignment on ESP32. Call this afterwards to restore the
// configured pins.
bool i2c_bus_reassert(uint8_t sda_gpio, uint8_t scl_gpio, uint32_t clock_hz);

bool i2c_probe(uint8_t address);

struct I2cScanResult {
  uint8_t addresses[16];
  uint8_t count;
};
void i2c_scan(I2cScanResult* out);
