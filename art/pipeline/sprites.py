"""Turn generated sprite sheets (4x2 grid on magenta) into clean native-res pixel sprites."""
import numpy as np, json, sys
from PIL import Image
from scipy import ndimage as ndi

ROOT = '/workspace/climb-buddy-art/v2'
POSES = ['happy', 'happy_hop', 'okay', 'okay_alt', 'sad', 'sad_alt', 'send_climb', 'send_cheer']
CHARS = {  # target height of the 'okay' pose in device pixels
    'gecko': 58, 'goat': 56, 'boulder': 54, 'monkey': 58,
}
CANVAS = 80
NCOL = 24

def key_mask(rgb):
    """True where the pixel is magenta background."""
    r, g, b = [rgb[..., i].astype(int) for i in range(3)]
    bg = np.array([230, 0, 108])
    d = np.sqrt(((rgb.astype(int) - bg) ** 2).sum(-1))
    cand = (d < 110) & (r > 140) & (g < 110) & (b > 40) & (r - g > 90)
    lab, n = ndi.label(cand)
    border = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
    keep = np.isin(lab, list(border))
    # enclosed pockets that are clearly pure background
    for i in range(1, n + 1):
        if i in border: continue
        m = lab == i
        if m.sum() > 30 and d[m].mean() < 45:
            keep |= m
    return keep

def cells(sheet):
    H, W = sheet.shape[:2]
    out = []
    for r in range(2):
        for c in range(4):
            out.append(sheet[r * H // 2:(r + 1) * H // 2, c * W // 4:(c + 1) * W // 4])
    return out

def extract(cell):
    bg = key_mask(cell)
    fg = ~bg
    fg = ndi.binary_opening(fg, iterations=1)
    lab, n = ndi.label(fg)
    sizes = ndi.sum(fg, lab, range(1, n + 1))
    keepl = [i + 1 for i, s in enumerate(sizes) if s > 60]
    fg = np.isin(lab, keepl)
    ys, xs = np.where(fg)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    return cell[y0:y1, x0:x1], fg[y0:y1, x0:x1]

def extract_all(sheet):
    bg = key_mask(sheet)
    fg = ndi.binary_opening(~bg, iterations=1)
    lab, n = ndi.label(fg)
    sizes = ndi.sum(fg, lab, range(1, n + 1))
    order = np.argsort(sizes)[::-1]
    big = [i + 1 for i in order[:8]]
    assert sizes[order[7]] > 5000, sizes[order[:9]]
    coms = ndi.center_of_mass(fg, lab, big)
    owner = {}
    for i in range(1, n + 1):
        if sizes[i - 1] < 40: continue
        if i in big: owner[i] = i; continue
        cy, cx = ndi.center_of_mass(fg, lab, i)
        j = min(range(8), key=lambda k: (coms[k][0] - cy) ** 2 + (coms[k][1] - cx) ** 2)
        if (coms[j][0] - cy) ** 2 + (coms[j][1] - cx) ** 2 < 170 ** 2: owner[i] = big[j]
    H = sheet.shape[0]
    bigs = sorted(range(8), key=lambda k: (coms[k][0] > H / 2, coms[k][1]))
    res = []
    for k in bigs:
        m = np.isin(lab, [i for i, o in owner.items() if o == big[k]])
        ys, xs = np.where(m)
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        res.append((sheet[y0:y1, x0:x1], m[y0:y1, x0:x1]))
    return res

def downscale(rgb, a, s):
    """Area-average with premultiplied alpha to scale s."""
    h, w = a.shape
    H, W = max(1, round(h * s)), max(1, round(w * s))
    rgba = np.dstack([rgb.astype(float) * a[..., None], a.astype(float)])
    ims = [Image.fromarray(rgba[..., i].astype(np.float32), 'F').resize((W, H), Image.BOX) for i in range(4)]
    arr = np.dstack([np.array(im) for im in ims])
    al = arr[..., 3]
    col = arr[..., :3] / np.maximum(al[..., None], 1e-6)
    return np.clip(col, 0, 255), al

def mc(px, n):
    im = Image.fromarray(px[None].astype(np.uint8)).quantize(n, method=Image.Quantize.MEDIANCUT)
    return np.array(im.getpalette()[:n * 3]).reshape(-1, 3).astype(float)

def build_palette(px):
    """Median-cut, but give saturated accent colours (helmet, chalk bag, headband, mouth) their own slots."""
    sat = px.max(1).astype(int) - px.min(1)
    acc = px[sat > 90]
    na = 8 if len(acc) > 200 else 0
    rest = mc(px, NCOL - na)
    if not na: return np.concatenate([[[250, 250, 246], [14, 14, 18]], rest])
    pal = np.concatenate([rest, mc(acc, na)])
    pal = np.concatenate([[[250, 250, 246], [14, 14, 18]], pal])
    # drop near-duplicates
    keep = []
    for c in pal:
        if all(((c - k) ** 2).sum() > 150 for k in keep): keep.append(c)
    return np.array(keep)

def mode_downscale(rgb, fg, s, pal):
    """Quantize hi-res to palette, then each output pixel takes the most common index in its block."""
    h, w = fg.shape
    H, W = max(1, round(h * s)), max(1, round(w * s))
    q = np.where(fg, nearest_chunked(rgb.astype(float), pal), len(pal))
    yb = np.linspace(0, h, H + 1).round().astype(int)
    xb = np.linspace(0, w, W + 1).round().astype(int)
    L = lum(pal)
    W8 = np.append(np.where((L > 225) | (L < 30), 2.2, 1.0), 1.0)
    idx = np.full((H, W), -1)
    for i in range(H):
        for j in range(W):
            blk = q[yb[i]:yb[i + 1], xb[j]:xb[j + 1]].ravel()
            cnt = np.bincount(blk, weights=W8[blk], minlength=len(pal) + 1)
            if cnt[len(pal)] > cnt.sum() * 0.5: continue
            cnt[len(pal)] = 0
            idx[i, j] = cnt.argmax()
    return idx, idx >= 0

def nearest_chunked(col, pal):
    out = np.empty(col.shape[:2], int)
    for y in range(0, col.shape[0], 64):
        out[y:y + 64] = nearest(col[y:y + 64], pal)
    return out

def lum(c): return 0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]

def nearest(col, pal):
    d = ((col[..., None, :] - pal[None, None]) ** 2).sum(-1)
    return d.argmin(-1)

def cleanup(idx, alpha, pal):
    """idx: palette index map, alpha: bool. Remove orphans, fill pinholes, enforce outline."""
    nb = ndi.convolve(alpha.astype(int), np.ones((3, 3), int), mode='constant') - alpha
    alpha = alpha & ~(nb <= 1)                     # orphan pixels
    alpha = alpha | (~alpha & (nb >= 7))          # pinholes
    # fill new pixels with neighbour mode colour
    for (y, x) in zip(*np.where(alpha & (idx < 0))):
        ys, xs = slice(max(0, y - 1), y + 2), slice(max(0, x - 1), x + 2)
        v = idx[ys, xs][idx[ys, xs] >= 0]
        idx[y, x] = np.bincount(v).argmax() if len(v) else 0
    # outline: opaque pixel touching transparent (4-neighbour) -> darkest palette colour
    er = ndi.binary_erosion(alpha, structure=[[0, 1, 0], [1, 1, 1], [0, 1, 0]], border_value=0)
    edge = alpha & ~er
    L = lum(pal)
    return idx, alpha, edge

def handfix(ch, pose, out, A):
    """Correct generation drift so identity stays consistent across frames."""
    if ch == 'boulder':
        # boulder hands should be stone grey, not skin-tan (drift in the cheer frame)
        r, g, b = out[..., 0], out[..., 1], out[..., 2]
        tan = A & (r > g + 18) & (g > b + 12) & (r > 120)
        if pose != 'send_cheer':
            tan &= False
        L = lum(out)[..., None]
        out[tan] = np.repeat(L[tan] * 0.9, 3, axis=1)
    return out

def main():
    meta = {}
    for ch, target in CHARS.items():
        sheet = np.array(Image.open(f'{ROOT}/gen/{ch}_sheet.jpg').convert('RGB'))
        ex = extract_all(sheet)
        s = target / ex[2][0].shape[0]
        # palette from all fg pixels (hi-res)
        allpx = np.concatenate([e[0][ndi.binary_erosion(e[1], iterations=2)] for e in ex])[::5]
        pal = build_palette(allpx)
        dark = pal[2:][lum(pal[2:]).argmin()]
        frames = {}
        for pose, (rgb, fg) in zip(POSES, ex):
            idx, A = mode_downscale(rgb, fg, s, pal)
            # blended edge pixels (partial alpha) -> outline colour
            idx, A, edge = cleanup(idx, A, pal)
            out = pal[np.clip(idx, 0, None)]
            # darken edge pixels toward outline colour unless already dark
            el = lum(out)
            fix = edge & ((el > lum(dark) + 40) | (el < 25))
            out[fix] = out[fix] * 0.35 + dark * 0.65
            out = pal[nearest(out, pal)]
            out = handfix(ch, pose, out, A)
            h, w = A.shape
            img = np.zeros((CANVAS, CANVAS, 4), np.uint8)
            ox, oy = (CANVAS - w) // 2, CANVAS - h
            if ox < 0 or oy < 0:
                print('WARN too big', ch, pose, w, h); ox, oy = max(ox, 0), max(oy, 0)
            sub = np.dstack([out, A * 255]).astype(np.uint8)[:CANVAS, :CANVAS]
            img[oy:oy + sub.shape[0], ox:ox + sub.shape[1]] = sub
            Image.fromarray(img, 'RGBA').save(f'{ROOT}/sprites/{ch}_{pose}.png')
            frames[pose] = [int(w), int(h)]
        meta[ch] = {'scale': s, 'frames': frames, 'palette': pal.astype(int).tolist()}
        print(ch, round(s, 3), frames)
    json.dump(meta, open(f'{ROOT}/work/sprite_meta.json', 'w'), indent=1)

if __name__ == '__main__':
    main()
