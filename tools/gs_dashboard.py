"""Desktop capture UI. Run: python tools/gs_dashboard.py."""
import argparse
from datetime import datetime
import math
from pathlib import Path
import queue
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure
from serial.tools import list_ports

from capture_data import DataModel, MODES, PLOTS
from capture_io import CaptureWorker


class PlotWindow:
    def __init__(self, app, kind):
        self.app, self.kind = app, kind
        self.window = tk.Toplevel(app.root)
        self.window.title("GaitSense | " + kind)
        self.window.geometry("820x480")
        self.window.protocol("WM_DELETE_WINDOW", self.close)
        bar = ttk.Frame(self.window, padding=8)
        bar.pack(fill="x")
        self.enabled = {}
        keys, unit = PLOTS[kind]
        for key in keys:
            var = tk.BooleanVar(value=True)
            self.enabled[key] = var
            ttk.Checkbutton(bar, text=key, variable=var).pack(side="left", padx=3)
        ttk.Label(bar, text="Window (s)").pack(side="left", padx=(12, 3))
        self.seconds = tk.StringVar(value="10")
        ttk.Combobox(bar, textvariable=self.seconds, values=(5, 10, 30, 60), width=4,
                     state="readonly").pack(side="left")
        self.fig = Figure(figsize=(8, 4), dpi=100, layout="constrained")
        self.ax = self.fig.add_subplot(111)
        self.ax.set(title=kind, xlabel="Device time (s)", ylabel=unit)
        self.ax.grid(alpha=.2)
        self.lines = {key: self.ax.plot([], [], label=key, linewidth=1.2)[0] for key in keys}
        self.ax.legend(loc="upper right", ncol=min(len(keys), 3), fontsize=8)
        self.canvas = FigureCanvasTkAgg(self.fig, self.window)
        self.canvas.get_tk_widget().pack(fill="both", expand=True)
        self.update()

    def update(self):
        if not self.window.winfo_exists():
            return
        histories = self.app.model.series
        latest = max((histories[key][-1][0] for key in self.lines if histories[key]), default=0)
        span = float(self.seconds.get())
        for key, line in self.lines.items():
            visible = self.enabled[key].get()
            line.set_visible(visible)
            points = [(t, value) for t, value in histories[key] if t >= latest-span] if visible else []
            # Limit render cost while retaining every frame in the saved log.
            stride = max(1, len(points)//1200)
            points = points[::stride]
            line.set_data([p[0] for p in points], [p[1] for p in points])
        self.ax.set_xlim(max(0, latest-span), max(span, latest))
        if self.kind.startswith("FSR") and "foot" in self.kind:
            self.ax.set_ylim(-20, 1043)
        elif self.kind == "FSR contact":
            self.ax.set_ylim(-.1, 1.2)
        else:
            self.ax.relim(visible_only=True)
            self.ax.autoscale_view(scalex=False)
        self.canvas.draw_idle()
        self.timer = self.window.after(200, self.update)

    def close(self):
        if hasattr(self, "timer"):
            self.window.after_cancel(self.timer)
        self.app.plots.remove(self)
        self.window.destroy()


class Dashboard:
    def __init__(self, root):
        self.root = root
        self.worker = None
        self.connected = self.recording = self.start_pending = self.closing = False
        self.model = DataModel()
        self.plots = []
        self.background = queue.Queue()
        self.stats_snapshot = {}
        self.stats_token = None
        self.stats_time = time.monotonic()
        root.title("GaitSense | Capture dashboard")
        root.geometry("1040x790")
        root.minsize(920, 730)
        root.protocol("WM_DELETE_WINDOW", self.close)
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure("Title.TLabel", font=("Segoe UI", 20, "bold"))
        style.configure("Accent.TButton", font=("Segoe UI", 11, "bold"), padding=7)
        outer = ttk.Frame(root, padding=16)
        outer.pack(fill="both", expand=True)
        ttk.Label(outer, text="GaitSense", style="Title.TLabel").pack(anchor="w")
        ttk.Label(outer, text="FSR + IMU + motor  |  Connect to preview. Start to save a labeled recording.").pack(anchor="w", pady=(0, 12))

        connection = ttk.LabelFrame(outer, text="Connection", padding=10)
        connection.pack(fill="x", pady=4)
        self.port = tk.StringVar()
        self.port_box = ttk.Combobox(connection, textvariable=self.port, width=46, state="readonly")
        self.port_box.grid(row=0, column=0, padx=4)
        self.refresh_button = ttk.Button(connection, text="Refresh ports", command=self.refresh_ports)
        self.refresh_button.grid(row=0, column=1, padx=4)
        ttk.Label(connection, text="Baud").grid(row=0, column=2, padx=4)
        self.baud = tk.StringVar(value="250000")
        self.baud_box = ttk.Combobox(connection, textvariable=self.baud, values=(9600, 115200, 250000), width=10)
        self.baud_box.grid(row=0, column=3, padx=4)
        self.connect_button = ttk.Button(connection, text="Connect", command=self.toggle_connection)
        self.connect_button.grid(row=0, column=4, padx=8)
        ttk.Label(connection, text="MVPdemo firmware uses 250000 baud. Selecting another value does not reconfigure the board.").grid(row=1, column=0, columnspan=5, sticky="w", pady=(7, 0))

        modes = ttk.Frame(outer)
        modes.pack(fill="x", pady=4)
        self.pc_mode_button = ttk.Button(modes, text="PC mode", command=lambda: self.switch_mode(True))
        self.pc_mode_button.pack(side="left", padx=4)
        self.offline_mode_button = ttk.Button(modes, text="Standalone / LCD", command=lambda: self.switch_mode(False))
        self.offline_mode_button.pack(side="left", padx=4)
        self.device_mode = tk.StringVar(value="Connect to enter PC mode; the LCD also works offline.")
        ttk.Label(modes, textvariable=self.device_mode).pack(side="left", padx=8)

        record = ttk.LabelFrame(outer, text="Recording", padding=10)
        record.pack(fill="x", pady=4)
        ttk.Label(record, text="Gait mode").grid(row=0, column=0, sticky="w")
        self.mode = tk.StringVar(value="walk_normal")
        self.mode_box = ttk.Combobox(record, textvariable=self.mode, values=MODES, state="readonly", width=18)
        self.mode_box.grid(row=0, column=1, padx=8)
        ttk.Label(record, text="Duration (s; 0 = continuous)").grid(row=0, column=2)
        self.duration = tk.StringVar(value="30")
        self.duration_entry = ttk.Entry(record, textvariable=self.duration, width=8)
        self.duration_entry.grid(row=0, column=3, padx=8)
        self.start_button = ttk.Button(record, text="Start", style="Accent.TButton", command=self.start)
        self.start_button.grid(row=0, column=4, padx=5)
        self.stop_button = ttk.Button(record, text="Stop", command=self.stop)
        self.stop_button.grid(row=0, column=5, padx=5)
        self.folder = tk.StringVar(value=str(Path(__file__).resolve().parents[1] / "data"))
        ttk.Entry(record, textvariable=self.folder, width=70).grid(row=1, column=0, columnspan=4, sticky="ew", pady=(10, 0))
        ttk.Button(record, text="Data root…", command=self.choose_folder).grid(row=1, column=4, columnspan=2, pady=(10, 0))
        self.destination = tk.StringVar()
        self.folder.trace_add("write", self.update_destination)
        self.mode.trace_add("write", self.update_destination)
        self.update_destination()
        ttk.Label(record, textvariable=self.destination, wraplength=900).grid(row=2, column=0, columnspan=6, sticky="w", pady=(7, 0))
        self.capture_status = tk.StringVar(value="No recording")
        ttk.Label(record, textvariable=self.capture_status, wraplength=900).grid(row=3, column=0, columnspan=6, sticky="w", pady=(7, 0))

        controls = ttk.Frame(outer)
        controls.pack(fill="x", pady=4)
        cal = ttk.LabelFrame(controls, text="Calibration", padding=10)
        cal.pack(side="left", fill="both", expand=True, padx=(0, 5))
        self.command_buttons = []
        for label, cmd in (("IMU: keep still (c)", "c"), ("FSR: unload both feet (f)", "f"), ("Abort / motor off (x)", "x")):
            button = ttk.Button(cal, text=label, command=lambda c=cmd: self.send(c))
            button.pack(anchor="w", fill="x", pady=2)
            self.command_buttons.append(button)
        self.cal_status = tk.StringVar(value="IMU: — | FSR: —")
        ttk.Label(cal, textvariable=self.cal_status, wraplength=420).pack(anchor="w", pady=6)
        motor = ttk.LabelFrame(controls, text="Motor", padding=10)
        motor.pack(side="left", fill="both", expand=True)
        self.motor_buttons = []
        for row, entries in enumerate(((("60 cues/min", "1"), ("90 cues/min", "2"), ("120 cues/min", "3")),
                                       (("Motor ON", "s"), ("Motor OFF", "m")),
                                       (("Duty −10%", "-"), ("Duty +10%", "+"), ("Status", "?")))):
            for col, (label, cmd) in enumerate(entries):
                button = ttk.Button(motor, text=label, command=lambda c=cmd: self.send(c))
                button.grid(row=row, column=col, padx=2, pady=2, sticky="ew")
                self.motor_buttons.append((button, cmd))
        self.motor_status = tk.StringVar(value="Waiting for MVPdemo firmware")
        ttk.Label(motor, textvariable=self.motor_status).grid(row=3, column=0, columnspan=3, sticky="w", pady=6)

        view = ttk.LabelFrame(outer, text="Live plots — open several windows; choose channels inside each", padding=10)
        view.pack(fill="x", pady=4)
        self.plot_kind = tk.StringVar(value="IMU acceleration")
        ttk.Combobox(view, textvariable=self.plot_kind, values=list(PLOTS), state="readonly", width=27).pack(side="left", padx=4)
        ttk.Button(view, text="Open plot", command=lambda: self.open_plot(self.plot_kind.get())).pack(side="left", padx=4)
        ttk.Button(view, text="Open IMU + FSR", command=self.open_overview).pack(side="left", padx=4)
        self.stats = tk.StringVar(value="Disconnected")
        ttk.Label(outer, textvariable=self.stats, wraplength=980).pack(anchor="w", pady=7)
        self.console = tk.Text(outer, height=9, wrap="word", state="disabled", font=("Consolas", 9))
        self.console.pack(fill="both", expand=True)
        self.refresh_ports()
        self.update_controls()
        root.after(50, self.poll)

    def log(self, message):
        self.console.configure(state="normal")
        self.console.insert("end", datetime.now().strftime("%H:%M:%S ") + str(message) + "\n")
        if int(self.console.index("end-1c").split(".")[0]) > 350:
            self.console.delete("1.0", "100.0")
        self.console.see("end")
        self.console.configure(state="disabled")

    def refresh_ports(self):
        ports = sorted(list_ports.comports())
        values = [f"{p.device} | {p.description}" for p in ports]
        self.port_box["values"] = values
        if self.port.get() not in values:
            preferred = next((v for p, v in zip(ports, values) if p.vid == 0x03EB), values[0] if values else "")
            self.port.set(preferred)

    def update_destination(self, *_):
        self.destination.set("Destination: " + str(Path(self.folder.get()).expanduser() / self.mode.get()))

    def choose_folder(self):
        folder = filedialog.askdirectory(initialdir=self.folder.get())
        if folder:
            self.folder.set(folder)

    def toggle_connection(self):
        if self.worker:
            self.connect_button.configure(state="disabled")
            self.worker.submit("disconnect")
            return
        if not self.port.get():
            messagebox.showerror("Connection", "Connect the board and refresh the port list.")
            return
        try:
            baud = int(self.baud.get())
            if baud <= 0:
                raise ValueError()
        except ValueError:
            messagebox.showerror("Connection", "Baud must be a positive integer.")
            return
        self.model.clear()
        self.worker = CaptureWorker(self.port.get().split(" | ")[0], baud)
        self.worker.start()
        self.log("Connecting… opening the serial port may reset the board.")
        self.update_controls()

    def start(self):
        if not self.connected or self.start_pending or self.recording:
            return
        try:
            duration = float(self.duration.get())
            if not math.isfinite(duration) or duration < 0:
                raise ValueError()
        except ValueError:
            messagebox.showerror("Recording", "Duration must be zero or a positive number.")
            return
        self.start_pending = True
        self.worker.submit("start", folder=self.folder.get(), mode=self.mode.get(), duration=duration)
        self.update_controls()

    def stop(self):
        if self.worker:
            self.worker.submit("stop")

    def send(self, command):
        if self.connected:
            self.worker.submit("send", command=command)
            self.log(f"Requested {command!r} ({self.model.processing} processing)")

    def open_plot(self, kind):
        self.plots.append(PlotWindow(self, kind))

    def open_overview(self):
        for kind in ("IMU acceleration", "IMU angular velocity", "FSR left foot", "FSR right foot"):
            if not any(p.kind == kind for p in self.plots):
                self.open_plot(kind)

    def check_recording(self, path):
        def check():
            try:
                result = subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("check_capture.py")),
                                         str(path / "session.log")], capture_output=True, text=True,
                                        encoding="utf-8", errors="replace", timeout=120,
                                        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                report = result.stdout + result.stderr
                (path / "check_report.txt").write_text(report, encoding="utf-8")
                self.background.put(report)
            except (OSError, subprocess.TimeoutExpired) as exc:
                self.background.put(f"Log check failed: {exc}")
        threading.Thread(target=check, daemon=True).start()
        self.log("Checking saved log…")

    def switch_mode(self, pc):
        if self.worker:
            self.worker.submit('mode', pc=pc)

    def update_controls(self):
        busy = bool(self.worker)
        self.connect_button.configure(text="Disconnect" if busy else "Connect", state="normal")
        self.port_box.configure(state="disabled" if busy else "readonly")
        self.baud_box.configure(state="disabled" if busy else "normal")
        self.refresh_button.configure(state="disabled" if busy else "normal")
        active = self.connected and (not self.worker or self.worker.mode_state not in ('offline','connecting'))
        can_request = self.connected and self.worker and (self.worker.mode_supported or not self.worker.handshake_complete)
        self.pc_mode_button.configure(state="normal" if can_request else "disabled")
        self.offline_mode_button.configure(state="normal" if self.connected and self.worker and self.worker.mode_supported else "disabled")
        self.start_button.configure(state="normal" if active and not self.recording and not self.start_pending else "disabled")
        self.stop_button.configure(state="normal" if active and (self.recording or self.start_pending) else "disabled")
        self.mode_box.configure(state="disabled" if self.recording or self.start_pending else "readonly")
        self.duration_entry.configure(state="disabled" if self.recording or self.start_pending else "normal")
        for button in self.command_buttons:
            button.configure(state="normal" if active else "disabled")
        calibrating = self.model.imu_cal in ("SETTLE", "COLLECT") or self.model.fsr_cal == "COLLECT"
        for button, command in self.motor_buttons:
            allowed = active and self.model.motor_supported and (not calibrating or command in ("m", "?"))
            button.configure(state="normal" if allowed else "disabled")

    def poll(self):
        if self.closing:
            return
        worker = self.worker
        if worker:
            for _ in range(1200):
                try:
                    self.model.feed(worker.preview.get_nowait())
                except queue.Empty:
                    break
            while True:
                try:
                    kind, payload = worker.events.get_nowait()
                except queue.Empty:
                    break
                if kind == "connected":
                    self.connected = True
                    self.log(f"Connected to {payload['port']} at {payload['baud']} baud. Preview active.")
                elif kind == "recording":
                    self.recording, self.start_pending = True, False
                    self.capture_status.set("Recording " + payload["mode"] + " → " + payload["path"])
                elif kind == "stopped":
                    self.recording = self.start_pending = False
                    self.capture_status.set("Saved: " + payload["path"])
                    self.log("Recording ended: " + payload["reason"])
                    self.check_recording(Path(payload["path"]))
                elif kind == "mode":
                    labels = {'pc':'PC mode — MCU LCD + existing PC analysis',
                              'offline':'Standalone — LCD active, UART output off',
                              'connecting':'Requesting PC mode...', 'legacy':'Legacy firmware stream'}
                    self.device_mode.set(labels[payload['mode']])
                    if payload['mode'] == 'offline': self.model.clear()
                elif kind == "status":
                    self.log(payload["line"])
                elif kind == "error":
                    self.start_pending = False
                    self.log(payload["message"])
                elif kind == "disconnected":
                    self.connected = self.recording = self.start_pending = False
                    self.worker = None
                    self.model.clear()
                    self.device_mode.set("Disconnected — device returns to standalone mode.")
                    self.log("Disconnected.")
        while True:
            try:
                self.log(self.background.get_nowait())
            except queue.Empty:
                break
        imu_state = self.model.imu_cal
        fsr_state = self.model.fsr_cal
        if imu_state == 'FAILED':
            imu_state += f' ({self.model.imu_reason})'
        if fsr_state == 'FAILED':
            fsr_state += f' ({self.model.fsr_reason})'
        self.cal_status.set(f"IMU: {imu_state} | FSR: {fsr_state} ({self.model.processing})")
        self.motor_status.set(self.model.motor)
        self.refresh_statistics()
        self.update_controls()
        self.root.after(50, self.poll)

    def refresh_statistics(self):
        worker = self.worker
        current = dict(self.model.counts, fsr_missed=self.model.skipped,
                       fsr_dropped=self.model.dropped, imu_dropped=self.model.imu_dropped,
                       tx_dropped=self.model.tx_dropped,
                       preview_skipped=worker.preview_dropped if worker else 0)
        now = time.monotonic()
        token = (id(worker), self.connected, self.model.generation)
        if token != self.stats_token:
            self.stats_token, self.stats_snapshot, self.stats_time = token, current, now
            self.stats.set("Connected — measuring the next 1 s interval." if self.connected else
                           "Connecting..." if worker else "Disconnected — connect a serial port to receive data.")
            return
        elapsed = now - self.stats_time
        if not self.connected or elapsed < 1.0:
            return
        delta = {key: value - self.stats_snapshot[key] if value >= self.stats_snapshot[key] else value
                 for key, value in current.items()}
        self.stats_snapshot, self.stats_time = current, now
        rate = worker.rx_bytes_per_second if worker else 0
        utilization = rate * 10 / worker.baud * 100 if worker else 0
        self.stats.set(f"{self.model.app} | last {elapsed:.1f}s | IMU {delta['S']/elapsed:.1f}/s | FSR {delta['F']/elapsed:.1f}/s | "
                       f"seq gaps {delta['seq_gaps']} | errors {delta['errors']} | malformed {delta['malformed']} | "
                       f"FSR missed {delta['fsr_missed']} | FSR dropped {delta['fsr_dropped']} | "
                       f"IMU dropped {delta['imu_dropped']} | TX rejected {delta['tx_dropped']} | preview skipped {delta['preview_skipped']} | "
                       f"RX {rate/1000:.1f} kB/s ({utilization:.0f}% of link)")

    def close(self):
        self.closing = True
        if self.worker:
            self.worker.submit("disconnect")
            self.root.after(100, self.finish_close)
        else:
            self.root.destroy()

    def finish_close(self):
        # Wait for files to close; serial-port shutdown may take longer on mEDBG.
        if self.worker and self.worker.is_alive() and not self.worker.files_closed.is_set():
            self.root.after(100, self.finish_close)
        else:
            self.root.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.parse_args()
    root = tk.Tk()
    Dashboard(root)
    root.mainloop()


if __name__ == "__main__":
    main()
