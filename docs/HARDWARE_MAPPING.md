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

Primary design reference: EasyEDA **Infografis_E-Nose_6_Sensor_ESP32-C3**. All
channel values below are design-derived. Nothing here has been measured on the
board.

**Socket layout (owner-confirmed):**

| Socket | Fitted | ADC | Channel | RL | Notes |
|---|---|---|---|---|---|
| S1 | MQ-2 | ADC1 0x48 | A0 | 10k | populated |
| S2 | MQ-5 | ADC1 0x48 | A1 | 200k | populated |
| S3 | MQ-7 | ADC1 0x48 | A2 | 20k | populated |
| S4 | MQ-8 | ADC1 0x48 | A3 | 10k | populated |
| S5 | empty | ADC2 0x49 | A0 | - | reserved for expansion, not a fault |
| S6 | MQ-135 | ADC2 0x49 | A1 | 10k | monitoring channel, not an SVM feature |

ADC2 **A2 and A3** are routed to the **J4 spare header**, not to a socket.
MQ-138 is not fitted and stays disabled in the profile.

Notes on the mapping:
- S1 to S4 use every ADC1 input. S6 is the only ADC2 socket in use.
- The RL value differs per socket (10k/200k/20k/10k). A swapped sensor changes the
  divider, so treat the RL column as part of the socket identity.
- The ADC rail is **5 V nominal** per the design. `adc.vdd_mv` records 5000 as a
  design value; it has not been measured, so the firmware keeps reporting the
  input limit as unmeasured.
- The logic level of the I2C bus is not documented here; the board has Q1/Q2
  level shifting between the ESP32 and the ADCs.

Evidence levels: every populated channel is `reference_derived`. The socket
placement is `owner_confirmed`. Neither is `physically_verified`.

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
| GPIO | GPIO2 | physically_verified (owner-confirmed) |
| Pull-up / strapping note | ESP32-C3 GPIO2 is a boot strapping pin (must not be held LOW at reset; standard 10k pull-up to 3.3 V on DHT11 module is safe) | datasheet + owner-confirmed |
| Supply | 3.3-5.5 V | datasheet |

The firmware initializes `DHT(2, DHT11)` with a 2 s minimum polling interval, range check (`-10..80 °C`, `0..100 %RH`), and transient retry tolerance.

## 6. Outputs

| Output | Path | Polarity | Purpose | Level |
|---|---|---|---|---|
| pump | K1 via Q3, contacts J3 COM/NO, GPIO10 | active HIGH | sampling pump (linked to collection recording with 10 s fail-safe TTL) | physically_verified (owner-confirmed) |
| alarm | buzzer, GPIO unknown | unknown | buzzer - unverified (remains virtual only) | unconfigured |

The sampling pump on GPIO10 is initialized LOW at boot and authorized via `SCENTINEL_PUMP_ACTUATION_AUTHORIZED`; the buzzer/alarm output remains inert (`SCENTINEL_ACTUATION_AUTHORIZED = 0`).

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
