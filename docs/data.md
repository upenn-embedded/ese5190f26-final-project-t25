# Gait data

The [data folder](../data/) groups recordings by activity or test purpose. Labels are selected manually, not inferred from sensor data.

| Folder | Meaning |
| --- | --- |
| `walk_slow/` | Slow walking |
| `walk_normal/` | Walking at a normal, comfortable pace |
| `walk_fast/` | Fast walking |
| `static_pre/` | Stationary before walking, for checking the resting signal |
| `static_post/` | Stationary after walking, for checking changes in the resting signal |
| `single_leg_stance/` | Single-leg standing, for observing FSR loading |
| `press_test/` | Manual FSR presses, for checking channel response and release |
| `cal/` | IMU gyro-bias or unloaded FSR baseline calibration |
| `stairs_up/` | Walking upstairs |
| `stairs_down/` | Walking downstairs |
| `free/` | Free activity or recordings outside the predefined modes |
| `session/` | Full recordings containing multiple phases; not a single gait mode |

Full-session recordings can overlap their individual segments and should not be counted as independent trials.

## Recorded contents

New UI recordings use `data/<mode>/run_<timestamp>/`. Each `session.log` covers one Start-to-Stop recording. Selecting a mode labels the activity; it does not change the file format or disable event detection.

| File | Contents |
| --- | --- |
| `raw_serial.log` | Received serial lines only; with current `MVPdemo`, raw IMU/FSR readings, MCU-computed results, and device status |
| `session.log` | Received lines, configuration/calibration snapshots, and recording markers; PC-derived results in host or hybrid processing mode |
| `check_report.txt` | Sampling and continuity checks, including gaps and malformed records |
| `metadata.json` | Activity label, serial settings, recording times, and stop reason |

In a session with `MVPdemo`, the data records are:

| Prefix | Meaning |
| --- | --- |
| `S` | IMU sequence number, sample/read timestamps, raw three-axis acceleration and angular velocity, and validity |
| `F` | Sequence number, timestamp, eight logical-position FSR readings (0–1023), calibration validity, contacts and per-foot durations, plus missed-tick/dropped-log counters; values are not calibrated force |
| `B` | Bias-corrected three-axis angular velocity (mdps), timestamp, validity, and calibration ID |
| `G` | Estimated IMU event: toe-off (`TO`), mid-swing peak (`SP`), or heel strike (`HS`), with event time, raw feature value, and confirmation time |
| `P` | IMU cycle-ending timestamp and cycle, stance, and swing durations |
| `HF` | PC-derived FSR readings, calibration validity, left/right contact states, and each foot's latest cycle, stance, and swing durations, plus acquisition counters; used by legacy host mode and new hybrid mode |

Times and durations use milliseconds on the device timebase. For one foot, cycle = contact to next contact; stance = contact to lift-off; swing = lift-off to next contact. IMU results use estimated heel strikes as contacts. Status lines (`#...`) describe configuration, calibration, motor state, and recording/diagnostic information.

After the relevant calibration succeeds, detected IMU events produce `G` records and accepted complete cycles produce `P` records. FSR results in `F` (`HF` for legacy host mode) are valid only when its calibration-valid flag is set; durations start at zero and update after a valid complete cycle.

During stillness, raw sensor recording continues, normally without new IMU events or cycles. FSR contact states can remain active while standing; durations remain zero or retain the previous completed cycle. Standing for 30 s does not itself create a 30 s stance record. Movement or noise can still trigger detections, even with a stationary activity label.

Older recordings follow their firmware's output format: IMU segments contain raw/corrected samples and may include `G`/`P`; FSR bench logs contain four-channel ADC text. The previous MCU-only `merged` identifies `processing=firmware,protocol=gait1`; B/G/P and the extended F results originate on the board and appear in both logs. Legacy raw1 recordings identify `processing=host`; only their session.log contains PC-derived HF/B/G/P. Logical FSR order is heel/medial/lateral/toe per foot; current MVPdemo maps it to physical ADC3/1/2/0/4/5/6/7. Older recordings retain their original ordering.


## Dual-mode recordings (gait2)

Current `MVPdemo` starts Standalone and transmits nothing until PC mode is requested.
The `MVPdemo_dual_imu` configuration uses the same handshake and additionally
reports `#C,imu_mux=0x70,imu_channels=0:1,imu1_cal_cmd=v`. Port 0 keeps the `S`
format. Port 1 emits
`S1,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid` with its own sequence and the same
device clock. Both raw streams are saved to `raw_serial.log` and `session.log`.
`#E1` reports port 1 errors and `imu1_dropped` in `#D` counts port 1 raw records
skipped due to UART queue capacity. Each port has its own MCU calibration and
gait detector. Port 1 uses `#K1`, `B1`, `G1`, and `P1`, with the same fields
as the corresponding port 0 records. PC analysis of port 1 uses its MCU bias
snapshot and produces `HB1`, `HG1`, and `HP1` in the session log.

The new header is `processing=hybrid,protocol=gait2`. MCU B/G/P and extended F records
remain the LCD's authoritative results. In PC mode, existing PC algorithms also run
on received raw S/F data using MCU calibration snapshots. Their outputs are **HB**
(corrected gyro), **HG** (IMU events), **HP** (IMU durations), and **HF** (FSR results).
These are separate optional PC curves and appear only in `session.log`. Raw serial
contains device output only; do not count PC-derived records as additional measurements.

Switching modes preserves on-board calibration and session statistics. Reconnection
starts PC analysis from current samples and snapshots, not from stored offline history.
The MCU does not buffer raw offline recordings. A PC analysis window can therefore
cover less time than the ongoing LCD session. Firmware gait1 and older raw1 recordings
keep their original meanings described above.
