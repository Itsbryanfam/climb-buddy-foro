"""v5: extra pine-dotted ledges, flakes and cracks on Half Dome's sheer face so Kip has a zig-zag route ledge to ledge."""
import numpy as np
COL = {'lip': (232, 220, 202), 'top': (200, 186, 168), 'body': (160, 148, 136), 'under': (104, 94, 90), 'deep': (66, 58, 60),
       'grass': (120, 146, 46), 'grass2': (80, 108, 38), 'pine': (36, 74, 44), 'pine2': (56, 98, 52), 'trunk': (70, 50, 36),
       'crack': (70, 62, 64), 'crack_lit': (226, 214, 196), 'flake': (214, 200, 182)}
# (x_center, y_surface, width): the row y is the first stone row; characters stand with feet at y
NEW = [(179, 104, 22), (180, 77, 22), (177, 53, 18)]
# (x0, y0, x1, y1): thin cracks / seams linking ledges; drawn as dark slot + lit edge
CRACKS = [(172, 105, 168, 119), (176, 78, 173, 91), (172, 54, 168, 64), (163, 44, 166, 62), (150, 64, 153, 86), (156, 91, 160, 103), (164, 123, 160, 114)]
FLAKES = [(148, 52, 7), (163, 70, 6), (150, 98, 8), (168, 112, 6), (160, 36, 5)]

def draw(img, grade):
    img = img.copy(); names = list(COL)
    cols = dict(zip(names, [tuple(int(v) for v in c) for c in grade([COL[n] for n in names])]))
    H, W = img.shape[:2]
    def put(x, y, c):
        if 0 <= x < W and 0 <= y < H: img[int(y), int(x)] = cols[c]
    rng = np.random.default_rng(5)
    for (x0, y0, x1, y1) in CRACKS:
        n = max(abs(y1 - y0), abs(x1 - x0))
        for i in range(n + 1):
            t = i / max(n, 1); x = int(round(x0 + (x1 - x0) * t + (1 if i % 7 == 3 else 0))); y = int(round(y0 + (y1 - y0) * t))
            put(x, y, 'crack'); put(x + 1, y, 'crack_lit') if i % 2 == 0 else None
    for (fx, fy, w) in FLAKES:   # lit flake: a short bright ledge-edge with a dark shadow under it
        for k in range(w):
            put(fx + k, fy, 'flake'); put(fx + k + 1, fy + 1, 'crack')
    for (cx, y, w) in NEW:
        x0 = cx - w // 2; x1 = x0 + w
        for x in range(x0, x1):
            put(x, y, 'lip'); put(x, y + 1, 'top')
            put(x, y + 2, 'body') if x0 < x < x1 - 1 else None
            put(x, y + 3, 'under') if x0 + 1 < x < x1 - 2 else None
            put(x, y + 4, 'deep') if x0 + 3 < x < x1 - 4 else None
        put(x0 - 1, y, 'under'); put(x1, y, 'under'); put(x0, y + 2, 'under'); put(x1 - 1, y + 2, 'under')
        for x in range(x0 + 2, x1 - 2):               # grass cushion
            if rng.random() < 0.8: put(x, y - 1, 'grass')
        for x in range(x0 + 3, x1 - 3, 3):
            if rng.random() < 0.55: put(x, y - 2, 'grass2')
        for px in rng.choice(np.arange(x0 + 3, x1 - 3), size=min(2, max(1, w // 9)), replace=False):   # tiny pines
            for j, wd in enumerate([0, 1, 1, 2]):
                for dx in range(-wd, wd + 1): put(px + dx, y - 5 + j, 'pine' if (j + dx) % 2 else 'pine2')
            put(px, y - 1, 'trunk')
    return img
