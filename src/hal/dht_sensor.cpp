#include "dht_sensor.h"

#include "scentinel_profile.h"

#if SCENTINEL_DHT_ENABLED
#include <DHT.h>

namespace {
DHT dht(SCENTINEL_DHT_GPIO, DHT11);
bool ready = false;
}  // namespace

bool dht_begin(uint8_t gpio) {
  if (gpio == 0xFF) return false;
  dht.begin();
  ready = true;
  return true;
}

DhtSample dht_read() {
  DhtSample s;
  if (!ready) return s;
  const float t = dht.readTemperature();
  const float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    s.detail = "read_failed";
    return s;
  }
  s.valid = true;
  s.temperature_c = t;
  s.humidity_rh = h;
  s.detail = "ok";
  return s;
}

#else

// GPIO is unconfigured: the pin is never touched.
bool dht_begin(uint8_t) { return false; }
DhtSample dht_read() { return DhtSample(); }

#endif
