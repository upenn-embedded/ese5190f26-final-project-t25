# Board resources

ATmega328PB Xplained Mini, 16 MHz. Default `merged` acquires motor + eight FSRs + IMU data, with calibration/gait processing on the PC. `sensors` retains the earlier MCU processing without motor control. **All IMU builds use TWI1: move SDA/SCL from PC4/PC5 to PE0/PE1 before flashing.**

| Resource | Assignment | Connection / notes |
| --- | --- | --- |
| PC0-PC3 / ADC0-ADC3 | Left heel, medial forefoot, lateral forefoot, toe | J203-1 to J203-4 |
| PC4-PC5 / ADC4-ADC5 | Right heel, medial forefoot | J203-5 / J203-6; no IMU wires or pull-ups here |
| PE2-PE3 / ADC6-ADC7 | Right lateral forefoot, toe | Grid holes H5 / G5, not header pins |
| PE0 / SDA1, PE1 / SCL1 | IMU TWI1, 100 kHz, address 0x6B | Grid holes J5 / I5 |
| PD0 / RXD0, PD1 / TXD0 | Shared USART0, 250000 baud | J201-1 / J201-2 in `merged`, `sensors`, and `imu_bringup` |
| Timer1 | Shared 1 ms clock | FSR every 10 ms; IMU FIFO at nominal 104 Hz; motor cue timing in `merged` |
| PD3 / OC2B, Timer2 | Motor PWM, 976.56 Hz | J201-4; active in `merged` and `motor_test`, reserved in `sensors` |
| Timer0 | Free in `merged` and `sensors` | Used only by standalone `motor_test` |
| PB2-PB5 / SPI0 | Available for future TFT / Flash | Assign separate chip selects and control pins |

## Integration rules

- `merged_main.c` is the only entry point in `merged`; `sensors_main.c` belongs to `sensors`. Both use one `uart_log.c` USART0 owner and one `timebase.c` Timer1 owner.
- `merged` sends raw IMU `S` and eight-channel FSR `F` records. Calibration, contact detection, gyro-bias correction, and gait durations run in `tools/host_processing.py`. MCU calibration/gait modules are excluded from this build.
- ADC scans are sequential; IMU FIFO sample times are estimated. Align by MCU timestamps, not PC arrival time or sample index. Detection algorithms remain independent.
- `motor_cue.c` schedules 150 ms cues from the Timer1 ISR. The motor starts OFF. `s/m` start/stop cues, `1/2/3` select 60/90/120 cues/min, `+/-` change duty, and `?` reports status. Dashboard calibration requests stop the motor and run on the PC; `x` in a direct serial monitor only stops the motor.
- Sensor reads do not wait for UART buffer space. FSR and IMU unsent records are counted; FSR missed sampling deadlines are counted separately. The UART TX ring has 255 usable bytes. See the [bandwidth budget](dashboard.md#transport-and-processing).
- SPI1 overlaps FSR pins PC0/PC1/PE2/PE3. Use SPI0 for future TFT/Flash. Do not enable QTouch while reading its shared ADC pins.

## Electrical connections

Use common ground. FSR dividers use AVCC (5 V). IMU-side I2C pull-ups must match its I/O voltage (normally 3.3 V), never the FSR rail; verify module level shifting and MCU input-high margin. The driver disables internal 5 V pull-ups on PE0/PE1. Motor switching can still disturb supply rails and IMU readings despite having no pin conflict.

Connect all eight FSR channels before baseline calibration; floating inputs do not provide valid unloaded measurements.

References: [Microchip grid positions](https://onlinedocs.microchip.com/oxy/GUID-FC2A0384-AC9D-45B4-951E-5C0DEFE8B2E9-en-US-5/GUID-9681D286-C4A9-4025-9100-9FF7132C0B0F.html), [pin multiplexing](https://onlinedocs.microchip.com/oxy/GUID-F1D3F9D0-0855-4720-A619-7553CF68EBAA-en-US-2/GUID-D484F96B-ADC0-491B-8247-64E7214563DE.html).

See [combined acquisition](sensors-test.md) and the [capture dashboard](dashboard.md). `merged` and the unchanged `sensors` environment compile with warnings treated as errors. `merged` uses 499 bytes static RAM and 6176 bytes Flash; stack usage and simultaneous operation still require hardware validation.
