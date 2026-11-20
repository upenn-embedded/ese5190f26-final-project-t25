# Capture dashboard



## Open the UI

Open the repository root in VS Code, then select **Terminal > New Terminal**. Use Python 3.10+ with Tkinter.

Install dependencies on the first run:

```powershell
python -m pip install -r tools/requirements.txt
```

Open the dashboard:

```powershell
python tools/gs_dashboard.py
```

Close the PlatformIO serial monitor, select the port and **250000 baud**, then click **Connect**. Select a recording mode and click **Start** to save data.

## Firmware upload

After firmware changes, build and upload with PlatformIO:

```sh
pio run -e merged -t upload
```

Default `merged` includes motor + eight FSRs + IMU. The MCU acquires/timestamps raw samples and controls motor timing; the PC handles calibration and gait processing. Keep IMU SDA on **PE0/J5**, SCL on **PE1/I5**; ADC0-7 belong to FSRs. Motor PWM stays on **PD3/J201-4**. See the [resource map](resource-map.md).



## Capture



1. Close other serial monitors. Select the detected port and **250000** baud, then **Connect**. Refresh ports after reconnecting USB. The baud selector must match the firmware; it does not change the MCU configuration.

2. Keep the IMU still and click **IMU: keep still**; wait about 8 s for READY. Unload all eight connected FSRs and click **FSR: unload both feet**; wait about 1 s for READY. The PC computes gyro bias and eight independent ADC baselines. Calibration stops motor cues and fails on missing samples or an interrupted stream. Recalibrate after a board reset or reconnect.

3. Select a recording mode, duration, and data root; the UI shows the mode-specific destination. **Start** saves a labeled segment; **Stop** or the time limit ends it. Duration `0` means continuous recording. The mode is a manual label, not an automatic gait classifier. Raw capture is also available before calibration; gait/contact outputs then remain invalid.

4. Choose a plot and click **Open plot**, or **Open IMU + FSR** for four windows. Each window has channel checkboxes and a 5/10/30/60 s view. Available plots include acceleration (g), angular velocity and bias-corrected gyro (deg/s), eight FSR ADC readings, contact states, and FSR/IMU gait durations (ms). FSR values are ADC counts, not calibrated force.

5. Use **Motor ON/OFF** separately from recording Start/Stop. Rates are 60/90/120 cues/min, each cue lasts 150 ms, and duty changes in 10% steps. Stopping a recording or disconnecting requests motor OFF. **Abort / motor off** also aborts IMU calibration; use **Motor OFF** to preserve it.



Connection enables live preview; only **Start** writes data. Motor controls require `merged`; sensor-only builds retain acquisition/calibration. Reopen or reset the board if startup configuration was missed. UI Stop cannot guarantee motor shutdown after an unplugged data cable; switch off the motor supply if needed.



Calibration failures show the reason next to FAILED: `GAP` (discontinuous sequence or timing), `GYRO_MOTION` (movement during calibration), `NO_DATA` (stream stopped), `IO` (invalid IMU frame), or `ABORT` (cancelled). Equal FIFO-estimated sample timestamps are accepted when sequence numbers are consecutive and MCU read timestamps advance normally.

## Saved output



Each segment creates `data/<mode>/run_<timestamp>/` (or `<selected root>/<mode>/run_<timestamp>/`). See the [data guide](data.md) for categories and copied Sprint 2 evidence:



- `raw_serial.log`: only received serial lines during this recording; no derived samples.

- `session.log`: received serial records plus PC-derived `HF/B/G/P`, configuration/calibration snapshots, and command markers. Host processing is identified by `#C,host_algorithms=...`.

- `metadata.json`: port, baud, mode, start/stop times, and stop reason.

- `check_report.txt`: automatic checks after Stop.



Recording and processing run separately from plotting. Histories and preview queues are bounded; skipped previews do not remove records already received by the file worker. The status bar refreshes once per second: IMU/FSR show received frames per second, while gaps, errors, malformed frames, missed ticks, unsent records, and skipped previews show increases during the displayed interval. RX shows kB/s and link utilization. Reconnecting or resetting the board starts a new interval; original sequence numbers and cumulative counters remain in the logs. Preview gaps can also result from skipped UI updates; check saved logs for actual transport losses. These checks do not establish force calibration or gait accuracy.



## Transport and processing



`merged` uses raw1 records:



```text

S,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid

F,seq,t_ms,adc0,adc1,adc2,adc3,adc4,adc5,adc6,adc7,skipped_ticks,dropped_logs

#D,t_ms=...,imu_dropped=...

```



All eight FSR channels are scanned in each 10 ms frame (100 Hz per channel). IMU runs at nominal 104 Hz. At 250000 baud / 8N1, UART capacity is 25000 bytes/s. With maximum decimal field widths, `S` is 80 bytes including CRLF and `F` is 87: `104*80 + 100*87 = 17020 bytes/s` (68.1%). Status/startup/error records are additional traffic. This budget is not a measured no-loss guarantee; verify counters and timing with all modules running. The 16 MHz USART divider gives exactly 250000 baud nominally; actual clock tolerance still applies. See [Microchip's datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/MCU08/ProductDocuments/DataSheets/40001906C.pdf).



FSR arrays, packet fields, host baselines, and left/right plots all include channels 0-7. There is no reserved-but-unimplemented second foot. `HF` in processed logs has the earlier 22-field FSR layout with PC-calculated validity, contacts, and durations. `B/G/P` are also PC-derived in `merged`. Algorithms use MCU timestamps; PC scheduling does not redefine sampling intervals. Original `sensors`/`imu_bringup` builds retain their MCU algorithms for comparison. Use the dashboard for capture and host processing.



The UI only displays serial data and results derived from it. Before connecting, plots remain empty; disconnecting clears the live plots while saved recordings remain available.



Host regression checks: `python -m unittest discover -s tools -p "test_*.py"`.
