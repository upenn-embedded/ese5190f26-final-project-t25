"""Run the gait detector on capture logs; save an event table and a check plot.

Usage:
    python run_detect.py <segment.log> [<segment.log> ...]

For each log, writes <run>_<segment>_events.csv, _cycles.csv and _check.png to ./out/
"""
import sys
from pathlib import Path
from statistics import mean, median

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

from gait_detect import DPS_PER_LSB, G_PER_LSB, Cycle, Event, GaitDetector

OUT = Path(__file__).parent / "out"
ROW_SECONDS = 30          # time span of one row in the check plot

plt.rcParams.update({
    "font.family": "Segoe UI", "figure.facecolor": "#fcfcfb", "axes.facecolor": "#fcfcfb",
    "axes.edgecolor": "#c3c2b7", "axes.labelcolor": "#52514e", "axes.grid": True,
    "grid.color": "#e1e0d9", "grid.linewidth": 0.6, "axes.spines.top": False,
    "axes.spines.right": False, "xtick.color": "#898781", "ytick.color": "#898781",
    "legend.frameon": False,
})


def load(path):
    """Valid S lines -> list of (t_ms, ay_raw, gz_raw)."""
    frames = []
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.strip().split(",")   # S,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid
        if p[0] == "S" and len(p) == 11 and p[10] == "1":
            frames.append((int(p[2]), int(p[5]), int(p[9])))
    return frames


def detect(frames):
    """Returns (events, cycles)."""
    detector = GaitDetector()
    records = [r for frame in frames for r in detector.update(*frame)]
    return ([r for r in records if isinstance(r, Event)],
            [r for r in records if isinstance(r, Cycle)])


def report(name, events, cycles):
    count = {k: sum(e.kind == k for e in events) for k in ("toe_off", "swing_peak", "heel_strike")}
    delay = {k: mean(e.detected_ms - e.t_ms for e in events if e.kind == k) for k in count}
    cycle = mean(c.cycle_ms for c in cycles)
    stance = mean(c.stance_ms for c in cycles)
    print(f"{name}: {count['toe_off']} toe-offs, {count['swing_peak']} swing peaks, "
          f"{count['heel_strike']} heel strikes, {len(cycles)} cycles")
    print(f"  cycle {cycle:.0f} ms (median {median(c.cycle_ms for c in cycles):.0f}) = "
          f"stance {stance:.0f} ms + swing {cycle - stance:.0f} ms (stance {100 * stance / cycle:.0f}%)")
    print(f"  detection delay: toe-off {delay['toe_off']:.0f} ms, "
          f"swing peak {delay['swing_peak']:.0f} ms, heel strike {delay['heel_strike']:.0f} ms")


def save_table(path, header, rows):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(header + "\n")
        for row in rows:
            f.write(",".join(map(str, row)) + "\n")


def save_check_plot(path, frames, events):
    """Whole segment in rows of ROW_SECONDS: gz with toe-offs and swing peaks, ay with heel strikes."""
    t0 = frames[0][0]
    t = [(f[0] - t0) / 1000 for f in frames]
    ay = [f[1] * G_PER_LSB for f in frames]
    gz = [f[2] * DPS_PER_LSB for f in frames]

    def points(kind, scale):
        return zip(*(((e.t_ms - t0) / 1000, e.value * scale) for e in events if e.kind == kind))

    # swing phase = toe-off to the heel strike that follows it
    e = [x for x in events if x.kind != "swing_peak"]
    swings = [((a.t_ms - t0) / 1000, (b.t_ms - t0) / 1000) for a, b in zip(e, e[1:])
              if (a.kind, b.kind) == ("toe_off", "heel_strike")]

    rows = int(t[-1] // ROW_SECONDS) + 1
    fig, axes = plt.subplots(2 * rows, 1, figsize=(14, 3.4 * rows), layout="constrained")
    for row in range(rows):
        ax_gz, ax_ay = axes[2 * row], axes[2 * row + 1]
        ax_gz.plot(t, gz, color="#2a78d6", lw=1.2)
        ax_gz.plot(*points("toe_off", DPS_PER_LSB), "^", mfc="#fcfcfb", mec="#0b0b0b", ms=7, label="Toe-off")
        ax_gz.plot(*points("swing_peak", DPS_PER_LSB), "v", color="#0b0b0b", ms=6, label="Swing peak")
        ax_ay.plot(t, ay, color="#eb6834", lw=1.2)
        ax_ay.plot(*points("heel_strike", G_PER_LSB), "o", mfc="none", mec="#0b0b0b", ms=7, label="Heel strike")
        ax_gz.set_ylabel("gz (dps)")
        ax_ay.set_ylabel("ay (g)")
        for ax in (ax_gz, ax_ay):
            for start, end in swings:
                ax.axvspan(start, end, color="#52514e", alpha=0.10, lw=0, zorder=0)
            ax.set_xlim(row * ROW_SECONDS, (row + 1) * ROW_SECONDS)
    axes[0].legend(loc="upper right", ncol=2)
    axes[1].legend(loc="upper right")
    axes[-1].set_xlabel("Time (s)   |   shaded = swing phase, from toe-off to heel strike")
    fig.savefig(path, dpi=110)
    plt.close(fig)


def main():
    OUT.mkdir(exist_ok=True)
    for arg in sys.argv[1:]:
        log = Path(arg)
        name = f"{log.parent.name}_{log.stem}"
        frames = load(log)
        events, cycles = detect(frames)
        report(name, events, cycles)
        save_table(OUT / f"{name}_events.csv", "kind,t_ms,value_raw,detected_ms", events)
        save_table(OUT / f"{name}_cycles.csv", "t_ms,cycle_ms,stance_ms,swing_ms", cycles)
        save_check_plot(OUT / f"{name}_check.png", frames, events)


if __name__ == "__main__":
    main()
