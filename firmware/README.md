# Firmware

Bare-metal C for the ATmega328PB Xplained Mini at 16 MHz. Open the repository root in VS Code with PlatformIO.

| Environment | Source | Function |
| --- | --- | --- |
| `merged` (default) | [merged_main.c](src/merged_main.c), [motor_cue.c](src/motor_cue.c) | Raw eight-FSR + IMU acquisition and motor control; calibration/gait processing on PC |
| `sensors` | [sensors_main.c](src/sensors_main.c) | Earlier eight-FSR + IMU build with MCU calibration/gait processing; IMU on PE0/PE1 |
| `fsr_bringup` | [main.c](src/main.c) | Read four FSR channels and print over UART |
| `fsr_gait` | [fsr_main.c](src/fsr_main.c) | Standalone eight-channel baseline/contact test |
| `motor_test` | [motor_test.c](src/motor_test.c) | Test vibration timing and PWM duty through serial commands; starts OFF |
| `imu_bringup` | [imu_bringup.c](src/imu_bringup.c) | Read LSM6DSO six-axis data at 104 Hz through the sensor FIFO, run stationary gyro-bias calibration (serial command `c`), detect gait events and cycle durations, and log over UART |

Select an environment in PlatformIO to build and upload. For the motor test:

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

`fsr_bringup`, `fsr_gait`, and `motor_test` use 9600 baud; `imu_bringup`, `sensors`, and `merged` use 250000 baud. Each build selects one entry point; drivers are in `src/drivers/`, IMU modules in `src/imu/`, and headers in `include/`. All IMU builds use TWI1 on PE0/PE1. See [combined acquisition](../docs/sensors-test.md).

## Desktop capture

```sh
pio run -e merged -t upload
python -m pip install -r tools/requirements.txt
python tools/gs_dashboard.py
```

Select the port and 250000 baud, connect, calibrate, select a gait mode, and press **Start**. The PC processes raw data; MCU timestamps and motor timing remain on the board. Open multiple IMU/FSR plot windows and control motor cues separately. See the [dashboard guide](../docs/dashboard.md) for controls, bandwidth, and saved files.

Recordings are saved by mode under `data/<mode>/run_<timestamp>/`; [check_capture.py](../tools/check_capture.py) checks each completed recording automatically. See the [data guide](../docs/data.md) for the nine existing log categories and their sources. Close other serial monitors before connecting.

See [motor test instructions](../docs/motor-test.md) and [board resources](../docs/resource-map.md).
