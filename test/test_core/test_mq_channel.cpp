// Host-side tests for the hardware-independent sensor logic (src/core).
// Run: pio test -e native

#include <unity.h>

#include <cmath>

#include "mq_channel.h"
#include "scentinel_types.h"

namespace {

MqConfig cfg_enabled(const char* name = "mq2", const char* source = "reference_derived") {
  MqConfig c;
  c.name = name;
  c.enabled = 1;
  c.adc_addr = 0x48;
  c.adc_channel = 0;
  c.source = source;
  return c;
}

AdcSample sample(int16_t raw, bool valid = true) {
  AdcSample s;
  s.valid = valid;
  s.raw = raw;
  s.raw_min = raw;
  s.raw_max = raw;
  s.samples = 4;
  return s;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_gain_twothirds_scaling_matches_ads1115() {
  // GAIN_TWOTHIRDS: FSR 6144 mV -> 187.5 uV per code (TI SBAS444 Table 7-1)
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 10000.0f * 6.144f / 32.768f,
                           adc_code_to_mv(10000, 6144));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 187.5f, adc_code_to_mv(1000, 6144));
}

void test_gain_one_scaling_still_supported() {
  // A profile with gain=one must convert with 4096 mV FSR, not a hardcoded one.
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 125.0f, adc_code_to_mv(1000, 4096));
}

void test_unpopulated_socket_is_not_a_failure() {
  MqReading r;
  MqConfig c = cfg_enabled();
  c.enabled = 0;
  sensor_status_init(r, false);
  TEST_ASSERT_EQUAL(SensorStatus::Unverified, r.status);
  mq_update(r, c, sample(15000), 0, 1000, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Unverified, r.status);
  TEST_ASSERT_FALSE(r.has_mv);
  TEST_ASSERT_FALSE(r.has_raw);
  TEST_ASSERT_EQUAL_STRING("socket_not_populated", r.detail);
}

void test_unmapped_channel_is_unconfigured_not_invalid() {
  MqReading r;
  MqConfig c = cfg_enabled();
  c.adc_channel = -1;
  sensor_status_init(r, true);
  mq_update(r, c, sample(15000), 0, 1000, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Unverified, r.status);
  TEST_ASSERT_EQUAL_STRING("mapping_unconfigured", r.detail);
}

void test_bus_failure_reports_missing_and_keeps_no_value() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(0, false), 0, 1000, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Missing, r.status);
  TEST_ASSERT_FALSE(r.has_mv);
  TEST_ASSERT_FALSE(r.has_raw);
}

void test_warmup_reports_warming_up_and_keeps_raw() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(8000), 0, 1000, 6144, 0, 180000);
  TEST_ASSERT_EQUAL(SensorStatus::WarmingUp, r.status);
  TEST_ASSERT_EQUAL_STRING("warmup_provisional", r.detail);
  TEST_ASSERT_TRUE(r.has_mv);
  TEST_ASSERT_EQUAL_INT16(8000, r.raw);
}

void test_saturated_code_is_invalid_but_raw_is_preserved() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(32767), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Invalid, r.status);
  TEST_ASSERT_EQUAL_STRING("saturated", r.detail);
  TEST_ASSERT_EQUAL_INT16(32767, r.raw);  // nothing clipped
  TEST_ASSERT_TRUE(r.has_raw);
}

void test_supply_ceiling_is_independent_of_configured_fsr() {
  MqReading r;
  sensor_status_init(r, true);
  // FSR says 6144 mV, but the measured supply is 3300 mV: a 3.4 V reading is
  // impossible and must be flagged even though it is inside the FSR.
  const int16_t code_for_3400_mv = static_cast<int16_t>(3400.0f / 6144.0f * 32768.0f);
  mq_update(r, cfg_enabled(), sample(code_for_3400_mv), 0, 999999, 6144, 3300, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Invalid, r.status);
  TEST_ASSERT_EQUAL_STRING("saturated", r.detail);
}

void test_unknown_supply_falls_back_to_fsr_ceiling() {
  MqReading r;
  sensor_status_init(r, true);
  const int16_t code_for_3400_mv = static_cast<int16_t>(3400.0f / 6144.0f * 32768.0f);
  mq_update(r, cfg_enabled(), sample(code_for_3400_mv), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Ok, r.status);
}

void test_negative_code_is_invalid() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(-5), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Invalid, r.status);
  TEST_ASSERT_EQUAL_STRING("negative_code", r.detail);
}

void test_low_output_is_flagged_but_not_ok() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(100), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Invalid, r.status);
  TEST_ASSERT_EQUAL_STRING("low_output_suspect", r.detail);
}

void test_healthy_reading_is_ok() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled(), sample(12000), 0, 999999, 6144, 5000, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("ok", r.detail);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 2250.0f, r.mv);
}

void test_proposed_mapping_is_marked_ok_but_labelled() {
  MqReading r;
  sensor_status_init(r, true);
  mq_update(r, cfg_enabled("mq7", "proposed"), sample(12000), 0, 999999, 6144, 5000, 0);
  TEST_ASSERT_EQUAL(SensorStatus::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("ok_proposed_mapping", r.detail);
}

void test_flatline_detected_after_ten_identical_samples() {
  MqReading r;
  sensor_status_init(r, true);
  for (int i = 0; i < 9; ++i) {
    mq_update(r, cfg_enabled(), sample(12000), 0, 999999, 6144, 0, 0);
  }
  TEST_ASSERT_FALSE(r.flatline_suspect);
  mq_update(r, cfg_enabled(), sample(12000), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_TRUE(r.flatline_suspect);
}

void test_flatline_resets_on_change() {
  MqReading r;
  sensor_status_init(r, true);
  for (int i = 0; i < 12; ++i) {
    mq_update(r, cfg_enabled(), sample(12000), 0, 999999, 6144, 0, 0);
  }
  TEST_ASSERT_TRUE(r.flatline_suspect);
  mq_update(r, cfg_enabled(), sample(14000), 0, 999999, 6144, 0, 0);
  TEST_ASSERT_FALSE(r.flatline_suspect);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_gain_twothirds_scaling_matches_ads1115);
  RUN_TEST(test_gain_one_scaling_still_supported);
  RUN_TEST(test_unpopulated_socket_is_not_a_failure);
  RUN_TEST(test_unmapped_channel_is_unconfigured_not_invalid);
  RUN_TEST(test_bus_failure_reports_missing_and_keeps_no_value);
  RUN_TEST(test_warmup_reports_warming_up_and_keeps_raw);
  RUN_TEST(test_saturated_code_is_invalid_but_raw_is_preserved);
  RUN_TEST(test_supply_ceiling_is_independent_of_configured_fsr);
  RUN_TEST(test_unknown_supply_falls_back_to_fsr_ceiling);
  RUN_TEST(test_negative_code_is_invalid);
  RUN_TEST(test_low_output_is_flagged_but_not_ok);
  RUN_TEST(test_healthy_reading_is_ok);
  RUN_TEST(test_proposed_mapping_is_marked_ok_but_labelled);
  RUN_TEST(test_flatline_detected_after_ten_identical_samples);
  RUN_TEST(test_flatline_resets_on_change);
  UNITY_END();
}
