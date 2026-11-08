#!/usr/bin/env bash
# ck-poison-sweep.sh WORKTREE [RUN-REGEX]: find code that reads entity or
# world state from the checkpoint objects instead of the typed fields.
#
# Replays every cached run that run-sweep.sh last found clean with
# `ck_poison=1` (tick_tape poisons the typed-backed checkpoint copies before
# each tick; a store rewrites them, so correct code is unaffected). A run
# that now diverges reads a stale copy somewhere; it is replayed again with
# the state log, whose first differing fields name the state the stale read
# produced. Output: one block per diverging run. Logs under
# ../out-ck-poison/<tree>/. POISON = a TR_CK_POISON_* mask (tick_sim.h;
# default 1 = everything; 59 leaves player items out). SKIP = regex of runs
# to leave out (default: the multi-day runs).
set -uo pipefail
W=$(cd "${1:?usage: ck-poison-sweep.sh WORKTREE [RUN-REGEX]}" && pwd)
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
JOBS=${JOBS:-20}
POISON=${POISON:-1}
SKIP=${SKIP:-^(v3-2day|v3-week|wl-hm-200k|wl-hm-30day|abort-2day)}
O=$(dirname "$W")/out-ck-poison/$(basename "$W")
ROWS=$(dirname "$W")/out-runsweep/$(basename "$W")/rows.tsv
rm -rf "$O"; mkdir -p "$O"
SECONDS=0
(cd "$W/hellstone" && make -j16 UV_PYTHON=true ../out/hellstone/tick_tape > "$O/build.log" 2>&1) \
	|| { echo "tick_tape build failed: $O/build.log" >&2; exit 3; }
[ -f "$ROWS" ] || { echo "no run-sweep rows at $ROWS; run scripts/run-sweep.sh first" >&2; exit 2; }
export W O POISON
one() {
	local r=$1 line sl
	"$W/scripts/tape-replay.sh" "$W" "$r" --set ck_poison="$POISON" > "$O/$r.log" 2>&1
	line=$(grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' "$O/$r.log" | cut -c1-120)
	case "$line" in PASS*) rm -f "$O/$r.log"; return;; esac
	sl="$O/$r.sl"
	STATELOG="$sl" "$W/scripts/tape-replay.sh" "$W" "$r" --set ck_poison="$POISON" > "$O/$r.sl.log" 2>&1
	{
		echo "== $r: $line"
		(cd "$W" && uv run -q --no-project --with zstandard python scripts/statelog.py diff \
			"${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev/runs/$r/statelog" "$sl" --max 1 --limit 6 2>&1 \
			| grep -v '_advancedShadows\|SeedArray' | head -8)
	} > "$O/$r.diff"
	rm -rf "$sl"
	cat "$O/$r.diff"
}
export -f one
awk -F'\t' '$1 == "clean" { print $2 }' "$ROWS" | grep -E "${2:-.}" | grep -vE "$SKIP" \
	| xargs -P "$JOBS" -I{} bash -c 'one "$1"' _ {} > "$O/report.txt"
echo "ck-poison-sweep $(basename "$W"): $(grep -c '^== ' "$O/report.txt") of $(awk -F'\t' '$1 == "clean"' "$ROWS" | grep -cE "${2:-.}") clean runs diverge with ck_poison=$POISON, ${SECONDS}s"
cat "$O/report.txt"
