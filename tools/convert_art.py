#!/usr/bin/env python3
"""Turn art PNGs into the RGB565 arrays the Core2 sketch stores in flash.

Source pictures (edit these, then rerun this script):

  art/sprites/<animal>_<pose>.png       80x80, transparent
  art/sprites/<animal>_<pose>_1.png     optional extra frames, then _2, _3, ...
  art/backgrounds/<animal>_<mood>.png   320x180, no transparency
  art/gear/<animal>_<stage>.png         gear per life stage, and anchors.json,
                                        which tools/make_gear.py draws

Animals: gecko, goat, boulder, monkey.
Poses: happy, happy_hop, okay, okay_alt, sad, sad_alt, send_climb, send_cheer.
Moods: happy, okay, sad.

Each place's night and the frame each climber sleeps in are made from the
same pictures, into generated/night_art.h. See NIGHT_SKY and NIGHT_SLEEP.

Words are written byte-swapped, the order a 16-bit M5Canvas keeps its
pixels, so the sketch's pushImage copies them without converting.
Transparent sprite pixels are stored as magenta (0xF81F, written 0x1FF8).
The sketch skips that color. Extra frames are picked up automatically.
A new pose also needs its facing in FACING. You do not edit the generated
headers by hand.

  python3 tools/convert_art.py
"""

import sys
from collections import namedtuple
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    sys.exit("This script needs Pillow. Install it with: pip install pillow")

ROOT = Path(__file__).resolve().parents[1]
SPRITE_DIR = ROOT / "art" / "sprites"
BG_DIR = ROOT / "art" / "backgrounds"
OUT_DIR = ROOT / "climb-buddy" / "generated"

ANIMALS = ("gecko", "goat", "boulder", "monkey")
PREFIX = {"gecko": "dusty", "goat": "kip", "boulder": "craggy", "monkey": "momo"}
# Every pose PNG for that animal. Extra frames are <pose>_1.png, <pose>_2.png, ...
POSES = {
    "gecko": (
        "happy", "happy_hop", "okay", "okay_alt", "sad", "sad_alt", "send_climb", "send_cheer",
        "cling", "cling_reach_r", "cling_reach_l", "cling_jam", "cling_sad", "cling_slip",
        "cling_topout", "cling_wave",
    ),
    "goat": (
        "happy", "happy_hop", "okay", "okay_alt", "sad", "sad_alt", "send_climb", "send_cheer",
        "crouch", "leap", "scramble", "scramble_alt", "land", "slip", "cheer2", "dazed",
    ),
    "boulder": (
        "happy", "happy_hop", "okay", "okay_alt", "sad", "sad_alt", "send_climb", "send_cheer",
    ),
    "monkey": (
        "happy", "happy_hop", "okay", "okay_alt", "sad", "sad_alt", "send_climb", "send_cheer",
        "hang", "hang_reach_r", "hang_reach_l", "hang_strain", "hang_sad", "hang_one",
        "hang_happy", "hang_topout",
    ),
}
# Which way each pose's drawing faces. Extra frames face the way their pose
# does. An accessory reads it with the frame's head anchor.
FACING = {
    "gecko": {
        "happy": "right", "happy_hop": "right", "okay": "right", "okay_alt": "right", "sad": "right",
        "sad_alt": "right", "send_climb": "right", "send_cheer": "front", "cling": "front",
        "cling_reach_r": "left", "cling_reach_l": "left", "cling_jam": "left", "cling_sad": "front",
        "cling_slip": "front", "cling_topout": "right", "cling_wave": "front",
    },
    "goat": {
        "happy": "right", "happy_hop": "right", "okay": "right", "okay_alt": "right", "sad": "right",
        "sad_alt": "right", "send_climb": "right", "send_cheer": "front", "crouch": "front", "leap": "right",
        "scramble": "right", "scramble_alt": "right", "land": "right", "slip": "front", "cheer2": "front",
        "dazed": "right",
    },
    "boulder": {pose: "front" for pose in POSES["boulder"]},
    "monkey": {
        "happy": "right", "happy_hop": "right", "okay": "right", "okay_alt": "right", "sad": "right",
        "sad_alt": "right", "send_climb": "right", "send_cheer": "front", "hang": "front",
        "hang_reach_r": "front", "hang_reach_l": "front", "hang_strain": "front", "hang_sad": "front",
        "hang_one": "front", "hang_happy": "front", "hang_topout": "front",
    },
}
# The head anchor ignores parts of the silhouette narrower than
# 2 * HEAD_OPENING + 1 pixels, so a raised arm, a tail, or a horn is not
# taken for the top of the head.
HEAD_OPENING = 4
MOODS = ("sad", "okay", "happy")
SPRITE_W = 80
SPRITE_H = 80
BG_W = 320
BG_H = 180
# Magenta in RGB565. Not used by the painted art, so it can mean "empty".
CLEAR = 0xF81F

OpaqueBox = namedtuple("OpaqueBox", "top bottom left right")
Sprite = namedtuple("Sprite", "pixels opaque head")


def image_pixels(image):
    flattened = getattr(image, "get_flattened_data", None)
    return list(flattened() if flattened else image.getdata())


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def swap16(word):
    return ((word >> 8) | (word << 8)) & 0xFFFF


def sprite_frames(animal, pose):
    paths = []
    base = SPRITE_DIR / ("%s_%s.png" % (animal, pose))
    if not base.is_file():
        sys.exit("Missing %s" % base)
    paths.append(base)
    n = 1
    while True:
        extra = SPRITE_DIR / ("%s_%s_%d.png" % (animal, pose, n))
        if not extra.is_file():
            break
        paths.append(extra)
        n += 1
    return paths


def spread(mask, keep):
    """Erode (keep=all) or dilate (keep=any) a row-major mask by a square of
    2 * HEAD_OPENING + 1 pixels, one axis at a time."""
    r = HEAD_OPENING

    def along(get, n, length):
        return [keep(0 <= j < length and get(j) for j in range(i - r, i + r + 1)) for i in range(n)]

    rows = [along(lambda j: row[j], SPRITE_W, SPRITE_W) for row in mask]
    cols = [along(lambda j: rows[j][x], SPRITE_H, SPRITE_H) for x in range(SPRITE_W)]
    return [[cols[x][y] for x in range(SPRITE_W)] for y in range(SPRITE_H)]


def largest_part(mask):
    seen = set()
    best = []
    for y in range(SPRITE_H):
        for x in range(SPRITE_W):
            if not mask[y][x] or (x, y) in seen:
                continue
            seen.add((x, y))
            part = []
            stack = [(x, y)]
            while stack:
                cx, cy = stack.pop()
                part.append((cx, cy))
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                    if 0 <= nx < SPRITE_W and 0 <= ny < SPRITE_H and mask[ny][nx] and (nx, ny) not in seen:
                        seen.add((nx, ny))
                        stack.append((nx, ny))
            if len(part) > len(best):
                best = part
    return best


def head_anchor(mask, opaque):
    """The top centre of the silhouette's main body, once the parts too
    narrow for the head are opened away."""
    body = largest_part(spread(spread(mask, all), any))
    if not body:
        return (opaque.left + opaque.right) // 2, opaque.top
    top = min(y for _, y in body)
    xs = [x for x, y in body if y == top]
    return (min(xs) + max(xs)) // 2, top


def load_sprite(path):
    image = Image.open(path).convert("RGBA")
    if image.size != (SPRITE_W, SPRITE_H):
        sys.exit("%s is %s, expected 80x80" % (path, image.size))
    pixels = []
    rows = []
    cols = []
    mask = [[False] * SPRITE_W for _ in range(SPRITE_H)]
    raw = image_pixels(image)
    for i, (r, g, b, a) in enumerate(raw):
        if a < 16:
            pixels.append(CLEAR)
            continue
        color = rgb565(r, g, b)
        if color == CLEAR:
            color = 0xF83F
        pixels.append(color)
        rows.append(i // SPRITE_W)
        cols.append(i % SPRITE_W)
        mask[i // SPRITE_W][i % SPRITE_W] = True
    if not rows:
        opaque = OpaqueBox(0, SPRITE_H - 1, 0, SPRITE_W - 1)
    else:
        opaque = OpaqueBox(min(rows), max(rows), min(cols), max(cols))
    return Sprite(pixels, opaque, head_anchor(mask, opaque))


def load_background(path):
    image = Image.open(path).convert("RGB")
    if image.size != (BG_W, BG_H):
        sys.exit("%s is %s, expected 320x180" % (path, image.size))
    return [rgb565(r, g, b) for r, g, b in image_pixels(image)]


def write_words(out, words, per_line=16):
    for i in range(0, len(words), per_line):
        chunk = words[i:i + per_line]
        out.write("  " + ",".join("0x%04X" % swap16(w) for w in chunk) + ",\n")


def convert_animal(animal):
    prefix = PREFIX[animal]
    path = OUT_DIR / ("%s_art.h" % prefix)
    with path.open("w") as out:
        out.write("#pragma once\n\n")
        out.write("// Generated by tools/convert_art.py from art/sprites and art/backgrounds.\n")
        out.write("// Do not edit this file. Change the PNGs and run the script again.\n")
        out.write("// Words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps.\n")
        out.write("// 0x1FF8 (magenta, swapped) means a transparent sprite pixel.\n")
        out.write("// Each frame lists its opaque box, its head anchor, and which way it faces.\n")
        out.write("// Included after anim.h, which defines ArtFrame.\n\n")

        for mood in MOODS:
            words = load_background(BG_DIR / ("%s_%s.png" % (animal, mood)))
            out.write("const uint16_t %s_bg_%s[%d] = {\n" % (prefix, mood, BG_W * BG_H))
            write_words(out, words)
            out.write("};\n\n")

        for pose in POSES[animal]:
            frames = sprite_frames(animal, pose)
            facing = "Facing::" + FACING[animal][pose].capitalize()
            names = []
            for index, src in enumerate(frames):
                sprite = load_sprite(src)
                name = "%s_px_%s_%d" % (prefix, pose, index)
                names.append((name, sprite.opaque, sprite.head))
                out.write("const uint16_t %s[%d] = {\n" % (name, SPRITE_W * SPRITE_H))
                write_words(out, sprite.pixels)
                out.write("};\n\n")
            out.write("const ArtFrame %s_fr_%s[] = {\n" % (prefix, pose))
            for name, opaque, head in names:
                out.write("  { %s, %d, %d, %d, %d, %d, %d, %s },\n" % ((name,) + opaque + head + (facing,)))
            out.write("};\n")
            out.write("const uint8_t %s_n_%s = %d;\n\n" % (prefix, pose, len(names)))
    print("wrote %s (%d bytes)" % (path.relative_to(ROOT), path.stat().st_size))


def convert_select():
    """Cave background, full-size Kip, and the blurb lines for the select screen."""
    import json
    select = ROOT / "art" / "select"
    bg_path = select / "cave_select_bg.png"
    image = Image.open(bg_path).convert("RGB")
    if image.size != (320, 240):
        sys.exit("%s is %s, expected 320x240" % (bg_path, image.size))
    background = [rgb565(r, g, b) for r, g, b in image_pixels(image)]
    happy = load_sprite(select / "kip_happy.png")
    hop = load_sprite(select / "kip_happy_hop.png")
    blurbs = json.loads((select / "blurbs.json").read_text())
    order = ("dusty", "kip", "craggy", "momo")
    path = OUT_DIR / "select_art.h"
    with path.open("w") as out:
        out.write("#pragma once\n\n")
        out.write("// Generated by tools/convert_art.py from art/select.\n")
        out.write("// Do not edit this file. Change the PNGs or blurbs.json and run the script again.\n")
        out.write("// The cave is 320x240. Kip's two frames are 80x80 and are only for this screen.\n")
        out.write("// They list their opaque box, head anchor, and facing like the climbers' frames.\n")
        out.write("// Words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps.\n")
        out.write("// Included after anim.h, which defines ArtFrame.\n\n")
        out.write("const uint16_t cave_select_bg[%d] = {\n" % len(background))
        write_words(out, background)
        out.write("};\n\n")
        frames = (("select_kip_happy", happy, "happy"), ("select_kip_hop", hop, "happy_hop"))
        for name, sprite, _pose in frames:
            out.write("const uint16_t %s[%d] = {\n" % (name, len(sprite.pixels)))
            write_words(out, sprite.pixels)
            out.write("};\n\n")
        out.write("const ArtFrame select_kip_fr[] = {\n")
        for name, sprite, pose in frames:
            facing = "Facing::" + FACING["goat"][pose].capitalize()
            out.write("  { %s, %d, %d, %d, %d, %d, %d, %s },\n" % ((name,) + sprite.opaque + sprite.head + (facing,)))
        out.write("};\n\n")
        out.write("const char *kSelectBlurbs[4][2] = {\n")
        for key in order:
            lines = blurbs[key]
            if len(lines) != 2:
                sys.exit("%s needs 2 blurb lines" % key)
            escaped = [line.replace("\\", "\\\\").replace('"', '\\"') for line in lines]
            out.write('  { "%s", "%s" },\n' % (escaped[0], escaped[1]))
        out.write("};\n")
    print("wrote %s (%d bytes)" % (path.relative_to(ROOT), path.stat().st_size))


def convert_gear():
    """Each climber's gear for each life stage that has some, with the pixel
    that sits on the head anchor."""
    import json
    gear = ROOT / "art" / "gear"
    anchors = json.loads((gear / "anchors.json").read_text())
    stages = 4
    path = OUT_DIR / "gear_art.h"
    table = []
    with path.open("w") as out:
        out.write("#pragma once\n\n")
        out.write("// Generated by tools/convert_art.py from art/gear, which tools/make_gear.py draws.\n")
        out.write("// Do not edit this file. Change make_gear.py, run it, then run this script again.\n")
        out.write("// Words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps.\n")
        out.write("// 0x1FF8 (magenta, swapped) means a transparent pixel.\n\n")
        out.write("struct GearArt {\n  const uint16_t *pixels;\n  uint8_t w;\n  uint8_t h;\n")
        out.write("  // The picture's own pixel that sits on the frame's head anchor.\n")
        out.write("  uint8_t anchorX;\n  uint8_t anchorY;\n};\n\n")
        for animal in ANIMALS:
            row = []
            for stage in range(1, stages + 1):
                key = "%s_%d" % (animal, stage)
                image = Image.open(gear / (key + ".png")).convert("RGBA")
                if image.width > SPRITE_W:
                    sys.exit("%s is %d wide, more than a sprite's %d" % (key, image.width, SPRITE_W))
                words = []
                for r, g, b, a in image_pixels(image):
                    color = rgb565(r, g, b)
                    words.append(CLEAR if a < 16 else 0xF83F if color == CLEAR else color)
                name = "%s_gear_%d" % (PREFIX[animal], stage)
                out.write("const uint16_t %s[%d] = {\n" % (name, len(words)))
                write_words(out, words)
                out.write("};\n\n")
                x, y = anchors[key]
                row.append("{ %s, %d, %d, %d, %d }" % (name, image.width, image.height, x, y))
            table.append(row)
        out.write("// A row per climber in the sketch's order, and a column per stage from the first with gear.\n")
        out.write("const GearArt kGearArt[%d][%d] = {\n" % (len(ANIMALS), stages))
        for row in table:
            out.write("  { %s },\n" % ", ".join(row))
        out.write("};\n")
    print("wrote %s (%d bytes)" % (path.relative_to(ROOT), path.stat().st_size))


# Night: each climber's place after dark, graded from its okay background, and
# the frame it sleeps in. The sky keeps the day's bands, recolored by
# brightness, so the dither and the glow around the sun survive. The sun
# becomes the moon, and stars come out where the sky is open.
NIGHT_MOOD = "okay"
# Runs of clear sky (x, top row, bottom row). Every color on them is a sky band.
NIGHT_SKY = {
    "gecko": ((5, 0, 58), (150, 0, 65)),
    "goat": ((81, 0, 101),),
    "boulder": (),
    "monkey": ((13, 0, 50),),
}
# From the darkest band to the lightest.
NIGHT_BANDS = ((10, 12, 34), (16, 20, 50), (24, 30, 66), (34, 42, 84), (46, 54, 100), (60, 66, 116))
# The painted sun: its centre, how far its glow reaches, the moon's radius, and
# whether rock cuts into the glow. Where it does, only colors found nowhere
# else in the picture belong to the sun.
Sun = namedtuple("Sun", "x y glow moon behind_rock")
NIGHT_SUN = {
    "gecko": Sun(202, 62, 23, 9, True),
    "goat": Sun(56, 30, 16, 8, False),
    "monkey": Sun(31.5, 24, 17, 7, False),
}
# The ordered dither the day skies were painted with, centred on zero.
BAYER = tuple(tuple(v / 16 - 0.5 for v in row) for row in ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5)))
NIGHT_STARS = {"gecko": 40, "goat": 34, "boulder": 0, "monkey": 16}
# The forest has no sky, so it gets fireflies, kept off the climber's spot.
NIGHT_FIREFLIES = {"boulder": 9}
NIGHT_KEEP_CLEAR = {"boulder": (40, 70, 135, 170)}
# Each climber sleeps in a day pose with its eyes shut. Each eye box (left, top,
# right, bottom) is filled with the color at `skin`, then a lid (left, top,
# width) is drawn in the color at `ink`, the eye's own outline.
Sleep = namedtuple("Sleep", "pose skin ink eyes lids")
NIGHT_SLEEP = {
    "gecko": Sleep("okay_alt", None, None, (), ()),
    "goat": Sleep("sad_alt", (46, 72), None, ((43, 71, 44, 72), (48, 71, 49, 71)), ()),
    "boulder": Sleep("okay", (44, 46), (36, 47), ((33, 42, 39, 50), (49, 42, 54, 50)), ((33, 45, 7), (49, 45, 6))),
    "monkey": Sleep("okay_alt", (48, 44), (42, 45), ((39, 40, 45, 48), (52, 41, 58, 47)), ((39, 44, 7), (52, 44, 7))),
}


def luma(color):
    r, g, b = color
    return 0.299 * r + 0.587 * g + 0.114 * b


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def night_land(color):
    """Darker, with less than half the color, and the light pushed to blue."""
    lum = luma(color)

    def channel(c, gain, lift):
        return max(0, min(255, int(round((lum + (c - lum) * 0.42) * 0.46 * gain + lift))))

    return channel(color[0], 0.66, 3), channel(color[1], 0.82, 6), channel(color[2], 1.22, 22)


def night_band(rank, bands):
    t = rank / max(1, bands - 1) * (len(NIGHT_BANDS) - 1)
    i = min(int(t), len(NIGHT_BANDS) - 2)
    return mix(NIGHT_BANDS[i], NIGHT_BANDS[i + 1], t - i)


class Scatter:
    """The same positions on every run, so the generated file does not churn."""

    def __init__(self, seed):
        self.state = seed

    def below(self, n):
        self.state = (self.state * 1103515245 + 12345) & 0x7FFFFFFF
        return (self.state >> 8) % n


def draw_moon(out, sky, sun):
    lit = (246, 246, 230)
    face = (226, 228, 208)
    shade = (194, 200, 190)
    r = sun.moon
    craters = ((round(r * 0.3), round(-r * 0.25)), (round(-r * 0.35), round(r * 0.3)), (round(r * 0.2), round(r * 0.55)))
    for y in range(int(sun.y - r - 4), int(sun.y + r + 5)):
        for x in range(int(sun.x - r - 4), int(sun.x + r + 5)):
            i = y * BG_W + x
            if not (0 <= x < BG_W and 0 <= y < BG_H and sky[i]):
                continue
            dx, dy = x - sun.x, y - sun.y
            d = (dx * dx + dy * dy) ** 0.5
            if d <= r + 0.3:
                toward = (dx + dy) / r
                color = lit if toward < -0.9 else shade if toward > 0.75 else face
                for cx, cy in craters:
                    if abs(dx - cx) + abs(dy - cy) <= 1:
                        color = shade
                out[i] = color
            elif d <= r + 2.3:
                out[i] = mix(out[i], (120, 128, 170), 0.35)
            elif d <= r + 4.3 and (x + y) % 2 == 0:
                out[i] = mix(out[i], (120, 128, 170), 0.25)


def open_sky(sky, x, y, reach):
    for ny in range(y - reach, y + reach + 1):
        for nx in range(x - reach, x + reach + 1):
            if not (0 <= nx < BG_W and 0 <= ny < BG_H and sky[ny * BG_W + nx]):
                return False
    return True


def scatter_stars(out, sky, count, sun, seed):
    pick = Scatter(seed)
    placed = []
    tries = 0
    while len(placed) < count and tries < 20000:
        tries += 1
        x, y = pick.below(BG_W), pick.below(BG_H)
        if not open_sky(sky, x, y, 2):
            continue
        if sun and (x - sun.x) ** 2 + (y - sun.y) ** 2 < (sun.moon + 7) ** 2:
            continue
        if any(abs(x - px) < 4 and abs(y - py) < 4 for px, py in placed):
            continue
        placed.append((x, y))
        kind = pick.below(10)
        if kind < 6:
            out[y * BG_W + x] = (112, 122, 182)
        elif kind < 9:
            out[y * BG_W + x] = (214, 220, 250)
        else:
            out[y * BG_W + x] = (244, 246, 255)
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                out[(y + dy) * BG_W + x + dx] = (120, 130, 190)
    if len(placed) < count:
        sys.exit("only room for %d of %d stars" % (len(placed), count))


def leafy(color):
    r, g, b = color
    return g > r + 12 and g > b + 12 and 40 < luma(color) < 150


def scatter_fireflies(out, day, count, keep_clear, seed):
    pick = Scatter(seed)
    placed = []
    tries = 0
    while len(placed) < count and tries < 20000:
        tries += 1
        x, y = 2 + pick.below(BG_W - 4), 30 + pick.below(120)
        left, top, right, bottom = keep_clear
        if left <= x <= right and top <= y <= bottom:
            continue
        if not all(leafy(day[(y + dy) * BG_W + x + dx]) for dx in (-2, 0, 2) for dy in (-2, 0, 2)):
            continue
        if any(abs(x - px) < 22 and abs(y - py) < 22 for px, py in placed):
            continue
        placed.append((x, y))
        out[y * BG_W + x] = (250, 244, 150)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            out[(y + dy) * BG_W + x + dx] = mix(out[(y + dy) * BG_W + x + dx], (190, 200, 96), 0.7)
        for dx, dy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
            out[(y + dy) * BG_W + x + dx] = mix(out[(y + dy) * BG_W + x + dx], (150, 160, 80), 0.35)
    if len(placed) < count:
        sys.exit("only room for %d of %d fireflies" % (len(placed), count))


def night_background(animal, seed):
    path = BG_DIR / ("%s_%s.png" % (animal, NIGHT_MOOD))
    image = Image.open(path).convert("RGB")
    if image.size != (BG_W, BG_H):
        sys.exit("%s is %s, expected 320x180" % (path, image.size))
    day = image_pixels(image)
    bands = []
    for x, top, bottom in NIGHT_SKY[animal]:
        for y in range(top, bottom + 1):
            if day[y * BG_W + x] not in bands:
                bands.append(day[y * BG_W + x])
    bands.sort(key=luma)
    band_night = {color: night_band(rank, len(bands)) for rank, color in enumerate(bands)}
    sky = [color in band_night for color in day]
    out = [band_night.get(color) or night_land(color) for color in day]
    sun = NIGHT_SUN.get(animal)
    if sun:
        def in_glow(i):
            return (i % BG_W - sun.x) ** 2 + (i // BG_W - sun.y) ** 2 <= sun.glow ** 2

        elsewhere = set(color for i, color in enumerate(day) if not in_glow(i))
        around = [out[i] for i, color in enumerate(day) if sky[i] and sun.glow ** 2 < (i % BG_W - sun.x) ** 2 + (i // BG_W - sun.y) ** 2 <= (sun.glow + 3) ** 2]
        dusk = max(set(around), key=around.count)
        for i, color in enumerate(day):
            if in_glow(i) and not sky[i] and not (sun.behind_rock and color in elsewhere):
                sky[i] = True
                x, y = i % BG_W, i // BG_W
                near = (sun.glow - ((x - sun.x) ** 2 + (y - sun.y) ** 2) ** 0.5) / (sun.glow - sun.moon)
                step = max(0, min(2, round(2 * near + BAYER[y % 4][x % 4])))
                out[i] = (dusk, mix(dusk, NIGHT_BANDS[-1], 0.5), NIGHT_BANDS[-1])[step]
        draw_moon(out, sky, sun)
    if NIGHT_STARS[animal]:
        scatter_stars(out, sky, NIGHT_STARS[animal], sun, seed)
    if animal in NIGHT_FIREFLIES:
        scatter_fireflies(out, day, NIGHT_FIREFLIES[animal], NIGHT_KEEP_CLEAR[animal], seed)
    return [rgb565(*color) for color in out]


def closed_eye(left, top, width):
    """A thick U, the way Dusty's own shut eyes are drawn."""
    right = left + width - 1
    lid = [(left, top), (right, top), (left, top + 1), (left + 1, top + 1), (right - 1, top + 1), (right, top + 1)]
    lid += [(x, top + 2) for x in range(left + 1, right)]
    lid += [(x, top + 3) for x in range(left + 2, right - 1)]
    return lid


def sleeping_sprite(animal):
    recipe = NIGHT_SLEEP[animal]
    sprite = load_sprite(SPRITE_DIR / ("%s_%s.png" % (animal, recipe.pose)))
    pixels = list(sprite.pixels)
    if recipe.eyes:
        skin = pixels[recipe.skin[1] * SPRITE_W + recipe.skin[0]]
        for left, top, right, bottom in recipe.eyes:
            for y in range(top, bottom + 1):
                for x in range(left, right + 1):
                    pixels[y * SPRITE_W + x] = skin
    if recipe.lids:
        ink = sprite.pixels[recipe.ink[1] * SPRITE_W + recipe.ink[0]]
        for left, top, width in recipe.lids:
            for x, y in closed_eye(left, top, width):
                pixels[y * SPRITE_W + x] = ink
    if CLEAR in (pixels[i] for i in range(len(pixels)) if sprite.pixels[i] != CLEAR):
        sys.exit("%s's sleeping frame paints a transparent pixel" % animal)
    return Sprite(pixels, sprite.opaque, sprite.head), FACING[animal][recipe.pose]


def convert_night():
    path = OUT_DIR / "night_art.h"
    with path.open("w") as out:
        out.write("#pragma once\n\n")
        out.write("// Generated by tools/convert_art.py from art/backgrounds and art/sprites.\n")
        out.write("// Do not edit this file. Change the PNGs and run the script again.\n")
        out.write("// Each climber's place at night, graded from its okay background, and the\n")
        out.write("// frame it sleeps in, a day pose with the eyes shut.\n")
        out.write("// Words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps.\n")
        out.write("// Included after anim.h, which defines ArtFrame.\n\n")
        for seed, animal in enumerate(ANIMALS, 1):
            prefix = PREFIX[animal]
            out.write("const uint16_t %s_bg_night[%d] = {\n" % (prefix, BG_W * BG_H))
            write_words(out, night_background(animal, seed))
            out.write("};\n\n")
            sprite, facing = sleeping_sprite(animal)
            name = "%s_px_sleep_0" % prefix
            out.write("const uint16_t %s[%d] = {\n" % (name, SPRITE_W * SPRITE_H))
            write_words(out, sprite.pixels)
            out.write("};\n\n")
            out.write("const ArtFrame %s_fr_sleep[] = {\n" % prefix)
            frame = (name,) + sprite.opaque + sprite.head + ("Facing::" + facing.capitalize(),)
            out.write("  { %s, %d, %d, %d, %d, %d, %d, %s },\n" % frame)
            out.write("};\n")
            out.write("const uint8_t %s_n_sleep = 1;\n\n" % prefix)
    print("wrote %s (%d bytes)" % (path.relative_to(ROOT), path.stat().st_size))


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for animal in ANIMALS:
        convert_animal(animal)
    convert_select()
    convert_gear()
    convert_night()
    from make_ui import main as make_ui
    make_ui()
    from font_to_gfx import main as make_font
    make_font()
    print("Done. Flash arrays are in climb-buddy/generated/.")


if __name__ == "__main__":
    main()
