"""v5 Dusty: a few desert plants (sagebrush, juniper, cactus, prickly pear, yucca) around the base and on the ledges."""
import numpy as np
COL = {'s': (112, 120, 78), 'S': (154, 158, 108), 'j': (46, 76, 52), 'J': (78, 112, 68), 'k': (72, 98, 52), 'K': (118, 144, 78),
       'y': (96, 126, 66), 'Y': (152, 172, 100), 'w': (84, 54, 34), 'd': (44, 34, 24), 'f': (236, 96, 120)}
PAT = {
 'sage':  ["....SS.........", "..s.SsS.s......", ".sSssSsssSs....", "sssSsssSssssss.", ".dsssdsssdssd.."],
 'sage2': ["..sS....", ".ssSss.s", "sssSsssSs", ".dssdsd.."],
 'juniper': ["....J.....", "...jJj....", "..jJjjj...", "..jjJjj...", ".jJjjjjj..", ".jjjJjjJj.", "jjjJjjjjjj", "..jjwjjj..", ".....w....", ".....w...."],
 'cactus': ["..kKk.....", "..kKk..k..", "k.kKk.kKk.", "kKkKk.kKk.", "kKkkkkkKk.", ".kKkkkkk..", "...kKk....", "...kKk....", "...kkk....", "...kkk...."],
 'prickly': ["..kKk.kK..", ".kKkk.kKk.", ".kkkK.kkk.", "..kKkkkK..", ".kKkkkkkk.", "..kkkKkk.."],
 'yucca': ["Y..Y.Y..Y.", ".YyY.YyY..", "..yYyyYy..", "yyYyyyyYyy", "...yyYyy..", ".....w....", ".....w....", ".....w...."],
}
PLACE = [('sage', 62, 165), ('sage2', 26, 161), ('juniper', 108, 163), ('yucca', 196, 164), ('cactus', 232, 163), ('sage', 266, 169), ('prickly', 300, 165),
         ('juniper', 10, 170), ('yucca', 80, 160), ('sage2', 138, 168)]
LEDGE = [('sage2', 112, 102)]

def draw(img, gradefn):
    img = img.copy(); names = list(COL)
    cols = dict(zip(names, [np.array(c, float) for c in gradefn([COL[n] for n in names])]))
    H, W = img.shape[:2]
    for name, cx, fy in PLACE + LEDGE:
        pat = PAT[name]; h = len(pat); w = max(len(r) for r in pat)
        for r, row in enumerate(pat):
            for c, ch in enumerate(row):
                if ch == '.': continue
                x, y = cx - w // 2 + c, fy - h + r
                if 0 <= x < W and 0 <= y < H: img[y, x] = cols[ch]
    return img
