"""GaitSense capture-log check.
Usage: python check_capture.py cal.log static_pre.log walk_normal.log ...

Full-scale ranges are read from the "#C,ODR=..." line of session.log in the same folder;
8 g / 1000 dps is assumed when that line is missing.
"""
import os
import statistics as st
import sys

CLIP = 32000  # |raw| at or above this counts as clipped
AXES = ["ax", "ay", "az", "gx", "gy", "gz"]
ACC_G_PER_LSB = {"2g": 0.000061, "4g": 0.000122, "8g": 0.000244, "16g": 0.000488}
GYRO_DPS_PER_LSB = {"250dps": 0.00875, "500dps": 0.0175, "1000dps": 0.035, "2000dps": 0.070}
DEFAULT_SCALES = (ACC_G_PER_LSB["8g"], GYRO_DPS_PER_LSB["1000dps"])

# Calibration-quality warning limits (dps). They only produce notes; the firmware does not use them.
CAL_PP_WARN = 3.0      # peak-to-peak inside the calibration window
CAL_TREND_WARN = 0.3   # first-half mean minus second-half mean: slow rotation
BIAS_DIFF_WARN = 0.2   # calibrated bias minus the mean of a static segment


def scales_from_line(line):
    """(g/LSB, dps/LSB) from '#C,ODR=104,A=8g,G=1000dps,...', or None for any other line."""
    if not line.startswith("#C,ODR="):
        return None
    kv = dict(f.split("=", 1) for f in line.strip().split(",")[1:] if "=" in f)
    a, g = ACC_G_PER_LSB.get(kv.get("A")), GYRO_DPS_PER_LSB.get(kv.get("G"))
    return (a, g) if a and g else None


def scales_for(path):
    session = os.path.join(os.path.dirname(os.path.abspath(path)), "session.log")
    for p in (path, session):
        try:
            with open(p, encoding="utf-8", errors="replace") as f:
                for line in f:
                    s = scales_from_line(line)
                    if s:
                        return s
        except OSError:
            pass
    return DEFAULT_SCALES


def check_calibration(lines, gyro_scale):
    """lines: ('S', frame) and ('K', text) in file order. Returns calibration info or None."""
    i_collect = i_ready = None
    bias_q8 = None
    for i, (kind, val) in enumerate(lines):
        if kind != "K":
            continue
        if "state=COLLECT" in val:
            i_collect, i_ready, bias_q8 = i, None, None
        elif "state=READY" in val and i_collect is not None:
            i_ready = i
        elif val.startswith("#K,BIAS") and i_ready is not None:
            kv = dict(f.split("=") for f in val.split(",")[2:])
            bias_q8 = [int(kv["q8x"]), int(kv["q8y"]), int(kv["q8z"])]
    if bias_q8 is None:
        return None
    # The frame that triggered COLLECT was logged before the #K line and is part of the firmware's sum
    first = i_collect
    while first > 0 and lines[first - 1][0] != "S":
        first -= 1
    win = [v[6:9] for k, v in lines[max(0, first - 1):i_ready] if k == "S"]
    if len(win) < 20:
        return None
    n = len(win)
    recomputed = [int(sum(w[i] for w in win) * 256 / n) for i in range(3)]
    pp = [(max(w[i] for w in win) - min(w[i] for w in win)) * gyro_scale for i in range(3)]
    half = n // 2
    trend = [abs(st.mean(w[i] for w in win[:half]) - st.mean(w[i] for w in win[half:])) * gyro_scale
             for i in range(3)]
    warns = []
    if max(pp) > CAL_PP_WARN:
        warns.append(f"too much movement in the window (peak-to-peak {max(pp):.1f} dps)")
    if max(trend) > CAL_TREND_WARN:
        warns.append(f"slow rotation in the window (half-to-half mean difference {max(trend):.2f} dps)")
    print(f"  calibration window: {n} frames  peak-to-peak " + "/".join(f"{v:.2f}" for v in pp)
          + " dps  half-to-half difference " + "/".join(f"{v:.2f}" for v in trend) + " dps"
          + ("  recomputed bias matches" if recomputed == bias_q8
             else "  (window not located exactly as in the firmware)"))
    print("  calibration quality: " + ("ok" if not warns else "bias may be unreliable -- " + "; ".join(warns)))
    return {"bias_lsb": [v / 256 for v in bias_q8], "pp": pp, "trend": trend, "warns": warns}


def check_fsr(rows, malformed=0):
    """Check shared-build F frames separately from IMU S/#F records."""
    if not rows and not malformed:
        return True
    if not rows:
        print(f"  FSR: {malformed} malformed records, no valid records")
        return False
    gaps = sum(b[0] != a[0] + 1 for a, b in zip(rows, rows[1:]))
    dt = [b[1] - a[1] for a, b in zip(rows, rows[1:])]
    bad_dt = sum(d <= 0 or d > 20 for d in dt)
    # Counters are cumulative from boot. Compare within this segment, not earlier runs.
    skipped = rows[-1][-2] - rows[0][-2]
    dropped = rows[-1][-1] - rows[0][-1]
    uncalibrated = sum(row[-11] != 1 for row in rows if len(row) in (17, 21))
    print(f"  FSR: {len(rows)} frames, seq gaps {gaps}, interval warnings {bad_dt}, "
          f"skipped ticks {skipped}, dropped log lines {dropped}, malformed {malformed}")
    if uncalibrated:
        print(f"  FSR: {uncalibrated} frames before successful calibration; contact/duration fields are not valid")
    return not (gaps or bad_dt or skipped or dropped or malformed)


def check(path, scales=None):
    acc_scale, gyro_scale = scales or scales_for(path)
    S, K, E, F, R, boots = [], [], [], [], [], 0
    fsr_rows, fsr_malformed = [], 0
    imu_drop_counts, tx_drop_counts = [], []
    imu1_frames, imu1_drop_counts = [], []
    imu1_expected = False
    imu1_errors = 0
    lines = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            p = line.split(",")
            if p[0] == "S" and len(p) == 11 and p[10] == "1":
                try:
                    S.append([int(x) for x in p[1:10]])  # seq,t_ms,t_read,ax..gz
                    lines.append(("S", S[-1]))
                except ValueError:
                    pass
            elif p[0] == "S1":
                imu1_expected = True
                try:
                    if len(p) != 11 or p[10] != "1":
                        raise ValueError("invalid IMU 1 sample")
                    seq, sample_ms, *_ = map(int, p[1:10])
                    imu1_frames.append((seq, sample_ms))
                except ValueError:
                    imu1_errors += 1
            elif p[0] == "#E1":
                imu1_expected = True
                imu1_errors += 1
            elif line.startswith("#C,imu_mux=") and "imu_channels=0:1" in p:
                imu1_expected = True
            elif p[0] == "F":
                try:
                    if len(p) not in (13, 18, 22):
                        raise ValueError("unexpected FSR frame length")
                    row = [int(x) for x in p[1:]]
                    channels = 8 if len(p) == 13 else len(p) - 14
                    if any(v < 0 or v > 1023 for v in row[2:2 + channels]):
                        raise ValueError("ADC out of range")
                    fsr_rows.append(row)
                except ValueError:
                    fsr_malformed += 1
            elif p[0] == "#K":
                K.append(line)
                lines.append(("K", line))
            elif p[0] == "#E":
                E.append(line)
            elif p[0] == '#D':
                try:
                    kv = dict(item.split('=', 1) for item in p[1:])
                    imu_drop_counts.append(int(kv['imu_dropped']))
                    if 'tx_dropped' in kv:
                        tx_drop_counts.append(int(kv['tx_dropped']))
                    if 'imu1_dropped' in kv:
                        imu1_drop_counts.append(int(kv['imu1_dropped']))
                except (ValueError, KeyError):
                    E.append('Malformed transport status: '+line)
            elif p[0] == "#F":
                F.append(line)
            elif p[0] == "#R":
                R.append(line)
            elif line.startswith("#C,GaitSense"):
                boots += 1
    print(f"==== {path}")
    imu1_ok = True
    if imu1_expected:
        pairs = list(zip(imu1_frames, imu1_frames[1:]))
        gaps = sum(b[0] != ((a[0] + 1) & 0xFFFFFFFF) for a, b in pairs)
        delays = sum(((b[1] - a[1]) & 0xFFFFFFFF) > 30 for a, b in pairs)
        drops = sum(b - a if b >= a else b for a, b in zip(imu1_drop_counts, imu1_drop_counts[1:]))
        imu1_ok = len(imu1_frames) >= 2 and not (gaps or delays or drops or imu1_errors)
        print(f"  IMU 1: {len(imu1_frames)} valid frames, {gaps} sequence gaps, "
              f"{delays} long intervals, {imu1_errors} invalid frames/error reports, {drops} unsent records")
    if len(S) < 2:
        print("  not enough valid S frames to check")
        return None
    dur = (S[-1][1] - S[0][1]) / 1000 or 0.001
    dt = [b[1] - a[1] for a, b in zip(S, S[1:])]
    gaps = sum(1 for a, b in zip(S, S[1:]) if b[0] - a[0] != 1)
    long_dt = sum(d > 30 for d in dt)
    print(f"  valid frames {len(S)}  duration {dur:.1f} s  mean rate {(len(S) - 1) / dur:.2f} Hz"
          f"  scale {acc_scale * 1000:.3f} mg/LSB, {gyro_scale * 1000:.2f} mdps/LSB")
    print(f"  t_ms step: min {min(dt)}  median {st.median(dt)}  max {max(dt)} ms  (>30 ms: {long_dt})")
    print(f"  seq gaps {gaps}   #E {len(E)}   #F {len(F)}   #R {len(R)}   boot lines {boots}")
    clipped = 0
    cols = [[s[3 + i] for s in S] for i in range(6)]
    for i, name in enumerate(AXES):
        col = cols[i]
        n = sum(abs(v) >= CLIP for v in col)
        clipped += n
        scale, unit = (acc_scale, "g") if i < 3 else (gyro_scale, "dps")
        peak = max(abs(min(col)), abs(max(col)))
        warn = "  <-- clipped" if n else ("  <-- above 80% of full scale" if peak >= 26000 else "")
        print(f"    {name}: min {min(col):6d}  max {max(col):6d}  peak {peak * scale:7.2f} {unit}"
              f"  clipped {n}{warn}")
    means = [st.mean(c) for c in cols[3:]]
    print("  gyro mean (LSB): " + ", ".join(f"{m:.1f}" for m in means))
    for k in K:
        print("  " + k)
    for e in E[:10]:
        print("  " + e)
    cal = check_calibration(lines, gyro_scale)
    # At rest the acceleration magnitude should be about 1 g. If it is clearly not,
    # the range reported in the log does not match the range the sensor is using.
    base = os.path.basename(path)
    if base == 'session.log':
        base = os.path.basename(os.path.dirname(os.path.dirname(os.path.abspath(path))))
    amag = (sum(st.mean(c) ** 2 for c in cols[:3]) ** 0.5) * acc_scale
    scale_bad = base.startswith(("static", "cal")) and not 0.85 <= amag <= 1.15
    if scale_bad:
        print(f"  !! acceleration magnitude at rest is {amag:.2f} g, not about 1 g: the range reported by "
              "the firmware does not match the sensor. Do a clean build and flash again")
    fsr_ok = check_fsr(fsr_rows, fsr_malformed)
    imu_dropped = imu_drop_counts[-1]-imu_drop_counts[0] if len(imu_drop_counts) >= 2 else 0
    if imu_drop_counts:
        print(f'  IMU unsent frames: {imu_dropped} between status snapshots; {imu_drop_counts[-1]} cumulative from boot')
    tx_rejected = sum(b-a if b >= a else b for a,b in zip(tx_drop_counts,tx_drop_counts[1:]))
    if tx_drop_counts:
        print(f'  UART rejected line enqueues: {tx_rejected} between status snapshots; '
              f'{tx_drop_counts[-1]} cumulative from boot (overlaps FSR drops)')
    ok = not (clipped or E or R or gaps or long_dt or scale_bad or imu_dropped or tx_rejected) and fsr_ok and imu1_ok
    print("  result: " + ("pass" if ok else "items to check, see above"))
    return {
        "ok": ok,
        "frames": len(S),
        "dur": dur,
        "acc_peak_g": max(max(abs(v) for v in c) for c in cols[:3]) * acc_scale,
        "gyro_peak_dps": [max(abs(v) for v in c) * gyro_scale for c in cols[3:]],
        "gyro_mean": means,
        "gyro_scale": gyro_scale,
        "clipped": clipped,
        "errors": len(E),
        "tx_rejected": tx_rejected,
        "cal": cal,
    }


def compare_bias(results):
    """results: [(segment name, return value of check)]. Compares the latest calibrated bias
    with the mean of each static segment that follows it."""
    bias = None
    printed = False
    for name, r in results:
        if not r:
            continue
        if r.get("cal"):
            bias = r["cal"]["bias_lsb"]
            continue
        if bias and name.startswith("static"):
            if not printed:
                print("\n==== Bias against static segments ====")
                printed = True
            diff = [(m - b) * r["gyro_scale"] for m, b in zip(r["gyro_mean"], bias)]
            worst = max(abs(d) for d in diff)
            note = "ok" if worst <= BIAS_DIFF_WARN else "large: this calibration or this static segment is unreliable"
            print(f"  {name}: static mean - calibrated bias = " + "/".join(f"{d:+.2f}" for d in diff)
                  + f" dps   {note}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = [(os.path.splitext(os.path.basename(p))[0], check(p)) for p in sys.argv[1:]]
    compare_bias(out)
