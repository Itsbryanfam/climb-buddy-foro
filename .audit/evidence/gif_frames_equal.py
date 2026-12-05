#!/usr/bin/env python3
"""Compare every GIF in OLD_DIR with the same name in NEW_DIR, frame by frame.

  python3 /tmp/gif_frames_equal.py OLD_DIR NEW_DIR

Each frame is decoded twice: Pillow composites it to RGB (with its display
duration), and ffmpeg's GIF decoder writes an MD5 of each composited rgb24
frame. Both decodings of the old and new file must agree exactly.
"""

import hashlib
import subprocess
import sys
from pathlib import Path

from PIL import Image


def pillow_frames(path):
    frames = []
    with Image.open(path) as image:
        for i in range(image.n_frames):
            image.seek(i)
            frames.append((hashlib.md5(image.convert("RGB").tobytes()).hexdigest(), image.info["duration"]))
    return frames


def ffmpeg_frames(path):
    out = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-fps_mode", "passthrough",
                          "-pix_fmt", "rgb24", "-f", "framemd5", "-"], check=True, capture_output=True, text=True).stdout
    return [(line.split(",")[2].strip(), line.split(",")[-1].strip()) for line in out.splitlines()
            if line and not line.startswith("#")]


def main(old_dir, new_dir):
    old_total = new_total = 0
    failures = 0
    for old in sorted(Path(old_dir).glob("*.gif")):
        new = Path(new_dir) / old.name
        a, b = pillow_frames(old), pillow_frames(new)
        fa, fb = ffmpeg_frames(old), ffmpeg_frames(new)
        same = a == b and fa == fb and len(fa) == len(a)
        failures += not same
        old_total += old.stat().st_size
        new_total += new.stat().st_size
        print("%-20s %4d frames %8d -> %8d bytes  %s" % (old.name, len(a), old.stat().st_size, new.stat().st_size,
                                                         "same" if same else "DIFFER"))
    print("total %d -> %d bytes (%.1f%% smaller), %d files differ"
          % (old_total, new_total, 100.0 * (old_total - new_total) / old_total, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
