"""New pose sets for v3 (Dusty cling, Momo hang). Re-uses the v2 palette so identity matches."""
import numpy as np, json, sys
sys.path.insert(0, '/workspace/climb-buddy-art/v7/pipeline')
from PIL import Image
from scipy import ndimage as ndi
import sprites as S
ROOT = '/workspace/climb-buddy-art/v7'
meta = json.load(open('/workspace/climb-buddy-art/v2/work/sprite_meta.json'))
SETS = {
  'gecko': ('gecko_cling_sheet', 0.255, ['cling', 'cling_reach_r', 'cling_reach_l', 'cling_jam', 'cling_sad', 'cling_slip', 'cling_topout', 'cling_wave']),
  'monkey': ('monkey_hang_sheet', 0.255, ['hang', 'hang_reach_r', 'hang_reach_l', 'hang_strain', 'hang_sad', 'hang_one', 'hang_happy', 'hang_topout']),
}
S.CANVAS = 80
for ch, (sheet, scale, poses) in SETS.items():
    pal = np.array(meta[ch]['palette'], float)
    ex = S.extract_all(np.array(Image.open(f'{ROOT}/gen/{sheet}.jpg').convert('RGB')))
    dark = pal[2:][S.lum(pal[2:]).argmin()]
    for pose, (rgb, fg) in zip(poses, ex):
        idx, A = S.mode_downscale(rgb, fg, scale, pal)
        idx, A, edge = S.cleanup(idx, A, pal)
        out = pal[np.clip(idx, 0, None)]
        el = S.lum(out); fix = edge & ((el > S.lum(dark) + 40) | (el < 25))
        out[fix] = out[fix] * 0.35 + dark * 0.65
        out = pal[S.nearest(out, pal)]
        h, w = A.shape
        assert w <= 80 and h <= 80, (ch, pose, w, h)
        img = np.zeros((80, 80, 4), np.uint8)
        ox, oy = (80 - w) // 2, 80 - h
        img[oy:oy + h, ox:ox + w] = np.dstack([out, A * 255]).astype(np.uint8)
        Image.fromarray(img, 'RGBA').save(f'{ROOT}/sprites/{ch}_{pose}.png')
        print(ch, pose, w, h)
