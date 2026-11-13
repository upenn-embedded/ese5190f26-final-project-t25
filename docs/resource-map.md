# Board resources

ATmega328PB Xplained Mini, 16 MHz.

| Resource | Use | Status |
| --- | --- | --- |
| PC0-PC3 / ADC0-ADC3 (J203-1 to J203-4) | Heel, medial forefoot, lateral forefoot, toe FSRs | Implemented; AVCC reference, 125 kHz ADC clock |
| PD1 / TXD0 (J201-2) | UART0 output, 9600 baud, 8N1 | Implemented |
| PD0 / RXD0 (J201-1) | Serial commands | Enabled by motor_test; disabled by fsr_bringup |
| PC4 / SDA0, PC5 / SCL0 | IMU I2C, 100 kHz | README only; source not yet imported |
| Timer1 | IMU 1 ms timebase | README only; not used by FSR firmware |
| PD3 / OC2B (J201-4), Timer2 | Motor PWM, 976.56 Hz | Implemented in motor_test |
| Timer0 | Motor test 1 ms scheduler | Test-only; Timer1 untouched |
| SPI / chip selects | TFT and Flash | Unassigned |
| GPIO | Buttons and LEDs | Unassigned |

Integration: unify FSR's 9600-baud output with the IMU's documented 250000-baud logger; replace the blocking delay with scheduled sampling; preserve Timer1's timebase when adding PWM.
