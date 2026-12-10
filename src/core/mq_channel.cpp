#include "mq_channel.h"

#include <string.h>

const char* sensor_status_name(SensorStatus s) {
  switch (s) {
    case SensorStatus::Ok: return "ok";
    case SensorStatus::WarmingUp: return "warming_up";
    case SensorStatus::Missing: return "missing";
    case SensorStatus::Invalid: return "invalid";
    case SensorStatus::Unverified: return "unverified";
  }
  return "unverified";
}

float adc_code_to_mv(int16_t code, uint16_t fsr_mv) {
  if (fsr_mv == 0) return 0.0f;
  return static_cast<float>(code) * static_cast<float>(fsr_mv) / 32768.0f;
}

void sensor_status_init(MqReading& r, bool enabled) {
  r = MqReading();
  if (!enabled) {
    r.status = SensorStatus::Unverified;
    r.detail = "socket_not_populated";
  }
}

void mq_update(MqReading& r, const MqConfig& cfg, const AdcSample& s,
               uint32_t now_ms, uint32_t uptime_ms, uint16_t fsr_mv,
               uint16_t vdd_mv, uint32_t warmup_ms) {
  r.has_mv = false;
  r.has_raw = false;
  r.mv = 0.0f;
  r.raw = 0;
  r.flatline_suspect = false;

  if (!cfg.enabled) {
    r.status = SensorStatus::Unverified;
    r.detail = "socket_not_populated";
    return;
  }
  if (cfg.adc_addr < 0 || cfg.adc_channel < 0) {
    r.status = SensorStatus::Unverified;
    r.detail = "mapping_unconfigured";
    return;
  }
  if (!s.valid) {
    r.status = SensorStatus::Missing;
    r.detail = "adc_read_failed";
    r.age_ms = now_ms;
    r.still_run = 0;
    return;
  }

  // The raw code is preserved even when the value is rejected below.
  r.raw = s.raw;
  r.has_raw = true;

  const float mv = adc_code_to_mv(s.raw, fsr_mv);
  r.mv = mv;
  r.has_mv = true;
  r.age_ms = 0;

  if (s.raw <= -3) {
    r.status = SensorStatus::Invalid;
    r.detail = "negative_code";
    r.still_run = 0;
    return;
  }

  const float ceiling = (vdd_mv > 0 && vdd_mv < fsr_mv) ? static_cast<float>(vdd_mv)
                                                         : static_cast<float>(fsr_mv);
  if (s.raw >= 32700 || mv >= ceiling - kSaturationGuardMv) {
    r.status = SensorStatus::Invalid;
    r.detail = "saturated";
    r.still_run = 0;
    return;
  }

  if (warmup_ms > 0 && uptime_ms < warmup_ms) {
    r.status = SensorStatus::WarmingUp;
    r.detail = "warmup_provisional";
  } else if (mv < kLowOutputMv) {
    // Heuristic only: heater off, open load path or unpowered socket.
    r.status = SensorStatus::Invalid;
    r.detail = "low_output_suspect";
  } else if (cfg.source != nullptr && strcmp(cfg.source, "proposed") == 0) {
    r.status = SensorStatus::Ok;
    r.detail = "ok_proposed_mapping";
  } else {
    r.status = SensorStatus::Ok;
    r.detail = "ok";
  }

  if (r.still_run > 0 && (mv - r.last_mv) < kFlatlineBandMv &&
      (r.last_mv - mv) < kFlatlineBandMv) {
    r.still_run++;
  } else {
    r.still_run = 1;
  }
  r.last_mv = mv;
  r.flatline_suspect = r.still_run >= kFlatlineRun;
}
