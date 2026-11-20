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

Full-session recordings can overlap their individual segments and should not be counted as independent trials. In new UI recordings, the file named `session.log` contains only one Start-to-Stop recording, including raw and derived data; `raw_serial.log` contains only received serial lines.
