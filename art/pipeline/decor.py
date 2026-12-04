"""Hand-placed climbing details for Dusty's Indian Creek wall (v4): extra splitter cracks (wide offwidth, thin fingers, parallel pair,
branches), cams and nuts in the cracks, huecos and chalked holds."""
import numpy as np
COL = {'R': (222, 52, 52), 'B': (60, 118, 232), 'G': (246, 196, 40), 'P': (150, 70, 200), 'K': (34, 22, 20), 'S': (206, 206, 212),
       'chalk': (242, 238, 228), 'hole': (58, 24, 10), 'lip': (244, 160, 90),
       'crack': (50, 22, 9), 'crack_in': (96, 46, 18), 'crack_lit': (252, 168, 88)}
CAM = ["#.#.#", "##K##", ".#K#.", "..K..", "..S..", "..S..", ".YYY.", ".Y.Y.", "..Y.."]
SMALL = [".#.#.", "#####", "..K..", "..S..", ".YYY."]    # compact cam for thin cracks
SLING = {'R': 'G', 'B': 'G', 'G': 'R', 'P': 'G'}

# crack paths: (x0, y0, x1, y1, width) straight-ish with a deterministic wobble
CRACKS = [
  (96, 158, 98, 84, 5),      # wide offwidth, left
  (127, 156, 124, 92, 2),    # parallel finger pair
  (133, 156, 135, 96, 1),
  (184, 156, 186, 100, 2),   # thin crack right of the main splitter
  (208, 158, 207, 96, 2),    # hand crack
  (262, 158, 260, 110, 3),   # far right fist crack
]
BRANCHES = [  # (x0,y0,x1,y1,w) diagonal branches
  (160, 104, 146, 74, 2),    # branching off the main splitter, up-left
  (207, 118, 232, 84, 1),    # finger branch off the medium crack
  (97, 112, 84, 90, 2),      # offwidth side branch
]
CAMS = [  # (x, y_top, colour, size)
  (160, 80, 'R', CAM), (160, 99, 'B', CAM), (160, 133, 'G', CAM), (160, 151, 'P', CAM),
  (97, 92, 'G', CAM), (97, 117, 'R', CAM), (97, 141, 'B', CAM),
  (207, 107, 'P', SMALL), (207, 130, 'R', SMALL), (207, 147, 'G', SMALL),
  (261, 122, 'B', SMALL), (261, 144, 'G', SMALL),
  (185, 118, 'G', SMALL), (185, 140, 'R', SMALL),
  (125, 106, 'R', SMALL), (125, 132, 'B', SMALL),
  (150, 90, 'G', SMALL), (222, 100, 'B', SMALL),
]

def draw(img, grade):
    img = img.copy(); names = list(COL)
    cols = dict(zip(names, [tuple(int(v) for v in c) for c in grade([COL[n] for n in names])]))
    H, W = img.shape[:2]
    def put(x, y, c):
        if 0 <= x < W and 0 <= y < H: img[int(y), int(x)] = cols[c]
    rng = np.random.default_rng(11)
    def shade(x, y, f):
        if 0 <= x < W and 0 <= y < H: img[int(y), int(x)] = img[int(y), int(x)] * f
    def crack(x0, y0, x1, y1, w):
        """A real-looking crack: dark slot with a lit lip on the sunny side, a lighter back wall, a soft shadow on the other side;
        wobbles, bulges and pinches out at the top."""
        n = int(max(abs(y1 - y0), abs(x1 - x0)))
        wob = 0.0
        for i in range(n + 1):
            t = i / max(n, 1); x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t
            if i % 4 == 0: wob = float(np.clip(wob + rng.integers(-1, 2) * 0.7, -1.6, 1.6))
            xc = int(round(x + wob))
            ww = w + (1 if (i // 9) % 4 == 1 else 0)                 # irregular width: occasional bulge
            if t > 0.7: ww = max(1, ww - int((t - 0.7) / 0.3 * ww))       # pinch out toward the top
            left = xc - ww // 2
            for k in range(ww): put(left + k, y, 'crack')
            if ww >= 2 and i % 3 != 2: put(left + ww - 1, y, 'crack_in')   # back wall catches a little light
            if t < 0.92 or i % 2 == 0: put(left - 1, y, 'crack_lit')        # lit lip
            shade(left + ww, y, 0.74); shade(left + ww + 1, y, 0.88)       # shadow cast on the wall to the right
            if ww >= 3 and i % 5 == 0: put(left - 2, y, 'crack_lit')
    # main splitter (drawn in the source art): add the same lit lip / back wall / cast shadow so it reads as a crack, not a pole
    for yy in range(70, 158):
        row = img[yy, 140:182].astype(float); dk = np.where(row.sum(1) < 140)[0]
        if len(dk) == 0: continue
        a, b = 140 + dk.min(), 140 + dk.max()
        put(a - 1, yy, 'crack_lit'); put(a - 2, yy, 'crack_lit') if yy % 2 == 0 else None
        if (yy // 3) % 2 == 0: put(b, yy, 'crack_in')
        shade(b + 1, yy, 0.72); shade(b + 2, yy, 0.86)
    for c in CRACKS: crack(*c)
    for c in BRANCHES: crack(*c)
    for (cx, cy, k, pat) in CAMS:
        for r, row in enumerate(pat):
            for c, ch in enumerate(row):
                if ch == '.': continue
                col = k if ch == '#' else (SLING[k] if ch == 'Y' else ch)
                put(cx - 2 + c, cy + r, col)
    for (x, y) in [(132, 94), (140, 112), (176, 84), (194, 122), (224, 112), (232, 96), (240, 124), (110, 86), (74, 120), (276, 126), (60, 100), (300, 118)]:
        put(x, y, 'lip'); put(x + 1, y, 'lip'); put(x - 1, y + 1, 'hole'); put(x, y + 1, 'hole'); put(x + 1, y + 1, 'hole'); put(x + 2, y + 1, 'hole'); put(x, y + 2, 'hole'); put(x + 1, y + 2, 'hole')
    for (x, y) in [(131, 91), (141, 109), (177, 81), (125, 127), (147, 120), (172, 104), (100, 90), (150, 92), (170, 130), (225, 109), (233, 93), (241, 121), (111, 83), (75, 117), (277, 123), (61, 97)]:
        put(x, y, 'chalk'); put(x + 1, y, 'chalk'); put(x, y + 1, 'chalk')
    return img
