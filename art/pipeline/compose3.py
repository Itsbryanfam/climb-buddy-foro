"""Composite sprites into scenes: animated preview GIFs per character/mood + overview sheet."""
import numpy as np, math, random
from PIL import Image, ImageDraw, ImageFont

ROOT = '/workspace/climb-buddy-art/v7'
SW, SH, TOP = 320, 240, 20          # device screen, scene starts below the 20px status bar
FONT = '/usr/share/fonts/truetype/sand-box/google/Pixelify Sans/PixelifySans-VariableFont_wght.ttf'
NAMES = {'gecko': 'Dusty', 'goat': 'Kip', 'boulder': 'Craggy', 'monkey': 'Momo'}
HAPPY = {'sad': 20, 'okay': 50, 'happy': 80, 'attempt': 55, 'send': 90}

_cache = {}
C = 80  # sprite canvas size
def spr(ch, pose, flip=False):
    k = (ch, pose, flip)
    if k not in _cache:
        im = Image.open(f'{ROOT}/sprites/{ch}_{pose}.png')
        _cache[k] = im.transpose(Image.FLIP_LEFT_RIGHT) if flip else im
    return _cache[k]

def font(sz, w='Bold'):
    f = ImageFont.truetype(FONT, sz)
    try: f.set_variation_by_name(w)
    except Exception: pass
    return f

def ui(screen, ch, mood):
    d = ImageDraw.Draw(screen); d.fontmode = '1'
    d.rectangle([0, 0, SW, TOP - 1], fill=(24, 28, 38))
    hp = HAPPY[mood]
    f = font(11)
    d.text((5, 3), 'HAPPY', font=f, fill=(236, 236, 226))
    # heart meter
    bx = 44
    d.rectangle([bx, 6, bx + 81, 13], fill=(60, 64, 78))
    col = (232, 72, 96) if hp >= 60 else (240, 180, 60) if hp >= 35 else (110, 140, 200)
    d.rectangle([bx + 1, 7, bx + 1 + int(79 * hp / 100), 12], fill=col)
    d.text((bx + 86, 3), f'{hp}', font=f, fill=(236, 236, 226))
    nm = NAMES[ch]; fn = font(12, 'Medium')
    w = d.textlength(nm, font=fn)
    d.text((SW - 6 - w, 3), nm, font=fn, fill=(255, 214, 120))
    y0 = TOP + 180
    d.rectangle([0, y0, SW, SH], fill=(24, 28, 38))
    for i, (lab, c) in enumerate([('ATTEMPT', (90, 150, 230)), ('SEND', (90, 200, 120))]):
        x0 = 14 + i * 160
        d.rounded_rectangle([x0, y0 + 8, x0 + 132, y0 + 32], radius=5, fill=(44, 50, 66), outline=c)
        f2 = font(15); tw = d.textlength(lab, font=f2)
        d.text((x0 + 66 - tw / 2, y0 + 10), lab, font=f2, fill=(240, 240, 232))

def place(scene, ch, pose, cx, fy, flip=False, top_anchor=False):
    im = spr(ch, pose, flip)
    if top_anchor:  # anchor top of opaque content at fy (for hanging)
        top = im.getbbox()[1]
        scene.alpha_composite(im, (int(cx - C // 2), int(fy - top)))
    else:
        scene.alpha_composite(im, (int(cx - C // 2), int(fy - C)))

def rain(scene, t, seed=1, n=90):
    d = ImageDraw.Draw(scene)
    rng = random.Random(seed)
    for _ in range(n):
        x0, y0, sp = rng.uniform(0, 340), rng.uniform(0, 180), rng.uniform(9, 13)
        y = (y0 + t * sp) % 190 - 6
        x = (x0 - t * sp * 0.35) % 340 - 10
        d.line([(x, y), (x - 1.5, y + 5)], fill=(200, 214, 236, 235), width=1)
    # splashes along the bottom
    for _ in range(6):
        x = rng.uniform(0, 320); ph = (t + rng.randint(0, 5)) % 6
        if ph < 2: d.point([(x - 1, 177), (x + 1, 177), (x, 176)], fill=(190, 206, 230, 200))

def sparkle(d, x, y, s, col):
    d.line([(x - s, y), (x + s, y)], fill=col); d.line([(x, y - s), (x, y + s)], fill=col)
    if s > 1: d.point([(x - 1, y - 1), (x + 1, y - 1), (x - 1, y + 1), (x + 1, y + 1)], fill=col)

def confetti(scene, cx, cy, t, seed=3):
    d = ImageDraw.Draw(scene)
    rng = random.Random(seed)
    cols = [(255, 214, 90), (255, 120, 140), (120, 210, 255), (150, 235, 130), (255, 255, 255)]
    for i in range(22):
        ang = rng.uniform(-math.pi * 0.95, -math.pi * 0.05); v = rng.uniform(2.5, 5)
        x = cx + math.cos(ang) * v * t * 1.6
        y = cy - 30 + math.sin(ang) * v * t * 1.6 + 0.45 * t * t
        c = cols[i % len(cols)]
        if i % 3 == 0: sparkle(d, x, y, 2, c)
        else: d.rectangle([x, y, x + 1, y + 1], fill=c)

def heart(scene, x, y, a=255):
    d = ImageDraw.Draw(scene)
    px = [".##.##.", "#######", "#######", ".#####.", "..###..", "...#..."]
    for j, row in enumerate(px):
        for i, c in enumerate(row):
            if c == '#': d.point((x + i, y + j), fill=(240, 80, 110, a))
    d.point((x + 1, y + 1), fill=(255, 200, 210, a))


import json
# ---- v3 layout: every position is (x_center, y_feet) in scene coords (320x180), except hang_* which are
# (x_center, y_hands) because the hanging sprites are anchored by their raised fists.
LAYOUT = {
  'gecko': dict(
      stand=(120, 172), pace=(100, 150),
      climb=dict(base=(160, 176), mid=(160, 150), top=(160, 130), lip=(160, 112)),
      top=(157, 69), bg='crack'),
  'goat': dict(   # Half Dome NW face (v5): shoulder ledge idles; zig-zag ledge to ledge up the sheer face; cheer on the highest ledge
      stand=(196, 133), pace=(182, 212),
      climb=dict(base=(188, 133), l4=(152, 119), n1=(179, 104), mid=(156, 90), n2=(180, 77), l2=(156, 64), n3=(177, 53), top=(156, 42)),
      top=(156, 42), bg='halfdome'),
  'boulder': dict(
      stand=(86, 160), pace=(66, 112),
      climb=dict(base=(150, 152), pad=(172, 141), p2=(194, 124), mid=(204, 100), top=(214, 74)),
      top=(216, 63), bg='boulder'),
  'monkey': dict(
      stand=(158, 124), pace=(150, 168),
      climb=dict(base=(160, 108), mid=(160, 84), top=(160, 62), lip=(160, 50)),
      top=(156, 57), bg='tufa'),
}

def lerp(a, b, f): return a + (b - a) * f

def hang(scene, ch, pose, x, hands_y):
    im = spr(ch, pose); top = im.getbbox()[1]
    scene.alpha_composite(im, (int(x - C // 2), int(hands_y - top)))

def bg_for(ch, mood):
    n = {'sad': 'sad', 'okay': 'okay', 'happy': 'happy', 'attempt': 'happy', 'send': 'happy'}[mood]
    return Image.open(f'{ROOT}/backgrounds/{ch}_{n}.png').convert('RGBA')

def goat_hop(bg, a, b, dst_flip=None, n=5, arc=9):
    """Kip hops from ledge point a to ledge point b: crouch, leap, scramble, scramble_alt, land. Returns frames."""
    fl = b[0] < a[0] if dst_flip is None else dst_flip
    out = []
    poses = ['crouch', 'leap', 'scramble', 'scramble_alt', 'land'] if n == 5 else ['crouch', 'leap', 'scramble_alt', 'land']
    for k, p in enumerate(poses):
        u = k / (len(poses) - 1)
        if k == 0: x, y = a
        elif k == len(poses) - 1: x, y = b
        else:
            u = k / (len(poses) - 1); x = lerp(a[0], b[0], u); y = lerp(a[1], b[1], u) - arc * math.sin(math.pi * u)
        s = bg.copy(); place(s, 'goat', p, x, y, fl); out.append(s)
    return out

def frames_for(ch, mood):
    L = LAYOUT[ch]; bg = bg_for(ch, mood)
    sx, sy = L['stand']; pa, pb = L['pace']; out = []
    if mood == 'sad':
        for t in range(32):
            s = bg.copy()
            place(s, ch, 'sad' if t < 20 else 'sad_alt', *( (sx, sy + (1 if (t // 6) % 2 else 0)) if ch != 'monkey' else (sx, sy + (1 if (t // 6) % 2 else 0)) ))
            rain(s, t); out.append(s)
        if ch == 'monkey':   # sits hugging knees on the shelf, shifts to a slump now and then
            out = []
            for t in range(32):
                s = bg.copy(); place(s, ch, 'sad_alt' if t < 22 else 'sad', sx, sy + (1 if (t // 6) % 2 and t < 22 else 0))
                rain(s, t); out.append(s)
    elif mood == 'okay':
        for t in range(32):
            s = bg.copy()
            if ch == 'goat':
                ph = t / 32; x = pa + (pb - pa) * (0.5 - 0.5 * math.cos(2 * math.pi * ph))
                place(s, ch, 'okay' if (t // 2) % 2 == 0 else 'okay_alt', x, sy, math.sin(2 * math.pi * ph) <= 0)
            elif ch == 'monkey':   # sits on the shelf, stands up for a stretch
                place(s, ch, 'okay_alt' if t < 20 else 'okay', sx, sy)
            else:
                alt = {'gecko': t % 16 in (12, 13), 'boulder': 18 <= t <= 27}[ch]
                place(s, ch, 'okay_alt' if alt else 'okay', sx, sy)
            out.append(s)
    elif mood == 'happy':
        N = 32
        for t in range(N):
            s = bg.copy(); ph = t / N
            hop = abs(math.sin(math.pi * (t % 4) / 4)) * 7
            pose = 'happy_hop' if t % 4 in (1, 2) else 'happy'
            if ch in ('gecko', 'goat'):
                x = pa + (pb - pa) * (0.5 - 0.5 * math.cos(2 * math.pi * ph))
                flip = math.sin(2 * math.pi * ph) <= 0
                if ch == 'goat': flip = not flip if False else flip
                place(s, ch, pose, x, sy - hop, not flip if ch == 'gecko' else flip)
            else:
                x = sx + (4 if ch == 'monkey' else 10) * math.sin(2 * math.pi * ph)
                place(s, ch, pose, x, sy - hop * (0.6 if ch == 'monkey' else 1))
            if 8 <= t % 16 <= 13:
                heart(s, int(x) + 12, int(sy - (44 if ch == 'goat' else 68) - (t % 16 - 8) * 2), 255 - (t % 16 - 8) * 30)
            out.append(s)
    elif mood == 'attempt':
        out = attempt_frames(ch, bg, L)
    else:
        out = send_frames(ch, bg, L)
    return out

def attempt_frames(ch, bg, L):
    sx, sy = L['stand']; c = L['climb']; out = []
    def f(): return bg.copy()
    if ch == 'gecko':
        bx, by = c['base']
        for t in range(8):                     # scurry to the crack
            s = f(); place(s, ch, 'happy' if t % 2 else 'okay', lerp(sx, bx, t / 7), sy, False); out.append(s)
        seq = ['cling', 'cling_reach_r', 'cling_reach_l', 'cling_jam', 'cling_jam', 'cling_slip']
        for t, p in enumerate(seq + ['cling_slip']):   # small try: up ~18px, then slip back
            up = [0, 6, 12, 18, 18, 8, 0][t]
            s = f(); place(s, ch, p, bx, by - up); out.append(s)
        for t in range(6):
            s = f(); place(s, ch, 'sad' if t < 3 else 'okay', lerp(bx, sx + 20, t / 5), sy, True); out.append(s)
    elif ch == 'monkey':
        for t in range(6):
            s = f(); place(s, ch, 'okay' if t < 4 else 'happy', sx, sy); out.append(s)
        x, hy = c['base']
        for t, (p, y) in enumerate([('hang', hy), ('hang_reach_r', hy - 8), ('hang_reach_l', hy - 16), ('hang_strain', hy - 16), ('hang_strain', hy - 14), ('hang_one', hy - 4), ('hang_sad', hy + 6)]):
            s = f(); hang(s, ch, p, x, y); out.append(s)
        for t in range(6):
            s = f(); place(s, ch, 'sad_alt' if t < 3 else 'okay', sx, sy); out.append(s)
    elif ch == 'boulder':
        for t in range(8):
            s = f(); place(s, ch, 'okay', lerp(sx, c['base'][0] - 24, t / 7), sy + 0); out.append(s)
        px, py = c['pad']
        for t, (dx, dy, p) in enumerate([(0, 0, 'send_climb'), (4, -8, 'send_climb'), (8, -14, 'send_climb'), (10, -14, 'send_climb'), (8, -6, 'send_climb'), (4, 0, 'okay_alt')]):
            s = f(); place(s, ch, p, px - 16 + dx, py + dy + 2); out.append(s)
        for t in range(6):
            s = f(); place(s, ch, 'sad' if t < 3 else 'okay', lerp(px - 12, sx + 20, t / 5), sy, False); out.append(s)
    else:  # goat: walks to the base, hops to the first two ledges, slips off, falls back to the low ledge and shakes it off
        pts = list(c.values()); base, l4, n1 = pts[0], pts[1], pts[2]
        for t in range(5):
            s = f(); place(s, ch, 'okay' if t % 2 == 0 else 'okay_alt', lerp(sx, base[0], t / 4), sy, True); out.append(s)
        out += goat_hop(bg, base, l4)
        s = f(); place(s, ch, 'happy', *l4, False); out.append(s)
        out += goat_hop(bg, l4, n1)
        for t in range(2):
            s = f(); place(s, ch, 'land' if t == 0 else 'scramble', n1[0] + 1, n1[1] - 1, True); out.append(s)
        for k, (dx, dy) in enumerate([(-3, 6), (-7, 16), (-10, 26)]):     # slip and fall
            s = f(); place(s, ch, 'slip', n1[0] + dx, n1[1] + dy, True); out.append(s)
        s = f(); place(s, ch, 'land', l4[0] + 2, l4[1], False); out.append(s)
        for t in range(6):                                                # shake it off on the lower ledge
            s = f(); place(s, ch, 'dazed', l4[0], l4[1], t % 2 == 0); out.append(s)
        out += goat_hop(bg, l4, (sx, sy), n=4, arc=6)
        for t in range(3):
            s = f(); place(s, ch, 'okay', sx, sy, True); out.append(s)
    return out

def send_frames(ch, bg, L):
    sx, sy = L['stand']; c = L['climb']; out = []
    tx, ty = L['top']
    def f(): return bg.copy()
    if ch == 'gecko':
        bx, by = c['base']
        for t in range(5):
            s = f(); place(s, ch, 'happy_hop' if t % 2 else 'happy', lerp(sx, bx, t / 4), sy - (3 if t % 2 else 0), False); out.append(s)
        pts = [c['base'], c['mid'], c['top']]
        poses = ['cling', 'cling_reach_r', 'cling_reach_l', 'cling_jam']
        n = 12
        for t in range(n):
            u = t / (n - 1) * 2; i = min(int(u), 1); fr = u - i
            x = lerp(pts[i][0], pts[i + 1][0], fr); y = lerp(pts[i][1], pts[i + 1][1], fr)
            s = f(); place(s, ch, poses[t % 4] if t % 4 != 3 else 'cling_reach_r', x, y); out.append(s)
        s = f(); place(s, ch, 'cling_topout', *c['lip']); out.append(s)
        s = f(); place(s, ch, 'cling_topout', c['lip'][0], c['lip'][1] - 14); out.append(s)
        for t in range(18):
            s = f(); hop = abs(math.sin(math.pi * t / 6)) * 5
            place(s, ch, 'send_cheer', tx, ty - hop); confetti(s, tx, ty, t); out.append(s)
    elif ch == 'monkey':
        bx, by = c['base']
        s = f(); place(s, ch, 'happy', sx, sy); out.append(s)
        s = f(); place(s, ch, 'happy_hop', sx, sy - 8); out.append(s)
        pts = [c['base'], c['mid'], c['top']]
        poses = ['hang', 'hang_reach_r', 'hang', 'hang_reach_l']
        n = 12
        for t in range(n):
            u = t / (n - 1) * 2; i = min(int(u), 1); fr = u - i
            x = lerp(pts[i][0], pts[i + 1][0], fr); y = lerp(pts[i][1], pts[i + 1][1], fr)
            s = f(); hang(s, ch, poses[t % 4], x + 2 * math.sin(t * 1.3), y); out.append(s)
        s = f(); hang(s, ch, 'hang_topout', *c['lip']); out.append(s)
        s = f(); hang(s, ch, 'hang_topout', c['lip'][0], c['lip'][1] - 4); out.append(s)
        for t in range(18):
            s = f(); hop = abs(math.sin(math.pi * t / 6)) * 4
            place(s, ch, 'send_cheer', tx, ty - hop); confetti(s, tx, ty, t); out.append(s)
    elif ch == 'goat':
        pts = list(c.values())
        for t in range(4):
            s = f(); place(s, ch, 'okay' if t % 2 == 0 else 'okay_alt', lerp(sx, pts[0][0], t / 3), sy, True); out.append(s)
        for a, b in zip(pts[:-1], pts[1:]):
            out += goat_hop(bg, a, b)
            s = f(); place(s, ch, 'happy', *b, b[0] < a[0]); out.append(s)
        for t in range(18):
            s = f(); hop = abs(math.sin(math.pi * t / 6)) * 4
            place(s, ch, 'cheer2', tx, ty - hop); confetti(s, tx, ty, t); out.append(s)
    else:  # boulder: v2-style path
        pts = list(c.values())
        nclimb = 14
        for t in range(nclimb):
            u = t / (nclimb - 1) * (len(pts) - 1); i = min(int(u), len(pts) - 2); fr = u - i
            x = lerp(pts[i][0], pts[i + 1][0], fr); y = lerp(pts[i][1], pts[i + 1][1], fr)
            flip = False
            s = f(); place(s, ch, 'send_climb', x + 2 * math.sin(t * 1.7), y, flip); out.append(s)
        for t in range(18):
            s = f(); hop = abs(math.sin(math.pi * t / 6)) * 6
            place(s, ch, 'send_cheer', tx, ty - hop); confetti(s, tx, ty, t); out.append(s)
    return out

def to_screen(scene, ch, mood):
    scr = Image.new('RGBA', (SW, SH), (0, 0, 0, 255))
    scr.alpha_composite(scene, (0, TOP)); ui(scr, ch, mood)
    return scr.convert('RGB')

def save_gif(frames, path, ms=125, scale=2):
    fr = [f.resize((SW * scale, SH * scale), Image.NEAREST) for f in frames]
    smp = fr[::max(1, len(fr) // 12)]
    mos = Image.new('RGB', (SW * scale, SH * scale * len(smp)))
    for i, f in enumerate(smp): mos.paste(f, (0, i * SH * scale))
    pal = mos.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    fr = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in fr]
    fr[0].save(path, save_all=True, append_images=fr[1:], duration=ms, loop=0, optimize=True)

PICK = {'gecko': dict(sad=3, okay=0, happy=6, send=-6), 'goat': dict(sad=3, okay=0, happy=6, send=-8),
        'boulder': dict(sad=3, okay=0, happy=3, send=-6), 'monkey': dict(sad=3, okay=0, happy=3, send=-6)}
def still(ch, mood):
    fr = frames_for(ch, mood)
    return to_screen(fr[PICK[ch][mood]], ch, mood)

if __name__ == '__main__':
    import sys
    only = sys.argv[1:] 
    moods = ['sad', 'okay', 'happy', 'send']; chars = ['gecko', 'goat', 'boulder', 'monkey']
    if 'nogif' not in only:
        for ch in chars:
            allf = []
            for m in ['sad', 'okay', 'happy', 'attempt', 'send']:
                fr = [to_screen(f, ch, m) for f in frames_for(ch, m)]
                save_gif(fr, f'{ROOT}/gifs/{NAMES[ch].lower()}_{m}.gif'); allf += fr
            save_gif(allf, f'{ROOT}/gifs/{NAMES[ch].lower()}_all.gif'); print('gif', ch)
    Z = 2; cw, chh = SW * Z, SH * Z; pad = 16; lab = 44; rl = 40
    ov = Image.new('RGB', (pad + 4 * (cw + pad), lab + 4 * (chh + rl + pad)), (250, 248, 242))
    d = ImageDraw.Draw(ov); d.fontmode = '1'; F = font(30, 'Medium')
    for c, m in enumerate(moods): d.text((pad + c * (cw + pad) + 4, 6), m.upper(), font=F, fill=(40, 40, 50))
    for r, ch in enumerate(chars):
        y = lab + r * (chh + rl + pad)
        d.text((pad + 4, y + 2), f'{NAMES[ch]} the {ch}', font=F, fill=(40, 40, 50))
        for c, m in enumerate(moods):
            ov.paste(still(ch, m).resize((cw, chh), Image.NEAREST), (pad + c * (cw + pad), y + rl))
    ov.save(f'{ROOT}/overview.png')
    ov.resize((1400, round(ov.height * 1400 / ov.width)), Image.LANCZOS).save(f'{ROOT}/overview_small.png')
    print('overview', ov.size)
