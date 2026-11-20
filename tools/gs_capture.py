"""GaitSense timed capture (one window, key presses and countdowns).

Usage:
    python gs_capture.py                    find the serial port, 20 s per segment
    python gs_capture.py --port COM4        use this port
    python gs_capture.py --duration 30      30 s per segment
    python gs_capture.py --prep 5           5 s to get ready after the key press

Flow: press a segment key -> the cue is shown -> countdown -> start beep -> fixed-length
      capture -> end beep, back to idle. Segment length is measured in device time, so
      every segment of a run has the same number of samples.

Keys (while idle):
    c gyro-bias calibration (waits for READY or FAILED)
    1 static_pre    2 walk_normal   3 static_post
    4 walk_slow     5 walk_fast     6 stairs_up     7 stairs_down
    q stop, then check and compare the segments
Press x during the countdown or a capture to cancel the current segment.

Each run writes session.log (everything) and one .log per segment to data/run_<date_time>/.
Opening the serial port resets the MCU, so calibrate again in every run.

Requires pyserial (pip install pyserial).
"""
import argparse
import os
import sys
import threading
import time
from datetime import datetime

import serial
from serial.tools import list_ports

from check_capture import check, compare_bias, scales_from_line

BAUD = 250000
CLIP = 32000
CAL_TIMEOUT_S = 15
SEGMENTS = {
    "1": ("static_pre", "Static: sit down, foot flat on the floor, keep still"),
    "2": ("walk_normal", "Walk in a straight line at normal speed"),
    "3": ("static_post", "Static: sit down, foot flat on the floor, keep still"),
    "4": ("walk_slow", "Walk in a straight line, slowly"),
    "5": ("walk_fast", "Walk in a straight line, fast"),
    "6": ("stairs_up", "Walk up the stairs"),
    "7": ("stairs_down", "Walk down the stairs"),
}

if os.name == "nt":
    import msvcrt
    import winsound

    def read_key():
        if not msvcrt.kbhit():
            return None
        ch = msvcrt.getwch()
        if ch in ("\x00", "\xe0"):  # function key: drop its second byte
            msvcrt.getwch()
            return None
        return ch

    def beep(freq, ms):
        threading.Thread(target=winsound.Beep, args=(freq, ms), daemon=True).start()
else:  # only for testing on systems other than Windows
    import select

    def read_key():
        if select.select([sys.stdin], [], [], 0)[0]:
            ch = sys.stdin.read(1)
            return ch if ch.strip() else None
        return None

    def beep(freq, ms):
        pass


def find_port():
    ports = list(list_ports.comports())
    if not ports:
        sys.exit("No serial port found. Check the USB connection.")
    for p in ports:
        text = f"{p.description} {p.manufacturer or ''}".lower()
        if "edbg" in text or "atmel" in text or "microchip" in text or p.vid == 0x03EB:
            return p.device
    if len(ports) == 1:
        return ports[0].device
    print("Several serial ports found. Choose one with --port:")
    for p in ports:
        print(f"  {p.device}  {p.description}")
    sys.exit(1)


def say(text):
    print("\r" + text + " " * max(0, 70 - len(text)))


class Run:
    """session.log records the whole run; a segment file is open only while capturing."""

    def __init__(self, out_root):
        self.dir = os.path.join(out_root, "run_" + datetime.now().strftime("%Y%m%d_%H%M%S"))
        os.makedirs(self.dir)
        self.t0 = time.monotonic()
        self.session = open(os.path.join(self.dir, "session.log"), "w", encoding="utf-8", newline="\n")
        self.seg = None
        self.seg_name = "idle"
        self.seg_paths = []
        self.used = {}

    def next_name(self, base):
        n = self.used.get(base, 0) + 1
        return base if n == 1 else f"{base}_{n}"

    def open_segment(self, base):
        name = self.next_name(base)
        self.used[base] = self.used.get(base, 0) + 1
        path = os.path.join(self.dir, name + ".log")
        self.seg = open(path, "w", encoding="utf-8", newline="\n")
        self.seg_name = name
        self.seg_paths.append(path)
        self.host("start_segment", name)
        return name

    def close_segment(self, reason):
        if self.seg:
            self.host("end_segment", reason)
            self.seg.close()
            self.seg = None
        self.seg_name = "idle"

    def write(self, line):
        self.session.write(line + "\n")
        if self.seg:
            self.seg.write(line + "\n")

    def host(self, kind, detail=""):
        ms = int((time.monotonic() - self.t0) * 1000)
        self.write(f"#HOST,{kind},seg={self.seg_name},elapsed_ms={ms},detail={detail}")
        self.session.flush()
        if self.seg:
            self.seg.flush()

    def close(self):
        self.close_segment("stop")
        self.host("stop")
        self.session.close()


def summary(results):
    print("\n==== Segment comparison ====")
    print(f"{'segment':<18}{'frames':>6}{'dur s':>8}{'acc peak g':>12}"
          f"{'gyro peak dps x/y/z':>26}{'gyro mean LSB x/y/z':>28}  result")
    for name, r in results:
        if not r:
            print(f"{name:<18}not enough data")
            continue
        gp = "/".join(f"{v:.0f}" for v in r["gyro_peak_dps"])
        gm = "/".join(f"{v:.1f}" for v in r["gyro_mean"])
        print(f"{name:<18}{r['frames']:>6}{r['dur']:>8.1f}{r['acc_peak_g']:>12.2f}{gp:>26}{gm:>28}"
              f"  {'pass' if r['ok'] else 'check'}")


def main():
    ap = argparse.ArgumentParser(description="GaitSense timed capture")
    ap.add_argument("--port")
    ap.add_argument("--duration", type=float, default=20.0, help="seconds per segment, default 20")
    ap.add_argument("--prep", type=float, default=3.0, help="seconds to get ready after a key press, default 3")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "data"))
    args = ap.parse_args()
    dur_ms = int(args.duration * 1000)

    port = args.port or find_port()
    try:
        ser = serial.Serial(port, BAUD, timeout=0.05)
    except serial.SerialException as e:
        sys.exit(f"Cannot open {port}: {e}\nClose any other program that uses the port and try again "
                 "(after a run ends the port can stay busy for about 30 s).")
    if hasattr(ser, "set_buffer_size"):
        ser.set_buffer_size(rx_size=1 << 20)
    run = Run(args.out)
    run.host("open", f"port={port};baud={BAUD};duration_ms={dur_ms}")
    print(f"Opened {port}. Data directory: {run.dir}")
    print(f"{args.duration:g} s per segment, {args.prep:g} s to get ready.")
    print("Keys: c calibrate | 1 static (pre) 2 normal 3 static (post) 4 slow 5 fast "
          "6 stairs up 7 stairs down | x cancel | q quit")

    buf = b""
    n_s = n_e = n_clip = 0
    cal = "none"
    scales = None           # full-scale ranges, read from the firmware's #C,ODR=... line
    state = "idle"          # idle / prep / rec / cal
    pending = None          # (base, cue) of the segment being prepared
    prep_end = 0.0
    seg_t0 = None           # device time t_ms of the first frame of the segment
    seg_left = 0.0
    host_deadline = 0.0
    last_status = time.monotonic()
    last_count = None

    def finish(reason, ok=True):
        nonlocal state, seg_t0
        name = run.seg_name
        run.close_segment(reason)
        state, seg_t0 = "idle", None
        beep(700 if ok else 300, 400)
        say(f"<<< End: {name}" + ("" if ok else f" ({reason})") + "  -- idle, press a key for the next segment")

    try:
        while True:
            buf += ser.read(ser.in_waiting or 1)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("ascii", errors="replace").rstrip("\r")
                run.write(line)
                if line.startswith("S,"):
                    n_s += 1
                    p = line.split(",")
                    if len(p) == 11 and p[10] == "1":
                        try:
                            if any(abs(int(v)) >= CLIP for v in p[4:10]):
                                n_clip += 1
                            if state == "rec":
                                t_ms = int(p[2])
                                if seg_t0 is None:
                                    seg_t0 = t_ms
                                seg_left = (dur_ms - (t_ms - seg_t0)) / 1000
                                if t_ms - seg_t0 >= dur_ms:
                                    finish("done")
                        except ValueError:
                            pass
                elif line.startswith("#"):
                    scales = scales_from_line(line) or scales
                    if line.startswith("#E"):
                        n_e += 1
                    if line.startswith("#K,state="):
                        cal = line.split(",")[1].split("=")[1]
                    if line.startswith(("#C", "#K", "#E", "#F", "#R")):
                        say(line)
                    if state == "cal":
                        if line.startswith("#K,BIAS"):
                            finish("ready")
                        elif line.startswith("#K,state=FAILED"):
                            finish("calibration failed; keep still and press c again", ok=False)

            now = time.monotonic()
            key = read_key()
            k = key.lower() if key else None
            if k == "q":
                break
            if k == "x" and state != "idle":
                if state == "cal":
                    ser.write(b"x")
                    run.host("tx", "x")
                if state == "prep":
                    state, pending = "idle", None
                    say("Cancelled")
                else:
                    finish("cancelled", ok=False)
            elif k and state == "idle":
                if k == "c":
                    run.open_segment("cal")
                    ser.write(b"c")
                    run.host("tx", "c")
                    state, host_deadline = "cal", now + CAL_TIMEOUT_S
                    beep(1000, 150)
                    say(">>> Calibration: keep still for about 8 s and wait for READY")
                elif k in SEGMENTS:
                    pending = SEGMENTS[k]
                    state, prep_end, last_count = "prep", now + args.prep, None
                    run.host("prep", pending[0])
                    say(f">>> Get ready [{run.next_name(pending[0])}]: {pending[1]}")

            if state == "prep":
                left = prep_end - now
                count = int(left) + 1
                if left <= 0:
                    name = run.open_segment(pending[0])
                    state, seg_t0, seg_left = "rec", None, args.duration
                    host_deadline = now + args.duration + 5
                    beep(1200, 300)
                    say(f">>> Start [{name}]: {pending[1]} ({args.duration:g} s)")
                elif count != last_count:
                    last_count = count
                    beep(900, 80)
                    sys.stdout.write(f"\r    {count} ...   ")
                    sys.stdout.flush()
            elif state in ("rec", "cal") and now > host_deadline:
                finish("timeout; not enough data received", ok=False)

            if state != "prep" and now - last_status >= 0.5:
                last_status = now
                if state == "rec":
                    head = f"[{run.seg_name}] {max(0.0, seg_left):4.1f} s left"
                elif state == "cal":
                    head = "[cal] calibrating"
                else:
                    head = "[idle]"
                sys.stdout.write(f"\r{head}  frames {n_s}  errors {n_e}  clipped {n_clip}  cal {cal}      ")
                sys.stdout.flush()
    except KeyboardInterrupt:
        pass
    finally:
        run.close()

    # Closing the port can hang for about 30 s on this board; do it in a background
    # thread so the results are not held up.
    closer = threading.Thread(target=ser.close, daemon=True)
    closer.start()

    print(f"\nCapture finished. {n_s} frames, {n_e} errors, {n_clip} clipped frames.\n")
    results = [(os.path.splitext(os.path.basename(p))[0], check(p, scales)) for p in run.seg_paths]
    if results:
        summary(results)
        compare_bias(results)
    print(f"\nData directory: {run.dir}")
    if closer.is_alive():
        print("Closing the serial port, which can take about 30 s. All results are already printed above.")
    closer.join(timeout=35)


if __name__ == "__main__":
    main()
