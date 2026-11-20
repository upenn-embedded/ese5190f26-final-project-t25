# Firmware

Bare-metal C for the ATmega328PB Xplained Mini at 16 MHz. Open the repository root in VS Code with PlatformIO.

| Environment | Source | Function |
| --- | --- | --- |
| `fsr_bringup` (default) | [main.c](src/main.c) | Read four FSR channels and print over UART |
| `motor_test` | [motor_test.c](src/motor_test.c) | Test vibration timing and PWM duty through serial commands; starts OFF |
| `imu_bringup` | [imu_bringup.c](src/imu_bringup.c) | Read LSM6DSO six-axis data at 104 Hz through the sensor FIFO, run stationary gyro-bias calibration (serial command `c`), detect gait events and cycle durations, and log over UART |

Select an environment in PlatformIO to build and upload. For the motor test:

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

`fsr_bringup` and `motor_test` use 9600 baud; `imu_bringup` uses 250000 baud. Each build selects one entry point; drivers are in `src/drivers/`, IMU application modules in `src/imu/`, and headers in `include/`. The subsystems are not yet integrated.

See [motor test instructions](../docs/motor-test.md) and [board resources](../docs/resource-map.md).
