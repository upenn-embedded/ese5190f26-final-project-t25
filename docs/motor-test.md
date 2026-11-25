# Motor test

Default: OFF, 60 cues/min, 100% duty, 150 ms pulse.

## Wiring

![Motor driver circuit](../hardware/electronics/motor/motor_driver.png)

Use PD3 / OC2B (J201-4), a 3.0-3.3 V motor supply, and common ground.

## Run

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

Serial: **9600 baud, 8N1, Text/ASCII mode**.

| Command | Action |
| --- | --- |
| `1` / `2` / `3` | 60 / 90 / 120 cues/min |
| `s` / `x` | Start / stop |
| `+` / `-` | Duty +/-10 percentage points (0-100%) |
| `?` | Help and settings |

## LCD pacing

Build with `pio run -e MVPdemo`.
Use A to reach the sixth page, **Pacing**. B short selects 60–180 steps/min in
increments of 10, wrapping to 60; B long (800 ms) toggles start/stop. One vibration
represents one step, with a 150 ms on-time and a rounded interval of
`60000 / steps_per_minute` milliseconds. The default is OFF at 60 steps/min.
This is a target cadence; the actual cadence is measured separately on Live.
Selecting a rate never starts a stopped motor. Changing it while running starts
a fresh cue immediately. Cues continue across page changes and Standalone/PC
switches. Start/rate/duty controls are locked during IMU or FSR calibration, which
stops the motor and does not restart it automatically. PC `1`/`2`/`3` presets and
`s`/`m` start/stop control the same state. `x` also aborts calibration.

The displayed 1–3 Hz rate controls burst spacing. PD3/OC2B and Timer2's approximately
977 Hz PWM carrier are unchanged. Electrical duty is shown separately (0 is muted).
Settings reset on power loss; no PC or UART output is needed for offline pacing.

Native regressions check every rate's interval and 150 ms pulse, stop behavior,
legacy commands, LCD controls, offline output suppression, and calibration interlock.

## MVP acceptance result — passed (25 Nov 2026)

The [motor demonstration](../mvp/assets/video_vibration_motor.mp4) confirms LCD rate
changes, wraparound, and motor start/stop with IMU status and display active.
The operator also confirmed that every vibration was clearly felt in the
direct-perception check, with no missed cues reported.

SRS-04 and HRS-04 pass the revised MVP criteria in the [README](../README.md):
functional rhythm control and clear direct perception using the ERM motor
and IRLB3813 driver. These criteria replace the original 5% timing limit and
randomized nine-of-ten perception protocol for MVP acceptance. Quantitative
PD3 interval-error measurements are optional further characterization.

Supply-rail measurements (HRS-05) and quantitative sensor/logging continuity
checks remain separate system validation items; this motor acceptance result
does not mark those requirements as passed.
