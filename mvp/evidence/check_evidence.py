"""Recompute the numbers quoted in the README's MVP Demo section from the logs in this repository.

    python mvp/evidence/check_evidence.py        (from any folder; Python 3.8 or later, no extra packages)

The output is printed and also saved next to this script as results.txt.

Gait events are computed with prototype/gait_detect.py. It is the Python reference of
mvp/firmware/gait_detect.c: the same rules and integer thresholds, one frame at a time.
"""
import io
import os
import re
import sys
from statistics import mean, stdev

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(HERE, "prototype"))
from gait_detect import Cycle, Event, GaitDetector  # noqa: E402

DPS = 0.035       # dps per LSB at +/-1000 dps
G = 0.000244      # g per LSB at +/-8 g
RUN_A = "sprint2/evidence/run_20261119_220509"   # walking with a metronome, raw frames only
RUN_B = "sprint2/evidence/run_20261119_234707"   # detection running on the board
SESSIONS = "mvp/evidence/sessions"               # earlier recordings

lines_out = []


def say(text=""):
    print(text)
    lines_out.append(text)


def full(path):
    return os.path.join(ROOT, *path.split("/"))


def read_lines(path):
    with io.open(full(path), encoding="utf-8", errors="replace") as f:
        for number, line in enumerate(f, 1):
            yield number, line.strip()


def parse(path):
    """One capture log. rows: valid S frames as [seq, t_ms, t_read_ms, ax, ay, az, gx, gy, gz, 1]."""
    log = {"rows": [], "malformed": [], "invalid": 0, "gaps": [], "E": [], "K": [], "records": []}
    previous = None
    for number, line in read_lines(path):
        p = line.split(",")
        if p[0] == "S":
            if len(p) == 11 and p[10] == "0":       # error frame: the firmware could not read the IMU
                log["invalid"] += 1
                continue
            try:
                if len(p) != 11:
                    raise ValueError
                v = [int(x) for x in p[1:]]
            except ValueError:
                log["malformed"].append((number, line))
                continue
            if previous is not None and v[0] != previous + 1:
                log["gaps"].append((previous, v[0]))
            previous = v[0]
            log["rows"].append(v)
        elif p[0] == "G" and len(p) == 5:       # G,kind,t_ms,value_raw,detected_ms
            log["records"].append(({"TO": "toe_off", "SP": "swing_peak", "HS": "heel_strike"}[p[1]],
                                   int(p[2]), int(p[3]), int(p[4])))
        elif p[0] == "P" and len(p) == 5:       # P,t_ms,cycle_ms,stance_ms,swing_ms
            log["records"].append(tuple(int(x) for x in p[1:]))
        elif p[0] == "#E":
            log["E"].append(line)
        elif p[0] == "#K":
            log["K"].append(line)
    return log


def seconds(rows):
    return (rows[-1][1] - rows[0][1]) / 1000.0


def missing(log):
    return sum(b - a - 1 for a, b in log["gaps"])


def detect(rows):
    """The prototype on the frames of one log. Returns (events, cycles, all records in order)."""
    detector = GaitDetector()
    records = [r for v in rows for r in detector.update(v[1], v[4], v[8])]     # t_ms, ay, gz
    return ([r for r in records if isinstance(r, Event)],
            [r for r in records if isinstance(r, Cycle)],
            [tuple(r) for r in records])


def count(events, kind):
    return sum(e.kind == kind for e in events)


def frame_line(name, log):
    rows = log["rows"]
    return "   %-34s %6d %8.1f %8.2f %8d %10d %4d" % (
        name, len(rows), seconds(rows), (len(rows) - 1) / seconds(rows), missing(log),
        len(log["malformed"]), len(log["E"]))


FRAME_HEAD = "   %-34s %6s %8s %8s %8s %10s %4s" % ("log", "frames", "seconds", "rate Hz", "missing", "malformed", "#E")


def saved_table(path):
    rows = [line.split(",") for _, line in read_lines(path)][1:]
    return [tuple(r[:1] + [int(x) for x in r[1:]]) if not r[0].lstrip("-").isdigit()
            else tuple(int(x) for x in r) for r in rows]


# ---------------------------------------------------------------------------------------------
say("GaitSense MVP: numbers recomputed from the logs in this repository")
say("(python mvp/evidence/check_evidence.py)")
say("Each heading names the requirements the numbers are used for.")

# 1 ------------------------------------------------------------------------------------------
say()
say("1. Walking at 60, 80 and 100 steps/min with a metronome   [SRS-02, SRS-03, HRS-02, HRS-05]")
say("   %s, IMU logger v0.5.1-dev, raw frames over UART" % RUN_A)
say()
say(FRAME_HEAD)
walk = {}
for seg in ("walk_slow", "walk_normal", "walk_fast"):
    walk[seg] = parse("%s/%s.log" % (RUN_A, seg))
    say(frame_line(seg + ".log", walk[seg]))
say()
say("   Detector (prototype/gait_detect.py) on these frames:")
say("   %9s %7s %13s %9s %7s %11s %7s %6s %7s" % (
    "steps/min", "swings", "heel strikes", "no spike", "cycles", "mean cycle", "target", "diff", "stance"))
total = {"swings": 0, "strikes": 0, "cycles": 0}
delays = []
tables_match = True
for seg, rate in (("walk_slow", 60), ("walk_normal", 80), ("walk_fast", 100)):
    events, cycles, _ = detect(walk[seg]["rows"])
    swings, strikes = count(events, "toe_off"), count(events, "heel_strike")
    cycle = mean(c.cycle_ms for c in cycles)
    stance = mean(c.stance_ms for c in cycles)
    target = 2 * 60000 // rate          # one cycle is two steps
    say("   %9d %7d %13d %9d %7d %8.0f ms %7d %+6.0f %6.0f%%" % (
        rate, swings, strikes, swings - strikes, len(cycles), cycle, target, cycle - target, 100 * stance / cycle))
    total["swings"] += swings
    total["strikes"] += strikes
    total["cycles"] += len(cycles)
    d = {k: [e.detected_ms - e.t_ms for e in events if e.kind == k] for k in ("toe_off", "swing_peak", "heel_strike")}
    delays.append((rate, d))
    out = "mvp/evidence/prototype/out/run_20261119_220509_%s" % seg
    tables_match &= saved_table(out + "_events.csv") == [tuple(e) for e in events]
    tables_match &= saved_table(out + "_cycles.csv") == [tuple(c) for c in cycles]
say("   total: %d swings, %d with a heel strike (%.0f%%), %d cycles" % (
    total["swings"], total["strikes"], 100.0 * total["strikes"] / total["swings"], total["cycles"]))
say("   (one gait cycle is two steps, so the target cycle is 120000 / steps per minute)")
say()
say("   Time from an event to the frame that confirms it, mean / longest (ms):")
say("   %9s %12s %12s %13s" % ("steps/min", "toe-off", "swing peak", "heel strike"))
for rate, d in delays:
    say("   %9d %12s %12s %13s" % tuple([rate] + ["%.0f / %d" % (mean(d[k]), max(d[k]))
                                                 for k in ("toe_off", "swing_peak", "heel_strike")]))
say()
say("   Saved tables prototype/out/*_events.csv and *_cycles.csv hold the same records: %s"
    % ("yes" if tables_match else "NO"))

# 2 ------------------------------------------------------------------------------------------
say()
say("2. Leg kept still: the detector must stay silent   [SRS-02]")
say()
say("   %-52s %8s %7s" % ("log", "seconds", "events"))
still_s = still_events = 0
for path in (RUN_A + "/static_pre.log", RUN_A + "/static_post.log", RUN_B + "/static_pre.log",
             SESSIONS + "/run_20261119_105456/static_pre.log", SESSIONS + "/run_20261119_105456/static_post.log",
             SESSIONS + "/run_20261119_111314/static_pre.log"):
    log = parse(path)
    events, _, _ = detect(log["rows"])
    say("   %-52s %8.1f %7d" % (path.replace("sprint2/evidence/", "").replace(SESSIONS + "/", ""),
                                seconds(log["rows"]), len(events)))
    still_s += seconds(log["rows"])
    still_events += len(events)
say("   total: %.0f s (%.1f min), %d events" % (still_s, still_s / 60, still_events))

# 3 ------------------------------------------------------------------------------------------
say()
say("3. Record continuity of one whole capture   [SRS-06]")
say("   %s/session.log" % RUN_A)
say()
log = parse(RUN_A + "/session.log")
rows = log["rows"]
say("   %d well-formed frames over %.1f s" % (len(rows), seconds(rows)))
for number, line in log["malformed"]:
    say("   one garbled line, two lines run together (line %d): %s" % (number, line))
say("   sequence numbers with no well-formed frame: %d (the garbled frame and the %d after it)" % (
    missing(log), missing(log) - len(log["malformed"])))
best, start = (0, 0, 0), 0
for i in range(1, len(rows) + 1):
    if i == len(rows) or rows[i][0] != rows[i - 1][0] + 1:
        if i - start > best[0]:
            best = (i - start, rows[start][1], rows[i - 1][1])
        start = i
say("   longest run with every sequence number present: %d frames, %.1f s (%.1f min)" % (
    best[0], (best[2] - best[1]) / 1000.0, (best[2] - best[1]) / 60000.0))

# 4 ------------------------------------------------------------------------------------------
say()
say("4. Detection running on the board   [SRS-02, SRS-03, SRS-06]")
say("   %s/session.log, firmware v0.6.1-dev (G = event, P = cycle)" % RUN_B)
say()
log = parse(RUN_B + "/session.log")
say(FRAME_HEAD)
say(frame_line("session.log", log))
_, _, prototype = detect(log["rows"])
board = log["records"]
say("   records from the board: %d G + %d P;  prototype on the logged frames: %d + %d" % (
    sum(isinstance(r[0], str) for r in board), sum(not isinstance(r[0], str) for r in board),
    sum(isinstance(r[0], str) for r in prototype), sum(not isinstance(r[0], str) for r in prototype)))
say("   compared record by record (kind, time, value, confirmation time; cycle, stance, swing): %s"
    % ("identical" if board == prototype else "DIFFERENT"))
cycles = [r for r in board if not isinstance(r[0], str)]
say("   cycles reported by the board: %d-%d ms, stance share %.0f-%.0f%%" % (
    min(c[1] for c in cycles), max(c[1] for c in cycles),
    min(100.0 * c[2] / c[1] for c in cycles), max(100.0 * c[2] / c[1] for c in cycles)))
still = parse(RUN_B + "/static_pre.log")
say("   G or P lines in the %.0f s stationary segment (static_pre.log): %d" % (seconds(still["rows"]), len(still["records"])))

# 5 ------------------------------------------------------------------------------------------
say()
say("5. Gyro-bias calibration as logged by the firmware   [SRS-01]")
say()
say("   %-36s %13s   %-26s %s" % ("log", "start->ready", "bias x / y / z (dps)", "stationary mean - bias (dps)"))


def calibration(path, statics):
    log = parse(path)
    t = {}
    bias = None
    for line in log["K"]:
        m = re.search(r"state=(\w+),id=\d+,t_ms=(\d+)", line)
        if m:
            t[m.group(1)] = int(m.group(2))
        m = re.search(r"q8x=(-?\d+),q8y=(-?\d+),q8z=(-?\d+)", line)
        if m:
            bias = [int(x) / 256.0 * DPS for x in m.groups()]
    notes = []
    for static in statics:
        rows = parse(os.path.dirname(path) + "/" + static)["rows"]
        diff = [mean(v[6 + i] for v in rows) * DPS - bias[i] for i in range(3)]
        notes.append("%s %+.2f/%+.2f/%+.2f" % (static.replace(".log", "").replace("static_", ""), diff[0], diff[1], diff[2]))
    say("   %-36s %11.1f s   %+.2f / %+.2f / %+.2f       %s" % (
        path.replace("sprint2/evidence/", "").replace(SESSIONS + "/", ""),
        (t["READY"] - t["SETTLE"]) / 1000.0, bias[0], bias[1], bias[2], "   ".join(notes)))


calibration(RUN_A + "/cal.log", ["static_pre.log", "static_post.log"])
calibration(RUN_B + "/cal.log", ["static_pre.log"])
calibration(SESSIONS + "/run_20261119_105456/cal.log", ["static_pre.log", "static_post.log"])
calibration(SESSIONS + "/run_20261119_111314/cal.log", ["static_pre.log"])
calibration(SESSIONS + "/run_20261115_163110/cal.log", [])
say("   105456: the leg moved slowly during this calibration (tools/check_capture.py flags it), so its bias")
say("   is 0.3-0.4 dps off. Gait detection works on the raw gz and does not use the bias.")
say("   Rejected calibrations in the Sprint 1 bench logs (sprint1/evidence):")
for name in ("T4_R1_20261113_104520", "T6_R2_20261113_105909"):
    path = "sprint1/evidence/GaitSense_Team25_%s.log" % name
    failed = [line for line in parse(path)["K"] if "FAILED" in line]
    say("   %-36s %s" % (name[:5].rstrip("_"), failed[0] if failed else "no FAILED line"))

# 6 ------------------------------------------------------------------------------------------
say()
say("6. FSR bench press test   [HRS-01]")
say("   sprint2/evidence/fsr/press_test.log, fsr_bringup build, four sensors, one line every 233 ms")
say()
samples = []
for _, line in read_lines("sprint2/evidence/fsr/press_test.log"):
    m = re.search(r"FSR1:(\d+)\s+FSR2:(\d+)\s+FSR3:(\d+)\s+FSR4:(\d+)", line)
    if m:
        samples.append([int(x) for x in m.groups()])
STEP_S = 0.2327


def runs(test):
    """[first, last] index pairs of consecutive samples that pass the test."""
    out, first = [], None
    for i, s in enumerate(samples + [None]):
        if s is not None and test(s):
            first = i if first is None else first
        elif first is not None:
            out.append((first, i - 1))
            first = None
    return out


EDGE = 5    # samples next to a press that are left out of the unloaded windows
quiet = [(a, b) for a, b in runs(lambda s: max(s) == 0) if b - a + 1 >= 20]
unloaded = samples[quiet[0][0]:quiet[0][1] + 1 - EDGE] + samples[quiet[1][0] + EDGE:quiet[1][1] + 1]
say("   Unloaded: %d samples (%.0f s) before and after the presses; largest reading on any channel: %d" % (
    len(unloaded), len(unloaded) * STEP_S, max(max(s) for s in unloaded)))
say()
say("   %-24s %7s %7s %12s %5s %5s %22s" % ("sensor", "press", "steady", "loaded mean", "SD", "max", "other three, maximum"))
# The steady part of each press: the rise and the release tail at the two ends are left out.
# (samples skipped at the start, at the end) per sensor, chosen by eye on the plot of the log.
TRIM = [(5, 7), (3, 4), (3, 6), (4, 7)]
separation = []
for ch, name in enumerate(("Heel (FSR1)", "Medial forefoot (FSR2)", "Lateral forefoot (FSR3)", "Big toe (FSR4)")):
    a, b = max(runs(lambda s: s[ch] > 0), key=lambda r: r[1] - r[0])
    steady = [s[ch] for s in samples[a + TRIM[ch][0]:b + 1 - TRIM[ch][1]]]
    others = max(max(s[:ch] + s[ch + 1:]) for s in samples[a:b + 1])
    say("   %-24s %5.1f s %5.1f s %12.0f %5.0f %5d %22d" % (
        name, (b - a + 1) * STEP_S, len(steady) * STEP_S, mean(steady), stdev(steady),
        max(s[ch] for s in samples[a:b + 1]), others))
    separation.append(mean(steady))
say("   Separation = (loaded mean - unloaded mean) / unloaded SD. The unloaded SD is 0, so 1 count is used:")
say("   %.0f to %.0f (HRS-01 asks for at least 5)" % (min(separation), max(separation)))
stance = []
for _, line in read_lines("sprint2/evidence/fsr/single_leg_stance.log"):
    m = re.search(r"FSR1:(\d+)\s+FSR2:(\d+)\s+FSR3:(\d+)\s+FSR4:(\d+)", line)
    if m:
        stance.append([int(x) for x in m.groups()])
say("   single_leg_stance.log, largest readings: %d / %d / %d / %d" % tuple(max(s[i] for s in stance) for i in range(4)))

# 7 ------------------------------------------------------------------------------------------
say()
say("7. IMU and eight ADC channels in one stream   [SRS-06]")
say("   data/<mode>/run_20261120_*/raw_serial.log, shared build v0.6.1-dev, recorded with the dashboard")
say()
say("   %-44s %7s | %6s %7s %7s | %6s %7s %7s %7s %7s %9s" % (
    "recording", "seconds", "IMU", "rate Hz", "missing", "ADC", "rate Hz", "missing", "skipped", "dropped", "malformed"))
adc_low, adc_high = 1023, 0
for rec in ("walk_normal/run_20261120_165434_194561", "walk_normal/run_20261120_171138_871338",
            "walk_slow/run_20261120_171758_553191", "single_leg_stance/run_20261120_171956_682989"):
    path = "data/%s/raw_serial.log" % rec
    imu = parse(path)
    adc, bad = [], 0
    for _, line in read_lines(path):
        p = line.split(",")
        if p[0] != "F":
            continue
        try:
            v = [int(x) for x in p[1:]]
            if len(p) != 13 or min(v[2:10]) < 0 or max(v[2:10]) > 1023:
                raise ValueError
            adc.append(v)                  # seq, t_ms, adc0..adc7, skipped ticks, dropped lines
        except ValueError:
            bad += 1
    span = (adc[-1][1] - adc[0][1]) / 1000.0
    say("   %-44s %7.1f | %6d %7.2f %7d | %6d %7.2f %7d %7d %7d %9d" % (
        rec, seconds(imu["rows"]), len(imu["rows"]), (len(imu["rows"]) - 1) / seconds(imu["rows"]),
        missing(imu), len(adc), (len(adc) - 1) / span,
        sum(b[0] - a[0] - 1 for a, b in zip(adc, adc[1:])), adc[-1][10] - adc[0][10], adc[-1][11] - adc[0][11], bad))
    adc_low = min(adc_low, min(min(v[2:10]) for v in adc))
    adc_high = max(adc_high, max(max(v[2:10]) for v in adc))
say("   All eight ADC readings float between %d and %d counts, as open inputs do (a connected, unloaded" % (adc_low, adc_high))
say("   channel reads 0), so these recordings test the data stream, not the insole.")

# 8 ------------------------------------------------------------------------------------------
say()
say("8. IMU on the bench, 60 s (Sprint 1 test T2, firmware v0.4.0)   [HRS-02]")
say()
log = parse("sprint1/evidence/GaitSense_Team25_T2_20261113_102534.log")
say(FRAME_HEAD)
say(frame_line("T2", log))
steps = [b[1] - a[1] for a, b in zip(log["rows"], log["rows"][1:])]
say("   time between frames: " + ", ".join("%d ms x %d" % (d, steps.count(d)) for d in sorted(set(steps))))

# 9 ------------------------------------------------------------------------------------------
say()
say("9. Earlier walking sessions, same detector and thresholds   [SRS-02, HRS-02]")
say("   %s/, IMU logger v0.5.1-dev" % SESSIONS)
say()
say(FRAME_HEAD + "  | %6s %12s %6s %10s %6s" % ("swings", "heel strikes", "cycles", "mean cycle", "stance"))
total = {"swings": 0, "strikes": 0, "cycles": 0, "seconds": 0.0}
for run, segs in (("run_20261115_163110", ("walk_slow", "walk_slow_2")),
                  ("run_20261119_105456", ("walk_slow", "walk_normal", "walk_fast")),
                  ("run_20261119_111314", ("walk_slow", "walk_normal", "walk_fast"))):
    for seg in segs:
        log = parse("%s/%s/%s.log" % (SESSIONS, run, seg))
        events, cycles, _ = detect(log["rows"])
        swings, strikes = count(events, "toe_off"), count(events, "heel_strike")
        cycle = mean(c.cycle_ms for c in cycles)
        say(frame_line("%s/%s.log" % (run[4:], seg), log) + "  | %6d %12d %6d %7.0f ms %5.0f%%" % (
            swings, strikes, len(cycles), cycle, 100 * mean(c.stance_ms for c in cycles) / cycle))
        total["swings"] += swings
        total["strikes"] += strikes
        total["cycles"] += len(cycles)
        total["seconds"] += seconds(log["rows"])
say("   total: %.1f min of walking, %d swings, %d with a heel strike (%.0f%%), %d cycles" % (
    total["seconds"] / 60, total["swings"], total["strikes"], 100.0 * total["strikes"] / total["swings"], total["cycles"]))
log = parse(SESSIONS + "/run_20261119_111314/walk_fast.log")
say("   111314/walk_fast.log: one line was cut off in the capture (line %d); %d frames in a row have no"
    % (log["malformed"][0][0], missing(log)))
say("   well-formed line there. Every other segment has every sequence number.")
say()
say("   Axis check, the lower leg flexed and extended a few times (run_20261117_205507/session.log):")
log = parse(SESSIONS + "/run_20261117_205507/session.log")
rows = log["rows"]
say("   rotation rate, RMS: gx %.1f, gy %.1f, gz %.1f dps;  mean ax %+.2f g (x points up the shank)" % tuple(
    [(sum(v[6 + i] ** 2 for v in rows) / len(rows)) ** 0.5 * DPS for i in range(3)] + [mean(v[3] for v in rows) * G]))
say("   %d error frame and %d #E line (%s) at power-up; valid frames follow from %.1f s" % (
    log["invalid"], len(log["E"]), ", ".join(log["E"]), rows[0][1] / 1000.0))

with io.open(os.path.join(HERE, "results.txt"), "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(lines_out) + "\n")
