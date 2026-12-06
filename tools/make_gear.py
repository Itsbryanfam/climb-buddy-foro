#!/usr/bin/env python3
"""Draw the gear each climber wears at each life stage, as small pixel-art PNGs.

  python3 tools/make_gear.py        writes art/gear/<animal>_<stage>.png and
                                    art/gear/anchors.json, then run
                                    tools/convert_art.py for the sketch's arrays

Each picture is a grid of letters below, one letter per pixel and "." for
none. They follow the painted sprites' style, with a dark outline and a base,
a shadow, and a highlight per color. Each anchor is the picture's own pixel
that sits on the head anchor of whatever frame the climber shows. A hat's
anchor sits a row or two up from its brim, so the hat looks worn, not
balanced. Gear is drawn facing right, the way most frames face, and mirrors
with the climber.

Stage 1 is SCRAMBLER, 2 SENDER, 3 CRUSHER, 4 LEGEND. A ROOKIE wears none.
Every LEGEND wears the same gold crown.
"""

import json
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    sys.exit("This script needs Pillow. Install it with: pip install pillow")

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "art" / "gear"

PALETTE = {
    "o": (24, 12, 8),
    "Y": (255, 210, 64),
    "y": (206, 140, 28),
    "L": (255, 244, 180),
    "R": (226, 56, 42),
    "r": (148, 28, 22),
    "Q": (255, 138, 108),
    "B": (56, 128, 222),
    "b": (30, 76, 158),
    "C": (150, 202, 250),
    "W": (250, 250, 246),
    "w": (190, 194, 204),
    "K": (220, 184, 124),
    "k": (160, 120, 70),
    "J": (244, 224, 172),
    "N": (150, 90, 44),
    "n": (94, 52, 22),
    "M": (200, 136, 76),
    "D": (28, 32, 44),
    "S": (150, 192, 232),
    "P": (248, 112, 152),
    "q": (192, 56, 98),
    "T": (36, 178, 168),
    "t": (18, 112, 108),
}

# animal: one (anchor, rows) per stage, SCRAMBLER first.
GEAR = {
    # Kip climbs big walls, so Kip plants summit flags in the red helmet.
    "goat": [
        ((0, 9), [
            "oo.....",
            "oLYoo..",
            "oYYYYoo",
            "oYYyyyo",
            "oyyoo..",
            "ooo....",
            "o......",
            "o......",
            "o......",
            "o......",
        ]),
        ((1, 13), [
            ".o........",
            "oLo.......",
            "oYyooooooo",
            ".oCBBYBBBo",
            ".oBYYYYYBo",
            ".oBBYYYBBo",
            ".oBBYbYBbo",
            ".obbbbbbbo",
            ".oooooooo.",
            ".o........",
            ".o........",
            ".o........",
            ".o........",
            ".o........",
        ]),
        ((1, 15), [
            ".o........",
            "oLo.......",
            "oYyooooooo",
            ".oCBBYBBBo",
            ".oBYYYYYBo",
            ".oBBYYYBBo",
            ".oBBYbYBbo",
            ".obbbbbbbo",
            ".oooooooo.",
            ".oQRoo....",
            ".oRRRRoo..",
            ".oRrrrro..",
            ".orroo....",
            ".ooo......",
            ".o........",
            ".o........",
        ]),
        ((4, 16), [
            "....o.........",
            "...oLo........",
            "...oYyooooooo.",
            "....oCBBYBBBo.",
            "....oBYYYYYBo.",
            "....oBBYYYBBo.",
            "....oBBYbYBbo.",
            "....obbbbbbbo.",
            "....oooooooo..",
            "....oQRoo.....",
            "....oRRRRoo...",
            "....oRrrrro...",
            "....orroo.....",
            ".o..oooo......",
            "oLooYooLo.....",
            "oYYYYYYYo.....",
            "oyRyRyRyo.....",
            "ooooooooo.....",
        ]),
    ],
    # Dusty climbs desert cracks, so Dusty dresses for the sun.
    "gecko": [
        ((7, 3), [
            ".oooooo.oooooo.",
            "oRRRRRRoRRRRRRo",
            "oRDDSDRRRDDSDRo",
            "oRDDDDRoRDDDDRo",
            ".oRRRRo.oRRRRo.",
            "..oooo...oooo..",
        ]),
        ((8, 5), [
            "....oooooooo....",
            "...oJJKKKKKko...",
            "...oKKKKKKKko...",
            "...oRRRRRRRro...",
            ".ooKKKKKKKKKkoo.",
            "oJKKKKKKKKKKKKko",
            ".ookkkkkkkkkkoo.",
            "...oooooooooo...",
        ]),
        ((10, 6), [
            "......oooooooo......",
            ".....oMNNNNNNno.....",
            ".....oNNNNNNNno.....",
            ".....oRRRRRRRro.....",
            "oo...oNNNNNNNno...oo",
            "oMo.oNNNNNNNNNno.oNo",
            "oMNNNNNNNNNNNNNNNNno",
            ".oonnnnnnnnnnnnnnoo.",
            "...oooooooooooooo...",
        ]),
        ((10, 6), [
            "......oooooooo......",
            ".....oLYYYYYYyo.....",
            ".....oYYYYYYYyo.....",
            ".....oRRYYRRRro.....",
            "oo...oYYYYYYYyo...oo",
            "oLo.oYYYYYYYYYyo.oYo",
            "oLYYYYYYYYYYYYYYYYyo",
            ".ooyyyyyyyyyyyyyyoo.",
            "...oooooooooooooo...",
        ]),
    ],
    # Craggy boulders, so Craggy keeps a beanie the blue of the chalk bag.
    "boulder": [
        ((7, 5), [
            "....oooooo....",
            "...oCBBBBBo...",
            "..oBBBBBBBbo..",
            ".oBBBBBBBBBbo.",
            ".obBbBbBbBbbo.",
            ".obBbBbBbBbbo.",
            "..oooooooooo..",
        ]),
        ((7, 8), [
            ".....oooo.....",
            "....oWWWwo....",
            "....oWWwwo....",
            "....oooooo....",
            "...oCBBBBBo...",
            "..oBBBBBBBbo..",
            ".oBBBBBBBBBbo.",
            ".obBbBbBbBbbo.",
            ".obBbBbBbBbbo.",
            "..oooooooooo..",
        ]),
        ((7, 8), [
            ".....oooo...ooo",
            "....oWWWwo.oMNo",
            "....oWWwwo.oNno",
            "....oooooo.oNo.",
            "...oCBBBBBoNno.",
            "..oBBBBBBBbono.",
            ".oBBBBBBBBBbo..",
            ".obBbBbBbBbbo..",
            ".obBbBbBbBbbo..",
            "..oooooooooo...",
        ]),
        ((7, 9), [
            "...o..o..o....",
            "..oLooYooLo...",
            "..oYYYYYYYo...",
            "..oyRyRyRyo...",
            "..ooooooooo...",
            "...oCBBBBBo...",
            "..oBBBBBBBbo..",
            ".oBBBBBBBBBbo.",
            ".obBbBbBbBbbo.",
            ".obBbBbBbBbbo.",
            "..oooooooooo..",
        ]),
    ],
    # Momo climbs jungle tufas, so Momo tucks flowers and feathers into the headband.
    "monkey": [
        ((0, 0), [
            "..............",
            ".......oo.oo..",
            "......oPPoPPo.",
            ".....oPPLPPPPo",
            ".....oPPPYPPqo",
            "......oPYYYPo.",
            ".....oPPPYPPqo",
            ".....oqPPPPqqo",
            "......oqqoqqo.",
            ".......oo.oo..",
        ]),
        ((0, 7), [
            "........o.....",
            ".......oTo....",
            ".......oTo....",
            ".......oTto...",
            ".......oTto...",
            "........oto...",
            "........oto...",
            "........oo....",
            ".......oo.oo..",
            "......oPPoPPo.",
            ".....oPPLPPPPo",
            ".....oPPPYPPqo",
            "......oPYYYPo.",
            ".....oPPPYPPqo",
            ".....oqPPPPqqo",
            "......oqqoqqo.",
            ".......oo.oo..",
        ]),
        ((0, 7), [
            ".........o....",
            "......o.oTo...",
            ".....oRooTo...",
            ".....oRooTto..",
            ".....oRroTto..",
            ".....oRrooto..",
            "......orooto..",
            "......orooo...",
            "......ooo.oo..",
            "......oPPoPPo.",
            ".....oPPLPPPPo",
            ".....oPPPYPPqo",
            "......oPYYYPo.",
            ".....oPPPYPPqo",
            ".....oqPPPPqqo",
            "......oqqoqqo.",
            ".......oo.oo..",
        ]),
        ((4, 7), [
            ".............o....",
            "..........o.oTo...",
            ".........oRooTo...",
            ".........oRooTto..",
            ".o..o..o.oRroTto..",
            "oLooYooLooRrooto..",
            "oYYYYYYYo.orooto..",
            "oyRyRyRyo.orooo...",
            "ooooooooo.ooo.oo..",
            "..........oPPoPPo.",
            ".........oPPLPPPPo",
            ".........oPPPYPPqo",
            "..........oPYYYPo.",
            ".........oPPPYPPqo",
            ".........oqPPPPqqo",
            "..........oqqoqqo.",
            "...........oo.oo..",
        ]),
    ],
}


def picture(rows):
    width = len(rows[0])
    image = Image.new("RGBA", (width, len(rows)), (0, 0, 0, 0))
    for y, row in enumerate(rows):
        if len(row) != width:
            sys.exit("row %d is %d wide, want %d: %r" % (y, len(row), width, row))
        for x, letter in enumerate(row):
            if letter != ".":
                image.putpixel((x, y), PALETTE[letter] + (255,))
    return image


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    anchors = {}
    for animal, stages in GEAR.items():
        for stage, (anchor, rows) in enumerate(stages, start=1):
            image = picture(rows)
            x, y = anchor
            if not (0 <= x < image.width and 0 <= y < image.height):
                sys.exit("%s stage %d: anchor %s is outside its %dx%d picture" % (animal, stage, anchor, image.width, image.height))
            name = "%s_%d" % (animal, stage)
            image.save(OUT / (name + ".png"))
            anchors[name] = [x, y]
    (OUT / "anchors.json").write_text(json.dumps(anchors, indent=2, sort_keys=True) + "\n")
    print("wrote %d pictures and anchors.json to %s" % (len(anchors), OUT.relative_to(ROOT)))


if __name__ == "__main__":
    main()
