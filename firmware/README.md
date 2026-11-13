# Firmware

ATmega328PB Xplained Mini, 16 MHz, bare-metal C. Open the repository root in VS Code with PlatformIO.

| Environment | Entry point | Purpose |
| --- | --- | --- |
| `fsr_bringup` (default) | `src/main.c` | Four FSR channels, UART output, blocking 200 ms delay |
| `motor_test` | `src/motor_test.c` | Motor PWM and timed cues, controlled over UART; starts OFF |

```sh
pio run -e fsr_bringup
pio run -e motor_test
pio run -e motor_test -t upload   # Onboard USB programmer (Windows)
pio device monitor -e motor_test # 9600 baud; select the board port if prompted
```

Select the intended environment before using PlatformIO's **Build** or **Upload** button. The output is `.pio/build/<environment>/firmware.hex`. Uploading either environment replaces the application on the MCU.

```text
firmware/
  include/board_config.h  Board pin/channel and UART settings
  include/adc.h           ADC interface
  include/uart.h          UART interface
  include/motor.h         Motor PWM interface
  src/main.c             FSR test entry point
  src/motor_test.c       Motor test entry point and 1 ms scheduler
  src/drivers/adc.c       ADC implementation
  src/drivers/uart.c      UART TX and optional polled RX
  src/drivers/motor.c     Timer2 / OC2B PWM implementation
```

Each environment's `build_src_filter` selects one entry point and its drivers. When adding a standalone test, add a new environment with an explicit source list. Shared headers stay in `include/`; hardware drivers stay in `src/drivers/`.

See [motor wiring, commands, and checks](../docs/motor-test.md) and [resource assignments](../docs/resource-map.md). IMU, FSR, motor, TFT, and Flash are not yet integrated into one application.

`platformio.ini` defines the build clock; the actual board clock must also be 16 MHz. Building does not change fuses. Reported RAM usage excludes the runtime stack.
