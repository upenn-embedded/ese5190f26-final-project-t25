# Board resources

ATmega328PB Xplained Mini, 16 MHz. `MVPdemo` runs the LCD, buttons, motor, eight FSR inputs, and IMU, with calibration and gait processing on the MCU. **All IMU builds use TWI1: SDA/SCL on PE0/PE1.**

| Resource | Assignment | Connection / notes |
| --- | --- | --- |
| PC0-PC3 / ADC0-ADC3 | In `MVPdemo`: left toe, medial forefoot, lateral forefoot, heel | J203-1 to J203-4; logical output stays heel/medial/lateral/toe via ADC3/1/2/0 |
| PC4-PC5 / ADC4-ADC5 | Right heel, medial forefoot | J203-5 / J203-6; no IMU wires or pull-ups here |
| PE2-PE3 / ADC6-ADC7 | Right lateral forefoot, toe | Grid holes H5 / G5, not header pins |
| PE0 / SDA1, PE1 / SCL1 | IMU TWI1, 100 kHz, address 0x6B | Grid holes J5 / I5 |
| PD0 / RXD0, PD1 / TXD0 | Shared USART0, 250000 baud | J201-1 / J201-2 in `MVPdemo`, `sensors`, and `imu_bringup` |
| Timer1 | Shared 1 ms clock and motor cue scheduler | FSR every 10 ms; IMU FIFO at nominal 104 Hz; motor pulses end in the interrupt |
| PD3 / OC2B, Timer2 | Motor PWM, 976.56 Hz | J201-4 to the IRLB3813 driver; 150 ms cue pulses |
| Timer0 | Free in `MVPdemo` and `sensors` | Used only by standalone `motor_test` |
| PB3 / MOSI0, PB5 / SCK0, PB2 / CS | ST7735R TFT, 160×128 | SPI0; PB0 DC, PB1 reset, PD6 backlight |
| PD2 and PB7 | Button A | Active low, internal pull-up; page/rotation |
| PD5 | Button B | Active low, internal pull-up; page-specific action / mode switch / pacing controls |

## Integration rules

- `MVPdemo_main.c` is the only entry point in `MVPdemo`; `sensors_main.c` belongs to `sensors`. Both use one `uart_log.c` USART0 owner and one `timebase.c` Timer1 owner.
- `MVPdemo` includes MCU calibration/contact/gait and incremental LCD modules. It defaults to silent Standalone mode; PC mode adds S/F/B/G/P transmission and existing PC analysis (separate HB/HG/HP/HF). Three seconds without a heartbeat restores Standalone, preserving MCU/LCD state.
- `FSR_SWAP_LEFT_HEEL_TOE=1` applies to `MVPdemo`; other PlatformIO builds retain their original ADC0/1/2/3 left-foot order. Right-foot mapping is unchanged.
- ADC scans are sequential; IMU FIFO sample times are estimated. Align by MCU timestamps, not PC arrival time or sample index. Detection algorithms remain independent.
- `motor_cue.c` schedules 150 ms cues from the Timer1 ISR. The motor starts OFF. On Pacing, B short selects 60–180 steps/min in increments of 10 (wrapping to 60); B long starts/stops cues. PC commands `s/m` start/stop cues, `1/2/3` select 60/90/120 cues/min, `+/-` change duty, and `?` reports status. Commands `c/f` start MCU calibration and stop motor cues; `x` aborts calibration and stops the motor. Starting/changing cues is blocked during calibration.
- Sensor reads and processing do not wait for UART buffer space. Unsent raw IMU frames, rejected line enqueues, FSR dropped output, and FSR missed deadlines are counted. The UART TX ring has 255 usable bytes. See [transport](dashboard.md#saved-records-and-transport).
- SPI1 overlaps FSR pins PC0/PC1/PE2/PE3. TFT now uses SPI0; any future Flash needs an independently assigned chip-select pin. Do not enable QTouch while reading its shared ADC pins.

## Electrical connections

Use common ground. FSR dividers use AVCC (5 V). IMU-side I2C pull-ups must match its I/O voltage (normally 3.3 V), never the FSR rail; verify module level shifting and MCU input-high margin. The driver disables internal 5 V pull-ups on PE0/PE1. Motor switching can still disturb supply rails and IMU readings despite having no pin conflict.

Connect all eight FSR channels before baseline calibration; floating inputs do not provide valid unloaded measurements.

References: [Microchip grid positions](https://onlinedocs.microchip.com/oxy/GUID-FC2A0384-AC9D-45B4-951E-5C0DEFE8B2E9-en-US-5/GUID-9681D286-C4A9-4025-9100-9FF7132C0B0F.html), [pin multiplexing](https://onlinedocs.microchip.com/oxy/GUID-F1D3F9D0-0855-4720-A619-7553CF68EBAA-en-US-2/GUID-D484F96B-ADC0-491B-8247-64E7214563DE.html).

See [combined acquisition](sensors-test.md) and the [capture dashboard](dashboard.md). Builds use warnings as errors. `MVPdemo` uses 1083 bytes of static RAM and 20610 bytes of Flash with the pinned AVR GCC toolchain. Motor controls and direct cue perception pass the revised MVP criteria (see [motor test](motor-test.md)). Stack margin and quantitative acquisition continuity still need measurements on the board; cue-interval error is optional characterization.
