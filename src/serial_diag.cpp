#include "serial_diag.h"

#include <Arduino.h>

void diag_print_banner(const char* profile_id, bool verified) {
  Serial.println();
  Serial.println(F("Scentinel firmware - acquisition, DHT11 (GPIO2), pump relay (GPIO10)"));
  Serial.print(F("profile="));
  Serial.print(profile_id);
  Serial.print(F("  verified="));
  Serial.println(verified ? F("yes") : F("NO - reference-derived values in use"));
  Serial.println(F("commands: s=snapshot n=net w=wifi scan i=i2c scan p=pump toggle h=help"));
}

void diag_print_help() {
  Serial.println(F("s  one-shot snapshot table (channels, ADCs, DHT11, actuators)"));
  Serial.println(F("n  network and telemetry queue status"));
  Serial.println(F("w  Wi-Fi network scan (channels, RSSI, auth)"));
  Serial.println(F("i  I2C scan plus per-ADC connectivity"));
  Serial.println(F("p  toggle sampling pump manual bench override"));
  Serial.println(F("h  this help"));
}

void diag_print_table_header() {
  Serial.println(F("channel  raw    mv     status        src                 detail"));
}

void diag_print_channel(const MqConfig& cfg, const MqReading& r) {
  char raw[8];
  char mv[10];
  if (r.has_raw) {
    snprintf(raw, sizeof(raw), "%d", r.raw);
  } else {
    snprintf(raw, sizeof(raw), "-");
  }
  if (r.has_mv) {
    snprintf(mv, sizeof(mv), "%.0f", r.mv);
  } else {
    snprintf(mv, sizeof(mv), "-");
  }
  char line[120];
  snprintf(line, sizeof(line), "%-8s %-6s %-6s %-13s %-19s %s%s", cfg.name, raw,
           mv, sensor_status_name(r.status), cfg.source ? cfg.source : "-",
           r.detail, r.flatline_suspect ? " flatline_suspect" : "");
  Serial.println(line);
}

void diag_print_dht(bool valid, float t, float h, const char* detail) {
  if (!valid) {
    Serial.print(F("dht11    -      -      "));
    Serial.print(detail);
    Serial.println();
    return;
  }
  Serial.print(F("dht11    t="));
  Serial.print(t, 1);
  Serial.print(F("C rh="));
  Serial.print(h, 1);
  Serial.println(F("%"));
}

void diag_print_adc(const AdcDeviceConfig& dev, bool ok, const char* gain_note,
                    uint16_t fsr_mv, uint16_t sps, uint8_t averaging,
                    uint16_t vdd_mv) {
  Serial.print(F("adc "));
  Serial.print(dev.name);
  Serial.print(F(" 0x"));
  Serial.print(static_cast<uint8_t>(dev.address), HEX);
  Serial.print(F(" "));
  Serial.print(ok ? F("present") : F("ABSENT"));
  Serial.print(F(" src="));
  Serial.print(dev.source ? dev.source : "-");
  Serial.print(F(" gain="));
  Serial.print(gain_note);
  Serial.print(F(" fsr="));
  Serial.print(fsr_mv);
  Serial.print(F("mV sps="));
  Serial.print(sps);
  Serial.print(F(" avg="));
  Serial.print(averaging);
  Serial.print(F(" vdd="));
  if (vdd_mv > 0) {
    Serial.print(vdd_mv);
    Serial.println(F("mV"));
  } else {
    Serial.println(F("unknown (input limit unverified)"));
  }
}

void diag_print_actuator(const char* name, bool ready, const char* reason,
                         bool state, const char* source) {
  Serial.print(F("actuator "));
  Serial.print(name);
  Serial.print(F(": "));
  Serial.print(ready ? F("ready") : F("inert"));
  Serial.print(F(" ("));
  Serial.print(reason);
  Serial.print(F(") state="));
  Serial.print(state ? F("on") : F("off"));
  Serial.print(F(" src="));
  Serial.println(source ? source : "-");
}

void diag_print_uptime(uint32_t uptime_ms) {
  Serial.print(F("uptime_ms="));
  Serial.println(static_cast<unsigned long>(uptime_ms));
}

void diag_print_csv_header() {
  Serial.println(F("uptime_ms,mq2_raw,mq2_mv,mq2_status,mq5_raw,mq5_mv,mq5_status,"
                  "mq7_raw,mq7_mv,mq7_status,mq8_raw,mq8_mv,mq8_status,"
                  "mq135_raw,mq135_mv,mq135_status,mq138_raw,mq138_mv,mq138_status,"
                  "temperature_c,humidity_rh,pump_state"));
}

void diag_print_csv_row(uint32_t uptime_ms, const MqReading* rs, uint8_t n,
                        const DhtSample& dht, bool pump_on) {
  Serial.print(static_cast<unsigned long>(uptime_ms));
  for (uint8_t i = 0; i < n; ++i) {
    Serial.print(',');
    if (rs[i].has_raw) {
      Serial.print(rs[i].raw);
    } else {
      Serial.print(F("null"));
    }
    Serial.print(',');
    if (rs[i].has_mv) {
      Serial.print(rs[i].mv, 0);
    } else {
      Serial.print(F("null"));
    }
    Serial.print(',');
    Serial.print(sensor_status_name(rs[i].status));
  }
  Serial.print(',');
  if (dht.valid) {
    Serial.print(dht.temperature_c, 1);
  } else {
    Serial.print(F("null"));
  }
  Serial.print(',');
  if (dht.valid) {
    Serial.print(dht.humidity_rh, 1);
  } else {
    Serial.print(F("null"));
  }
  Serial.print(',');
  Serial.println(pump_on ? F("on") : F("off"));
}
