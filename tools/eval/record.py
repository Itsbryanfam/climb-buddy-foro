#!/usr/bin/env python3
"""Records simulator scenarios as short videos a judge can watch.

usage: tools/eval/record.py --sim SIM --out DIR [--work DIR] [--fps N] SCENARIO ...

SIM is a simulator built with tools/sim/build.sh. Each scenario runs twice.
The first run writes events.csv and frames.csv, and from them the recorder
picks what is worth watching: touches, tones, buzzes, the backlight
changing, the board falling asleep, tilts, skipped time, the board
starting, and lit frames that change a tenth of the screen or more.
Moments play at the board's own speed. Any other stretch longer than 5 s
becomes a 1.2 s card that says how much time passed. The second run
captures the screen at exactly the times the video shows, and both runs
must agree.

What the board does on its own with its light and sleep (lighting up,
dimming, going dark, sleeping, waking) shows the first time each way.
After that it happens inside a card, which counts it, so a board that
sleeps every few minutes does not stretch the video. Within 2 s of a touch
everything shows. A wake shows only through the light it turns on. The
light a board turns on as it starts shows with the start and counts for
none of these.

Each frame is the 320x240 screen at twice its size, dimmed as the backlight
dims it, with a ring where a finger touches, over a caption strip with the
board's clock and what it just did. Captions stay up 1.5 s and cards 1.2 s,
so a viewer sampling one frame a second still sees each of them.

Writes DIR/<scenario>.mp4 and DIR/<scenario>.log.txt, a plain event log
keyed to the video's own clock.
"""

import argparse
import bisect
import csv
import datetime
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import power  # noqa: E402

W, H = 320, 240
SCALE = 2
CAPTION_H = 96
BIG_CHANGE = W * H // 10
PLAYED_GAP_MS = 5000
CARD_S = 1.2
CAPTION_S = 1.5
RING_AFTER_MS = 600
QUIET_SHOWN = 1
PROMPTED_MS = 2000
# Board time each kind of moment shows before and after it, in ms.
AROUND = {
    "touch": (200, 1200),
    "tone": (300, 1500),
    "vibration": (300, 1500),
    "backlight": (300, 1500),
    "display-sleep": (300, 1500),
    "sleep": (500, 1500),
    "tilt": (300, 1500),
    "boot": (0, 2500),
    "jump": (0, 1500),
    "big": (300, 1500),
    "end": (1500, 0),
}
CSV_HEADERS = {
    "frames.csv": "scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash",
    "taps.csv": "scenario,target,down_ms,response_ms",
    "segments.csv": "scenario,label,start_ms,end_ms",
    "events.csv": "scenario,t_ms,event,args",
}
FONT_DIR = Path("/usr/share/fonts/truetype/dejavu")


def font(size, bold=False, mono=False):
    name = "DejaVuSansMono" if mono else "DejaVuSans"
    path = FONT_DIR / ("%s%s.ttf" % (name, "-Bold" if bold else ""))
    try:
        return ImageFont.truetype(str(path), size)
    except OSError:
        return ImageFont.load_default(size)


def run_sim(sim, scenario, out, capture=None):
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    for name, header in CSV_HEADERS.items():
        (out / name).write_text(header + "\n")
    cmd = [str(sim), "--out", str(out)]
    if capture:
        cmd += ["--capture", str(capture[0]), str(capture[1])]
    done = subprocess.run(cmd + [scenario], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if done.returncode != 0:
        raise SystemExit("%s %s failed (exit %d):\n%s" % (sim, scenario, done.returncode, done.stdout))


def read_rows(path):
    with open(path) as f:
        return list(csv.DictReader(f))


class Run:
    """What one run of a scenario did, on the board's clock in ms."""

    def __init__(self, out, scenario):
        self.events = [(int(r["t_ms"]), r["event"], r["args"].split())
                       for r in read_rows(out / "events.csv") if r["scenario"] == scenario]
        self.frames = [(int(r["t_ms"]), int(r["changed"]))
                       for r in read_rows(out / "frames.csv") if r["scenario"] == scenario]
        self.end = max([t for t, _, _ in self.events] + [t for t, _ in self.frames] + [0])
        self.anchors = []
        for t, kind, args in self.events:
            if kind == "clock":
                self.anchors.append((t, int(args[1])))
            elif kind == "boot":
                self.anchors.append((t, int(args[0])))
        self.anchor_times = [t for t, _ in self.anchors]
        self.jumps = sorted(t for t, kind, args in self.events if kind == "jump" and int(args[0]) > 0)
        self.fingers = self._fingers()
        self.levels = self._steps("backlight", lambda args: int(args[0]), 0)
        self.asleep = self._sleep()
        self.folded = self._folded()

    def _steps(self, kind, value, initial):
        times, values = [0], [initial]
        for t, k, args in self.events:
            if k == kind:
                times.append(t)
                values.append(value(args))
        return times, values

    def _sleep(self):
        times, values = [0], [False]
        for t, k, _ in self.events:
            if k in ("sleep", "wake", "boot"):
                times.append(t)
                values.append(k == "sleep")
        return times, values

    def way(self, t, kind, args):
        """How this event changed the board's light or sleep: lit, dimmed, dark, slept or woke, or None."""
        if kind == "backlight":
            level, before = int(args[0]), self.at(self.levels, t - 1)
            if level != before:
                return "lit" if level > before else "dark" if level == 0 else "dimmed"
        if kind == "display-sleep":
            return "dark" if args[0] == "1" else "lit"
        if kind == "sleep":
            return "slept"
        if kind == "wake":
            return "woke"
        return None

    def prompted(self, t):
        return any(down <= t <= (self.end if up is None else up) + PROMPTED_MS for down, up, _ in self.fingers)

    def _folded(self):
        """Indexes of the events the board did on its own in a way it had already shown QUIET_SHOWN times.

        The light a board turns on as it starts, in the ms of its boot event, is part of starting."""
        starts = {t for t, kind, _ in self.events if kind == "boot"}
        shown, folded = {}, set()
        for i, (t, kind, args) in enumerate(self.events):
            way = self.way(t, kind, args)
            if way is None or t in starts or self.prompted(t):
                continue
            shown[(way, kind)] = shown.get((way, kind), 0) + 1
            if shown[(way, kind)] > QUIET_SHOWN:
                folded.add(i)
        return folded

    def _fingers(self):
        """Each touch as [down, up, [(t, x, y), ...]]; up is None while the finger stays down."""
        touches, down = [], {}
        for t, k, args in self.events:
            if k == "boot":
                for i in down.values():
                    touches[i][1] = t
                down.clear()
            if k not in ("touch", "move", "release"):
                continue
            x, y, finger = int(args[0]), int(args[1]), args[2]
            if k == "touch":
                down[finger] = len(touches)
                touches.append([t, None, [(t, x, y)]])
            elif finger in down:
                touch = touches[down[finger]]
                touch[2].append((t, x, y))
                if k == "release":
                    touch[1] = t
                    del down[finger]
        return touches

    @staticmethod
    def at(steps, t):
        times, values = steps
        return values[max(0, bisect.bisect_right(times, t) - 1)]

    def rtc(self, t, after=True):
        """The board's clock in seconds at t, after or before what happened at t."""
        i = (bisect.bisect_right if after else bisect.bisect_left)(self.anchor_times, t) - 1
        if i < 0:
            if not self.anchors:
                return 0.0
            i = 0
        ta, base = self.anchors[i]
        return base + (t - ta) / 1000.0

    def moments(self):
        spans = []

        def add(kind, t, until=None):
            before, after = AROUND[kind]
            jumped = bisect.bisect_right(self.jumps, t) - 1
            start = max(0, t - before, self.jumps[jumped] if jumped >= 0 else 0)
            spans.append((start, min(self.end, (t if until is None else until) + after)))

        for down, up, _ in self.fingers:
            add("touch", down, up if up is not None else self.end)
        for i, (t, k, args) in enumerate(self.events):
            if i in self.folded:
                continue
            if k in ("tone", "backlight", "display-sleep", "sleep", "tilt", "boot", "jump"):
                add(k, t)
            elif k == "vibration" and args[0] != "0":
                add(k, t)
        for t, changed in self.frames:
            if changed >= BIG_CHANGE and self.at(self.levels, t) > 0:
                add("big", t)
        add("end", self.end)
        return sorted(spans)

    def plan(self):
        """The video as ["play", start, end] and ["card", start, end] items in board ms."""
        merged = [[0, 0]]
        for s, e in self.moments():
            jumped = any(merged and merged[-1][1] < j <= s for j in self.jumps)
            if merged and s - merged[-1][1] <= PLAYED_GAP_MS and not jumped:
                merged[-1][1] = max(merged[-1][1], e)
            else:
                merged.append([s, e])
        items, cursor = [], 0
        for s, e in merged:
            if s > cursor:
                items.append(["card", cursor, s])
            elif any(j == s for j in self.jumps) and s > 0:
                items.append(["card", s, s])
            t = s
            for j in self.jumps:
                if s < j <= e:
                    if j > t:
                        items.append(["play", t, j])
                    items.append(["card", j, j])
                    t = j
            if e > t:
                items.append(["play", t, e])
            cursor = max(cursor, e)
        joined = []
        for item in items:
            if joined and item[0] == "card" and joined[-1][0] == "card" and joined[-1][2] == item[1]:
                joined[-1][2] = item[2]
            else:
                joined.append(item)
        return joined


def clock_text(seconds, with_seconds=True):
    when = datetime.datetime.fromtimestamp(int(seconds), datetime.timezone.utc)
    hour = when.hour % 12 or 12
    clock = "%d:%02d%s %s" % (hour, when.minute, ":%02d" % when.second if with_seconds else "",
                              "AM" if when.hour < 12 else "PM")
    return "%s %s %d, %s" % (when.strftime("%a"), when.strftime("%b"), when.day, clock)


def span_text(seconds):
    seconds = int(round(seconds))
    days, rest = divmod(seconds, 86400)
    hours, rest = divmod(rest, 3600)
    minutes, secs = divmod(rest, 60)
    parts = []
    if days:
        parts.append("%d day%s" % (days, "" if days == 1 else "s"))
    if hours:
        parts.append("%d h" % hours)
    if minutes and not days:
        parts.append("%d min" % minutes)
    if not parts:
        parts.append("%d s" % secs)
    return " ".join(parts)


def tilt_text(args):
    """Which way the board leans, from the tilt event's x, y and z in thousandths of g."""
    x, y, z = (int(a) / 1000.0 for a in args)
    if z >= 0.9:
        return "flat, face up"
    if z <= -0.9:
        return "face down"
    side = ("left" if x < 0 else "right") if abs(x) >= abs(y) else ("top" if y < 0 else "bottom")
    return ("onto its %s edge" if abs(z) < 0.3 else "towards its %s edge") % side


def quiet_text(counts):
    """What the board did on its own inside a card, from (way, times) in the order it first did each."""
    words = {"lit": "lit up", "dimmed": "dimmed", "dark": "went dark", "slept": "slept", "woke": "woke"}
    times = {n for _, n in counts}
    if times == {1}:
        return "The board " + ", then ".join(words[way] for way, _ in counts)
    if len(times) == 1 and len(counts) > 1:
        parts, each = [words[way] for way, _ in counts], ", %d times each" % times.pop()
    else:
        parts, each = [words[way] + (" once" if n == 1 else " %d times" % n) for way, n in counts], ""
    return "The board " + (parts[0] if len(parts) == 1 else ", ".join(parts[:-1]) + " and " + parts[-1]) + each


def wrap(draw, text, face, width):
    lines = [""]
    for word in text.split():
        joined = (lines[-1] + " " + word) if lines[-1] else word
        if draw.textlength(joined, font=face) <= width or not lines[-1]:
            lines[-1] = joined
        else:
            lines.append(word)
    return lines


def say(kind, args):
    """Plain words for one event, or None when the video does not mention it."""
    if kind == "tone":
        return ("Tone %s Hz%s" % (args[0], ", until stopped" if args[1] == "-1" else " for %.2f s" % (int(args[1]) / 1000.0))
                + ("" if int(args[3]) > 0 else ", muted"))
    if kind == "vibration":
        return "Vibration on" if args[0] != "0" else "Vibration off"
    if kind == "backlight":
        level = int(args[0])
        return "Screen light off" if level == 0 else "Screen light %d%%" % round(level * 100 / 255)
    if kind == "sleep":
        timer = int(args[0])
        wakes = []
        if args[1] == "1":
            wakes.append("a touch")
        if timer >= 0:
            wakes.append("%s" % span_text(timer / 1000.0))
        return "Board sleeps (wakes on %s)" % " or after ".join(wakes) if wakes else "Board sleeps"
    if kind == "wake":
        return "Board wakes (%s)" % ("touch" if args[0] == "touch" else "timer")
    if kind == "tilt":
        return "Board tilted %s" % tilt_text(args)
    if kind == "speaker":
        return "Speaker on" if args[0] == "1" else "Speaker off"
    return None


class Composer:
    def __init__(self, run, fps):
        self.run, self.fps = run, fps
        self.big = font(30, bold=True)
        self.mid = font(20)
        self.small = font(17)
        self.clock = font(22, bold=True, mono=True)
        self.captions = []

    def ring(self, draw, t):
        for down, up, path in self.run.fingers:
            if t < down or (up is not None and t > up + RING_AFTER_MS):
                continue
            pos = [p for p in path if p[0] <= t][-1]
            x, y = pos[1] * SCALE, min(pos[2], H - 4) * SCALE
            r = 18 if up is None or t <= up else 12
            draw.ellipse([x - r - 2, y - r - 2, x + r + 2, y + r + 2], outline=(0, 0, 0), width=6)
            draw.ellipse([x - r, y - r, x + r, y + r], outline=(255, 255, 255), width=3)

    def screen(self, frame, t, dim=1.0):
        """The screen at twice its size, as bright as the backlight makes it: level 127, M5GFX's default, is full."""
        level = self.run.at(self.run.levels, t)
        lit = power.backlight_ma(level) / power.backlight_ma(127)
        factor = dim * (min(1.0, lit ** (1 / 2.2)) if level > 0 else 0.0)
        big = np.repeat(np.repeat(frame, SCALE, axis=0), SCALE, axis=1)
        if factor < 1.0:
            big = (big.astype(np.float32) * factor).astype(np.uint8)
        return big, level

    def caption(self, draw, top, t, out_t, level):
        draw.rectangle([0, top, W * SCALE, top + CAPTION_H], fill=(24, 24, 28))
        draw.text((14, top + 10), clock_text(self.run.rtc(t)), font=self.clock, fill=(255, 255, 255))
        asleep = self.run.at(self.run.asleep, t)
        state = "ASLEEP" if asleep else ("SCREEN OFF" if level == 0 else "LIGHT %d%%" % round(level * 100 / 255))
        width = draw.textlength(state, font=self.small)
        draw.text((W * SCALE - 14 - width, top + 14), state, font=self.small,
                  fill=(150, 170, 255) if asleep else (200, 200, 200))
        lines = [""]
        for text in [text for start, end, text in self.captions if start <= out_t < end]:
            joined = (lines[-1] + "   " + text) if lines[-1] else text
            if draw.textlength(joined, font=self.mid) <= W * SCALE - 28:
                lines[-1] = joined
            else:
                lines.append(text)
        for i, line in enumerate(lines[-2:]):
            draw.text((14, top + 44 + 24 * i), line, font=self.mid, fill=(255, 214, 90))

    def play_frame(self, frame, t, out_t):
        big, level = self.screen(frame, t)
        image = Image.new("RGB", (W * SCALE, H * SCALE + CAPTION_H))
        image.paste(Image.fromarray(big), (0, 0))
        draw = ImageDraw.Draw(image)
        self.ring(draw, t)
        self.caption(draw, H * SCALE, t, out_t, level)
        return image

    def card(self, frame, start, end):
        run = self.run
        before, after = run.rtc(start, after=False), run.rtc(end)
        image = Image.new("RGB", (W * SCALE, H * SCALE + CAPTION_H), (16, 16, 20))
        image.paste(Image.fromarray(self.screen(frame, start, dim=0.25)[0]), (0, 0))
        draw = ImageDraw.Draw(image)
        lines = [(span_text(after - before) + " later", self.big, (255, 255, 255)),
                 ("%s  to  %s" % (clock_text(before, False), clock_text(after, False)), self.mid, (220, 220, 220))]
        ways = {}
        for i, (t, kind, args) in enumerate(run.events):
            if i in run.folded and start <= t < end:
                ways.setdefault(run.way(t, kind, args), set()).add(t)
        if ways:
            text = quiet_text([(way, len(times)) for way, times in ways.items()])
            lines += [(line, self.small, (190, 190, 190)) for line in wrap(draw, text, self.small, W * SCALE - 40)]
        # What happens at the card's end opens the play after it.
        asleep = run.at(run.asleep, end - 1)
        level = run.at(run.levels, end - 1)
        state = "Board asleep" if asleep else "Screen light off" if level == 0 else "Screen light %d%%" % round(level * 100 / 255)
        lines.append((state if ways else state + " the whole time", self.small, (190, 190, 190)))
        y = (H * SCALE + CAPTION_H) // 2 - 60
        for text, face, color in lines:
            width = draw.textlength(text, font=face)
            draw.text(((W * SCALE - width) / 2, y), text, font=face, fill=color)
            y += 48 if face is self.big else 36 if face is self.mid else 26
        return image


def frame_times(plan, fps):
    """Board time for each video frame, None for card frames, with each item's frame range."""
    times, spans = [], []
    for kind, start, end in plan:
        first = len(times)
        if kind == "play":
            n = max(1, int(round((end - start) * fps / 1000.0)))
            times += [start + int(k * 1000 / fps) for k in range(n)]
        else:
            times += [None] * int(round(CARD_S * fps))
        spans.append((first, len(times)))
    return times, spans


def read_capture(path):
    frames = {}
    size = W * H * 3
    with open(path, "rb") as f:
        while True:
            head = f.read(4)
            if len(head) < 4:
                break
            (t,) = struct.unpack("<I", head)
            frames[t] = np.frombuffer(f.read(size), dtype=np.uint8).reshape(H, W, 3)
    return frames


def write_log(path, rows):
    with open(path, "w") as f:
        f.write("video   board clock               what happened\n")
        for out_t, rtc, text in rows:
            f.write("%-7s %-25s %s\n" % ("%d:%04.1f" % divmod(out_t, 60), clock_text(rtc), text))


def record(sim, scenario, video, log, work, fps=30):
    """Records one scenario. Returns the video's length in seconds, its cards, and the first run's folder."""
    first, second = work / "plan", work / "capture"
    run_sim(sim, scenario, first)
    run = Run(first, scenario)
    plan = run.plan()
    times, spans = frame_times(plan, fps)
    wanted = sorted({t for t in times if t is not None} | {max(0, start) for kind, start, _ in plan if kind == "card"})
    work.mkdir(parents=True, exist_ok=True)
    (work / "times.txt").write_text("".join("%d\n" % t for t in wanted))
    capture = work / "capture.bin"
    if capture.exists():
        capture.unlink()
    run_sim(sim, scenario, second, (work / "times.txt", capture))
    for name in ("events.csv", "frames.csv"):
        if (first / name).read_bytes() != (second / name).read_bytes():
            raise SystemExit("%s: the capture run's %s differs from the first run's" % (scenario, name))
    shots = read_capture(capture)
    missing = [t for t in wanted if t not in shots]
    if missing:
        raise SystemExit("%s: no capture at %d of %d times, first %d ms" % (scenario, len(missing), len(wanted), missing[0]))

    def video_time(t):
        """Where t falls in the video, and whether a card covers it. A card ends where the play after it starts."""
        for (kind, start, end), (lo, hi) in zip(plan, spans):
            if kind == "play" and start <= t < end:
                return lo / fps + (t - start) / 1000.0, False
            if kind == "card" and start <= t < end:
                return lo / fps, True
        return len(times) / fps, False

    composer = Composer(run, fps)
    log_rows = []
    # run.fingers holds one entry per touch event, in order. Two fingers can land in the same ms.
    fingers = iter(run.fingers)
    booted = False
    for t, kind, args in run.events:
        text = say(kind, args)
        if kind == "touch":
            _, up, path = next(fingers)
            (_, x, y), (_, x2, y2) = path[0], path[-1]
            if up is None:
                text = "Finger down at %d, %d" % (x, y)
            elif (x2, y2) != (x, y):
                text = "Slide from %d, %d to %d, %d" % (x, y, x2, y2)
            elif up - t >= 400:
                text = "Press at %d, %d for %.1f s" % (x, y, (up - t) / 1000.0)
            else:
                text = "Tap at %d, %d" % (x, y)
        elif kind == "boot":
            text = "Board restarts" if booted else "Board starts"
            booted = True
        elif kind == "end":
            text = "Recording ends"
        if text is None:
            continue
        out_t, carded = video_time(t)
        log_rows.append((out_t, run.rtc(t), text))
        if kind not in ("boot", "end", "speaker") and not carded:
            composer.captions.append((out_t, out_t + CAPTION_S, text))
    for (kind, start, end), (lo, hi) in zip(plan, spans):
        if kind == "card":
            before, after = run.rtc(start, after=False), run.rtc(end)
            jumped = any(start <= j <= end for j in run.jumps)
            log_rows.append((lo / fps, before, "%s pass%s, shown as a %.1f s card" % (
                span_text(after - before), " (the clock skipped ahead)" if jumped else "", CARD_S)))
    log_rows.sort(key=lambda row: (row[0], row[2] not in ("Board starts", "Board restarts"), row[1]))

    video.parent.mkdir(parents=True, exist_ok=True)
    encoder = subprocess.Popen(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
         "-s", "%dx%d" % (W * SCALE, H * SCALE + CAPTION_H), "-r", str(fps), "-i", "-", "-an",
         "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-pix_fmt", "yuv420p",
         "-movflags", "+faststart", "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:v", "+bitexact",
         str(video)], stdin=subprocess.PIPE)
    cards = 0
    for (kind, start, end), (lo, hi) in zip(plan, spans):
        if kind == "card":
            cards += 1
            image = composer.card(shots[max(0, start)], start, end).tobytes()
            for _ in range(hi - lo):
                encoder.stdin.write(image)
        else:
            for i in range(lo, hi):
                encoder.stdin.write(composer.play_frame(shots[times[i]], times[i], i / fps).tobytes())
    encoder.stdin.close()
    if encoder.wait() != 0:
        raise SystemExit("ffmpeg failed on %s" % video)
    write_log(log, log_rows)
    return {"seconds": len(times) / fps, "cards": cards, "run": first}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sim", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--work", type=Path)
    parser.add_argument("--fps", type=int, default=30)
    parser.add_argument("scenarios", nargs="+")
    args = parser.parse_args()
    work = args.work or args.out / ".work"
    for name in args.scenarios:
        done = record(args.sim, name, args.out / (name + ".mp4"), args.out / (name + ".log.txt"), work / name, args.fps)
        print("%s: %.1f s of video, %d cards" % (name, done["seconds"], done["cards"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
