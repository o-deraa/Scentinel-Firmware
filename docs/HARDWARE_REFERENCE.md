# Hardware reference (RoNose) - what it gives Scentinel, and what it does not

Scentinel and a sibling project (RoNose) use the same PCB and MCU. RoNose's
hardware documentation and firmware therefore supply a usable starting map for
this board. That is a *reference*, not a measurement: nothing below has been
checked on the Scentinel unit, and the profile records it as
`reference_derived`.

| Field | Value | Level | Note |
|---|---|---|---|
| PCB | E-NOSE 6 MQ V1.0 | observed | earlier silkscreen observation |
| MCU | ESP32-C3 SuperMini | reference | board marking also seen |
| USB CDC On Boot | enabled | reference | required for the serial monitor to appear |
| I2C SDA | GPIO6 | reference | to be confirmed by continuity |
| I2C SCL | GPIO7 | reference | to be confirmed by continuity |
| I2C level shifter | Q1/Q2 | reference | explains 5 V ADC side vs 3.3 V MCU |
| Relay K1 | GPIO10 via Q3, active HIGH | reference | contacts J3 COM/NO |
| Status LED | GPIO8, active LOW | reference | not driven by P1 firmware |
| Power input | 5 V via J1 | reference | rail current not measured |
| ADC1 | ADS1115 @ 0x48 | reference | matches earlier silkscreen 0x48 |
| ADC2 | ADS1115 @ 0x49 | reference | matches earlier silkscreen 0x49 |
| ADC gain | GAIN_TWOTHIRDS (+/-6.144 V) | reference | 187.5 uV per code |
| ADC data rate | 860 SPS | reference | single-shot per channel |
| Averaging | 4 readings per channel | reference | configurable in the profile |
| Telemetry interval | 1000 ms | reference | firmware `kSampleIntervalMs` |
| Serial baud | 115200 | reference | |
| Library | Adafruit_ADS1X15 | reference | Scentinel uses the same library |

## The ADC2 discrepancy

An earlier hardware description stated that ADC2 is not used. The reference
firmware drives **both** ADS1115 devices. Both readings are now treated as
supported, and the profile lists two devices. This does not mean Scentinel uses
channel space on 0x49: the proposed mapping puts all four sensors on 0x48, and
0x49 stays available, mapped to nothing.

Why the distinction matters: if the firmware only initialised 0x48, a board
where the sockets are actually split across both chips would look half-empty,
and a future re-mapping would need a code change instead of a profile edit.
Both addresses are probed and reported independently, and either one being
absent is visible in the diagnostics instead of hidden behind a single
"ADC ok" line.

## Proposed sensor mapping

All four sensors on ADC1 (0x48), single-ended:

| Sensor | ADC | Channel | Level | Note |
|---|---|---|---|---|
| MQ-2 | 0x48 | A0 (0) | reference | from RoNose |
| MQ-5 | 0x48 | A3 (3) | reference | from RoNose |
| MQ-8 | 0x48 | A2 (2) | reference | from RoNose |
| MQ-7 | 0x48 | A1 (1) | **proposed** | Scentinel's replacement for RoNose's MQ-9 |

MQ-7 is a *proposal*: RoNose's channel A1 carried an MQ-9, and no source states
that an MQ-7 sits there on this board. The firmware reads it and labels the
reading `ok_proposed_mapping` so nobody mistakes it for a confirmed channel.

Physical socket numbers are still unknown. Nothing here says which can is in
which socket, only which ADC channel the signal appears on.

## Full channel table (what the Channel Inspector shows)

| ADC | Address | Channel | Mapped sensor | State |
|---|---|---|---|---|
| adc1 | 0x48 | A0 | mq2 | reference_derived |
| adc1 | 0x48 | A1 | mq7 | proposed |
| adc1 | 0x48 | A2 | mq8 | reference_derived |
| adc1 | 0x48 | A3 | mq5 | reference_derived |
| adc2 | 0x49 | A0 | - | unmapped |
| adc2 | 0x49 | A1 | - | unmapped |
| adc2 | 0x49 | A2 | - | unmapped |
| adc2 | 0x49 | A3 | - | unmapped |

Eight channels exist physically; four are mapped. The dashboard shows all eight,
because an unmapped channel that moves is exactly the evidence needed to correct
the mapping.

## What must not be copied from the reference firmware

RoNose is a **hardware reference only** - bread classification logic, sensor
ratio thresholds, mold detection rules and its own labels are out of scope and
must not appear in Scentinel. Scentinel classifies smoke sources with SVM in the
Python backend. No threshold, ratio or decision rule from RoNose is imported,
because those are its model, not its wiring.

## Separating pump from alarm

Two independent outputs are modelled:

| Output | Physical path | Polarity | Purpose | State |
|---|---|---|---|---|
| pump | K1 via Q3, contacts J3 COM/NO, GPIO10 | active HIGH (reference) | "pump_candidate" - **unverified** | inert |
| alarm | buzzer, GPIO unknown | unknown | "buzzer" - **unverified** | inert |

The relay is not assumed to be the buzzer. The reference board drives a relay
through Q3 with a transistor, which is what a pump or fan load needs; a buzzer
would not need a mains-rated contact. Both outputs stay inert: the actuator
abstraction requires a known GPIO, a known polarity, a *owner-confirmed* purpose
and an explicit authorization flag before it will touch a pin.

## Power and electrical limits

| Item | Value | Level |
|---|---|---|
| Input | 5 V through J1 | reference |
| 4 MQ heaters | ~0.55-0.62 A at 5 V | computed from datasheets |
| ADC supply | not measured | unresolved |
| ADC input limit | min(VDD, FSR) - VDD unknown | unresolved |

Keep these separate, always: `GAIN_TWOTHIRDS` sets **how a code is scaled**
(+/-6.144 V full scale, 187.5 uV/code). It says nothing about **how far the input
may swing**. The ADS1115 analogue input is limited to its own supply
(VDD + 0.3 V absolute max). If the ADC runs at 3.3 V behind the level shifter,
a 4 V reading is inside the configured full scale but impossible in hardware -
and the firmware flags it as saturated once `vdd_mv` is known. With `vdd_mv`
null it falls back to the full-scale ceiling and says so in the boot line.

## Still unresolved

1. ADC VDD (3.3 V or 5 V) - decides the real input ceiling.
2. Which socket holds which sensor, and confirmation that A1 really is MQ-7.
3. DHT11 GPIO, module type, pull-up.
4. Buzzer GPIO (alarm output), and whether a buzzer exists on this board.
5. Relay load: pump, fan or something else; coil voltage.
6. MQ-7 heater drive on this board (fixed 5 V vs low-voltage phase).
7. Measured rail voltages and currents.
8. Whether the 60 s warm-up in the reference firmware is anywhere near enough
   (datasheets ask for >24 h burn-in; Scentinel reports `warming_up` for 180 s
   and labels the detail `warmup_provisional`).

## What this changes for P1

The bench sequence no longer starts from "which pins?". It starts from "confirm
these pins and this map". The first three P1 steps collapse into: continuity
check GPIO6/GPIO7, continuity check J3/K1 to GPIO10, power the board, run the I2C
scan and expect 0x48 and 0x49, then expose one sensor at a time and see which
channel moves. Everything else in `docs/P1_TESTING_GUIDE.md` still applies.
