"""v6 Dusty: a worn, blended sandstone rim (no stair-step blocks or tiling seam) plus a
cluster of angular, flat-topped desert buttes against the sunset, replacing the rounded spire."""
import numpy as np
from scipy import ndimage as ndi

# Target silhouette, in scene y. The main crack (x 148-172) stays at the original rim (~67)
# so Dusty's send still tops out. Heights are a gentle undulation, not stacked boxes.
CPS = [
    (0, 55), (22, 52), (48, 54), (70, 60),
    (92, 68), (108, 66),          # shallow rounded saddle
    (128, 65), (148, 67), (160, 67), (176, 66),
    (200, 64), (228, 63), (260, 64), (290, 61), (319, 59),
]

# v7: natural eroded buttes (Monument Valley shape: sheer caprock on a sloped talus cone).
# Not rectangular terraces. Each entry is cap_y, cx, cap_half_width, cliff_bottom_y,
# base_y, base_half_width, top_slope (y change per px of x), seed.
BUTTES = [
    # short sunlit shoulder, left of the main butte, gap before the sun
    dict(cy=42, cx=224, cap_hw=8,  cliff_y=54, base_y=68, base_hw=13, slope=0.08, seed=3),
    # main butte: broad cap, tall cliff, wide debris skirt
    dict(cy=18, cx=262, cap_hw=17, cliff_y=44, base_y=68, base_hw=30, slope=-0.06, seed=7),
    # shorter companion on the right
    dict(cy=34, cx=306, cap_hw=10, cliff_y=50, base_y=68, base_hw=15, slope=0.10, seed=11),
]

MESA_COL = {
    'lit':   (248, 168, 128),
    'mid':   (214, 122, 112),
    'shade': (156, 84, 118),
    'dark':  (108, 56,  98),
    'top':   (250, 194, 148),
    'lip':   (255, 220, 170),
    'band':  (176, 96, 108),
    'crack': (92, 48,  86),
    'talus': (214, 140, 122),
    'talus_s':(148, 82, 110),
}



def _cosine_target(cps, W):
    xs = np.array([c[0] for c in cps], float)
    ys = np.array([c[1] for c in cps], float)
    out = np.empty(W, float)
    for x in range(W):
        i = int(np.searchsorted(xs, x))
        if i <= 0:
            out[x] = ys[0]
        elif i >= len(xs):
            out[x] = ys[-1]
        else:
            t = (x - xs[i - 1]) / max(xs[i] - xs[i - 1], 1e-6)
            t = (1 - np.cos(np.clip(t, 0, 1) * np.pi)) / 2
            out[x] = ys[i - 1] * (1 - t) + ys[i] * t
    return out


def _worn_profile(cps, W, seed=4):
    """Follow the smooth target with irregular 4-8px runs and at most a 1px change per run.
    This reads as a worn sandstone skyline rather than a regular pixel staircase."""
    target = _cosine_target(cps, W)
    rng = np.random.default_rng(seed)
    out = np.empty(W, int)
    x, cur = 0, int(round(target[0]))
    while x < W:
        run = int(rng.integers(4, 9))
        med = int(round(np.median(target[x:min(x + run, W)])))
        if med > cur:
            cur += 1
        elif med < cur:
            cur -= 1
        out[x:x + run] = cur
        x += run
    return out[:W]


def _pal_of(img):
    return np.unique(img.reshape(-1, 3), axis=0).astype(float)


def _snap(cols, pal):
    flat = cols.reshape(-1, 3).astype(float)
    d = ((flat[:, None, :] - pal[None, :, :]) ** 2).sum(-1)
    return pal[d.argmin(-1)].reshape(cols.shape)


def _run_length(top, x):
    W = len(top)
    h, a, b = top[x], x, x
    while a > 0 and top[a - 1] == h:
        a -= 1
    while b < W - 1 and top[b + 1] == h:
        b += 1
    return b - a + 1


def _sample_body(img, x, src_lo, per, d, W):
    k = d % (2 * per)
    if k >= per:
        k = 2 * per - 1 - k
    sy = int(src_lo + k)
    pix = img[sy, x].astype(float)
    # only borrow when this is clearly a crack (near-black), so pillars stay in their column
    if pix.sum() < 120:
        for dx in (1, -1, 2, -2, 3, -3):
            xx = int(np.clip(x + dx, 0, W - 1))
            alt = img[sy, xx].astype(float)
            if alt.sum() > 200:
                return alt
    return pix


def _paint_mesas(img, m, mcols):
    """Draw eroded desert buttes: irregular cap, sheer fluted cliff, sloped talus skirt."""
    H, W = img.shape[:2]
    mesa = np.zeros((H, W), bool)

    def edge_noise(n, seed, amp=1):
        rng = np.random.default_rng(seed)
        out = np.zeros(n, int)
        i = 0
        while i < n:
            run = int(rng.integers(2, 6))
            out[i:i + run] = int(rng.choice([-amp, 0, 0, 0, 0, amp]))
            i += run
        return out

    def worn_top(xs, cy, slope, cx, seed):
        rng = np.random.default_rng(seed)
        ys = {}
        xlist = list(xs)
        i, cur = 0, 0
        while i < len(xlist):
            run = int(rng.integers(3, 6))
            cur = int(rng.choice([0, 0, 0, 1, -1])) if i > 2 else 0
            for x in xlist[i:i + run]:
                ys[x] = int(round(cy + slope * (x - cx))) + cur
            i += run
        return ys

    for bi, B in enumerate(BUTTES):
        cy, cx, cap_hw = B['cy'], B['cx'], B['cap_hw']
        cliff_y, base_y, base_hw = B['cliff_y'], B['base_y'], B['base_hw']
        slope, seed = B['slope'], B['seed']
        y0, y1 = max(cy - 3, 0), min(base_y, H)
        n = y1 - y0
        ch_l = edge_noise(n, seed, 1)
        ch_r = edge_noise(n, seed + 17, 1)
        ch_l2 = edge_noise(n, seed + 2, 2)
        ch_r2 = edge_noise(n, seed + 19, 2)
        # left/right edges per row
        left = np.zeros(n, int)
        right = np.zeros(n, int)
        for i, y in enumerate(range(y0, y1)):
            if y <= cliff_y:
                t = 0 if cliff_y == cy else (y - cy) / max(cliff_y - cy, 1)
                # very slight widen through the cliff, plus chips — still reads as sheer
                hw = cap_hw + t * 1.5
                dl, dr = ch_l[i], ch_r[i]
            else:
                t = (y - cliff_y) / max(base_y - cliff_y, 1)
                t = t * t * (3 - 2 * t)          # smoothstep flare of the debris cone
                # a little swell so the skirt isn't a perfect triangle
                hw = cap_hw + 1.5 + t * (base_hw - cap_hw - 1.5) + 1.2 * np.sin(t * 3.1 + seed) * t
                dl, dr = ch_l2[i], ch_r2[i]
            left[i]  = int(round(cx - hw + dl))
            right[i] = int(round(cx + hw + dr))
        # sloping, worn cap (not a ruler-straight or perfectly rectangular top)
        cap_xs = range(int(cx - cap_hw - 2), int(cx + cap_hw + 3))
        tops = worn_top(cap_xs, cy, slope, cx, seed + 3)
        # chip the cap corners down 1px so they aren't right angles
        if cap_xs:
            xs = list(cap_xs)
            for x in xs[:3] + xs[-3:]:
                if x in tops:
                    tops[x] = tops[x] + 1

        form = np.zeros((H, W), bool)
        for i, y in enumerate(range(y0, y1)):
            xa, xb = left[i], right[i]
            # above the local worn cap, skip
            for x in range(max(xa, 0), min(xb + 1, W)):
                ty = tops.get(x, cy)
                if y >= ty:
                    form[y, x] = True

        # vertical flute anchors (u in 0-1), wavy by 1px, not a regular column grid
        rng = np.random.default_rng(seed + 5)
        n_fl = 2 if cap_hw < 12 else 3
        flutes = [0.18 + 0.22 * k + float(rng.uniform(-0.04, 0.04)) for k in range(n_fl)]
        # broken wavy bedding, different phase per butte
        band0 = list(range(cy + 4, base_y - 1, int(rng.integers(5, 8))))
        phase = rng.uniform(0, 6)

        for y, x in zip(*np.where(form)):
            if not m[y, x]:
                continue
            # light/shadow from a stable cap-relative u so the skirt widening
            # doesn't shift the terminator and paint masonry-like stripes
            u = float(np.clip((x - (cx - cap_hw)) / max(2 * cap_hw, 1), 0, 1))
            in_talus = y > cliff_y + 1
            row = np.where(form[y])[0]
            x0, x1 = int(row.min()), int(row.max())
            span = max(x1 - x0, 1)
            if u < 0.28:
                c = mcols['talus'] if in_talus else mcols['lit']
            elif u < 0.55:
                c = (mcols['talus'] * 0.7 + mcols['mid'] * 0.3) if in_talus else mcols['mid']
            elif u < 0.80:
                c = mcols['talus_s'] if in_talus else mcols['shade']
            else:
                c = mcols['dark']
            # wavy, broken horizontal sediment bands
            for b in band0:
                by = int(round(b + 1.4 * np.sin(x / 5.5 + phase) + ((x * 3) // 7) % 2 - 0.5))
                if y == by and 0.10 < u < 0.86 and (x + b) % 3 != 0:
                    c = c * 0.82 + mcols['band'] * 0.18 if u <= 0.45 else c * 0.70 + mcols['band'] * 0.30
            # vertical fluting / cracks (wavy)
            for fu in flutes:
                fx = x0 + fu * span + 0.8 * np.sin((y + seed) / 4.0)
                if abs(x - fx) < 0.85 and (y + x) % 2 == 0 and u > 0.12:
                    c = mcols['crack'] if u > 0.35 else (c * 0.7 + mcols['crack'] * 0.3)
            # mottling: heavier on the talus so the skirt reads as loose scree
            h = 9 if in_talus else 13
            if (x * 13 + y * 7) % h == 0 and 0.12 < u < 0.9:
                c = c * 0.86 + mcols['dark'] * 0.14
            elif (x * 5 + y * 3) % 13 == 0 and u < 0.55:
                c = np.clip(c * 1.06 + np.array([8, 4, 2]), 0, 255)
            # worn lit lip on the cap only (the first 1-2 rows of this column)
            ty = tops.get(x, cy)
            if y == ty:
                c = mcols['lip'] if u < 0.72 else mcols['top']
            elif y == ty + 1 and not in_talus:
                c = mcols['top'] if u < 0.7 else c
            img[y, x] = c
            mesa[y, x] = True

        # slightly darker silhouette so it doesn't fray into the dithered sky;
        # the chips already make the outline irregular, so this is just a soft holdout
        er = ndi.binary_erosion(form, structure=np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]]), border_value=0)
        yy, xx = np.where((form & ~er) & m)
        for y, x in zip(yy, xx):
            if mesa[y, x]:
                img[y, x] = np.array(img[y, x], float) * 0.80 + mcols['dark'] * 0.20
    return mesa



def draw(img, m, skyfull, mood, gradefn):
    img = img.astype(float).copy()
    H, W = img.shape[:2]
    pal = _pal_of(img)
    mcols = dict(zip(MESA_COL, [np.array(c, float) for c in gradefn(list(MESA_COL.values()))]))
    rimy = np.argmax(~m, axis=0).astype(int)
    rimy[(~m).sum(0) == 0] = H
    top = _worn_profile(CPS, W)
    top = np.maximum(top, rimy - 5)
    top = np.clip(top, 0, H - 1)

    mesa = _paint_mesas(img, m, mcols)

    added = np.zeros((H, W), bool)
    for x in range(W):
        ry, ty = int(rimy[x]), int(top[x])
        src_lo = min(ry + 4, H - 20)
        src_hi = min(src_lo + 18, H - 12)
        per = max(src_hi - src_lo, 1)
        if ty < ry:
            body = img[min(src_lo + 4, H - 1), x].astype(float)
            body_l = 0.299 * body[0] + 0.587 * body[1] + 0.114 * body[2]
            # fill new rock above the old rim
            for y in range(ty, ry):
                d = ry - 1 - y
                pix = _sample_body(img, x, src_lo, per, max(d, 0), W)
                img[y, x] = pix
                added[y, x] = True
            # only overwrite the old BRIGHT lip (the horizontal seam), leave pillar tops intact
            for y in range(ry, min(ry + 5, H)):
                pix = img[y, x].astype(float)
                lum = 0.299 * pix[0] + 0.587 * pix[1] + 0.114 * pix[2]
                if lum > body_l + 22:
                    img[y, x] = _sample_body(img, x, src_lo, per, (y - ry + per // 3), W)
                    added[y, x] = True
        elif ty > ry:
            for y in range(ry, min(ty, H)):
                img[y, x] = skyfull[y, x]
                m[y, x] = True

    # worn lip: a clear highlight only on longer flats; short steps stay close to the wall colour
    # so a 1px stair does not read as a stacked box
    for x in range(W):
        ty = int(top[x])
        if ty >= H - 2:
            continue
        base = img[min(ty + 2, H - 1), x].astype(float)
        if base.sum() < 140:
            continue
        run = _run_length(top, x)
        if run >= 5:
            lip = np.clip(base * 1.12 + np.array([12, 6, 0]), 0, 255)
            mid = np.clip(base * 1.05 + np.array([5, 2, 0]), 0, 255)
        else:
            lip = np.clip(base * 1.05 + np.array([5, 2, 0]), 0, 255)
            mid = base
        img[ty, x] = lip
        if ty + 1 < H:
            img[ty + 1, x] = mid
        added[ty, x] = True
        added[min(ty + 1, H - 1), x] = True
        # 1px shade on a drop, to suggest a rounded worn corner rather than a brick
        if x + 1 < W and top[x + 1] - top[x] >= 1:
            yy = ty + 1
            if yy < H:
                img[yy, x] = img[yy, x] * 0.86
                added[yy, x] = True

    wall_new = added & ~mesa
    if wall_new.any():
        img[wall_new] = _snap(img[wall_new], pal)

    # fringe cleanup
    is_rock = np.zeros((H, W), bool)
    for x in range(W):
        is_rock[int(top[x]):, x] = True
    is_rock |= mesa
    for x in range(W):
        if top[x] > rimy[x]:
            is_rock[int(rimy[x]):int(top[x]), x] = False
    up = np.roll(is_rock, 1, axis=0); up[0] = False
    down = np.roll(is_rock, -1, axis=0); down[-1] = True
    left = np.roll(is_rock, 1, axis=1); left[:, 0] = False
    right = np.roll(is_rock, -1, axis=1); right[:, -1] = False
    n4 = up.astype(int) + down.astype(int) + left.astype(int) + right.astype(int)
    stray = is_rock & (n4 <= 1)
    hole = (~is_rock) & (n4 >= 3) & (np.arange(H)[:, None] < 90)
    for y, x in zip(*np.where(stray)):
        img[y, x] = skyfull[y, x]
        is_rock[y, x] = False
    for y, x in zip(*np.where(hole)):
        for dy, dx in ((1, 0), (0, 1), (0, -1), (1, 1)):
            yy, xx = y + dy, x + dx
            if 0 <= yy < H and 0 <= xx < W and is_rock[yy, xx]:
                img[y, x] = img[yy, xx]
                is_rock[y, x] = True
                break

    return np.clip(img, 0, 255).astype(np.uint8)
