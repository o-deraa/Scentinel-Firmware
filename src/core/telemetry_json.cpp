#include "scentinel_net.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

struct Writer {
  char* out;
  size_t cap;
  size_t len = 0;
  bool ok = true;

  void raw(const char* text) {
    if (!ok) return;
    const size_t n = strlen(text);
    if (len + n + 1 > cap) {
      ok = false;
      return;
    }
    memcpy(out + len, text, n);
    len += n;
    out[len] = '\0';
  }

  void fmt(const char* format, ...) {
    if (!ok) return;
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(out + len, cap - len, format, args);
    va_end(args);
    if (n < 0 || static_cast<size_t>(n) >= cap - len) {
      ok = false;
      return;
    }
    len += static_cast<size_t>(n);
  }
};

const char* status_or_unverified(bool enabled, const MqReading& r) {
  if (!enabled) return "unverified";
  return sensor_status_name(r.status);
}

}  // namespace

size_t build_telemetry_json(char* out, size_t capacity, const TelemetryInput& in) {
  if (out == nullptr || capacity < 64) return 0;
  out[0] = '\0';
  Writer w{out, capacity};

  w.raw("{\"protocol_version\":2");
  w.fmt(",\"device_id\":\"%s\"", in.device_id ? in.device_id : "unknown");
  w.fmt(",\"boot_id\":\"%s\"", in.boot_id ? in.boot_id : "boot");
  w.fmt(",\"seq\":%lu", static_cast<unsigned long>(in.seq));
  w.fmt(",\"uptime_ms\":%lu", static_cast<unsigned long>(in.uptime_ms));
  w.fmt(",\"hardware_profile\":\"%s\"", in.profile_id ? in.profile_id : "unknown");
  w.fmt(",\"source\":\"%s\"", in.source ? in.source : "physical");

  // readings: all six keys are mandatory, null when unavailable
  w.raw(",\"readings\":{");
  for (uint8_t i = 0; i < in.count; ++i) {
    const MqReading& r = in.readings[i];
    if (i > 0) w.raw(",");
    w.fmt("\"%s_mv\":", in.cfgs[i].name);
    if (r.has_mv) {
      w.fmt("%.1f", r.mv);
    } else {
      w.raw("null");
    }
  }
  w.raw(",\"temperature_c\":");
  if (in.dht_valid) {
    w.fmt("%.1f", in.temperature_c);
  } else {
    w.raw("null");
  }
  w.raw(",\"humidity_rh\":");
  if (in.dht_valid) {
    w.fmt("%.1f", in.humidity_rh);
  } else {
    w.raw("null");
  }
  w.raw("}");

  // quality: status, age_ms, raw per channel
  w.raw(",\"quality\":{");
  for (uint8_t i = 0; i < in.count; ++i) {
    const MqReading& r = in.readings[i];
    if (i > 0) w.raw(",");
    w.fmt("\"%s_mv\":{\"status\":\"%s\",\"age_ms\":",
          in.cfgs[i].name, status_or_unverified(in.cfgs[i].enabled != 0, r));
    if (r.has_mv) {
      w.fmt("%lu", static_cast<unsigned long>(r.age_ms));
    } else {
      w.raw("null");
    }
    w.raw(",\"raw\":");
    if (r.has_raw) {
      w.fmt("%d", r.raw);
    } else {
      w.raw("null");
    }
    w.raw("}");
  }
  const char* dht_status_str =
      in.dht_valid
          ? "ok"
          : sensor_status_name(in.dht_enabled ? in.dht_status : SensorStatus::Unverified);
  w.raw(",\"temperature_c\":{\"status\":\"");
  w.raw(dht_status_str);
  w.raw("\",\"age_ms\":");
  if (in.dht_valid) {
    w.fmt("%lu", static_cast<unsigned long>(in.dht_age_ms));
  } else {
    w.raw("null");
  }
  w.raw(",\"raw\":null}");
  w.raw(",\"humidity_rh\":{\"status\":\"");
  w.raw(dht_status_str);
  w.raw("\",\"age_ms\":");
  if (in.dht_valid) {
    w.fmt("%lu", static_cast<unsigned long>(in.dht_age_ms));
  } else {
    w.raw("null");
  }
  w.raw(",\"raw\":null}");
  w.raw("}");

  // adc block: configuration that produced the numbers, plus raw register dump
  w.raw(",\"adc\":{\"model\":\"");
  w.raw(in.adc_model ? in.adc_model : "");
  w.raw("\",\"gain\":\"");
  w.raw(in.adc_gain ? in.adc_gain : "");
  w.fmt("\",\"fsr_mv\":%u,\"data_rate_sps\":%u,\"averaging\":%u,\"vdd_mv\":",
        in.fsr_mv, in.data_rate_sps, in.averaging);
  if (in.vdd_mv > 0) {
    w.fmt("%u", in.vdd_mv);
  } else {
    w.raw("null");
  }
  w.raw(",\"raw_channels\":{");
  static const char* kChannels[4] = {"a0", "a1", "a2", "a3"};
  for (uint8_t d = 0; d < in.adc_count; ++d) {
    if (d > 0) w.raw(",");
    w.fmt("\"%s\":{", in.adcs[d].name);
    for (uint8_t c = 0; c < 4; ++c) {
      if (c > 0) w.raw(",");
      w.fmt("\"%s\":", kChannels[c]);
      int16_t raw = -1;
      bool found = false;
      for (uint8_t i = 0; i < in.count; ++i) {
        if (in.cfgs[i].enabled && in.cfgs[i].adc_addr == in.adcs[d].address &&
            in.cfgs[i].adc_channel == static_cast<int8_t>(c) && in.readings[i].has_raw) {
          raw = in.readings[i].raw;
          found = true;
          break;
        }
      }
      if (found) {
        w.fmt("%d", raw);
      } else {
        w.raw("null");
      }
    }
    w.raw("}");
  }
  w.raw("}}");

  if (in.report_pump) {
    w.raw(",\"actuators\":{\"pump\":{\"ready\":");
    w.raw(in.pump_ready ? "true" : "false");
    w.raw(",\"state\":\"");
    w.raw(in.pump_on ? "on" : "off");
    w.raw("\",\"last_command_id\":");
    if (in.pump_last_cmd_id != nullptr && in.pump_last_cmd_id[0] != '\0') {
      w.fmt("\"%s\"", in.pump_last_cmd_id);
    } else {
      w.raw("null");
    }
    w.raw(",\"reason\":\"");
    w.raw(in.pump_reason != nullptr ? in.pump_reason : "unknown");
    w.raw("\"}}");
  }

  w.raw("}");
  if (!w.ok) return 0;
  return w.len;
}
