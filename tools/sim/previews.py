#!/usr/bin/env python3
"""Render sprites/previews from the real sketch in the host simulator.

  python3 tools/sim/previews.py

Every picture is a frame the firmware drew: the same M5GFX code, fonts,
and RGB565 colors as the Core2. GIFs play at 25 frames per second.
"""

import csv
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench  # noqa: E402

ROOT = bench.ROOT
OUT = ROOT / "sprites" / "previews"
FPS = 25
NAMES = ("dusty", "kip", "craggy", "momo")
TITLES = ("Dusty", "Kip", "Craggy", "Momo")
# label in the scenario -> seconds of GIF taken from the start of that phase
CLIPS = {"okay": 4.0, "attempt": 4.5, "send": 6.0, "happy": 4.0}
INK = (40, 32, 28)
PAPER = (255, 252, 248)


def font(size):
    return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)


def run(sim, scenario, work):
    out = Path(work) / scenario
    out.mkdir()
    for header, name in (("scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash", "frames.csv"),
                         ("scenario,target,down_ms,response_ms", "taps.csv"),
                         ("scenario,label,start_ms,end_ms", "segments.csv")):
        (out / name).write_text(header + "\n")
    subprocess.run([str(sim), "--out", str(out), "--video", str(FPS), scenario], check=True)
    with open(out / "segments.csv") as f:
        segments = [(r["label"], int(r["start_ms"]), int(r["end_ms"])) for r in csv.DictReader(f)]
    return out, segments


def shot(out, scenario, name):
    return Image.open(out / "shots" / ("%s-%s.ppm" % (scenario, name))).convert("RGB")


def gif(out, scenario, segments, label, seconds, path):
    start, end = next((s, e) for l, s, e in segments if l == label)
    end = min(end, start + int(seconds * 1000))
    step = 1000 // FPS
    frames = [Image.open(out / "video" / ("%s-%05d.ppm" % (scenario, i))).convert("RGB")
              for i in range((start + step - 1) // step, end // step)]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=step, loop=0)


def sheet(rows, cols, tiles, path, title=None):
    """tiles[r][c] are 320x240 screens, drawn at half size with row and column labels."""
    tw, th, pad, gutter = 160, 120, 8, 56
    top = 36 if title else 0
    width = pad + gutter + len(cols) * (tw + pad)
    height = top + 24 + len(rows) * (th + pad)
    image = Image.new("RGB", (width, height), PAPER)
    pen = ImageDraw.Draw(image)
    if title:
        pen.text((pad, 6), title, font=font(16), fill=INK)
    for c, label in enumerate(cols):
        pen.text((pad + gutter + c * (tw + pad), top + 4), label, font=font(14), fill=INK)
    for r, label in enumerate(rows):
        y = top + 24 + r * (th + pad)
        pen.text((pad, y + 8), label, font=font(10), fill=INK)
        for c, tile in enumerate(tiles[r]):
            image.paste(tile.resize((tw, th), Image.NEAREST), (pad + gutter + c * (tw + pad), y))
    image.save(path)


def main():
    with tempfile.TemporaryDirectory() as work:
        sketch = ROOT / "climb-buddy"
        sim = bench.build(sketch, "previews", bench.ui_version(sketch))
        screens = {}
        for name in NAMES:
            out, segments = run(sim, "preview-" + name, work)
            scenario = "preview-" + name
            for still in ("okay", "send", "happy", "log", "summary", "clock"):
                image = shot(out, scenario, still)
                image.save(OUT / ("%s-%s.png" % (name, still)))
                screens[(name, still)] = image
            shot(out, scenario, "select-info").save(OUT / ("select-info-%s.png" % name))
            screens[(name, "select-info")] = shot(out, scenario, "select-info")
            screens["select"] = shot(out, scenario, "select")
            for label, seconds in CLIPS.items():
                gif(out, scenario, segments, label, seconds, OUT / ("%s-%s.gif" % (name, label)))
            sad, sad_segments = run(sim, "sad-" + name, work)
            screens[(name, "sad")] = shot(sad, "sad-" + name, "sad")
            screens[(name, "sad")].save(OUT / ("%s-sad.png" % name))
            gif(sad, "sad-" + name, sad_segments, "idle-sad", 4.0, OUT / ("%s-sad.gif" % name))
            shutil.rmtree(out)
            shutil.rmtree(sad)
    screens["select"].save(OUT / "select.png")

    sheet(TITLES, ("sad", "okay", "happy", "send"),
          [[screens[(n, m)] for m in ("sad", "okay", "happy", "send")] for n in NAMES], OUT / "scenes.png")
    sheet(TITLES, ("Play", "Log", "Summary", "Clock", "Note"),
          [[screens[(n, m)] for m in ("happy", "log", "summary", "clock", "select-info")] for n in NAMES],
          OUT / "text-audit.png", title="Text audit")
    bars = Image.new("RGB", (320 * 3, 40 * 3 * 4))
    for i, name in enumerate(NAMES):
        bar = screens[(name, "okay")].crop((0, 200, 320, 240))
        bars.paste(bar.resize((320 * 3, 40 * 3), Image.NEAREST), (0, i * 120))
    bars.save(OUT / "buttons.png")
    print("wrote previews to %s" % OUT.relative_to(ROOT))


if __name__ == "__main__":
    main()
