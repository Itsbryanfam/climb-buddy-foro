#!/usr/bin/env python3
"""Run many fuzz seeds of the climb-buddy simulator in parallel and shrink what they find.

  python3 tools/sim/fuzz.py --seeds 1-500                       60 s of device time per seed
  python3 tools/sim/fuzz.py --seeds 1-2000 --seconds 300 --jobs 8
  python3 tools/sim/fuzz.py --seeds 1-500 --ignore log-counts-today   set a known violation aside to find others
  python3 tools/sim/fuzz.py --seeds 1-500 --shrink               also cut each finding's first repro to a minimal step list
  python3 tools/sim/fuzz.py --defs=-DCLIMB_BUDDY_TRACE           with the serial trace built in

Prints seeds, device-hours, what the runs exercised, and every invariant
violation or crash with the seeds that hit it. Failing seeds keep their
screenshot and step list in <out>/seeds/<seed>; --shrink writes
<out>/<finding>.steps. Replay one with
  tools/sim/build/fuzz/sim --fuzz-replay <file> fuzz-<seed>
Invariants and step lists are described at the top of tools/sim/fuzz.h.
"""

import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

from bench import ROOT, build, build_name, touch_layout

VIOLATION = re.compile(r"^fuzz-\d+ violates (\S+) at (.*?), (\d+) ms: (.*)$", re.M)


def seed_range(text):
    first, _, last = text.partition("-")
    return range(int(first), int(last or first) + 1)


def run_seed(sim, seed, out, seconds, env, replay=None):
    out.mkdir(parents=True, exist_ok=True)
    cmd = [str(sim), "--out", str(out), "--fuzz-seconds", str(seconds)]
    if replay:
        cmd += ["--fuzz-replay", str(replay)]
    proc = subprocess.run(cmd + ["fuzz-%d" % seed], capture_output=True, text=True, env=env)
    found = VIOLATION.search(proc.stderr)
    if proc.returncode == 0:
        tally = (out / "fuzz.txt").read_text().splitlines()[-1].split()[1:]
        return {"seed": seed, "finding": None, "tally": {k: int(v) for k, v in (kv.split("=") for kv in tally)}}
    if proc.returncode == 3 and found:
        return {"seed": seed, "finding": found.group(1), "line": found.group(0), "device_ms": int(found.group(3)), "tally": {}}
    return {"seed": seed, "finding": "crash-%d" % proc.returncode, "line": proc.stderr.strip()[-400:], "device_ms": 0, "tally": {}}


def shrink(sim, seed, steps, finding, work, env):
    lines = steps.read_text().splitlines()
    start, body = lines[0], lines[1:]
    work.mkdir(parents=True, exist_ok=True)
    candidate = work / "candidate.steps"

    def fails(trial):
        candidate.write_text("\n".join([start] + trial) + "\n")
        result = run_seed(sim, seed, work / "run", 0, env, replay=candidate)
        return result["finding"] == finding

    chunks = 2
    while len(body) >= 2:
        size = -(-len(body) // chunks)
        for i in range(0, len(body), size):
            trial = body[:i] + body[i + size:]
            if fails(trial):
                body = trial
                chunks = max(chunks - 1, 2)
                break
        else:
            if chunks >= len(body):
                break
            chunks = min(len(body), chunks * 2)
    for i, line in enumerate(body):
        words = line.split()
        while words[0] == "wait" and int(words[-1]) > 1:
            shorter = words[:-1] + [str(int(words[-1]) // 2)]
            trial = body[:i] + [" ".join(shorter)] + body[i + 1:]
            if not fails(trial):
                break
            body, words = trial, shorter
    return [start] + body


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seeds", default="1-200", help="first-last seed (default 1-200)")
    parser.add_argument("--seconds", type=int, default=60, help="device seconds of touches per seed")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(), help="seeds run at once")
    parser.add_argument("--out", default="fuzz-out", help="output folder (replaced)")
    parser.add_argument("--ignore", default=os.environ.get("SIM_FUZZ_IGNORE", ""),
                        help="comma-separated invariants to skip (default: SIM_FUZZ_IGNORE)")
    parser.add_argument("--shrink", action="store_true", help="minimize the first repro of each finding")
    parser.add_argument("--defs", default="", help="extra -D flags for the build, such as -DCLIMB_BUDDY_TRACE")
    args = parser.parse_args()

    out = Path(args.out).resolve()
    if out.exists():
        shutil.rmtree(out)
    (out / "seeds").mkdir(parents=True)
    sketch = ROOT / "climb-buddy"
    sim = build(sketch, build_name("fuzz", args.defs), touch_layout(sketch), args.defs)
    env = dict(os.environ, SIM_FUZZ_IGNORE=args.ignore)

    seeds = list(seed_range(args.seeds))
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(lambda s: run_seed(sim, s, out / "seeds" / str(s), args.seconds, env), seeds))

    device_ms = 0
    tally = defaultdict(int)
    findings = defaultdict(list)
    for r in results:
        device_ms += r["tally"].get("device_ms", r.get("device_ms", 0))
        for key, value in r["tally"].items():
            if key not in ("device_ms", "steps"):
                tally[key] += value
        if r["finding"]:
            findings[r["finding"]].append(r)
        else:
            shutil.rmtree(out / "seeds" / str(r["seed"]))

    print("%d seeds, %.2f device-hours, %d clean%s" % (len(results), device_ms / 3.6e6, len(results) - sum(map(len, findings.values())),
                                                   ", ignoring " + args.ignore if args.ignore else ""))
    print("exercised: " + ", ".join("%s %d" % kv for kv in sorted(tally.items())))
    for finding, hits in sorted(findings.items(), key=lambda kv: -len(kv[1])):
        print("\n%s: %d seeds (%s%s)" % (finding, len(hits), " ".join(str(h["seed"]) for h in hits[:12]), " ..." if len(hits) > 12 else ""))
        print("  " + hits[0]["line"])
        if args.shrink:
            def length(hit):
                steps = out / "seeds" / str(hit["seed"]) / ("fuzz-%d.steps" % hit["seed"])
                return len(steps.read_text().splitlines()) if steps.exists() else sys.maxsize
            first = min(hits, key=length)
            steps = out / "seeds" / str(first["seed"]) / ("fuzz-%d.steps" % first["seed"])
            if not steps.exists():
                continue
            lines = shrink(sim, first["seed"], steps, finding, out / "shrink", env)
            (out / ("%s.steps" % finding)).write_text("\n".join(lines) + "\n")
            print("  shrunk seed %d from %d to %d steps:" % (first["seed"], length(first) - 1, len(lines) - 1))
            for line in lines:
                print("    " + line)
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
