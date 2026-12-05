#!/usr/bin/env bash
# Compile the sketch for the M5Stack Core2 from the command line and print its size.
#
#   tools/compile.sh                 the sketch in climb-buddy/
#   tools/compile.sh path/to/sketch  any copy of it
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
sketch="$(cd "${1:-$root/climb-buddy}" && pwd)"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT

# arduino-cli wants the folder name to match the .ino name.
mkdir -p "$build/climb-buddy"
cp -r "$sketch"/. "$build/climb-buddy/"
arduino-cli compile -b m5stack:esp32:m5stack_core2 --build-path "$build/out" "$build/climb-buddy"
