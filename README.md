# Scentinel-Firmware

ESP32-C3 firmware for the Scentinel electronic nose. Bring-up foundation:
two ADS1115 channels, MQ acquisition with raw + mV, serial diagnostics, inert
outputs. No Wi-Fi, no HTTP, no ML inference.

Read `PROJECT.md`, `docs/ROADMAP.md`, `docs/DEVICE_PROTOCOL.md`, then
`docs/HARDWARE_REFERENCE.md` (what the sibling project gives us) and
`docs/HARDWARE_MAPPING.md` (evidence register).

## State

Wiring comes from a sibling project (RoNose) on the same PCB, so every value is
`reference_derived`, not measured. MQ-7 on channel A1 is `proposed`. Nothing is
physically verified; the profile says `verified: false` and the banner says so.
Outputs stay inert: no GPIO is configured, no relay or buzzer is driven.

## Build and test

```
pio test -e native     # 15 host tests for the sensor logic
pio run -e esp32c3     # firmware build
pio run -e esp32c3 -t upload
pio device monitor -b 115200
```

`ARDUINO_USB_CDC_ON_BOOT=1` is set in `platformio.ini` because this board needs
USB CDC for the serial monitor. Libraries: `Adafruit ADS1X15`, `DHT sensor
library`.

## Configuration

One file: `hardware.profile.example.json` (schema:
`contracts/hardware.profile.schema.json`, shared with the dashboard repo). Each
block carries a `source`: `physically_verified`, `reference_derived`,
`proposed` or `unconfigured`. `null` keeps a module disabled.

```
python tools/gen_profile.py      # rewrites include/scentinel_profile.h
python tools/check_contracts.py  # shared files, schemas, header drift, actuator gates
```

## Serial interface

| Key | Action |
|---|---|
| `s` | snapshot: per-channel raw/mV/status/source, ADC facts, actuators |
| `i` | I2C scan + per-ADC presence |
| `h` | help |

Every second: a CSV row `uptime_ms,mq2_raw,mq2_mv,mq2_status,...` for all six
sensor keys. Every 10 s: uptime heartbeat.

## Layout

```
include/scentinel_profile.h   generated config (do not edit)
include/scentinel_types.h     status enum, config/reading structs (no Arduino)
include/mq_channel.h          pure acquisition logic
src/core/mq_channel.cpp       code->mV, warm-up, saturation, flatline, proposed label
src/hal/i2c_bus.cpp           bus bring-up, pin re-assert, scan
src/hal/ads1115.cpp           Adafruit_ADS1X15 wrapper, averaging
src/hal/dht_sensor.cpp        DHT11 (compiled out until GPIO configured)
src/hal/actuator.cpp          pump/alarm abstraction, inert by default
src/serial_diag.cpp           diagnostics output
src/main.cpp                  module wiring
test/test_core/               host unit tests
docs/                         hardware reference, mapping, verification, plan, guide
```

## Behaviour worth knowing

- `Adafruit_I2CDevice::begin()` calls `Wire.begin()` with default pins; the
  firmware re-asserts SDA 6 / SCL 7 right after every driver `begin()`.
- Gain is `GAIN_TWOTHIRDS` (+/-6.144 V, 187.5 uV/code). Full scale is scaling
  only; the input limit is the ADC supply, which is unmeasured until `vdd_mv`
  is filled in. Saturation uses `min(vdd, fsr)`.
- Averaging is configurable (default 4) and raw codes are kept, including for
  readings that get rejected as invalid.
- Unpopulated sockets report `unverified`, never `missing`.
- Warm-up is reported for 180 s with detail `warmup_provisional`. A reference
  firmware's 60 s warm-up is not treated as proof of readiness; datasheets ask
  for over 24 h burn-in.
- MQ-7 readings are marked `ok_proposed_mapping` while A1 is unconfirmed. No ppm
  conversion exists anywhere.
