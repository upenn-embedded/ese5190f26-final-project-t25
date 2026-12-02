"""Serial/file worker. Rendering may skip preview frames; recording never uses the UI queue."""
from datetime import datetime, timezone
import json
from pathlib import Path
import queue
import threading
import time

import serial
from capture_data import MODES
from host_processing import HostProcessor
from companion_processing import CompanionProcessor


class CaptureWorker(threading.Thread):
    def __init__(self, port, baud, serial_factory=serial.Serial):
        super().__init__(daemon=True)
        self.port, self.baud = port, baud
        self.serial_factory = serial_factory
        self.commands = queue.Queue()
        self.events = queue.Queue()
        self.preview = queue.Queue(maxsize=4000)
        self.preview_dropped = 0
        self.ready = threading.Event()
        self.files_closed = threading.Event()
        self.session = None
        self.raw_file = None
        self.processor = None
        self.companion = None
        self.mode_supported = False
        self.pc_requested = True
        self.handshake_complete = False
        self.mode_state = 'connecting'
        self.last_link_tx = 0.0
        self.last_receive = time.monotonic()
        self.rx_bytes_per_second = 0
        self.metadata = {}
        self.cached = {}
        self.deadline = None
        self.record_path = None
        self.ser = None
        self.start_time = time.monotonic()

    def submit(self, action, **kwargs):
        self.commands.put((action, kwargs))

    def emit(self, kind, **kwargs):
        self.events.put((kind, kwargs))

    def host_line(self, action, detail=""):
        elapsed = int((time.monotonic() - self.start_time) * 1000)
        return f"#HOST,{action},elapsed_ms={elapsed},detail={detail}"

    def write_line(self, line, received=False):
        if self.session:
            self.session.write(line + "\n")
            if received:
                self.raw_file.write(line + "\n")

    def start_recording(self, folder, mode, duration):
        if self.session:
            raise ValueError("Recording already active")
        if mode not in MODES or duration < 0:
            raise ValueError("Invalid capture mode or duration")
        parent = Path(folder).expanduser().resolve() / mode
        stamp = datetime.now().strftime("run_%Y%m%d_%H%M%S_%f")
        suffix = 0
        while True:
            path = parent / (stamp if suffix == 0 else f"{stamp}_{suffix}")
            try:
                path.mkdir(parents=True)
                break
            except FileExistsError:
                # Windows wall-clock resolution can give consecutive runs the same timestamp.
                suffix += 1
        self.record_path = path
        try:
            self.session = (path / "session.log").open("w", encoding="utf-8")
            self.raw_file = (path / 'raw_serial.log').open('w', encoding='utf-8')
            self.metadata = dict(port=self.port, baud=self.baud, mode=mode, duration_requested_s=duration,
                                 started_utc=datetime.now(timezone.utc).isoformat(), source="live_serial",
                                 processing="hybrid" if self.companion else "host" if self.processor else "firmware", configuration=list(self.cached.values()))
            for line in self.cached.values():
                self.write_line(line)
            self.write_line(self.host_line("start", mode))
            (path / "metadata.json").write_text(json.dumps(self.metadata, indent=2), encoding="utf-8")
        except Exception:
            for file in (self.session, self.raw_file):
                if file:
                    file.close()
            self.session = self.raw_file = None
            raise
        self.deadline = time.monotonic() + duration if duration else None
        self.emit("recording", path=str(path), mode=mode)

    def stop_recording(self, reason="stopped"):
        if not self.session:
            return
        if self.ser:
            try:
                self.ser.write(b"m")
            except (serial.SerialException, OSError) as exc:
                self.emit("error", message=f"Could not send motor stop: {exc}")
        path = self.record_path
        try:
            self.write_line(self.host_line("stop", reason))
        finally:
            for file in (self.session, self.raw_file):
                try:
                    file.close()
                except OSError as exc:
                    self.emit("error", message=f"Error closing recording file: {exc}")
            self.session = self.raw_file = None
            self.deadline = None
        self.metadata.update(stopped_utc=datetime.now(timezone.utc).isoformat(), stop_reason=reason,
                             preview_frames_skipped=self.preview_dropped)
        (path / "metadata.json").write_text(json.dumps(self.metadata, indent=2), encoding="utf-8")
        self.emit("stopped", path=str(path), mode=self.metadata["mode"], reason=reason)

    def request_mode(self, pc):
        if not pc:
            self.stop_recording('standalone mode')
            self.processor = self.companion = None
        self.pc_requested = pc
        self.handshake_complete = False if pc else self.handshake_complete
        self.mode_state = 'connecting' if pc else 'offline'
        if self.ser:
            self.ser.write(b'p' if pc else b'l')
            self.last_link_tx = time.monotonic()
        self.emit('mode', mode=self.mode_state)

    def service_link(self, now):
        if not self.pc_requested or not self.ser: return
        if self.handshake_complete and self.mode_supported and now-self.last_receive >= 2.5:
            # A physical Offline selection is respected: h cannot turn TX back on.
            self.request_mode(False)
        elif now-self.last_link_tx >= .5:
            if not self.handshake_complete: self.ser.write(b'p')
            elif self.mode_supported: self.ser.write(b'h')
            self.last_link_tx = now

    def receive_line(self, line):
        if not line: return
        self.last_receive = time.monotonic()
        if line.startswith('#C,GaitSense'):
            self.processor = self.companion = None
        initialize_host = line.startswith('#C,app=') and 'processing=host' in line.split(',')
        if line.startswith('#C,app='):
            if self.processor is not None and not initialize_host:
                # Also handle a firmware switch when its boot banner was missed.
                self.cached.clear()
            self.processor = HostProcessor() if initialize_host else None
            self.companion = CompanionProcessor() if 'processing=hybrid' in line.split(',') else None
            self.handshake_complete = True
            self.mode_supported = 'protocol=gait2' in line.split(',')
            self.pc_requested = True
            self.mode_state = 'pc' if self.mode_supported else 'legacy'
            self.emit('mode', mode=self.mode_state)
        self.publish_line(line, received=True)
        if initialize_host:
            self.publish_line('#C,host_algorithms=FSR1_GD3_GB2,derived=HF/B/G/P,source=host')
            self.publish_line(self.processor.imu_status())
            self.publish_line(self.processor.fsr_status())
        if self.companion:
            for derived in self.companion.feed(line): self.publish_line(derived)
        if self.processor:
            for derived in self.processor.feed(line):
                self.publish_line(derived)

    def publish_line(self, line, received=False):
        if line.startswith("#C,GaitSense"):
            self.cached.clear()
        if line.startswith(("#C,", "#K,", "#K1,", "#FC,", "#M,")):
            self.cached[",".join(line.split(",")[:2]).split("=")[0]] = line
        self.write_line(line, received=received)
        if line.startswith(("#K", "#FC", "#M", "#E", "#C")):
            self.emit("status", line=line)
        try:
            self.preview.put_nowait(line)
        except queue.Full:
            self.preview_dropped += 1

    def run(self):
        pending = b""
        last_flush = time.monotonic()
        rate_start, rate_bytes = last_flush, 0
        close_reason = "disconnected"
        try:
            self.ser = self.serial_factory(self.port, self.baud, timeout=.05, write_timeout=.5)
            self.request_mode(True)
            self.ready.set()
            self.emit("connected", port=self.port, baud=self.baud)
            alive = True
            while alive:
                for _ in range(30):
                    try:
                        action, args = self.commands.get_nowait()
                    except queue.Empty:
                        break
                    if action == "disconnect":
                        alive = False
                        break
                    if action == "start":
                        try:
                            self.start_recording(**args)
                        except (OSError, ValueError) as exc:
                            self.emit("error", message=f"Cannot start recording: {exc}")
                    elif action == "stop":
                        self.stop_recording()
                    elif action == "mode":
                        self.request_mode(args["pc"])
                    elif action == "send":
                        command = args["command"]
                        host_command = self.processor is not None and command in ('c', 'f', 'x')
                        self.ser.write(b'm' if host_command else command.encode("ascii"))
                        self.write_line(self.host_line("command", command))
                        if host_command:
                            for line in self.processor.command(command):
                                self.publish_line(line)
                if not alive:
                    break
                chunk = self.ser.read(min(self.ser.in_waiting or 1, 8192))
                rate_bytes += len(chunk)
                pending += chunk
                while b"\n" in pending:
                    raw, pending = pending.split(b"\n", 1)
                    self.receive_line(raw.decode("ascii", errors="replace").rstrip("\r"))
                if len(pending) > 32768:
                    raise ValueError("No line endings received; check baud rate and firmware")
                now = time.monotonic()
                self.service_link(now)
                if self.processor:
                    for line in self.processor.tick():
                        self.publish_line(line)
                if now-rate_start >= 1:
                    self.rx_bytes_per_second = rate_bytes/(now-rate_start)
                    rate_start, rate_bytes = now, 0
                if self.deadline is not None and now >= self.deadline:
                    self.stop_recording("duration complete")
                if self.session and now - last_flush >= 1:
                    self.session.flush()
                    self.raw_file.flush()
                    last_flush = now
        except (serial.SerialException, OSError, ValueError) as exc:
            close_reason = "error: " + str(exc)
            self.emit("error", message=close_reason)
        finally:
            try:
                self.stop_recording(close_reason)
            except OSError as exc:
                self.emit("error", message=f"Error finalizing recording: {exc}")
            if self.ser:
                try:
                    self.ser.write(b"ml")  # Stop motor and explicitly restore standalone mode.
                except (serial.SerialException, OSError):
                    pass
                self.files_closed.set()
                try:
                    self.ser.close()
                except (serial.SerialException, OSError) as exc:
                    self.emit("error", message=f"Error closing serial port: {exc}")
            self.files_closed.set()
            self.emit("disconnected")
