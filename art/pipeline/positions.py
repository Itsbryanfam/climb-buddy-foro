import sys, json; sys.path.insert(0, '/workspace/climb-buddy-art/v7/pipeline')
import compose3 as C
from PIL import Image, ImageDraw
ROOT = C.ROOT
POS = {  # which pose to show at each named position
 'gecko':   [('stand', 'okay', 'place'), ('mid', 'cling_reach_r', 'place'), ('top', 'send_cheer', 'place')],
 'goat':    [('stand', 'okay', 'place'), ('mid', 'scramble', 'place'), ('top', 'cheer2', 'place')],
 'boulder': [('stand', 'okay', 'place'), ('mid', 'send_climb', 'place'), ('top', 'send_cheer', 'place')],
 'monkey':  [('stand', 'okay_alt', 'place'), ('mid', 'hang_reach_r', 'hang'), ('top', 'send_cheer', 'place')],
}
def pt(ch, name):
    L = C.LAYOUT[ch]
    return L['top'] if name == 'top' else (L['stand'] if name == 'stand' else L['climb']['mid'])
Z = 2; pad = 14; lab = 36; cw, chh = C.SW * Z, C.SH * Z
ov = Image.new('RGB', (pad + 3 * (cw + pad), lab + 4 * (chh + pad + 30)), (250, 248, 242))
d = ImageDraw.Draw(ov); d.fontmode = '1'; F = C.font(26, 'Medium')
for c, t in enumerate(['STAND (idle)', 'MID-CLIMB', 'TOP (send)']): d.text((pad + c * (cw + pad) + 4, 4), t, font=F, fill=(40, 40, 50))
for r, ch in enumerate(['gecko', 'goat', 'boulder', 'monkey']):
    y = lab + r * (chh + pad + 30)
    d.text((pad + 4, y), C.NAMES[ch], font=F, fill=(40, 40, 50))
    for c, (nm, pose, kind) in enumerate(POS[ch]):
        s = C.bg_for(ch, 'happy'); x, fy = pt(ch, nm)
        (C.hang if kind == 'hang' else C.place)(s, ch, pose, x, fy)
        scr = C.to_screen(s, ch, 'happy').resize((cw, chh), Image.NEAREST)
        ov.paste(scr, (pad + c * (cw + pad), y + 30))
ov.save(f'{ROOT}/positions.png'); print(ov.size)

# layout.json for the firmware: scene coords (320x180); add TOP=20 to y for screen coords
out = {'scene_size': [320, 180], 'screen_size': [320, 240], 'scene_origin_on_screen': [0, 20],
       'sprite_canvas': [80, 80],
       'notes': 'place/feet coords: sprite is 80x80, drawn at (x-40, y-80) so (x,y) is bottom-centre of the canvas (feet). hang coords: (x,y) is the top of the raised fists; draw at (x-40, y - topOpaqueRow(sprite)) where topOpaqueRow is the first non-transparent row (see sprite_meta). All y values are scene coords; add 20 for screen y.',
       'characters': {}}
POSES = {
 'gecko': dict(idle='okay/okay_alt (blink)', happy='happy/happy_hop', sad='sad/sad_alt', attempt='cling,cling_reach_r,cling_reach_l,cling_jam,cling_slip', send='cling* up the crack -> cling_topout -> send_cheer on rim'),
 'goat': dict(idle='okay/okay_alt (walk)', happy='happy/happy_hop', sad='sad/sad_alt', attempt='crouch/leap/scramble/land hops to 2 ledges, slip, falls to low ledge, dazed shake', send='crouch,leap,scramble,land hop ledge to ledge (climb dict order base..top) -> cheer2 on top ledge'),
 'boulder': dict(idle='okay/okay_alt (chalk up)', happy='happy/happy_hop', sad='sad/sad_alt', attempt='send_climb hop on pad, slides off', send='send_climb up boulder -> send_cheer on top'),
 'monkey': dict(idle='okay_alt (sit) / okay', happy='happy/happy_hop', sad='sad_alt (sit) / sad', attempt='hang,hang_reach_r,hang_reach_l,hang_strain,hang_one,hang_sad', send='hang_* up the tufas -> hang_topout -> send_cheer on upper shelf'),
}
import numpy as np
for ch, L in C.LAYOUT.items():
    e = {'name': C.NAMES[ch], 'sprite_prefix': ch, 'background_prefix': ch, 'bg_scene': L['bg'],
         'stand': dict(x=L['stand'][0], y=L['stand'][1]), 'pace_x': list(L['pace']),
         'climb': {k: dict(x=v[0], y=v[1]) for k, v in L['climb'].items()},
         'top': dict(x=L['top'][0], y=L['top'][1]), 'poses': POSES[ch]}
    if ch == 'monkey': e['climb_anchor'] = 'y = fist (hand) height for hang_* sprites'
    if ch == 'gecko': e['climb_anchor'] = 'y = bottom of cling_* sprite (tail tip); crack centre x=160'
    out['characters'][ch] = e
json.dump(out, open(f'{ROOT}/layout.json', 'w'), indent=2)
