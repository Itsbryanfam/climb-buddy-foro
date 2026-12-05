#!/usr/bin/env bash
# Fail if climb-buddy/generated is stale: regenerate every header from the PNGs,
# the font, and blurbs.json in a scratch copy and compare with the committed files.
#
#   tools/check_generated.sh
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

cp -r "$root/tools" "$root/art" "$root/fonts" "$scratch/"
mkdir -p "$scratch/climb-buddy"
cp -r "$root/climb-buddy/generated" "$scratch/climb-buddy/"
python3 "$scratch/tools/convert_art.py" > /dev/null

if diff -rq "$root/climb-buddy/generated" "$scratch/climb-buddy/generated"; then
	echo "generated headers match the art"
else
	echo "climb-buddy/generated is stale: run python3 tools/convert_art.py and commit the result" >&2
	exit 1
fi
