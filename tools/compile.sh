#!/usr/bin/env bash
# Compile the sketch for the M5Stack Core2 from the command line and print its size.
#
#   tools/compile.sh                 the sketch in climb-buddy/
#   tools/compile.sh path/to/sketch  any copy of it
#
# Needs arduino-cli with the board package and library from the README:
#   arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
#   arduino-cli core update-index && arduino-cli core install m5stack:esp32
#   arduino-cli lib install M5Unified
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
sketch="$(cd "${1:-$root/climb-buddy}" && pwd)"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT

# arduino-cli wants the folder name to match the .ino name.
mkdir -p "$build/climb-buddy"
cp -r "$sketch"/. "$build/climb-buddy/"
arduino-cli compile -b m5stack:esp32:m5stack_core2 --build-path "$build/out" "$build/climb-buddy"
