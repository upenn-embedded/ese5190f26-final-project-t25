# Capture dashboard

Install dependencies, build/upload, and open from the repository root:

```powershell
python -m pip install -r tools/requirements.txt
pio run -e MVPdemo -t upload
python tools/gs_dashboard.py
```

Use Python 3.10+ with Tkinter. Close other serial monitors and connect at **250000 baud**.

## Mode switching

The device starts in Standalone: LCD and on-board calculations work without a PC,
and UART TX is off. **Connect** requests PC mode. The **PC mode** and
**Standalone / LCD** buttons explicitly switch modes while the serial port stays open.
The screen's fifth **Mode** page also toggles modes with B. Its long B press selects
Standalone. After a physical Standalone selection, the dashboard stops heartbeats
once the stream has been silent for 2.5 s; it does not force PC mode back on.

The dashboard sends a heartbeat every 0.5 s. Lost heartbeats make the board return
to Standalone after 3 s. Controlled disconnect sends motor OFF and Standalone.
Physical disconnection retains MCU/LCD operation and existing motor state. If USB
is the only power source, removing it also removes power; standalone operation needs
the intended wearable supply. Merely plugging in USB does not enable output without
the application's handshake.

Both modes keep the same MCU calibration, gait calculations, and LCD statistics.
Changing modes does not recalibrate or reset them. PC reconnect obtains current gyro
bias and FSR baseline snapshots. No offline raw logs are stored or replayed.

## Calibration and recording

Keep the IMU still and press **IMU: keep still** (`c`); wait about 8 s for READY.
Unload all eight FSRs and press **FSR: unload both feet** (`f`); wait about 1 s.
The same operations are available on the LCD Sensor and FSR pages using B.
Calibration stops motor cues. **Abort / motor off** (`x`) aborts calibration;
**Motor OFF** (`m`) preserves calibration. Motor start/rate/duty changes are blocked
while calibrating. MCU results, not PC results, drive the LCD.

Select an activity label, duration, and data root. **Start** saves a recording;
**Stop** or a duration limit ends it. Duration 0 is continuous. Switching to
Standalone ends any current PC recording. Preview and data saving remain separate.
Motor controls are separate from recording and use 60/90/120 cues/min, 150 ms pulses,
and duty in 10% steps.
The LCD's sixth **Pacing** page additionally selects 60–180 steps/min in increments
of 10 (one vibration per step): B short changes the rate, B long starts/stops cues.
It uses the same motor state as the PC controls and also works fully offline.
The displayed target is independent of the measured cadence on Live. Changing pages
does not stop cues; calibration stops them and blocks restart/rate changes until done.
The 1–3 Hz cue frequency is separate from the motor driver's approximately 977 Hz PWM.

Original plot names show **MCU results**. Additional **PC corrected gyro**, **PC IMU
gait durations**, **PC FSR contact**, and **PC FSR durations** use the existing PC
algorithms on the received raw stream with device calibration snapshots. This is
additional PC processing; neither result replaces or double-counts the other.
The algorithms remain independent IMU/FSR estimates, not sensor fusion.

FSR positions are left heel/medial/lateral/toe then right heel/medial/lateral/toe.
Physical ADC mapping in `MVPdemo` is **3,1,2,0,4,5,6,7**. Values are ADC counts, not
calibrated force. A floating unconnected sensor can cause zeroing failure.

## Saved records and transport

Each recording creates `data/<mode>/run_<timestamp>/` (or the selected root):

- `raw_serial.log`: received device records only.
- `session.log`: device records, PC-derived records, configuration/calibration snapshots,
  and recording markers.
- `metadata.json`: processing mode (`hybrid` for this build), configuration and recording details.
- `check_report.txt`: automatic sampling/log continuity checks.

New `processing=hybrid,protocol=gait2` device output:

```text
S,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid
F,seq,t_ms,Lheel,Lmed,Llat,Ltoe,Rheel,Rmed,Rlat,Rtoe,cal_valid,contact_L,contact_R,cycle_L,stance_L,swing_L,cycle_R,stance_R,swing_R,skipped_ticks,dropped_logs
B,seq,t_ms,gx_mdps,gy_mdps,gz_mdps,cal_valid,cal_id
G,kind,t_ms,value_raw,detected_ms
P,t_ms,cycle_ms,stance_ms,swing_ms
#D,t_ms=...,imu_dropped=...,tx_dropped=...
```

PC-only `HB/HG/HP` correspond to B/G/P; `HF` is the PC-computed FSR result.
They appear only in `session.log`. Gyro bias arrives in `#K,BIAS`; FSR baselines
in `#FC,BASELINE`. Commands: `p` enters PC mode and requests snapshots; `h` renews
an active PC connection; `l` returns to Standalone. A serial monitor must send
periodic `h` (less than 3 s apart) to keep streaming. Heartbeats alone cannot enable TX.

FSR sampling is 100 Hz, IMU nominally 104 Hz; MCU B output is decimated to about
10 Hz, whereas PC HB can follow each received IMU frame. UART capacity at 250000
baud/8N1 is nominally 25000 bytes/s. Sampling/processing never wait for UART space.
`TX rejected` counts failed enqueue attempts and overlaps FSR dropped output;
`IMU dropped` counts skipped raw S output. Offline suppression does not increase
these counters. A complete PC recording still requires checking for lost lines.

Legacy raw1 host-processing firmware and gait1 MCU-only firmware remain supported;
mode switching is enabled for gait2. For legacy firmware, reset after connection
if its startup header was missed. Tests: `python -m unittest discover -s tools -p "test_*.py"`.
