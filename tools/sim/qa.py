#!/usr/bin/env python3
"""Check every behavior the README's "How to use this version" section documents.

  python3 tools/sim/qa.py                     build the QA sim and run every case
  python3 tools/sim/qa.py attempt-adds-2 ...  run only these cases
  python3 tools/sim/qa.py --list              print the case names
  python3 tools/sim/qa.py --defs=-DCLIMB_BUDDY_TRACE  with the serial trace built in

The cases live in tools/sim/qa_cases.h and drive the real sketch in the host
simulator, built with full redraw so the labels drawn in a paint are all the
text on screen. Each case runs in its own process. A failing case prints its
step, the expectation, the text on screen, the saved NVS values, and a
screenshot path. Five more checks run a sim flag instead of a case:
accessories-sit-on-the-head runs sim --check-anchors (tools/sim/anchors.h),
frames-cover-any-box runs sim --check-frames (tools/sim/frames.h),
climbers-face-the-way-they-walk runs sim --check-facing (tools/sim/facing.h),
the-gear-stays-whole runs sim --check-headgear (tools/sim/headgear.h), and
the-gear-clears-the-notes-frame runs sim --check-note-gear (tools/sim/notegear.h).
Exits non-zero when any fails.
"""

import argparse
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from bench import ROOT, build, build_name, touch_layout

QA_DEFS = "-DSIM_QA -DSIM_LAYOUT -DCLIMB_BUDDY_FULL_REDRAW"
SIM_CHECKS = {
    "accessories-sit-on-the-head": "--check-anchors",
    "frames-cover-any-box": "--check-frames",
    "climbers-face-the-way-they-walk": "--check-facing",
    "the-gear-stays-whole": "--check-headgear",
    "the-gear-clears-the-notes-frame": "--check-note-gear",
}


def run_case(sim, out, name):
    if name in SIM_CHECKS:
        cmd = [str(sim), SIM_CHECKS[name]]
    else:
        cmd = [str(sim), "--fixed-step", "--out", str(out / name), name]
    result = subprocess.run(cmd, capture_output=True, text=True)
    return name, result.returncode, (result.stdout + result.stderr).rstrip()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", help="case names (default: every case)")
    parser.add_argument("--out", help="output folder (replaced); by default one under /tmp per checkout and build, so runs can overlap")
    parser.add_argument("--list", action="store_true", help="print the case names")
    parser.add_argument("--defs", default="", help="extra -D flags for the build, such as -DCLIMB_BUDDY_TRACE")
    args = parser.parse_args()

    sketch = ROOT / "climb-buddy"
    name = build_name("qa", args.defs)
    sim = build(sketch, name, touch_layout(sketch), QA_DEFS + " " + args.defs)
    names = subprocess.run([str(sim), "--list"], check=True, capture_output=True, text=True).stdout.splitlines() + list(SIM_CHECKS)
    if args.list:
        print("\n".join(names))
        return 0
    unknown = [c for c in args.cases if c not in names]
    if unknown:
        print("no case %s (try --list)" % ", ".join(unknown))
        return 2

    out = Path(args.out or "/tmp/climb-buddy-%s%s" % (name, str(ROOT).replace("/", "-"))).resolve()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    picked = args.cases or names
    failed = 0
    with ThreadPoolExecutor() as pool:
        for name, code, output in pool.map(lambda n: run_case(sim, out, n), picked):
            print("%s %s" % ("PASS" if code == 0 else "FAIL", name))
            if code != 0:
                failed += 1
                print("\n".join("  " + line for line in output.splitlines()))
    print("%d cases: %d passed, %d failed" % (len(picked), len(picked) - failed, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
