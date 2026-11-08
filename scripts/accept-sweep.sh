#!/usr/bin/env bash
# accept-sweep.sh WORKTREE OUT: replay every tick conf under
# WORKTREE/hellstone/tick/confs with that worktree's binaries.
#
# A conf with a `tape =` key is a tape replay (tape-e0, tape-e0-dense,
# tape-e1, tape-e3 play-1024): it runs on tick_tape, which replays the
# recorded input tick by tick and checks RNG draws, RNG state and digests
# against the oracle's tape.json. Every other conf (checkpoint pair, fixture
# phase) runs on tick_accept. Each job goes through slot.sh (machine-wide
# memory slots); JOBS (default: free cores, below) jobs at a time.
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
CHANGED=0
args=()
for a in "$@"; do
	case "$a" in
	--changed) CHANGED=1 ;;
	*) args+=("$a") ;;
	esac
done
set -- "${args[@]}"
W=${1:?usage: accept-sweep.sh WORKTREE OUT [--changed]}
OUT=${2:?usage: accept-sweep.sh WORKTREE OUT [--changed]}
SLOT=${SLOT:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev/slot.sh}
# Verified-section stamps (tick_checkpoint.c): fixtures hashed once, not per conf.
export TICK_VERIFY_CACHE=${TICK_VERIFY_CACHE:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev/verify-cache}
mkdir -p "$TICK_VERIFY_CACHE"
# JOBS: the free cores (nproc minus the 1-minute load average), at most
# what MemAvailable above slot.sh's 32 GB floor holds at the measured peak
# RSS of one tick_accept (1.6 GB), at most JOBS_CAP (default 16: 2026-10-11 a
# sweep sized at 0.5 GB a job ran 55 tick_accept at 1.6 GB into the OOM
# killer), at least 4.
if [ -z "${JOBS:-}" ]; then
	JOBS=$(awk -v n="$(nproc)" -v l="$(cut -d' ' -f1 /proc/loadavg)" \
		'/^MemAvailable:/ { m = int(($2 / 1048576 - 32) / 1.6); j = int(n - l); if (j > m) j = m; if (j > cap) j = cap; if (j < 4) j = 4; print j }' cap="${JOBS_CAP:-16}" /proc/meminfo)
fi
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
# --changed: replay only the confs whose cached file closure changed (the
# run-sweep cache, scripts/run_sweep_cache.py, keyed per conf): a --coverage
# build records which objects each conf executed; a conf is reused when no
# file in that closure, no global file (Makefile, tick.mk, tests/tick_accept.c,
# tests/tick_tape.c and their headers) and nothing it reads from its fixture
# changed. Cache: runsweep-cache/<tree>/accept/.
BINDIR=$W/out/hellstone
if [ "$CHANGED" = 1 ]; then
	COVFLAGS="-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror --coverage"
	make -C "$W/hellstone" -j"${BUILD_JOBS:-32}" UV_PYTHON=true OUT=../out/hellstone-cov CFLAGS="$COVFLAGS" \
		../out/hellstone-cov/tick_accept ../out/hellstone-cov/tick_tape >> "$LOGS/build.log" 2>&1 \
		|| { echo "coverage build failed (log $LOGS/build.log)" >&2; exit 2; }
	BINDIR=$W/out/hellstone-cov
	ACACHE=${ACACHE:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev/runsweep-cache/$(basename "$W")/accept}
	mkdir -p "$ACACHE" "$LOGS/cov"
	python3 "$W/scripts/run_sweep_cache.py" hashes "$W/hellstone" "$BINDIR/obj-tick" "$LOGS/hashes.txt" tick_accept,tick_tape \
		|| { echo "source hashing failed" >&2; exit 3; }
fi
cd "$W/hellstone/tick/confs" || exit 2
export W SLOT LOGS BINDIR CHANGED
ls */*.conf > "$LOGS/all.txt"
if [ "$CHANGED" = 1 ]; then
	# A conf's stamp: its own bytes and the fixture files it reads.
	python3 - "$LOGS/all.txt" > "$LOGS/stamps.txt" <<'PY'
import hashlib, os, re, sys
for c in open(sys.argv[1]).read().split():
    h = hashlib.sha256(open(c, "rb").read())
    for line in open(c):
        m = re.match(r"\s*(fixture|tape)\s*=\s*(\S+)", line)
        if not m:
            continue
        d = m.group(2)
        cands = [os.path.join(d, x) for x in ("before/manifest.json", "after/manifest.json", "sidecar.json", "tape.json")]
        if os.path.isfile(d):
            cands.append(d)
        for f in cands:
            if os.path.isfile(f):
                h.update(f.encode() + b"\0" + open(f, "rb").read())
    print("%s %s 0" % (c.replace("/", "__"), h.hexdigest()[:32]))
PY
	python3 "$W/scripts/run_sweep_cache.py" select "$LOGS/hashes.txt" "$ACACHE" "$LOGS/stamps.txt" > "$LOGS/select.txt"
	sed -n 's/^reuse [^\t]*\t//p' "$LOGS/select.txt" > "$LOGS/reused.txt"
	sed -n 's/^replay \([^ ]*\) .*/\1/p' "$LOGS/select.txt" | sed 's/__/\//' > "$LOGS/todo.txt"
else
	cp "$LOGS/all.txt" "$LOGS/todo.txt"
fi

run_one() {
	local c=$1 n tool rc first r
	n=$(printf '%s' "$c" | tr / _)
	if grep -Eq '^[[:space:]]*tape[[:space:]]*=' "$c"; then tool=tick_tape; else tool=tick_accept; fi
	if [ "$CHANGED" = 1 ]; then
		GCOV_PREFIX="$LOGS/cov/$(printf '%s' "$c" | sed 's#/#__#')" "$SLOT" "$BINDIR/$tool" --conf "$PWD/$c" > "$LOGS/$n.log" 2>&1
	else
		"$SLOT" "$BINDIR/$tool" --conf "$PWD/$c" > "$LOGS/$n.log" 2>&1
	fi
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
	xargs -P "$JOBS" -I{} bash -c 'run_one "$1"' _ {} < "$LOGS/todo.txt" | sort -k3,3 > "$OUT" &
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
		shuf --random-source=<(yes "$SHUFFLE") < "$LOGS/todo.txt"
	else
		cat "$LOGS/todo.txt"
	fi > "$LOGS/order.txt"
	while read -r c; do
		if grep -Eq '^[[:space:]]*tape[[:space:]]*=' "$c"; then echo "$c" >> "$LOGS/tape.list"; continue; fi
		if [ "$CHANGED" = 1 ]; then
			printf '%s\t%s\n' "$LOGS/cov/$(printf '%s' "$c" | sed 's#/#__#')" "$PWD/$c" >> "$LOGS/chunk$((i % CH)).list"
		else
			echo "$PWD/$c" >> "$LOGS/chunk$((i % CH)).list"
		fi
		i=$((i + 1))
	done < "$LOGS/order.txt"
	run_chunk() {
		"$SLOT" "$BINDIR/tick_accept" --batch "$LOGS/$1.list" > "$LOGS/$1.out" 2>&1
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
	n=$(wc -l < "$OUT"); want=$(wc -l < "$LOGS/todo.txt")
	[ "$n" -eq "$want" ] || echo "accept: batch produced $n result lines for $want confs (a chunk process died; see $LOGS/chunk*.out)" >&2
fi
if [ "$CHANGED" = 1 ]; then
	# Cache the replayed confs (row = their OUT line, closure from their
	# gcda files), then add the reused rows.
	REPLAYED=$(wc -l < "$OUT")
	while IFS= read -r row; do
		c=$(printf '%s' "$row" | cut -d' ' -f3)
		k=$(printf '%s' "$c" | sed 's#/#__#')
		st=$(awk -v k="$k" '$1 == k { print $2 }' "$LOGS/stamps.txt")
		python3 "$W/scripts/run_sweep_cache.py" record "$k" "$LOGS/cov/$k" "$BINDIR/obj-tick" "$LOGS/hashes.txt" \
			"$ACACHE" "$st" "$row" 2>> "$LOGS/cache.log"
	done < "$OUT"
	rm -rf "$LOGS/cov"
	cat "$LOGS/reused.txt" >> "$OUT"
	sort -k3,3 -o "$OUT" "$OUT"
	echo "accept --changed: $REPLAYED replayed, $(wc -l < "$LOGS/reused.txt") reused from $ACACHE"
fi
{
	echo "accept: $(grep -c '^PASS' "$OUT") pass, $(grep -vc '^PASS' "$OUT") fail of $(wc -l < "$OUT")"
	for t in tick_accept tick_tape; do
		echo "  $t: $(grep -c "^PASS $t " "$OUT") pass, $(grep -c "^FAIL $t " "$OUT") fail"
	done
	grep -v '^PASS' "$OUT"
} > "$OUT.summary"
cat "$OUT.summary"
