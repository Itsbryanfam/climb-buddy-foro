"""Replace Dusty's blue sky with a pixel-art sunset (ordered-dither banded gradient, low setting sun, tinted clouds)."""
import numpy as np
from scipy import ndimage as ndi

STOPS = {  # (y_native, rgb)
 'happy': [(0, (58, 38, 112)), (20, (122, 58, 140)), (36, (206, 84, 132)), (48, (246, 124, 98)), (60, (255, 182, 92)), (70, (255, 214, 130))],
 'okay':  [(0, (70, 52, 120)), (20, (126, 70, 140)), (36, (198, 96, 130)), (48, (236, 130, 104)), (60, (248, 178, 104)), (70, (250, 206, 138))],
 'sad':   [(0, (62, 62, 86)), (22, (92, 84, 110)), (40, (138, 106, 122)), (55, (172, 124, 118)), (70, (196, 148, 124))],
}
SUN = (202, 62)   # v5: moved left of the spire so the tower is silhouetted against the glow
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.5

def sky_mask(big):
    r, g, b = big[..., 0], big[..., 1], big[..., 2]
    rock = ndi.binary_opening(((r - b > 70) & (g < 170)) | (r + g + b < 210), iterations=1)
    sky = np.cumsum(rock, axis=0) == 0
    h, w = sky.shape
    m = sky.reshape(h // 4, 4, w // 4, 4).mean((1, 3)) >= 0.5
    return m

def apply(img, big, mood, gradefn):
    img = img.astype(float).copy()
    H, W = img.shape[:2]
    m = sky_mask(big)
    r, g, b = img[..., 0], img[..., 1], img[..., 2]
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    sat = img.max(-1) - img.min(-1)
    # fringe: blue-ish pixels hugging the mask edge go into the sky as well, so no blue halo is left on the rim
    near = ndi.binary_dilation(m, iterations=2) & ~m
    m = m | (near & (b > r - 15))
    cloud = m & (sat < 75) & (lum > 160) & (b > r - 5)
    stops = STOPS[mood]
    ys = np.array([s[0] for s in stops]); cs = np.array([gradefn([s[1]])[0] for s in stops], float)
    y = np.arange(H)
    grad = np.stack([np.interp(y, ys, cs[:, i]) for i in range(3)], 1)          # per-row colour
    K = 11
    # quantise to K steps along the gradient with ordered dither -> banded pixel-art sky
    t = np.clip(y / ys[-1], 0, 1)
    pos = t[:, None] * (K - 1) + BAYER[np.arange(H)[:, None] % 4, np.arange(W)[None, :] % 4]
    level = np.clip(np.round(pos), 0, K - 1).astype(int) / (K - 1)
    sky = np.stack([np.interp(level * ys[-1], ys, cs[:, i]) for i in range(3)], -1)
    out = img.copy(); out[m] = sky[m]
    # setting sun (clipped by the rim) with two glow rings
    if mood != 'sad':
        cx, cy = SUN
        yy, xx = np.mgrid[0:H, 0:W]; d = np.hypot(xx - cx, yy - cy)
        glow2 = gradefn([(255, 160, 100)])[0]; glow1 = gradefn([(255, 206, 120)])[0]; disc = gradefn([(255, 244, 190)])[0]; core = gradefn([(255, 252, 226)])[0]
        for rad, col in [(22, glow2), (16, glow1)]:
            mm = m & (d <= rad) & (((xx + yy) % 2 == 0) | (d <= rad - 3))
            out[mm] = np.array(col) * 0.55 + out[mm] * 0.45
        out[m & (d <= 10)] = disc; out[m & (d <= 5)] = core
    yy, xx = np.mgrid[0:H, 0:W]
    # clouds: keep the original silhouettes, tint them by the light
    if mood == 'sad':
        cc = np.array(gradefn([(116, 112, 138)])[0]); sh = np.array(gradefn([(88, 84, 110)])[0])
    else:
        cc = np.array(gradefn([(255, 168, 150)])[0]); sh = np.array(gradefn([(196, 96, 130)])[0])
    f = np.clip((lum - 160) / 95, 0, 1)[..., None]
    out[cloud] = (sh * (1 - f) + cc * f)[cloud]
    if mood == 'sad':   # storm cloud banks: rows of overlapping puffs, lit on top, shaded underneath
        rng = np.random.default_rng(5)
        bank = np.zeros((H, W), bool)
        for row_y, n in [(8, 9), (22, 8), (36, 6)]:
            for _ in range(n):
                cx = rng.uniform(-10, W + 10); cy = row_y + rng.uniform(-4, 4); rr = rng.uniform(9, 17)
                for k in range(rng.integers(3, 6)):
                    ox = cx + rng.uniform(-22, 22); oy = cy + rng.uniform(-3, 4); r2 = rr * rng.uniform(0.55, 1.0)
                    bank |= (xx - ox) ** 2 + ((yy - oy) * 1.5) ** 2 < r2 ** 2
        bank &= m
        dark = np.array(gradefn([(76, 72, 96)])[0]); mid = np.array(gradefn([(98, 92, 118)])[0]); lite = np.array(gradefn([(128, 120, 146)])[0])
        up = bank & ~np.roll(bank, 2, axis=0); dn = bank & ~np.roll(bank, -2, axis=0)
        out[bank] = mid; out[up] = lite; out[dn] = dark
    return out.astype(np.uint8), m, sky
