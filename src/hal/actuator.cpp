#include "actuator.h"

#include <Arduino.h>

bool Actuator::begin(const ActuatorConfig& cfg, bool authorized) {
  ready_ = false;
  state_ = false;
  level_ = cfg.active_level;

  if (!cfg.enabled) {
    reason_ = "output_unconfigured";
    return false;
  }
  if (cfg.gpio < 0) {
    reason_ = "gpio_unknown";
    return false;
  }
  if (cfg.active_level != 0 && cfg.active_level != 1) {
    reason_ = "polarity_unknown";
    return false;
  }
  if (!cfg.purpose_verified) {
    reason_ = "purpose_unverified";
    return false;  // pin stays high-impedance; nothing is driven
  }
  if (!authorized) {
    reason_ = "actuation_not_authorized";
    return false;
  }

  gpio_ = static_cast<uint8_t>(cfg.gpio);
  pinMode(gpio_, OUTPUT);
  digitalWrite(gpio_, level_ == 1 ? LOW : HIGH);  // drive inactive
  ready_ = true;
  reason_ = "ready";
  return true;
}

bool Actuator::set(bool on) {
  if (!ready_) return false;
  digitalWrite(gpio_, (on == (level_ == 1)) ? HIGH : LOW);
  state_ = on;
  return true;
}
