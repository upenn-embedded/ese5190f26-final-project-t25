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
| `raw_serial.log` | Received serial lines only; with `merged`, raw IMU/ADC readings and device status |
| `session.log` | Received lines plus PC-derived calibration and gait results, and recording markers |
| `check_report.txt` | Sampling and continuity checks, including gaps and malformed records |
| `metadata.json` | Activity label, serial settings, recording times, and stop reason |

In a `merged` session, the data records are:

| Prefix | Meaning |
| --- | --- |
| `S` | IMU sequence number, sample/read timestamps, raw three-axis acceleration and angular velocity, and validity |
| `F` | Sequence number, timestamp, eight FSR ADC values (0–1023), and missed-tick/dropped-log counters; ADC values are not calibrated force |
| `B` | Bias-corrected three-axis angular velocity (mdps), timestamp, validity, and calibration ID |
| `G` | Estimated IMU event: toe-off (`TO`), mid-swing peak (`SP`), or heel strike (`HS`), with event time, raw feature value, and confirmation time |
| `P` | IMU cycle-ending timestamp and cycle, stance, and swing durations |
| `HF` | FSR readings, calibration validity, left/right contact states, and each foot's latest cycle, stance, and swing durations, plus acquisition counters |

Times and durations use milliseconds on the device timebase. For one foot, cycle = contact to next contact; stance = contact to lift-off; swing = lift-off to next contact. IMU results use estimated heel strikes as contacts. Status lines (`#...`) describe configuration, calibration, motor state, and recording/diagnostic information.

After the relevant calibration succeeds, detected IMU events produce `G` records and accepted complete cycles produce `P` records. FSR results in `HF` are valid only when its calibration-valid flag is set; durations start at zero and update after a valid complete cycle.

During stillness, raw sensor recording continues, normally without new IMU events or cycles. FSR contact states can remain active while standing; durations remain zero or retain the previous completed cycle. Standing for 30 s does not itself create a 30 s stance record. Movement or noise can still trigger detections, even with a stationary activity label.

Older recordings follow their firmware's output format: IMU segments contain raw/corrected samples and may include `G`/`P`; FSR bench logs contain four-channel ADC text. PC-derived results are only in `session.log` for the current `merged` build; older on-board results can also appear in raw or segmented logs.
