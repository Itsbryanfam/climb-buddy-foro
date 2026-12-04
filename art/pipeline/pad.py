"""Hand-drawn pixel-art Mad Rock Duo Pad (Lavender) lying open on the forest floor.
Colours/layout from the product photos in ref/: dusty lavender fabric, lighter piping, darker second panel,
black hook-and-loop trim along the front edge and right edge, black foam-side, white italic MAD ROCK wordmark top-left."""
import numpy as np

X0, YB, YF = 124, 132, 150        # left-front x, back edge y, front edge y of the top face (native 320x180)
W, SHEAR, THICK = 74, 14, 4        # top-face width, horizontal shear back->front, side thickness

GLYPH = {  # 5x5 caps, drawn italic
 'M': ["#...#", "##.##", "#.#.#", "#...#", "#...#"],
 'A': [".###.", "#...#", "#####", "#...#", "#...#"],
 'D': ["####.", "#...#", "#...#", "#...#", "####."],
 'R': ["####.", "#...#", "####.", "#..#.", "#...#"],
 'O': [".###.", "#...#", "#...#", "#...#", ".###."],
 'C': [".####", "#....", "#....", "#....", ".####"],
 'K': ["#..#.", "#.#..", "##...", "#.#..", "#..#."],
}
COL = {
 'lav': (150, 115, 150), 'lav_hi': (172, 140, 170), 'lav_dk': (116, 88, 118), 'lav_dk2': (98, 74, 102),
 'black': (38, 38, 42), 'black_hi': (66, 66, 72), 'white': (244, 240, 248), 'silver': (190, 190, 196),
}

def draw(img, grade):
    """Polygon-based redraw (v4): no multiplied-shadow pixels, so no off-palette halo. Everything uses the fixed COL palette."""
    from PIL import Image, ImageDraw
    names = list(COL) + ['outline', 'shadow']
    base = dict(COL, outline=(30, 24, 36), shadow=(34, 50, 28))
    cols = dict(zip(names, [tuple(int(v) for v in c) for c in grade([base[n] for n in names])]))
    im = Image.fromarray(np.asarray(img).astype(np.uint8)); d = ImageDraw.Draw(im)
    def xl(y): return X0 + round(SHEAR * (YF - y) / (YF - YB))
    R = X0 + W            # right edge at the front
    # ground shadow: one clean 2-row band under the front face
    d.rectangle([X0 + 3, YF + THICK + 1, R - 2, YF + THICK + 2], fill=cols['shadow'])
    # front face + right face (black foam walls), then top face on top
    d.rectangle([X0, YF, R, YF + THICK], fill=cols['black'])
    d.line([(X0, YF + THICK), (R, YF + THICK)], fill=cols['black_hi'])
    d.polygon([(R, YF), (R + SHEAR, YB), (R + SHEAR, YB + THICK), (R, YF + THICK)], fill=cols['black'])
    top = [(X0 + SHEAR, YB), (R + SHEAR - 1, YB), (R - 1, YF), (X0, YF)]
    d.polygon(top, fill=cols['lav'])
    split = int(W * 0.62)
    # darker right panel
    d.polygon([(X0 + SHEAR + split, YB), (R + SHEAR - 1, YB), (R - 1, YF), (X0 + split, YF)], fill=cols['lav_dk'])
    d.line([(X0 + SHEAR + split, YB), (X0 + split, YF)], fill=cols['lav_dk2'])          # crease
    d.line([(X0 + SHEAR, YB), (X0 + SHEAR + split - 1, YB)], fill=cols['lav_hi'])       # piped back edge
    d.line([(X0 + SHEAR, YB + 1), (X0, YF)], fill=cols['lav_hi'])                      # lit left edge
    d.line([(R + SHEAR - 1, YB), (R - 1, YF)], fill=cols['lav_dk2'])
    # hook-and-loop trim along the front edge and right edge
    d.rectangle([X0 + 2, YF - 2, R - 4, YF - 1], fill=cols['black'])
    d.line([(R + SHEAR - 6, YB + 3), (R - 6, YF - 3)], fill=cols['black']); d.line([(R + SHEAR - 5, YB + 3), (R - 5, YF - 3)], fill=cols['black'])
    # crisp outline around the whole silhouette
    d.line([(X0, YF), (X0 + SHEAR, YB), (R + SHEAR, YB), (R + SHEAR, YB + THICK), (R, YF + THICK), (X0, YF + THICK), (X0, YF)], fill=cols['outline'])
    d.line([(X0 + SHEAR, YB - 1), (R + SHEAR, YB - 1)], fill=cols['outline'])
    out = np.array(im)
    H, Wd = out.shape[:2]
    def put(x, y, c):
        if 0 <= x < Wd and 0 <= y < H: out[y, x] = cols[c]
    put(xl(YB + 1) + 3, YB + 1, 'silver'); put(xl(YB + 1) + 4, YB + 1, 'silver'); put(xl(YB + 2) + 3, YB + 2, 'silver')
    x = xl(YB + 4) + 5; y0 = YB + 4
    for ch in "MAD ROCK":
        if ch == ' ': x += 3; continue
        for r, row in enumerate(GLYPH[ch]):
            for c, v in enumerate(row):
                if v == '#': put(x + c + (4 - r) // 2 - 1, y0 + r, 'white')
        x += 6
    return out
