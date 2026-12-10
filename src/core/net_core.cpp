#include "scentinel_net.h"

#include <stdio.h>
#include <string.h>

// ------------------------------------------------------------------ retry ----
uint32_t retry_delay_ms(const RetryPolicy& policy) {
  uint32_t delay = policy.base_ms;
  for (uint16_t i = 0; i < policy.attempt && delay < policy.max_ms; ++i) {
    delay *= 2;
  }
  return delay > policy.max_ms ? policy.max_ms : delay;
}

void retry_on_failure(RetryPolicy& policy) {
  if (policy.attempt < 0xFFFF) policy.attempt++;
}

void retry_on_success(RetryPolicy& policy) { policy.attempt = 0; }

bool retry_exhausted(const RetryPolicy& policy, uint16_t limit) {
  return policy.attempt >= limit;
}

// ------------------------------------------------------------- http outcome --
const char* http_outcome_name(HttpOutcome outcome) {
  switch (outcome) {
    case HttpOutcome::Accepted: return "accepted";
    case HttpOutcome::Duplicate: return "duplicate";
    case HttpOutcome::Unauthorized: return "unauthorized";
    case HttpOutcome::Conflict: return "conflict";
    case HttpOutcome::Rejected: return "rejected";
    case HttpOutcome::ServerError: return "server_error";
    case HttpOutcome::Malformed: return "malformed_response";
    case HttpOutcome::NetworkError: return "network_error";
  }
  return "unknown";
}

bool body_has_true(const char* body, const char* key) {
  if (body == nullptr || key == nullptr) return false;
  char needle[64];
  const int n = snprintf(needle, sizeof(needle), "\"%s\":true", key);
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(needle)) return false;
  return strstr(body, needle) != nullptr;
}

HttpOutcome classify_http(int status, const char* body) {
  if (status <= 0) return HttpOutcome::NetworkError;
  if (status == 200) {
    if (body_has_true(body, "duplicate")) return HttpOutcome::Duplicate;
    if (body_has_true(body, "accepted")) return HttpOutcome::Accepted;
    return HttpOutcome::Malformed;
  }
  if (status == 401 || status == 403) return HttpOutcome::Unauthorized;
  if (status == 409) return HttpOutcome::Conflict;
  if (status == 400 || status == 422) return HttpOutcome::Rejected;
  if (status == 429) return HttpOutcome::ServerError;
  if (status >= 500) return HttpOutcome::ServerError;
  return HttpOutcome::Rejected;
}

// ------------------------------------------------------------------ buffer ---
bool SampleBuffer::push(const char* json, uint16_t length) {
  if (json == nullptr || length == 0 || length >= kMaxTelemetryJson) return false;
  if (capacity_ == 0) return false;
  if (capacity_ > kMaxBufferedSamples) capacity_ = kMaxBufferedSamples;

  if (count_ == capacity_) {
    // drop the oldest, keep the newest truth
    head_ = static_cast<uint8_t>((head_ + 1) % capacity_);
    count_--;
  }
  const uint8_t tail = static_cast<uint8_t>((head_ + count_) % capacity_);
  memcpy(items_[tail].json, json, length);
  items_[tail].json[length] = '\0';
  items_[tail].length = length;
  items_[tail].attempts = 0;
  count_++;
  return true;
}

const BufferedSample* SampleBuffer::peek() const {
  if (count_ == 0) return nullptr;
  return &items_[head_];
}

void SampleBuffer::pop() {
  if (count_ == 0) return;
  head_ = static_cast<uint8_t>((head_ + 1) % capacity_);
  count_--;
}

void SampleBuffer::clear() {
  head_ = 0;
  count_ = 0;
}
