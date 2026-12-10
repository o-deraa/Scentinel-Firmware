# Hardware mapping - evidence register

Every claim carries a level. Details of the reference-derived baseline are in
`docs/HARDWARE_REFERENCE.md`.

| Level | Meaning | Acceptable evidence |
|---|---|---|
| physically_verified | Proven on this unit | meter/scope measurement, recorded date and instrument |
| reference_derived | From a sibling project on the same PCB | RoNose hardware docs/firmware |
| proposed | A plan, not confirmed | stated as a plan in the profile |
| unconfigured | Unknown, absent, or deliberately not used | - |

## 1. Board and MCU

| Item | Value | Level |
|---|---|---|
| Board | ESP32-C3 SuperMini | reference_derived |
| USB CDC on boot | enabled (build flag `ARDUINO_USB_CDC_ON_BOOT=1`) | reference_derived |
| Status LED | GPIO8, active LOW | reference_derived |
| ADC1 (internal) | 5 channels GPIO0..GPIO4, 12-bit | datasheet (Espressif) |
| ADC2 (internal) | GPIO5 only, unusable with Wi-Fi | datasheet (Espressif) |
| Usable internal analog channels with Wi-Fi | 5 | derived |

The internal ADC limit is why the board carries external ADCs: five usable
channels cannot serve six sockets plus anything else once Wi-Fi is on.

## 2. I2C bus

| Item | Value | Level |
|---|---|---|
| SDA | GPIO6 | reference_derived |
| SCL | GPIO7 | reference_derived |
| Clock | 100 kHz | reference_derived |
| Level shifter | Q1/Q2 between the 5 V ADC side and the 3.3 V MCU | reference_derived |
| Pull-ups | unknown value, assumed on the shifter modules | unresolved |

Note for the bench: `Adafruit_I2CDevice::begin()` calls `Wire.begin()` with the
board's default pins, which would undo GPIO6/GPIO7. The firmware re-asserts the
configured pins immediately after every driver `begin()` for this reason. If the
scan finds nothing, check that re-assert before suspecting the hardware.

## 3. External ADC

| Item | Value | Level |
|---|---|---|
| Part | ADS1115 (two devices) | reference_derived |
| ADC1 address | 0x48 | reference_derived + earlier silkscreen |
| ADC2 address | 0x49 (supported, not used by the current mapping) | reference_derived + earlier silkscreen |
| Channels | 4 single-ended each, A0..A3 | datasheet (TI SBAS444E) |
| Gain | `GAIN_TWOTHIRDS`, FSR +/-6.144 V, 187.5 uV per code | reference_derived |
| Data rate | 860 SPS | reference_derived |
| Averaging | 4 conversions per channel, configurable in the profile | reference_derived |
| Supply (VDD) | **not measured** | unresolved |
| Analogue input limit | VDD (VDD + 0.3 V absolute max) | datasheet |
| Identity register | none - a scan cannot distinguish ADS1115 from ADS1015/PCF8591 | datasheet |

Full-scale range and input limit are separate facts. Gain sets the scaling;
VDD sets what the input can physically reach. A reading inside +/-6.144 V can be
impossible if the ADC is supplied from 3.3 V. The firmware uses
`min(vdd_mv, fsr_mv)` as the ceiling once `vdd_mv` is known, and reports the gap
at boot while it is unknown.

**Discrepancy on record:** an earlier hardware description said ADC2 is unused.
The reference firmware drives both ADCs, so both are supported here and both are
probed and reported independently. The current sensor mapping still uses only
0x48.

## 4. Sensor sockets and channels

**Physical socket layout - CONFIRMED by the project owner (2026-12):**

| Socket | Fitted | Status |
|---|---|---|
| S1 | MQ-2 | populated |
| S2 | MQ-5 | populated |
| S3 | MQ-7 | populated |
| S4 | MQ-8 | populated |
| S5 | - | reserved, unpopulated (expansion) |
| S6 | - | reserved, unpopulated (expansion) |

Four sensors exist today. S5/S6 are reserved, **not missing or faulty**: the
firmware and dashboard must report them as unpopulated reservations, never as
failures.

**Socket -> ADC channel - NOT verified.** The earlier channel table came from a
sibling board (RoNose) using the same PCB; it describes which ADC input each
signal used there, not which socket is wired to which input here. Nothing
guarantees S1..S4 map sequentially to A0..A3. All four mapping entries are
therefore downgraded to `proposed`:

| Socket | Sensor | ADC | Channel | Level | Evidence |
|---|---|---|---|---|---|
| S1 | MQ-2 | 0x48 | A0 | proposed | reference channel, socket placement unmeasured |
| S2 | MQ-5 | 0x48 | A3 | proposed | reference channel, socket placement unmeasured |
| S3 | MQ-7 | 0x48 | A1 | proposed | replaces RoNose MQ-9; not confirmed |
| S4 | MQ-8 | 0x48 | A2 | proposed | reference channel, socket placement unmeasured |
| S5 | reserved | - | - | unconfigured | unpopulated, reserved |
| S6 | reserved | - | - | unconfigured | unpopulated, reserved |

How to confirm, with one sensor at a time on the bench: note all four channel
values with the chamber open, stimulate one sensor (breath or a safe source near
its inlet), and see which channel moves. Write the observed socket -> channel
pair into the profile with `source: physically_verified`. Until then, a model
trained on the proposed mapping is a hypothesis, not a calibration.

The profile carries `sockets` (owner-confirmed layout) and per-sensor
`socket_source: owner_confirmed`, separate from the ADC `source`, so the two
evidence levels can never be silently merged.

### MQ heater requirements (datasheet, part-level)

| Sensor | Heater | Resistance | Power | Cycle |
|---|---|---|---|---|
| MQ-2 | 5 V +/-0.1 | 33 ohm +/-5% | <800 mW | continuous |
| MQ-5 | 5 V +/-0.1 | not checked this pass | not checked | continuous |
| MQ-7 | 5 V high / **1.4 V low** | 33 ohm +/-5% | ~350 mW | **60 s high / 90 s low** |
| MQ-8 | 5 V +/-0.1 | 31 ohm +/-5% | <800 mW | continuous, >24 h preheat |

MQ-7 on a fixed 5 V heater cannot follow the datasheet cycle. Until the board's
heater drive is shown to produce the low phase, MQ-7 is a trend feature only -
never "CO concentration", never ppm.

## 5. DHT11

| Item | Value | Level |
|---|---|---|
| GPIO | not configured | unconfigured |
| Module type / pull-up | unknown | unresolved |
| Supply | 3.3-5.5 V | datasheet |

The firmware compiles the DHT module out entirely while the GPIO is null; no pin
is touched.

## 6. Outputs

| Output | Path | Polarity | Purpose | Level |
|---|---|---|---|---|
| pump | K1 via Q3, contacts J3 COM/NO, GPIO10 | active HIGH | pump candidate - **unverified** | reference_derived |
| alarm | buzzer, GPIO unknown | unknown | buzzer - unverified | unconfigured |

Three separate refusals apply before any output can be driven: known GPIO, known
polarity, owner-confirmed purpose, plus `SCENTINEL_ACTUATION_AUTHORIZED`. All
four are unmet, so both outputs stay inert and their pins are never configured.

## 7. Power budget (computed, not measured)

| Load | Current at 5 V | Basis |
|---|---|---|
| 4 MQ heaters | ~560-620 mA | heater resistances above |
| ESP32-C3, radio off | ~25-80 mA | Espressif typical |
| ESP32-C3, Wi-Fi TX peak | ~240 mA | from P2 onward |
| ADS1115 pair | <1 mA | 150 uA each |
| Relay coil | ~70 mA | typical 5 V coil, unverified |

A >=1 A current-limited bench supply is required for four heaters. A 500 mA USB
port is not enough. Do not connect USB and external 5 V together until the input
path is traced.

## 8. Unresolved list

1. ADC VDD voltage (3.3 V or 5 V) and the resulting input ceiling.
2. Socket -> sensor confirmation, including whether A1 is really MQ-7.
3. Continuity confirmation of GPIO6/GPIO7 and GPIO10 (reference values).
4. DHT11 GPIO, module type, pull-up, placement relative to the heaters.
5. Buzzer GPIO and whether a buzzer is fitted at all.
6. Relay load, coil voltage, contact rating.
7. MQ-7 heater drive method.
8. Measured rail voltages, idle current, heater current.
9. MQ output voltage in clean air per channel (baseline).
10. Chamber dimensions and airflow (owner-defined; nothing inherited).

## 9. Promoting a value

1. Measure it; write the number, instrument, date and operator into this file.
2. Change the block's `source` to `physically_verified` in
   `hardware.profile.example.json`; set `verified: true` only when the whole
   board is done.
3. `python tools/gen_profile.py`, rebuild, re-run the testing guide.
4. `tools/check_contracts.py` prevents a "verified" purpose from riding on a
   reference source, and prevents the header from drifting from the profile.
