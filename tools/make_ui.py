#!/usr/bin/env python3
"""Cut rock frames out of each climber's own background.

  python3 tools/make_ui.py

The okay-mood scene is the source. A strip of the wall, the granite, the
boulder, or the tufa is copied into the border, then a bevel, a dark
outline, a few chips, and a couple of cracks are painted on top.

Strips are long enough that a panel edge does not repeat them.
"""

from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
BG = ROOT / "art" / "backgrounds"
OUT_PNG = ROOT / "art" / "ui"
OUT_H = ROOT / "climb-buddy" / "generated" / "ui_art.h"

THEMES = ("dusty", "kip", "craggy", "momo")

# Dark fills. The rock stays on the frame.
FILLS = {
    "dusty": (78, 38, 26),
    "kip": (42, 48, 56),
    "craggy": (38, 50, 44),
    "momo": (70, 54, 42),
}

# Button borders are 7px. Panel borders are 10px.
# Horizontal strips cover the widest button and the panel without tiling.
BTN_T = 7
BTN_H = 300
BTN_V = 32
PANEL_T = 10
PANEL_H = 300
PANEL_V = 170

BACKGROUNDS = {
    "dusty": "gecko_okay.png",
    "kip": "goat_okay.png",
    "craggy": "boulder_okay.png",
    "momo": "monkey_okay.png",
}


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def swap16(word):
    return ((word >> 8) | (word << 8)) & 0xFFFF


def from565(color):
    r = (color >> 11) & 31
    g = (color >> 5) & 63
    b = color & 31
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


def quant(color):
    return from565(rgb565(*color))


def clamp(v):
    return 0 if v < 0 else 255 if v > 255 else int(v)


def shade(color, delta):
    return quant(tuple(clamp(c + delta) for c in color))


def is_dusty(r, g, b):
    # The wall face. Holds are brighter and more saturated than the stone.
    if r < 90 or g < 28 or b > r - 12:
        return False
    if r > 190 and g > 120:
        return False
    if r > 175 and b > 70 and g < 110:
        return False
    return r > g + 12 and g + 25 >= b


def is_kip(r, g, b):
    # Grey granite only. Sky is blue, trees are green, ledges are darker.
    if b > g or b > r + 8:
        return False
    if g > r + 8 and g > 90:
        return False
    if max(r, g, b) - min(r, g, b) > 36:
        return False
    return 90 < max(r, g, b) < 200


def is_craggy(r, g, b):
    # Grey stone and the green moss on it. Not the dark trees or the crash pad.
    if max(r, g, b) < 78:
        return False
    if b > 150 and r > 130 and b >= g:
        return False
    if r > g + 35 and r > 120:
        return False
    return g + 20 >= r and max(r, g, b) < 200


def is_momo(r, g, b):
    if b > 165 and b > r:
        return False
    if g > r + 12:
        return False
    if r < 95 or r > 225:
        return False
    return g >= b - 25


MASKS = {"dusty": is_dusty, "kip": is_kip, "craggy": is_craggy, "momo": is_momo}

# Where the climbing surface actually is, in scene pixels.
# h is the band used for the top and bottom edges.
# v is the block used for the side edges.
BOXES = {
    "dusty": {"h": (0, 74, 320, 136), "v": (8, 72, 240, 142)},
    "kip": {"h": (190, 36, 260, 120), "v": (192, 32, 258, 128)},
    "craggy": {"h": (168, 60, 252, 118), "v": (172, 58, 248, 120)},
    "momo": {"h": (206, 8, 312, 132), "v": (208, 6, 308, 148)},
}


def load(theme):
    return Image.open(BG / BACKGROUNDS[theme]).convert("RGB")


def nearest_rock(im, mask, x, y, radius=10):
    w, h = im.size
    x = max(0, min(w - 1, x))
    y = max(0, min(h - 1, y))
    color = im.getpixel((x, y))
    if mask(*color):
        return quant(color)
    for rad in range(1, radius + 1):
        for dy in range(-rad, rad + 1):
            for dx in range(-rad, rad + 1):
                if max(abs(dx), abs(dy)) != rad:
                    continue
                xx, yy = x + dx, y + dy
                if 0 <= xx < w and 0 <= yy < h:
                    color = im.getpixel((xx, yy))
                    if mask(*color):
                        return quant(color)
    return None


def hstrip(im, mask, box, thick, length, y_shift):
    """Walk the wall in a serpentine so each join stays on the same columns."""
    x0, y0, x1, y1 = box
    width = x1 - x0
    rows = [[None] * length for _ in range(thick)]
    for c in range(length):
        band = c // width
        along = c % width
        sx = x0 + along if band % 2 == 0 else x1 - 1 - along
        for r in range(thick):
            sy = y0 + y_shift + band * thick + r
            if sy >= y1:
                sy = y1 - 1 - ((sy - y1) % max(1, (y1 - y0)))
            rows[r][c] = nearest_rock(im, mask, sx, max(y0, min(y1 - 1, sy)))
    fill_gaps(rows)
    return rows


def vstrip(im, mask, box, thick, length, x_shift):
    x0, y0, x1, y1 = box
    height = y1 - y0
    rows = []
    for r in range(length):
        band = r // height
        along = r % height
        sy = y0 + along if band % 2 == 0 else y1 - 1 - along
        row = []
        for c in range(thick):
            sx = x0 + x_shift + band * thick + c
            if sx >= x1:
                sx = x1 - 1 - ((sx - x1) % max(1, (x1 - x0)))
            row.append(nearest_rock(im, mask, max(x0, min(x1 - 1, sx)), sy))
        rows.append(row)
    fill_gaps(rows)
    return rows


def fill_gaps(rows):
    last = (120, 100, 80)
    for row in rows:
        for i, color in enumerate(row):
            if color is None:
                row[i] = last
            else:
                last = color


def darkest(rows):
    flat = [c for row in rows for c in row]
    return min(flat, key=lambda c: c[0] + c[1] + c[2])


def paint_joints(rows, outer_at_start, outline):
    """Two uneven cuts and one short crack. They do not run on a grid,
    and they stop short of the outline so they read as cracks in the stone."""
    thick = len(rows)
    length = len(rows[0])
    joints = [int(length * 0.28), int(length * 0.71)]
    for n, x in enumerate(joints):
        if not (4 < x < length - 4):
            continue
        jog = 1 if n == 0 else -1
        for y in range(2, thick - 2):
            xx = x + (jog if y > thick // 2 else 0)
            if 1 <= xx < length - 1:
                rows[y][xx] = outline
    crack_x = int(length * 0.49)
    y0 = 3 if thick > 7 else 2
    for i, y in enumerate(range(y0, min(thick - 2, y0 + 4))):
        xx = crack_x + (1 if i >= 2 else 0)
        if 1 <= xx < length - 1:
            rows[y][xx] = outline


def paint_chips(rows, outer_row, outline):
    length = len(rows[0])
    thick = len(rows)
    inward = 1 if outer_row == 0 else -1
    for x in (int(length * f) for f in (0.08, 0.23, 0.57, 0.84)):
        if not (1 < x < length - 2):
            continue
        rows[outer_row][x] = outline
        y = outer_row + inward
        if 0 <= y < thick:
            rows[y][x] = outline
            if x + 1 < length:
                rows[outer_row][x + 1] = outline


def bevel_h(rows, top, outline):
    thick = len(rows)
    length = len(rows[0])
    outer = 0 if top else thick - 1
    inner = thick - 1 if top else 0
    lip = 1 if top else thick - 2
    shade_lip = thick - 2 if top else 1
    for x in range(length):
        rows[outer][x] = outline
        rows[inner][x] = outline
        if thick > 3 and rows[lip][x] != outline:
            rows[lip][x] = shade(rows[lip][x], 46 if top else -18)
        if thick > 5 and 0 <= shade_lip < thick and rows[shade_lip][x] != outline:
            rows[shade_lip][x] = shade(rows[shade_lip][x], -28 if not top else -8)


def bevel_v(rows, left, outline):
    thick = len(rows[0])
    length = len(rows)
    outer = 0 if left else thick - 1
    inner = thick - 1 if left else 0
    lip = 1 if left else thick - 2
    for y in range(length):
        rows[y][outer] = outline
        rows[y][inner] = outline
        if thick > 3 and rows[y][lip] != outline:
            rows[y][lip] = shade(rows[y][lip], 36 if left else -30)


def add_moss(rows, im):
    """Green tufts along the top edge, sampled from Craggy's boulder."""
    moss = []
    w, h = im.size
    for y in range(50, 120, 3):
        for x in range(170, 250, 3):
            r, g, b = im.getpixel((x, y))
            if g > r + 8 and g > 90 and g > b:
                moss.append(quant((r, g, b)))
    if not moss:
        moss = [(64, 120, 48), (96, 150, 60), (40, 90, 36)]
    length = len(rows[0])
    thick = len(rows)
    tufts = (6, 18, 34, 55, 78, 104, 133, 162, 198, 236, 268)
    blob = ((0, 0), (1, 0), (0, 1), (1, 1), (2, 1), (1, 2))
    for n, tx in enumerate(tufts):
        for i, (dx, dy) in enumerate(blob):
            x, y = tx + dx, dy
            if 0 <= x < length and 0 <= y < min(3, thick):
                rows[y][x] = moss[(n + i) % len(moss)]


def add_drips(rows, outline):
    """Dark streaks on the bottom edge, over Momo's tufa."""
    thick = len(rows)
    length = len(rows[0])
    for x in (11, 12, 39, 67, 68, 104, 141, 142, 188, 221, 222, 259):
        if not (0 <= x < length):
            continue
        for dy in range(min(6, thick)):
            y = thick - 1 - dy
            if rows[y][x] == outline and dy == 0:
                continue
            rows[y][x] = shade(rows[y][x], -36 if dy < 3 else -18)


def bake_h(rows, top, outline, theme, im):
    paint_joints(rows, top, outline)
    paint_chips(rows, 0 if top else len(rows) - 1, outline)
    bevel_h(rows, top, outline)
    if theme == "craggy" and top:
        add_moss(rows, im)
    if theme == "momo" and not top:
        add_drips(rows, outline)
    return rows


def bake_v(rows, left, outline):
    # Joints run across the thickness, so transpose the idea onto columns.
    thick = len(rows[0])
    length = len(rows)
    outline_row = [[outline] * length]
    # Reuse horizontal joint positions by walking y.
    joints = [int(length * 0.37), int(length * 0.74)]
    for n, y in enumerate(joints):
        if 4 < y < length - 4:
            jog = 1 if n else 0
            for x in range(2, thick - 2):
                yy = y + (jog if x > thick // 2 else 0)
                if 0 <= yy < length:
                    rows[yy][x] = outline
    paint_chips_v(rows, 0 if left else thick - 1, outline)
    bevel_v(rows, left, outline)
    return rows


def paint_chips_v(rows, outer_col, outline):
    length = len(rows)
    thick = len(rows[0])
    inward = 1 if outer_col == 0 else -1
    for y in (int(length * f) for f in (0.15, 0.48, 0.77)):
        if not (1 < y < length - 2):
            continue
        rows[y][outer_col] = outline
        x = outer_col + inward
        if 0 <= x < thick:
            rows[y][x] = outline


def corner_block(top_rows, side_rows, thick, place, outline):
    """place is TL, TR, BL, or BR. Texture comes from the strip that meets there."""
    block = [[outline for _ in range(thick)] for _ in range(thick)]
    length = len(top_rows[0])
    side_len = len(side_rows)
    for y in range(thick):
        for x in range(thick):
            if place in ("TL", "BL"):
                block[y][x] = top_rows[min(y, len(top_rows) - 1)][min(x, length - 1)]
            else:
                block[y][x] = top_rows[min(y, len(top_rows) - 1)][max(0, length - thick + x)]
    # Wrap the lit and shadowed edges around the corner.
    for i in range(thick):
        if place == "TL":
            block[0][i] = outline
            block[i][0] = outline
            if thick > 2 and block[1][i] != outline:
                block[1][i] = shade(block[1][i], 46)
            if thick > 2 and block[i][1] != outline:
                block[i][1] = shade(block[i][1], 36)
        elif place == "TR":
            block[0][i] = outline
            block[i][thick - 1] = outline
            if thick > 2 and block[1][i] != outline:
                block[1][i] = shade(block[1][i], 40)
            if thick > 2 and block[i][thick - 2] != outline:
                block[i][thick - 2] = shade(block[i][thick - 2], -28)
        elif place == "BL":
            block[thick - 1][i] = outline
            block[i][0] = outline
            if thick > 2 and block[thick - 2][i] != outline:
                block[thick - 2][i] = shade(block[thick - 2][i], -30)
            if thick > 2 and block[i][1] != outline:
                block[i][1] = shade(block[i][1], 24)
        else:
            block[thick - 1][i] = outline
            block[i][thick - 1] = outline
            if thick > 2 and block[thick - 2][i] != outline:
                block[thick - 2][i] = shade(block[thick - 2][i], -34)
            if thick > 2 and block[i][thick - 2] != outline:
                block[i][thick - 2] = shade(block[i][thick - 2], -28)
        # Inner corner pixel stays dark so the fill meets a hard edge.
        if place == "TL":
            block[thick - 1][thick - 1] = outline
        elif place == "TR":
            block[thick - 1][0] = outline
        elif place == "BL":
            block[0][thick - 1] = outline
        else:
            block[0][0] = outline
    return block


def build(theme, thick, hlen, vlen):
    im = load(theme)
    mask = MASKS[theme]
    box = BOXES[theme]
    # Two different bands so the bottom edge is not a copy of the top.
    top = hstrip(im, mask, box["h"], thick, hlen, 0)
    bot = hstrip(im, mask, box["h"], thick, hlen, thick + 4)
    left = vstrip(im, mask, box["v"], thick, vlen, 0)
    right = vstrip(im, mask, box["v"], thick, vlen, thick + 6)
    outline = shade(darkest(top + bot), -24)
    top = bake_h(top, True, outline, theme, im)
    bot = bake_h(bot, False, outline, theme, im)
    left = bake_v(left, True, outline)
    right = bake_v(right, False, outline)
    corners = [
        corner_block(top, left, thick, "TL", outline),
        corner_block(top, right, thick, "TR", outline),
        corner_block(bot, left, thick, "BL", outline),
        corner_block(bot, right, thick, "BR", outline),
    ]
    return {"top": top, "bottom": bot, "left": left, "right": right, "corners": corners, "thick": thick}


def rows_to_image(rows):
    h = len(rows)
    w = len(rows[0])
    image = Image.new("RGB", (w, h))
    image.putdata([rows[y][x] for y in range(h) for x in range(w)])
    return image


def write_rows(lines, name, rows):
    flat = [swap16(rgb565(*rows[y][x])) for y in range(len(rows)) for x in range(len(rows[0]))]
    lines.append("const uint16_t %s[%d] = {" % (name, len(flat)))
    for i in range(0, len(flat), 12):
        chunk = flat[i:i + 12]
        lines.append("  " + ",".join("0x%04X" % w for w in chunk) + ",")
    lines.append("};")
    lines.append("")


def save_strips(theme, kind, part):
    rows_to_image(part["top"]).save(OUT_PNG / ("%s_%s_top.png" % (theme, kind)))
    rows_to_image(part["bottom"]).save(OUT_PNG / ("%s_%s_bottom.png" % (theme, kind)))
    rows_to_image(part["left"]).save(OUT_PNG / ("%s_%s_left.png" % (theme, kind)))
    rows_to_image(part["right"]).save(OUT_PNG / ("%s_%s_right.png" % (theme, kind)))
    thick = part["thick"]
    corners = Image.new("RGB", (thick * 4, thick))
    for i, block in enumerate(part["corners"]):
        tile = rows_to_image(block)
        corners.paste(tile, (i * thick, 0))
    corners.save(OUT_PNG / ("%s_%s_corners.png" % (theme, kind)))


def is_lime(r, g, b):
    # Cave limestone. Skip the bright floor, the god ray, and the dark cracks.
    if r < 120 or r > 220 or g < 80 or b > 150:
        return False
    if g > r + 8 or b > g:
        return False
    return r - b > 28


def build_limestone(thick, hlen, vlen):
    im = Image.open(ROOT / "art" / "select" / "cave_select_bg.png").convert("RGB")
    # Left wall, clear of the lantern and the beam.
    box = (12, 48, 96, 150)
    top = hstrip(im, is_lime, box, thick, hlen, 0)
    bot = hstrip(im, is_lime, box, thick, hlen, thick + 3)
    left = vstrip(im, is_lime, box, thick, vlen, 0)
    right = vstrip(im, is_lime, box, thick, vlen, thick + 4)
    outline = shade(darkest(top + bot), -28)
    top = bake_h(top, True, outline, "limestone", im)
    bot = bake_h(bot, False, outline, "limestone", im)
    left = bake_v(left, True, outline)
    right = bake_v(right, False, outline)
    corners = [
        corner_block(top, left, thick, "TL", outline),
        corner_block(top, right, thick, "TR", outline),
        corner_block(bot, left, thick, "BL", outline),
        corner_block(bot, right, thick, "BR", outline),
    ]
    return {"top": top, "bottom": bot, "left": left, "right": right, "corners": corners, "thick": thick}


def main():
    OUT_PNG.mkdir(parents=True, exist_ok=True)
    lines = [
        "#pragma once",
        "",
        "// Generated by tools/make_ui.py. Edit that script, not this file.",
        "// Strips are cut from each climber's okay background.",
        "// Top and bottom are horizontal (length x thickness).",
        "// Left and right are vertical (thickness x length), stored row by row.",
        "// Corners are TL, TR, BL, BR, each thickness x thickness.",
        "// Strip words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps,",
        "// so pushImage copies them. The _fill colors are plain RGB565 for fillRect.",
        "",
        "const int kBtnSlice = %d;" % BTN_T,
        "const int kBtnHLen = %d;" % BTN_H,
        "const int kBtnVLen = %d;" % BTN_V,
        "const int kPanelSlice = %d;" % PANEL_T,
        "const int kPanelHLen = %d;" % PANEL_H,
        "const int kPanelVLen = %d;" % PANEL_V,
        "",
    ]
    for theme in THEMES:
        r, g, b = FILLS[theme]
        lines.append("const uint16_t %s_fill = 0x%04X;" % (theme, rgb565(r, g, b)))
    lines.append("")

    for theme in THEMES:
        for kind, thick, hlen, vlen in (
            ("btn", BTN_T, BTN_H, BTN_V),
            ("panel", PANEL_T, PANEL_H, PANEL_V),
        ):
            part = build(theme, thick, hlen, vlen)
            save_strips(theme, kind, part)
            write_rows(lines, "%s_%s_top" % (theme, kind), part["top"])
            write_rows(lines, "%s_%s_bottom" % (theme, kind), part["bottom"])
            write_rows(lines, "%s_%s_left" % (theme, kind), part["left"])
            write_rows(lines, "%s_%s_right" % (theme, kind), part["right"])
            corner_rows = []
            for block in part["corners"]:
                corner_rows.extend(block)
            # One image-height stack so the array is row-major blocks in order.
            stacked = corner_rows
            flat_rows = stacked
            write_rows(lines, "%s_%s_corners" % (theme, kind), flat_rows)

    # Select-screen frame, sampled from the cave. Thinner than the play buttons
    # so an 18px name plate still has room for one line of text.
    lime_t, lime_h, lime_v = 5, 300, 220
    lines.append("const int kLimeSlice = %d;" % lime_t)
    lines.append("const int kLimeHLen = %d;" % lime_h)
    lines.append("const int kLimeVLen = %d;" % lime_v)
    lr, lg, lb = (38, 34, 32)
    lines.append("const uint16_t limestone_fill = 0x%04X;" % rgb565(lr, lg, lb))
    lines.append("const uint16_t limestone_confirm = 0x%04X;" % rgb565(32, 48, 34))
    lines.append("")
    part = build_limestone(lime_t, lime_h, lime_v)
    save_strips("limestone", "frame", part)
    write_rows(lines, "limestone_top", part["top"])
    write_rows(lines, "limestone_bottom", part["bottom"])
    write_rows(lines, "limestone_left", part["left"])
    write_rows(lines, "limestone_right", part["right"])
    corner_rows = []
    for block in part["corners"]:
        corner_rows.extend(block)
    write_rows(lines, "limestone_corners", corner_rows)

    OUT_H.write_text("\n".join(lines) + "\n")
    print("wrote", OUT_H.relative_to(ROOT))
    for theme in THEMES:
        for kind in ("btn", "panel"):
            old = OUT_PNG / ("%s_%s.png" % (theme, kind))
            if old.exists():
                old.unlink()


if __name__ == "__main__":
    main()
