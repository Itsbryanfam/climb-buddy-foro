#!/usr/bin/env python3
"""Render sprites/previews from the same layout and timing as play.h.

Colors are passed through RGB565, which is what the Core2 stores.
"""

import math
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from convert_art import CLEAR, PREFIX, rgb565

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "art"
OUT = ROOT / "sprites" / "previews"
FONT = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 8)
FONT_BTN = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 16)
PIXEL = ImageFont.truetype(str(ROOT / "fonts" / "PressStart2P-Regular.ttf"), 8)
PIXEL2 = ImageFont.truetype(str(ROOT / "fonts" / "PressStart2P-Regular.ttf"), 16)
PAPER = (244, 240, 230)
GOLD = (255, 220, 150)
INK = (12, 8, 6)
FILLS = {
    "dusty": (78, 38, 26),
    "kip": (42, 48, 56),
    "craggy": (38, 50, 44),
    "momo": (70, 54, 42),
}

W, H = 320, 240
TOP = 20
TICK = 125
SPRITE = 80

# Positions come from climb-buddy/layout.h so a foothold edit stays in one file.
# Flags here match characters.h: pace in place, can flip, hang on climb, okay style.
FLAGS = {
    "gecko": ("Dusty", False, True, False, 0),
    "goat": ("Kip", False, True, False, 1),
    "boulder": ("Craggy", True, False, False, 2),
    "monkey": ("Momo", True, False, True, 3),
}
SPOT = {
    "gecko": "kDustySpot",
    "goat": "kKipSpot",
    "boulder": "kCraggySpot",
    "monkey": "kMomoSpot",
}
CLIMB = {
    "gecko": "kDustyClimb",
    "goat": "kKipClimb",
    "boulder": "kCraggyClimb",
    "monkey": "kMomoClimb",
}


def load_cast():
    text = (ROOT / "climb-buddy" / "layout.h").read_text()
    cast = []
    for animal in ("gecko", "goat", "boulder", "monkey"):
        spot = re.search(r"const Spot %s = \{([^}]+)\}" % SPOT[animal], text).group(1)
        nums = [int(n) for n in re.findall(r"-?\d+", spot)]
        path = re.search(r"const int16_t %s\[\] = \{([^}]+)\}" % CLIMB[animal], text).group(1)
        pts = [int(n) for n in re.findall(r"-?\d+", path)]
        climb = list(zip(pts[0::2], pts[1::2]))
        name, in_place, can_flip, hang, okay_style = FLAGS[animal]
        home = (nums[0], nums[1])
        pace = (nums[2], nums[3])
        top = (nums[4], nums[5])
        cast.append((animal, name, home, pace, in_place, can_flip, hang, climb, top, okay_style))
    return cast


CAST = load_cast()


def from565(color):
    r = ((color >> 11) & 31) * 255 // 31
    g = ((color >> 5) & 63) * 255 // 63
    b = (color & 31) * 255 // 31
    return (r, g, b)


def load_sprite(animal, pose):
    image = Image.open(ART / "sprites" / ("%s_%s.png" % (animal, pose))).convert("RGBA")
    pixels = []
    top = 80
    for i, (r, g, b, a) in enumerate(image.getdata()):
        if a < 16:
            pixels.append(CLEAR)
            continue
        color = rgb565(r, g, b)
        if color == CLEAR:
            color = 0xF83F
        pixels.append(color)
        if i // 80 < top:
            top = i // 80
    return pixels, 0 if top == 80 else top


def load_bg(animal, mood):
    image = Image.open(ART / "backgrounds" / ("%s_%s.png" % (animal, mood))).convert("RGB")
    return [rgb565(r, g, b) for r, g, b in image.getdata()]


SPR = {}
BG = {}
TOPS = {}


def cache():
    for animal, *_ in CAST:
        for path in sorted((ART / "sprites").glob(animal + "_*.png")):
            pose = path.stem[len(animal) + 1:]
            if pose.rsplit("_", 1)[-1].isdigit():
                continue
            pixels, top = load_sprite(animal, pose)
            SPR[(animal, pose)] = pixels
            TOPS[(animal, pose)] = top
        for mood in ("sad", "okay", "happy"):
            BG[(animal, mood)] = load_bg(animal, mood)


def blit(img, animal, pose, center_x, anchor_y, flip, hang):
    pixels = SPR[(animal, pose)]
    top = TOPS[(animal, pose)]
    origin_y = anchor_y - top if hang else anchor_y - SPRITE
    screen_y = TOP + origin_y
    screen_x = int(center_x - SPRITE / 2)
    px = img.load()
    for row in range(SPRITE):
        dy = screen_y + row
        if dy < 0 or dy >= H:
            continue
        for col in range(SPRITE):
            color = pixels[row * SPRITE + col]
            if color == CLEAR:
                continue
            dx = screen_x + (SPRITE - 1 - col if flip else col)
            if 0 <= dx < W:
                px[dx, dy] = from565(color)


def paint_bg(img, animal, mood):
    words = BG[(animal, mood)]
    px = img.load()
    for i, color in enumerate(words):
        x = i % 320
        y = TOP + i // 320
        px[x, y] = from565(color)


def idle(who, mood, now):
    animal, name, home, pace, in_place, can_flip, hang, climb, top, okay_style = who
    tick = (now // TICK) % 32
    x, feet, flip, pose = home[0], home[1], False, "happy"
    if mood == "sad":
        if okay_style == 3:
            slump = tick < 22
            pose = "sad_alt" if slump else "sad"
            feet += 1 if slump and (tick // 6) % 2 else 0
        else:
            pose = "sad" if tick < 20 else "sad_alt"
            feet += 1 if (tick // 6) % 2 else 0
        return x, feet, flip, pose, False
    if mood == "okay":
        if okay_style == 1:
            phase = (now % 4000) / 4000.0
            wave = 0.5 - 0.5 * math.cos(phase * math.tau)
            x = pace[0] + int((pace[1] - pace[0]) * wave)
            flip = math.sin(phase * math.tau) <= 0
            pose = "okay_alt" if (tick // 2) % 2 else "okay"
            return x, feet, flip, pose, False
        if okay_style == 3:
            alt = tick < 20
        elif okay_style == 2:
            alt = 18 <= tick <= 27
        else:
            alt = (tick % 16) >= 12
        return x, feet, False, "okay_alt" if alt else "okay", False
    phase = (now % 4000) / 4000.0
    wave = 0.5 - 0.5 * math.cos(phase * math.tau)
    moving_right = math.sin(phase * math.tau) > 0
    if in_place:
        sway = 4 if animal == "monkey" else 10
        x = home[0] + int(sway * math.sin(phase * math.tau))
    else:
        x = pace[0] + int((pace[1] - pace[0]) * wave)
        flip = moving_right if animal == "gecko" else not moving_right
    hop_phase = tick % 4
    scale = 0.6 if animal == "monkey" else 1.0
    hop = abs(math.sin(math.pi * hop_phase / 4)) * 7 * scale
    feet = home[1] - int(hop)
    pose = "happy_hop" if hop_phase in (1, 2) else "happy"
    heart = 8 <= (tick % 16) <= 13
    return x, feet, flip, pose, heart


def climb_at(who, frame):
    climb = who[7]
    frame = min(frame, 13)
    u = (frame / 13.0) * (len(climb) - 1)
    index = min(int(u), len(climb) - 2)
    blend = u - index
    x0, y0 = climb[index]
    x1, y1 = climb[index + 1]
    x = x0 + (x1 - x0) * blend + 2 * math.sin(frame * 1.7)
    y = y0 + (y1 - y0) * blend
    flip = who[5] and climb[-1][0] < climb[0][0]
    return int(x), int(y), flip


def rain(draw, now):
    tick = now // TICK
    for i in range(36):
        x = (i * 37 + 11) % 340 - 10
        y = ((i * 53 + tick * (9 + (i % 4))) % 190) - 6
        sy = TOP + y
        draw.line([(x, sy), (x - 2, sy + 6)], fill=(70, 80, 96))
        draw.line([(x + 1, sy), (x - 1, sy + 6)], fill=(214, 226, 242))


def heart(draw, x, y):
    rows = [".##.##.", "#######", ".#####.", "..###..", "...#..."]
    for row, text in enumerate(rows):
        for col, ch in enumerate(text):
            if ch == "#":
                draw.point((x + col, y + row), fill=(240, 80, 110))


def confetti(draw, cx, feet, tick):
    rng = 3
    cols = [(255, 214, 90), (255, 120, 140), (120, 210, 255), (150, 235, 130), (255, 255, 255)]
    for i in range(22):
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        ang = (rng % 140) - 160
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        speed = 3 + (rng % 3)
        x = cx + (ang * speed * tick) // 80
        y = (feet - 30) + (abs(ang) * speed * tick) // 220 + (tick * tick) // 5
        draw.rectangle([x, TOP + y, x + 1, TOP + y + 1], fill=cols[i % 5])


def px_text(draw, x, y, text, font, fill):
    draw.text((x + 1, y + 1), text, font=font, fill=INK, anchor="lt")
    draw.text((x, y), text, font=font, fill=fill, anchor="lt")


def paste_sheet(dst, sheet, sx, sy, sw, sh, dx, dy):
    dst.paste(sheet.crop((sx, sy, sx + sw, sy + sh)), (dx, dy))


def stone_frame(image, theme, kind, x, y, w, h, fill):
    thick = 7 if kind == "btn" else 10
    top = Image.open(ART / "ui" / ("%s_%s_top.png" % (theme, kind))).convert("RGB")
    bottom = Image.open(ART / "ui" / ("%s_%s_bottom.png" % (theme, kind))).convert("RGB")
    left = Image.open(ART / "ui" / ("%s_%s_left.png" % (theme, kind))).convert("RGB")
    right = Image.open(ART / "ui" / ("%s_%s_right.png" % (theme, kind))).convert("RGB")
    corners = Image.open(ART / "ui" / ("%s_%s_corners.png" % (theme, kind))).convert("RGB")
    draw = ImageDraw.Draw(image)
    draw.rectangle([x, y, x + w - 1, y + h - 1], fill=fill)
    shadow = tuple(max(0, c - 30) for c in fill)
    draw.line([(x + thick, y + thick), (x + w - thick - 1, y + thick)], fill=shadow)
    draw.line([(x + thick, y + thick), (x + thick, y + h - thick - 1)], fill=shadow)
    hw = w - 2 * thick
    vh = h - 2 * thick
    hx = min(max(0, x), max(0, top.width - hw))
    hy = min(max(0, y), max(0, left.height - vh))
    image.paste(top.crop((hx, 0, hx + hw, thick)), (x + thick, y))
    image.paste(bottom.crop((hx, 0, hx + hw, thick)), (x + thick, y + h - thick))
    image.paste(left.crop((0, hy, thick, hy + vh)), (x, y + thick))
    image.paste(right.crop((0, hy, thick, hy + vh)), (x + w - thick, y + thick))
    for i, (dx, dy) in enumerate(((0, 0), (w - thick, 0), (0, h - thick), (w - thick, h - thick))):
        image.paste(corners.crop((i * thick, 0, (i + 1) * thick, thick)), (x + dx, y + dy))


def theme_of(name):
    return {"Dusty": "dusty", "Kip": "kip", "Craggy": "craggy", "Momo": "momo"}.get(name, "dusty")


def chrome(image, name, happiness, picking=False):
    draw = ImageDraw.Draw(image)
    draw.rectangle([0, 0, W, TOP - 1], fill=(24, 28, 38))
    px_text(draw, 4, 6, "HAPPY", PIXEL, PAPER)
    draw.rectangle([48, 6, 117, 13], fill=(60, 64, 78))
    if happiness >= 60:
        fill = (232, 72, 96)
    elif happiness >= 35:
        fill = (240, 180, 60)
    else:
        fill = (110, 140, 200)
    width = (68 * happiness) // 100
    if width:
        draw.rectangle([49, 7, 49 + width - 1, 12], fill=fill)
    px_text(draw, 122, 6, str(happiness), PIXEL, PAPER)
    px_text(draw, W - 4 - len(name) * 8, 6, name, PIXEL, GOLD)
    draw.rectangle([0, 200, W, H], fill=(24, 28, 38))
    labels = ("PREV", "PICK", "NEXT") if picking else ("ATTEMPT", "LOG", "SEND")
    theme = theme_of(name)
    for i, label in enumerate(labels):
        x = 4 + i * 106
        w = (W - x - 4) if i == 2 else 100
        stone_frame(image, theme, "btn", x, 204, w, 32, FILLS[theme])
        tw = len(label) * 8
        px_text(draw, x + (w - tw) // 2, 204 + 12, label, PIXEL, PAPER)


def mix(a, b, t, span):
    if span <= 0:
        return b
    return a + (b - a) * t // span


def goat_hop(step, steps, arc, a, b):
    poses = ["crouch", "leap", "scramble", "scramble_alt", "land"] if steps == 5 else ["crouch", "leap", "scramble_alt", "land"]
    last = steps - 1
    u = step / last
    if step == 0:
        x, y = a
    elif step == last:
        x, y = b
    else:
        x = a[0] + (b[0] - a[0]) * u
        y = a[1] + (b[1] - a[1]) * u - arc * math.sin(math.pi * u)
    return int(x), int(y), b[0] < a[0], poses[step]


def action_step(who, act, frame):
    """Match play.h. Returns (x, y, flip, hang, pose, confetti) or None when finished."""
    animal, _, home, _, _, _, _, climb, top, _ = who
    sx, sy = home

    def pt(i):
        return climb[i]

    if animal == "gecko" and act == "try":
        if frame < 8:
            return mix(sx, pt(0)[0], frame, 7), sy, False, False, "happy" if frame % 2 else "okay", False
        frame -= 8
        if frame < 7:
            poses = ["cling", "cling_reach_r", "cling_reach_l", "cling_jam", "cling_jam", "cling_slip", "cling_slip"]
            up = [0, 6, 12, 18, 18, 8, 0]
            return pt(0)[0], pt(0)[1] - up[frame], False, False, poses[frame], False
        frame -= 7
        if frame < 6:
            return mix(pt(0)[0], sx + 20, frame, 5), sy, True, False, "sad" if frame < 3 else "okay", False
        return None
    if animal == "monkey" and act == "try":
        if frame < 6:
            return sx, sy, False, False, "okay" if frame < 4 else "happy", False
        frame -= 6
        if frame < 7:
            poses = ["hang", "hang_reach_r", "hang_reach_l", "hang_strain", "hang_strain", "hang_one", "hang_sad"]
            drop = [0, -8, -16, -16, -14, -4, 6]
            return pt(0)[0], pt(0)[1] + drop[frame], False, True, poses[frame], False
        frame -= 7
        if frame < 6:
            return sx, sy, False, False, "sad_alt" if frame < 3 else "okay", False
        return None
    if animal == "boulder" and act == "try":
        if frame < 8:
            return mix(sx, pt(0)[0] - 24, frame, 7), sy, False, False, "okay", False
        frame -= 8
        if frame < 6:
            dx = [0, 4, 8, 10, 8, 4]
            dy = [0, -8, -14, -14, -6, 0]
            return pt(1)[0] - 16 + dx[frame], pt(1)[1] + dy[frame] + 2, False, False, "okay_alt" if frame == 5 else "send_climb", False
        frame -= 6
        if frame < 6:
            return mix(pt(1)[0] - 12, sx + 20, frame, 5), sy, False, False, "sad" if frame < 3 else "okay", False
        return None
    if animal == "goat" and act == "try":
        base, l4, n1 = pt(0), pt(1), pt(2)
        if frame < 5:
            return mix(sx, base[0], frame, 4), sy, True, False, "okay_alt" if frame % 2 else "okay", False
        frame -= 5
        if frame < 5:
            x, y, flip, pose = goat_hop(frame, 5, 9, base, l4)
            return x, y, flip, False, pose, False
        frame -= 5
        if frame == 0:
            return l4[0], l4[1], False, False, "happy", False
        frame -= 1
        if frame < 5:
            x, y, flip, pose = goat_hop(frame, 5, 9, l4, n1)
            return x, y, flip, False, pose, False
        frame -= 5
        if frame < 2:
            return n1[0] + 1, n1[1] - 1, True, False, "land" if frame == 0 else "scramble", False
        frame -= 2
        if frame < 3:
            dx, dy = [(-3, 6), (-7, 16), (-10, 26)][frame]
            return n1[0] + dx, n1[1] + dy, True, False, "slip", False
        frame -= 3
        if frame == 0:
            return l4[0] + 2, l4[1], False, False, "land", False
        frame -= 1
        if frame < 6:
            return l4[0], l4[1], frame % 2 == 0, False, "dazed", False
        frame -= 6
        if frame < 4:
            x, y, flip, pose = goat_hop(frame, 4, 6, l4, (sx, sy))
            return x, y, flip, False, pose, False
        frame -= 4
        if frame < 3:
            return sx, sy, True, False, "okay", False
        return None
    if animal == "gecko" and act == "send":
        if frame < 5:
            return mix(sx, pt(0)[0], frame, 4), sy - (3 if frame % 2 else 0), False, False, "happy_hop" if frame % 2 else "happy", False
        frame -= 5
        if frame < 12:
            u = frame / 11.0 * 2.0
            index = min(int(u), 1)
            blend = u - index
            x = pt(index)[0] + (pt(index + 1)[0] - pt(index)[0]) * blend
            y = pt(index)[1] + (pt(index + 1)[1] - pt(index)[1]) * blend
            poses = ["cling", "cling_reach_r", "cling_reach_l", "cling_jam"]
            pose = "cling_reach_r" if frame % 4 == 3 else poses[frame % 4]
            return int(x), int(y), False, False, pose, False
        frame -= 12
        if frame == 0:
            return pt(3)[0], pt(3)[1], False, False, "cling_topout", False
        if frame == 1:
            return pt(3)[0], pt(3)[1] - 14, False, False, "cling_topout", False
        frame -= 2
        if frame < 18:
            hop = abs(math.sin(math.pi * frame / 6)) * 5
            return top[0], int(top[1] - hop), False, False, "send_cheer", True
        return None
    if animal == "monkey" and act == "send":
        if frame == 0:
            return sx, sy, False, False, "happy", False
        if frame == 1:
            return sx, sy - 8, False, False, "happy_hop", False
        frame -= 2
        if frame < 12:
            u = frame / 11.0 * 2.0
            index = min(int(u), 1)
            blend = u - index
            x = pt(index)[0] + (pt(index + 1)[0] - pt(index)[0]) * blend + 2 * math.sin(frame * 1.3)
            y = pt(index)[1] + (pt(index + 1)[1] - pt(index)[1]) * blend
            poses = ["hang", "hang_reach_r", "hang", "hang_reach_l"]
            return int(x), int(y), False, True, poses[frame % 4], False
        frame -= 12
        if frame == 0:
            return pt(3)[0], pt(3)[1], False, True, "hang_topout", False
        if frame == 1:
            return pt(3)[0], pt(3)[1] - 4, False, True, "hang_topout", False
        frame -= 2
        if frame < 18:
            hop = abs(math.sin(math.pi * frame / 6)) * 4
            return top[0], int(top[1] - hop), False, False, "send_cheer", True
        return None
    if animal == "goat" and act == "send":
        if frame < 4:
            return mix(sx, pt(0)[0], frame, 3), sy, True, False, "okay_alt" if frame % 2 else "okay", False
        frame -= 4
        segments = len(climb) - 1
        if frame < segments * 6:
            segment = frame // 6
            step = frame % 6
            a, b = pt(segment), pt(segment + 1)
            if step < 5:
                x, y, flip, pose = goat_hop(step, 5, 9, a, b)
                return x, y, flip, False, pose, False
            return b[0], b[1], b[0] < a[0], False, "happy", False
        frame -= segments * 6
        if frame < 18:
            hop = abs(math.sin(math.pi * frame / 6)) * 4
            return top[0], int(top[1] - hop), False, False, "cheer2", True
        return None
    if animal == "boulder" and act == "send":
        if frame < 14:
            u = frame / 13.0 * (len(climb) - 1)
            index = min(int(u), len(climb) - 2)
            blend = u - index
            x = pt(index)[0] + (pt(index + 1)[0] - pt(index)[0]) * blend + 2 * math.sin(frame * 1.7)
            y = pt(index)[1] + (pt(index + 1)[1] - pt(index)[1]) * blend
            return int(x), int(y), False, False, "send_climb", False
        frame -= 14
        if frame < 18:
            hop = abs(math.sin(math.pi * frame / 6)) * 6
            return top[0], int(top[1] - hop), False, False, "send_cheer", True
        return None
    return None


def render(who, mood, now, act="idle", act_start=0):
    animal, name, home, *_ = who
    image = Image.new("RGB", (W, H), (24, 28, 38))
    draw = ImageDraw.Draw(image)
    frame_no = (now - act_start) // TICK if act != "idle" else 0
    step = action_step(who, act, frame_no) if act != "idle" else None
    if act != "idle" and step is None:
        act = "idle"
    sending = act != "idle"
    paint_bg(image, animal, "happy" if sending else mood)
    if act == "idle":
        x, feet, flip, pose, show_heart = idle(who, mood, now)
        hang = False
        show_confetti = False
    else:
        x, feet, flip, hang, pose, show_confetti = step
        show_heart = False
    blit(image, animal, pose, x, feet, flip, hang)
    if act == "idle" and mood == "sad":
        rain(draw, now)
    if show_heart:
        rise = ((now // TICK) % 16) - 8
        lift = 44 if animal == "goat" else 68
        heart(draw, int(x) + 12, TOP + home[1] - lift - rise * 2)
    if show_confetti:
        confetti(draw, int(x), feet, frame_no)
    happiness = {"sad": 20, "okay": 50, "happy": 80}[mood]
    if act == "send":
        happiness = 90
    elif act == "try":
        happiness = 55
    chrome(image, name, happiness)
    return image


def main():
    cache()
    OUT.mkdir(parents=True, exist_ok=True)
    stills = []
    for who in CAST:
        row = []
        send_at = 0
        for i in range(80):
            step = action_step(who, "send", i)
            if step and step[4] in ("send_cheer", "cheer2"):
                send_at = i * TICK
                break
        for label, mood, now, act, start in (
            ("sad", "sad", 400, "idle", 0),
            ("okay", "okay", 800, "idle", 0),
            ("happy", "happy", 125, "idle", 0),
            ("send", "happy", send_at, "send", 0),
        ):
            image = render(who, mood, now, act, start)
            path = OUT / ("%s-%s.png" % (PREFIX[who[0]], label))
            image.save(path)
            row.append(image)
            print("wrote", path)
        # Motion loops.
        loops = {
            "sad": [render(who, "sad", i * 250, "idle") for i in range(8)],
            "okay": [render(who, "okay", i * 250, "idle") for i in range(8)],
            "happy": [render(who, "happy", i * 125, "idle") for i in range(16)],
            "attempt": [render(who, "happy", i * TICK, "try", 0) for i in range(40) if action_step(who, "try", i)],
            "send": [render(who, "happy", i * TICK, "send", 0) for i in range(80) if action_step(who, "send", i)],
        }
        for label, frames in loops.items():
            path = OUT / ("%s-%s.gif" % (PREFIX[who[0]], label))
            frames[0].save(path, save_all=True, append_images=frames[1:], duration=125, loop=0, optimize=True)
            print("wrote", path)
        stills.append(row)

    tw, th = 160, 120
    pad = 8
    labels = ["sad", "okay", "happy", "send"]
    sheet = Image.new("RGB", (pad + 4 * (tw + pad), 22 + pad + 4 * (th + 22)), (255, 252, 248))
    pen = ImageDraw.Draw(sheet)
    for col, label in enumerate(labels):
        pen.text((pad + col * (tw + pad), 2), label, font=FONT_BTN, fill=(40, 32, 28))
    for row, images in enumerate(stills):
        y = 22 + row * (th + 22)
        pen.text((pad, y), CAST[row][1], font=FONT, fill=(40, 32, 28))
        for col, image in enumerate(images):
            sheet.paste(image.resize((tw, th), Image.NEAREST), (pad + col * (tw + pad), y + 14))
    path = OUT / "scenes.png"
    sheet.save(path)
    print("wrote", path)

    # Log menu and session summary, one per rock theme, over the happy scene.
    menu = ["Warm-up", "Training", "Endurance", "Rest", "End session", "Done"]
    summary_lines = ["Attempts  4", "Sends  2", "Warm-ups  1", "Training  1", "Endurance  0", "Rest  1"]
    bars = Image.new("RGB", (W * 3, 40 * 4 * 3), (16, 18, 24))
    for index, (who, row) in enumerate(zip(CAST, stills)):
        theme = PREFIX[who[0]]
        base = row[2].copy()
        stone_frame(base, theme, "panel", 16, 20, 288, 180, FILLS[theme])
        pen = ImageDraw.Draw(base)
        px_text(pen, 34, 30, "Log", PIXEL2, GOLD)
        for i, item in enumerate(menu):
            px_text(pen, 34, 54 + i * 24, item, PIXEL, PAPER)
        log_path = OUT / ("%s-log.png" % theme)
        base.save(log_path)
        print("wrote", log_path)

        base = row[2].copy()
        stone_frame(base, theme, "panel", 16, 20, 288, 180, FILLS[theme])
        pen = ImageDraw.Draw(base)
        px_text(pen, 34, 30, "Session", PIXEL2, GOLD)
        for i, item in enumerate(summary_lines):
            px_text(pen, 34, 50 + i * 16, item, PIXEL, PAPER)
        px_text(pen, 34, 50 + 6 * 16 + 2, "Today +24", PIXEL, GOLD)
        px_text(pen, 34, 20 + 180 - 10 - 14, "Tap to close", PIXEL, GOLD)
        sum_path = OUT / ("%s-summary.png" % theme)
        base.save(sum_path)
        print("wrote", sum_path)

        strip = row[2].crop((0, 200, W, 240)).resize((W * 3, 40 * 3), Image.NEAREST)
        bars.paste(strip, (0, index * 40 * 3))
    bars.save(OUT / "buttons.png")
    print("wrote", OUT / "buttons.png")


if __name__ == "__main__":
    main()
