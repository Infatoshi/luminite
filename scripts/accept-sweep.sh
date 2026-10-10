#!/usr/bin/env bash
# accept-sweep.sh WORKTREE OUT: replay every tick conf under
# WORKTREE/hellstone/tick/confs with that worktree's binaries.
#
# A conf with a `tape =` key is a tape replay (tape-e0, tape-e0-dense,
# tape-e1, tape-e3 play-1024): it runs on tick_tape, which replays the
# recorded input tick by tick and checks RNG draws, RNG state and digests
# against the oracle's tape.json. Every other conf (checkpoint pair, fixture
# phase) runs on tick_accept. Each job goes through slot.sh (machine-wide
# memory slots); JOBS (default 6) jobs at a time.
#
# OUT: one line per conf, sorted by conf: "PASS|FAIL TOOL CONF rc=N FIRST",
# FIRST being the tool's first PASS/FAIL/mismatch line. A conf passes only
# when the tool exits 0 and prints a PASS line. OUT.summary: counts per tool
# and every failure. OUT.logs/: the full output of each failing conf.
set -u
# TERM/INT (a stopped gate) take down every job this sweep started, not
# just the foreground pipeline: the pipelines run in the background and the
# script waits, so the trap fires at once.
sweep_killtree() { local c; for c in $(pgrep -P "$1"); do sweep_killtree "$c"; done; kill -TERM "$1" 2>/dev/null; }
trap 'trap - TERM INT; for c in $(pgrep -P $$); do sweep_killtree "$c"; done; exit 143' TERM INT
W=${1:?usage: accept-sweep.sh WORKTREE OUT}
OUT=${2:?usage: accept-sweep.sh WORKTREE OUT}
SLOT=${SLOT:-/home/infatoshi/dev/luminite/out/cs/statelog-dev/slot.sh}
JOBS=${JOBS:-6}
LOGS=$OUT.logs
rm -rf "$LOGS"
mkdir -p "$LOGS"
# Build both tools from WORKTREE first: a stale binary tests old code (the
# gate's tick_accept once dated from a day before the tree it passed).
# NO_BUILD=1 skips the build but then refuses a binary older than any
# hellstone source.
if [ -z "${NO_BUILD:-}" ]; then
	make -C "$W/hellstone" -j"${BUILD_JOBS:-32}" UV_PYTHON=true ../out/hellstone/tick_accept ../out/hellstone/tick_tape \
		> "$LOGS/build.log" 2>&1 || { echo "build failed (log $LOGS/build.log)" >&2; tail -5 "$LOGS/build.log" >&2; exit 2; }
fi
for t in tick_accept tick_tape; do
	[ -x "$W/out/hellstone/$t" ] || { echo "missing $W/out/hellstone/$t (make -C $W/hellstone ../out/hellstone/$t)" >&2; exit 2; }
	newer=$(find "$W/hellstone/src" "$W/hellstone/include" "$W/hellstone/tests" -newer "$W/out/hellstone/$t" -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' \) -print -quit)
	[ -z "$newer" ] || { echo "stale $W/out/hellstone/$t: $newer is newer (drop NO_BUILD)" >&2; exit 2; }
done
cd "$W/hellstone/tick/confs" || exit 2
export W SLOT LOGS

run_one() {
	local c=$1 n tool rc first r
	n=$(printf '%s' "$c" | tr / _)
	if grep -Eq '^[[:space:]]*tape[[:space:]]*=' "$c"; then tool=tick_tape; else tool=tick_accept; fi
	"$SLOT" "$W/out/hellstone/$tool" --conf "$PWD/$c" > "$LOGS/$n.log" 2>&1
	rc=$?
	first=$(grep -m1 -E '^(PASS|FAIL)|"mismatch"|error' "$LOGS/$n.log" | cut -c1-240)
	if [ "$rc" -eq 0 ] && grep -q '^PASS' "$LOGS/$n.log"; then
		r=PASS
		rm -f "$LOGS/$n.log"
	else
		r=FAIL
	fi
	echo "$r $tool $c rc=$rc $first"
}
export -f run_one

ls */*.conf | xargs -P "$JOBS" -I{} bash -c 'run_one "$1"' _ {} | sort -k3,3 > "$OUT" &
wait $!
{
	echo "accept: $(grep -c '^PASS' "$OUT") pass, $(grep -vc '^PASS' "$OUT") fail of $(wc -l < "$OUT")"
	for t in tick_accept tick_tape; do
		echo "  $t: $(grep -c "^PASS $t " "$OUT") pass, $(grep -c "^FAIL $t " "$OUT") fail"
	done
	grep -v '^PASS' "$OUT"
} > "$OUT.summary"
cat "$OUT.summary"
