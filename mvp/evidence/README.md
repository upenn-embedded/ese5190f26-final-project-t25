# MVP evidence

The logs behind the numbers in the [MVP Demo section](../../README.md#mvp-demo) of the main README, and the scripts that recompute those numbers from the logs.

## Check the numbers

```sh
python mvp/evidence/check_evidence.py
```

Python 3.8 or later, no extra packages. The script reads the logs listed below and prints the log-based numbers quoted in the requirement tables. The output of the last run is saved in [results.txt](results.txt).

## Files in this folder

| Path | Contents |
| --- | --- |
| [check_evidence.py](check_evidence.py), [results.txt](results.txt) | The check script and its saved output |
| [prototype/gait_detect.py](prototype/gait_detect.py) | The gait detector in Python. [mvp/firmware/gait_detect.c](../firmware/gait_detect.c) is its C port: the same rules and integer thresholds, one frame at a time |
| [prototype/run_detect.py](prototype/run_detect.py) | Runs the detector on a log and writes an event table, a cycle table and a check plot |
| [prototype/compare_firmware.py](prototype/compare_firmware.py) | Compares the `G` and `P` lines sent by the board with the detector run on the same frames |
| [prototype/out/](prototype/out/) | Event tables, cycle tables and check plots for the three metronome logs |
| [make_gait_figures.py](make_gait_figures.py) | Draws the four gait figures of the README (`mvp/assets/gait_fig*.png`) from the metronome logs. Needs numpy and matplotlib |
| [sessions/](sessions/) | Earlier recordings that were not in the repository before |

Check plots (the whole segment, every detected event marked): [60 steps/min](prototype/out/run_20261119_220509_walk_slow_check.png) · [80 steps/min](prototype/out/run_20261119_220509_walk_normal_check.png) · [100 steps/min](prototype/out/run_20261119_220509_walk_fast_check.png).

## Recordings

All walking logs were recorded with the IMU strapped above the left ankle. The board sent every frame over UART at 250000 baud, and the PC capture tool wrote one file per segment (`cal`, `static_pre`, `walk_slow`, ...). Line formats are in the [data guide](../../docs/data.md).

| Date | Build | What was recorded | Files | Used for |
| --- | --- | --- | --- | --- |
| 13 Nov | IMU logger v0.4.0 | Bench tests T1–T6: start-up, 60 s of continuous frames, calibration, calibration rejected after motion, I²C line pulled out and put back | [sprint1/evidence/](../../sprint1/evidence/) | HRS-02 |
| 15 Nov | IMU logger v0.5.1 | Two 20 s slow walks | [sessions/run_20261115_163110/](sessions/run_20261115_163110/) | SRS-02 |
| 17 Nov | IMU logger v0.5.1 | Axis check: the lower leg flexed and extended a few times | [session.log](sessions/run_20261117_205507/session.log) | HRS-02 |
| 19 Nov, 10:54 | IMU logger v0.5.1 | 60 s stationary, 60 s each of slow, normal and fast walking, 60 s stationary | [sessions/run_20261119_105456/](sessions/run_20261119_105456/) | SRS-02 |
| 19 Nov, 11:13 | IMU logger v0.5.1 | 41 s stationary, then 216 s, 146 s and 149 s of slow, normal and fast walking | [sessions/run_20261119_111314/](sessions/run_20261119_111314/) | SRS-02 |
| 19 Nov, 22:05 | IMU logger v0.5.1 | Walking with a metronome at 60, 80 and 100 steps/min, ten straight passes each, with 30 s stationary before and after | [sprint2/evidence/run_20261119_220509/](../../sprint2/evidence/run_20261119_220509/) | SRS-02, SRS-03, SRS-06, HRS-02, HRS-05 |
| 19 Nov, 23:47 | v0.6.1, detector on the board | 30 s stationary and two walking passes, with the board's own `G` and `P` records | [sprint2/evidence/run_20261119_234707/](../../sprint2/evidence/run_20261119_234707/) | SRS-02, SRS-03, SRS-06 |
| Sprint 2 | `fsr_bringup` | Four FSRs on the bench: each pressed once by hand, then single-leg standing on the loose sensors | [press_test.log](../../sprint2/evidence/fsr/press_test.log), [single_leg_stance.log](../../sprint2/evidence/fsr/single_leg_stance.log) | HRS-01 |
| 20 Nov | Shared build v0.6.1 (`merged`) | Four dashboard recordings of 25–30 s: IMU frames and eight ADC channels in one stream, with a check report for each | [data/](../../data/) (`run_20261120_*`) | SRS-06 |
| 24–25 Nov | MVP build | Five videos of the screen: a rejected gyro calibration and the retry, walking with the Live page, FSR zeroing five times, gyro calibration five times, and the 33rd minute of a continuous run | [mvp/assets/](../assets/) (`video_*.mp4`) | SRS-01, SRS-05, HRS-06 |

## Notes on the data

- **Which build.** The logs come from earlier builds (the standalone IMU firmware, `fsr_bringup` and the shared build); the MVP build has been recorded on video only. Its detector, [mvp/firmware/gait_detect.c](../firmware/gait_detect.c), is the v0.6.1 source with counters added for the display. The rules, the thresholds and the `G`/`P` output are unchanged.
- **Two garbled lines.** In the metronome session, two lines ran together 648 s into the capture, during the last stationary segment, so four sequence numbers have no well-formed frame. The 66,718 frames before that line are complete. In `run_20261119_111314/walk_fast.log` one line was cut off and nine frames in a row are missing. The other 11 walking logs have every sequence number.
- **One poor calibration.** In `run_20261119_105456` the leg moved slowly during the calibration, and the bias is 0.3–0.4 °/s off the stationary mean. [check_capture.py](../../tools/check_capture.py) flags it. Gait detection uses the raw `gz` and does not depend on the bias.
- **20 Nov recordings.** All eight ADC channels float between 245 and 708 counts, as open inputs do; a connected, unloaded channel reads 0. These recordings test the data stream, not the insole.
- **Power-up NACK.** The axis-check log starts with one error frame and `#E,ADDR_NACK`: the IMU did not answer the first read, 120 ms after power-up. The driver tried again after 1 s, and valid frames follow from 1.3 s.
- **No video reference yet.** Event times in these logs come from the IMU alone. The metronome checks the cycle length, not the timing of each event.

For the full report on any log (rate, gaps, clipping, calibration quality):

```sh
python tools/check_capture.py sprint2/evidence/run_20261119_220509/cal.log sprint2/evidence/run_20261119_220509/static_pre.log sprint2/evidence/run_20261119_220509/walk_slow.log
```

To write the event tables and check plots again (needs matplotlib), or to compare the board's records with the prototype:

```sh
python mvp/evidence/prototype/run_detect.py sprint2/evidence/run_20261119_220509/walk_slow.log
python mvp/evidence/prototype/compare_firmware.py sprint2/evidence/run_20261119_234707/session.log
```
