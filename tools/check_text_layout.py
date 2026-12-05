#!/usr/bin/env python3
"""Check that every on-screen string sits inside its panel and is centered.

Press Start 2P caps are 7px tall in an 8px cell. The sketch centers that
cap (play.h inkTopIn / drawCenteredText), not the full 8px line box.
Run from the repo root:

  python3 tools/check_text_layout.py

The preview images, including text-audit.png, come from tools/sim/previews.py.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT_HEADER = ROOT / "climb-buddy" / "generated" / "press_start_2p.h"
# M5GFX draws a glyph at cursor_y + (ascent + yOffset) * size. Ascent is 8.
ASCENT = 8
CAP = 7
CELL = 8
ADV = 8
BTN = 7
PANEL = 10
LIME = 5
PAD = 3

NAMES = ("Dusty", "Kip", "Craggy", "Momo")
PLATES = ("DUSTY", "KIP", "CRAGGY", "MOMO")
KINDS = ("THE GECKO", "THE GOAT", "THE BOULDER", "THE MONKEY")
THEMES = ("dusty", "kip", "craggy", "momo")
ANIMALS = ("gecko", "goat", "boulder", "monkey")

failures = []


def fail(msg):
    failures.append(msg)


def advance(text, scale=1):
    return len(text) * ADV * scale


def ink_top(box_y, box_h, scale=1):
    return box_y + (box_h - CAP * scale) // 2


def load_glyphs():
    text = FONT_HEADER.read_text()
    table = text.split("PressStart2PGlyphs[] = {", 1)[1].split("};", 1)[0]
    pattern = r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}"
    return [tuple(int(part) for part in m.groups()) for m in re.finditer(pattern, table)]


GLYPHS = load_glyphs()


def glyph_box(text, scale=1):
    """Ink rectangle relative to the M5GFX cursor the sketch draws at."""
    x0 = y0 = 10 ** 9
    x1 = y1 = -10 ** 9
    cursor = 0
    for ch in text:
        index = ord(ch) - 0x20
        if index < 0 or index >= len(GLYPHS):
            cursor += ADV * scale
            continue
        _, width, height, advance, xo, yo = GLYPHS[index]
        if width and height:
            x0 = min(x0, cursor + xo * scale)
            y0 = min(y0, (ASCENT + yo) * scale)
            x1 = max(x1, cursor + (xo + width) * scale)
            y1 = max(y1, (ASCENT + yo + height) * scale)
        cursor += advance * scale
    if x1 < x0:
        return (0, 0, 0, 0)
    return (x0, y0, x1, y1)


def inside(ink, box, pad, where):
    x, y, w, h = box
    ix0, iy0, ix1, iy1 = ink
    if ix0 < x + pad or iy0 < y + pad or ix1 > x + w - pad or iy1 > y + h - pad:
        fail("%s ink %s outside %s pad %d" % (where, ink, box, pad))


def centers(ink, box, where):
    x, y, w, h = box
    ix0, iy0, ix1, iy1 = ink
    if abs((ix0 + ix1) - (2 * x + w)) > 2:
        fail("%s horizontal center off: ink %s box %s" % (where, ink, box))
    if abs((iy0 + iy1) - (2 * y + h)) > 2:
        fail("%s vertical center off: ink %s box %s" % (where, ink, box))


def check_centered(where, box, text, scale=1, pad=PAD):
    tw = advance(text, scale)
    cap_h = CAP * scale
    x, y, w, h = box
    top = ink_top(y, h, scale)
    left = x + (w - tw) // 2
    # Advance box is what textWidth centers. Ink is measured too.
    inside((left, top, left + tw, top + cap_h), box, pad, where + " advance")
    centers((left, top, left + tw, top + cap_h), box, where)
    gx0, gy0, gx1, gy1 = glyph_box(text, scale)
    inside((left + gx0, top + gy0, left + gx1, top + gy1), box, pad, where + " glyphs")


def check_left(where, x, row_y, row_h, text, right, scale=1, pad=PAD):
    top = ink_top(row_y, row_h, scale)
    tw = advance(text, scale)
    cap_h = CAP * scale
    if x < pad:
        fail("%s left pad %s" % (where, x))
    if x + tw > right - pad:
        fail("%s overflows right (%d > %d): %r" % (where, x + tw, right - pad, text))
    if top < row_y or top + cap_h > row_y + row_h:
        fail("%s cap misses its row" % where)
    gx0, gy0, gx1, gy1 = glyph_box(text, scale)
    if top + gy1 > row_y + row_h:
        fail("%s measured glyphs leave the row: %r" % (where, text))


def status_for(name):
    # Longest clock the status bar can show: 2-digit day, 2-digit hour.
    when = "SEP 30 12:59 PM"
    bar_x, bar_w = 48, 46
    num_x = bar_x + bar_w + 4
    number = "100"
    name_x = 320 - 4 - advance(name)
    when_x = name_x - 6 - advance(when)
    text_y = ink_top(0, 20, 1)
    return text_y, num_x, number, when_x, when, name_x


TILE_GAP = 4
TILE_TOP = 20 + PANEL + 22
WORK_TILE = (128, 44)
TOOL_TILE = (84, 38)
MIN_TARGET_H = 36


def log_tiles():
    """(x, y, w, h) of the log sheet tiles, as play.h logTileRect."""
    left = 16 + PANEL + TILE_GAP
    tiles = []
    for i in range(4):
        col, row = i % 2, i // 2
        tiles.append((left + col * (WORK_TILE[0] + TILE_GAP), TILE_TOP + row * (WORK_TILE[1] + TILE_GAP)) + WORK_TILE)
    for i in range(3):
        tiles.append((left + i * (TOOL_TILE[0] + TILE_GAP), TILE_TOP + 2 * (WORK_TILE[1] + TILE_GAP)) + TOOL_TILE)
    return tiles


def check_log_sheet(name):
    inner_left = 16 + PANEL
    inner_top = 20 + PANEL
    inner_right = 16 + 288 - PANEL
    inner_bottom = 20 + 180 - PANEL
    tiles = log_tiles()

    # Tiles sit TILE_GAP apart and TILE_GAP inside the border on every side.
    rows = {}
    for x, y, w, h in tiles:
        rows.setdefault(y, []).append((x, w, h))
        if h < MIN_TARGET_H:
            fail("log tile at %d,%d is %dpx tall, under %dpx" % (x, y, h, MIN_TARGET_H))
    for y, row in rows.items():
        row.sort()
        if row[0][0] - inner_left != TILE_GAP or inner_right - (row[-1][0] + row[-1][1]) != TILE_GAP:
            fail("log tile row at %d is not %dpx inside the border" % (y, TILE_GAP))
        gaps = {row[i + 1][0] - (row[i][0] + row[i][1]) for i in range(len(row) - 1)}
        if gaps != {TILE_GAP}:
            fail("log tile row at %d has gaps %s" % (y, sorted(gaps)))
        if len({h for _x, _w, h in row}) != 1:
            fail("log tile row at %d mixes heights" % y)
    tops = sorted(rows)
    for upper, lower in zip(tops, tops[1:]):
        if lower - (upper + rows[upper][0][2]) != TILE_GAP:
            fail("log tile rows at %d and %d are not %dpx apart" % (upper, lower, TILE_GAP))
    last = tops[-1]
    if inner_bottom - (last + rows[last][0][2]) != TILE_GAP:
        fail("log tiles are not %dpx above the border" % TILE_GAP)

    # Activity tiles: the name over its points, the pair centered in the tile.
    # "+10" is the widest the points get.
    works = ("WARM-UP", "TRAINING", "ENDURANCE", "REST")
    for (x, y, w, h), label in zip(tiles[:4], works):
        inner = (x + BTN, y + BTN, w - 2 * BTN, h - 2 * BTN)
        stack = 2 * CAP + 5
        top = y + (h - stack) // 2
        if abs((top - y) - (y + h - (top + stack))) > 1:
            fail("%s %s tile stack is not centered" % (name, label))
        for text, line in ((label, top), ("+10", top + CAP + 5)):
            check_centered("%s tile %s" % (name, text), (inner[0], line, inner[2], CAP), text, pad=0)
            left = inner[0] + (inner[2] - advance(text)) // 2
            gx0, gy0, gx1, gy1 = glyph_box(text)
            inside((left + gx0, line + gy0, left + gx1, line + gy1), inner, PAD, "%s tile %s" % (name, text))
    for (x, y, w, h), label in zip(tiles[4:], ("SESSION", "CLIMBER", "CLOCK")):
        check_centered("%s tile %s" % (name, label), (x + BTN, y + BTN, w - 2 * BTN, h - 2 * BTN), label)

    # "LOG" at 2x on the left, the day's total on the right of the same band.
    band = (inner_left, inner_top, inner_right - inner_left, TILE_TOP - inner_top)
    title_x, title_y = 34, inner_top + 3
    gx0, gy0, gx1, gy1 = glyph_box("LOG", 2)
    title = (title_x + gx0, title_y + gy0, title_x + gx1, title_y + gy1)
    inside(title, band, PAD, "log title")
    # The drop shadow adds 1px under the ink.
    if TILE_TOP - (title[3] + 1) < 3:
        fail("log title is closer than 3px to the tiles (%dpx)" % (TILE_TOP - title[3] - 1))
    total = "TODAY +40/40"
    total_top = ink_top(title_y, 14)
    total_left = inner_right - 8 - advance(total)
    if total_left - title[2] < 8:
        fail("TODAY total is closer than 8px to the log title")
    if abs((2 * total_top + CAP) - (title[1] + title[3])) > 2:
        fail("TODAY total is not centered on the log title")
    gx0, gy0, gx1, gy1 = glyph_box(total)
    inside((total_left + gx0, total_top + gy0, total_left + gx1, total_top + gy1), band, PAD, "TODAY total")


UNDO_CHIP = (252, 24, 64, 36)
UNDO_LINE_W = 36


def check_undo_chip():
    """UNDO over its draining line, both inside the chip's border and centered."""
    x, y, w, h = UNDO_CHIP
    inner = (x + BTN, y + BTN, w - 2 * BTN, h - 2 * BTN)
    label_top = y + BTN + 4
    line_top = label_top + CAP + 4
    check_centered("UNDO chip label", (inner[0], label_top, inner[2], CAP), "UNDO", pad=0)
    left = inner[0] + (inner[2] - advance("UNDO")) // 2
    gx0, gy0, gx1, gy1 = glyph_box("UNDO")
    inside((left + gx0, label_top + gy0, left + gx1, label_top + gy1), inner, PAD, "UNDO chip label")
    # The drop shadow adds 1px under the ink.
    if line_top - (label_top + gy1 + 1) < 3:
        fail("UNDO chip line is closer than 3px to its label")
    line_x = x + (w - UNDO_LINE_W) // 2
    inside((line_x, line_top, line_x + UNDO_LINE_W, line_top + 2), inner, PAD, "UNDO chip line")
    if UNDO_CHIP[0] + UNDO_CHIP[2] > 320 - 4 or UNDO_CHIP[1] < 20 + 4:
        fail("UNDO chip is not 4px inside the scene's top right")


def check_targets():
    """Every touch target, as the sketch hit-tests it, is at least MIN_TARGET_H tall."""
    targets = {
        "UNDO chip": UNDO_CHIP[3],
        "bottom buttons": 240 - 200,
        "clock + and -": 40,
        "clock SAVE and CANCEL": 180 - 2 * PANEL - 3 * 40,
        "cave climbers": 192 + 23 - 100,
        "cave BACK": 40,
        "note BACK and CONFIRM": 24 + 2 * 8,
    }
    for x, y, w, h in log_tiles():
        targets["log tile at %d,%d" % (x, y)] = h
    for what, h in targets.items():
        if h < MIN_TARGET_H:
            fail("%s touch target is %dpx tall, under %dpx" % (what, h, MIN_TARGET_H))


def check_character(name):
    text_y, num_x, number, when_x, when, name_x = status_for(name)
    check_left("status HAPPY", 4, 0, 20, "HAPPY", 48)
    check_left("status number", num_x, 0, 20, number, when_x - 2, pad=0)
    check_left("status clock", when_x, 0, 20, when, name_x - 2, pad=0)
    check_left("status name", name_x, 0, 20, name, 320)
    if text_y != 6:
        fail("status cap top moved: %s" % text_y)
    if when_x <= num_x + advance(number):
        fail("%s status clock overlaps the happiness number" % name)

    # Play buttons. Inner area is inside the 7px border. The middle one reads
    # CLOSE while the log sheet is open.
    labels = ("ATTEMPT", "LOG", "SEND")
    for i, label in enumerate(labels):
        x = 4 + i * 106
        w = 100
        box = (x + BTN, 204 + BTN, w - 2 * BTN, 32 - 2 * BTN)
        check_centered("%s %s" % (name, label), box, label)
        if i == 1:
            check_centered("%s CLOSE" % name, box, "CLOSE")

    check_log_sheet(name)
    inner_right = 16 + 288 - PANEL

    # Summary values share one right edge, 24px inside the inner border.
    value_right = inner_right - 24
    labels = ("Attempts", "Sends", "Warm-ups", "Training", "Endurance", "Rest")
    pitch = 14
    edges = []
    for i, label in enumerate(labels):
        row_y = 50 + i * pitch
        check_left("summary %s" % label, 34, row_y, pitch, label, value_right - 8)
        number = "999"
        left = value_right - advance(number)
        check_left("summary %s value" % label, left, row_y, pitch, number, value_right + 1, pad=0)
        edges.append(left + advance(number))
        if left < 34 + advance(label) + 8:
            fail("summary %s runs into its value" % label)
    today_y = 50 + 6 * pitch
    check_left("summary today", 34, today_y, pitch, "Today", value_right - 8)
    gained = "+40"
    gained_left = value_right - advance(gained)
    check_left("summary gained", gained_left, today_y, pitch, gained, value_right + 1, pad=0)
    edges.append(gained_left + advance(gained))
    if len(set(edges)) != 1 or edges[0] != value_right:
        fail("summary values are not one column at %d: %s" % (value_right, edges))
    date_top = 178 - 20
    check_left("summary date", 34, date_top, 8, "SEP 30 2099  12:59 PM", inner_right, pad=0)
    close = "Tap to close"
    close_left = 26 + (268 - advance(close)) // 2
    # Height 8 so the p descender still counts as inside the line.
    check_centered("summary close", (26, 178, 268, CELL), close, pad=0)
    if close_left < 26 + PAD:
        fail("Tap to close is not inside the panel")
    # Cap bottoms are 7px below the ink top. The footer needs a clear gap.
    if 178 - (date_top + CAP) < 6:
        fail("Tap to close is closer than 6px under the date")
    if 178 + CELL > 190:
        fail("summary footer descender hits the border")

    # Clock. Date on the left, time on the right. Worst values.
    fields = (
        ("HOUR", "12"),
        ("MIN", "59"),
        ("AM/PM", "PM"),
        ("MONTH", "SEP"),
        ("DAY", "30"),
        ("YEAR", "2099"),
    )
    for i, (label, value) in enumerate(fields):
        col = 1 if i < 3 else 0
        row = i % 3
        cx = 16 + 10 + col * (130 + 8)
        cy = 20 + 10 + row * 40
        zone = (cx + 40, cy + 11, 50, CAP)
        check_centered("clock %s" % label, zone, label, pad=0)
        if (50 - advance(label)) // 2 < PAD:
            fail("clock %s is tight between the buttons" % label)
        value_box = (cx + 40, cy + 22, 50, CAP)
        check_centered("clock %s" % value, value_box, value, pad=0)
        if cy + 11 < cy + PAD or cy + 29 > cy + 40 - PAD:
            fail("clock stack is tight in the row")
        for side, mark in ((cx, "-"), (cx + 90, "+")):
            box = (side + BTN, cy + BTN, 40 - 2 * BTN, 40 - 2 * BTN)
            check_centered("clock %s" % mark, box, mark)
    cancel = (26 + BTN, 150 + BTN, 130 - 2 * BTN, 40 - 2 * BTN)
    save = (164 + BTN, 150 + BTN, 130 - 2 * BTN, 40 - 2 * BTN)
    check_centered("clock CANCEL", cancel, "CANCEL")
    check_centered("clock SAVE", save, "SAVE")


def check_select():
    title = (70 + LIME, 6 + LIME, 180 - 2 * LIME, 23 - 2 * LIME)
    check_centered("select title", title, "CHOOSE CLIMBER")
    back = (4 + LIME, 6 + LIME, 60 - 2 * LIME, 23 - 2 * LIME)
    check_centered("cave BACK", back, "BACK")
    if 4 + 60 > 70:
        fail("cave BACK overlaps the title")
    for plate, center in zip(PLATES, (40, 120, 200, 280)):
        x = center - 35
        box = (x + LIME, 192 + LIME, 70 - 2 * LIME, 23 - 2 * LIME)
        check_centered("plate %s" % plate, box, plate)
    inner_x, inner_w = 35, 249
    panel = (35, 33, 249, 175)
    for name, kind in zip(PLATES, KINDS):
        # Names sit in the open panel, centered on its inner width.
        check_centered(name, (inner_x, 126, inner_w, CAP), name, pad=0)
        check_centered(kind, (inner_x, 138, inner_w, CAP), kind, pad=0)
        for text, top in ((name, 126), (kind, 138)):
            left = inner_x + (inner_w - advance(text)) // 2
            inside((left, top, left + advance(text), top + CAP), panel, PAD, text)
    blurbs = {
        "dusty": ("Jams fists in desert", "cracks, naps on sandstone."),
        "kip": ("Granite nerves, cloven", "hooves. Tops Half Dome."),
        "craggy": ("A rock who climbs rocks.", "Falls a lot, bounces back."),
        "momo": ("Swings tufa to tufa,", "hangs upside down to show off."),
    }
    limit = inner_w - 6
    for key, lines in blurbs.items():
        y = 154
        for line in lines:
            if advance(line) > limit:
                fail("%s blurb overflows: %r" % (key, line))
            left = (30 + 259 // 2) - advance(line) // 2
            check_left("blurb %s" % key, left, y, CELL, line, inner_x + inner_w, pad=3)
            y += 11
    for label, x in (("BACK", 44), ("CONFIRM", 172)):
        box = (x + LIME, 181 + LIME, 104 - 2 * LIME, 24 - 2 * LIME)
        check_centered(label, box, label)


def main():
    for name in NAMES:
        check_character(name)
    check_select()
    check_undo_chip()
    check_targets()
    if failures:
        print("text layout: %d problem(s)" % len(failures))
        for item in failures:
            print(" -", item)
        return 1
    print("text layout ok (%d climbers, caps centered, %dpx padding)" % (len(NAMES), PAD))
    return 0


if __name__ == "__main__":
    sys.exit(main())
