# Hardware verification checklist - BLOCKING for P1 close-out

Reference-derived values are now in the profile, so P1 is no longer a blank
page: it is a confirmation exercise. Nothing here is physically verified until
a measurement is written down.

Prior observation (P0): "E-NOSE 6 MQ V1.0", six sockets, ADC1 0x48 / ADC2 0x49
silkscreen, I2C header SDA/SCL/GND/3V3, 5 V IN, relay, ESP32-C3 SuperMini. That
record was never re-checked against a photograph - no PCB photo is present in
either repository.

| Item | Value | Level | Evidence (instrument, date, operator) |
|---|---|---|---|
| Socket S1 | MQ-2 | owner_confirmed | project owner, 2026-12; fitted, not measured |
| Socket S2 | MQ-5 | owner_confirmed | project owner, 2026-12 |
| Socket S3 | MQ-7 | owner_confirmed | project owner, 2026-12 |
| Socket S4 | MQ-8 | owner_confirmed | project owner, 2026-12 |
| Socket S5 | reserved, empty | owner_confirmed | ADC2 A0, reservation for expansion, not a fault |
| Socket S6 | MQ-135 | owner_confirmed | monitoring channel, ADC2 A1 |
| S1 RL | 10k | reference_derived | EasyEDA design file |
| S2 RL | 200k | reference_derived | EasyEDA design file |
| S3 RL | 20k | reference_derived | EasyEDA design file |
| S4 RL | 10k | reference_derived | EasyEDA design file |
| S6 RL | 10k | reference_derived | EasyEDA design file |
| J4 spare inputs | ADC2 A2, A3 | reference_derived | EasyEDA design file |
| S1 -> ADC channel | ADC1 A0 | reference_derived | EasyEDA design file, not measured |
| S2 -> ADC channel | ADC1 A1 | reference_derived | EasyEDA design file, not measured |
| S3 -> ADC channel | ADC1 A2 | reference_derived | EasyEDA design file, not measured |
| S4 -> ADC channel | ADC1 A3 | reference_derived | EasyEDA design file, not measured |
| S6 -> ADC channel | ADC2 A1 | reference_derived | EasyEDA design file, not measured |
| Board identity | ESP32-C3 SuperMini | reference_derived | RoNose baseline |
| USB CDC on boot | enabled | reference_derived | build flag; no serial test yet |
| SDA GPIO | 6 | reference_derived | continuity not measured |
| SCL GPIO | 7 | reference_derived | continuity not measured |
| I2C level shifter | Q1/Q2 | reference_derived | not inspected |
| ADC1 part | ADS1115 | reference_derived | package marking not read |
| ADC2 part | ADS1115 | reference_derived | package marking not read |
| ADC1 address 0x48 responds | not tested | - | needs a scan on the board |
| ADC2 address 0x49 responds | not tested | - | needs a scan on the board |
| ADC gain | GAIN_TWOTHIRDS (+/-6.144 V) | reference_derived | 187.5 uV/code |
| ADC data rate | 860 SPS | reference_derived | |
| ADC averaging | 4 conversions/channel | reference_derived | configurable |
| ADC VDD | 5 V nominal | reference_derived | design file; not measured, so the input ceiling stays unverified |
| ADC input limit | VDD (datasheet) | datasheet | must be checked against VDD |
| MQ-2 channel | 0x48 A0 | reference_derived | |
| MQ-5 channel | 0x48 A3 | reference_derived | |
| MQ-8 channel | 0x48 A2 | reference_derived | |
| MQ-7 channel | 0x48 A1 | **proposed** | replaces RoNose's MQ-9 |
| Socket -> sensor map | unknown | unresolved | |
| DHT11 GPIO / wiring | GPIO2 | physically_verified | owner-confirmed, 2026-12 |
| Relay GPIO | 10 via Q3 | physically_verified | owner-confirmed, 2026-12 |
| Relay polarity | active HIGH | physically_verified | owner-confirmed, 2026-12 |
| Relay contacts | J3 COM/NO | reference_derived | |
| Relay load / purpose | sampling pump (collection-linked, 10 s TTL) | physically_verified | owner-confirmed, 2026-12 |
| Buzzer / alarm GPIO | unknown | unconfigured | |
| Status LED | GPIO8 active LOW | reference_derived | not exercised |
| 5 V input | J1 | reference_derived | not measured |
| 5 V / 3.3 V rail voltages | not measured | unresolved | |
| Current, idle / 4 heaters | not measured | unresolved | budget ~560-620 mA at 5 V |
| Chamber geometry / airflow | owner-defined | unresolved | nothing inherited |
| ESP32-C3 internal ADC1 | GPIO0..GPIO4, 5 channels | datasheet | |
| ESP32-C3 internal ADC2 | GPIO5, unusable with Wi-Fi | datasheet | |
| MQ-2 heater | 5 V, 33 ohm, <800 mW | datasheet | |
| MQ-7 heater | 5 V 60 s / 1.4 V 90 s, ~350 mW | datasheet | board drive unknown |
| MQ-8 heater | 5 V, 31 ohm, <800 mW, >24 h preheat | datasheet | |

## Evidence required to close P1

1. Continuity table: GPIO6/GPIO7 to the I2C header, GPIO10 to the relay driver
   input, ADC pins to MQ socket outputs.
2. Power log: 5 V rail, 3.3 V rail, ADC VDD, idle current, heater current.
3. I2C scan log showing 0x48 and 0x49, plus the package marking of U1/U2.
4. Per-channel baseline in clean air: raw code and mV for all eight channels
   (four mapped, four unmapped), with the averaging setting used.
5. Per-channel response and recovery on a safe source, with timestamps.
6. Fault observations: sensor unplugged, ADC input disconnected, bus unplugged.
7. DHT11 reading plus a reference thermometer comparison (after the GPIO is set).
8. Confirmation that no output was energized, and the reason it stayed inert.

Simulator output does not satisfy any row above. A dashboard screenshot proves
the pipeline, not the wiring.

## What the firmware will refuse to do until verified

- Drive any output: purpose is unverified for both pump and alarm, and
  `SCENTINEL_ACTUATION_AUTHORIZED` is 0.
- Read DHT11: the module is compiled out while its GPIO is null.
- Call MQ-7 "CO": the heater cycle is not implemented, and no ppm conversion
  exists anywhere in the firmware.
- Clip a bad reading: raw codes are preserved, invalid values are flagged, and
  missing channels report null rather than zero.
- Claim readiness: the 180 s warm-up is labelled `warmup_provisional`; the
  reference firmware's 60 s is not accepted as evidence of sensor readiness.
### Socket confirmation (new)

Owner-confirmed placement, channels still unmeasured. Record:

1. Photograph of the populated board showing which silkscreen socket holds which
   sensor model; attach it to the evidence column above.
2. Per socket, one stimulation test: with the chamber open, log all four mapped
   channels, stimulate only that socket's inlet, and note which channel moves.
3. Write the observed pair into `hardware.profile.example.json` with
   `"source": "physically_verified"` and set `verified: true` only after all four
   sockets are measured.
4. S5/S6 stay `"reserved": true`, `enabled: false`; report them as unpopulated,
   never as missing sensors.

