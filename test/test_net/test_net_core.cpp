// Host tests for the parts of the network path that do not need a socket:
// serialisation, retry policy, buffering and response classification.
#include <unity.h>

#include <string.h>

#include "mq_channel.h"
#include "scentinel_net.h"
#include "scentinel_types.h"

namespace {

MqConfig cfg(const char* name, bool enabled, int8_t addr, int8_t ch) {
  MqConfig c;
  c.name = name;
  c.enabled = enabled ? 1 : 0;
  c.adc_addr = addr;
  c.adc_channel = ch;
  c.source = "reference_derived";
  return c;
}

const MqConfig kCfgs[2] = {
    cfg("mq2", true, 0x48, 0),
    cfg("mq5", false, -1, -1),
};

AdcDeviceConfig kAdcs[1] = {{"adc1", 0x48, "reference_derived"}};

MqReading make_reading(bool has_mv, float mv, bool has_raw, int16_t raw) {
  MqReading r;
  r.status = has_mv ? SensorStatus::Ok : SensorStatus::Unverified;
  r.detail = "ok";
  r.has_mv = has_mv;
  r.mv = mv;
  r.has_raw = has_raw;
  r.raw = raw;
  r.age_ms = 0;
  return r;
}

TelemetryInput make_input(const MqReading* readings, bool dht_valid = false) {
  TelemetryInput in;
  in.device_id = "scentinel-01";
  in.boot_id = "boot-1234";
  in.seq = 7;
  in.uptime_ms = 7000;
  in.profile_id = "enose-v1-ref";
  in.source = "physical";
  in.cfgs = kCfgs;
  in.readings = readings;
  in.count = 2;
  in.adcs = kAdcs;
  in.adc_count = 1;
  in.adc_model = "ads1115";
  in.adc_gain = "twothirds";
  in.fsr_mv = 6144;
  in.data_rate_sps = 860;
  in.averaging = 4;
  in.vdd_mv = 0;
  in.dht_valid = dht_valid;
  in.temperature_c = 27.5f;
  in.humidity_rh = 61.0f;
  return in;
}

}  // namespace

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------- serialisation --
void test_payload_matches_contract_shape() {
  MqReading readings[2] = {make_reading(true, 1234.5f, true, 6584),
                           make_reading(false, 0, false, 0)};
  char out[kMaxTelemetryJson];
  const size_t n = build_telemetry_json(out, sizeof(out), make_input(readings));
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_EQUAL_STRING_LEN("{\"protocol_version\":2", out, 21);
  TEST_ASSERT_NOT_NULL(strstr(out, "\"device_id\":\"scentinel-01\""));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"boot_id\":\"boot-1234\""));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"seq\":7"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"source\":\"physical\""));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq2_mv\":1234.5"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq5_mv\":null"));       // no value, not 0
  TEST_ASSERT_NOT_NULL(strstr(out, "\"temperature_c\":null"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"raw\":6584"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"vdd_mv\":null"));
}

void test_payload_keeps_unmapped_socket_unverified() {
  MqReading readings[2] = {make_reading(true, 400.0f, true, 2133),
                           make_reading(false, 0, false, 0)};
  char out[kMaxTelemetryJson];
  TEST_ASSERT_GREATER_THAN(0, build_telemetry_json(out, sizeof(out), make_input(readings)));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq5_mv\":{\"status\":\"unverified\""));
}

void test_payload_carries_dht_when_valid() {
  MqReading readings[2] = {make_reading(true, 400.0f, true, 2133),
                           make_reading(false, 0, false, 0)};
  char out[kMaxTelemetryJson];
  TEST_ASSERT_GREATER_THAN(0, build_telemetry_json(out, sizeof(out), make_input(readings, true)));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"temperature_c\":27.5"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"humidity_rh\":61.0"));
}

void test_payload_reports_raw_channels_per_register() {
  MqReading readings[2] = {make_reading(true, 400.0f, true, 2133),
                           make_reading(false, 0, false, 0)};
  char out[kMaxTelemetryJson];
  TEST_ASSERT_GREATER_THAN(0, build_telemetry_json(out, sizeof(out), make_input(readings)));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"raw_channels\":{\"adc1\":{\"a0\":2133"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"a1\":null"));  // nothing mapped there
}

void test_payload_refuses_a_small_buffer() {
  MqReading readings[2] = {make_reading(true, 400.0f, true, 2133),
                           make_reading(false, 0, false, 0)};
  char small[64];
  TEST_ASSERT_EQUAL(0, build_telemetry_json(small, sizeof(small), make_input(readings)));
}

void test_payload_never_emits_ppm_or_actuation() {
  MqReading readings[2] = {make_reading(true, 400.0f, true, 2133),
                           make_reading(false, 0, false, 0)};
  char out[kMaxTelemetryJson];
  build_telemetry_json(out, sizeof(out), make_input(readings));
  TEST_ASSERT_NULL(strstr(out, "ppm"));
  TEST_ASSERT_NULL(strstr(out, "relay"));
  TEST_ASSERT_NULL(strstr(out, "actuator"));
}

// -------------------------------------------------------------------- retry --
void test_backoff_doubles_and_caps() {
  RetryPolicy p{1000, 8000, 0};
  TEST_ASSERT_EQUAL_UINT32(1000, retry_delay_ms(p));
  retry_on_failure(p);
  TEST_ASSERT_EQUAL_UINT32(2000, retry_delay_ms(p));
  retry_on_failure(p);
  TEST_ASSERT_EQUAL_UINT32(4000, retry_delay_ms(p));
  retry_on_failure(p);
  TEST_ASSERT_EQUAL_UINT32(8000, retry_delay_ms(p));
  retry_on_failure(p);
  retry_on_failure(p);
  TEST_ASSERT_EQUAL_UINT32(8000, retry_delay_ms(p));  // bounded
}

void test_backoff_resets_after_success() {
  RetryPolicy p{1000, 60000, 0};
  retry_on_failure(p);
  retry_on_failure(p);
  retry_on_success(p);
  TEST_ASSERT_EQUAL_UINT32(1000, retry_delay_ms(p));
  TEST_ASSERT_EQUAL_UINT16(0, p.attempt);
}

void test_backoff_attempt_limit() {
  RetryPolicy p{1000, 60000, 0};
  for (int i = 0; i < 5; ++i) retry_on_failure(p);
  TEST_ASSERT_TRUE(retry_exhausted(p, 5));
  TEST_ASSERT_FALSE(retry_exhausted(p, 6));
}

// ---------------------------------------------------------------- responses --
void test_response_classification() {
  TEST_ASSERT_TRUE(classify_http(200, "{\"accepted\":true,\"duplicate\":false}") ==
                   HttpOutcome::Accepted);
  TEST_ASSERT_TRUE(classify_http(200, "{\"accepted\":true,\"duplicate\":true}") ==
                   HttpOutcome::Duplicate);
  TEST_ASSERT_TRUE(classify_http(401, "") == HttpOutcome::Unauthorized);
  TEST_ASSERT_TRUE(classify_http(409, "") == HttpOutcome::Conflict);
  TEST_ASSERT_TRUE(classify_http(422, "{\"detail\":[]}") == HttpOutcome::Rejected);
  TEST_ASSERT_TRUE(classify_http(500, "") == HttpOutcome::ServerError);
  TEST_ASSERT_TRUE(classify_http(200, "garbage") == HttpOutcome::Malformed);
  TEST_ASSERT_TRUE(classify_http(-1, nullptr) == HttpOutcome::NetworkError);
}

void test_duplicate_is_treated_as_delivered() {
  // The backend is idempotent on boot_id + seq, so a retried sample that was
  // actually stored must not be resent forever.
  TEST_ASSERT_TRUE(classify_http(200, "{\"accepted\":true,\"duplicate\":true}") ==
                   HttpOutcome::Duplicate);
}

// ------------------------------------------------------------------- buffer --
void test_buffer_is_fifo_and_bounded() {
  SampleBuffer b(3);
  TEST_ASSERT_TRUE(b.push("one", 3));
  TEST_ASSERT_TRUE(b.push("two", 3));
  TEST_ASSERT_TRUE(b.push("three", 5));
  TEST_ASSERT_EQUAL_UINT8(3, b.count());
  TEST_ASSERT_EQUAL_STRING("one", b.peek()->json);
  b.pop();
  TEST_ASSERT_EQUAL_STRING("two", b.peek()->json);
}

void test_buffer_drops_oldest_when_full() {
  SampleBuffer b(2);
  b.push("old", 3);
  b.push("mid", 3);
  b.push("new", 3);
  TEST_ASSERT_EQUAL_UINT8(2, b.count());
  TEST_ASSERT_EQUAL_STRING("mid", b.peek()->json);  // oldest dropped
  b.pop();
  TEST_ASSERT_EQUAL_STRING("new", b.peek()->json);
}

void test_buffer_rejects_oversize_payload() {
  SampleBuffer b(2);
  char big[kMaxTelemetryJson];
  memset(big, 'x', sizeof(big));
  TEST_ASSERT_FALSE(b.push(big, static_cast<uint16_t>(kMaxTelemetryJson)));
  TEST_ASSERT_EQUAL_UINT8(0, b.count());
}

void test_payload_carries_five_sensors_across_two_adcs() {
  // Real profile: six entries, mq138 disabled. The serializer must still emit
  // mq138_mv as null with status unverified, which is what the backend accepts.
  MqConfig cfgs[6] = {
      cfg("mq2", true, 0x48, 0), cfg("mq5", true, 0x48, 1),
      cfg("mq7", true, 0x48, 2), cfg("mq8", true, 0x48, 3),
      cfg("mq135", true, 0x49, 1), cfg("mq138", false, -1, -1),
  };
  AdcDeviceConfig adcs[2] = {{"adc1", 0x48, "reference_derived"},
                             {"adc2", 0x49, "reference_derived"}};
  MqReading r[6];
  for (int i = 0; i < 5; ++i) r[i] = make_reading(true, 100.0f + i, true, 500 + i);
  r[5] = make_reading(false, 0.0f, false, 0);  // disabled socket, unpowered

  TelemetryInput in = make_input(r);
  in.cfgs = cfgs;
  in.count = 6;
  in.adcs = adcs;
  in.adc_count = 2;

  char out[kMaxTelemetryJson];
  TEST_ASSERT_GREATER_THAN(0, build_telemetry_json(out, sizeof(out), in));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq135_mv\":104.0"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq5_mv\":101.0"));
  // ADC2 register dump must show the MQ-135 code on A1, not a duplicate of A0
  TEST_ASSERT_NOT_NULL(strstr(out, "\"adc2\":{\"a0\":null,\"a1\":504"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq138_mv\":null"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"mq138_mv\":{\"status\":\"unverified\""));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_payload_matches_contract_shape);
  RUN_TEST(test_payload_keeps_unmapped_socket_unverified);
  RUN_TEST(test_payload_carries_dht_when_valid);
  RUN_TEST(test_payload_reports_raw_channels_per_register);
  RUN_TEST(test_payload_refuses_a_small_buffer);
  RUN_TEST(test_payload_never_emits_ppm_or_actuation);
  RUN_TEST(test_backoff_doubles_and_caps);
  RUN_TEST(test_backoff_resets_after_success);
  RUN_TEST(test_backoff_attempt_limit);
  RUN_TEST(test_response_classification);
  RUN_TEST(test_duplicate_is_treated_as_delivered);
  RUN_TEST(test_buffer_is_fifo_and_bounded);
  RUN_TEST(test_buffer_drops_oldest_when_full);
  RUN_TEST(test_buffer_rejects_oversize_payload);
  RUN_TEST(test_payload_carries_five_sensors_across_two_adcs);
  UNITY_END();
}
