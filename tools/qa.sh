#!/usr/bin/env bash
# Run every check in the repo and print one line for each.
#
#   tools/qa.sh           every check, with the simulator under ASan and UBSan
#   tools/qa.sh --quick   no sanitizers and no Core2 builds
#
# The fuzz check plays 200 seeds of random touches, with thumbs resting on the
# bezel, spells left alone and clock jumps to evenings and nights, about 16
# device-hours.
# For a deeper run: python3 tools/sim/fuzz.py --seeds 1-3000 --seconds 120
#
# Each check writes its whole output to <check>.txt in /tmp/climb-buddy-checks
# followed by the checkout's path with dashes, as the FAIL lines show.
# The Core2 checks need arduino-cli (see README), on PATH or in ~/bin.
# Exits non-zero when any check fails.
set -uo pipefail

case "$*" in
"") quick="" ;;
--quick) quick=1 ;;
*)
	echo "usage: tools/qa.sh [--quick]" >&2
	exit 2
	;;
esac
root="$(cd "$(dirname "$0")/.." && pwd)"
# One folder per checkout, so checks in two worktrees can run at once.
logs="/tmp/climb-buddy-checks$(printf %s "$root" | tr / -)"
sanitize=$([ -z "$quick" ] && echo 1)
if ! command -v arduino-cli > /dev/null && [ -x "$HOME/bin/arduino-cli" ]; then
	PATH="$HOME/bin:$PATH"
fi
rm -rf "$logs"
mkdir -p "$logs"
cd "$root"

failed=0
check() {
	local name="$1" start=$SECONDS
	shift
	if "$@" > "$logs/$name.txt" 2>&1; then
		printf "PASS  %-14s %4ss\n" "$name" $((SECONDS - start))
	else
		printf "FAIL  %-14s %4ss  %s\n" "$name" $((SECONDS - start)) "$logs/$name.txt"
		failed=$((failed + 1))
	fi
}

check generated tools/check_generated.sh
check text-layout env SIM_SANITIZE=$sanitize python3 tools/check_text_layout.py
check acceptance env SIM_SANITIZE=$sanitize python3 tools/sim/qa.py --out "$logs/acceptance"
check redraw env SIM_SANITIZE=$sanitize python3 tools/sim/bench.py --parity --b-defs=-DCLIMB_BUDDY_FULL_REDRAW
check fuzz env SIM_SANITIZE=$sanitize python3 tools/sim/fuzz.py --seeds 1-200 --out "$logs/fuzz"
if [ -z "$quick" ]; then
	if command -v arduino-cli > /dev/null; then
		check core2 tools/compile.sh
		check core2-trace env DEFS=-DCLIMB_BUDDY_TRACE tools/compile.sh
		check core2-stack python3 tools/stack_report.py --max-used 50
	else
		echo "FAIL  core2           arduino-cli is not installed (see README), or run tools/qa.sh --quick"
		failed=$((failed + 1))
	fi
fi

if [ "$failed" -gt 0 ]; then
	echo "$failed failed"
	exit 1
fi
echo "all passed"
