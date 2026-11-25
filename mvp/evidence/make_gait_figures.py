"""The four gait figures of the README's MVP Demo section, drawn with matplotlib from the walking logs.

Usage, from any folder (both folders have defaults, so no argument is needed):
    python mvp/evidence/make_gait_figures.py [<run_dir> [<prototype_dir>]] [--out <out_dir>]

    <run_dir>        capture run holding static_pre.log, walk_slow.log, walk_normal.log and walk_fast.log
                     (default: sprint2/evidence/run_20261119_220509)
    <prototype_dir>  folder that holds gait_detect.py, the offline prototype of the detector
                     (default: the prototype folder next to this script)
    --out            folder for the PNG files (default: "out" next to this script)

Figures:
    gait_fig1_passes.png    shank flexion rate at the three cadences: straight passes and turns
    gait_fig2_cycle.png     one gait cycle with the three features the detector uses
    gait_fig3_speeds.png    mean +/- SD of all steady strides at the three cadences, with the thresholds
    gait_fig4_detected.png  output of the detector prototype on 15 s of the 80 steps/min log

The script also prints the numbers these figures show: the stance and swing times of the example cycle,
and the mean swing peak and heel-strike spike at each cadence.

Requires numpy and matplotlib.
"""
import argparse
import os
import sys

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib import font_manager
from matplotlib.lines import Line2D
from matplotlib.patches import Patch

G_DPS = 0.035        # dps per LSB at +/-1000 dps
A_G = 0.000244       # g per LSB at +/-8 g
GZ_THRESHOLD = -100.0   # dps: gz below this starts a swing (SWING_THRESHOLD in the detector)
AY_THRESHOLD = 0.5      # g:   ay above this is a heel-strike spike (HEEL_THRESHOLD in the detector)
WINDOW_S = 32.0         # time span per cadence in figure 1

SURFACE = "#ffffff"
INK = "#0b0b0b"
INK2 = "#52514e"
MUTED = "#898781"
GRID = "#e1e0d9"
AXIS = "#c3c2b7"
SHADE = "#52514e"
STANCE_BG, STANCE_INK = "#c9ebd7", "#136c3c"
SWING_BG, SWING_INK = "#cfe2f5", "#1d5f9e"
PHASE_ALPHA = 0.60
THRESHOLD = "#b13333"
SPEEDS = [  # (segment file, label, metronome steps/min, colour)
    ("walk_slow", "Slow", 60, "#7c5cd6"),
    ("walk_normal", "Normal", 80, "#e0762f"),
    ("walk_fast", "Fast", 100, "#c4326b"),
]

# Segoe UI where it is installed (Windows), otherwise matplotlib's own font
HAVE_SEGOE = any(f.name == "Segoe UI" for f in font_manager.fontManager.ttflist)
FONT = "Segoe UI" if HAVE_SEGOE else "DejaVu Sans"
HEAVY = "semibold" if HAVE_SEGOE else "bold"

plt.rcParams.update({
    "font.family": FONT,
    "font.size": 10.5,
    "figure.facecolor": SURFACE,
    "axes.facecolor": SURFACE,
    "savefig.facecolor": SURFACE,
    "axes.edgecolor": AXIS,
    "axes.labelcolor": INK2,
    "axes.titlecolor": INK,
    "axes.titlesize": 11,
    "axes.titleweight": HEAVY,
    "axes.titlelocation": "left",
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.grid": True,
    "grid.color": GRID,
    "grid.linewidth": 0.6,
    "xtick.color": MUTED,
    "ytick.color": MUTED,
    "xtick.labelcolor": INK2,
    "ytick.labelcolor": INK2,
    "legend.frameon": False,
    "legend.labelcolor": INK2,
    "lines.linewidth": 1.6,
    "lines.solid_capstyle": "round",
})


# ---------------------------------------------------------------- data ----
def load(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.strip().split(",")   # S,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid
            if p[0] == "S" and len(p) == 11 and p[10] == "1":
                try:
                    rows.append([int(x) for x in p[1:10]])
                except ValueError:
                    pass
    a = np.array(rows, dtype=float)
    return {"t": (a[:, 1] - a[0, 1]) / 1000.0, "acc": a[:, 3:6] * A_G, "gyr": a[:, 6:9]}


def analyse(run_dir, seg):
    """Bias-correct one walking segment and find turns, swing peaks and stride events."""
    bias = load(os.path.join(run_dir, "static_pre.log"))["gyr"].mean(axis=0)
    d = load(os.path.join(run_dir, seg + ".log"))
    t = d["t"]
    n = len(t)
    gx = (d["gyr"][:, 0] - bias[0]) * G_DPS
    gz = (d["gyr"][:, 2] - bias[2]) * G_DPS
    ay = d["acc"][:, 1]

    # turn = more than 60 deg of rotation about the shank axis within +/-1 s
    yaw = np.concatenate([[0.0], np.cumsum(gx[1:] * np.diff(t))])
    w = 104
    idx = np.arange(n)
    turn = np.abs(yaw[np.minimum(n - 1, idx + w)] - yaw[np.maximum(0, idx - w)]) > 60.0
    edges = np.flatnonzero(np.diff(turn.astype(int)))
    starts = [e + 1 for e in edges if not turn[e]]
    ends = [e for e in edges if turn[e]]
    if turn[0]:
        starts = [0] + starts
    if turn[-1]:
        ends = ends + [n - 1]
    turns = list(zip(starts, ends))

    # swing peak = local minimum of gz below an amplitude-scaled threshold
    thr = -0.45 * abs(np.percentile(gz, 1))
    peaks = []
    for i in range(1, n - 1):
        if gz[i] < thr and gz[i] <= gz[i - 1] and gz[i] <= gz[i + 1]:
            if not peaks or t[i] - t[peaks[-1]] > 0.45:
                peaks.append(i)
            elif gz[i] < gz[peaks[-1]]:
                peaks[-1] = i

    # passes = straight stretches between turns
    bounds = [0] + [x for s, e in turns for x in (s, e)] + [n - 1]
    passes = [(bounds[k], bounds[k + 1]) for k in range(0, len(bounds), 2)]

    strides = []  # one entry per swing-peak-to-swing-peak interval inside a pass
    for a, b in passes:
        p = [i for i in peaks if a <= i <= b]
        for k in range(len(p) - 1):
            strides.append({
                "p0": p[k], "p1": p[k + 1],
                "dur": t[p[k + 1]] - t[p[k]],
                "edge": k == 0 or k == len(p) - 2,   # first / last stride of a pass
            })

    def heel_strike(pk):  # largest ay sample 60..600 ms after the swing peak
        m = np.flatnonzero((t >= t[pk] + 0.06) & (t <= t[pk] + 0.60))
        return int(m[np.argmax(ay[m])]) if len(m) else None

    def toe_off(pk):      # largest gz sample 100..700 ms before the swing peak
        m = np.flatnonzero((t >= t[pk] - 0.70) & (t <= t[pk] - 0.10))
        return int(m[np.argmax(gz[m])]) if len(m) else None

    return {"t": t, "gx": gx, "gz": gz, "ay": ay, "turn": turn, "turns": turns,
            "peaks": peaks, "strides": strides, "heel_strike": heel_strike,
            "toe_off": toe_off, "yaw": yaw}


def steady_peaks(r):
    """Swing peaks that end a steady (non-edge) stride."""
    return [s["p1"] for s in r["strides"] if not s["edge"]]


def aligned(t, y, centres, lo, hi, step=0.01):
    grid = np.arange(lo, hi + step / 2, step)
    out = [np.interp(grid, t - t[c], y) for c in centres
           if t[c] + lo >= t[0] and t[c] + hi <= t[-1]]
    return grid, np.array(out)


def run_prototype(proto, path):
    """Raw frames as the detector sees them, its events and cycles, and the landings it gave up on."""
    frames = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.strip().split(",")
            if p[0] == "S" and len(p) == 11 and p[10] == "1":
                frames.append((int(p[2]), int(p[5]), int(p[9])))   # t_ms, ay_raw, gz_raw
    det = proto.GaitDetector()
    events, cycles, gave_up = [], [], []
    for frame in frames:
        before = det.state
        recs = det.update(*frame)
        events += [x for x in recs if isinstance(x, proto.Event)]
        cycles += [x for x in recs if isinstance(x, proto.Cycle)]
        if before == proto.LANDING and det.state == proto.IDLE and not recs:
            gave_up.append(frame[0])                               # landing timeout: no spike came
    return frames, events, cycles, gave_up


def save(fig, out, name):
    path = os.path.join(out, name)
    fig.savefig(path, dpi=160)
    plt.close(fig)
    print("wrote", path)


def signed(v, fmt):
    """Number with a typographic minus sign."""
    return ("−" if v < 0 else "") + format(abs(v), fmt)


# ------------------------------------- figure 1: raw data, three cadences ----
def fig_passes(R, out):
    views = []
    for seg, label, bpm, col in SPEEDS:
        r = R[seg]
        t = r["t"]
        s, e = r["turns"][len(r["turns"]) // 2]          # centre on the middle turn
        lo = (t[s] + t[e]) / 2 - WINDOW_S / 2
        lo = min(max(lo, 0.0), max(0.0, t[-1] - WINDOW_S))
        views.append((r, label, bpm, col, lo, (t >= lo) & (t <= lo + WINDOW_S)))
    y_lo = min(v[0]["gz"][v[5]].min() for v in views) - 80
    y_hi = max(v[0]["gz"][v[5]].max() for v in views) + 40

    fig, axes = plt.subplots(3, 1, figsize=(12, 6.7), sharex=True,
                             gridspec_kw=dict(hspace=0.34, top=0.955, bottom=0.085, left=0.06, right=0.992))
    for ax, (r, label, bpm, col, lo, m) in zip(axes, views):
        t, gz = r["t"], r["gz"]
        hi = lo + WINDOW_S
        ax.plot(t[m] - lo, gz[m], color=col, lw=1.5)
        if ax is axes[0]:
            straight = [p for p in r["peaks"] if lo <= t[p] <= hi and not r["turn"][p]]
            k = straight[1]
            ax.annotate("One forward swing of the left leg:\none deep negative peak", xy=(t[k] - lo, gz[k]),
                        xytext=(24, -17), textcoords="offset points", ha="left", va="center", color=INK,
                        fontsize=10, linespacing=1.4,
                        arrowprops=dict(arrowstyle="-", color=INK2, lw=0.9, shrinkA=2, shrinkB=3))
        for s, e in r["turns"]:
            if t[e] < lo or t[s] > hi:
                continue
            xa, xb = max(t[s], lo) - lo, min(t[e], hi) - lo
            ax.axvspan(xa, xb, color=SHADE, alpha=0.10, lw=0, zorder=0)
            if t[s] >= lo and t[e] <= hi:                 # label only turns that are fully in view
                ax.text((xa + xb) / 2, 0.95, "Turn", transform=ax.get_xaxis_transform(), ha="center", va="top",
                        color=INK2, fontsize=9.5)
        ax.set_title("%s, %d steps/min   |   Gyro z: shank flexion rate" % (label, bpm))
        ax.set_ylim(y_lo, y_hi)
        ax.set_xlim(0, WINDOW_S)
        ax.axhline(0, color=AXIS, lw=0.8, zorder=0)
        ax.set_ylabel("gz (°/s)")
    axes[-1].set_xlabel("Time (s)")
    save(fig, out, "gait_fig1_passes.png")


# ------------------------------------------- figure 2: one gait cycle ----
def fig_cycle(R, out):
    r = R["walk_normal"]
    t, gz, ay = r["t"], r["gz"], r["ay"]
    cand = [s for s in r["strides"] if not s["edge"]]
    med = np.median([s["dur"] for s in cand])
    hs_amp = np.median([ay[r["heel_strike"](s["p1"])] for s in cand])
    # the stride whose duration and heel-strike spikes are closest to the median
    s = min(cand, key=lambda s: abs(s["dur"] - med) / med
            + abs(ay[r["heel_strike"](s["p1"])] - hs_amp) / hs_amp
            + abs(ay[r["heel_strike"](s["p0"])] - hs_amp) / hs_amp)
    ic0, ic1 = r["heel_strike"](s["p0"]), r["heel_strike"](s["p1"])
    to, pk = r["toe_off"](s["p1"]), s["p1"]
    t0 = t[ic0]
    m = (t >= t0 - 0.25) & (t <= t[ic1] + 0.25)
    x = t[m] - t0
    x_to, x_pk, x_ic1 = t[to] - t0, t[pk] - t0, t[ic1] - t0

    fig, (a1, a2) = plt.subplots(2, 1, figsize=(10, 6.4), sharex=True,
                                 gridspec_kw=dict(hspace=0.17, top=0.955, bottom=0.09, left=0.078, right=0.985))
    a1.plot(x, gz[m], color=INK, lw=2)
    a2.plot(x, ay[m], color=INK, lw=2)
    a1.set_title("Gyro z: shank flexion rate")
    a2.set_title("Accel y: impact axis")
    a1.set_ylabel("Angular rate (°/s)")
    a2.set_ylabel("Acceleration (g)")
    a2.set_xlabel("Time since heel strike (s)")

    # room inside the top panel for the stance / swing bar, and below the curve for a label
    y_lo, y_hi = gz[m].min() - 150, gz[m].max()
    span = y_hi - y_lo
    a1.set_ylim(y_lo, y_hi + 0.34 * span)
    y_bar, y_txt = y_hi + 0.13 * span, y_hi + 0.23 * span
    a2.set_ylim(ay[m].min() - 0.2, ay[m].max() + 0.55)

    for ax in (a1, a2):
        ax.axhline(0, color=AXIS, lw=0.8, zorder=0.5)
        ax.axvspan(0.0, x_to, color=STANCE_BG, alpha=PHASE_ALPHA, lw=0, zorder=0)
        ax.axvspan(x_to, x_ic1, color=SWING_BG, alpha=PHASE_ALPHA, lw=0, zorder=0)
        for xv in (0.0, x_to, x_pk, x_ic1):
            ax.axvline(xv, color=MUTED, lw=0.9, ls=(0, (4, 3)), zorder=1)
        ax.margins(x=0)

    stance, swing, cyc = x_to, x_ic1 - x_to, x_ic1
    for xa, xb in ((0.0, x_to), (x_to, x_ic1)):
        a1.annotate("", xy=(xa, y_bar), xytext=(xb, y_bar), arrowprops=dict(arrowstyle="<->", color=INK2, lw=1))
    a1.text(x_to / 2, y_txt, "Stance  %.2f s  (%.0f%%)" % (stance, 100 * stance / cyc),
            ha="center", va="center", color=STANCE_INK, fontsize=10.5, fontweight=HEAVY)
    a1.text((x_to + x_ic1) / 2, y_txt, "Swing  %.2f s  (%.0f%%)" % (swing, 100 * swing / cyc),
            ha="center", va="center", color=SWING_INK, fontsize=10.5, fontweight=HEAVY)

    def note(ax, xy, text, dx, dy, ha="left"):
        ax.annotate(text, xy=xy, xytext=(dx, dy), textcoords="offset points", ha=ha, va="center",
                    color=INK, fontsize=10, linespacing=1.4,
                    arrowprops=dict(arrowstyle="-", color=INK2, lw=0.9, shrinkA=2, shrinkB=4))
        ax.plot(*xy, "o", ms=7, mfc=SURFACE, mec=INK, mew=1.5, zorder=5)

    note(a1, (x_to, gz[to]), "Toe-off candidate:\ngz maximum before swing", -20, -74, ha="right")
    note(a1, (x_pk, gz[pk]), "Mid-swing peak\n%s °/s" % signed(gz[pk], ".0f"), -16, -19, ha="right")
    note(a2, (0.0, ay[ic0]), "Heel strike:\nimpact spike %.1f g" % ay[ic0], 18, 4)
    note(a2, (x_ic1, ay[ic1]), "Next heel strike\n= end of gait cycle", -16, 4, ha="right")
    lag = x_ic1 - x_pk
    a2.annotate("", xy=(x_pk, 1.25), xytext=(x_ic1, 1.25), arrowprops=dict(arrowstyle="<->", color=INK2, lw=1))
    a2.text(x_pk - 0.02, 1.25, "%.0f ms from mid-swing\npeak to heel strike" % (1000 * lag), ha="right",
            va="center", color=INK, fontsize=10, linespacing=1.4)
    save(fig, out, "gait_fig2_cycle.png")
    return dict(stance_s=stance, swing_s=swing, stance_pct=100 * stance / cyc, peak_dps=gz[pk],
                spike_g=ay[ic0], lag_ms=1000 * lag)


# ------------------------------ figure 3: mean stride, three cadences ----
def fig_speeds(R, out):
    fig, (a1, a2) = plt.subplots(2, 1, figsize=(10, 7.4),
                                 gridspec_kw=dict(hspace=0.34, top=0.955, bottom=0.075, left=0.078, right=0.985))
    handles, stats = [], []
    for seg, label, bpm, col in SPEEDS:
        r = R[seg]
        pk = steady_peaks(r)
        g, m = aligned(r["t"], r["gz"], pk, -0.8, 0.8)
        a1.fill_between(g, m.mean(0) - m.std(0), m.mean(0) + m.std(0), color=col, alpha=0.22, lw=0)
        a1.plot(g, m.mean(0), color=col, lw=2)
        hs = [r["heel_strike"](p) for p in pk]
        g2, m2 = aligned(r["t"], r["ay"], hs, -0.30, 0.30)
        a2.fill_between(g2, m2.mean(0) - m2.std(0), m2.mean(0) + m2.std(0), color=col, alpha=0.22, lw=0)
        a2.plot(g2, m2.mean(0), color=col, lw=2)
        k = np.argmin(m.mean(0))
        a1.annotate("%s  %s °/s" % (label, signed(m.mean(0)[k], ".0f")), xy=(g[k], m.mean(0)[k]),
                    xytext=(46, 0), textcoords="offset points", ha="left", va="center", color=INK, fontsize=10,
                    arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8, shrinkA=2, shrinkB=3))
        k2 = np.argmax(m2.mean(0))
        a2.annotate("%s  %.1f g" % (label, m2.mean(0)[k2]), xy=(g2[k2], m2.mean(0)[k2]),
                    xytext=(40, 0), textcoords="offset points", ha="left", va="center", color=INK, fontsize=10,
                    arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8, shrinkA=2, shrinkB=3))
        handles.append(Line2D([], [], color=col, lw=2.5, label="%s, %d steps/min  (n = %d)" % (label, bpm, len(m))))
        stats.append((bpm, len(m), float(m.mean(0)[k]), float(m2.mean(0)[k2])))
    for ax in (a1, a2):
        ax.axhline(0, color=AXIS, lw=0.8, zorder=0)
        ax.axvline(0, color=MUTED, lw=0.9, ls=(0, (4, 3)), zorder=1)
        ax.margins(x=0)
    a1.axhline(GZ_THRESHOLD, color=THRESHOLD, lw=1.3, ls=(0, (6, 3)), zorder=2)
    a1.text(-0.785, GZ_THRESHOLD + 9, "Detection threshold %s °/s" % signed(GZ_THRESHOLD, ".0f"),
            color=THRESHOLD, fontsize=10, ha="left", va="bottom")
    a2.axhline(AY_THRESHOLD, color=THRESHOLD, lw=1.3, ls=(0, (6, 3)), zorder=2)
    a2.text(-0.295, AY_THRESHOLD + 0.10, "Detection threshold %.1f g" % AY_THRESHOLD,
            color=THRESHOLD, fontsize=10, ha="left", va="bottom")
    a1.set_title("Gyro z, aligned on the mid-swing peak")
    a1.set_xlabel("Time relative to mid-swing peak (s)")
    a1.set_ylabel("Angular rate (°/s)")
    a2.set_title("Accel y, aligned on the heel-strike spike")
    a2.set_xlabel("Time relative to heel-strike spike (s)")
    a2.set_ylabel("Acceleration (g)")
    handles.append(Patch(fc=INK2, alpha=0.25, lw=0, label="Band = ± 1 SD"))
    a1.legend(handles=handles, loc="lower left", fontsize=9.5, borderaxespad=0.8)
    save(fig, out, "gait_fig3_speeds.png")
    return stats


# ------------------------- figure 4: the prototype's output on a stretch ----
def fig_detected(R, proto, run, out, start_after_turn=-1.6, span=15.0):
    frames, events, cycles, gave_up = run
    t0 = frames[0][0]
    t = np.array([(f[0] - t0) / 1000.0 for f in frames])
    ay = np.array([f[1] * proto.G_PER_LSB for f in frames])
    gz = np.array([f[2] * proto.DPS_PER_LSB for f in frames])
    r = R["walk_normal"]
    s, e = r["turns"][len(r["turns"]) // 2]
    lo = r["t"][e] + start_after_turn        # start shortly before the middle turn ends
    hi = lo + span
    m = (t >= lo) & (t <= hi)

    def points(kind, scale):
        pts = [((ev.t_ms - t0) / 1000.0, ev.value * scale) for ev in events if ev.kind == kind]
        pts = [(a - lo, b) for a, b in pts if lo <= a <= hi]
        return [a for a, _ in pts], [b for _, b in pts]

    # swing phase = toe-off to the heel strike that follows it
    ev2 = [x for x in events if x.kind != "swing_peak"]
    swings = [((a.t_ms - t0) / 1000.0, (b.t_ms - t0) / 1000.0) for a, b in zip(ev2, ev2[1:])
              if (a.kind, b.kind) == ("toe_off", "heel_strike")]

    fig, (a1, a2) = plt.subplots(2, 1, figsize=(12, 6.0), sharex=True,
                                 gridspec_kw=dict(hspace=0.20, top=0.95, bottom=0.155, left=0.06, right=0.992))
    a1.plot(t[m] - lo, gz[m], color=INK, lw=1.5)
    a2.plot(t[m] - lo, ay[m], color=INK, lw=1.5)
    for ax in (a1, a2):
        ax.axhline(0, color=AXIS, lw=0.8, zorder=0.5)
        for xa, xb in swings:
            if xb < lo or xa > hi:
                continue
            ax.axvspan(max(xa, lo) - lo, min(xb, hi) - lo, color=SWING_BG, alpha=PHASE_ALPHA, lw=0, zorder=0)
        ax.set_xlim(0, span)
    x_to, y_to = points("toe_off", proto.DPS_PER_LSB)
    x_pk, y_pk = points("swing_peak", proto.DPS_PER_LSB)
    x_hs, y_hs = points("heel_strike", proto.G_PER_LSB)
    a1.plot(x_to, [y + 30 for y in y_to], "^", ls="", ms=7.5, mfc=SURFACE, mec=INK, mew=1.4, zorder=5)
    a1.plot(x_pk, [y - 34 for y in y_pk], "v", ls="", ms=7, mfc=INK, mec=SURFACE, mew=0.7, zorder=5)
    a2.plot(x_hs, y_hs, "o", ls="", ms=8, mfc="none", mec=INK, mew=1.5, zorder=5)
    a1.axhline(GZ_THRESHOLD, color=THRESHOLD, lw=1.2, ls=(0, (6, 3)), zorder=2)
    a2.axhline(AY_THRESHOLD, color=THRESHOLD, lw=1.2, ls=(0, (6, 3)), zorder=2)
    a1.set_ylim(gz[m].min() - 75, gz[m].max() + 85)
    a2.set_ylim(ay[m].min() - 0.25, ay[m].max() + 0.55)
    a1.set_title("Gyro z: shank flexion rate")
    a2.set_title("Accel y: impact axis")
    a1.set_ylabel("°/s")
    a2.set_ylabel("g")
    a2.set_xlabel("Time (s)")

    tip = dict(va="center", color=INK, fontsize=10, linespacing=1.4,
               arrowprops=dict(arrowstyle="-", color=INK2, lw=0.9, shrinkA=3, shrinkB=4))
    ignored = None
    if x_to:
        pre = (t >= lo) & (t <= lo + x_to[0])            # before the first swing in view
        k = np.flatnonzero(pre)[np.argmax(ay[pre])]
        if ay[k] > AY_THRESHOLD:                         # above the threshold, yet not a landing
            ignored = (float(t[k] - lo), float(ay[k]))
            a2.annotate("Above the threshold,\nbut no swing before it:\nnot a heel strike", xy=ignored,
                        xytext=(0.12, 2.45), ha="left", **tip)
    lost = [(g - t0) / 1000.0 - lo for g in gave_up if lo <= (g - t0) / 1000.0 <= hi]
    for g in lost:                                       # a landing the detector gave up on
        a2.annotate("Soft landing, no spike:\ngiven up after 400 ms,\ncounted as missed", xy=(g - 0.22, 0.14),
                    xytext=(span - 0.08, 2.45), ha="right", **tip)

    handles = [
        Line2D([], [], marker="^", ls="", ms=8, mfc=SURFACE, mec=INK, mew=1.4, label="Toe-off"),
        Line2D([], [], marker="v", ls="", ms=7.5, mfc=INK, mec=SURFACE, label="Mid-swing peak"),
        Line2D([], [], marker="o", ls="", ms=8, mfc="none", mec=INK, mew=1.5, label="Heel strike"),
        Patch(fc=SWING_BG, alpha=PHASE_ALPHA, lw=0, label="Detected swing phase (toe-off to heel strike)"),
        Line2D([], [], color=THRESHOLD, lw=1.3, ls=(0, (6, 3)),
               label="Detection thresholds (%s °/s, %.1f g)" % (signed(GZ_THRESHOLD, ".0f"), AY_THRESHOLD)),
    ]
    fig.legend(handles=handles, loc="lower left", bbox_to_anchor=(0.052, 0.004), ncol=5, fontsize=9.5,
               columnspacing=2.0, handletextpad=0.6)
    save(fig, out, "gait_fig4_detected.png")
    return dict(toe_offs=len(x_to), swing_peaks=len(x_pk), heel_strikes=len(x_hs), missed=len(lost),
                ignored_bump_g=None if ignored is None else round(ignored[1], 2))


# ----------------------------------------------------------------- main ---
def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description="Draw the gait figures of the README's MVP Demo section from the walking logs.")
    ap.add_argument("run_dir", nargs="?", default=os.path.join(root, "sprint2", "evidence", "run_20261119_220509"),
                    help="capture run with static_pre.log and walk_slow/normal/fast.log")
    ap.add_argument("prototype_dir", nargs="?", default=os.path.join(here, "prototype"),
                    help="folder that holds gait_detect.py")
    ap.add_argument("--out", default=os.path.join(here, "out"), help="folder for the PNG files")
    args = ap.parse_args()

    sys.path.insert(0, args.prototype_dir)
    import gait_detect as proto

    os.makedirs(args.out, exist_ok=True)
    R = {seg: analyse(args.run_dir, seg) for seg, *_ in SPEEDS}
    run = run_prototype(proto, os.path.join(args.run_dir, "walk_normal.log"))

    fig_passes(R, args.out)
    cycle = fig_cycle(R, args.out)
    speeds = fig_speeds(R, args.out)
    detected = fig_detected(R, proto, run, args.out)

    print("cycle:", {k: round(float(v), 3) for k, v in cycle.items()})
    print("speeds (steps/min, n, mean peak in dps, mean spike in g):",
          [(b, n, round(v, 1), round(s, 2)) for b, n, v, s in speeds])
    print("detector on walk_normal.log: %d events, %d cycles, %d landings given up"
          % (len(run[1]), len(run[2]), len(run[3])))
    print("window of figure 4:", detected)


if __name__ == "__main__":
    main()
