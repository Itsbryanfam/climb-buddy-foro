"""Generated habitat paintings -> 320x180 native pixel backgrounds, with happy / okay / sad grades."""
import numpy as np, colorsys
from PIL import Image, ImageFilter
from scipy import ndimage as ndi
import sys; sys.path.insert(0, '/workspace/climb-buddy-art/v2/pipeline')
from sprites import nearest_chunked, lum

ROOT = '/workspace/climb-buddy-art/v7'
W, H = 320, 180
NCOL = 32
CHARS = ['gecko', 'goat', 'boulder', 'monkey']
SRC = {'gecko': 'bg_gecko_v3', 'goat': 'bg_goat_hd5a', 'boulder': 'bg_boulder_nopad', 'monkey': 'bg_monkey_v4'}
SATMULT = {'monkey': 0.86}   # v4: mute Momo's wall a little (not grey)

def mode_resize(img, pal):
    a = np.array(img.convert('RGB')).astype(float)
    q = nearest_chunked(a, pal)
    h, w = q.shape
    yb = np.linspace(0, h, H + 1).round().astype(int); xb = np.linspace(0, w, W + 1).round().astype(int)
    out = np.zeros((H, W), int)
    for i in range(H):
        for j in range(W):
            out[i, j] = np.bincount(q[yb[i]:yb[i+1], xb[j]:xb[j+1]].ravel(), minlength=len(pal)).argmax()
    return out

def _mc(arr, n):
    im = Image.fromarray(arr.astype(np.uint8)).quantize(n, method=Image.Quantize.MEDIANCUT)
    return np.array(im.getpalette()[:n * 3]).reshape(-1, 3).astype(float)

def palette(arr, n, accents=10):
    """Median-cut base palette, plus accent slots for small but important colours
    (crash pad blue, sun yellow, flowers) that a plain median cut drops."""
    px = arr.reshape(-1, 3)
    base = _mc(px[None], n - accents)
    err = ((px[:, None, :] - base[None]) ** 2).sum(-1).min(1)
    poor = px[err > 500]
    if len(poor) < 50: return _mc(px[None], n)
    pal = np.concatenate([base, _mc(poor[None], accents)])
    # protect vivid, rare colours (blue crash pad in a green forest, red flowers) that still map badly
    # greedy: up to 4 times, add the colour of the worst-mapped vivid cluster
    sat = px.max(1) - px.min(1)
    for _ in range(4):
        err = ((px[:, None, :] - pal[None]) ** 2).sum(-1).min(1)
        vivid = (sat > 70) & (err > 1500)
        if vivid.sum() < 40: break
        seed = px[vivid][err[vivid].argmax()]
        near = px[vivid & (((px - seed) ** 2).sum(1) < 70 ** 2)]
        if len(near) < 40: sat[vivid & (((px - seed) ** 2).sum(1) < 70 ** 2)] = 0; continue
        pal = np.concatenate([pal, np.median(near, 0)[None]])
    return pal

def grade(rgb, sat, val, tint=(0, 0, 0)):
    hsv = np.array(Image.fromarray(rgb.astype(np.uint8)).convert('HSV')).astype(float)
    hsv[..., 1] = np.clip(hsv[..., 1] * sat, 0, 255)
    hsv[..., 2] = np.clip(hsv[..., 2] * val, 0, 255)
    out = np.array(Image.fromarray(hsv.astype(np.uint8), 'HSV').convert('RGB')).astype(float)
    return np.clip(out + np.array(tint), 0, 255)

SHIFT_DOWN = {}
COMPRESS = {'gecko': (472, 532)}   # rows of the 1280x720 source to cut out of the wall (keeps ledges), paired with a sky extension on top
SUNS = {'gecko': (1062, 138, 74), 'boulder': None, 'monkey': (125, 95, 78), 'goat': (226, 121, 64)}  # x, y, r in 1280x720

def remove_sun(rgb, ch):
    """Paint over the sun disc + rays with the surrounding sky so the sad sky is overcast."""
    if SUNS[ch] is None: return rgb
    cx, cy, r = SUNS[ch]
    yy, xx = np.mgrid[0:rgb.shape[0], 0:rgb.shape[1]]
    d = np.hypot(xx - cx, yy - cy)
    ring = (d > r) & (d < r + 25)
    out = rgb.copy()
    fill = np.median(rgb[ring], 0)
    out[d <= r] = fill
    return out

def remove_sun_old(rgb):
    """Paint the sun (and its glow) over with surrounding sky so sad skies are overcast."""
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    top = np.zeros(r.shape, bool); top[: int(r.shape[0] * 0.45)] = True
    sun = top & (r > 170) & (g > 150) & (b < 170) & (r > b + 40)
    sun = ndi.binary_dilation(sun, iterations=int(r.shape[0] * 0.035))
    out = rgb.copy()
    if sun.any():
        sky = rgb[top & ~sun & (b > r + 40)]
        fill = np.median(sky, 0) if len(sky) else np.array([150, 170, 190])
        out[sun] = fill
    return out

def storm_clouds(rgb, seed):
    """Overlay chunky dark pixel clouds across the top band."""
    rng = np.random.default_rng(seed)
    h, w = rgb.shape[:2]
    m = np.zeros((h, w), bool)
    yy, xx = np.mgrid[0:h, 0:w]
    for _ in range(14):
        cx, cy = rng.uniform(-20, w + 20), rng.uniform(-6, h * 0.16)
        rx, ry = rng.uniform(25, 55), rng.uniform(8, 16)
        m |= ((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2 < 1
    under = ndi.binary_erosion(m, iterations=3) ^ m
    out = rgb.copy()
    out[m] = out[m] * 0.25 + np.array([92, 98, 110]) * 0.75
    lower = m & ~np.roll(m, -3, axis=0)
    out[lower] = np.array([70, 76, 88])
    return out

def build(ch):
    src = Image.open(f'{ROOT}/gen/{SRC[ch]}.jpg').convert('RGB')
    big = np.array(src.resize((1280, 720))).astype(float)
    if ch in COMPRESS:  # shorten the wall so there is head-room above the rim for a standing character
        a, b = COMPRESS[ch]; k = b - a
        big = np.concatenate([np.repeat(big[:3].mean(0, keepdims=True), k, 0), big[:a], big[b:]])
    if ch in SHIFT_DOWN:  # extend sky at the top, crop the bottom, so the high perch has head-room
        k = SHIFT_DOWN[ch] * 4
        big = np.concatenate([np.repeat(big[:2].mean(0, keepdims=True), k, 0), big[:-k]])
    sm = SATMULT.get(ch, 1.0)
    GRADE = {'happy': (1.04 * sm, 1.03, (0, 0, 0)), 'okay': (0.86 * sm, 0.95, (-3, 0, 5)), 'sad': (0.30, 0.62, (-6, 0, 14))}
    variants = {
        'happy': grade(big, *GRADE['happy']),
        'okay': grade(big, *GRADE['okay']),
    }
    sad = remove_sun(big, ch)
    sad = grade(sad, *GRADE['sad'])
    variants['sad'] = sad
    res = {}
    for k, v in variants.items():
        pal = palette(v[::4, ::4], NCOL)
        idx = mode_resize(Image.fromarray(v.astype(np.uint8)), pal)
        img = pal[idx]
        if ch == 'boulder':
            import pad
            img = pad.draw(img, lambda c: grade(np.array(c, float).reshape(1, -1, 3), *GRADE[k]).reshape(-1, 3))
        if ch == 'goat':
            import ledges
            img = ledges.draw(img, lambda cs: grade(np.array(cs, float).reshape(1, -1, 3), *GRADE[k]).reshape(-1, 3))
        if ch == 'gecko':
            import sunset, decor
            gf = lambda c: grade(np.array(c, float).reshape(1, -1, 3), *GRADE[k]).reshape(-1, 3)
            img, _m, skyfull = sunset.apply(img, big, k, (lambda c: np.array(c, float)) if k == 'sad' else gf)
            import rim, plants
            img = rim.draw(img, _m, skyfull, k, gf)
            img = decor.draw(img, lambda c: grade(np.array(c, float).reshape(1, -1, 3), *GRADE[k]).reshape(-1, 3))
            img = plants.draw(img, lambda c: grade(np.array(c, float).reshape(1, -1, 3), *GRADE[k]).reshape(-1, 3))
        Image.fromarray(img.astype(np.uint8)).save(f'{ROOT}/backgrounds/{ch}_{k}.png')
        res[k] = img
    return res

if __name__ == '__main__':
    for ch in CHARS:
        build(ch); print(ch)
    sheet = Image.new('RGB', (W * 3 * 2, H * 4 * 2))
    for r, ch in enumerate(CHARS):
        for c, k in enumerate(['sad', 'okay', 'happy']):
            sheet.paste(Image.open(f'{ROOT}/backgrounds/{ch}_{k}.png').resize((W*2, H*2), Image.NEAREST), (c * W * 2, r * H * 2))
    sheet.save(f'{ROOT}/work/bg_contact.png')
