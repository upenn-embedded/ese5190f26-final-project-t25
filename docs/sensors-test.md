# Acquisition environments

Default `MVPdemo` samples eight FSRs at a target 100 Hz and LSM6DSO FIFO data at nominal 104 Hz, with Timer2 motor PWM and a shared Timer1 clock. Calibration, gait calculations and the LCD run on the MCU in both modes. Standalone (default) disables UART TX; PC mode streams data and enables existing PC analysis. See the [dashboard](dashboard.md) for switching and gait2 packets. Sensor fusion is not included.

The earlier `sensors` environment retains MCU calibration/gait processing without motor control. The workflow and 22-field FSR format below describe this comparison build.

## Wiring and run

Move IMU SDA to **PE0 / grid J5**, SCL to **PE1 / grid I5**. ADC0-ADC7 belong to the eight FSRs. Independent `imu_bringup` uses the same new wiring. See the [resource map](resource-map.md) for pin and voltage requirements.

```sh
pio run -e sensors
pio run -e sensors -t upload
python tools/gs_dashboard.py
```

| Command | Action |
| --- | --- |
| `c` | IMU gyro calibration: stay still for about 8 s |
| `f` | FSR baseline calibration: unload both feet for about 1 s; wait for `#FC,state=READY` |
| `x` | Abort calibration |

Use the corresponding UI calibration buttons. Select a mode and use Start/Stop to save and check a recording.

Both sensors continue acquisition during FSR calibration. FSR contact/duration fields are valid only when `cal_valid=1`. `f` resets FSR gait history. A floating input cannot be reliably diagnosed from baseline alone.

For motor + FSR + IMU + LCD, build/upload with `-e MVPdemo` and use the dashboard. Calibration buttons command the MCU and stop the motor. In a serial monitor, send `p` and periodic `h` (less than 3 s apart) to enable PC-mode output; `l` returns to Standalone. Commands `1/2/3` select motor cue rates; `s/m` start/stop cues, `+/-` change duty, and `?` reports status. `x` aborts calibration and stops the motor. `#M` reports run state, cue period, on-time, and duty.

## Logs

IMU `S/B/G/P`, calibration and error formats are retained. FSR adds:

```text
F,seq,t_ms,adc0,adc1,adc2,adc3,adc4,adc5,adc6,adc7,cal_valid,contact_L,contact_R,cycle_L,stance_L,swing_L,cycle_R,stance_R,swing_R,skipped_ticks,dropped_logs
```

ADC values are raw 0-1023 readings; durations/timestamps are milliseconds. Durations retain the last completed cycle. FSR loads/shares remain ADC-count estimates, not calibrated newtons. FSR and IMU gait outputs are independent estimates.

FSR timestamps mark the start of a sequential ADC scan. IMU `t_ms` estimates FIFO sample time; `t_read_ms` records read time. Align by timestamps, not by sample index.

`skipped_ticks` counts missed 10 ms deadlines; `dropped_logs` counts FSR records omitted for insufficient UART space. No fabricated catch-up samples are inserted. The capture tool saves both streams; the checker reports FSR sequence/timing problems, skipped ticks, dropped lines, malformed records, and uncalibrated frames alongside IMU checks. This does not establish gait accuracy.

## Validation

`MVPdemo` and `sensors` compile successfully. The [motor video](../mvp/assets/video_vibration_motor.mp4) demonstrates rate changes with the LCD and IMU status active. Quantitative acquisition testing remains: calibrate both sensors, record at least 60 s with motor OFF and ON, and check both streams for gaps/errors. Compare IMU output with standalone results and measure sensor sampling timing, I2C voltage levels, and sensor response on the assembled board. Motor controls and direct perception have passed the revised MVP criteria; see [motor test](motor-test.md).
