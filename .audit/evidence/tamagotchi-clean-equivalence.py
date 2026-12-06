#!/usr/bin/env python3
"""Checks that the cleaned sketch behaves as the switch build it replaced.

  python3 .audit/evidence/tamagotchi-clean-equivalence.py record --out /tmp/eq-base --ref a9d78b7 --defs=-DCLIMB_BUDDY_SHARED_PET
  python3 .audit/evidence/tamagotchi-clean-equivalence.py record --out /tmp/eq-new
  python3 .audit/evidence/tamagotchi-clean-equivalence.py compare /tmp/eq-base /tmp/eq-new

record runs one checkout with its own tools: the working tree, or with --ref
the whole tree at that commit, unpacked to a temp folder. It keeps:

  qa.txt                 every acceptance case from tools/sim/qa.py and its result
  parity/*.csv           sim --fixed-step --all, the scenarios bench.py --parity compares
  bench/*.csv            sim, the scenarios bench.py measures
  life/<day>/*.csv       each day in life.h, built with -DSIM_LIFE and run as tools/eval/record.py runs it
  layout.json            sim --layout, every box, touch area, and label tools/check_text_layout.py checks
  fuzz.txt               tools/sim/fuzz.py --seeds 1-200

compare prints every case, row, and fuzz count that differs between two
recordings, and exits non-zero when any does.
"""

import argparse
import csv
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

WORKTREE = Path(__file__).resolve().parents[2]
CSVS = ("frames.csv", "events.csv", "taps.csv", "segments.csv")
HEADERS = {
    "frames.csv": "scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash",
    "taps.csv": "scenario,target,down_ms,response_ms",
    "segments.csv": "scenario,label,start_ms,end_ms",
    "events.csv": "scenario,t_ms,event,args",
}


def unpack(ref, into):
    archive = subprocess.run(["git", "-C", str(WORKTREE), "archive", ref, "climb-buddy", "tools"], check=True,
                             capture_output=True).stdout
    subprocess.run(["tar", "-x", "-C", str(into)], input=archive, check=True)
    build = WORKTREE / "tools" / "sim" / "build"
    mine = into / "tools" / "sim" / "build"
    mine.mkdir(parents=True)
    for name in ("deps", "libm5gfx.a"):
        if (build / name).exists():
            (mine / name).symlink_to(build / name)
    return into


def bench_of(root):
    spec = importlib.util.spec_from_file_location("bench_%d" % abs(hash(str(root))), root / "tools" / "sim" / "bench.py")
    module = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(root / "tools" / "sim"))
    spec.loader.exec_module(module)
    sys.path.pop(0)
    return module


def fresh(folder):
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    for name, header in HEADERS.items():
        (folder / name).write_text(header + "\n")
    return folder


def record(args):
    out = Path(args.out).resolve()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    with tempfile.TemporaryDirectory(prefix="eq-") as work:
        root = unpack(args.ref, Path(work)) if args.ref else WORKTREE
        bench = bench_of(root)
        sketch = root / "climb-buddy"
        layout = bench.touch_layout(sketch)
        defs = args.defs
        (out / "source.txt").write_text("%s %s\n" % (args.ref or "worktree", defs))
        flag = ["--defs=" + defs] if defs else []

        qa = subprocess.run([sys.executable, str(root / "tools/sim/qa.py"), "--out", str(Path(work) / "qa")] + flag,
                            capture_output=True, text=True)
        results = sorted(line for line in qa.stdout.splitlines() if line.startswith(("PASS ", "FAIL ")))
        (out / "qa.txt").write_text("\n".join(results) + "\n" + qa.stdout.splitlines()[-1] + "\n")
        print("qa: " + qa.stdout.splitlines()[-1])

        sim = bench.build(sketch, "equivalence", layout, defs)
        subprocess.run([str(sim), "--out", str(fresh(out / "parity")), "--fixed-step", "--all"], check=True,
                       stdout=subprocess.DEVNULL)
        subprocess.run([str(sim), "--out", str(fresh(out / "bench"))], check=True, stdout=subprocess.DEVNULL)
        print("parity and bench recorded")

        life = bench.build(sketch, "equivalence-life", layout, ("-DSIM_LIFE " + defs).strip())
        listed = subprocess.run([str(life), "--list"], check=True, capture_output=True, text=True).stdout
        for day in [line.split()[0] for line in listed.splitlines() if line.strip() and "(preview)" not in line]:
            subprocess.run([str(life), "--out", str(fresh(out / "life" / day)), day], check=True, stdout=subprocess.DEVNULL)
            print("life: %s recorded" % day)

        env = dict(os.environ, SIM_NAME="equivalence-layout", SIM_DEFS=("-DSIM_LAYOUT " + defs).strip())
        subprocess.run([str(root / "tools/sim/build.sh"), str(sketch)], check=True, env=env, stdout=subprocess.DEVNULL)
        shown = subprocess.run([str(root / "tools/sim/build/equivalence-layout/sim"), "--layout"], check=True,
                               capture_output=True, text=True).stdout
        (out / "layout.json").write_text(shown)
        print("layout recorded")

        fuzz = subprocess.run([sys.executable, str(root / "tools/sim/fuzz.py"), "--seeds", "1-200", "--out",
                               str(Path(work) / "fuzz")] + flag, capture_output=True, text=True)
        (out / "fuzz.txt").write_text(fuzz.stdout)
        print("fuzz: " + fuzz.stdout.splitlines()[0])
    return 0


def rows(path):
    with open(path) as f:
        return list(csv.reader(f))


def compare_csvs(base, new, label, report):
    differ = 0
    for name in CSVS:
        a, b = base / name, new / name
        if not a.exists() and not b.exists():
            continue
        ra, rb = rows(a), rows(b)
        if ra == rb:
            report.append("  %-28s %-13s identical, %d rows" % (label, name, len(ra) - 1))
            continue
        differ += 1
        report.append("  %-28s %-13s DIFFERS: %d rows before, %d after" % (label, name, len(ra) - 1, len(rb) - 1))
        shown = 0
        for i in range(max(len(ra), len(rb))):
            x = ra[i] if i < len(ra) else None
            y = rb[i] if i < len(rb) else None
            if x != y and shown < 20:
                report.append("    row %d: %s -> %s" % (i, ",".join(x) if x else "(none)", ",".join(y) if y else "(none)"))
                shown += 1
    return differ


def leaves(value, path=""):
    if isinstance(value, dict):
        for key, item in value.items():
            yield from leaves(item, "%s.%s" % (path, key))
    elif isinstance(value, list):
        for i, item in enumerate(value):
            yield from leaves(item, "%s[%d]" % (path, i))
    else:
        yield path, value


def compare_layout(base, new, report):
    a = dict(leaves(json.loads((base / "layout.json").read_text())))
    b = dict(leaves(json.loads((new / "layout.json").read_text())))
    if a == b:
        report.append("  %-28s %-13s identical, %d values" % ("layout (sim --layout)", "layout.json", len(a)))
        return 0
    paths = sorted(set(a) | set(b))
    changed = [path for path in paths if a.get(path) != b.get(path)]
    report.append("  %-28s %-13s DIFFERS: %d of %d values" % ("layout (sim --layout)", "layout.json", len(changed), len(paths)))
    for path in changed[:20]:
        report.append("    %s: %s -> %s" % (path, a.get(path, "(none)"), b.get(path, "(none)")))
    return 1


def fuzz_counts(path):
    lines = Path(path).read_text().splitlines()
    exercised = next((line for line in lines if line.startswith("exercised: ")), "exercised: ")
    counts = dict(item.rsplit(" ", 1) for item in exercised[len("exercised: "):].split(", ") if item)
    return lines[0] if lines else "", counts, [line for line in lines[2:] if line.strip()]


def compare(args):
    base, new = Path(args.base), Path(args.new)
    report = ["base: " + (base / "source.txt").read_text().strip(), "new:  " + (new / "source.txt").read_text().strip(), ""]
    differ = 0

    qa_a = dict(line.split(" ", 1)[::-1] for line in (base / "qa.txt").read_text().splitlines() if line.startswith(("PASS", "FAIL")))
    qa_b = dict(line.split(" ", 1)[::-1] for line in (new / "qa.txt").read_text().splitlines() if line.startswith(("PASS", "FAIL")))
    report.append("acceptance: %d cases before (%d pass), %d after (%d pass)" % (
        len(qa_a), sum(v == "PASS" for v in qa_a.values()), len(qa_b), sum(v == "PASS" for v in qa_b.values())))
    for name in sorted(set(qa_a) | set(qa_b)):
        if qa_a.get(name) != qa_b.get(name):
            differ += 1
            report.append("  %s: %s -> %s" % (name, qa_a.get(name, "absent"), qa_b.get(name, "absent")))
    if set(qa_a) == set(qa_b) and qa_a == qa_b:
        report.append("  same case names, same results")
    report.append("")

    report.append("simulator recordings:")
    differ += compare_csvs(base / "parity", new / "parity", "parity (--fixed-step --all)", report)
    differ += compare_csvs(base / "bench", new / "bench", "bench", report)
    days = sorted({p.name for p in (base / "life").iterdir()} | {p.name for p in (new / "life").iterdir()})
    for day in days:
        differ += compare_csvs(base / "life" / day, new / "life" / day, "life " + day, report)
    differ += compare_layout(base, new, report)
    report.append("")

    head_a, counts_a, findings_a = fuzz_counts(base / "fuzz.txt")
    head_b, counts_b, findings_b = fuzz_counts(new / "fuzz.txt")
    report.append("fuzz before: " + head_a)
    report.append("fuzz after:  " + head_b)
    for key in sorted(set(counts_a) | set(counts_b)):
        if counts_a.get(key) != counts_b.get(key):
            differ += 1
            report.append("  %s: %s -> %s" % (key, counts_a.get(key, "absent"), counts_b.get(key, "absent")))
    if counts_a == counts_b:
        report.append("  every exercised count the same (%d counts)" % len(counts_a))
    for line in findings_a + findings_b:
        differ += 1
        report.append("  finding: " + line)
    report.append("")
    report.append("%d differences" % differ)
    print("\n".join(report))
    return 1 if differ else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    rec = sub.add_parser("record")
    rec.add_argument("--out", required=True)
    rec.add_argument("--ref", help="commit to record (default: the working tree)")
    rec.add_argument("--defs", default="", help="extra -D flags for every build")
    cmp = sub.add_parser("compare")
    cmp.add_argument("base")
    cmp.add_argument("new")
    args = parser.parse_args()
    return record(args) if args.command == "record" else compare(args)


if __name__ == "__main__":
    os.environ.pop("SIM_SANITIZE", None)
    sys.exit(main())
