#!/usr/bin/env python3
"""Estimates how long a Core2's battery lasts from what a simulated run did.

usage: tools/eval/power.py EVENTS_CSV [SCENARIO ...]

events.csv comes from tools/sim/sim.cpp. Every stretch of device time is
charged at the current the board draws in it: awake or in light sleep, plus
the backlight at its level, the speaker amplifier while it is switched on,
each tone while it sounds, and the vibration motor at its level. Time the
script skips with setRtc() is charged at the board's state when it skipped,
with a tone sounding only until its end.
The hours are the battery's capacity over the average current.

Every figure below comes from ASSUMPTIONS, and both versions in a judging
packet are charged by the same ones.
"""

import csv
import sys
from collections import namedtuple

BATTERY_MAH = 390.0
BATTERY_V = 3.7
BOOST_EFFICIENCY = 0.9
AMP_EFFICIENCY = 0.8
AWAKE_MA = 36.0
LIGHT_SLEEP_MA = 11.1
AMP_IDLE_MA = 13.0 * 5.0 / (BATTERY_V * BOOST_EFFICIENCY)
SPEAKER_FULL_W = 1.0
MOTOR_MA_AT_3V = 80.0
# Backlight level against the extra current it draws, joined by straight lines.
BACKLIGHT_MA = ((0, 0.0), (32, 2.0), (128, 36.0), (255, 86.0))

ASSUMPTIONS = [
    ("Battery", "390 mAh at 3.7 V, all of it usable.",
     "The Core2 v1.0 battery (M5Stack Core2 docs). Boards sold after 2023 carry 500 mAh."),
    ("Awake", "36 mA with the backlight off.",
     "furble measured an idle Core2 at 38 mA with the backlight at its minimum, level 32, under Arduino "
     "(https://github.com/gkoh/furble/wiki/Power-Consumption). 2 mA of that is taken as the backlight. "
     "The ESP32 datasheet gives 30 to 68 mA for the chip alone at 240 MHz with the radio off."),
    ("Backlight", "2 mA at level 32, 36 mA at 128, 86 mA at 255, straight lines between, 0 when off.",
     "furble's idle Core2 drew 38, 72 and 122 mA at minimum, half and full backlight; the steps above "
     "level 32 are the backlight's. The 2 mA at level 32 is a guess; furble's 7 mA total at that level with "
     "ESP-IDF power management caps it."),
    ("Light sleep", "11.1 mA, plus the backlight if it was left on.",
     "Felix Mueller measured a Core2 in light sleep at 11.1 mA at the battery with the backlight off and "
     "other rails left on, and 3.2 mA with them switched off too "
     "(https://community.m5stack.com/topic/2505/light-deep-sleep-example). M5Unified's lightSleep() switches "
     "nothing off, so the higher figure is used."),
    ("Speaker amplifier", "19.5 mA from the battery whenever the speaker is started, asleep or awake.",
     "The NS4168 draws 13 mA idle at 5 V (NS4168 datasheet), fed by the 5 V boost at an assumed 90%. "
     "M5Unified starts the speaker at the first tone and keeps the amplifier on until Speaker.end()."),
    ("Tone", "1 W into the speaker at full volume, scaled by the square of the volume, while the tone sounds.",
     "The Core2's speaker is a 1 W part. The NS4168 is 80% efficient (datasheet), and the boost an assumed 90%."),
    ("Vibration", "80 mA at 3.0 V, scaled with the motor's voltage.",
     "The Core2's 1027 coin motor is rated 80 mA at 3.0 V (1027RFN01-33d datasheet, from M5Stack). M5Unified "
     "feeds it from the AXP192's LDO3 at 480 + 12 x level mV, held between 1.8 and 3.3 V."),
    ("Skipped time", "Hours the script skips are charged at the board's state when it skipped, a tone only until "
     "it ends.",
     "The scenarios leave the board untouched for two minutes before each skip, so it has settled."),
]

Totals = namedtuple("Totals", "seconds awake asleep backlight_mean amp_on tone buzz mah average_ma hours")


def backlight_ma(level):
    for (l0, i0), (l1, i1) in zip(BACKLIGHT_MA, BACKLIGHT_MA[1:]):
        if level <= l1:
            return i0 + (i1 - i0) * (level - l0) / (l1 - l0)
    return BACKLIGHT_MA[-1][1]


def motor_ma(level):
    if level <= 0:
        return 0.0
    millivolts = min(max(480 + 12 * level, 1800), 3300)
    return MOTOR_MA_AT_3V * millivolts / 3000.0


def tone_ma(loudness):
    watts = SPEAKER_FULL_W * (loudness / 255.0) ** 2
    return watts / (AMP_EFFICIENCY * BOOST_EFFICIENCY * BATTERY_V) * 1000.0


def read_events(path):
    with open(path) as f:
        return list(csv.DictReader(f))


def scenarios_in(rows):
    seen = []
    for r in rows:
        if r["scenario"] not in seen:
            seen.append(r["scenario"])
    return seen


class Board:
    """What draws current right now, and the charge it has drawn so far."""

    def __init__(self):
        self.level = 0
        self.asleep = False
        self.amp = False
        self.vibration = 0
        self.tones = {}
        self.mas = 0.0
        self.seconds = self.asleep_s = self.lit = self.amp_s = self.tone_s = self.buzz_s = 0.0

    def current(self, t_ms):
        ma = (LIGHT_SLEEP_MA if self.asleep else AWAKE_MA) + backlight_ma(self.level) + motor_ma(self.vibration)
        if self.amp:
            ma += AMP_IDLE_MA
        ma += sum(tone_ma(loud) for until, loud in self.tones.values() if until is None or until > t_ms)
        return ma

    def spend(self, t_ms, seconds):
        if seconds <= 0:
            return
        self.mas += self.current(t_ms) * seconds
        self.seconds += seconds
        self.asleep_s += seconds if self.asleep else 0
        self.lit += self.level * seconds
        self.amp_s += seconds if self.amp else 0
        self.buzz_s += seconds if self.vibration > 0 else 0

    def run(self, start_ms, end_ms):
        """Device time from start_ms to end_ms, split where a tone ends."""
        t = start_ms
        ends = sorted(u for u, _ in self.tones.values() if u is not None and start_ms < u < end_ms)
        for edge in ends + [end_ms]:
            sounding = any(u is None or u > t for u, _ in self.tones.values())
            self.spend(t, (edge - t) / 1000.0)
            self.tone_s += (edge - t) / 1000.0 if sounding else 0
            t = edge
        self.tones = {ch: v for ch, v in self.tones.items() if v[0] is None or v[0] > end_ms}

    def skip(self, t_ms, seconds):
        """Device time the script skipped at t_ms, as if it were inserted there.

        The board's clock does not move in a skip, so a tone that outlasts it plays on after."""
        skipped = seconds * 1000
        self.run(t_ms, t_ms + skipped)
        self.tones = {ch: (None if u is None else u - skipped, loud) for ch, (u, loud) in self.tones.items()}


def charge(rows, scenario):
    board = Board()
    last = None
    for r in rows:
        if r["scenario"] != scenario:
            continue
        t = int(r["t_ms"])
        if last is not None:
            board.run(last, t)
        last = t
        kind, args = r["event"], r["args"].split()
        if kind == "boot":
            board.asleep, board.amp, board.vibration, board.tones = False, False, 0, {}
        elif kind == "backlight":
            board.level = int(args[0])
        elif kind == "sleep":
            board.asleep = True
        elif kind == "wake":
            board.asleep = False
        elif kind == "speaker":
            board.amp = args[0] == "1"
            if not board.amp:
                board.tones = {}
        elif kind == "tone":
            duration, channel, loudness = int(args[1]), int(args[2]), int(args[3])
            board.tones[channel] = (None if duration < 0 else t + duration, loudness)
        elif kind == "tone-stop":
            board.tones.pop(int(args[0]), None)
        elif kind == "vibration":
            board.vibration = int(args[0])
        elif kind == "jump" and int(args[0]) > 0:
            board.skip(t, int(args[0]))
    if board.seconds <= 0:
        return None
    average = board.mas / board.seconds
    return Totals(board.seconds, board.seconds - board.asleep_s, board.asleep_s, board.lit / board.seconds,
                  board.amp_s, board.tone_s, board.buzz_s, board.mas / 3600.0, average, BATTERY_MAH / average)


def hms(seconds):
    if seconds < 60:
        return "%.1f s" % seconds
    seconds = int(round(seconds))
    h, rest = divmod(seconds, 3600)
    m, s = divmod(rest, 60)
    if h:
        return "%d h %02d min" % (h, m)
    return "%d min %02d s" % (m, s)


def describe(t):
    if t is None:
        return "no device time recorded."
    return ("%s of device time: %s awake, %s in light sleep; backlight %.0f of 255 on average; speaker "
            "amplifier on %s, tones sounding %s, motor running %s. Average draw %.1f mA, so about %.1f hours "
            "on a full battery.") % (hms(t.seconds), hms(t.awake), hms(t.asleep), t.backlight_mean, hms(t.amp_on),
                                      hms(t.tone), hms(t.buzz), t.average_ma, t.hours)


def assumptions_markdown():
    lines = ["| What | Figure | Source |", "| --- | --- | --- |"]
    lines += ["| %s | %s | %s |" % row for row in ASSUMPTIONS]
    return "\n".join(lines)


def main(argv):
    if not argv or argv[0].startswith("-"):
        print(__doc__.strip())
        return 2
    rows = read_events(argv[0])
    for name in argv[1:] or scenarios_in(rows):
        print("%s: %s" % (name, describe(charge(rows, name))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
