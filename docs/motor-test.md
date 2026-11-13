# Motor bench test

This environment tests the ERM motor through an external MOSFET. It is separate from `fsr_bringup` and starts with the output OFF.

## Wiring

- PD3 / OC2B (J201 pin 4) -> 330 ohm -> IRLB3813 gate.
- 10 kohm from gate to source; source to common ground.
- Motor red wire to regulated 3.0-3.3 V; blue wire to drain.
- Flyback diode across the motor: cathode to red, anode to blue.
- Join MCU ground and motor-supply ground. The GPIO does not power the motor.

Timer2 generates approximately 976.56 Hz PWM. Timer0 provides the test's 1 ms interrupt; Timer1 is untouched. PD3 also has other alternate functions, and Timer2 configuration affects both compare channels: reserve these resources before integration.

References: [ATmega328PB datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/40001906C.pdf), [board digital header](https://onlinedocs.microchip.com/oxy/GUID-FC2A0384-AC9D-45B4-951E-5C0DEFE8B2E9-en-US-5/GUID-F02FE0FA-F708-41D6-82F2-D9FFDC4C0BC2.html), [motor specifications](https://cdn-shop.adafruit.com/product-files/1201/P1012_datasheet.pdf).

## Build and run

Select `motor_test` in PlatformIO, or run from the repository root:

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

Serial settings: 9600 baud, 8N1. Send individual characters through a serial terminal; CR/LF are ignored. For the board's virtual serial port, connect to its mEDBG USB interface. The program enables USART0 RX on PD0 and TX on PD1.

| Command | Action |
| --- | --- |
| `1`, `2`, `3` | Select 60, 90, or 120 cues/min (1000, 667, 500 ms periods) |
| `s` | Start with the selected settings |
| `x` | Stop and drive the output LOW |
| `+`, `-` | Increase/decrease PWM duty by 10 percentage points, 0-100% |
| `?` | Print commands and current settings |

Default: stopped, 60 cues/min, 100% duty, 150 ms pulse. Example: send `2`, then `s` for 90 cues/min; send `-` twice for 80% duty; send `x` to stop. Changing rate while running restarts the cycle. Changing duty affects the current pulse if it is still on.

The 150 ms value in `board_config.h` is a bench-test starting point. Duty is an electrical setting, not measured vibration intensity; low duty may fail to start the motor. At 0% the pin is continuously LOW; at 100% it is HIGH throughout each pulse, with no PWM carrier. PWM pulses are quantized to Timer2's 8-bit resolution.

## Verification on hardware

1. With the motor disconnected, check PD3 is LOW at startup and after `x`.
2. At 100% duty, capture at least 30 pulse intervals for each rate. Check approximately 150 ms HIGH and mean period error within 5% of the nominal target. Clock accuracy depends on the board's actual 16 MHz clock.
3. During pulses at 50% duty, check an approximately 976.56 Hz carrier and 50% high time. Verify 0% produces no pulses and duty commands never exceed 100%.
4. Connect the motor supply, repeat the tests, and record reliable startup and distinct perceived cues. Inspect supply dips and the MOSFET gate waveform.

No hardware pass is implied by compilation. The scheduler runs in the Timer0 ISR so blocking UART status printing does not pause cues. For integration, keep `motor.c` as the PWM driver and move scheduling onto the agreed system timebase; do not copy the test's Timer0 initialization blindly.
