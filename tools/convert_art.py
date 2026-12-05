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
    happy = load_sprite(select / "kip_happy.png").pixels
    hop = load_sprite(select / "kip_happy_hop.png").pixels
    blurbs = json.loads((select / "blurbs.json").read_text())
    order = ("dusty", "kip", "craggy", "momo")
    path = OUT_DIR / "select_art.h"
    with path.open("w") as out:
        out.write("#pragma once\n\n")
        out.write("// Generated by tools/convert_art.py from art/select.\n")
        out.write("// Do not edit this file. Change the PNGs or blurbs.json and run the script again.\n")
        out.write("// The cave is 320x240. Kip's two frames are 80x80 and are only for this screen.\n")
        out.write("// Words are byte-swapped RGB565, the order a 16-bit M5Canvas keeps.\n\n")
        out.write("const uint16_t cave_select_bg[%d] = {\n" % len(background))
        write_words(out, background)
        out.write("};\n\n")
        out.write("const uint16_t select_kip_happy[%d] = {\n" % len(happy))
        write_words(out, happy)
        out.write("};\n\n")
        out.write("const uint16_t select_kip_hop[%d] = {\n" % len(hop))
        write_words(out, hop)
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


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for animal in ANIMALS:
        convert_animal(animal)
    convert_select()
    convert_gear()
    from make_ui import main as make_ui
    make_ui()
    from font_to_gfx import main as make_font
    make_font()
    print("Done. Flash arrays are in climb-buddy/generated/.")


if __name__ == "__main__":
    main()
