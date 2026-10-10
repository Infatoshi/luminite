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
	# With NO_BUILD, a binary is stale when a file its tick objects were
	# compiled from (their .d files) or its own tests/<tool>.c is newer: a
	# changed file it does not link (a libhellstone-only stub) does not
	# count. After a real build, make already decided.
	if [ -n "${NO_BUILD:-}" ]; then
		newer=$(python3 - "$W" "$t" <<'PY'
import glob, os, sys
w, t = sys.argv[1], sys.argv[2]
hs = os.path.join(w, "hellstone")
binary = os.path.join(w, "out/hellstone", t)
bt = os.stat(binary).st_mtime
deps = {os.path.join(hs, "tests", t + ".c")}
for d in glob.glob(os.path.join(w, "out/hellstone/obj-tick/**/*.d"), recursive=True):
    text = open(d).read().replace("\\\n", " ")
    for line in text.split("\n"):
        if ":" in line:
            for f in line.split(":", 1)[1].split():
                if f.endswith((".c", ".h", ".inc")):
                    deps.add(os.path.normpath(os.path.join(hs, f)))
for f in sorted(deps):
    try:
        if os.stat(f).st_mtime > bt:
            print(f)
            break
    except OSError:
        pass
PY
)
		[ -z "$newer" ] || { echo "stale $W/out/hellstone/$t: $newer is newer (drop NO_BUILD)" >&2; exit 2; }
	fi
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

if [ "${BATCH:-1}" = 0 ]; then
	ls */*.conf | xargs -P "$JOBS" -I{} bash -c 'run_one "$1"' _ {} | sort -k3,3 > "$OUT" &
	wait $!
else
	# Batch mode (default): tick_accept --batch runs a chunk of confs in one
	# process, reusing its arenas and sim; tape confs still run one per
	# process. CHUNKS chunks (default 4 per job) dealt round-robin.
	CH=${CHUNKS:-$((JOBS * 4))}
	: > "$LOGS/tape.list"
	for i in $(seq 0 $((CH - 1))); do : > "$LOGS/chunk$i.list"; done
	i=0
	# SHUFFLE=N deals the confs in a seeded random order (a batch process
	# then runs them in an order no other sweep used: a check that no state
	# leaks between confs in one process).
	if [ -n "${SHUFFLE:-}" ]; then
		ls */*.conf | shuf --random-source=<(yes "$SHUFFLE")
	else
		ls */*.conf
	fi > "$LOGS/order.txt"
	while read -r c; do
		if grep -Eq '^[[:space:]]*tape[[:space:]]*=' "$c"; then echo "$c" >> "$LOGS/tape.list"; continue; fi
		echo "$PWD/$c" >> "$LOGS/chunk$((i % CH)).list"; i=$((i + 1))
	done < "$LOGS/order.txt"
	run_chunk() {
		"$SLOT" "$W/out/hellstone/tick_accept" --batch "$LOGS/$1.list" > "$LOGS/$1.out" 2>&1
		awk -v base="$PWD/" '
			/^BATCH-BEGIN / { conf = substr($0, 13); if (index(conf, base) == 1) conf = substr(conf, length(base) + 1); first = ""; pass = 0; next }
			/^BATCH-END / { rc = $2; r = (rc == 0 && pass) ? "PASS" : "FAIL"; print r " tick_accept " conf " rc=" rc " " first; next }
			{ if (first == "" && $0 ~ /^(PASS|FAIL)|"mismatch"|error/) first = substr($0, 1, 240); if ($0 ~ /^PASS/) pass = 1 }
		' "$LOGS/$1.out"
	}
	export -f run_chunk
	{
		ls "$LOGS" | grep -E '^chunk[0-9]+\.list$' | sed 's/\.list$//' | xargs -P "$JOBS" -I{} bash -c 'run_chunk "$1"' _ {}
		xargs -P "$JOBS" -I{} bash -c 'run_one "$1"' _ {} < "$LOGS/tape.list"
	} | sort -k3,3 > "$OUT" &
	wait $!
	n=$(wc -l < "$OUT"); want=$(ls */*.conf | wc -l)
	[ "$n" -eq "$want" ] || echo "accept: batch produced $n result lines for $want confs (a chunk process died; see $LOGS/chunk*.out)" >&2
fi
{
	echo "accept: $(grep -c '^PASS' "$OUT") pass, $(grep -vc '^PASS' "$OUT") fail of $(wc -l < "$OUT")"
	for t in tick_accept tick_tape; do
		echo "  $t: $(grep -c "^PASS $t " "$OUT") pass, $(grep -c "^FAIL $t " "$OUT") fail"
	done
	grep -v '^PASS' "$OUT"
} > "$OUT.summary"
cat "$OUT.summary"
