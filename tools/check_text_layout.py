#!/usr/bin/env python3
"""Check that every on-screen string sits inside its box and is centered.

The geometry comes from the sketch: this builds tools/sim and reads
`sim --layout`, which prints each box and touch area from the sketch's own
functions and constants, and each label where the sketch's draw code put it.
Only font facts and spacing rules live here.

Press Start 2P caps are 7px tall in an 8px cell. The sketch centers that
cap (play.h inkTopIn / drawCenteredText), not the full 8px line box.
Run from the repo root:

  python3 tools/check_text_layout.py
  python3 tools/check_text_layout.py --defs="-DCLIMB_BUDDY_NO_STATS -DCLIMB_BUDDY_NO_GAME"
"""

import argparse
import json
import os
import re
import subprocess
import sys
from collections import namedtuple
from itertools import combinations
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SIM = ROOT / "tools" / "sim"
FONT_HEADER = ROOT / "climb-buddy" / "generated" / "press_start_2p.h"
# M5GFX draws a glyph at cursor_y + (ascent + yOffset) * size. Ascent is 8.
ASCENT = 8
CAP = 7
CELL = 8
ADV = 8
# drawPx prints every label over a shadow 1px down and right.
SHADOW = 1

PAD = 3
MIN_TARGET_H = 36
STATUS_GAP = 2
MIN_TILE_GAP = 4
TITLE_GAP = 3
TOTAL_GAP = 8
LINE_GAP = 3
CHIP_MARGIN = 4
VALUE_GAP = 8
FOOT_GAP = 6

Text = namedtuple("Text", "text x y scale")

failures = []


def fail(msg):
    failures.append(msg)


def load_layout(defs):
    name = "layout-" + re.sub(r"\W+", "-", defs.replace("-D", "")).strip("-").lower() if defs.strip() else "layout"
    env = dict(os.environ, SIM_NAME=name, SIM_DEFS="-DSIM_LAYOUT " + defs)
    subprocess.run([str(SIM / "build.sh")], check=True, env=env, stdout=subprocess.DEVNULL)
    out = subprocess.run([str(SIM / "build" / name / "sim"), "--layout"], check=True, capture_output=True, text=True)
    return json.loads(out.stdout)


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


def texts(entries):
    return [Text(e["text"], e["x"], e["y"], e["scale"]) for e in entries]


def advance(t):
    return len(t.text) * ADV * t.scale


def cap_box(t):
    return (t.x, t.y, t.x + advance(t), t.y + CAP * t.scale)


def ink(t):
    gx0, gy0, gx1, gy1 = glyph_box(t.text, t.scale)
    return (t.x + gx0, t.y + gy0, t.x + gx1, t.y + gy1)


def inset(box, by):
    x, y, w, h = box
    return (x + by, y + by, w - 2 * by, h - 2 * by)


def in_box(t, box):
    x, y, w, h = box
    cx0, cy0, cx1, cy1 = cap_box(t)
    return 2 * x <= cx0 + cx1 < 2 * (x + w) and 2 * y <= cy0 + cy1 < 2 * (y + h)


def texts_in(items, box):
    return [t for t in items if in_box(t, box)]


def outside(items, boxes):
    return [t for t in items if not any(in_box(t, box) for box in boxes)]


def overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def inside(ink_box, box, pad, where):
    x, y, w, h = box
    ix0, iy0, ix1, iy1 = ink_box
    if ix0 < x + pad or iy0 < y + pad or ix1 > x + w - pad or iy1 > y + h - pad:
        fail("%s ink %s outside %s pad %d" % (where, ink_box, box, pad))


def check_line(where, box, t, pad=PAD):
    x, y, w, h = box
    cap = cap_box(t)
    if abs((cap[0] + cap[2]) - (2 * x + w)) > 2:
        fail("%s %r horizontal center off: cap %s box %s" % (where, t.text, cap, box))
    inside(cap, box, pad, "%s %r advance" % (where, t.text))
    inside(ink(t), box, pad, "%s %r glyphs" % (where, t.text))


def check_stack(where, box, lines, pad=PAD):
    """Lines drawn in one box: each centered across it, together centered down it."""
    if not lines:
        fail("%s shows no label" % where)
        return
    for t in lines:
        check_line(where, box, t, pad)
    x, y, w, h = box
    top = min(t.y for t in lines)
    bottom = max(t.y + CAP * t.scale for t in lines)
    if abs((top + bottom) - (2 * y + h)) > 1:
        fail("%s vertical center off: caps %d..%d box %s" % (where, top, bottom, box))


def check_strays(where, items, boxes):
    for t in outside(items, boxes):
        fail("%s %r at %d,%d is outside every box" % (where, t.text, t.x, t.y))


def check_status(bars):
    for bar in bars:
        box = tuple(bar["rect"])
        x, y, w, h = box
        row = sorted(texts(bar["texts"]), key=lambda t: t.x)
        shown = [t.text for t in row]
        for want in (bar["when"], bar["name"]):
            if want not in shown:
                fail("status for %s does not show %r: %s" % (bar["name"], want, shown))
        if row[0].x < x + PAD:
            fail("status %r left pad %d" % (row[0].text, row[0].x - x))
        if row[-1].x + advance(row[-1]) > x + w - PAD:
            fail("status %r overflows right" % row[-1].text)
        for left, right in zip(row, row[1:]):
            if right.x - (left.x + advance(left)) < STATUS_GAP:
                fail("status for %s: %r runs into %r" % (bar["name"], left.text, right.text))
        tx, _ty, tw, _th = bar["track"]
        before = [t for t in row if t.x < tx]
        after = [t for t in row if t.x >= tx]
        if not before or before[-1].x + advance(before[-1]) > tx - PAD:
            fail("status for %s: the text left of the meter does not end %dpx before it" % (bar["name"], PAD))
        if not after or after[0].x < tx + tw + PAD:
            fail("status for %s: the number does not start %dpx after the meter" % (bar["name"], PAD))
        for t in row:
            if t.y != y + (h - CAP * t.scale) // 2:
                fail("status %r cap top %d is not centered in the bar" % (t.text, t.y))
            inside(ink(t), box, 0, "status %r glyphs" % t.text)


def check_bar(bar, slices):
    boxes = [inset(tuple(r), slices["button"]) for r in bar["buttons"]]
    for key in ("texts", "open_texts"):
        shown = texts(bar[key])
        for box in boxes:
            check_stack("bottom button", box, texts_in(shown, box))
        check_strays("bottom bar", shown, boxes)


def check_tile_spacing(inner, tiles):
    ix, iy, iw, ih = inner
    rows = {}
    for r in tiles:
        rows.setdefault(r[1], []).append(r)
    gaps = []
    for y, row in sorted(rows.items()):
        row.sort()
        if len({r[3] for r in row}) != 1:
            fail("log tile row at %d mixes heights" % y)
        gaps.append(("left of row %d" % y, row[0][0] - ix))
        gaps += [("in row %d" % y, b[0] - (a[0] + a[2])) for a, b in zip(row, row[1:])]
        gaps.append(("right of row %d" % y, ix + iw - (row[-1][0] + row[-1][2])))
    tops = sorted(rows)
    gaps += [("under row %d" % a, b - (a + rows[a][0][3])) for a, b in zip(tops, tops[1:])]
    gaps.append(("under the last row", iy + ih - (tops[-1] + rows[tops[-1]][0][3])))
    sizes = [px for _where, px in gaps]
    common = max(set(sizes), key=sizes.count)
    for where, px in gaps:
        if px != common:
            fail("log tile gap %s is %dpx, the rest are %dpx" % (where, px, common))
    if common < MIN_TILE_GAP:
        fail("log tiles are %dpx apart, under %dpx" % (common, MIN_TILE_GAP))


def check_title_line(where, shown, inner, chip, slices, band_bottom):
    """A sheet's title on the left and its chip on the right, centered on one line. Returns the title."""
    titles = [t for t in shown if t.scale > 1]
    if len(titles) != 1:
        fail("%s shows titles %s, not one" % (where, [t.text for t in titles]))
        return None
    title = titles[0]
    band = (inner[0], inner[1], inner[2], band_bottom - inner[1])
    inside(ink(title), band, PAD, "%s title" % where)
    if band_bottom - (ink(title)[3] + SHADOW) < TITLE_GAP:
        fail("%s title is closer than %dpx to what is under it" % (where, TITLE_GAP))
    x, y, w, h = chip
    if abs((ink(title)[1] + ink(title)[3]) - (2 * y + h)) > 1:
        fail("%s title is not centered on its chip" % where)
    if x + w > inner[0] + inner[2] or y < inner[1] or y + h > band_bottom:
        fail("%s chip %s is not on the title line inside the border" % (where, chip))
    face = inset(chip, slices["button"])
    check_stack("%s chip" % where, face, texts_in(shown, face))
    return title


def check_log(log, panel, slices):
    inner = inset(panel, slices["panel"])
    shown = texts(log["texts"])
    # A build leaves out a feature's tile, with no box.
    tiles = [tile for tile in log["tiles"] if tile["rect"][2] > 0]
    titles = [ink(t) for t in shown if t.scale > 1]
    # A tile on the title's line is the sheet's chip. The rest are the grid.
    chips = [t for t in tiles if titles and t["rect"][1] < titles[0][3] and titles[0][1] < t["rect"][1] + t["rect"][3]]
    grid = [t for t in tiles if t not in chips]
    if len(chips) != 1:
        fail("log title line has chips %s, not one" % [t["label"] for t in chips])
        return
    check_tile_spacing(inner, [tuple(t["rect"]) for t in grid])
    faces = []
    for tile in tiles:
        face = inset(tuple(tile["rect"]), slices["button"])
        lines = texts_in(shown, face)
        if not lines or lines[0].text != tile["label"]:
            fail("log tile %s shows %s" % (tile["label"], [t.text for t in lines]))
        check_stack("log tile " + tile["label"], face, lines)
        faces.append(face)

    tiles_top = min(t["rect"][1] for t in grid)
    chip = tuple(chips[0]["rect"])
    title = check_title_line("log", shown, inner, chip, slices, tiles_top)
    loose = outside(shown, faces)
    totals = [t for t in loose if t.scale == 1]
    if not title or len(loose) != 2 or len(totals) != 1:
        fail("log title line shows %s, not one title and one total" % [t.text for t in loose])
        return
    title = ink(title)
    total = totals[0]
    if total.x - title[2] < TOTAL_GAP:
        fail("TODAY total is closer than %dpx to the log title" % TOTAL_GAP)
    if chip[0] - (total.x + advance(total)) < TOTAL_GAP:
        fail("TODAY total is closer than %dpx to the %s chip" % (TOTAL_GAP, chips[0]["label"]))
    if abs((2 * total.y + CAP) - (title[1] + title[3])) > 2:
        fail("TODAY total is not centered on the log title")
    inside(ink(total), (inner[0], inner[1], inner[2], tiles_top - inner[1]), PAD, "TODAY total")


def check_sheets(sheets, panel, slices):
    inner = inset(panel, slices["panel"])
    for sheet in sheets:
        where = "%s sheet" % sheet["title"]
        shown = texts(sheet["texts"])
        # A sheet with content checks it on its own, under the title line.
        if "content" in sheet:
            shown = outside(shown, [tuple(sheet["content"])])
        back = tuple(sheet["back"])
        title = check_title_line(where, shown, inner, back, slices, inner[1] + inner[3])
        if title and title.text != sheet["title"]:
            fail("%s is titled %r" % (where, title.text))
        if [t.text for t in texts_in(shown, inset(back, slices["button"]))] != ["BACK"]:
            fail("%s chip does not read BACK" % where)
        check_strays(where, [t for t in shown if t is not title], [inset(back, slices["button"])])


def check_game(sheet, panel, slices):
    """The PLAY sheet's game: a field under the title line, the score before BACK while a round runs,
    the hint and the results centered in their boxes, and AGAIN beside BACK once a round ends."""
    game = sheet["game"]
    inner = inset(panel, slices["panel"])
    back = tuple(sheet["back"])
    field = tuple(game["field"])
    fx, fy, fw, fh = field
    gaps = {"left": fx - inner[0], "right": inner[0] + inner[2] - (fx + fw), "bottom": inner[1] + inner[3] - (fy + fh),
            "top": fy - (back[1] + back[3])}
    for side, px in gaps.items():
        if px != MIN_TILE_GAP:
            fail("PLAY field is %dpx from the sheet's %s, not %dpx" % (px, "title line" if side == "top" else side + " border", MIN_TILE_GAP))
    for key in ("bar", "hint", "results"):
        bx, by, bw, bh = game[key]
        if bx < fx or by < fy or bx + bw > fx + fw or by + bh > fy + fh:
            fail("PLAY %s %s is not inside the field %s" % (key, game[key], field))
    back_face = inset(back, slices["button"])

    shown = texts(game["playing_texts"])
    above = [t for t in shown if t.y < fy]
    title = check_title_line("PLAY sheet", above, inner, back, slices, fy - 1)
    scores = [t for t in above if t.scale == 1 and t not in texts_in(above, back_face)]
    if not title or [t.text for t in scores] != ["SCORE 999"]:
        fail("PLAY title line shows %s beside its title and BACK, not the score" % [t.text for t in scores])
    else:
        score = scores[0]
        if score.x - ink(title)[2] < TOTAL_GAP:
            fail("PLAY score is closer than %dpx to the title" % TOTAL_GAP)
        if back[0] - (score.x + advance(score)) != TOTAL_GAP:
            fail("PLAY score ends %dpx before BACK, not %dpx" % (back[0] - (score.x + advance(score)), TOTAL_GAP))
        if abs((2 * score.y + CAP) - (ink(title)[1] + ink(title)[3])) > 2:
            fail("PLAY score is not centered on the title")
    hint_box = tuple(game["hint"])
    hints = texts_in(shown, hint_box)
    if [t.text for t in hints] != ["< TILT TO RUN >"]:
        fail("PLAY hint shows %s" % [t.text for t in hints])
    else:
        check_line("PLAY hint", hint_box, hints[0])
    check_strays("PLAY sheet", [t for t in shown if t is not title], [back_face, hint_box] + [cap_box_rect(t) for t in scores[:1]])

    again = tuple(game["again"])
    again_face = inset(again, slices["button"])
    if again[1] != back[1] or again[3] != back[3] or back[0] - (again[0] + again[2]) != MIN_TILE_GAP:
        fail("AGAIN chip %s is not %dpx before BACK %s on its line" % (again, MIN_TILE_GAP, back))
    results = tuple(game["results"])
    for key, last in (("over_texts", "BEST 999"), ("best_texts", "NEW BEST!")):
        ended = texts(game[key])
        top = [t for t in ended if t.y < fy]
        title = check_title_line("PLAY sheet after a round", top, inner, again, slices, fy - 1)
        if title and again[0] - ink(title)[2] < TOTAL_GAP:
            fail("AGAIN chip is closer than %dpx to the PLAY title" % TOTAL_GAP)
        if [t.text for t in texts_in(top, again_face)] != ["AGAIN"]:
            fail("AGAIN chip shows %s" % [t.text for t in texts_in(top, again_face)])
        lines = sorted(texts_in(ended, results), key=lambda t: t.y)
        if [t.text for t in lines] != ["TIME!", "SCORE 999", last]:
            fail("PLAY results show %s, not TIME!, the score, and %s" % ([t.text for t in lines], last))
        check_stack("PLAY results", results, lines)
        check_strays("PLAY sheet after a round", [t for t in ended if t is not title], [back_face, again_face, results])


def cap_box_rect(t):
    x0, y0, x1, y1 = cap_box(t)
    return (x0, y0, x1 - x0, y1 - y0)


STATS_LABELS = [["DAYS TOGETHER"], ["CLIMBS", "SENDS"], ["STREAK", "BEST"], ["THIS WEEK", "BEST"]]


def edges(box):
    x, y, w, h = box
    return (x, y, x + w, y + h)


def shadowed(t):
    x0, y0, x1, y1 = ink(t)
    return (x0, y0, x1 + SHADOW, y1 + SHADOW)


def check_stats_row(where, row, cell, label_text, shown):
    """A label on the cell's left and its value flush right, both centered down the row."""
    got = sorted(texts_in(shown, cell), key=lambda t: t.x)
    if [t.text for t in got[:1]] != [label_text] or len(got) != 2:
        fail("%s cell %s shows %s, not %s and a value" % (where, cell, [t.text for t in got], label_text))
        return
    label, value = got
    if label.x != cell[0]:
        fail("%s %s is not on its cell's left edge" % (where, label.text))
    if value.x + advance(value) != cell[0] + cell[2]:
        fail("%s %s value %r is not flush with its cell's right edge" % (where, label.text, value.text))
    if value.x - (label.x + advance(label)) < VALUE_GAP:
        fail("%s %s runs into its value %r" % (where, label.text, value.text))
    for t in got:
        if t.y != row[1] + (row[3] - CAP) // 2:
            fail("%s %r is not centered down its row" % (where, t.text))
        inside(shadowed(t), row, 0, "%s %r glyphs" % (where, t.text))


def check_stats_growth(where, stats, stage, shown):
    """The stage's name over the next stage and its days, right of the badge, above the bar."""
    text_box, badge, bar = tuple(stats["text"]), tuple(stats["badge"]), tuple(stats["bar"])
    names = [t for t in shown if t.scale > 1]
    line = sorted((t for t in texts_in(shown, text_box) if t.scale == 1), key=lambda t: t.x)
    if [t.text for t in names] != [stage] or len(line) != 2 or line[0].y != line[1].y:
        fail("%s stage block shows %s over %s" % (where, [t.text for t in names], [t.text for t in line]))
        return
    name, (left, right) = names[0], line
    if name.x != text_box[0] or left.x != text_box[0]:
        fail("%s stage name and next stage do not start at the block's left edge %d" % (where, text_box[0]))
    if right.x + advance(right) != text_box[0] + text_box[2]:
        fail("%s %r is not flush with the block's right edge" % (where, right.text))
    if right.x - (left.x + advance(left)) < VALUE_GAP:
        fail("%s %r runs into %r" % (where, left.text, right.text))
    if left.y - shadowed(name)[3] < LINE_GAP:
        fail("%s next stage is closer than %dpx under the stage name" % (where, LINE_GAP))
    if bar[1] - max(shadowed(left)[3], shadowed(right)[3]) < LINE_GAP:
        fail("%s bar is closer than %dpx under the next stage" % (where, LINE_GAP))
    for t in [name, left, right]:
        inside(shadowed(t), text_box, 0, "%s %r glyphs" % (where, t.text))
    inside(edges(bar), text_box, 0, "%s bar" % where)
    inside(edges(badge), tuple(stats["growth"]), 0, "%s badge" % where)
    if overlap(badge, text_box):
        fail("%s badge overlaps the stage name" % where)


def check_stats(stats, panel, slices):
    """The STATS sheet's content, drawn with each stage's widest values."""
    if not stats:
        return
    inner = inset(panel, slices["panel"])
    content, growth = tuple(stats["content"]), tuple(stats["growth"])
    inside(edges(content), inner, PAD, "STATS content")
    rows = [tuple(r[0]) for r in stats["rows"]]
    cells = [[tuple(c) for c in r[1:] if c[2] > 0] for r in stats["rows"]]
    if len({b[1] - a[1] for a, b in zip(rows, rows[1:])}) != 1 or len({r[3] for r in rows}) != 1:
        fail("STATS rows are not evenly spaced: %s" % rows)
    for row, row_cells in zip(rows, cells):
        inside(edges(row), content, 0, "STATS row")
        for a, b in zip(row_cells, row_cells[1:]):
            if b[0] - (a[0] + a[2]) < VALUE_GAP:
                fail("STATS cells %s and %s are closer than %dpx" % (a, b, VALUE_GAP))
    if growth[2] > 0:
        inside(edges(growth), content, 0, "STATS stage block")
        if rows[0][1] - (growth[1] + growth[3]) < LINE_GAP:
            fail("STATS rows start closer than %dpx under the stage block" % LINE_GAP)
    for sample in stats["samples"]:
        where = "STATS for %s" % sample["stage"]
        shown = texts(sample["texts"])
        boxes = []
        for row, row_cells, labels in zip(rows, cells, STATS_LABELS):
            for cell, label_text in zip(row_cells, labels):
                check_stats_row(where, row, cell, label_text, shown)
                boxes.append(cell)
        if growth[2] > 0:
            check_stats_growth(where, stats, sample["stage"], shown)
            boxes.append(tuple(stats["text"]))
        elif any(t.scale > 1 for t in shown):
            fail("%s shows a stage without growth" % where)
        check_strays(where, shown, boxes)


def check_undo(undo, scene, slices):
    chip = tuple(undo["chip"])
    inner = inset(chip, slices["button"])
    shown = texts(undo["texts"])
    labels = texts_in(shown, inner)
    check_strays("UNDO chip", shown, [inner])
    if len(labels) != 1:
        fail("UNDO chip shows %s" % [t.text for t in shown])
        return
    check_line("UNDO chip label", inner, labels[0])
    lx, ly, lw, lh = undo["line"]
    if ly - (ink(labels[0])[3] + SHADOW) < LINE_GAP:
        fail("UNDO chip line is closer than %dpx to its label" % LINE_GAP)
    inside((lx, ly, lx + lw, ly + lh), inner, PAD, "UNDO chip line")
    sx, sy, sw, sh = scene
    if chip[0] + chip[2] > sx + sw - CHIP_MARGIN or chip[1] < sy + CHIP_MARGIN:
        fail("UNDO chip is not %dpx inside the scene's top right" % CHIP_MARGIN)


def check_energy(energy, scene, undo):
    """The gauge reads like the status bar's meter, clear of the UNDO chip, and REST? sits in its bubble."""
    plate = tuple(energy["plate"])
    tx, ty, tw, th = energy["track"]
    shown = sorted(texts(energy["texts"]), key=lambda t: t.x)
    check_strays("energy gauge", shown, [plate])
    if [t.text for t in shown] != ["ENERGY", "100"]:
        fail("energy gauge shows %s, not ENERGY and the number" % [t.text for t in shown])
        return
    label, number = shown
    for t in shown:
        inside(ink(t), plate, PAD, "energy gauge %r glyphs" % t.text)
        if abs((2 * t.y + CAP * t.scale) - (2 * plate[1] + plate[3])) > 1:
            fail("energy gauge %r cap top %d is not centered in its plate" % (t.text, t.y))
    if tx - (label.x + advance(label)) < PAD:
        fail("energy gauge label does not end %dpx before its meter" % PAD)
    if number.x - (tx + tw) < PAD:
        fail("energy gauge number does not start %dpx after its meter" % PAD)
    inside((tx, ty, tx + tw, ty + th), plate, PAD, "energy gauge meter")
    sx, sy, sw, sh = scene
    if plate[0] < sx + CHIP_MARGIN or plate[1] < sy + CHIP_MARGIN:
        fail("energy gauge is not %dpx inside the scene's top left" % CHIP_MARGIN)
    if overlap(plate, tuple(undo["chip"])):
        fail("energy gauge overlaps the UNDO chip")
    bubble = tuple(energy["bubble"])
    asks = texts(energy["bubble_texts"])
    check_strays("REST? bubble", asks, [bubble])
    if len(asks) != 1:
        fail("REST? bubble shows %s" % [t.text for t in asks])
    else:
        check_line("REST? bubble", bubble, asks[0])


def check_summary(summary, panel, slices):
    inner = inset(panel, slices["panel"])
    shown = texts(summary["texts"])
    foot = tuple(summary["foot"])
    footers = texts_in(shown, foot)
    dates = texts_in(shown, tuple(summary["date"]))
    if len(footers) != 1 or len(dates) != 1:
        fail("summary footer %s and date %s" % ([t.text for t in footers], [t.text for t in dates]))
        return
    footer, date = footers[0], dates[0]
    rows = {}
    for t in shown:
        if t in (footer, date):
            continue
        if t.scale > 1:
            inside(ink(t), inner, PAD, "summary title %r" % t.text)
        else:
            rows.setdefault(t.y, []).append(t)

    tops = sorted(rows)
    pitches = {b - a for a, b in zip(tops, tops[1:])}
    if len(pitches) != 1:
        fail("summary rows are not evenly spaced: tops %s" % tops)
        return
    pitch = pitches.pop()
    lefts, edges = set(), set()
    for top in tops:
        row = sorted(rows[top], key=lambda t: t.x)
        if len(row) != 2:
            fail("summary row at %d shows %s" % (top, [t.text for t in row]))
            continue
        label, value = row
        lefts.add(label.x)
        edges.add(value.x + advance(value))
        if value.x - (label.x + advance(label)) < VALUE_GAP:
            fail("summary %s runs into its value" % label.text)
        row_top = top - (pitch - CAP) // 2
        for t in row:
            _x0, y0, _x1, y1 = ink(t)
            if y0 < row_top or y1 > row_top + pitch:
                fail("summary %r glyphs leave the row" % t.text)
    if len(lefts) != 1 or min(lefts) < inner[0] + PAD:
        fail("summary labels are not one column inside the border: %s" % sorted(lefts))
    if len(edges) != 1 or max(edges) > inner[0] + inner[2] - PAD:
        fail("summary values are not one column inside the border: %s" % sorted(edges))

    inside(ink(date), inner, PAD, "summary date")
    # One 8px line, so a descender still counts as inside it.
    check_stack("summary footer", (foot[0], foot[1], foot[2], CELL), [footer], pad=0)
    if footer.x < foot[0] + PAD:
        fail("%s is not inside the panel" % footer.text)
    if footer.y - (date.y + CAP) < FOOT_GAP:
        fail("%s is closer than %dpx under the date" % (footer.text, FOOT_GAP))
    if footer.y + CELL > inner[1] + inner[3]:
        fail("summary footer descender hits the border")


def check_clock(clock, slices):
    shown = texts(clock["texts"])
    boxes = []
    for field in clock["fields"]:
        minus, plus = tuple(field["minus"]), tuple(field["plus"])
        zone = (minus[0] + minus[2], minus[1], plus[0] - minus[0] - minus[2], minus[3])
        lines = texts_in(shown, zone)
        if len(lines) != 2 or lines[0].text != field["label"]:
            fail("clock %s field shows %s" % (field["label"], [t.text for t in lines]))
        check_stack("clock " + field["label"], zone, lines)
        boxes.append(zone)
        for button in (minus, plus):
            face = inset(button, slices["button"])
            check_stack("clock %s button" % field["label"], face, texts_in(shown, face))
            boxes.append(face)
    for button in clock["buttons"]:
        face = inset(tuple(button), slices["button"])
        check_stack("clock button", face, texts_in(shown, face))
        boxes.append(face)
    check_strays("clock", shown, boxes)


def check_cave(cave, slices):
    shown = texts(cave["texts"])
    controls = [("cave title", tuple(cave["title"]), None), ("cave BACK", tuple(cave["back"]), None)]
    controls += [("plate " + p["label"], tuple(p["rect"]), p["label"]) for p in cave["plates"]]
    faces = []
    for where, rect, label in controls:
        face = inset(rect, slices["lime"])
        lines = texts_in(shown, face)
        if label and [t.text for t in lines] != [label]:
            fail("%s shows %s" % (where, [t.text for t in lines]))
        check_stack(where, face, lines)
        faces.append(face)
    check_strays("cave", shown, faces)
    for (a_name, a, _), (b_name, b, _) in combinations(controls, 2):
        if overlap(a, b):
            fail("%s overlaps %s" % (a_name, b_name))


def check_note(notes, slices):
    for note in notes:
        shown = texts(note["texts"])
        faces = [inset(tuple(r), slices["lime"]) for r in note["buttons"]]
        for face in faces:
            check_stack("note %s button" % note["name"], face, texts_in(shown, face))
        lines = outside(shown, faces)
        want = [note["name"], note["kind"]] + note["blurb"]
        if [t.text for t in lines] != want:
            fail("note for %s shows %s, not %s unwrapped" % (note["name"], [t.text for t in lines], want))
        cx, _cy, cw, _ch = note["climber"]
        inner = inset(tuple(note["panel"]), slices["lime"])
        for t in lines:
            if abs((2 * t.x + advance(t)) - (2 * cx + cw)) > 2:
                fail("note %r is not centered under the climber" % t.text)
            inside(ink(t), inner, PAD, "note %r" % t.text)


def check_touch(areas):
    for area in areas:
        h = area["rect"][3]
        if h < MIN_TARGET_H:
            fail("%s touch target is %dpx tall, under %dpx" % (area["name"], h, MIN_TARGET_H))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--defs", default="", help="extra -D flags for the build, such as -DCLIMB_BUDDY_NO_STATS")
    layout = load_layout(parser.parse_args().defs)
    slices = layout["slices"]
    panel = tuple(layout["panel"])
    check_status(layout["status"])
    check_bar(layout["bar"], slices)
    check_log(layout["log"], panel, slices)
    check_undo(layout["undo"], tuple(layout["scene"]), slices)
    if "energy" in layout:
        check_energy(layout["energy"], tuple(layout["scene"]), layout["undo"])
    check_summary(layout["summary"], panel, slices)
    check_clock(layout["clock"], slices)
    check_cave(layout["cave"], slices)
    check_note(layout["note"], slices)
    check_sheets(layout["sheets"], panel, slices)
    for sheet in layout["sheets"]:
        if "game" in sheet:
            check_game(sheet, panel, slices)
    check_stats(layout.get("stats"), panel, slices)
    check_touch(layout["touch"])
    if failures:
        print("text layout: %d problem(s)" % len(failures))
        for item in failures:
            print(" -", item)
        return 1
    print("text layout ok (%d climbers, caps centered, %dpx padding)" % (len(layout["status"]), PAD))
    return 0


if __name__ == "__main__":
    sys.exit(main())
