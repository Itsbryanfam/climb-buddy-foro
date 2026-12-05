#!/usr/bin/env bash
# Build the host simulator for a climb-buddy sketch.
#
#   tools/sim/build.sh                 the sketch in climb-buddy/
#   tools/sim/build.sh path/to/sketch  any copy of it, such as an old commit
#
# M5GFX and M5Unified are fetched once at the pinned commits below into
# tools/sim/build/deps. The binary is tools/sim/build/sim, or
# tools/sim/build/<name>/sim when SIM_NAME=<name> is set.
#
# SIM_SANITIZE=1 builds M5GFX, the sketch, and the harness with AddressSanitizer
# and UndefinedBehaviorSanitizer. The sim then stops with a report at the first
# out-of-bounds access, use after free, or undefined operation, including reads
# M5GFX makes from a sprite the sketch passed it.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
sketch="$(cd "${1:-$root/climb-buddy}" && pwd)"
build="$here/build"
deps="$build/deps"
out="$build${SIM_NAME:+/$SIM_NAME}"

# M5GFX 0.3.1 and the M5Unified commit that matches it.
M5GFX_REV=504242a08f9f0518455596316cd83e92c66aeb10
M5UNIFIED_REV=fb20bf98cf73416bf15e004cd4b2237972900f7d

fetch() {
	local name="$1" url="$2" rev="$3"
	if [ ! -d "$deps/$name/.git" ]; then
		mkdir -p "$deps"
		git clone --quiet "$url" "$deps/$name"
	fi
	if [ "$(git -C "$deps/$name" rev-parse HEAD)" != "$rev" ]; then
		git -C "$deps/$name" fetch --quiet origin "$rev" 2>/dev/null || git -C "$deps/$name" fetch --quiet origin
		git -C "$deps/$name" checkout --quiet "$rev"
	fi
}

fetch M5GFX https://github.com/m5stack/M5GFX.git "$M5GFX_REV"
fetch M5Unified https://github.com/m5stack/M5Unified.git "$M5UNIFIED_REV"

CXX="${CXX:-g++}"
CC="${CC:-gcc}"
flags=(-O2 -g -DLGFX_LINUX_FB -I"$here/shim" -I"$deps/M5GFX/src" -I"$deps/M5Unified/src" -w)
variant=""
if [ -n "${SIM_SANITIZE:-}" ] && [ "$SIM_SANITIZE" != 0 ]; then
	flags+=(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
	variant="-sanitized"
fi

lib="$build/libm5gfx$variant.a"
if [ ! -f "$lib" ]; then
	objs="$build/obj$variant"
	mkdir -p "$objs"
	for src in "$deps"/M5GFX/src/lgfx/v1/*.cpp; do
		exempt=()
		# This file compiles Panel_FrameBufferBase.inl, which binds references to
		# fields of a #pragma pack(1) rectangle, so the alignment check fires on
		# every frame. Every other file, the sketch, and the harness keep it.
		if [ -n "$variant" ] && [ "$(basename "$src")" = lgfx_v1_platforms.cpp ]; then
			exempt=(-fno-sanitize=alignment)
		fi
		"$CXX" -std=c++17 "${flags[@]}" "${exempt[@]}" -c "$src" -o "$objs/$(basename "$src").o" &
	done
	for src in "$deps"/M5GFX/src/lgfx/utility/*.c "$deps"/M5GFX/src/lgfx/Fonts/*/*.c; do
		"$CC" "${flags[@]}" -c "$src" -o "$objs/$(basename "$src").o" &
	done
	wait
	ar rcs "$lib" "$objs"/*.o
fi

mkdir -p "$out"
python3 "$here/prototypes.py" "$sketch/climb-buddy.ino" > "$out/sketch.cpp"
"$CXX" -std=c++17 "${flags[@]}" ${SIM_DEFS:-} -I"$sketch" -I"$out" "$here/sim.cpp" "$lib" -o "$out/sim"
echo "built $out/sim from $sketch"
