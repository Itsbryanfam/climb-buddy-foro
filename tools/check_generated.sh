#!/usr/bin/env bash
# Fail if the generated art is stale: rebuild climb-buddy/generated and art/ui
# from the PNGs, the font, and blurbs.json into empty folders in a scratch copy
# and compare with the committed files, so a leftover file fails too.
#
#   tools/check_generated.sh
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

mkdir -p "$scratch/tools" "$scratch/climb-buddy/generated"
cp "$root"/tools/{convert_art.py,make_ui.py,font_to_gfx.py} "$scratch/tools/"
cp -r "$root/art" "$root/fonts" "$scratch/"
rm -rf "$scratch/art/ui"
python3 "$scratch/tools/convert_art.py" > /dev/null

stale=0
for dir in climb-buddy/generated art/ui; do
	diff -rq "$root/$dir" "$scratch/$dir" || stale=1
done
if [ "$stale" = 1 ]; then
	echo "generated art is stale: run python3 tools/convert_art.py and commit climb-buddy/generated and art/ui" >&2
	exit 1
fi
echo "generated art matches its sources"
