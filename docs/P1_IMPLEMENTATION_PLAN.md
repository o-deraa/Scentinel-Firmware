# P1 implementation plan - hardware bring-up

Phase scope: get from "documented but unverified board" to "every channel
identified, read, and characterised on the bench", with no networking, no
inference and no actuation. P1 ends when the evidence table in
`docs/HARDWARE_VERIFICATION.md` is filled and `hardware.profile.json` is
`verified: true`.

## Current state

| Item | State |
|---|---|
| Firmware foundation | Built, 15 host tests pass, compiles for ESP32-C3 |
| Hardware profile | Reference-derived (RoNose): SDA 6, SCL 7, 0x48/0x49, gain 2/3, 860 SPS, avg 4. `verified: false` |
| I2C | Enabled, pins and level shifter from the reference baseline |
| ADC driver | Adafruit_ADS1X15, two devices, both probed and reported |
| MQ acquisition | 4 channels mapped (mq7 marked proposed), raw + mV, 8 registers visible |
| DHT11 | Compiled out (GPIO unconfigured) |
| Outputs | pump on K1/GPIO10 and alarm on an unknown GPIO; both inert by design |
| Dashboard | Telemetry ingest + Channel Inspector (8 registers, 2 ADCs) |
| Wi-Fi / HTTP / SVM | Not implemented in firmware; dashboard has no model |

## Work breakdown

### M0 - reference baseline (done, no board)

Wiring taken from a sibling project on the same PCB: SDA 6, SCL 7, ADS1115 at
0x48/0x49, gain twothirds, 860 SPS, averaging 4, relay K1 GPIO10 active HIGH via
Q3, LED GPIO8 active LOW, 5 V via J1, 1 s telemetry interval. All recorded as
`reference_derived`. This removes the guessing phase; it does not remove the
confirmation phase.

### M1 - visual and mechanical verification (owner, no power)
- Photograph the board top and bottom; read U1/U2 package markings.
- Trace the SDA/SCL header to the ESP32-C3 pins with a meter (continuity, board unpowered).
- Record socket numbering and which four sockets are populated.
- Record the relay part number, its coil pins, and where the output goes.
- Exit: every `UNRESOLVED` row in `docs/HARDWARE_MAPPING.md` sections 2, 3, 5, 6 has a value or an explicit "cannot determine".

### M2 - power verification (owner, current-limited supply)
- Feed 5 V from a bench supply with a 1 A current limit, no USB.
- Measure the 5 V rail and the 3.3 V rail (if present) at the ADC VDD pin.
- Record idle current, then current with each heater connected.
- Compare against the power budget in `docs/HARDWARE_MAPPING.md` section 6.
- Exit: rails and current within expectation, no part hot to touch, ADC VDD known.

### M3 - I2C identification
- Enter the measured SDA/SCL pins into the profile, `python tools/gen_profile.py`, rebuild.
- Run the scan (`i` over serial). Expect 0x48 and 0x49 if the silkscreen is right.
- Identify the part: package marking from the M1 photo, or the address set, or
  a scope trace of the conversion behaviour. A scan alone proves nothing.
- Exit: `adc_model` known. If the part is not ADS1115, the ADS1115 driver must
  not be enabled - a new driver is a scope change, not an edit.

### M4 - channel mapping
- For each populated socket, briefly expose only that sensor to a safe gas
  source and confirm which ADC address/channel changes.
- Alternatively trace each socket output pin to the ADC input pin by continuity.
- Exit: the table in section 3 of `docs/HARDWARE_MAPPING.md` is complete and
  matches `hardware.profile.json`.

### M5 - acquisition and validity
- First readings in clean air, heaters on, 30 minutes: note baseline per channel.
- Confirm `warming_up` clears, `ok` appears, and `flatline_suspect` behaves.
- Unplug one sensor: expect `missing`/`invalid`, not `ok`; replug and recover.
- DHT11: enter GPIO, confirm a plausible room temperature and humidity, and
  check the value does not track the heaters.
- Exit: serial evidence captured for all four channels plus DHT11.

### M6 - response and recovery
- Safe source only (approved non-toxic sample, small quantity, ventilated).
- Record baseline → exposure → recovery per channel with timestamps.
- Note time to first detectable change and time to return to baseline.
- Exit: the response/recovery numbers appear in the verification doc; the
  limitation for MQ-7 under a fixed 5 V heater is written down.

### M7 - P1 close-out
- `python tools/check_contracts.py` passes.
- `pio test -e native` passes.
- `pio run -e esp32c3` builds.
- `hardware.profile.json` complete, `verified: true`, header regenerated.
- Verification doc evidence table filled with dates and instruments.
- Report written; no commit/push without explicit instruction.

## Firmware module map

| Module | File | Behaviour while unverified |
|---|---|---|
| Hardware configuration | `include/scentinel_profile.h` (generated), `hardware.profile.example.json` | Nulls become -1/0; every consumer stays disabled |
| I2C diagnostics | `src/hal/i2c_bus.cpp` | `begin()` refuses to touch pins; scan prints "skipped" |
| External ADC | `src/hal/ads1115.cpp` | Compiled only when `adc_model == "ads1115"` |
| MQ acquisition | `src/core/mq_channel.cpp` | Reports `unverified`, never a fabricated value |
| DHT11 | `src/hal/dht_sensor.cpp` | Driver not instantiated; no pin write |
| Validity / warm-up | `src/core/mq_channel.cpp` | Warm-up window 180 s provisional; 24 h burn-in documented |
| Serial diagnostics | `src/serial_diag.cpp` | CSV row + `s`/`i`/`h` commands |
| Uptime | `src/main.cpp` heartbeat | Printed every 10 s |
| Actuator | `src/hal/relay.cpp` | Pin stays input; `relay_set()` returns false |

## Deliberate design decisions

- **Status vocabulary is the contract's.** `ok`, `warming_up`, `missing`,
  `invalid`, `unverified`. Saturation, flatline and low-output are `detail`
  strings inside the firmware diagnostics, not new statuses, so the shared
  schema stays untouched across both repositories.
- **An unpopulated socket is `unverified`, not `missing`.** "Missing" is
  reserved for a configured sensor that stops answering.
- **millivolts only.** No ppm conversion, no Rs/Ro calibration, no fabricated
  gas concentration anywhere. Calibration curves are a P6 research question.
- **Warm-up 180 s is a bench convention, not a datasheet value.** Sensors need
  over 24 h before their readings are trustworthy; the 3-minute window only
  stops reporting during heater stabilisation on a cold start.
- **ADS1115 single-shot at 128 SPS, PGA ±4.096 V.** 2 s sampling interval makes
  continuous conversion pointless, and one-shot keeps the input mux explicit.

## Risks

| Risk | Impact | Mitigation |
|---|---|---|
| ADC is 8-bit (PCF8591 class) | mV precision in the contract is unreachable | Identify before writing any conversion; flag as a design change |
| ADC VDD = 5 V, MQ output up to 5 V, ESP32-C3 3.3 V I2C | Level mismatch on SDA/SCL | Check I2C pull-up rail; do not connect until traced |
| MQ-7 fixed 5 V heater | CO channel unusable as calibrated feature | Document limitation; evaluate MQ-7 as trend feature only |
| 500 mA USB supply | Brownout with four heaters | Bench supply ≥1 A, common ground |
| Relay polarity unknown | Coil energized at boot if assumed | Pin stays high-Z; active level required in profile |
| Silkscreen address mistaken for identity | Wrong driver compiled | Model must come from package marking or behaviour |

## Out of scope for P1

Wi-Fi, HTTP telemetry, backend, dashboard, dataset collection, SVM training,
model deployment, alarm policy, actuator commands. Those are P2 onward.
