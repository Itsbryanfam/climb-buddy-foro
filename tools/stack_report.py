#!/usr/bin/env python3
"""Worst-case stack depth of setup() and loop() on the M5Stack Core2.

Builds the sketch with GCC's -fstack-usage and -fcallgraph-info, joins each
function's frame (.su) to the call graph (.ci), and walks the deepest path
from setup() and from loop(), both called from the core's loopTask. Compares
the result with CONFIG_ARDUINO_LOOP_STACK_SIZE in the installed core's
sdkconfig.

    tools/stack_report.py                  the sketch in climb-buddy/
    tools/stack_report.py --all            list every reason the bound may be low
    tools/stack_report.py --max-used 50    exit 1 when the worst case uses more than 50% of the stack
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

FQBN = "m5stack:esp32:m5stack_core2"
FLAGS = "-fstack-usage -fcallgraph-info=su,da"
BASE = "_Z8loopTaskPv"
ROOTS = {"setup()": "_Z5setupv", "loop()": "_Z4loopv"}
INDIRECT = "__indirect_call"
REASONS = {
    "indirect": "Indirect calls (function pointers, virtual methods); targets not followed",
    "recursion": "Recursion; each cycle counted once",
    "dynamic": "Dynamic frames (alloca or VLA); 'dynamic' is a minimum, 'dynamic,bounded' a maximum",
    "nodata": "Callees with no stack data (ROM, assembly, precompiled libraries, libgcc)",
}
SHOWN = 10

NODE = re.compile(r'^node: \{ title: "([^"]*)" label: "((?:[^"\\]|\\.)*)"')
EDGE = re.compile(r'^edge: \{ sourcename: "([^"]*)" targetname: "([^"]*)"(?: label: "([^"]*)")?')
FRAME = re.compile(r"^(\d+) bytes \(([a-z,]+)\)$")


@dataclass
class Func:
    name: str
    loc: str
    frame: int
    qualifier: str
    calls: list = field(default_factory=list)  # (target title, call site)


def arduino_cli():
    return shutil.which("arduino-cli") or os.path.expanduser("~/bin/arduino-cli")


def build(sketch, work):
    copy = work / "climb-buddy"
    shutil.copytree(sketch, copy)
    out = work / "build"
    subprocess.run(
        [arduino_cli(), "compile", "-b", FQBN, "--build-path", str(out),
         "--build-property", f"compiler.c.extra_flags={FLAGS}",
         "--build-property", f"compiler.cpp.extra_flags={FLAGS}", str(copy)],
        check=True, stdout=subprocess.DEVNULL)
    return copy, out


def loop_stack_size(copy):
    props = subprocess.run(
        [arduino_cli(), "compile", "-b", FQBN, "--show-properties", str(copy)],
        check=True, capture_output=True, text=True).stdout
    libs = re.search(r"^runtime\.tools\.esp32-libs\.path=(.*)$", props, re.M).group(1)
    sdkconfig = Path(libs) / "sdkconfig"
    size = re.search(r"^CONFIG_ARDUINO_LOOP_STACK_SIZE=(\d+)$", sdkconfig.read_text(), re.M)
    return int(size.group(1)), sdkconfig


def read_graph(out):
    """Return the defined functions by .ci title, every node's display name, and what failed to read."""
    funcs, names, problems = {}, {}, []
    for ci in sorted(out.rglob("*.ci")):
        su = {}
        for line in ci.with_suffix(".su").read_text().splitlines():
            key, size, qualifier = line.rsplit("\t", 2)
            su[key] = (int(size), qualifier)
        for line in ci.read_text().splitlines():
            if m := NODE.match(line):
                title, label = m.groups()
                lines = label.split("\\n")
                # GCC prints ")" as the name of any function with a format attribute.
                name = title.rsplit(":", 1)[-1] if lines[0] == ")" else lines[0]
                names.setdefault(title, name)
                if len(lines) < 3 or not (frame := FRAME.match(lines[2])):
                    continue
                key = f"{lines[1]}:{lines[0]}"
                if key not in su or su[key] != (int(frame[1]), frame[2]):
                    problems.append(f"{ci.name}: .ci frame disagrees with .su for {key}")
                size, qualifier = su.get(key, (int(frame[1]), frame[2]))
                if title in funcs:  # weak and strong definitions of one symbol
                    funcs[title].frame = max(funcs[title].frame, size)
                else:
                    funcs[title] = Func(name, lines[1], size, qualifier)
            elif m := EDGE.match(line):
                source, target, site = m.groups()  # calls into GCC's split parts and clones have no site
                funcs[source].calls.append((target, site or funcs[source].loc))
            elif line.startswith(("node:", "edge:")):
                problems.append(f"{ci.name}: unparsed line {line[:100]}")
    # GCC labels a clone (foo$part$0, foo$isra$0) with its suffix alone; name it after foo.
    for title, f in funcs.items():
        prefix, _, mangled = title.rpartition(":")
        parent, *suffix = mangled.split("$")
        if suffix:
            parent_name = names.get(f"{prefix}:{parent}") or names.get(parent, parent)
            f.name = f"{parent_name} [{'.'.join(suffix)}]"
    return funcs, names, problems


def resolver(funcs):
    """Map a call target to the title of its definition, or None when it has no stack data."""
    copies = {}
    for title in funcs:
        if ":" in title:
            copies.setdefault(title.rsplit(":", 1)[1], []).append(title)

    def resolve(target):
        # GCC emits complete-object constructors and destructors (C1, D1) as aliases of C2, D2.
        for t in (target, re.sub(r"([CD])1E", r"\g<1>2E", target)):
            if t in funcs:
                return t
            mangled = t.rsplit(":", 1)[-1]
            if mangled.startswith("_Z") and mangled in copies:  # inline function emitted in another unit
                return max(copies[mangled], key=lambda c: funcs[c].frame)
        return None
    return resolve


def analyse(root, base, funcs, names, resolve, reasons):
    """Return the deepest path from root and record what the walk could not see."""
    best, order, back, active = {}, [], set(), set()

    def walk(t):
        if t in best:
            return best[t][0]
        active.add(t)
        deepest, nxt = 0, None
        for target, _ in funcs[t].calls:
            c = resolve(target)
            if c is None:
                continue
            if c in active:
                back.add((t, c))
                continue
            if (d := walk(c)) > deepest:
                deepest, nxt = d, c
        active.discard(t)
        best[t] = (funcs[t].frame + deepest, nxt)
        order.append(t)
        return best[t][0]

    walk(root)

    # Stack in use on entry to each function, over the call graph without its back edges.
    entry = {root: base}
    for t in reversed(order):
        for target, _ in funcs[t].calls:
            c = resolve(target)
            if c is not None and (t, c) not in back:
                entry[c] = max(entry.get(c, 0), entry[t] + funcs[t].frame)

    def note(kind, what, used):
        reasons[kind][what] = max(reasons[kind].get(what, 0), used)

    for t in order:
        f = funcs[t]
        used = entry[t] + f.frame
        if f.qualifier != "static":
            note("dynamic", f"{f.name} ({f.qualifier}, {f.frame} bytes)", used)
        for target, site in f.calls:
            if target == INDIRECT:
                note("indirect", f"{f.name} at {short(site)}", used)
            elif resolve(target) is None:
                note("nodata", names.get(target, target), used)
    for t, c in back:
        note("recursion", f"{funcs[t].name} -> {funcs[c].name}", entry[t] + funcs[t].frame)

    path, t = [], root
    while t is not None:
        path.append(t)
        t = best[t][1]
    return base + best[root][0], path, set(order)


def short(loc):
    return Path(loc).name


def clip(name, width=90):
    return name if len(name) <= width else name[: width - 3] + "..."


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--all", action="store_true", help="list every reason, not just the top ten")
    parser.add_argument("--max-used", type=int, metavar="PERCENT", help="exit 1 when the worst case uses more of the stack")
    args = parser.parse_args()

    sketch = Path(__file__).resolve().parent.parent / "climb-buddy"
    with tempfile.TemporaryDirectory() as tmp:
        copy, out = build(sketch, Path(tmp))
        stack, sdkconfig = loop_stack_size(copy)
        funcs, names, problems = read_graph(out)

    sys.setrecursionlimit(10000)
    resolve = resolver(funcs)
    base = funcs[BASE]
    reasons = {kind: {} for kind in REASONS}
    print(f"Loop task stack: {stack} bytes (CONFIG_ARDUINO_LOOP_STACK_SIZE in {sdkconfig})")
    if any("SET_LOOP_TASK_STACK_SIZE" in p.read_text(errors="ignore") for p in sketch.rglob("*.[hi]*")):
        print("WARNING: the sketch calls SET_LOOP_TASK_STACK_SIZE, so the sdkconfig size does not apply")
    if problems:
        print(f"WARNING: {len(problems)} problems reading the call graph, e.g. {problems[0]}")

    worst, reachable = 0, set()
    for label, root in ROOTS.items():
        total, path, seen = analyse(root, base.frame, funcs, names, resolve, reasons)
        worst, reachable = max(worst, total), reachable | seen
        print(f"\n{label}: {total} bytes worst case, {stack - total} bytes headroom")
        print(f"  {'bytes':>6} {'total':>6}  function")
        running = 0
        for f in [base] + [funcs[t] for t in path]:
            running += f.frame
            mark = "" if f.qualifier == "static" else f"  [{f.qualifier}]"
            print(f"  {f.frame:>6} {running:>6}  {clip(f.name)}  {short(f.loc)}{mark}")

    print(f"\nHeadroom: {stack} - {worst} = {stack - worst} bytes ({100 * worst / stack:.1f}% of the stack used)")

    print("\nTen largest frames reachable from setup() or loop():")
    for t in sorted(reachable, key=lambda t: (-funcs[t].frame, funcs[t].name))[:10]:
        f = funcs[t]
        print(f"  {f.frame:>6}  {clip(f.name)}  {short(f.loc)}  [{f.qualifier}]")

    print("\nWhy the bound may be low (bytes already in use at that point, deepest first):")
    for kind, title in REASONS.items():
        items = sorted(reasons[kind].items(), key=lambda kv: (-kv[1], kv[0]))
        print(f"\n  {title}: {len(items)}")
        for what, used in items if args.all else items[:SHOWN]:
            print(f"  {used:>6}  {clip(what, 110)}")
        if not args.all and len(items) > SHOWN:
            print(f"          ... {len(items) - SHOWN} more (--all lists them)")
    print("\n  Not modelled: the interrupt context frame saved on the task stack, linker --wrap"
          "\n  redirects, and FreeRTOS's own use of the stack when the task blocks or is preempted.")

    if args.max_used is not None and 100 * worst > args.max_used * stack:
        print(f"\nFAIL: the worst case uses more than {args.max_used}% of the stack")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
