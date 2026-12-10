# P0 finalisation and P1 readiness report

> Superseded for hardware assumptions by `docs/P1_REFERENCE_UPDATE_REPORT.md`
> (reference baseline + Channel Inspector). Kept for the preflight record.

Date: 2026-12-09
Scope: repository preflight, hardware investigation, P1 firmware foundation,
documentation, verification. No dashboard, no networking, no ML, no upload.

## 1. Executive summary

Both repositories were preflighted and are internally consistent: the shared
protocol documents and telemetry contract are byte-identical, the synthetic
example validates against the schema, and the example profile validates against
a new profile schema. Neither repository has a single commit; both remotes are
empty, so the P0 gate "baseline commit" is not met.

Nothing about the physical board could be verified. The workspace contains the
proposal deck only: no PCB photographs, no schematic, no BOM, no Eagle project,
no datasheet PDFs. The deck's hardware slides are block
diagrams, confirmed by text extraction and OCR. Therefore no GPIO, ADC part
number, channel mapping, heater drive or relay polarity was invented. The
silkscreen addresses 0x48/0x49 remain observations.

A hardware-independent firmware foundation now exists and compiles for the
ESP32-C3 with zero warnings: 12 host unit tests pass, and both the "all values
unverified" and a hypothetical "fully verified" profile compile. Every hardware
module is disabled until its configuration is entered in one JSON profile file,
which is turned into the firmware header by a generator that a consistency
check keeps honest.

P0 is complete except for the commit gate. P1 cannot start on the bench until
the owner produces the board evidence listed in section 9.

## 2. Repository preflight

| Check | Scentinel-Firmware | Scentinel-Dashboard |
|---|---|---|
| Branch | main | main |
| Commits | none | none |
| Working tree | all files untracked | all files untracked |
| Remote | origin = github.com/o-deraa/Scentinel-Firmware.git | origin = github.com/o-deraa/Scentinel-Dashboard.git |
| Remote branches | none (empty repository) | none (empty repository) |
| Upstream | origin/main gone | origin/main gone |
| .gitignore present | yes | yes |

Shared file identity (byte comparison):

| File | Result |
|---|---|
| PROJECT.md | identical |
| docs/ROADMAP.md | identical |
| docs/DEVICE_PROTOCOL.md | identical |
| contracts/telemetry.schema.json | identical |
| contracts/telemetry.synthetic.example.json | identical |
| AGENTS.md | differs only in the first heading line (firmware vs dashboard) |

Documentation present: AGENTS, PROJECT, README, ROADMAP, DEVICE_PROTOCOL in both;
HARDWARE_VERIFICATION and `hardware.profile.example.json` in firmware only
(correct - they are hardware-side); ML_METHODOLOGY in dashboard only (correct).

`.gitignore` now additionally covers local reference PDFs, `secrets.h`,
firmware binaries, `models/` and `datasets/`. `.pio/` was already ignored and is
confirmed ignored.

Interpretation: the two repositories contain the same protocol, but neither has
history. A `git status` clean state does not exist yet, so "preserve existing
user changes" was trivially satisfied - there is nothing committed to preserve.

## 3. Requirements and inconsistencies found

1. **Six-sensor proposal vs four-sensor build.** The proposal deck lists six MQ
   sockets (MQ-2, MQ-5, MQ-7, MQ-8, MQ-135, MQ-138) and the PCB is named
   "E-NOSE 6 MQ V1.0"; `PROJECT.md` and the current hardware state define four
   sensors. Resolution used here: six sockets exist, four are populated, MQ-135
   and MQ-138 are profile entries with `enabled: false`. This is consistent with
   the contract's four `*_mv` keys.
2. **Buzzer vs relay.** The proposal deck describes a buzzer; `PROJECT.md` says
   the relay's purpose is unverified. Firmware treats the relay as a generic
   actuator with unknown load and never initializes its pin.
3. **Class count.** The proposal says eight classes (normal, dupa, rokok, kayu,
   kertas, kain, plastik, daun) in one slide and six in another; `PROJECT.md`
   fixes five reference classes (normal, dupa, rokok, kayu, kain) with kertas,
   daun, plastik optional later. The PROJECT definition governs P1 and is the
   one the telemetry contract assumes.
4. **Prior-work baseline dropped by decision.** The journal supplied earlier is
   excluded: nothing in the firmware, the mapping, the class list or the
   methodology is inherited from it. Consequence: SVM stays as the required
   classifier (from `PROJECT.md`), but preprocessing, split strategy and target
   sensor set now stand on their own justification and will be defined in P6,
   not quoted from a paper. `PROJECT.md` and the dashboard's
   `ML_METHODOLOGY.md` still carry a reference paragraph and a DOI link - those
   are shared/dashboard files and were left untouched pending your decision.
5. **No `references/` folder** existed in either repository, although the P0
   gate claims sources are stored locally. A `references/README.md` now records
   the proposal deck and the decision to exclude the journal; PDFs stay
   untracked.
6. **Protocol contract vs hardware reality.** The telemetry schema expects
   `mq2_mv..mq8_mv` as millivolts, which presumes a known ADC gain and supply.
   With the ADC unidentified and possibly 8-bit, that contract is aspirational,
   not achievable yet. No schema change was made (it is shared and would need
   coordination); the firmware emits mV only when an ADC is configured.
7. **P0 gate "baseline commit".** Not met - no commits exist.

## 4. Verified information

Part-level facts from manufacturer documentation (these are true of the part,
not of this board):

- ESP32-C3: ADC1 has 5 channels on GPIO0..GPIO4; ADC2 has 1 channel on GPIO5 and
  is unavailable while Wi-Fi is enabled. Espressif ESP-IDF ADC documentation.
- MQ-2: heater 5 V +/-0.1, 33 ohm +/-5 %, <800 mW, detection 300-10000 ppm.
- MQ-7: heater 5 V high for 60 s and 1.4 V low for 90 s, 33 ohm, ~350 mW,
  detection 10-500 ppm CO, calibration at the end of the 90 s low phase.
- MQ-8: heater 5 V, 31 ohm +/-5 %, <800 mW, preheat over 24 h, 100-10000 ppm H2.
- ADS1115 family: I2C 0x48 (ADDR=GND), 0x49 (ADDR=VDD), 0x4A (SDA), 0x4B (SCL);
  4 single-ended channels; 16-bit; FSR +/-0.256 to +/-6.144 V; 125 uV/LSB at
  +/-4.096 V; analogue input absolute limit VDD; no identity register, so a bus
  scan cannot distinguish ADS1115 from ADS1015.
- Derived: with Wi-Fi enabled, the ESP32-C3 has at most 5 usable analogue
  channels, so an external ADC is required by the MCU choice - which explains
  why the board has one, but does not identify it.

Board-level verified information: **none**. No measurement was possible.

## 5. Unverified information (blocking)

ADC part numbers and supply voltage; SDA/SCL GPIOs; socket to sensor to ADC
address/channel mapping; DHT11 GPIO, module type and pull-up; relay GPIO,
polarity, coil voltage and load; measured rail voltages and current draw;
MQ output voltage in clean air; whether the ADC inputs can exceed 3.3 V;
chamber dimensions and airflow.

Highest-risk unknowns: the ADC part (an 8-bit part would invalidate millivolt
precision) and the I2C pins (guessing them can drive an unrelated net).

## 6. Files created or modified

Created in `Scentinel-Firmware`:

```
platformio.ini
include/scentinel_types.h
include/scentinel_profile.h        (generated)
include/mq_channel.h
include/i2c_bus.h
include/ads1115.h
include/dht_sensor.h
include/relay.h
include/serial_diag.h
src/main.cpp
src/core/mq_channel.cpp
src/hal/i2c_bus.cpp
src/hal/ads1115.cpp
src/hal/dht_sensor.cpp
src/hal/relay.cpp
src/serial_diag.cpp
test/test_core/test_mq_channel.cpp
tools/gen_profile.py
tools/check_contracts.py
contracts/hardware.profile.schema.json
docs/HARDWARE_MAPPING.md
docs/P1_IMPLEMENTATION_PLAN.md
docs/P1_TESTING_GUIDE.md
docs/P0_P1_REPORT.md               (this file)
references/README.md
```

Modified in `Scentinel-Firmware`: `README.md` (build/test/state),
`docs/HARDWARE_VERIFICATION.md` (evidence levels, datasheet constraints, what
P0 could not inspect), `hardware.profile.example.json` (added `adc` block, `i2c
clock_hz`, MQ-135/MQ-138 as `enabled: false`, notes), `.gitignore`.

Created in `Scentinel-Dashboard`: `references/README.md`. Modified: `.gitignore`
(same additions). No dashboard code, no protocol change.

Untouched shared files: PROJECT.md, docs/ROADMAP.md, docs/DEVICE_PROTOCOL.md,
contracts/telemetry.schema.json, contracts/telemetry.synthetic.example.json.

## 7. Firmware architecture

Single source of truth for wiring is `hardware.profile.example.json`, validated
against `contracts/hardware.profile.schema.json`. `tools/gen_profile.py` renders
it into `include/scentinel_profile.h`; `null` becomes -1/0, which switches the
corresponding module off. `tools/check_contracts.py` fails if the header drifts.

Layering:

- `src/core/mq_channel.cpp` - pure logic, no Arduino: code to mV, status,
  warm-up, saturation, negative code, low-output suspicion, flatline detection.
  This is what the host tests exercise.
- `src/hal/*` - hardware only: I2C bring-up and scan, ADS1115 single-shot
  driver, DHT11 wrapper, relay abstraction.
- `src/serial_diag.cpp` - CSV row every 2 s, snapshot table, I2C scan, help.
- `src/main.cpp` - module wiring, uptime heartbeat, serial command handling.

Behaviour while unverified: no pin is written, no bus is started, no driver is
instantiated, no relay output. Channels report `unverified` with a detail string
(`socket_not_populated`, `adc_mapping_unverified`) instead of a number.

Contract-aligned choices: status vocabulary is exactly the schema's enum;
saturation/flatline/low-output are `detail` strings, not new statuses; missing
or invalid readings are `null`, never 0; millivolts only, no ppm.

## 8. Build and test results

| Check | Result |
|---|---|
| `pio test -e native` | 12/12 passed (2.3 s) |
| `pio run -e esp32c3` (default unverified profile) | SUCCESS, 0 warnings, flash 308063 B (23.5 %), RAM 15328 B (4.7 %) |
| `pio run -e esp32c3` (hypothetical fully verified profile, ADS1115 + DHT + relay enabled) | SUCCESS, 0 warnings, flash 328685 B (25.1 %), RAM 15548 B (4.7 %) |
| `python tools/check_contracts.py` | all 12 checks pass (shared files identical, telemetry example valid, profile valid, header in sync, no .env) |
| Schema negative tests | rejected: `ok` with null value; missing `mq8_mv` key; `source: "mock"`. Accepted: `warming_up` with null value |
| Firmware upload | NOT run (deliberate - no device access, no hardware verification) |
| Hardware tests | NOT run - no device, no schematic, no photos |

Toolchain: PlatformIO Core 6.2.0, espressif32 9.0.0, Arduino framework
4.40000.0, riscv32 toolchain 15.2.0. Host tests on Windows via PIO native env.

## 9. Manual actions required from the project owner

Blocking P1 (in order):

1. Create the baseline commit in both repositories (or say explicitly that you
   want me to), and decide whether the empty remotes should receive it.
2. Produce top and bottom photographs of the PCB with readable IC markings, or
   the Eagle project / schematic.
3. Measure continuity from the I2C header to the ESP32-C3 pins (board unpowered)
   and record SDA/SCL GPIOs.
4. Measure 5 V, 3.3 V, the ADC VDD pin, and idle/loaded current with a
   current-limited bench supply.
5. State which four sockets are populated and with which sensor model, and how
   the MQ-7 heater is driven (fixed 5 V, PWM, or a 1.4 V rail).
6. State the relay's purpose, coil voltage and polarity, and confirm the load
   will not be connected during P1.
7. Confirm DHT11 placement relative to the heaters and whether it is a bare
   4-pin part or a module with a pull-up.
8. Confirm whether external 5 V and USB may be connected at the same time.

Then run `docs/P1_TESTING_GUIDE.md` steps 1-9.

## 10. P0 completion status

Complete: repository inspection, protocol consistency, schema validation,
documentation set, hardware evidence register, references record.

Not complete: baseline commit (no commits exist), and the hardware map is
explicitly unverified. P0 exits on documents and blockers recorded, so the
documentation half is done; the commit is a one-command action that needs your
go-ahead.

## 11. P1 readiness status

Ready off-bench: firmware foundation builds and tests, testing guide exists,
profile pipeline is in place, every hardware module fails safe.

Not ready on-bench: the board has no verified pin, ADC part, channel map or
heater drive. P1 cannot produce evidence until section 9 items 2-6 are supplied.

## 12. Recommended next action

Photograph and continuity-check the board (items 2-3), then run
`docs/P1_TESTING_GUIDE.md` steps 1-3. That single step unblocks the ADC identity,
which decides whether millivolt reporting is even possible. Meanwhile, confirm
whether I should create the baseline commits in both repositories.
