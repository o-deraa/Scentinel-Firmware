# Reference update report - hardware baseline + Channel Inspector

Date: 2026-12-09. Supersedes the hardware assumptions in `docs/P0_P1_REPORT.md`
(that report's firmware was built against an entirely unverified profile).

## 1. What changed and why

A sibling project (RoNose) runs the same PCB and MCU. Its wiring removes the
guesswork that blocked P1: I2C pins, ADC model, addresses, gain, rate and relay
drive are now known *as reference values*. They are not measurements, so the
profile records each block's evidence level instead of flipping a single
"verified" flag.

The workspace contains **no `References/` folder and no RoNose firmware**. A
search of the project tree and the user profile found nothing named RoNose or
References beyond the two `references/` placeholders in each repo. The values in
this report therefore come from the task brief, which is why they are labelled
`reference_derived` and not "inspected from reference firmware". The ML
restriction is met trivially: there was no reference code to copy, and none was
copied.

## 2. Hardware baseline adopted

| Field | Value |
|---|---|
| SDA / SCL | GPIO6 / GPIO7 |
| Level shifter | Q1/Q2 |
| ADC1 / ADC2 | ADS1115 at 0x48 / 0x49 (both used) |
| Gain | GAIN_TWOTHIRDS, FSR 6144 mV, 187.5 uV/code |
| Data rate | 860 SPS |
| Averaging | 4 conversions/channel (configurable) |
| Sensor mapping | mq2->A0, mq7->A1 (proposed), mq8->A2, mq5->A3 on 0x48 |
| Relay K1 | GPIO10 via Q3, active HIGH, contacts J3 COM/NO |
| LED | GPIO8 active LOW |
| Power in | 5 V via J1 |
| USB CDC on boot | enabled |
| Telemetry interval | 1 s |

**ADC2 discrepancy recorded:** an older description said ADC2 is unused; the
reference firmware drives both. Both are now initialised, probed and reported
independently, and the Channel Inspector shows all eight registers. The current
sensor mapping still uses only 0x48.

## 3. Implementation changes

Firmware (`Scentinel-Firmware`):

- Profile v2: evidence `source` per block, two ADC devices, actuator split into
  `pump` and `alarm`, LED and power blocks, `fsr_mv`.
- `tools/gen_profile.py` emits sources, device table, channel table and the
  actuation authorization flag; `tools/check_contracts.py` grew checks for
  sources, actuator purposes and the authorization flag.
- `src/hal/ads1115.cpp` rewritten on `Adafruit_ADS1X15`, two instances, gain and
  rate from profile, configurable averaging returning raw/min/max/average.
- Pin re-assert after `Adafruit_I2CDevice::begin()` because it calls
  `Wire.begin()` with default pins and would undo GPIO6/GPIO7.
- `src/core/mq_channel.cpp`: keeps raw code, converts with the configured FSR,
  separates the saturation ceiling (`min(vdd, fsr)`) from the gain, labels
  `proposed` mappings, reports `warmup_provisional`.
- `src/hal/actuator.cpp` replaces the single relay helper: pump and alarm are
  separate objects, each inert until GPIO + polarity + confirmed purpose +
  authorization.
- Serial diagnostics: raw/mV/status/source table, ADC facts including VDD
  unknown, CSV with raw and mV for all six keys.

Dashboard (`Scentinel-Dashboard`):

- FastAPI backend: validated ingest with device key, idempotency on
  boot_id+seq, devices, status (honest `no_model`), Channel Inspector, profile.
- Channel Inspector joins the 8 physical registers from the profile with mapped
  sensor mV/status and raw codes from `adc.raw_channels`.
- Shared profile and both schemas copied into the dashboard repo and added to
  the identity check.
- React frontend: one page, 8 registers, source badges, synthetic and stale
  banners, VDD unknown stated explicitly.
- `scripts/simulate.py`: synthetic device for all 8 registers, both ADCs.

Contracts (shared, both repos, identical):

- Telemetry v2: `protocol_version` 2; optional per-channel `raw`; optional `adc`
  block (model/gain/fsr_mv/data_rate_sps/averaging/vdd_mv) and
  `adc.raw_channels` for diagnostics. ML features unchanged: still the four
  `*_mv` values.

## 4. Test results

| Check | Result |
|---|---|
| `pio test -e native` | 15/15 passed |
| `pio run -e esp32c3` | SUCCESS, 0 warnings, flash 317419 B (24.2%), RAM 15556 B (4.7%) |
| `tools/check_contracts.py` | 18/18 checks pass |
| backend `pytest` | 14/14 passed |
| frontend `vitest` | 4/4 passed |
| frontend `npm run build` | tsc + vite build OK |
| live smoke | simulator posted 3 samples to :8010; `/channels` returned 8 registers, 4 mapped, raw+mV present, adc2 unmapped |
| browser check | page rendered 8 rows, source badges, synthetic + stale banners, "input limit unknown" |
| firmware upload | NOT run (no device) |
| hardware measurement | NOT run (no board access) |

Server logs during the browser check showed repeated `200` on
`/devices/scentinel-sim/channels`, so the poll loop and the proxy path are real,
not assumed.

## 5. Assumptions carried

1. Reference values are correct for this board until measured. Any single one
   being wrong is a profile edit, not a code change.
2. The ADS1115 pair is real; a scan plus package marking is still required.
3. MQ-7 on A1 is a proposal. The firmware reads it, labels it
   `ok_proposed_mapping`, and no training may treat it as confirmed.
4. ADC VDD is unknown, so the input ceiling is the FSR and the UI says so.
5. Averaging 4 at 860 SPS is a reference setting, not a validated noise choice.
6. No model exists; detection is `no_model`, never `normal`.

## 6. Unresolved

ADC VDD; socket-to-sensor confirmation; whether A1 is really MQ-7; DHT11 GPIO and
module; buzzer GPIO and whether it exists; relay load and coil voltage; MQ-7
heater drive; measured rails and currents; per-channel clean-air baselines;
chamber geometry; whether the reference's 60 s warm-up has any validity (it is
explicitly not accepted).

## 7. Integration procedure

1. `cd Scentinel-Firmware && python tools/gen_profile.py && pio run -e esp32c3`.
2. `cd Scentinel-Dashboard/backend && ..\.venv\Scripts\python.exe -m uvicorn app.main:app --app-dir . --host 127.0.0.1 --port 8010`.
3. `..\.venv\Scripts\python.exe scripts/simulate.py --url http://127.0.0.1:8010 --count 5`.
4. `cd frontend && npm run dev`, open http://localhost:5173, confirm 8 rows and
   the synthetic banner.
5. Bench: continuity (GPIO6/7, GPIO10), power rails, `i` scan expecting 0x48 and
   0x49, then exposure per socket to confirm the mapping.
6. Record measurements, set `source` to `physically_verified`, rerun
   `tools/check_contracts.py` and rebuild.

## 8. Next action

Confirm the two I2C pins and the ADC VDD on the bench. Everything else in this
slice is already exercised; those two numbers turn the reference baseline into
a verified one and decide whether a 6144 mV full-scale reading can ever be real.
