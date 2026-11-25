# Firmware

Bare-metal C for the ATmega328PB Xplained Mini, 16 MHz. The default `MVPdemo`
build includes the LCD, buttons, eight FSRs, IMU, on-board calibration/gait
calculations, and motor control. Open the repository root in PlatformIO.

```sh
pio run -e MVPdemo
pio run -e MVPdemo -t upload
python tools/gs_dashboard.py
```

## Two runtime modes

| Mode | MCU and LCD | UART / PC |
| --- | --- | --- |
| Standalone (power-on default) | Sample, calibrate, detect gait, calculate cycles, refresh LCD, run configured motor cues | TX disabled, queued output discarded; RX listens for an explicit PC handshake |
| PC | Same MCU calculations and LCD | Stream raw data and MCU results; existing PC algorithms additionally produce separate PC results |

Opening the dashboard connection requests PC mode. A heartbeat every 0.5 s keeps
it active. Explicit Standalone selection sends `l`; absence of a heartbeat for
3 s returns the MCU to Standalone. A power-only USB cable does not initiate PC mode.
The UART link does not directly detect the debugger's USB connection; software
handshaking provides this distinction. An already loaded UART byte may finish
when leaving PC mode; queued records are discarded. Offline suppression is not
counted as lost logging.

Mode changes do not reset sensor acquisition, calibration, LCD session statistics,
or gait state. A reconnect sends current calibration/baseline snapshots. The device
does not store raw recordings offline and cannot backfill them later. Physical
unplug/heartbeat timeout does not alter motor state; the dashboard's controlled
disconnect requests motor OFF before returning to Standalone.

## LCD buttons

A short press cycles **Live → Stats → Sensor → FSR → Mode → Pacing**. A long press rotates
the screen 180 degrees. A is PD2 or onboard PB7; B is PD5; debounce 30 ms, long press
800 ms. Screen drawings are incremental, without a full RAM framebuffer.

| Page | B short | B long |
| --- | --- | --- |
| Live / Stats | Start/pause session statistics | Reset session statistics |
| Sensor | Start gyro calibration | Abort active gyro calibration |
| FSR | Zero unloaded FSRs | Abort active FSR zeroing |
| Mode | Toggle Standalone / request PC mode | Select Standalone |
| Pacing | Increase target by 10 steps/min; 180 wraps to 60 | Start/stop vibration cues |

Pacing works in Standalone and PC modes. Each 150 ms vibration cues **one step**;
choose 60–180 steps/min in 10-step increments (1–3 cues/s). The screen shows the
target, cue frequency, electrical duty, and motor ON/OFF state. This sets cadence,
not walking speed in m/s; measured cadence remains on Live. The motor starts OFF
at 60 steps/min after power-on; settings are not saved across power cycles.
Selecting a rate while stopped does not start the motor. A rate change while running
restarts the cue immediately, then uses the new period. Leaving Pacing keeps cues
running so Live can be viewed; return to Pacing and hold B to stop. Calibration
stops the motor and locks both rate and start until it finishes or is aborted;
it does not automatically restart the motor. PC presets (60/90/120) update the same
state and appear on the LCD. Duty 0 is shown as MUTED if cues are enabled.

Cue intervals use Timer1's 1 ms tick, rounded to the nearest millisecond. Timer2's
electrical PWM carrier remains about 977 Hz on PD3/OC2B; selecting cadence changes
the spacing of vibration bursts, not that PWM carrier.

Without a PC sending heartbeats, a physical PC request times out after 3 s.
Sensor calibration is 3 s settling plus 5 s collection. FSR zeroing takes 100 samples
(about 1 s); all eight connected sensors must be unloaded. Calibration stops motor
cues and blocks motor start/rate/duty changes. `c/f/x` retain their serial meanings.
The Live phase is unavailable until gyro calibration succeeds. IMU and FSR gait
detectors remain independent; sensor fusion and physical-force calibration are not added.

## Wiring and scheduling

Logical FSR order is heel/medial/lateral/toe on each foot. `MVPdemo` uses physical
ADC **3,1,2,0,4,5,6,7** (`FSR_SWAP_LEFT_HEEL_TOE=1`). Other PlatformIO environments
retain their earlier channel order. IMU is TWI1 PE0/PE1. TFT ST7735R is SPI0:
MOSI PB3, SCK PB5, CS PB2, DC PB0, RST PB1, backlight PD6. Motor stays PD3/Timer2.

Every mode samples FSRs each 10 ms and drains IMU FIFO independently of UART
capacity. Calibration and gait results are computed before bulk logging. In PC mode,
`imu_dropped` counts skipped raw S records; `tx_dropped` counts failed line enqueues.
FSR records carry their own dropped counter, overlapping the latter. Saturation can
still lose event logs. In Standalone no sample-log formatting or transmission is needed.
Small ADC/raw IMU integers use 16-bit decimal formatting; timestamps/counters stay 32-bit.

Missing FSR ticks break partial cycles and fail active zeroing. Invalid/stale IMU frames
break partial IMU cycles and fail active calibration. Completed biases/baselines remain
available across transient gaps and mode changes.

## Other build environments

| Environment | Purpose |
| --- | --- |
| `sensors` | Earlier MCU sensor processing, no LCD or motor; streams continuously |
| `imu_bringup` | IMU FIFO/calibration/gait test; streams continuously |
| `fsr_gait` | Standalone FSR baseline/contact test |
| `fsr_bringup` | Four-channel raw ADC test |
| `motor_test` | Motor PWM/cue test |

`MVPdemo`, `sensors`, and `imu_bringup` use 250000 baud; other builds use 9600.
The original `mvp/firmware/GaitSenseV4.X` MPLAB project is retained as a reference;
use the PlatformIO `MVPdemo` build for the new runtime modes.

Tests: `python -m unittest discover -s tools -p "test_*.py"`. Native C tests require
GCC (`CC` may specify its executable); they execute the algorithms, UART queue,
mode state machine, motor cue timing, MVPdemo loop, and UI against mocked hardware. AVR builds verify
size/compilation, not hardware timing. See [dashboard](../docs/dashboard.md),
[data](../docs/data.md), and [resource map](../docs/resource-map.md).
