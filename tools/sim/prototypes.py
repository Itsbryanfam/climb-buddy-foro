#!/usr/bin/env python3
"""Turn climb-buddy.ino into a C++ file the way the Arduino builder does.

The builder declares every function defined in the sketch before the first
one, so a function can call another that is defined further down. A plain
C++ compiler does not do that, so this script adds the same declarations
after the last #include and keeps the line numbers with #line.

  python3 tools/sim/prototypes.py climb-buddy/climb-buddy.ino > sketch.cpp
"""

import re
import sys
from pathlib import Path

DEFINITION = re.compile(
    r"^(?!(?:if|for|while|switch|return|else)\b)"
    r"([A-Za-z_][\w:<>]*(?:\s*[\*&])?(?:\s+[A-Za-z_][\w:<>]*)*?(?:\s*[\*&])?)"
    r"\s+([A-Za-z_]\w*)\s*\(([^;{}()]*)\)\s*\{\s*$"
)


def main():
    path = Path(sys.argv[1]).resolve()
    lines = path.read_text().splitlines()
    last_include = max((i for i, line in enumerate(lines) if line.startswith("#include")), default=-1)
    prototypes = []
    for line in lines:
        match = DEFINITION.match(line)
        if match:
            ret, name, args = match.groups()
            args = re.sub(r"\s*=\s*[^,]+", "", args)
            prototypes.append("%s %s(%s);" % (ret.strip(), name, args.strip()))
    out = []
    out.extend(lines[: last_include + 1])
    out.extend(prototypes)
    out.append('#line %d "%s"' % (last_include + 2, path))
    out.extend(lines[last_include + 1:])
    print("\n".join(out))


if __name__ == "__main__":
    main()
