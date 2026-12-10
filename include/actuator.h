#pragma once
#include <stdint.h>

#include "scentinel_types.h"

// Output abstraction. Two independent channels exist by design: the relay on
// K1/J3 is a candidate pump output, and the alarm (buzzer) is a separate output
// whose GPIO is not configured. They must never be treated as one actuator.
//
// An actuator is ready only when: the output exists, its GPIO is known, its
// active level is known, its purpose has been confirmed by the owner, and
// physical actuation is authorized. Until then the pin is left untouched.
class Actuator {
 public:
  bool begin(const ActuatorConfig& cfg, bool authorized);
  bool ready() const { return ready_; }
  bool state() const { return state_; }
  const char* blocked_reason() const { return reason_; }
  bool set(bool on);

 private:
  uint8_t gpio_ = 0;
  int8_t level_ = -1;
  bool ready_ = false;
  bool state_ = false;
  const char* reason_ = "not_initialized";
};
