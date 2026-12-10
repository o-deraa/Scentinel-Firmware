#pragma once
// Pure, platform-independent types shared by firmware and host tests.
// No Arduino headers here on purpose: src/core must build with the native env.

#include <stdint.h>

// Mirrors the "quality" status enum in contracts/telemetry.schema.json.
// "unverified" is what a socket that is not populated/not configured reports;
// it is never reported as a failure ("missing"/"invalid").
enum class SensorStatus : uint8_t {
  Ok,
  WarmingUp,
  Missing,
  Invalid,
  Unverified,
};

const char* sensor_status_name(SensorStatus s);

// One averaged ADC result for one channel. `valid == false` means the read
// failed. `raw` is the unmodified 16-bit two's-complement result; it is kept so
// nothing downstream has to guess what the millivolt value came from.
struct AdcSample {
  bool valid = false;
  int16_t raw = 0;
  int16_t raw_min = 0;
  int16_t raw_max = 0;
  uint8_t samples = 0;
};

struct MqConfig {
  const char* name;    // "mq2".."mq8", must match telemetry keys
  uint8_t enabled;     // 1 = socket populated
  int8_t adc_addr;     // 7-bit I2C address, -1 = unmapped
  int8_t adc_channel;  // 0..3, -1 = unmapped
  const char* source;  // physically_verified | reference_derived | proposed | unconfigured
};

// Per-channel state. One instance per configured socket.
struct MqReading {
  SensorStatus status = SensorStatus::Unverified;
  const char* detail = "not_configured";
  bool has_mv = false;
  float mv = 0.0f;
  bool has_raw = false;
  int16_t raw = 0;
  uint32_t age_ms = 0;
  bool flatline_suspect = false;

  // Internal history for flatline detection.
  float last_mv = 0.0f;
  uint16_t still_run = 0;
};

struct AdcDeviceConfig {
  const char* name;    // "adc1", "adc2"
  int8_t address;      // 7-bit I2C address
  const char* source;  // evidence level for this address
};

struct ActuatorConfig {
  const char* name;          // "pump", "alarm"
  uint8_t enabled;           // 1 = an output exists in the profile
  int8_t gpio;               // -1 = unknown
  int8_t active_level;       // 1 = HIGH, 0 = LOW, -1 = unknown
  uint8_t purpose_verified;  // 1 = owner confirmed what this output drives
  const char* source;
};
