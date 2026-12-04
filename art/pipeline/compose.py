"""Composite sprites into scenes: animated preview GIFs per character/mood + overview sheet."""
import numpy as np, math, random
from PIL import Image, ImageDraw, ImageFont

ROOT = '/workspace/climb-buddy-art/v2'
SW, SH, TOP = 320, 240, 20          # device screen, scene starts below the 20px status bar
FONT = '/usr/share/fonts/truetype/sand-box/google/Pixelify Sans/PixelifySans-VariableFont_wght.ttf'
NAMES = {'gecko': 'Dusty', 'goat': 'Kip', 'boulder': 'Crag', 'monkey': 'Momo'}
HAPPY = {'sad': 20, 'okay': 50, 'happy': 80, 'send': 90}

# Scene layout in scene coords (320x180). (cx, feet_y) unless noted.
LAYOUT = {
    'gecko':   dict(home=(160, 163), pace=(130, 200), climb=[(160, 163), (132, 152), (102, 136), (76, 124)],
                    top=(66, 122), facing=1),
    'goat':    dict(home=(170, 114), pace=(110, 250), climb=[(200, 114), (208, 100), (214, 86), (220, 76)],
                    top=(222, 76), facing=1),
    'boulder': dict(home=(95, 152), pace=(80, 120), climb=[(170, 150), (185, 118), (198, 90), (210, 66)],
                    top=(214, 64), facing=1),
    'monkey':  dict(home=(80, 143), pace=(70, 100), climb=[(84, 96), (72, 84), (62, 74), (78, 72), (98, 74)],
                    top=(112, 69), facing=1),
}

_cache = {}
C = 80  # sprite canvas size
def spr(ch, pose, flip=False):
    k = (ch, pose, flip)
    if k not in _cache:
        im = Image.open(f'{ROOT}/sprites/{ch}_{pose}.png')
        _cache[k] = im.transpose(Image.FLIP_LEFT_RIGHT) if flip else im
    return _cache[k]

def font(sz):
    f = ImageFont.truetype(FONT, sz)
    try: f.set_variation_by_name('Bold')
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
    nm = NAMES[ch]
    w = d.textlength(nm, font=f)
    d.text((SW - 6 - w, 3), nm, font=f, fill=(255, 214, 120))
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

def frames_for(ch, mood):
    """Yield (scene RGBA) frames, one per tick (~8 fps)."""
    L = LAYOUT[ch]
    bgname = {'sad': 'sad', 'okay': 'okay', 'happy': 'happy', 'send': 'happy'}[mood]
    bg = Image.open(f'{ROOT}/backgrounds/{ch}_{bgname}.png').convert('RGBA')
    hx, hy = L['home']; a, b = L['pace']
    out = []
    if mood == 'happy':
        # bouncy pacing: hop every 4 ticks, walk across pace range and back, a heart pops now and then
        N = 32
        for t in range(N):
            s = bg.copy()
            ph = t / N
            x = a + (b - a) * (0.5 - 0.5 * math.cos(2 * math.pi * ph))
            moving_right = math.sin(2 * math.pi * ph) > 0
            flip = not moving_right if ch in ('gecko', 'goat') else False
            hop = abs(math.sin(math.pi * (t % 4) / 4)) * 7
            pose = 'happy_hop' if t % 4 in (1, 2) else 'happy'
            if ch in ('monkey', 'boulder'):  # frontal characters bounce in place-ish
                x = hx + 10 * math.sin(2 * math.pi * ph)
            place(s, ch, pose, x, hy - hop, flip)
            if 8 <= t % 16 <= 13:
                heart(s, int(x) + 12, int(hy - 68 - (t % 16 - 8) * 2), 255 - (t % 16 - 8) * 30)
            out.append(s)
    elif mood == 'okay':
        N = 32
        for t in range(N):
            s = bg.copy()
            if ch == 'goat':   # slow walk along the ledge
                ph = t / N
                x = a + 20 + (b - a - 40) * (0.5 - 0.5 * math.cos(2 * math.pi * ph))
                flip = math.sin(2 * math.pi * ph) <= 0
                pose = 'okay' if (t // 2) % 2 == 0 else 'okay_alt'
                place(s, ch, pose, x, hy, flip)
            else:
                alt = {'gecko': t % 16 in (12, 13), 'boulder': 18 <= t <= 27, 'monkey': t >= 16}[ch]
                breathe = 1 if (t // 4) % 2 else 0
                place(s, ch, 'okay_alt' if alt else 'okay', hx, hy + (0 if alt else breathe * 0))
                if ch != 'monkey' and not alt and breathe:
                    pass
            out.append(s)
    elif mood == 'sad':
        N = 32
        for t in range(N):
            s = bg.copy()
            pose = 'sad' if t < 20 else 'sad_alt'
            sag = 1 if (t // 6) % 2 else 0
            place(s, ch, pose, hx, hy + sag)
            rain(s, t)
            out.append(s)
    else:  # send: climb along path, then celebrate with confetti
        pts = L['climb']
        nclimb = 14
        for t in range(nclimb):
            s = bg.copy()
            u = t / (nclimb - 1) * (len(pts) - 1)
            i = min(int(u), len(pts) - 2); f = u - i
            x = pts[i][0] + (pts[i + 1][0] - pts[i][0]) * f
            y = pts[i][1] + (pts[i + 1][1] - pts[i][1]) * f
            wob = 2 * math.sin(t * 1.7)
            flip = pts[-1][0] < pts[0][0] and ch in ('gecko', 'goat')
            if ch == 'monkey':
                place(s, ch, 'send_climb', x + wob, y, flip=False, top_anchor=True)
            else:
                place(s, ch, 'send_climb', x + wob, y, flip)
            out.append(s)
        tx, ty = L['top']
        for t in range(18):
            s = bg.copy()
            hop = abs(math.sin(math.pi * t / 6)) * 6
            place(s, ch, 'send_cheer', tx, ty - hop)
            confetti(s, tx, ty, t)
            out.append(s)
    return out

def to_screen(scene, ch, mood):
    scr = Image.new('RGBA', (SW, SH), (0, 0, 0, 255))
    scr.alpha_composite(scene, (0, TOP))
    ui(scr, ch, mood)
    return scr.convert('RGB')

def save_gif(frames, path, ms=125, scale=2):
    fr = [f.resize((SW * scale, SH * scale), Image.NEAREST) for f in frames]
    # one shared palette built from a mosaic of sampled frames -> small, flicker-free GIFs
    smp = fr[::max(1, len(fr) // 12)]
    mos = Image.new('RGB', (SW * scale, SH * scale * len(smp)))
    for i, f in enumerate(smp): mos.paste(f, (0, i * SH * scale))
    pal = mos.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    fr = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in fr]
    fr[0].save(path, save_all=True, append_images=fr[1:], duration=ms, loop=0, optimize=True)

def still(ch, mood):
    fr = frames_for(ch, mood)
    pick = {'sad': 3, 'okay': 0, 'happy': 3, 'send': len(fr) - 12}[mood]
    if ch in ('gecko', 'goat') and mood == 'happy': pick = 6
    return to_screen(fr[pick], ch, mood)

if __name__ == '__main__':
    moods = ['sad', 'okay', 'happy', 'send']
    chars = ['gecko', 'goat', 'boulder', 'monkey']
    for ch in chars:
        allf = []
        for m in moods:
            fr = [to_screen(f, ch, m) for f in frames_for(ch, m)]
            save_gif(fr, f'{ROOT}/gifs/{NAMES[ch].lower()}_{m}.gif')
            allf += fr
        save_gif(allf, f'{ROOT}/gifs/{NAMES[ch].lower()}_all.gif')
        print('gif', ch)
    # overview: 2x device scale, rows = characters, cols = moods
    Z = 2; cw, chh = SW * Z, SH * Z; pad = 16; lab = 44; rl = 40
    ov = Image.new('RGB', (pad + 4 * (cw + pad), lab + 4 * (chh + rl + pad)), (250, 248, 242))
    d = ImageDraw.Draw(ov); d.fontmode = '1'
    F = font(30)
    for c, m in enumerate(moods):
        d.text((pad + c * (cw + pad) + 4, 6), m.upper(), font=F, fill=(40, 40, 50))
    for r, ch in enumerate(chars):
        y = lab + r * (chh + rl + pad)
        d.text((pad + 4, y + 2), f'{NAMES[ch]} the {ch}', font=F, fill=(40, 40, 50))
        for c, m in enumerate(moods):
            ov.paste(still(ch, m).resize((cw, chh), Image.NEAREST), (pad + c * (cw + pad), y + rl))
    ov.save(f'{ROOT}/overview.png')
    ov.resize((ov.width // 3, ov.height // 3), Image.LANCZOS).save(f'{ROOT}/work/overview_small.png')
    print('overview', ov.size)
