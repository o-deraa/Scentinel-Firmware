#include "scentinel_net.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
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

const BufferedSample* SampleBuffer::at(uint8_t index) const {
  if (index >= count_) return nullptr;
  return &items_[static_cast<uint8_t>((head_ + index) % capacity_)];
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

size_t build_batch_json(char* out, size_t capacity, const SampleBuffer& buf, uint8_t n) {
  if (out == nullptr || capacity == 0) return 0;
  const uint8_t available = buf.count();
  if (available == 0) return 0;
  if (n > available) n = available;

  size_t used = 0;
  const char* prefix = "{\"samples\":[";
  const size_t prefix_len = strlen(prefix);
  if (prefix_len + 2 >= capacity) return 0;
  memcpy(out, prefix, prefix_len);
  used = prefix_len;

  for (uint8_t i = 0; i < n; ++i) {
    const BufferedSample* s = buf.at(i);
    if (s == nullptr || s->length == 0) return 0;
    const size_t need = s->length + (i == 0 ? 0 : 1) + 2;  // comma + "]}"
    if (used + need > capacity) return 0;
    if (i != 0) out[used++] = ',';
    memcpy(out + used, s->json, s->length);
    used += s->length;
  }
  out[used++] = ']';
  out[used++] = '}';
  out[used] = '\0';
  return used;
}

// --------------------------------------------------- actuator command / pump --
namespace {

const char* skip_ws(const char* p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
    ++p;
  }
  return p;
}

// Find a JSON object key inside [start, end) and return pointer to the value
// immediately after ':'. Searches top-level string tokens within the slice.
const char* find_json_value(const char* start, const char* end, const char* key) {
  const size_t key_len = strlen(key);
  const char* p = start;
  while (p < end) {
    if (*p != '"') {
      ++p;
      continue;
    }
    const char* str_start = ++p;
    while (p < end && *p != '"') {
      if (*p == '\\' && p + 1 < end) p += 2;
      else ++p;
    }
    if (p >= end) break;
    const size_t tok_len = static_cast<size_t>(p - str_start);
    ++p;  // past closing quote
    const char* after = skip_ws(p, end);
    if (after < end && *after == ':' && tok_len == key_len &&
        memcmp(str_start, key, key_len) == 0) {
      return skip_ws(after + 1, end);
    }
  }
  return nullptr;
}

bool extract_json_string(const char* start, const char* end, const char* key,
                         char* out, size_t out_cap) {
  if (out == nullptr || out_cap == 0) return false;
  out[0] = '\0';
  const char* val = find_json_value(start, end, key);
  if (val == nullptr || val >= end || *val != '"') return false;
  ++val;
  size_t len = 0;
  while (val < end && *val != '"') {
    if (*val == '\\' && val + 1 < end) ++val;
    if (len + 1 < out_cap) out[len++] = *val;
    ++val;
  }
  if (val >= end || *val != '"') return false;
  out[len] = '\0';
  return true;
}

bool extract_json_uint(const char* start, const char* end, const char* key,
                       uint32_t* out_val) {
  const char* val = find_json_value(start, end, key);
  if (val == nullptr || val >= end || !isdigit(static_cast<unsigned char>(*val))) {
    return false;
  }
  unsigned long v = 0;
  while (val < end && isdigit(static_cast<unsigned char>(*val))) {
    v = v * 10 + static_cast<unsigned long>(*val - '0');
    if (v > 0xFFFFFFFFUL) v = 0xFFFFFFFFUL;
    ++val;
  }
  *out_val = static_cast<uint32_t>(v);
  return true;
}

void copy_cmd_id(char (&dst)[48], const char* src) {
  if (src == nullptr || src[0] == '\0') {
    dst[0] = '\0';
    return;
  }
  snprintf(dst, sizeof(dst), "%s", src);
}

}  // namespace

ActuatorCommand parse_actuator_command(const char* body) {
  ActuatorCommand cmd;
  if (body == nullptr) return cmd;
  const char* end = body + strlen(body);
  const char* val = find_json_value(body, end, "actuator_command");
  if (val == nullptr || val >= end) return cmd;

  if (static_cast<size_t>(end - val) >= 4 && memcmp(val, "null", 4) == 0) {
    cmd.present = false;
    return cmd;
  }

  cmd.present = true;
  if (*val != '{') return cmd;

  // Locate matching '}' respecting quotes so we only inspect this object.
  int depth = 0;
  bool in_str = false;
  const char* obj_end = nullptr;
  for (const char* p = val; p < end; ++p) {
    if (*p == '"' && (p == val || *(p - 1) != '\\')) {
      in_str = !in_str;
    } else if (!in_str) {
      if (*p == '{') depth++;
      else if (*p == '}') {
        depth--;
        if (depth == 0) {
          obj_end = p + 1;
          break;
        }
      }
    }
  }
  if (obj_end == nullptr) return cmd;

  char target[24];
  if (!extract_json_string(val + 1, obj_end - 1, "target", target, sizeof(target))) {
    return cmd;
  }
  if (strcmp(target, "pump") != 0) return cmd;

  char action[16];
  if (!extract_json_string(val + 1, obj_end - 1, "action", action, sizeof(action))) {
    return cmd;
  }
  if (strcmp(action, "ON") == 0) {
    cmd.action = ActuatorAction::On;
  } else if (strcmp(action, "OFF") == 0) {
    cmd.action = ActuatorAction::Off;
  } else {
    return cmd;
  }

  extract_json_string(val + 1, obj_end - 1, "command_id",
                      cmd.command_id, sizeof(cmd.command_id));
  uint32_t ttl = 0;
  if (extract_json_uint(val + 1, obj_end - 1, "ttl_ms", &ttl)) {
    cmd.ttl_ms = ttl;
  }
  cmd.valid = true;
  return cmd;
}

bool PumpController::apply_remote(const ActuatorCommand& cmd, uint32_t now_ms) {
  const bool prev = desired_on;
  if (!cmd.present) {
    if (remote_active) {
      remote_active = false;
      desired_on = false;
    }
    return desired_on != prev;
  }
  if (!cmd.valid) return false;

  if (cmd.action == ActuatorAction::On) {
    uint32_t ttl = cmd.ttl_ms == 0 ? kDefaultLeaseMs : cmd.ttl_ms;
    if (ttl > kMaxLeaseMs) ttl = kMaxLeaseMs;
    desired_on = true;
    remote_active = true;
    manual_override = false;
    lease_expires_ms = now_ms + ttl;
    copy_cmd_id(last_command_id, cmd.command_id);
  } else if (cmd.action == ActuatorAction::Off) {
    desired_on = false;
    remote_active = false;
    manual_override = false;
    lease_expires_ms = now_ms;
    copy_cmd_id(last_command_id, cmd.command_id);
  }
  return desired_on != prev;
}

bool PumpController::tick(uint32_t now_ms) {
  if (!remote_active) return false;
  if (static_cast<int32_t>(now_ms - lease_expires_ms) >= 0) {
    remote_active = false;
    const bool changed = desired_on;
    desired_on = false;
    return changed;
  }
  return false;
}

bool PumpController::toggle_manual() {
  remote_active = false;
  desired_on = !desired_on;
  manual_override = desired_on;
  copy_cmd_id(last_command_id, desired_on ? "serial-manual-on" : "serial-manual-off");
  return desired_on;
}
