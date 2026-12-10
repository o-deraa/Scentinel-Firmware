# P1 testing guide - manual hardware bring-up

Read `docs/HARDWARE_MAPPING.md` first. This guide produces evidence; it does not
produce claims. If a step cannot be completed safely, stop and record why.

**Safety rules that apply to every step below**
- Bench supply only, current-limited to 1 A. No USB power while the external 5 V
  is connected, until the input path has been traced.
- No mains load, no relay load, no flammable sample without an approved
  procedure. Nothing in this guide requires the relay to switch anything.
- Never touch the board while the heaters are on; the MQ cans reach uncomfortable
  temperatures within a minute.
- Record what you measured and with which instrument. "Looks fine" is not
  evidence.

## Tools

Multimeter with continuity mode, bench supply (0-5 V, 0-1 A, current limit),
USB cable, PlatformIO install, a safe gas source (approved for the lab: a small
incense stick or an alcohol swab is enough for channel identification), a
ventilated area.

## Step 0 - build the firmware

```
pio run -e esp32c3
pio run -e esp32c3 -t upload
pio device monitor -b 115200
```

Expected on the current profile (reference-derived wiring, nothing measured):

```
profile=enose-v1-ref  verified=NO - reference-derived values in use
i2c: started sda=6 scl=7 src=reference_derived
adc: model=ads1115 gain=twothirds fsr=6144mV sps=860 avg=4
adc adc1 0x48 present src=reference_derived gain=twothirds fsr=6144mV sps=860 avg=4 vdd=unknown (input limit unverified)
adc adc2 0x49 present src=reference_derived gain=twothirds fsr=6144mV sps=860 avg=4 vdd=unknown (input limit unverified)
dht11: disabled (GPIO unconfigured)
actuator pump: inert (purpose_unverified) state=off src=reference_derived
actuator alarm: inert (output_unconfigured) state=off src=unconfigured
uptime_ms,mq2_raw,mq2_mv,mq2_status,...
1000,6638,1245,ok,...
```

The addresses are expected to be `present` only because the board is powered and
wired as the reference says. If `adc1 0x48 ABSENT` appears, the wiring is not
what the reference implies - stop and run the scan before trusting any reading.
If `pump` ever prints `ready`, stop: that would mean the purpose/authorization
gates were bypassed.

With no board attached the same sketch prints `ABSENT` for both ADCs and
`unverified` channels. That is also a correct result.

## Step 1 - unpowered continuity (confirmation, not discovery)

The reference says SDA=GPIO6, SCL=GPIO7, relay=GPIO10. Confirm each, both
directions:

1. Board unplugged. Continuity: I2C header SDA -> GPIO6.
2. Continuity: I2C header SCL -> GPIO7.
3. Continuity: relay driver input (Q3 base/gate side) -> GPIO10.
4. Continuity: each MQ socket output -> ADC input pin (A0..A3 of U1, and U2's
   A0..A3). This turns "signal on channel" into "socket on channel".
5. If any of 1-3 fails, do **not** patch the firmware to match a guess. Record
   the real pin, change the profile, regenerate, rebuild.

Write results into `docs/HARDWARE_MAPPING.md` and flip those blocks to
`physically_verified` only once measured.

## Step 2 - power rails

1. Set the supply to 5.0 V, current limit 1 A, output off.
2. Connect 5 V and GND to the board input. Do not connect USB.
3. Enable the output and watch the current. Expect well under 1 A with the MCU
   running and no heaters; note the value.
4. Measure 5 V at the input, and 3.3 V at the ESP32 3V3 pin and at the ADC VDD
   pin. Record all three. **If the ADC VDD is 5 V, stop and check the I2C pull-up
   rail before connecting the ESP32 to the bus.**
5. Feel for hot parts. Any part too hot to hold is a fault - power off.

## Step 3 - confirm both ADCs

The profile already carries the reference wiring (SDA 6, SCL 7, 0x48, 0x49,
GAIN_TWOTHIRDS, 860 SPS, averaging 4). Nothing to type unless step 1 disagreed.

1. Upload and press `i` in the monitor.
2. Expect two addresses and two present chips:

```
i2c: 2 device(s) responded
  0x48
  0x49
adc adc1 0x48 present src=reference_derived gain=twothirds fsr=6144mV sps=860 avg=4 vdd=unknown (input limit unverified)
adc adc2 0x49 present src=reference_derived ...
note: an address response does not identify the IC
```

3. Only one address? Then the second chip is absent, unpowered, or the MQ
   sockets really are split and one side is not populated. Record which one
   answered; do not "fix" it by disabling a channel in the profile.
4. Read the package marking of U1/U2 with a loupe or a photo. That is the only
   evidence of identity; the scan cannot tell ADS1115 from ADS1015 or PCF8591.
5. Measure the ADC supply at the VDD pin and put the number in
   `adc.vdd_mv`. Then the saturation ceiling stops being a guess: the firmware
   uses `min(vdd, fsr)` and flags a reading above the real input limit.

Expected failure if the pins were wrong: `start FAILED` or zero addresses on a
bus that should have two - and never a plausible reading. A silent wrong answer
is the failure mode to watch for, which is why the scanner prints what it found
instead of a boolean.

## Step 4 - confirm the channel mapping

The profile already maps mq2->A0, mq7->A1 (proposed), mq8->A2, mq5->A3 on 0x48.

1. With heaters on and air stable, note each mapped channel's raw code.
2. Bring a safe source near **one socket** at a time for ~10 s.
3. The channel that moves is that socket's channel. Compare with the table:
   - agrees with reference: record it, mark the sensor block
     `physically_verified`
   - disagrees: record the real channel, edit the profile, regenerate, rebuild.
     Do not edit firmware source to match the board.
4. MQ-7 on A1 stays `proposed` until the exposure test shows a response there
   and you confirm which can is fitted. A responding channel proves a signal,
   not which gas sensor it came from.
5. Also watch the four unmapped channels on 0x49. If one of them moves when a
   sensor is exposed, the mapping is wrong and the physical wiring says so.

## Step 5 - validate each MQ channel

For each channel, in clean air with the heater on:

| Check | Expected | Failure meaning |
|---|---|---|
| `status` after boot | `warming_up` for 180 s, then `ok` | Stuck `warming_up`: uptime or config bug |
| Baseline mV | Non-zero, stable within a few mV | ~0 mV: heater off, open load, or wrong channel |
| Reading at 32767 code | `invalid` / `saturated` | Saturation never detected: FSR or VDD wrong |
| Unplug the sensor | `missing` or `invalid`, never `ok` | Stays `ok`: channel is not actually that sensor |
| Replug | Recovers to `ok` | No recovery: mapping or solder joint problem |
| Same value for 10 samples | `flatline_suspect` appended | No flag: acquisition is not updating |

Record the clean-air baseline per channel. These are the numbers the dashboard
will be compared against later; write them down now.

**MQ-7 note:** with a fixed 5 V heater, the sensor never sees the 1.4 V low
phase the datasheet requires. It will still respond and can be used as a
relative change feature, but do not label the value "CO concentration" or
convert it to ppm. Record the heater drive method you observe.

## Step 6 - DHT11

1. Enter the GPIO found in step 1 into `dht11.gpio`, regenerate, rebuild.
2. `s` in the monitor prints `dht11 t=..C rh=..%`.
3. Compare with a reference thermometer/hygrometer in the same room. DHT11 is
   specified at ±2 °C / ±5 % RH; a plausible number is enough at this stage.
4. Turn the heaters on and watch whether the reading climbs. If it does, the
   sensor is too close to the array - move it and note the distance.

`dht11 - read_failed` means the bit-bang protocol failed: check pull-up,
3-wire vs 4-pin module, and cable length. It does not mean the sensor is dead.

## Step 7 - stability and response

1. Log 30 minutes of clean air at 2 s intervals (capture the serial output to a
   file). Compute min/max/mean per channel; large slow drift is normal for a
   sensor that has not completed its 24 h burn-in.
2. Expose one channel to the approved source for 30 s, then remove it and log
   5 minutes of recovery.
3. Record: time to first change, peak mV, time to return within 5 % of baseline.
4. Repeat for all four sensors. Tables go into `docs/HARDWARE_VERIFICATION.md`.

## Step 8 - fault conditions (evidence that the firmware notices)

| Condition | How to create it | Expected report |
|---|---|---|
| Missing sensor | Pull one sensor out | that channel `missing`/`invalid`, others `ok` |
| Unpopulated socket | Leave S5/S6 empty by design | `unverified`, detail `socket_not_populated` |
| Disconnected | Remove the ADC input wire | `invalid`, detail `low_output_suspect` |
| Saturated | Not reproducible without a suitable source - do not force it | logic is covered by the host unit test, not by the bench |
| Floating input | Disconnect the channel | unstable value or `low_output_suspect`; record which |
| I2C unplugged | Disconnect SDA while running | all mapped channels `missing`, scan fails |

Never create a fault by shorting a rail or by applying a voltage the board was
not designed for. The saturation and negative-code paths are verified by
`pio test -e native`, not by damaging hardware.

## Step 9 - close out

```
pio test -e native
python tools/check_contracts.py
pio run -e esp32c3
```

Then update `docs/HARDWARE_VERIFICATION.md` with each measured value, the
instrument, the date and who measured it. Set `"verified": true` only when every
row in `docs/HARDWARE_MAPPING.md` sections 2-6 is filled.

## What this guide does not prove

- That the readings are chemically meaningful (that is P6, with a calibrated
  reference method).
- That the relay switches the right thing (P9, supervised, after the load is
  identified).
- That any of this survives a network (P2).

## Recording template

```
date:
operator:
instrument:
profile_id:
board photo ref:
5V rail:      V     3.3V rail:      V     ADC VDD:      V
idle current:      mA     with heaters:      mA
SDA gpio:      SCL gpio:      pull-up rail:      V
ADC part:            addresses:       /
channel baselines (clean air, 30 min):
  mq2  mean     mV   min     mV   max     mV
  mq5  mean     mV   min     mV   max     mV
  mq7  mean     mV   min     mV   max     mV
  mq8  mean     mV   min     mV   max     mV
DHT11:      C /      %RH  reference:      C /      %RH
response:  first change     s   peak     mV   recovery     s
```
