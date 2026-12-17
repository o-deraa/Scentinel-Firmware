// Scentinel firmware entry point - hardware bring-up foundation.
// Scope: configuration with evidence levels, I2C diagnostics, two ADS1115
// channels, MQ acquisition with raw + mV, DHT11 (disabled), serial diagnostics,
// uptime, and two inert actuator abstractions (pump, alarm).
// No Wi-Fi, no HTTP, no SVM inference in this phase.

#include <Arduino.h>

#include "actuator.h"
#include "ads1115.h"
#include "dht_sensor.h"
#include "i2c_bus.h"
#include "mq_channel.h"
#include "net_manager.h"
#include "scentinel_net.h"
#include "scentinel_profile.h"
#include "serial_diag.h"
#include "scentinel_types.h"

namespace {

// 1 s. With the connection kept alive (see http_client() in net_manager.cpp) a
// POST costs milliseconds, so 1 Hz is a sampling decision again and not a link
// decision. Batching in net_manager.cpp stays as a fallback for a slow link.
constexpr uint32_t kSampleIntervalMs = 1000;
// Provisional. A reference implementation's 60 s warm-up is not evidence that
// the sensor is ready; Hanwei datasheets call for >24 h burn-in. This window
// only suppresses reporting while the heater stabilises on a cold start.
constexpr uint32_t kWarmupMs = 180000;

constexpr AdcDeviceConfig kAdcs[] = SCENTINEL_ADC_DEVICES;
constexpr uint8_t kAdcCount = sizeof(kAdcs) / sizeof(kAdcs[0]);

constexpr MqConfig kMq[] = SCENTINEL_MQ_CHANNELS;
constexpr uint8_t kMqCount = sizeof(kMq) / sizeof(kMq[0]);

constexpr ActuatorConfig kPump = {"pump", SCENTINEL_PUMP_ENABLED, SCENTINEL_PUMP_GPIO,
                                  SCENTINEL_PUMP_ACTIVE_LEVEL,
                                  SCENTINEL_PUMP_PURPOSE_VERIFIED,
                                  SCENTINEL_PUMP_SOURCE};
constexpr ActuatorConfig kAlarm = {"alarm", SCENTINEL_ALARM_ENABLED,
                                   SCENTINEL_ALARM_GPIO, SCENTINEL_ALARM_ACTIVE_LEVEL,
                                   SCENTINEL_ALARM_PURPOSE_VERIFIED,
                                   SCENTINEL_ALARM_SOURCE};

MqReading g_readings[kMqCount];
DhtSample g_dht;
uint32_t g_seq = 0;
char g_boot_id[24] = {0};
char g_json[kMaxTelemetryJson];
uint32_t g_last_net_report_ms = 0;
Ads1115Reader g_readers[kAdcCount];
bool g_adc_ok[kAdcCount] = {false};
Actuator g_pump;
Actuator g_alarm;
PumpController g_pump_ctrl;
bool g_i2c_ok = false;
uint32_t g_last_sample_ms = 0;
uint32_t g_last_heartbeat_ms = 0;

Ads1115Reader* reader_for(int16_t address) {
  for (uint8_t i = 0; i < kAdcCount; ++i) {
    if (kAdcs[i].address == address) return &g_readers[i];
  }
  return nullptr;
}

AdcSample sample_channel(const MqConfig& cfg) {
  AdcSample s;
  if (cfg.adc_addr < 0 || cfg.adc_channel < 0) return s;
  Ads1115Reader* reader = reader_for(cfg.adc_addr);
  if (reader == nullptr || !reader->is_ok()) return s;
  return reader->read_averaged(static_cast<uint8_t>(cfg.adc_channel),
                              SCENTINEL_ADC_AVERAGING);
}

void print_snapshot() {
  diag_print_table_header();
  for (uint8_t i = 0; i < kMqCount; ++i) diag_print_channel(kMq[i], g_readings[i]);
  const DhtSample d = dht_read(millis());
  diag_print_dht(d.valid, d.temperature_c, d.humidity_rh, d.detail);
  for (uint8_t i = 0; i < kAdcCount; ++i) {
    diag_print_adc(kAdcs[i], g_adc_ok[i], SCENTINEL_ADC_GAIN_TWOTHIRDS ? "twothirds" : "one",
                   SCENTINEL_ADC_FSR_MV, SCENTINEL_ADC_DATA_RATE_SPS,
                   SCENTINEL_ADC_AVERAGING, SCENTINEL_ADC_VDD_MV);
  }
  diag_print_actuator(kPump.name, g_pump.ready(), g_pump.blocked_reason(),
                      g_pump.state(), kPump.source);
  diag_print_actuator(kAlarm.name, g_alarm.ready(), g_alarm.blocked_reason(),
                      g_alarm.state(), kAlarm.source);
  diag_print_uptime(millis());
}

void run_i2c_scan() {
  if (!SCENTINEL_I2C_ENABLED) {
    Serial.println(F("i2c: SDA/SCL not configured - scan skipped"));
    return;
  }
  if (!g_i2c_ok) {
    Serial.println(F("i2c: bus not initialised"));
    return;
  }
  I2cScanResult r;
  i2c_scan(&r);
  Serial.print(F("i2c: "));
  Serial.print(r.count);
  Serial.println(F(" device(s) responded"));
  for (uint8_t i = 0; i < r.count; ++i) {
    Serial.print(F("  0x"));
    Serial.println(r.addresses[i], HEX);
  }
  for (uint8_t i = 0; i < kAdcCount; ++i) {
    diag_print_adc(kAdcs[i], g_adc_ok[i],
                   SCENTINEL_ADC_GAIN_TWOTHIRDS ? "twothirds" : "one",
                   SCENTINEL_ADC_FSR_MV, SCENTINEL_ADC_DATA_RATE_SPS,
                   SCENTINEL_ADC_AVERAGING, SCENTINEL_ADC_VDD_MV);
  }
  Serial.println(F("note: an address response does not identify the IC"));
}

void sample_all() {
  const uint32_t now = millis();
  for (uint8_t i = 0; i < kMqCount; ++i) {
    const AdcSample s = sample_channel(kMq[i]);
    mq_update(g_readings[i], kMq[i], s, now, now, SCENTINEL_ADC_FSR_MV,
              SCENTINEL_ADC_VDD_MV, kWarmupMs);
  }
  g_dht = dht_read(now);
  diag_print_csv_row(now, g_readings, kMqCount, g_dht, g_pump.state());

  // Telemetry is queued whether or not the network is up: sensing never waits
  // for Wi-Fi. The buffer drops the oldest sample when it is full.
  g_seq++;
  TelemetryInput in;
  in.device_id = net_device_id();
  in.boot_id = g_boot_id;
  in.seq = g_seq;
  in.uptime_ms = now;
  in.profile_id = SCENTINEL_PROFILE_ID;
  in.source = "physical";
  in.cfgs = kMq;
  in.readings = g_readings;
  in.count = kMqCount;
  in.adcs = kAdcs;
  in.adc_count = kAdcCount;
  in.adc_model = SCENTINEL_ADC_MODEL;
  in.adc_gain = SCENTINEL_ADC_GAIN_TWOTHIRDS ? "twothirds" : "one";
  in.fsr_mv = SCENTINEL_ADC_FSR_MV;
  in.data_rate_sps = SCENTINEL_ADC_DATA_RATE_SPS;
  in.averaging = SCENTINEL_ADC_AVERAGING;
  in.vdd_mv = SCENTINEL_ADC_VDD_MV;
  in.dht_enabled = g_dht.enabled;
  in.dht_valid = g_dht.valid;
  in.dht_status = g_dht.status;
  in.dht_age_ms = g_dht.age_ms;
  in.temperature_c = g_dht.temperature_c;
  in.humidity_rh = g_dht.humidity_rh;
  in.report_pump = true;
  in.pump_ready = g_pump.ready();
  in.pump_on = g_pump.state();
  in.pump_last_cmd_id = g_pump_ctrl.last_command_id;
  in.pump_reason = g_pump.blocked_reason();

  const size_t len = build_telemetry_json(g_json, sizeof(g_json), in);
  if (len == 0) {
    Serial.println(F("net: payload did not fit the buffer"));
  } else if (!net_queue(g_json, static_cast<uint16_t>(len))) {
    Serial.println(F("net: buffer unavailable (network not started)"));
  }
}

void toggle_pump_manual() {
  if (!g_pump.ready()) {
    Serial.print(F("pump: cannot toggle ("));
    Serial.print(g_pump.blocked_reason());
    Serial.println(')');
    return;
  }
  const bool next = g_pump_ctrl.toggle_manual();
  g_pump.set(next);
  Serial.print(F("pump: manual "));
  Serial.println(g_pump.state() ? F("ON") : F("OFF"));
}

void handle_serial() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    switch (c) {
      case 's': print_snapshot(); break;
      case 'n': net_print_status(); break;
      case 'w': net_wifi_scan(); break;
      case 'i': run_i2c_scan(); break;
      case 'p': toggle_pump_manual(); break;
      case 'h': diag_print_help(); break;
      default: break;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  diag_print_banner(SCENTINEL_PROFILE_ID, SCENTINEL_PROFILE_VERIFIED);

  for (uint8_t i = 0; i < kMqCount; ++i) {
    sensor_status_init(g_readings[i], kMq[i].enabled != 0);
  }

  if (SCENTINEL_I2C_ENABLED) {
    g_i2c_ok = i2c_bus_begin(static_cast<uint8_t>(SCENTINEL_I2C_SDA_GPIO),
                             static_cast<uint8_t>(SCENTINEL_I2C_SCL_GPIO),
                             SCENTINEL_I2C_CLOCK_HZ);
    Serial.print(F("i2c: "));
    Serial.print(g_i2c_ok ? F("started") : F("start FAILED"));
    Serial.print(F(" sda="));
    Serial.print(SCENTINEL_I2C_SDA_GPIO);
    Serial.print(F(" scl="));
    Serial.print(SCENTINEL_I2C_SCL_GPIO);
    Serial.print(F(" src="));
    Serial.println(SCENTINEL_I2C_SOURCE);
  } else {
    Serial.println(F("i2c: disabled (SDA/SCL unconfigured)"));
  }

#if SCENTINEL_ADC_DRIVER
  for (uint8_t i = 0; i < kAdcCount; ++i) {
    if (kAdcs[i].address < 0) continue;
    if (!g_i2c_ok) continue;
    g_adc_ok[i] = g_readers[i].begin(static_cast<uint8_t>(kAdcs[i].address),
                                     SCENTINEL_ADC_GAIN_TWOTHIRDS != 0,
                                     SCENTINEL_ADC_DATA_RATE_SPS);
  }
  Serial.print(F("adc: model="));
  Serial.print(SCENTINEL_ADC_MODEL);
  Serial.print(F(" gain="));
  Serial.print(SCENTINEL_ADC_GAIN_TWOTHIRDS ? F("twothirds") : F("one"));
  Serial.print(F(" fsr="));
  Serial.print(SCENTINEL_ADC_FSR_MV);
  Serial.print(F("mV sps="));
  Serial.print(SCENTINEL_ADC_DATA_RATE_SPS);
  Serial.print(F(" avg="));
  Serial.println(SCENTINEL_ADC_AVERAGING);
  for (uint8_t i = 0; i < kAdcCount; ++i) {
    diag_print_adc(kAdcs[i], g_adc_ok[i],
                   SCENTINEL_ADC_GAIN_TWOTHIRDS ? "twothirds" : "one",
                   SCENTINEL_ADC_FSR_MV, SCENTINEL_ADC_DATA_RATE_SPS,
                   SCENTINEL_ADC_AVERAGING, SCENTINEL_ADC_VDD_MV);
  }
#else
  Serial.println(F("adc: driver disabled (ADC model unconfigured)"));
#endif

  if (SCENTINEL_DHT_ENABLED) {
    Serial.print(F("dht11: "));
    Serial.print(dht_begin(static_cast<uint8_t>(SCENTINEL_DHT_GPIO))
                     ? F("started")
                     : F("not started"));
    Serial.print(F(" gpio="));
    Serial.print(SCENTINEL_DHT_GPIO);
    Serial.print(F(" src="));
    Serial.println(SCENTINEL_DHT_SOURCE);
  } else {
    Serial.println(F("dht11: disabled (GPIO unconfigured)"));
  }

  const bool pump_ready = g_pump.begin(kPump, SCENTINEL_PUMP_ACTUATION_AUTHORIZED != 0);
  const bool alarm_ready = g_alarm.begin(kAlarm, SCENTINEL_ACTUATION_AUTHORIZED != 0);
  diag_print_actuator(kPump.name, pump_ready, g_pump.blocked_reason(),
                      g_pump.state(), kPump.source);
  diag_print_actuator(kAlarm.name, alarm_ready, g_alarm.blocked_reason(),
                      g_alarm.state(), kAlarm.source);

  snprintf(g_boot_id, sizeof(g_boot_id), "boot-%08lx",
           static_cast<unsigned long>(esp_random()));

  const bool net_started = net_begin();
  Serial.print(F("net: "));
  if (net_started) {
    Serial.print(F("started, url="));
    Serial.print(net_device_id());
    Serial.print(F(" -> "));
    Serial.println(net_backend_url());
  } else {
    Serial.print(F("disabled ("));
    Serial.print(net_status().detail);
    Serial.println(F(") - sensing continues offline"));
  }

  diag_print_csv_header();
  g_last_sample_ms = millis();
  g_last_heartbeat_ms = g_last_sample_ms;
}

void loop() {
  handle_serial();
  const uint32_t now = millis();

  // Sample before net_loop: post_payload() is synchronous and can block for the
  // whole request timeout when the link is slow or the backend is down, which
  // would stretch the sample period to seconds. Sensing must not wait on HTTP.
  if (now - g_last_sample_ms >= kSampleIntervalMs) {
    g_last_sample_ms = now;
    sample_all();
  }

  net_loop(now);

  ActuatorCommand cmd;
  if (net_take_actuator_command(&cmd)) {
    if (g_pump_ctrl.apply_remote(cmd, now) && g_pump.ready()) {
      g_pump.set(g_pump_ctrl.desired_on);
      Serial.print(F("pump: "));
      Serial.print(g_pump.state() ? F("ON") : F("OFF"));
      Serial.print(F(" cmd="));
      Serial.println(g_pump_ctrl.last_command_id[0] ? g_pump_ctrl.last_command_id : "none");
    }
  }
  if (g_pump_ctrl.tick(now) && g_pump.ready()) {
    g_pump.set(false);
    Serial.println(F("pump: OFF (lease expired)"));
  }

  if (now - g_last_heartbeat_ms >= 10000) {
    g_last_heartbeat_ms = now;
    diag_print_uptime(now);
    if (now - g_last_net_report_ms >= 30000) {
      g_last_net_report_ms = now;
      net_print_status();
    }
  }
  delay(10);
}
