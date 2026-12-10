#pragma once
// Sensor acquisition logic with no hardware dependencies so it can be tested
// on the host. Hardware-specific code lives in src/hal/.

#include "scentinel_types.h"

// Diagnostic thresholds. They classify a reading; they never calibrate it.
static constexpr float kSaturationGuardMv = 20.0f;  // below the input ceiling
static constexpr float kLowOutputMv = 50.0f;        // near-0 V: suspect wiring
static constexpr uint16_t kFlatlineRun = 10;        // samples within 3 mV
static constexpr float kFlatlineBandMv = 3.0f;

void sensor_status_init(MqReading& r, bool enabled);

// Feed one averaged ADC sample.
//  now_ms     - millis() of the sample
//  uptime_ms  - millis() since boot, drives warm-up
//  fsr_mv     - configured ADC full-scale range (e.g. 6144 for GAIN_TWOTHIRDS)
//  vdd_mv     - measured ADC supply in mV, 0 = unknown. Kept separate from the
//               FSR: the FSR says how a code is scaled, the supply says how far
//               the input may actually go.
//  warmup_ms  - warm-up window, 0 disables warm-up reporting
void mq_update(MqReading& r, const MqConfig& cfg, const AdcSample& s,
               uint32_t now_ms, uint32_t uptime_ms, uint16_t fsr_mv,
               uint16_t vdd_mv, uint32_t warmup_ms);

// ADC code -> millivolts for a given full-scale range.
float adc_code_to_mv(int16_t code, uint16_t fsr_mv);
