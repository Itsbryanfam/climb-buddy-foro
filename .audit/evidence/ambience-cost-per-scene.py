import csv, glob, os, re, subprocess, sys, tempfile
from collections import defaultdict
from pathlib import Path

ROOT = Path("/workspace")
SIM = ROOT / "tools" / "sim"


def build(ref, name):
    work = Path(tempfile.mkdtemp())
    data = subprocess.run(["git", "-C", str(ROOT), "archive", ref, "climb-buddy"], check=True, capture_output=True).stdout
    subprocess.run(["tar", "-x", "-C", str(work)], input=data, check=True)
    env = dict(os.environ, SIM_NAME=name, SIM_DEFS="-DCLIMB_BUDDY_UI=2")
    subprocess.run([str(SIM / "build.sh"), str(work / "climb-buddy")], check=True, env=env, stdout=subprocess.DEVNULL)
    return SIM / "build" / name / "sim"


def fresh(d):
    d.mkdir(parents=True, exist_ok=True)
    (d / "frames.csv").write_text("scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash\n")
    (d / "taps.csv").write_text("scenario,target,down_ms,response_ms\n")
    (d / "segments.csv").write_text("scenario,label,start_ms,end_ms\n")


def measure(sim, scenario):
    d = Path(tempfile.mkdtemp())
    fresh(d)
    subprocess.run([str(sim), "--out", str(d), scenario], check=True, stdout=subprocess.DEVNULL)
    seconds = defaultdict(float)
    for s in csv.DictReader(open(d / "segments.csv")):
        seconds[s["label"]] += (int(s["end_ms"]) - int(s["start_ms"])) / 1000
    spi = defaultdict(int)
    for f in csv.DictReader(open(d / "frames.csv")):
        spi[f["label"]] += int(f["spi_bytes"])
    c = Path(tempfile.mkdtemp())
    fresh(c)
    out = c / "cg.out"
    subprocess.run(["valgrind", "--tool=callgrind", "--collect-atstart=no", "--callgrind-out-file=%s" % out,
                    str(sim), "--out", str(c), scenario], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    instr = defaultdict(int)
    for dump in glob.glob(str(out) + "*"):
        text = Path(dump).read_text(errors="replace")
        label = re.search(r"^desc: Trigger: Client Request: (.*)$", text, re.M)
        total = re.search(r"^(?:summary|totals): (\d+)", text, re.M)
        if label and total:
            instr[label.group(1)] += int(total.group(1))
    return {l: (spi[l] / 1024 / seconds[l], instr[l] / 1e6 / seconds[l]) for l in ("idle-okay", "idle-happy")}


a = build(sys.argv[1], "cost-a")
b = build(sys.argv[2], "cost-b")
print("%-13s %-10s %18s %18s" % ("scenario", "phase", "extra SPI KB/s", "extra CPU Minstr/s"))
for name in ("dusty", "kip", "craggy", "momo"):
    ma = measure(a, "play-" + name)
    mb = measure(b, "play-" + name)
    for phase in ("idle-okay", "idle-happy"):
        print("%-13s %-10s %18.2f %18.3f" % ("play-" + name, phase, mb[phase][0] - ma[phase][0], mb[phase][1] - ma[phase][1]))
