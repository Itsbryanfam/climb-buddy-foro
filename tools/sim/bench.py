#!/usr/bin/env python3
"""Measure a climb-buddy sketch in the host simulator.

  python3 tools/sim/bench.py                      the sketch in the working tree
  python3 tools/sim/bench.py --ref 6e17512        the sketch at any commit
  python3 tools/sim/bench.py --cpu                also count CPU instructions with callgrind
  python3 tools/sim/bench.py --video 30           also write one GIF per scenario
  python3 tools/sim/bench.py --defs=-DCLIMB_BUDDY_TRACE 2> trace.txt   with the serial trace on stderr
  python3 tools/sim/bench.py --compare a.json b.json
  python3 tools/sim/bench.py --parity --a 6e17512   same pixels on screen as that commit, at every instant

The simulator code always comes from the working tree, so two commits are
measured by the same script. Writes <out>/summary.json and prints a table.
The time model is described at the top of tools/sim/sim.cpp.
"""

import argparse
import bisect
import csv
import glob
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from collections import defaultdict, namedtuple
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SCREEN_PX = 320 * 240
FIELDS = (
    ("device_s", "device s", "%.1f"),
    ("fps", "frames/s", "%.1f"),
    ("distinct_fps", "changed frames/s", "%.1f"),
    ("wasted_pct", "unchanged frames %", "%.0f"),
    ("pushed_kbs", "SPI KB/s", "%.1f"),
    ("changed_kbs", "changed KB/s", "%.1f"),
    ("spi_busy_pct", "SPI busy %", "%.1f"),
    ("mips", "CPU Minstr/s", "%.1f"),
)
ScreenFrame = namedtuple("ScreenFrame", "t_ms hash label")


def sketch_dir(ref, work):
    if not ref:
        return ROOT / "climb-buddy"
    dest = Path(work) / "sketch"
    dest.mkdir(parents=True, exist_ok=True)
    archive = subprocess.run(["git", "-C", str(ROOT), "archive", ref, "climb-buddy"], check=True, capture_output=True).stdout
    subprocess.run(["tar", "-x", "-C", str(dest)], input=archive, check=True)
    return dest / "climb-buddy"


def touch_layout(sketch):
    play = (sketch / "play.h").read_text()
    return "LOG_LIST" if "const int kLogRowH = 17;" in play else "LOG_TILES"


def build(sketch, name, layout, defs=""):
    env = dict(os.environ, SIM_NAME=name, SIM_DEFS="-DCLIMB_BUDDY_UI=CLIMB_BUDDY_UI_%s %s" % (layout, defs))
    subprocess.run([str(HERE / "build.sh"), str(sketch)], check=True, env=env, stdout=subprocess.DEVNULL)
    return HERE / "build" / name / "sim"


def build_name(base, defs):
    """One build folder per set of extra -D flags, so those builds can run at the same time."""
    slug = re.sub(r"\W+", "-", (defs or "").replace("-D", "")).strip("-").lower()
    return base + "-" + slug if slug else base


def read_csv(path):
    with open(path) as f:
        return list(csv.DictReader(f))


def summarize(frames, segments):
    duration = sum(int(s["end_ms"]) - int(s["start_ms"]) for s in segments) / 1000.0
    pushed = sum(int(f["pixels"]) for f in frames)
    changed = sum(int(f["changed"]) for f in frames)
    spi_bytes = sum(int(f["spi_bytes"]) for f in frames)
    spi_us = sum(float(f["spi_us"]) for f in frames)
    distinct = sum(1 for f in frames if int(f["changed"]) > 0)
    n = len(frames)
    seconds = duration or 1e-9
    return {
        "device_s": duration,
        "frames": n,
        "fps": n / seconds,
        "distinct_fps": distinct / seconds,
        "wasted_pct": 100.0 * (n - distinct) / n if n else 0.0,
        "pushed_kbs": spi_bytes / 1024.0 / seconds,
        "changed_kbs": changed * 2 / 1024.0 / seconds,
        "spi_busy_pct": 100.0 * spi_us / 1e6 / seconds,
        "pushed_px": pushed,
        "changed_px": changed,
    }


def instructions_by_label(sim, scenarios, work):
    totals = defaultdict(int)
    cg = Path(work) / "callgrind"
    cg.mkdir(parents=True, exist_ok=True)
    scratch = Path(work) / "cg-run"
    for name in scenarios:
        if scratch.exists():
            shutil.rmtree(scratch)
        scratch.mkdir()
        for header, fname in (("scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash", "frames.csv"),
                              ("scenario,target,down_ms,response_ms", "taps.csv"),
                              ("scenario,label,start_ms,end_ms", "segments.csv")):
            (scratch / fname).write_text(header + "\n")
        out = cg / ("%s.out" % name)
        subprocess.run(["valgrind", "--tool=callgrind", "--collect-atstart=no", "--callgrind-out-file=%s" % out,
                        str(sim), "--out", str(scratch), name],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for dump in glob.glob(str(out) + "*"):
            text = Path(dump).read_text(errors="replace")
            label = re.search(r"^desc: Trigger: Client Request: (.*)$", text, re.M)
            total = re.search(r"^(?:summary|totals): (\d+)", text, re.M)
            if label and total:
                totals[label.group(1)] += int(total.group(1))
    return dict(totals)


def gifs(video_dir, out_dir, fps):
    try:
        from PIL import Image
    except ImportError:
        print("skip GIFs: pip install pillow")
        return
    by_scenario = defaultdict(list)
    for path in sorted(Path(video_dir).glob("*.ppm")):
        by_scenario[path.stem.rsplit("-", 1)[0]].append(path)
    for name, paths in by_scenario.items():
        images = [Image.open(p).convert("RGB") for p in paths]
        images[0].save(Path(out_dir) / ("%s.gif" % name), save_all=True, append_images=images[1:],
                       duration=int(1000 / fps), loop=0, optimize=False)


def shots_to_png(shot_dir):
    try:
        from PIL import Image
    except ImportError:
        return
    for path in Path(shot_dir).glob("*.ppm"):
        Image.open(path).save(path.with_suffix(".png"))
        path.unlink()


def run(args):
    out = Path(args.out).resolve()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    with tempfile.TemporaryDirectory() as work:
        sketch = sketch_dir(args.ref, work)
        layout = args.ui or touch_layout(sketch)
        name = "bench-" + re.sub(r"[^\w.-]", "_", args.ref or "worktree")
        sim = build(sketch, name, layout, args.defs or "")
        cmd = [str(sim), "--out", str(out)]
        if args.video:
            cmd += ["--video", str(args.video)]
        if args.tick_per_read:
            cmd += ["--tick-per-read"]
        subprocess.run(cmd, check=True)
        frames = read_csv(out / "frames.csv")
        segments = read_csv(out / "segments.csv")
        taps = read_csv(out / "taps.csv")
        scenarios = sorted({s["scenario"] for s in segments})
        instructions = instructions_by_label(sim, scenarios, work) if args.cpu else {}

    labels = sorted({s["label"] for s in segments})
    summary = {
        "meta": {"ref": args.ref or "worktree", "ui": layout, "scenarios": scenarios},
        "overall": summarize(frames, segments),
        "labels": {},
    }
    for label in labels:
        summary["labels"][label] = summarize([f for f in frames if f["label"] == label],
                                             [s for s in segments if s["label"] == label])
    if instructions:
        for label, stats in summary["labels"].items():
            stats["mips"] = instructions.get(label, 0) / 1e6 / (stats["device_s"] or 1e-9)
        summary["overall"]["mips"] = sum(instructions.values()) / 1e6 / summary["overall"]["device_s"]
    timed = [int(t["response_ms"]) for t in taps if int(t["response_ms"]) >= 0]
    summary["taps"] = {
        "count": len(taps),
        "no_response": sum(1 for t in taps if int(t["response_ms"]) < 0),
        "median_ms": statistics.median(timed) if timed else None,
        "max_ms": max(timed) if timed else None,
    }
    (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    shots_to_png(out / "shots")
    if args.video:
        gifs(out / "video", out, args.video)
        shutil.rmtree(out / "video")
    print_table(summary)
    print("wrote %s" % (out / "summary.json"))


def row(name, stats):
    cells = []
    for key, _title, fmt in FIELDS:
        cells.append(fmt % stats[key] if key in stats else "-")
    return "%-12s " % name + " ".join("%17s" % c for c in cells)


def print_table(summary):
    print("%-12s " % "phase" + " ".join("%17s" % title for _k, title, _f in FIELDS))
    for label, stats in summary["labels"].items():
        print(row(label, stats))
    print(row("ALL", summary["overall"]))
    taps = summary["taps"]
    print("taps: %d, no visible response: %d, response median %s ms, max %s ms"
          % (taps["count"], taps["no_response"], taps["median_ms"], taps["max_ms"]))


def screen_frames_by_scenario(sim, out):
    subprocess.run([str(sim), "--out", str(out), "--fixed-step", "--all"], check=True)
    frames = defaultdict(list)
    for f in read_csv(Path(out) / "frames.csv"):
        frames[f["scenario"]].append(ScreenFrame(int(f["t_ms"]), f["hash"], f["label"]))
    return frames


def hash_on_screen_at(frames, t):
    i = bisect.bisect_right(frames, t, key=lambda frame: frame.t_ms)
    return frames[i - 1].hash if i else None


def parity(args):
    with tempfile.TemporaryDirectory() as work:
        sides = []
        for side, ref, defs in (("a", args.a, args.a_defs), ("b", args.b, args.b_defs)):
            sketch = sketch_dir(ref, Path(work) / side)
            sim = build(sketch, "parity-" + side, args.ui or touch_layout(sketch), defs or "")
            out = Path(work) / ("out-" + side)
            out.mkdir()
            sides.append(screen_frames_by_scenario(sim, out))
    a, b = sides
    instants = 0
    mismatches = []
    for scenario in sorted(set(a) | set(b)):
        times = sorted({f.t_ms for f in a.get(scenario, []) + b.get(scenario, [])})
        labels = {f.t_ms: f.label for f in a.get(scenario, []) + b.get(scenario, [])}
        for t in times:
            instants += 1
            if hash_on_screen_at(a.get(scenario, []), t) != hash_on_screen_at(b.get(scenario, []), t):
                mismatches.append((scenario, t, labels[t]))
    print("parity: %d instants compared, %d differ" % (instants, len(mismatches)))
    for scenario, t, label in mismatches[:12]:
        print("  %s at %d ms (%s)" % (scenario, t, label))
    return 1 if mismatches else 0


def compare(a_path, b_path):
    a = json.loads(Path(a_path).read_text())
    b = json.loads(Path(b_path).read_text())
    print("%-12s %-20s %12s %12s %10s" % ("phase", "metric", a["meta"]["ref"], b["meta"]["ref"], "ratio"))
    for label in list(a["labels"]) + ["ALL"]:
        sa = a["overall"] if label == "ALL" else a["labels"].get(label)
        sb = b["overall"] if label == "ALL" else b["labels"].get(label)
        if not sa or not sb:
            continue
        for key, title, fmt in FIELDS[1:]:
            if key not in sa or key not in sb:
                continue
            va, vb = sa[key], sb[key]
            ratio = (va / vb) if vb else float("inf") if va else 1.0
            print("%-12s %-20s %12s %12s %9.1fx" % (label, title, fmt % va, fmt % vb, ratio))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ref", help="git commit whose climb-buddy/ sketch to measure")
    parser.add_argument("--out", default="sim-out", help="output folder (replaced)")
    parser.add_argument("--ui", choices=("LOG_LIST", "LOG_TILES"), help="touch layout table in sim.cpp (default: detect)")
    parser.add_argument("--defs", help="extra -D flags for the build, such as -DCLIMB_BUDDY_TRACE")
    parser.add_argument("--cpu", action="store_true", help="count instructions with callgrind")
    parser.add_argument("--video", type=int, help="also write GIFs at this frame rate")
    parser.add_argument("--tick-per-read", action="store_true",
                        help="advance the clock 1 ms on every millis() call, to expose stale time stamps")
    parser.add_argument("--compare", nargs=2, metavar=("BEFORE", "AFTER"))
    parser.add_argument("--parity", action="store_true", help="check that --a and --b show identical screens")
    parser.add_argument("--a", help="parity: first git commit (default: working tree)")
    parser.add_argument("--b", help="parity: second git commit (default: working tree)")
    parser.add_argument("--a-defs", help="parity: extra -D flags for the first build")
    parser.add_argument("--b-defs", help="parity: extra -D flags for the second build")
    args = parser.parse_args()
    if args.compare:
        compare(*args.compare)
    elif args.parity:
        return parity(args)
    else:
        run(args)


if __name__ == "__main__":
    sys.exit(main())
