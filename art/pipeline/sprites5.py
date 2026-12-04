"""v5: Kip is drawn smaller (about 1/5 of the Half Dome face) from the original + new climbing sheets, same palette/identity."""
import numpy as np, json, sys
sys.path.insert(0, '/workspace/climb-buddy-art/v7/pipeline')
from PIL import Image
import sprites as S
ROOT = '/workspace/climb-buddy-art/v7'
meta = json.load(open('/workspace/climb-buddy-art/v2/work/sprite_meta.json'))['goat']
FACTOR = float(sys.argv[1]) if len(sys.argv) > 1 else 0.56
scale = meta['scale'] * FACTOR
pal = np.array(meta['palette'], float)
dark = pal[2:][S.lum(pal[2:]).argmin()]
SETS = {'goat_sheet': ['happy', 'happy_hop', 'okay', 'okay_alt', 'sad', 'sad_alt', 'send_climb', 'send_cheer'],
        'goat_climb_sheet': ['crouch', 'leap', 'scramble', 'scramble_alt', 'land', 'slip', 'cheer2', 'dazed']}
for sheet, poses in SETS.items():
    ex = S.extract_all(np.array(Image.open(f'{ROOT}/gen/{sheet}.jpg').convert('RGB')))
    for pose, (rgb, fg) in zip(poses, ex):
        idx, A = S.mode_downscale(rgb, fg, scale, pal)
        idx, A, edge = S.cleanup(idx, A, pal)
        out = pal[np.clip(idx, 0, None)]
        el = S.lum(out); fix = edge & ((el > S.lum(dark) + 40) | (el < 25))
        out[fix] = out[fix] * 0.35 + dark * 0.65
        out = pal[S.nearest(out, pal)]
        h, w = A.shape
        img = np.zeros((80, 80, 4), np.uint8)
        ox, oy = (80 - w) // 2, 80 - h
        img[oy:oy + h, ox:ox + w] = np.dstack([out, A * 255]).astype(np.uint8)
        Image.fromarray(img, 'RGBA').save(f'{ROOT}/sprites/goat_{pose}.png')
        print(pose, w, h)
