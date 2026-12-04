#!/usr/bin/env python3
"""Check that every on-screen string sits inside its panel and is centered.

Press Start 2P caps are 7px tall in an 8px cell. The sketch centers that
cap (play.h inkTopIn / drawCenteredText), not the full 8px line box.
Run from the repo root:

  python3 tools/check_text_layout.py
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import render_preview as rp  # noqa: E402

FONT_PATH = ROOT / "fonts" / "PressStart2P-Regular.ttf"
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


def glyph_box(text, scale=1):
    """Ink rectangle relative to the M5GFX cursor the sketch draws at."""
    return rp.gfx_ink_box(text, scale)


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

    # Play buttons. Inner area is inside the 7px border.
    labels = ("ATTEMPT", "LOG", "SEND")
    for i, label in enumerate(labels):
        x = 4 + i * 106
        w = 100
        box = (x + BTN, 204 + BTN, w - 2 * BTN, 32 - 2 * BTN)
        check_centered("%s %s" % (name, label), box, label)

    # Log list. Left aligned, cap centered in each 17px row.
    inner_right = 16 + 288 - PANEL
    inner_bottom = 20 + 180 - PANEL
    items = (
        "Warm-up +3", "Training +5", "Endurance +5", "Rest +4", "End session",
        "Change climber", "Set clock", "Done",
    )
    # The screen draws the words without the point suffix. The longer form
    # still has to fit, which is the case Cameron called out.
    shown = (
        "Warm-up", "Training", "Endurance", "Rest", "End session",
        "Change climber", "Set clock", "Done",
    )
    title_y = 33
    list_y = 30 + 21
    row_h = 17
    caps = [list_y + i * row_h + (row_h - CAP) // 2 for i in range(len(shown))]
    pitches = [caps[i + 1] - caps[i] for i in range(len(caps) - 1)]
    if len(set(pitches)) != 1:
        fail("log rows are not evenly spaced: %s" % pitches)
    for i, (item, longer) in enumerate(zip(shown, items)):
        check_left("log %s" % item, 34, list_y + i * row_h, row_h, longer, inner_right)
    # Gap is from the bottom of the title ink (the g in "Log") to the top
    # of the first item. The old 2px gap left Warm-up touching the title.
    title_bottom = title_y + glyph_box("Log", 2)[3]
    first_top = caps[0] + glyph_box(shown[0], 1)[1]
    if first_top - title_bottom < 6:
        fail("log title is closer than 6px to %s (%dpx)" % (shown[0], first_top - title_bottom))
    if title_y < 30 + PAD:
        fail("log title collides with the border")
    done_bottom = caps[-1] + glyph_box(shown[-1], 1)[3]
    if inner_bottom - done_bottom < 3:
        fail("Done is closer than 3px to the border (%dpx)" % (inner_bottom - done_bottom))
    if list_y + len(shown) * row_h > inner_bottom:
        fail("log rows run past the panel")
    if 34 + advance("Log", 2) > inner_right - PAD:
        fail("log title is too wide")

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


def refresh_previews():
    out = ROOT / "sprites" / "previews"
    images = []
    select = rp.paint_select(back=True)
    select.save(out / "select.png")
    for theme, name, animal in zip(THEMES, NAMES, ANIMALS):
        base = Image.open(out / ("%s-happy.png" % theme)).convert("RGB")
        rp.paint_log(base, theme).save(out / ("%s-log.png" % theme))
        rp.paint_summary(base, theme).save(out / ("%s-summary.png" % theme))
        rp.paint_clock(base, theme, name).save(out / ("%s-clock.png" % theme))
        info = rp.paint_select(animal)
        info.save(out / ("select-info-%s.png" % theme))
        images.append((name, base, theme))
    # Contact sheet: the shared select screen, then each climber's screens.
    tile_w, tile_h = 160, 120
    pad = 8
    gutter = 56
    cols = ("Play", "Log", "Summary", "Clock", "Note")
    width = pad + gutter + 5 * (tile_w + pad)
    height = 36 + tile_h + 28 + 4 * (tile_h + pad)
    sheet = Image.new("RGB", (width, height), (255, 252, 248))
    pen = ImageDraw.Draw(sheet)
    pen.text((pad, 6), "Text audit", font=rp.FONT_BTN, fill=(40, 32, 28))
    sheet.paste(select.resize((tile_w, tile_h), Image.NEAREST), (pad + gutter, 32))
    pen.text((pad, 32 + tile_h // 2), "Select", font=rp.FONT, fill=(40, 32, 28))
    header_y = 32 + tile_h + 10
    for col, label in enumerate(cols):
        pen.text((pad + gutter + col * (tile_w + pad), header_y), label, font=rp.FONT, fill=(40, 32, 28))
    origin_y = header_y + 16
    for row, (name, base, theme) in enumerate(images):
        tiles = (
            base,
            rp.paint_log(base, theme),
            rp.paint_summary(base, theme),
            rp.paint_clock(base, theme, name),
            rp.paint_select(ANIMALS[row]),
        )
        y = origin_y + row * (tile_h + pad)
        pen.text((pad, y + 8), name, font=rp.FONT, fill=(40, 32, 28))
        for col, image in enumerate(tiles):
            sheet.paste(image.resize((tile_w, tile_h), Image.NEAREST), (pad + gutter + col * (tile_w + pad), y))
    path = out / "text-audit.png"
    sheet.save(path)
    print("wrote", path)


def main():
    for name in NAMES:
        check_character(name)
    check_select()
    if failures:
        print("text layout: %d problem(s)" % len(failures))
        for item in failures:
            print(" -", item)
        return 1
    print("text layout ok (%d climbers, caps centered, %dpx padding)" % (len(NAMES), PAD))
    refresh_previews()
    return 0


if __name__ == "__main__":
    sys.exit(main())
