"""Render the frames of a short approach video from one flown LidarAGL twin run.

Every number on every frame comes from the run's own output files:

    <run>/<scenario>.csv       10 Hz trace: t_s, agl_ft, vs_fpm, on_ground, box_on,
                               running, armed, sensor_dark, tone_dbfs, tone_hz, voice, ...
    <run>/<scenario>.agl.json  `words`     each word the box spoke (t_s, end_s, clip,
                                           class, true_agl_ft)
                               `crossings` each callout rung the aircraft crossed
                                           (rung_ft, t_s, outcome, word_t_s)
                               `fw_version`, `seed`

Nothing is invented: the plane's height is the trace's true agl_ft, interpolated at
the frame time; the callout banner shows a word exactly from its record's t_s to its
end_s; the log lists the words and the rungs whose outcome was not on_time (e.g.
skipped_d069) at the times the run recorded them.

What is schematic (and says so on every frame): the side view's horizontal axis.
The run has no along-track position, so the plane scrolls at a constant ground speed,
i.e. the horizontal axis is simply sim time. The runway strip is drawn under each
place where the approach bottomed out (a touchdown, or the low point of a go-around).

Crop rule (real time, 1 s sim = 1 s video):
    start = first word's t_s - 30 s
    end   = max(touchdown, last word's end_s, last crossing's t_s) + 5 s
    where touchdown = the last on_ground 0 -> 1 edge after the first word (the final
    landing; a go-around's low pass that never touches is not one). Both ends are
    clamped to the trace.

Usage:
    python -I sim/twin/agl/tools/render_approach_video.py \
        --run <folder holding the run files> --scenario nominal_flare_s1 \
        --out <frames folder> --fps 30

Frames are written as <out>/frame_0001.png, frame_0002.png, ... at 1280x720.
"""

import argparse
import csv
import json
import math
import os
import sys
import time
from multiprocessing import Pool, cpu_count

import numpy as np

sys.stdout.reconfigure(encoding="utf-8")

# ---------------------------------------------------------------------------
# Look
# ---------------------------------------------------------------------------
W_PX, H_PX, DPI = 1280, 720, 100
BG = "#0e1116"
PANEL = "#161b22"
FG = "#e6edf3"
MUTED = "#6e7681"
GRID = "#30363d"
ACCENT = "#58a6ff"   # plane, trace
CALL = "#3fb950"     # a word spoken on time
WARN = "#d29922"     # a word late / other class
BAD = "#f85149"      # missed, sensor dark
RUNWAY = "#484f58"
GROUND = "#1f2a1f"

CROP_LEAD_S = 30.0   # seconds before the first word
CROP_TAIL_S = 5.0    # seconds after touchdown / the last event
SIDE_BACK_S = 45.0   # side view shows this much of the past ...
SIDE_AHEAD_S = 15.0  # ... and this much ahead of the plane (empty: nothing drawn ahead)
WORD_DEFAULT_S = 0.6  # banner time for a word whose record has no end
LOG_LINES = 16

# Discrete columns are sampled as the last value at or before the frame time (a step);
# continuous ones are interpolated linearly between the 10 Hz samples.
STEP_COLS = ("on_ground", "box_on", "running", "armed", "sensor_dark", "voice",
             "tone_dbfs", "tone_hz")
LINEAR_COLS = ("agl_ft", "vs_fpm")


# ---------------------------------------------------------------------------
# Reading the run
# ---------------------------------------------------------------------------
def load_run(run_dir, scenario):
    """Read the trace and the word / crossing records of one run, nothing else."""
    csv_path = os.path.join(run_dir, scenario + ".csv")
    agl_path = os.path.join(run_dir, scenario + ".agl.json")
    with open(csv_path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    head = rows[0]
    need = ("t_s",) + STEP_COLS + LINEAR_COLS
    missing = [c for c in need if c not in head]
    if missing:
        raise SystemExit(f"{csv_path}: missing columns {missing}")
    body = np.array([[float(v) for v in r] for r in rows[1:] if r], dtype=float)
    trace = {c: body[:, head.index(c)] for c in need}

    with open(agl_path, encoding="utf-8") as f:
        agl = json.load(f)
    words = sorted(agl["words"], key=lambda w: w["t_s"])
    crossings = sorted(agl["crossings"], key=lambda c: c["t_s"])
    return {
        "scenario": scenario,
        "seed": agl.get("seed"),
        "fw": agl.get("fw_version", "?"),
        "trace": trace,
        "words": words,
        "crossings": crossings,
        "csv": csv_path,
        "agl_json": agl_path,
    }


def word_end(w):
    """A word's banner end: its record's end_s, else t_s + 0.6 s."""
    e = w.get("end_s")
    if e is None or e < w["t_s"]:
        return w["t_s"] + WORD_DEFAULT_S
    return e


def crop(run):
    """The crop rule from the module docstring; returns (t0, t1, touchdown or None)."""
    tr = run["trace"]
    t, g = tr["t_s"], tr["on_ground"]
    words = run["words"]
    if not words:
        raise SystemExit("the run spoke no words: nothing to film")
    first = words[0]["t_s"]
    edges = [t[i] for i in range(1, len(t)) if g[i] >= 0.5 > g[i - 1] and t[i] > first]
    touchdown = edges[-1] if edges else None
    last = max([word_end(w) for w in words] + [c["t_s"] for c in run["crossings"]]
               + ([touchdown] if touchdown is not None else []))
    t0 = max(t[0], first - CROP_LEAD_S)
    t1 = min(t[-1], last + CROP_TAIL_S)
    return t0, t1, touchdown


def runway_anchors(run, t0, t1):
    """Times the approach bottomed out: the lowest point of each stretch below 50 ft
    inside the crop (the first on_ground sample if that stretch touches down)."""
    tr = run["trace"]
    t, h, g = tr["t_s"], tr["agl_ft"], tr["on_ground"]
    inside = (t >= t0) & (t <= t1)
    low = inside & (h < 50.0)
    anchors, i, n = [], 0, len(t)
    while i < n:
        if not low[i]:
            i += 1
            continue
        j = i
        while j < n and low[j]:
            j += 1
        seg = np.arange(i, j)
        on = seg[g[seg] >= 0.5]
        anchors.append(t[on[0]] if len(on) else t[seg[np.argmin(h[seg])]])
        i = j
    return anchors


def sample(trace, tf):
    """All columns at frame time tf: linear for agl/vs, step for the state bits."""
    t = trace["t_s"]
    out = {c: float(np.interp(tf, t, trace[c])) for c in LINEAR_COLS}
    k = int(np.clip(np.searchsorted(t, tf, side="right") - 1, 0, len(t) - 1))
    for c in STEP_COLS:
        out[c] = float(trace[c][k])
    return out


def log_entries(run):
    """The running log: every word (with its own time and true height) and every rung
    whose outcome was not on_time (muted when skipped/excused, red when missed)."""
    tr = run["trace"]
    ents = []
    for w in run["words"]:
        colour = CALL if w.get("class") == "on_time" else WARN
        ents.append((w["t_s"], f"{w['t_s']:7.2f} s  {w['clip'].upper():<14}"
                     f"{w['true_agl_ft']:6.1f} ft  {w.get('class', '')}", colour))
    for c in run["crossings"]:
        oc = c.get("outcome", "")
        if oc == "on_time":
            continue  # its word is already in the log
        colour = BAD if "miss" in oc else MUTED
        h = float(np.interp(c["t_s"], tr["t_s"], tr["agl_ft"]))
        label = f"rung {c['rung_ft']:g} ft"
        ents.append((c["t_s"], f"{c['t_s']:7.2f} s  {label:<14}{h:6.1f} ft  {oc}", colour))
    ents.sort(key=lambda e: e[0])
    return ents


# ---------------------------------------------------------------------------
# Drawing (one figure per worker process, its artists updated per frame)
# ---------------------------------------------------------------------------
def _sqrt_fwd(y):
    y = np.asarray(y, dtype=float)
    return np.sign(y) * np.sqrt(np.abs(y))


def _sqrt_inv(y):
    y = np.asarray(y, dtype=float)
    return np.sign(y) * y * y


# A small airliner seen from the side, nose to +x, in pixels; the origin is its main
# wheels, which sit exactly on the trace's true height.
PLANE_PX = (np.array([
    (26, 6), (22, 10), (14, 12), (-14, 12), (-22, 24), (-27, 24), (-25, 11),
    (-28, 9), (-25, 5), (-14, 3), (4, 3), (6, 0), (10, 0), (12, 3), (20, 3),
], dtype=float) - (8.0, 0.0)) * 1.15


class Scene:
    def __init__(self, run, t0, t1, touchdown):
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from matplotlib.patches import Polygon, Rectangle
        from matplotlib.transforms import IdentityTransform

        self.run, self.t0, self.t1 = run, t0, t1
        tr = run["trace"]
        self.t, self.h = tr["t_s"], tr["agl_ft"]
        inside = (self.t >= t0) & (self.t <= t1)
        self.ymax = max(100.0, float(self.h[inside].max()) * 1.12)
        self.log = log_entries(run)
        self.words = [(w["t_s"], word_end(w), w) for w in run["words"]]

        plt.rcParams.update({"font.family": "DejaVu Sans", "text.color": FG,
                             "axes.labelcolor": MUTED, "xtick.color": MUTED,
                             "ytick.color": MUTED, "axes.edgecolor": GRID})
        fig = plt.figure(figsize=(W_PX / DPI, H_PX / DPI), dpi=DPI, facecolor=BG)
        self.fig, self.plt = fig, plt

        # Title line.
        self.title = fig.text(0.02, 0.955, "", fontsize=15, color=FG, weight="bold",
                              va="center", family="DejaVu Sans Mono")

        # --- Side view --------------------------------------------------------
        ax = fig.add_axes([0.065, 0.36, 0.56, 0.54], facecolor=BG)
        self.ax = ax
        ax.set_yscale("function", functions=(_sqrt_fwd, _sqrt_inv))
        ax.set_ylim(-6.0, self.ymax)
        ticks = [t for t in (0, 10, 50, 100, 200, 300, 500, 1000, 2000) if t <= self.ymax]
        ax.set_yticks(ticks)
        ax.set_yticklabels([str(t) for t in ticks], fontsize=9)
        ax.set_ylabel("true height AGL, ft (square-root scale)", fontsize=9)
        ax.set_xlabel("horizontal scale schematic: constant ground speed "
                      "(ticks are sim time, s)", fontsize=9)
        ax.tick_params(axis="x", labelsize=8)
        for s in ("top", "right"):
            ax.spines[s].set_visible(False)
        # Ground below y=0 and a runway strip under each place the approach bottomed.
        ax.axhspan(-6.0, 0.0, color=GROUND, zorder=0)
        for a in runway_anchors(run, t0, t1):
            ax.add_patch(Rectangle((a - 3.0, -4.0), 33.0, 4.0, color=RUNWAY, zorder=1))
            for k in range(8):
                ax.plot([a - 2.0 + 4.0 * k, a - 0.5 + 4.0 * k], [-2.0, -2.0], color=FG,
                        lw=1.2, zorder=2)
        # Dashed lines at the rungs the run's crossings name, labelled at both edges
        # alternately so the close low rungs do not overprint.
        rungs = sorted({c["rung_ft"] for c in run["crossings"]})
        self.rung_labels = []
        for i, r in enumerate(rungs):
            ax.axhline(r, color=MUTED, lw=0.8, ls=(0, (5, 4)), zorder=1)
            x = 0.005 if i % 2 == 0 else 0.995
            self.rung_labels.append(ax.text(
                x, r, f"{r:g} ft", transform=ax.get_yaxis_transform(), fontsize=8,
                color=MUTED, ha="left" if i % 2 == 0 else "right", va="bottom", zorder=3))
        self.trail, = ax.plot([], [], color=ACCENT, lw=1.6, alpha=0.75, zorder=4)
        self.plane = Polygon(np.zeros((3, 2)), closed=True, color=FG, ec=ACCENT, lw=1.0,
                             transform=IdentityTransform(), zorder=6)
        fig.add_artist(self.plane)
        self.dot, = ax.plot([], [], "o", color=ACCENT, ms=3, zorder=7)
        self.word_marks = ax.scatter([], [], s=36, marker="D", color=CALL, zorder=5)

        # --- Callout banner ---------------------------------------------------
        bax = fig.add_axes([0.065, 0.035, 0.56, 0.20], facecolor=PANEL)
        bax.set_xticks([]), bax.set_yticks([])
        for s in bax.spines.values():
            s.set_color(GRID)
        bax.text(0.012, 0.88, "callout (box voice, from the run's words)", fontsize=9,
                 color=MUTED, transform=bax.transAxes, va="top")
        self.banner = bax.text(0.5, 0.45, "", fontsize=46, weight="bold", color=CALL,
                               ha="center", va="center", transform=bax.transAxes)
        self.banner_sub = bax.text(0.988, 0.08, "", fontsize=9, color=MUTED, ha="right",
                                   va="bottom", transform=bax.transAxes,
                                   family="DejaVu Sans Mono")
        self.bax = bax

        # --- Right column: readout -------------------------------------------
        fig.text(0.66, 0.895, "AGL (true, from the trace)", fontsize=10, color=MUTED)
        self.agl_txt = fig.text(0.66, 0.815, "", fontsize=50, weight="bold", color=FG,
                                va="center", family="DejaVu Sans Mono")
        self.vs_txt = fig.text(0.66, 0.735, "", fontsize=15, color=FG,
                               family="DejaVu Sans Mono", va="center")
        self.lamps = {}
        for i, name in enumerate(("box_on", "running", "armed", "sensor_dark",
                                  "voice", "on_ground")):
            x = 0.66 + (i % 3) * 0.108
            y = 0.685 - (i // 3) * 0.04
            self.lamps[name] = fig.text(
                x, y, name, fontsize=10, family="DejaVu Sans Mono", va="center",
                bbox=dict(boxstyle="round,pad=0.25", fc=PANEL, ec=GRID))
        self.tone_txt = fig.text(0.66, 0.595, "", fontsize=11, family="DejaVu Sans Mono",
                                 va="center")

        # --- Right column: strip chart ---------------------------------------
        sax = fig.add_axes([0.70, 0.395, 0.28, 0.16], facecolor=BG)
        sax.plot(self.t[inside], self.h[inside], color=ACCENT, lw=1.0)
        sax.set_xlim(t0, t1)
        sax.set_ylim(0, self.ymax)
        sax.tick_params(labelsize=7)
        sax.set_ylabel("agl_ft", fontsize=8)
        sax.set_xlabel("sim time, s", fontsize=8, labelpad=1)
        sax.grid(color=GRID, lw=0.5)
        for s in ("top", "right"):
            sax.spines[s].set_visible(False)
        for wt, _, w in self.words:
            sax.plot([wt], [w["true_agl_ft"]], "D", ms=3,
                     color=CALL if w.get("class") == "on_time" else WARN)
        self.cursor = sax.axvline(t0, color=FG, lw=1.0)
        self.sdot, = sax.plot([], [], "o", color=FG, ms=4)

        # --- Right column: callout log ---------------------------------------
        fig.text(0.66, 0.30, "callout log (time, word / rung, true height, outcome)",
                 fontsize=9, color=MUTED)
        self.log_txt = [fig.text(0.66, 0.272 - i * 0.0158, "", fontsize=8.2,
                                 family="DejaVu Sans Mono", va="center")
                        for i in range(LOG_LINES)]

    def draw(self, tf, path):
        run, ax = self.run, self.ax
        s = sample(run["trace"], tf)
        agl, vs = s["agl_ft"], s["vs_fpm"]

        self.title.set_text(f"{run['scenario']}  seed {run['seed']}   LidarAGL "
                            f"{run['fw']} in the Nihil twin   sim t = {tf:7.2f} s")

        # Side view: window follows the plane; the trail is the flown trace so far.
        ax.set_xlim(tf - SIDE_BACK_S, tf + SIDE_AHEAD_S)
        m = (self.t >= max(self.t0, tf - SIDE_BACK_S - 1.0)) & (self.t <= tf)
        tx = np.append(self.t[m], tf)
        hx = np.append(self.h[m], agl)
        self.trail.set_data(tx, hx)
        self.dot.set_data([tf], [agl])
        spoken = [(wt, w["true_agl_ft"]) for wt, _, w in self.words if wt <= tf]
        self.word_marks.set_offsets(np.array(spoken) if spoken else np.empty((0, 2)))
        # Plane glyph in pixels, tilted by the path's slope on screen over the last 0.4 s.
        p1 = ax.transData.transform((tf, agl))
        hp = float(np.interp(tf - 0.4, self.t, self.h))
        p0 = ax.transData.transform((tf - 0.4, hp))
        ang = math.atan2(p1[1] - p0[1], max(1e-6, p1[0] - p0[0]))
        ang = max(-math.radians(25), min(math.radians(25), ang))
        c, sn = math.cos(ang), math.sin(ang)
        rot = PLANE_PX @ np.array([[c, sn], [-sn, c]])
        self.plane.set_xy(rot + p1)

        # Banner: the word(s) being spoken at tf, for exactly their recorded span.
        live = [(wt, we, w) for wt, we, w in self.words if wt <= tf < we]
        if live:
            wt, we, w = live[-1]
            self.banner.set_text(w["clip"].upper())
            self.banner.set_color(CALL if w.get("class") == "on_time" else WARN)
            self.banner_sub.set_text(f"spoken {wt:.2f}-{we:.2f} s at true "
                                     f"{w['true_agl_ft']:.1f} ft, {w.get('class', '')}")
        else:
            self.banner.set_text("")
            self.banner_sub.set_text("")

        # Readout.
        self.agl_txt.set_text(f"{agl:6.1f} ft" if agl < 100 else f"{agl:6.0f} ft")
        self.vs_txt.set_text(f"VS {vs:+7.0f} fpm")
        for name, t in self.lamps.items():
            on = s[name] >= 0.5
            if name == "sensor_dark":
                col = BAD if on else MUTED
            else:
                col = CALL if on else MUTED
            t.set_color(col)
            t.get_bbox_patch().set_edgecolor(col if on else GRID)
        if s["tone_dbfs"] > -199.0:
            self.tone_txt.set_text(f"tone  {s['tone_hz']:6.0f} Hz  {s['tone_dbfs']:6.1f} dBFS")
            self.tone_txt.set_color(ACCENT)
        else:
            self.tone_txt.set_text("tone  silent")
            self.tone_txt.set_color(MUTED)

        # Strip chart cursor.
        self.cursor.set_xdata([tf, tf])
        self.sdot.set_data([tf], [agl])

        # Log: what the run had recorded by tf, newest at the bottom.
        shown = [e for e in self.log if e[0] <= tf][-LOG_LINES:]
        for i, txt in enumerate(self.log_txt):
            if i < len(shown):
                txt.set_text(shown[i][1])
                txt.set_color(shown[i][2])
            else:
                txt.set_text("")

        self.fig.savefig(path, dpi=DPI, facecolor=BG)


# ---------------------------------------------------------------------------
# Parallel rendering
# ---------------------------------------------------------------------------
_W = {}


def _init(run, t0, t1, touchdown, out, fps):
    _W.update(run=run, t0=t0, t1=t1, touchdown=touchdown, out=out, fps=fps)


def _render_chunk(idx):
    if "scene" not in _W:
        _W["scene"] = Scene(_W["run"], _W["t0"], _W["t1"], _W["touchdown"])
    sc = _W["scene"]
    for i in idx:
        tf = _W["t0"] + i / _W["fps"]
        sc.draw(tf, os.path.join(_W["out"], f"frame_{i + 1:04d}.png"))
    return len(idx)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--run", required=True, help="folder holding <scenario>.csv/.agl.json")
    ap.add_argument("--scenario", required=True, help="e.g. nominal_flare_s1")
    ap.add_argument("--out", required=True, help="frames folder to write")
    ap.add_argument("--fps", type=float, default=30.0)
    ap.add_argument("--workers", type=int, default=max(1, cpu_count() - 1))
    a = ap.parse_args()

    run = load_run(a.run, a.scenario)
    t0, t1, touchdown = crop(run)
    n = int(math.floor((t1 - t0) * a.fps)) + 1
    os.makedirs(a.out, exist_ok=True)
    for f in os.listdir(a.out):  # a re-render never leaves a longer old tail behind
        if f.startswith("frame_") and f.endswith(".png"):
            os.remove(os.path.join(a.out, f))

    print(f"run       {run['csv']}")
    print(f"scenario  {a.scenario}  seed {run['seed']}  fw {run['fw']}")
    print(f"crop      {t0:.2f} .. {t1:.2f} s  (touchdown {touchdown})  -> {n} frames "
          f"at {a.fps:g} fps")
    for w in run["words"]:
        print(f"word      {w['t_s']:8.3f}-{word_end(w):8.3f} s  {w['clip']:<14} "
              f"{w['true_agl_ft']:7.2f} ft  {w.get('class')}")
    for c in run["crossings"]:
        if c.get("outcome") != "on_time":
            print(f"rung      {c['t_s']:8.3f} s  {c['rung_ft']:g} ft  {c.get('outcome')}")

    chunk = 40
    chunks = [list(range(i, min(n, i + chunk))) for i in range(0, n, chunk)]
    start, done = time.time(), 0
    with Pool(a.workers, initializer=_init,
              initargs=(run, t0, t1, touchdown, a.out, a.fps)) as pool:
        for k in pool.imap_unordered(_render_chunk, chunks):
            done += k
            if done % 400 < chunk or done == n:
                print(f"frames    {done}/{n}  {time.time() - start:6.1f} s", flush=True)
    print(f"wrote     {n} frames to {a.out}")


if __name__ == "__main__":
    main()
