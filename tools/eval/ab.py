#!/usr/bin/env python3
"""Builds a blind judging packet from two builds of the sketch.

usage: tools/eval/ab.py --seed N --packet DIR --key FILE [--a-defs FLAGS] [--b-defs FLAGS]
                        [--a-sketch DIR] [--b-sketch DIR] [--work DIR] [SCENARIO ...]

  git worktree add /tmp/before HEAD~1
  tools/eval/ab.py --seed 7 --packet /tmp/packet --key /tmp/key.json \
      --a-sketch /tmp/before/climb-buddy --b-sketch climb-buddy

Builds the simulator twice with -DSIM_LIFE, once with each set of -D flags
and sketch folder (both default to none and climb-buddy/), records the same
scenarios from both with record.py, and deals the two builds to Version 1
and Version 2 by the seed. Both folders build with this checkout's
tools/sim, so an older sketch must still compile against it. With no
SCENARIO it records every scenario the build lists. The packet holds:

  version-1/<scenario>.mp4  and  version-1/<scenario>.log.txt
  version-2/<scenario>.mp4  and  version-2/<scenario>.log.txt
  facts.md          how the videos were made, and each version's estimated battery life
  judge_prompt.md   the question for the judge, from tools/eval/judge_prompt.md

KEY, which must lie outside the packet, says which build became which
version. Nothing in the packet names a flag, a feature, or which build is
newer, and every file in it carries the same timestamp.
"""

import argparse
import hashlib
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "sim"))
import bench  # noqa: E402
import power  # noqa: E402
import record  # noqa: E402

# 2000-01-01, the same for every file, so timestamps tell nothing about which build came first.
STAMP = 946684800
SCENARIOS = {
    "climbing-day": "A Saturday: a morning check-in, an afternoon gym session with attempts, sends and logged "
                    "sessions, the evening, a climb logged at about 10:30 PM, the night, and the next morning.",
    "lazy-day": "A day with nothing logged. The board is left alone through the day and the evening, past 7 PM "
                "to about 8 PM, when a rest day is logged.",
    "two-weeks": "Fourteen days, fast-forwarded: climbs logged on most days, every tile of the log sheet opened "
                 "in turn, a change of climber and back, a restart, and a few tilts of the board.",
}


def build(sketch, name, defs):
    return bench.build(Path(sketch), name, bench.touch_layout(Path(sketch)), "-DSIM_LIFE " + defs)


def listed(sim):
    out = subprocess.run([str(sim), "--list"], check=True, capture_output=True, text=True).stdout
    return [line.split()[0] for line in out.splitlines() if line.strip() and "(preview)" not in line]


def record_one(job):
    sim, scenario, video, log, work = job
    done = record.record(Path(sim), scenario, Path(video), Path(log), Path(work))
    return {"seconds": done["seconds"], "cards": done["cards"], "events": str(done["run"] / "events.csv")}


def video_text(done):
    return "%.0f s, %d card%s" % (done["seconds"], done["cards"], "" if done["cards"] == 1 else "s")


def inside(path, folder):
    path, folder = Path(path).resolve(), Path(folder).resolve()
    return path == folder or folder in path.parents


def facts(scenarios, results):
    """facts.md: how the videos were made and each version's battery estimate, in the same words for both."""
    lines = [
        "# Facts",
        "",
        "Two versions of the same pocket pet for a rock climber, Version 1 and Version 2, each recorded in "
        "the same scripted scenarios on a simulated M5Stack Core2. A script is a list of taps, waits, clock "
        "changes, tilts and restarts, and both versions got exactly the same script.",
        "",
        "## How the videos were made",
        "",
        "- Each video shows the board's 320x240 touch screen at twice its size. Under it, a caption strip "
        "shows the board's clock, the screen light or ASLEEP at the right, and in yellow what just happened: "
        "taps, tones, vibration, the screen light changing, sleep and waking, tilts.",
        "- A white ring marks a finger on the screen. A ring at the bottom edge is a touch on the strip below "
        "the screen.",
        "- The screen is drawn as bright as its backlight makes it: dimmer when the board dims it, black when "
        "the light is off. Captions give the screen light as the level the board sets, from 1 to 255, not as a "
        "share of full brightness. Level 127 is drawn at full brightness.",
        "- Moments play at the board's own speed: touches, sounds, vibration, changes of the screen light, the "
        "board falling asleep, tilts, restarts, and big changes on screen. Any other stretch longer than %d s "
        "becomes a %.1f s card that says how much time passed, and so does every jump the script makes in the "
        "clock." % (record.PLAYED_GAP_MS // 1000, record.CARD_S),
        "- What a board does on its own with its screen light and sleep (lighting up, dimming, going dark, "
        "sleeping, waking) plays in full the first %s each way. After that it happens inside a card, which "
        "counts it. Within %d s of a touch, everything plays." % (
            "time" if record.QUIET_SHOWN == 1 else "%d times" % record.QUIET_SHOWN, record.PROMPTED_MS // 1000),
        "- The videos are silent. The caption names each tone with its pitch and length.",
        "- Next to each video, a log lists the same events with the time in the video and on the board's clock. "
        "Taps give the screen position in the board's own pixels: x from 0 to 319 left to right, y from 0 to "
        "239 top to bottom, and 240 or more for the strip below the screen.",
        "",
        "## Scenarios",
        "",
        "| Scenario | What the script does | Version 1 video | Version 2 video |",
        "| --- | --- | --- | --- |",
    ]
    for name in scenarios:
        lines.append("| %s | %s | %s | %s |" % (name, SCENARIOS.get(name, ""), video_text(results[1][name]),
                                                video_text(results[2][name])))
    lines += [
        "",
        "## Battery",
        "",
        "Estimated hours a full battery lasts if the board lived each scenario over and over. The same model "
        "and the same figures are applied to both versions, from what each one did with its screen light, "
        "processor, speaker and vibration motor in the recording.",
        "",
        "| Scenario | Version 1 | Version 2 |",
        "| --- | --- | --- |",
    ]
    totals = {1: [0.0, 0.0], 2: [0.0, 0.0]}
    charged = {}
    for name in scenarios:
        row = []
        for version in (1, 2):
            t = power.charge(power.read_events(results[version][name]["events"]), name)
            charged[(version, name)] = t
            if t:
                totals[version][0] += t.mah
                totals[version][1] += t.seconds
            row.append("%.1f h" % t.hours if t else "no data")
        lines.append("| %s | %s | %s |" % (name, row[0], row[1]))
    if len(scenarios) > 1:
        both = ["%.1f h" % (power.BATTERY_MAH / (mah * 3600.0 / seconds)) if mah else "no data"
                for mah, seconds in (totals[1], totals[2])]
        lines.append("| all together | %s | %s |" % tuple(both))
    lines += ["", "What each version did, per scenario:", ""]
    for name in scenarios:
        for version in (1, 2):
            lines.append("- %s, Version %d: %s" % (name, version, power.describe(charged[(version, name)])))
    lines += [
        "",
        "### How the estimate is made",
        "",
        "Each stretch of the board's time is charged at the current the board draws in it: awake or in light "
        "sleep, plus the backlight at its level, the speaker amplifier while it is switched on, each tone while "
        "it sounds, and the vibration motor at its level. Hours are the battery's capacity over the average "
        "current. The figures:",
        "",
        power.assumptions_markdown(),
        "",
    ]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seed", type=int, required=True, help="deals the builds to Version 1 and Version 2")
    parser.add_argument("--packet", type=Path, required=True, help="folder to write; must be empty or new")
    parser.add_argument("--key", type=Path, required=True, help="JSON file outside the packet")
    parser.add_argument("--a-defs", default="", help="-D flags for build A")
    parser.add_argument("--b-defs", default="", help="-D flags for build B")
    parser.add_argument("--a-sketch", type=Path, default=ROOT / "climb-buddy")
    parser.add_argument("--b-sketch", type=Path, default=ROOT / "climb-buddy")
    parser.add_argument("--work", type=Path, help="scratch folder outside the packet (default: a new temp folder)")
    parser.add_argument("scenarios", nargs="*")
    args = parser.parse_args()

    if inside(args.key, args.packet):
        raise SystemExit("the key must lie outside the packet")
    if args.packet.exists() and any(args.packet.iterdir()):
        raise SystemExit("%s is not empty" % args.packet)
    work = args.work or Path(tempfile.mkdtemp(prefix="ab-"))
    if inside(work, args.packet) or inside(args.packet, work):
        raise SystemExit("the work folder and the packet must not overlap")
    run_id = hashlib.sha1(("%s|%s|%s|%s|%s" % (args.seed, args.a_defs, args.b_defs, args.a_sketch.resolve(),
                                               args.b_sketch.resolve())).encode()).hexdigest()[:8]

    # build.sh fetches the libraries and builds M5GFX into shared folders the
    # first time, so two builds at once can trip over each other.
    sims = {"a": build(args.a_sketch, "ab-%s-a" % run_id, args.a_defs),
            "b": build(args.b_sketch, "ab-%s-b" % run_id, args.b_defs)}
    scenarios = args.scenarios or listed(sims["a"])
    if not args.scenarios and listed(sims["b"]) != scenarios:
        raise SystemExit("the two builds list different scenarios")

    first = "a" if random.Random(args.seed).random() < 0.5 else "b"
    version_of = {first: 1, ("b" if first == "a" else "a"): 2}
    staged = work / "packet"
    if staged.exists():
        shutil.rmtree(staged)
    jobs = []
    for build_name, version in version_of.items():
        folder = staged / ("version-%d" % version)
        folder.mkdir(parents=True)
        for name in scenarios:
            jobs.append((version, name, (str(sims[build_name]), name, str(folder / (name + ".mp4")),
                                         str(folder / (name + ".log.txt")), str(work / build_name / name))))
    results = {1: {}, 2: {}}
    with ProcessPoolExecutor(min(len(jobs), os.cpu_count() or 2)) as pool:
        for (version, name, _), done in zip(jobs, pool.map(record_one, [job for _, _, job in jobs])):
            results[version][name] = done

    (staged / "facts.md").write_text(facts(scenarios, results))
    shutil.copy(HERE / "judge_prompt.md", staged / "judge_prompt.md")
    for folder, dirs, files in os.walk(staged, topdown=False):
        for entry in files + dirs + ["."]:
            os.utime(os.path.join(folder, entry), (STAMP, STAMP))

    args.packet.mkdir(parents=True, exist_ok=True)
    for entry in sorted(staged.iterdir()):
        shutil.move(str(entry), str(args.packet / entry.name))
    os.utime(args.packet, (STAMP, STAMP))
    commit = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    key = {
        "seed": args.seed,
        "version 1": {"build": first, "defs": args.a_defs if first == "a" else args.b_defs,
                      "sketch": str((args.a_sketch if first == "a" else args.b_sketch).resolve())},
        "version 2": {"build": "b" if first == "a" else "a", "defs": args.b_defs if first == "a" else args.a_defs,
                      "sketch": str((args.b_sketch if first == "a" else args.a_sketch).resolve())},
        "scenarios": scenarios,
        "commit": commit,
        "packet": str(args.packet.resolve()),
    }
    args.key.parent.mkdir(parents=True, exist_ok=True)
    args.key.write_text(json.dumps(key, indent=2) + "\n")
    for version in (1, 2):
        for name in scenarios:
            print("version-%d/%s: %s" % (version, name, video_text(results[version][name])))
    print("packet %s, key %s" % (args.packet, args.key))
    return 0


if __name__ == "__main__":
    sys.exit(main())
