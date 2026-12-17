#pragma once
// Pure networking support: no Arduino, no sockets. Host-testable pieces of the
// HTTP client live here so retry/buffer/serialisation logic can be verified
// without a board.
#include <stddef.h>
#include <stdint.h>

#include "scentinel_types.h"

// ---------------------------------------------------------------------------
// retry policy: bounded exponential backoff
// ---------------------------------------------------------------------------
struct RetryPolicy {
  uint32_t base_ms = 1000;
  uint32_t max_ms = 60000;
  uint16_t attempt = 0;
};

// Delay before the next attempt. Grows base, 2*base, 4*base ... capped at max.
uint32_t retry_delay_ms(const RetryPolicy& policy);
void retry_on_failure(RetryPolicy& policy);
void retry_on_success(RetryPolicy& policy);
bool retry_exhausted(const RetryPolicy& policy, uint16_t limit);

// ---------------------------------------------------------------------------
// HTTP outcome classification
// ---------------------------------------------------------------------------
enum class HttpOutcome : uint8_t {
  Accepted,
  Duplicate,
  Unauthorized,
  Conflict,
  Rejected,
  ServerError,
  Malformed,
  NetworkError,
};

const char* http_outcome_name(HttpOutcome outcome);
// status <= 0 means transport failure (timeout, refused, TLS error).
HttpOutcome classify_http(int status, const char* body);

// ---------------------------------------------------------------------------
// bounded sample buffer
// ---------------------------------------------------------------------------
static constexpr uint8_t kMaxBufferedSamples = 16;
static constexpr size_t kMaxTelemetryJson = 1536;

struct BufferedSample {
  char json[kMaxTelemetryJson];
  uint16_t length = 0;
  uint8_t attempts = 0;
};

// Fixed-capacity FIFO. Drops the OLDEST sample when full: losing the oldest is
// safer than refusing to record the newest state.
class SampleBuffer {
 public:
  explicit SampleBuffer(uint8_t capacity = 6) : capacity_(capacity) {}
  uint8_t count() const { return count_; }
  uint8_t capacity() const { return capacity_; }
  bool push(const char* json, uint16_t length);
  const BufferedSample* peek() const;
  // Index into the queue without popping: 0 is the oldest entry.
  const BufferedSample* at(uint8_t index) const;
  void pop();
  void clear();

 private:
  BufferedSample items_[kMaxBufferedSamples];
  uint8_t head_ = 0;
  uint8_t count_ = 0;
  uint8_t capacity_ = 6;
};

// ---------------------------------------------------------------------------
// telemetry serialisation (must match contracts/telemetry.schema.json v2)
// ---------------------------------------------------------------------------
struct TelemetryInput {
  const char* device_id;
  const char* boot_id;
  uint32_t seq;
  uint32_t uptime_ms;
  const char* profile_id;
  const char* source;  // "physical"
  const MqConfig* cfgs;
  const MqReading* readings;
  uint8_t count;
  const AdcDeviceConfig* adcs;
  uint8_t adc_count;
  const char* adc_model;
  const char* adc_gain;
  uint16_t fsr_mv;
  uint16_t data_rate_sps;
  uint8_t averaging;
  uint16_t vdd_mv;  // 0 => null in the payload
  bool dht_enabled = false;
  bool dht_valid = false;
  SensorStatus dht_status = SensorStatus::Unverified;
  uint32_t dht_age_ms = 0;
  float temperature_c = 0.0f;
  float humidity_rh = 0.0f;
  bool report_pump = false;
  bool pump_ready = false;
  bool pump_on = false;
  const char* pump_last_cmd_id = nullptr;
  const char* pump_reason = nullptr;
};

// Returns bytes written (excluding the terminator) or 0 when the buffer is too
// small. Never emits a reading that is not present in the input.
size_t build_telemetry_json(char* out, size_t capacity, const TelemetryInput& in);

// Batched POST body: {"samples":[<telemetry>,<telemetry>,...]}. Each element is
// a complete telemetry object, identical to the single-sample shape. n is
// clamped to what the queue actually holds. Returns 0 when the output buffer is
// too small, so the caller can fall back to a single-sample post.
size_t build_batch_json(char* out, size_t capacity, const SampleBuffer& buf, uint8_t n);

// Minimal response field probe: looks for "accepted":true / "duplicate":true.
bool body_has_true(const char* body, const char* key);

// ---------------------------------------------------------------------------
// actuator command parsing and collection-linked pump lease watchdog
// ---------------------------------------------------------------------------
enum class ActuatorAction : uint8_t {
  None,
  On,
  Off,
};

struct ActuatorCommand {
  bool present = false;
  bool valid = false;
  ActuatorAction action = ActuatorAction::None;
  uint32_t ttl_ms = 0;
  char command_id[48] = {0};
};

// Parse "actuator_command" from a backend telemetry response JSON.
// Only target="pump" with action="ON" or "OFF" yields valid=true.
ActuatorCommand parse_actuator_command(const char* body);

struct PumpController {
  static constexpr uint32_t kDefaultLeaseMs = 10000;
  static constexpr uint32_t kMaxLeaseMs = 60000;

  bool desired_on = false;
  bool remote_active = false;
  bool manual_override = false;
  uint32_t lease_expires_ms = 0;
  char last_command_id[48] = {0};

  // Apply a fresh non-buffered command (or null command) from backend.
  // Returns true when desired_on changed.
  bool apply_remote(const ActuatorCommand& cmd, uint32_t now_ms);

  // Enforce TTL lease expiry. Returns true when desired_on transitioned to false.
  bool tick(uint32_t now_ms);

  // Toggle manual bench override (serial 'p'). Clears remote lease.
  bool toggle_manual();
};
