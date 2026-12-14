# P1 hardware bring-up (Scentinel board)

Scope: get the real board talking, verify the wiring that can be verified without
a calibrated gas rig, and record what is still unknown. The sampling pump relay on
GPIO10 is authorized (`SCENTINEL_PUMP_ACTUATION_AUTHORIZED 1`) and is driven by a
renewable 10 s lease from the backend while a collection session is open; the
buzzer stays inert (`SCENTINEL_ACTUATION_AUTHORIZED 0`). The first pump run belongs
on a bench with the inlet in water, never dry.

The firmware in this repository is a **communication and diagnostics build**.
A successful build proves the code compiles, not that the board is wired
correctly. Nothing below turns a `reference_derived` value into `VERIFIED` unless
you measure it and update the profile yourself.

## 0. What you need

- ESP32-C3 SuperMini, E-NOSE 6 MQ V1.0 PCB, 4 MQ sensors (MQ-2, MQ-5, MQ-7, MQ-8),
  DHT11, USB-C data cable.
- 5 V supply able to deliver at least 1 A (see power section).
- Multimeter. Optional but strongly recommended: USB power meter.
- Laptop with PlatformIO available (`~/.local/bin/pio`).

## 1. Electrical safety and power

Facts that matter before anything is plugged in:

- Each MQ heater draws roughly 150 mA at 5 V (datasheet: 5 V, ~33 ohm heater,
  under 800 mW). Four sensors = ~600 mA continuous, plus the ESP32-C3 (~80 mA
  peak with Wi-Fi) and the relay coil if energized.
- A standard USB 2.0 port (500 mA) is **not** enough for four heaters plus Wi-Fi.
  Use a 5 V / 1.5 A supply on J1, or a powered USB hub. Brownouts show up as
  random resets and as I2C failures, not as a clean error.
- Heaters get hot. Do not touch the sensor cans; do not run unattended on
  flammable surfaces. MQ sensors need >24 h burn-in before readings mean anything
  (MQ-8 datasheet is explicit; MQ-2/MQ-5/MQ-7 recommend the same).
- Never power the heaters from the 3.3 V rail.

Sequence:
1. Board alone on USB, nothing else connected. Confirm it enumerates.
2. Add the 5 V external supply with the heaters connected, USB still attached for
   serial. Common ground between supply and board.
3. Watch for resets when Wi-Fi connects: that is the power budget failing.

Do not connect the relay load yet. Do not connect a buzzer yet.

## 2. Identify the COM port (Windows)

```
pio device list
```

or Device Manager -> Ports (COM & LPT). Expect `USB JTAG/serial debug unit` or
`USB Serial Device (COMx)`. The ESP32-C3 SuperMini uses the native USB CDC; with
"USB CDC On Boot" enabled the same port is the console. If no port appears:
another data cable, another USB port, or hold BOOT while plugging in.

## 3. Configure the hardware profile

The profile is the single source of truth for wiring. Every value carries a
`source`: `reference_derived`, `proposed`, `physically_verified`, `unconfigured`.

1. Edit `hardware.profile.example.json` (or a copy) only with values you have
   actually observed. Changing `sda_gpio` to 6 because the reference says 6 keeps
   `source: reference_derived`; changing it after measuring continuity is
   `physically_verified` and should flip `verified` only when all wiring is
   confirmed.
2. Regenerate the firmware header:

```
python tools/gen_profile.py
```

3. Validate:

```
python tools/check_contracts.py
```

The generator also emits the network macros, so Wi-Fi/backend/device key changes
go through the same file. The actuator sections stay `enabled: false` until you
have a verified GPIO, polarity and purpose.

## 4. ADS1115 connectivity (the first real test)

The PCB carries two I2C ADCs, marked `0x48` and `0x49` on the silkscreen. That
marking is an observation, not proof that both are populated or that ADDR is
strapped as labelled.

Before scanning, confirm the I2C pins are the ones you configured. If the profile
still says SDA 6 / SCL 7 with `reference_derived`, you are testing that hypothesis.

Upload the diagnostics build:

```
pio run -e esp32c3 -t upload --upload-port COM5
pio device monitor -b 115200 --port COM5
```

Then in the monitor:

```
i
```

Expected, if the profile is right:

```
[I2C] scan on SDA=6 SCL=7 @100000 Hz
[I2C] found 0x48
[I2C] found 0x49
```

Interpretation:
- Both found: the bus hypothesis holds, the two ADC boards answer.
- Only 0x48: ADC2 may be unpopulated, mis-strapped, or dead. Do not assume; check
  the board and the ADDR pad.
- Nothing: wrong pins, no power on the ADC boards, missing pull-ups, or a level
  shifter problem (Q1/Q2). Measure SDA/SCL idle voltage: should sit near 3.3 V.
- Garbage/instability: check the 5 V rail under load; MQ heaters cause exactly
  this symptom when the supply sags.

An I2C scan cannot tell an ADS1115 from an ADS1015: both answer 0x48/0x49 with no
ID register. Confirm the part marking on the chip or by reading a known voltage.

## 5. Socket-to-channel mapping

Socket placement is confirmed by the owner and the channel assignment comes from
the EasyEDA design:

| Socket | Sensor | ADC | Channel | RL | Level |
|---|---|---|---|---|---|
| S1 | MQ-2 | 0x48 | A0 | 10k | design |
| S2 | MQ-5 | 0x48 | A1 | 200k | design |
| S3 | MQ-7 | 0x48 | A2 | 20k | design |
| S4 | MQ-8 | 0x48 | A3 | 10k | design |
| S5 | reserved | 0x49 | A0 | - | empty by design |
| S6 | MQ-135 | 0x49 | A1 | 10k | design, monitoring only |

ADC2 A2/A3 go to the J4 spare header. MQ-138 is not fitted.

How to verify without inventing results:
1. The placement is known; the electrical path is not. Check the socket column
   against the physical board before powering sensors.
2. Note all eight register values with the chamber open; ADC2 should show A0 and
   A1 populated and A2/A3 from the spare header.
3. Stimulate one socket at a time and watch which register moves. A mismatch with
   the table means the design file and this board differ; record what you saw.
4. Write the observed value with `source: physically_verified` and set
   `verified: true` only after every socket is measured.

## 6. Sensor installation and orientation

- Sensors are polarized in the sense that the heater and the sensing element sit
  on specific pins; a reversed insertion puts 5 V across the wrong element. Check
  the socket keying before forcing anything.
- The sensing face must be exposed to the chamber volume, not buried in the PCB
  or sealed against it.
- Four of six sockets are used. **An unpopulated socket is not a failure.** The
  firmware reports `absent`/`unconfigured` for a channel with no sensor; the
  dashboard shows it as unmapped, not as an error.
- MQ sensors are not interchangeable between sockets after calibration: keep the
  physical layout fixed once collection starts.

## 7. MQ-7 heater: the one that is not just 5 V

MQ-7 needs a two-phase heater cycle: ~5 V for 60 s (clean), then ~1.4 V for 90 s
(measure), and the datasheet says to calibrate at the end of the low phase. That
is a heater driver, not a firmware PWM detail: the board's heater supply design
is unknown from the available material.

Until verified:
- The firmware does not drive any heater GPIO.
- Treat all MQ-7 readings as `proposed` and do not mix them into a model.
- If you add a heater driver later, it belongs in the profile as a separate
  actuator with its own GPIO, polarity and timing, and it must default to off.

Do not connect MQ-7 to a fixed 5 V rail and call the readings valid.

## 8. DHT11

GPIO2, enabled. The driver polls at most once every 2 s, rejects readings outside
-10..80 C and 0..100 %RH, and tolerates two consecutive transient failures by
serving the cached value for up to 10 s. Beyond that it reports `read_failed` with
status `missing` rather than passing a stale number off as live.

Wiring check: VCC 3.3 V (module) or 5 V (bare sensor with pull-up), DATA to GPIO2
with a 10 k pull-up to 3.3 V, GND common. Bare DHT11 needs the pull-up; most blue
modules include it.

GPIO2 is an ESP32-C3 boot strap, alongside GPIO8 and GPIO9. A module's own pull-up
holds the line high at reset, which is the safe state. A bare sensor with no
pull-up, or a module that holds the line low, sends the chip into the ROM
downloader and the firmware never starts. Do not fight that with resistors: move
DATA to GPIO4 and regenerate the profile.

The profile marks DHT11 `physically_verified`, but nothing in this repository
records the measurement behind it - no instrument, date or operator in
`docs/HARDWARE_MAPPING.md`. Until that entry exists, read it as owner-confirmed.

## 9. Build and upload

```
pio run -e esp32c3                  # compile
pio run -e esp32c3 -t upload --upload-port COM5
pio device monitor -b 115200 --port COM5
pio test -e native                  # host tests, no hardware
```

Host tests never prove hardware. They prove serialisation, buffering, retry and
classification logic.

## 10. Serial commands

| Key | Action |
|---|---|
| `h` | help |
| `s` | snapshot: profile id, per-sensor mV/status, warm-up state, uptime |
| `n` | network: wifi state, backend url (host only), last HTTP status, buffer depth, backoff, TLS mode, last detail |
| `w` | Wi-Fi scan: per-AP channel, RSSI, auth mode |
| `i` | I2C scan |
| `p` | toggle the sampling pump manual override (clears any remote lease) |

Boot output should include the profile id, the firmware version, the sensor map
with sources, `dht11: started`, and one line per actuator: the pump reports `ready`
with `src=physically_verified`, the alarm reports `inert` with
`output_unconfigured`.

## 11. Wi-Fi and LAN backend

In `include/scentinel_secrets.h` (created from the example, gitignored):

```
#define SCENTINEL_WIFI_SSID "..."
#define SCENTINEL_WIFI_PASSWORD "..."
#define SCENTINEL_BACKEND_URL "http://192.168.1.23:8010"
#define SCENTINEL_DEVICE_KEY "..."
```

- Backend URL: the host's LAN IPv4, port 8010 (not 127.0.0.1 — the ESP32 cannot
  reach your loopback).
- Start the backend with `--host 0.0.0.0` and allow it through the firewall
  (docs/LAN_SETUP.md).
- The device key must match `SCENTINEL_DEVICE_KEY` on the backend exactly.
- HTTPS: `SCENTINEL_TLS_CA_PEM` must hold the real root CA that signed the
  tunnel certificate. The firmware refuses to send when the CA is still the
  placeholder and never disables verification.
- TLS needs a correct clock. The firmware starts SNTP (`pool.ntp.org`,
  `time.cloudflare.com`) once Wi-Fi is up and refuses HTTPS until the clock is
  past 2023. Serial status shows `clock=set|unset`; `clock_not_ready` in `n`
  means the NTP request did not complete.
- If the device network blocks UDP/123, HTTPS will keep failing with
  `clock_not_ready` even though Wi-Fi is fine. Allow NTP or set the time from
  another source before expecting TLS to work.

Find the host IP: `ipconfig` -> IPv4 address of the active adapter.

## 12. Expected diagnostic output

Healthy:
```
[NET] wifi connected ssid=... ip=192.168.1.87
[NET] POST /api/v1/devices/enose-01/telemetry -> 200 accepted
[SENS] mq2=412mV ok  mq5=398mV ok  mq7=abs  mq8=370mV ok
[SENS] warmup 42/180 s (provisional)
dht11    t=28.4C rh=61.0%
actuator pump: ready (ready) state=off src=physically_verified
actuator alarm: inert (output_unconfigured) state=off src=unconfigured
```

Pump behaviour: while a collection session is open the backend returns a pump ON
command with a 10 s TTL on every accepted ingest, so the pump stays on only while
samples keep arriving. Closing the session, or ten seconds without a sample, turns
it off. `pump: OFF (lease expired)` is therefore a normal line, not a fault.
`pump: cannot toggle (...)` from `p` means the actuator is not ready and the
parenthesised reason is the actual cause.

Problems and what they mean:
- `401 invalid device key` - key mismatch.
- `422` - payload rejected; look for a schema mismatch (firmware was edited).
- `409` - duplicate or session conflict; duplicate is fine, the firmware treats it
  as success.
- `network_error tls_ca_missing` - HTTPS URL without a CA. Fix the CA, do not
  switch to `setInsecure()`.
- `buffer 6/6` - backend unreachable for a while; samples are being dropped oldest
  first. Those samples are never treated as live afterwards.

## 13. Dashboard: Channel Inspector

Open the Channels tab after the device has sent at least one sample.

- 8 registers = 2 ADCs x 4 channels, always shown.
- Mapped channels show sensor, raw code, mV, status, age.
- Unmapped channels show `unmapped`, which is not an error.
- `saturated` = code at the ceiling; check gain and the actual input voltage.
- `flatline` = no variation; usually a disconnected electrode or a dead sensor.
- `absent` = socket empty; expected with four of six sockets.

The banner tells you whether the source is synthetic or physical, and whether the
sample is stale. A stale sample is never used for a live alarm decision.

## 14. Sensor Response Test

1. Let the sensors warm up (180 s provisional; MQ-8 needs hours).
2. Channels tab -> confirm all four mapped sensors are `ok` and not saturated.
3. Response tab -> pick a sensor, set baseline 10 s, duration 60 s.
4. Start, wait for the baseline window to fill, then bring the stimulus near the
   chamber inlet.
5. Watch baseline mean/sigma, min/max, response delta and recovery.
6. Export CSV. The CSV carries a timestamp per sample and the raw code.

If the baseline sigma is large, fix airflow or power before collecting data:
unstable baselines poison every model trained on them.

## 15. Troubleshooting

| Symptom | First check |
|---|---|
| No COM port | cable is data-capable, BOOT+RESET, another USB port |
| Upload fails at connect | close the serial monitor; hold BOOT during connect |
| Board resets when Wi-Fi joins | 5 V supply current; add bulk capacitance |
| I2C scan empty | SDA/SCL swapped, no ADC power, missing pull-ups, level shifter |
| One ADC missing | ADDR strap, solder joint, that board's VDD |
| Readings drift together | supply sag from heaters, not a sensor problem |
| One channel always 0 | socket empty, or that ADC channel dead |
| One channel saturated | gain too high for the actual input voltage |
| DHT11 always `read_failed` | missing pull-up, DATA not on GPIO2, sensor dead |
| Board enters the ROM downloader with the DHT fitted | GPIO2 strap held low at reset - no pull-up, or move DATA to GPIO4 |
| Pump runs with no recording open | session left open, or the `p` manual override is on (press `p` again) |
| Pump never runs | read the `pump` line: `inert` means a gate, `ready` means no open session |
| 401 from backend | device key mismatch |
| 422 from backend | payload edited without updating the contract |
| Dashboard stale | device lost Wi-Fi; check `n` in serial |

## 16. Verified vs diagnostic-only

| Item | Status after this guide |
|---|---|
| Firmware compiles and runs host tests | verified (software) |
| Serial diagnostics, I2C scan, HTTP client | usable for diagnosis, unverified on this board |
| I2C pins 6/7, addresses 0x48/0x49 | hypothesis until the scan and continuity say otherwise |
| Socket mapping | proposed until one-sensor-moves-one-channel confirms it |
| ADC VDD and input ceiling | unresolved; measure before trusting mV |
| MQ-7 heater drive | unresolved; readings not valid for modelling |
| DHT11 GPIO | GPIO2, enabled; profile says physically_verified, no measurement on record |
| Pump relay GPIO10 | enabled and authorized, 10 s renewable lease, auto-OFF |
| Buzzer | unconfigured, intentionally inert |

Record every measurement you take in `docs/HARDWARE_MAPPING.md` and flip the
profile `source` accordingly. A measurement you did not take stays unverified,
even if the firmware happens to work.
