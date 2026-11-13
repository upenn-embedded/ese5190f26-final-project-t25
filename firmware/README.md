# Firmware

Bare-metal C for the ATmega328PB Xplained Mini at 16 MHz. Open the repository root in VS Code with PlatformIO.

| Environment | Source | Function |
| --- | --- | --- |
| `fsr_bringup` (default) | [main.c](src/main.c) | Read four FSR channels and print over UART |
| `motor_test` | [motor_test.c](src/motor_test.c) | Test vibration timing and PWM duty through serial commands; starts OFF |

Select an environment in PlatformIO to build and upload. For the motor test:

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

Both environments use 9600-baud serial communication. Each build selects one entry point; drivers are in `src/drivers/` and headers in `include/`. The subsystems are not yet integrated.

See [motor test instructions](../docs/motor-test.md) and [board resources](../docs/resource-map.md).
