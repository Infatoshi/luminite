#!/usr/bin/env bash
# run-sweep.sh WORKTREE [--changed] [OUT]: replay every cached oracle run
# under out/cs/statelog-dev/runs against WORKTREE's tick_tape and print one
# table row per run. The integrator's pre-push gate.
#
# COVERAGE=1 replays on a --coverage build of tick_tape, so each replay also
# records which port objects it executed (about 12% slower, plus a second
# build), and every row is cached (CACHE, default
# statelog-dev/runsweep-cache/<tree>, one per tree) with the SHA-256 of the
# files it executed and their headers, the build files, tests/tick_tape.c
# and the run's recording stamp (scripts/run_sweep_cache.py). --changed
# replays only runs whose cached files, build, harness or recording differ
# from this tree and reuses the other rows (secs shown as cN). That is sound:
# a run whose executed code is unchanged takes the same path and never
# reaches the changed code. Without --changed every run replays.
# COVERAGE=0 (the default since 2026-10-11): the plain build, for the gate's
# pass/fail. The cache is still read (--changed reuse, long runs) but not
# written, so replayed runs keep their last coverage entry. Run COVERAGE=1
# when coverage-map.py or the --changed cache needs a refresh.
#
# runs/retired/ (superseded runs, kept) is skipped.
# Every replay goes through scripts/tape-replay.sh, the same path check.sh
# uses (c.conf, player_update, abort_pins, and with STATELOG the state-log
# keys).
# Long runs: without --changed, runs over LONG_TICKS ticks (default
# 1,000,000) still replay only when their cached code closure changed;
# FULL=1 replays them too (before milestones).
# Pass 1 (every run): the replay without the state log. It checks RNG draws
# and state every tick and the recorded digests, and stops at the first
# mismatch.
# Pass 1 runs with digest_check (DIGEST_CHECK, default 1: at each digest
# tick, re-encode the live state and compare it with the incremental digest's
# cached inputs, so a write that skipped its dirty mark fails by name).
# About 2.5% slower than without. DIGEST_CHECK=K (K > 1) also stores and
# checks every K ticks: it catches a missed mark that a later write hides
# before the digest tick, at many times the cost (an audit, not the gate).
# Pass 2 (runs that failed, up to KEY_MAX_TICKS ticks, default 20000): the
# same replay to the failing tick with the state log on and keep_going, then
# scripts/statelog.py diff against the oracle log for the first divergent
# tick and key. Longer failures keep the tick_tape failure only. A failure
# on a digest alone also reruns with digest_check=1 (tick_tape), which names
# the checkpoint field, pool slot or tile chunk whose change was never marked
# dirty: the incremental digest missed it.
#
# Oracle patch level: the strip patches in cs/strip installed (file mtime)
# before the run was recorded (run.conf mtime); LEVEL is the highest such
# number. A run recorded before the newest installed patch is STALE when it
# diverges (its oracle is older than the current one), not FAILED. Rows:
#   clean          tick_tape PASS
#   FAIL           diverges; recorded on the current patch level
#   stale          diverges; recorded before the newest patch
#   unimpl         stops on a port UNIMPLEMENTED (a known gap, any level)
#   incomplete     no c.conf or tape.json (recording never finished)
# Columns: result, run, mode, ticks, level, secs (wall time of the row, slot
# wait included), first failure (tick_tape) and, when found, the first state
# key that differs (oracle -> port). The header names the tree by its
# .synced-commit (written by lane.sh sync) or else its git HEAD.
#
# Jobs go through slot.sh (machine-wide slots, free-memory guard). JOBS
# defaults to the free cores (nproc minus the 1-minute load average), at most
# what MemAvailable above slot.sh's 32 GB floor holds at the measured peak RSS
# of one tick_tape (1.2 GB), at most JOBS_CAP (default 16: 2026-10-11 a sweep
# sized at 0.5 GB a job ran 55 tick_accept at 1.6 GB into the OOM killer), at
# least 4. RUNS=<regex> limits the runs (testing); SKIP=<regex> drops runs.
# Output: OUT (default WORKTREE/../out-runsweep/NAME/table.txt) and per-run logs
# beside it. Exit 1 if any row is FAIL.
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
W=$(cd "${1:?usage: run-sweep.sh WORKTREE [--changed] [OUT]}" && pwd)
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
STRIP=${LUMINITE_ROOT:-$HOME/dev/luminite}/cs/strip
SLOT=${SLOT:-$D/slot.sh}
# Verified-section stamps (tick_checkpoint.c): inputs hashed once, not per run.
export TICK_VERIFY_CACHE=${TICK_VERIFY_CACHE:-$D/verify-cache}
mkdir -p "$TICK_VERIFY_CACHE"
if [ -z "${JOBS:-}" ]; then
	JOBS=$(awk -v n="$(nproc)" -v l="$(cut -d' ' -f1 /proc/loadavg)" \
		'/^MemAvailable:/ { m = int(($2 / 1048576 - 32) / 1.2); j = int(n - l); if (j > m) j = m; if (j > cap) j = cap; if (j < 4) j = 4; print j }' cap="${JOBS_CAP:-16}" /proc/meminfo)
fi
COVERAGE=${COVERAGE:-0}
KEY_MAX_TICKS=${KEY_MAX_TICKS:-20000}
O=$(dirname "$W")/out-runsweep/$(basename "$W")
OUT=${2:-$O/table.txt}
mkdir -p "$O"
# One sweep per tree at a time: they share $O.
exec 9>"$O/.lock"
flock -n 9 || { echo "another run-sweep is using $O" >&2; exit 4; }
rm -rf "$O/runs" "$O/cov"
mkdir -p "$O/runs" "$O/cov"
SECONDS=0

(cd "$W/hellstone" && make -j"${BUILD_JOBS:-$JOBS}" UV_PYTHON=true ../out/hellstone/tick_tape > "$O/build.log" 2>&1) \
	|| { echo "tick_tape build failed: $O/build.log" >&2; exit 3; }
# COVERAGE=1: the --coverage build replays every run (about 12% slower) and
# records which port objects it executed, for --changed and coverage-map.
if [ "$COVERAGE" = 1 ]; then
	COVFLAGS="-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror --coverage"
	(cd "$W/hellstone" && make -j"${BUILD_JOBS:-$JOBS}" UV_PYTHON=true OUT=../out/hellstone-cov CFLAGS="$COVFLAGS" \
		../out/hellstone-cov/tick_tape >> "$O/build.log" 2>&1) \
		|| { echo "coverage tick_tape build failed: $O/build.log" >&2; exit 3; }
	COVTT=$W/out/hellstone-cov/tick_tape
	COVOBJ=$W/out/hellstone-cov/obj-tick
else
	# The name stays COVTT: the binary every replay below runs.
	COVTT=$W/out/hellstone/tick_tape
	COVOBJ=$W/out/hellstone/obj-tick
fi
# Per tree: a row and its executed-function list describe one tree's code,
# and trees at different commits would otherwise overwrite each other.
CACHE=${CACHE:-$D/runsweep-cache/$(basename "$W")}
mkdir -p "$CACHE"
python3 "$W/scripts/run_sweep_cache.py" hashes "$W/hellstone" "$COVOBJ" "$O/hashes.txt" \
	|| { echo "source hashing failed" >&2; exit 3; }

# The tree's commit: a lane synced from the Mac carries .synced-commit
# (lane.sh sync); its git HEAD is not what was synced.
if [ -f "$W/.synced-commit" ]; then
	LABEL="$(cat "$W/.synced-commit")"
else
	LABEL="$(git -C "$W" rev-parse --short HEAD 2>/dev/null || echo '?') (git HEAD)"
fi

# Install times of the patches that change simulation, oldest first:
# "mtime number". Sim-neutral ones (scripts/sim-neutral-patches.txt) do not
# date a recording: its level is the newest sim patch at or before it.
NEUTRAL=$(grep -Eo '^[0-9]{4}' "$W/scripts/sim-neutral-patches.txt" 2>/dev/null | tr '\n' ' ')
for p in "$STRIP"/[0-9][0-9][0-9][0-9]-*.patch; do
	n=$(basename "$p"); n=${n%%-*}
	case " $NEUTRAL " in *" $n "*) continue;; esac
	echo "$(stat -c %Y "$p") $n"
done | sort -n > "$O/patches.txt"
NEWEST=$(tail -1 "$O/patches.txt" | cut -d' ' -f1)
export W D SLOT O KEY_MAX_TICKS NEWEST COVTT COVOBJ CACHE COVERAGE

# First divergent tick and key from an oracle-vs-port state-log diff: the
# row's "state ..." fragment (empty when the diff names no key).
key_of() {
	(cd "$W" && uv run -q --offline --no-project --with zstandard python scripts/statelog.py diff "$1" "$2" \
		--max 1 --keys 1 --limit 1 2>&1 \
		| grep -v '_advancedShadows\[\|SeedArray\[' | awk '/^tick [0-9]+:/ { t = $2; sub(/:$/, "", t) } /^  [^ ]/ && t { sub(/^  /, ""); print "state " t " " $0; exit } /no (observed )?divergence/ { print "state: no divergence before the failing tick"; exit }')
}

one() {
	local r=$1 R=$D/runs/$1 mode ticks t0 level line rc first key tick stale res t_start dc snap sline spid sres rkeys sextra
	t_start=$SECONDS
	mode=$(sed -n 's/^player_update = //p' "$R/run.conf" 2>/dev/null); mode=${mode:-abort}
	ticks=$(sed -n 's/^ticks = //p' "$R/run.conf" 2>/dev/null); ticks=${ticks:-?}
	t0=$(stat -c %Y "$R/run.conf" 2>/dev/null || echo 0)
	level=$(awk -v t="$t0" '$1 <= t { n = $2 } END { print n ? n : "?" }' "$O/patches.txt")
	stale=0; [ "$t0" -lt "$NEWEST" ] && stale=1
	if [ ! -f "$R/c.conf" ] || [ ! -f "$R/tape/tape.json" ]; then
		printf 'incomplete\t%s\t%s\t%s\t%s\t%s\tno c.conf or tape.json\n' "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))"; return
	fi
	if [ -f "$O/runs/$r.rc" ]; then
		# Replayed already by a batch process (BATCH=1); the light gate
		# (tape-replay.sh runs it itself on the other path).
		rc=$(cat "$O/runs/$r.rc")
		# Light recordings: after a passing coverage replay, the light gate
		# replays on the plain build (tape-replay.sh logs light at the
		# oracle's level and runs scripts/light-check.sh).
		if [ -f "$R/statelog/light.zst" ] && [ "$rc" -eq 0 ]; then
			TICK_TAPE="$W/out/hellstone/tick_tape" "$W/scripts/tape-replay.sh" "$W" "$r" >> "$O/runs/$r.log" 2>&1 || rc=1
		fi
	else
		# The plain build checks light in the same replay.
		lc=0; [ "$COVERAGE" = 1 ] || lc=1
		# A run whose failure would get a state key (below) leaves frozen COW
		# states every SNAP_EVERY ticks (lane-check.sh's resume path) and goes
		# through the fork server, so the pass-2 replay also skips the load.
		# On a pass the snapshots are killed at the loop's end; on a failure
		# the newest waits 300 s for pass 2, the ring's older ones die at trim.
		snap=0
		case $ticks in *[!0-9]*|"") ;; *) [ "$ticks" -le "$KEY_MAX_TICKS" ] && [ -f "$R/statelog/state.zst" ] \
			&& grep -q snap_every "$COVTT" && snap=1 ;; esac
		sextra=(); [ "$snap" = 1 ] && sextra=(--set snap_every="${SNAP_EVERY:-64}")
		TICK_TAPE_SERVER=$snap LIGHT_CHECK=$lc TICK_TAPE="$COVTT" GCOV_PREFIX="$O/cov/$r" "$W/scripts/tape-replay.sh" "$W" "$r" \
			--set digest_check="${DIGEST_CHECK:-1}" "${sextra[@]}" > "$O/runs/$r.log" 2>&1
		rc=$?
		if [ "$lc" = 0 ] && [ -f "$R/statelog/light.zst" ] && [ "$rc" -eq 0 ]; then
			TICK_TAPE="$W/out/hellstone/tick_tape" "$W/scripts/tape-replay.sh" "$W" "$r" >> "$O/runs/$r.log" 2>&1 || rc=1
		fi
	fi
	# The light-map check (tape-replay.sh) reports after tick_tape's PASS.
	line=$(grep -m1 -E '^FAIL tick=[0-9]+ light ' "$O/runs/$r.log" || grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' "$O/runs/$r.log")
	if [ "$rc" -eq 0 ] && [ "${line%% *}" = PASS ]; then
		# Oracle state outside the root digest that changed (aux.jsonl,
		# strip 0096): noted on the clean row, not a failure.
		aux=$(awk '/^AUX / { printf "%s%s", (n++ ? "," : ""), $2 }' "$O/runs/$r.log")
		note=-; [ -n "$aux" ] && note="aux changed: $aux"
		emit "$r" "$(printf 'clean\t%s\t%s\t%s\t%s\t%s\t%s' "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))" "$note")"; return
	fi
	first=${line:-"rc=$rc $(grep -v '^debug' "$O/runs/$r.log" | tail -1)"}
	first=$(printf '%s' "$first" | sed -E 's/(expected|actual)=([0-9a-f]{12})[0-9a-f]{52}/\1=\2/g' | cut -c1-110)
	key=""
	tick=$(printf '%s' "$line" | sed -n 's/^FAIL tick=\([0-9]*\).*/\1/p')
	if [ -n "$tick" ] && [ -f "$R/statelog/state.zst" ] && [ "$tick" -le "$KEY_MAX_TICKS" ]; then
		# Pass 1 left a frozen COW state: resume the newest one for the key
		# (lane-check.sh's resume2). The child logs its full capture at its
		# tick T and the per-tick state from T + 1, so a named key is a real
		# divergence; no prefix is simulated twice. The windowed replay below
		# stays for a gone snapshot (rc 4), a digest-only failure or a
		# diff that names no key.
		if [ "$snap" = 1 ]; then
			sline=$(grep -m1 'AUX serve_snap tick=' "$O/runs/$r.log")
			if [ -n "$sline" ]; then
				spid=$(printf '%s' "$sline" | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
				rm -rf "$O/runs/$r.slr"
				rkeys=(--set statelog="$O/runs/$r.slr" --set ticks="$tick" --set keep_going=1 --set rng_trace=1 --set statelog_threads=1)
				[ -f "$R/statelog/rng-gen.zst" ] && rkeys+=(--set rng_trace_gen=1)
				"$COVTT" --resume "/tmp/tick-tape-snap-$(id -u)/$spid.sock" "${rkeys[@]}" > "$O/runs/$r.slr.log" 2>&1
				[ $? -ne 4 ] && sres=$(key_of "$R/statelog" "$O/runs/$r.slr")
				case $sres in state*) key=$sres ;; esac
				rm -rf "$O/runs/$r.slr"
			fi
		fi
		rm -rf "$O/runs/$r.sl"
		# The window (lane-check.sh's WINDOW) covers the common case: only
		# KEY_WINDOW ticks log instead of the whole 0..tick prefix (the log
		# is a full snapshot at statelog_from). If the window is too late
		# (the per-tick state check is shallower than the capture), rerun
		# from tick 0, the old whole-prefix replay.
		keyrun() {
			local from=$1 wextra=()
			[ "$from" -gt 0 ] && wextra=(--set statelog_from="$from")
			STATELOG="$O/runs/$r.sl" "$W/scripts/tape-replay.sh" "$W" "$r" --set ticks="$tick" "${wextra[@]}" > "$O/runs/$r.sl.log" 2>&1
			key=$(key_of "$R/statelog" "$O/runs/$r.sl")
		}
		if [ -z "$key" ]; then
			keyrun $(( tick > ${KEY_WINDOW:-64} ? tick - ${KEY_WINDOW:-64} : 0 ))
			case $key in "state "*) ;; *) keyrun 0 ;; esac
		fi
		unset -f keyrun
		rm -rf "$O/runs/$r.sl"
	elif [ -n "$tick" ] && [ "$tick" -gt "$KEY_MAX_TICKS" ]; then
		key="state key not computed (tick > KEY_MAX_TICKS=$KEY_MAX_TICKS)"
	fi
	# A digest-only failure: rerun with digest_check=1, which names the
	# retained field, slot or tile chunk a writer forgot to mark dirty.
	case "$line" in
	"FAIL tick="*" digest expected="*)
		"$W/scripts/tape-replay.sh" "$W" "$r" --set digest_check=1 > "$O/runs/$r.dc.log" 2>&1
		dc=$(grep -m1 '^FAIL tick=[0-9]* digest_check' "$O/runs/$r.dc.log" | cut -c1-160)
		[ -n "$dc" ] && key="${key:+$key; }$dc"
		;;
	esac
	if [ "${line%% *}" = UNIMPLEMENTED ]; then res=unimpl; elif [ "$stale" = 1 ]; then res=stale; else res=FAIL; fi
	emit "$r" "$(printf '%s\t%s\t%s\t%s\t%s\t%s\t%s%s' "$res" "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))" "$first" "${key:+; $(printf '%s' "$key" | cut -c1-140)}")"
}

# Print the row and cache it with the run's coverage closure (the gcda files
# under $O/cov/RUN), then drop the gcda files.
emit() {
	local r=$1 row=$2
	printf '%s\n' "$row"
	[ "$COVERAGE" = 1 ] && python3 "$W/scripts/run_sweep_cache.py" record "$r" "$O/cov/$r" "$COVOBJ" "$O/hashes.txt" \
		"$CACHE" "$(stamp "$r")" "$row" 2>> "$O/cache.log"
	rm -rf "$O/cov/$r"
}

# A run's recording identity: run.conf and tape.json size and mtime.
stamp() {
	stat -c '%s.%Y' "$D/runs/$1/run.conf" "$D/runs/$1/tape/tape.json" 2>/dev/null | tr '\n' '_'
}
export -f emit stamp
export -f key_of
export -f one

# Every run with its recording stamp and ticks.
for d in "$D"/runs/*/; do
	r=$(basename "$d"); [ "$r" = retired ] && continue
	printf '%s\n' "$r" | grep -Eq "${RUNS:-.}" || continue
	[ -n "${SKIP:-}" ] && printf '%s\n' "$r" | grep -Eq "$SKIP" && continue
	t=$(sed -n 's/^ticks = //p' "$d/run.conf" 2>/dev/null)
	echo "$r $(stamp "$r") ${t:-0}"
done > "$O/stamps.txt"
# Which to replay: all, or with --changed those whose cached file closure,
# build, harness or recording changed (scripts/run_sweep_cache.py). Order
# by the last measured wall seconds (else ticks), longest first, so the
# slots finish together.
python3 "$W/scripts/run_sweep_cache.py" select "$O/hashes.txt" "$CACHE" "$O/stamps.txt" > "$O/select.txt"
: > "$O/rows.tsv"
if [ "$CHANGED" = 1 ]; then
	sed -n 's/^reuse [^\t]*\t//p' "$O/select.txt" | awk -F'\t' 'BEGIN { OFS = "\t" } { $6 = "c" $6; print }' >> "$O/rows.tsv"
	grep '^replay ' "$O/select.txt" > "$O/replay.txt"
else
	# Runs over LONG_TICKS (default 1,000,000: the 30-day run) replay only
	# when their cached closure changed, as with --changed, unless FULL=1:
	# one of them alone outlasts the rest of the sweep.
	awk -v lt="${LONG_TICKS:-1000000}" '$3 > lt { print $1 }' "$O/stamps.txt" > "$O/long.txt"
	if [ -z "${FULL:-}" ] && [ -s "$O/long.txt" ]; then
		awk 'NR == FNR { long[$1] = 1; next } /^reuse / { split($0, a, "\t"); split(a[1], b, " "); if (b[2] in long) print }' \
			"$O/long.txt" "$O/select.txt" | sed 's/^reuse [^\t]*\t//' \
			| awk -F'\t' 'BEGIN { OFS = "\t" } { $6 = "c" $6; print }' >> "$O/rows.tsv"
		awk 'NR == FNR { long[$1] = 1; next } /^reuse / { split($0, a, "\t"); split(a[1], b, " "); if (b[2] in long) next } { print }' \
			"$O/long.txt" "$O/select.txt" > "$O/select-full.txt"
	else
		cp "$O/select.txt" "$O/select-full.txt"
	fi
	sed -E 's/^reuse ([^\t]*)\t([^\t]*\t){5}([0-9]+).*/replay \1 \3 full/' "$O/select-full.txt" > "$O/replay.txt"
fi
sort -k3,3 -rn "$O/replay.txt" | cut -d' ' -f2 > "$O/replay-order.txt"
# Estimated seconds per run: the wall time of its last replay
# ($CACHE/walltimes.txt, written at the end of every sweep), else ticks/2000.
touch "$CACHE/walltimes.txt"
est() { awk -v r="$1" -v t="${2:-0}" 'r == $1 { s = $2 } END { if (s == "") s = t / 2000 + 0.5; print s }' "$CACHE/walltimes.txt"; }
# Segments (SEGMENTS=1, default): a run over SEG_MIN_TICKS ticks (default
# 3000) with oracle tick-N checkpoints (recorded with checkpoint_every) and no
# light log replays as parallel segments, each from the port snapshot at one
# checkpoint to the next (tick_tape resume = SNAP/tick-N, ticks = next), with
# every per-tick check and digest in its range. Snapshots (tick_tape
# snapshot_dir/snapshot_every) come from one whole replay and are shared by
# every tree: SNAPROOT (default out/cs/tick/port-snap/KEY/RUN, on the
# zstd-compressed tick image), KEY being the tick schema hash and the
# tick_tape --snapshot-layout signature, so a tree with another schema or
# sim layout uses (and builds) its own set. The store is capped at
# SNAP_CAP_GB (default 50): least recently used run sets go first. A set is
# used a set is used only when every snapshot's
# checkpoint equals the oracle's tick-N checkpoint and the recording is the
# same, else this sweep replays the run whole and writes a fresh set.
# Soundness: segment 0 replays from tick 0 on this code; a later segment
# starts from a state whose checkpointed part equals the oracle's, but whose
# off-checkpoint part (client RNG streams, lighting, caches in sim.bin) came
# from the code that wrote the snapshot. FULL=1 sweeps (milestones) replay
# such runs whole and refresh the snapshots.
SEG_MIN=${SEG_MIN_TICKS:-3000}
SNAPKEY=$(head -c 12 "$D/schema/luminite-tick.schema.sha256")-$("$COVTT" --snapshot-layout | sha256sum | head -c 12)
SNAPBASE=${SNAPBASE:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/tick/port-snap}
SNAPROOT=${SNAPROOT:-$SNAPBASE/$SNAPKEY}
mkdir -p "$SNAPROOT"
export SNAPROOT
rm -rf "$O/seg"; mkdir -p "$O/seg"
: > "$O/seg.runs"; : > "$O/jobs.txt"
while read -r r; do
	R=$D/runs/$r
	[ -f "$R/c.conf" ] && [ -f "$R/tape/tape.json" ] || continue
	[ -f "$R/statelog/light.zst" ] && continue
	T=$(sed -n 's/^ticks = //p' "$R/run.conf"); K=$(sed -n 's/^checkpoint_every = //p' "$R/run.conf")
	[ -n "$T" ] && [ -n "$K" ] && [ "$T" -gt "$SEG_MIN" ] || continue
	cks=$(ls -d "$R"/tape/tick-* 2>/dev/null | sed 's/.*tick-//' | sort -n)
	[ -n "$cks" ] || continue
	echo "$r" >> "$O/seg.runs"
	whole=$(est "$r" "$T")
	SD=$SNAPROOT/$r ok=1
	[ "${SEGMENTS:-1}" != 0 ] && [ -z "${FULL:-}" ] || ok=0
	[ "$(cat "$SD/stamp" 2>/dev/null)" = "$(stamp "$r")" ] || ok=0
	# A snapshot is taken at checkpoint ticks before the last tick.
	for n in $cks; do [ "$n" -lt "$T" ] || continue; grep -q '"oracle_checkpoint":"equal"' "$SD/tick-$n/snapshot.json" 2>/dev/null || ok=0; done
	if [ $ok = 1 ]; then
		prev=0
		for n in $cks $T; do
			{ [ "$n" -gt "$T" ] || [ "$n" = "$prev" ] || { [ "$n" -lt "$T" ] && [ ! -d "$SD/tick-$n" ]; }; } && continue
			echo "$(awk -v w="$whole" -v a="$prev" -v b="$n" -v t="$T" 'BEGIN { print w * (b - a) / t + 1 }') S $r $prev $n" >> "$O/jobs.txt"
			prev=$n
		done
	else
		echo "$whole N $r 0 $T" >> "$O/jobs.txt"
	fi
done < "$O/replay-order.txt"
segjob() {
	local r=$1 a=$2 b=$3 extra=()
	[ "$a" -gt 0 ] && extra=(--set resume="$SNAPROOT/$r/tick-$a")
	touch "$SNAPROOT/$r/.used" 2>/dev/null
	# Shared with other trees' sweeps: a refresh (snapjob) holds the lock.
	exec 8>"$SNAPROOT/$r.lock"; flock -s 8
	LIGHT_CHECK=0 TICK_TAPE="$COVTT" GCOV_PREFIX="$O/cov/$r.$a" "$W/scripts/tape-replay.sh" "$W" "$r" "${extra[@]}" \
		--set ticks="$b" --set digest_check="${DIGEST_CHECK:-1}" > "$O/seg/$r.$a.log" 2>&1
	echo $? > "$O/seg/$r.$a.rc"
}
snapjob() {
	local r=$1 SD=$SNAPROOT/$1 K rc
	K=$(sed -n 's/^checkpoint_every = //p' "$D/runs/$r/run.conf")
	# Written in place: a snapshot's manifest names its store by absolute
	# path. The stamp, written last, marks the set complete.
	exec 8>"$SNAPROOT/$r.lock"; flock 8
	rm -rf "$SD"; mkdir -p "$SD"
	LIGHT_CHECK=0 TICK_TAPE="$COVTT" GCOV_PREFIX="$O/cov/$r" "$W/scripts/tape-replay.sh" "$W" "$r" \
		--set snapshot_dir="$SD" --set snapshot_every="$K" --set digest_check="${DIGEST_CHECK:-1}" > "$O/seg/$r.0.log" 2>&1
	rc=$?; echo $rc > "$O/seg/$r.0.rc"
	if [ $rc = 0 ]; then stamp "$r" > "$SD/stamp"; else rm -rf "$SD"; fi
}
if [ "${BATCH:-1}" != 0 ]; then
	# Batch replays: tick_tape --batch is a fork server that runs a chunk
	# of runs, one forked child per run with fresh process state, reusing
	# a shared arena (fewer page faults); each run's output and rc land in
	# runs/RUN.log and runs/RUN.rc, and one() below only reads them.
	# Longest first, dealt round-robin into CHUNKS (2 per job).
	CH=${CHUNKS:-$((JOBS * 2))}
	rm -rf "$O/batch"; mkdir -p "$O/batch"
	: > "$O/batch/load.txt"
	pins=0; grep -q abort_pins "$COVTT" && pins=1
	i=0
	while read -r r; do
		R=$D/runs/$r
		[ -f "$R/c.conf" ] && [ -f "$R/tape/tape.json" ] || continue
		mode=$(sed -n 's/^player_update = //p' "$R/run.conf" 2>/dev/null); mode=${mode:-abort}
		grep -qxF "$r" "$O/seg.runs" && continue
		# Longest first onto the least-loaded chunk (est seconds).
		e=$(est "$r" "$(sed -n 's/^ticks = //p' "$R/run.conf")")
		k=$(awk -v ch="$CH" '{ load[$1] = $2 } END { b = 0; for (c = 0; c < ch; c++) if (load[c] + 0 < load[b] + 0) b = c; print b }' "$O/batch/load.txt")
		awk -v k="$k" -v e="$e" 'BEGIN { done = 0 } $1 == k { $2 += e; done = 1 } { print } END { if (!done) print k, e }' "$O/batch/load.txt" > "$O/batch/load.tmp" && mv "$O/batch/load.tmp" "$O/batch/load.txt"
		line="$O/cov/$r	--conf	$R/c.conf	--set	player_update=$mode"
		[ "$mode" = abort ] && [ $pins = 1 ] && line="$line	--set	abort_pins=all"
		printf '%s\t--set\tdigest_check=%s\n' "$line" "${DIGEST_CHECK:-1}" >> "$O/batch/$k.list"
		echo "$r" >> "$O/batch/$k.runs"
	done < "$O/replay-order.txt"
	batch_one() {
		GCOV_PREFIX="$O/batch/parent-gcov" "$SLOT" "$COVTT" --batch "$O/batch/$1.list" > "$O/batch/$1.out" 2>&1
		awk -v dir="$O/runs" -v runs="$O/batch/$1.runs" '
			BEGIN { while ((getline r < runs) > 0) name[++n] = r }
			/^BATCH-BEGIN / { f = dir "/" name[$2] ".log"; printf "" > f; next }
			/^BATCH-END / { close(f); print $2 > (dir "/" name[$3] ".rc"); close(dir "/" name[$3] ".rc"); f = ""; next }
			f != "" { print >> f }
		' "$O/batch/$1.out"
	}
	export -f batch_one
	awk '{ print $2 " B " $1 }' "$O/batch/load.txt" >> "$O/jobs.txt"
fi
# One queue, longest first: segments, snapshot refreshes and batch chunks.
dispatch() {
	case "$2" in
	S) segjob "$3" "$4" "$5" ;;
	N) snapjob "$3" ;;
	B) batch_one "$3" ;;
	esac
}
export -f est segjob snapjob dispatch
sort -k1,1 -grn "$O/jobs.txt" | xargs -P "$JOBS" -L 1 bash -c 'dispatch "$@"' _ &
wait $!
# A segmented run's row: its first failing segment's log first (one() reads
# the first PASS/FAIL line), then the others.
while read -r r; do
	# Snapshots from another binary (different tr_tick_sim_t layout or
	# tick_tape build) are refused (tick_tape resume): replay the run
	# whole now and refresh them.
	if grep -qsE '^resume: (snapshot layout|no .*pools.bin|snapshot by tick_tape)' "$O"/seg/"$r".*.log; then
		rm -f "$O"/seg/"$r".*.log "$O"/seg/"$r".*.rc
		snapjob "$r"
	fi
	rc=0; : > "$O/runs/$r.log"; fail=""
	for a in $(ls "$O/seg" | sed -n "s/^$r\.\([0-9]*\)\.rc\$/\1/p" | sort -n); do
		c=$(cat "$O/seg/$r.$a.rc")
		if [ "$c" != 0 ] && [ -z "$fail" ]; then fail=$a; rc=$c; fi
	done
	[ -n "$fail" ] && cat "$O/seg/$r.$fail.log" >> "$O/runs/$r.log"
	for a in $(ls "$O/seg" | sed -n "s/^$r\.\([0-9]*\)\.log\$/\1/p" | sort -n); do
		[ "$a" = "$fail" ] || cat "$O/seg/$r.$a.log" >> "$O/runs/$r.log"
	done
	echo "$rc" > "$O/runs/$r.rc"
done < "$O/seg.runs"
xargs -P "$JOBS" -I{} bash -c 'one "$1"' _ {} < "$O/replay-order.txt" >> "$O/rows.tsv" &
wait $!
REPLAYED=$(wc -l < "$O/replay.txt")
# Snapshot store cap: drop least recently used run sets (any key) while the
# store is over SNAP_CAP_GB.
cap=$(( ${SNAP_CAP_GB:-50} * 1048576 ))
while [ "$(du -sk "$SNAPBASE" | cut -f1)" -gt "$cap" ]; do
	old=$(ls -d "$SNAPBASE"/*/*/ 2>/dev/null | while read -r d; do echo "$(stat -c %Y "$d/.used" 2>/dev/null || stat -c %Y "$d") $d"; done | sort -n | head -1 | cut -d' ' -f2)
	[ -n "$old" ] || break
	rm -rf "$old"
done
# Wall seconds per run for the next sweep's scheduling: batch replays and
# whole or summed segment replays.
{
	cat "$O"/batch/*.out 2>/dev/null | sed -n 's#^[A-Z]* tape=.*/runs/\([^/]*\)/tape .*wall_s=\([0-9.]*\).*#\1 \2#p'
	for f in "$O"/seg/*.log; do [ -f "$f" ] || continue; b=$(basename "$f" .log); sed -n "s#.*wall_s=\([0-9.]*\).*#${b%.*} \1#p" "$f" | head -1; done | awk '{ s[$1] += $2 } END { for (r in s) print r, s[r] }'
	cat "$CACHE/walltimes.txt"
} | awk '!seen[$1]++' > "$CACHE/walltimes.tmp" && mv "$CACHE/walltimes.tmp" "$CACHE/walltimes.txt"

{
	echo "run-sweep $(basename "$W") $LABEL: $(wc -l < "$O/rows.tsv") runs ($REPLAYED replayed$([ "$CHANGED" = 1 ] && echo ", the rest cached: secs cN")) in ${SECONDS}s, JOBS=$JOBS, COVERAGE=$COVERAGE, newest patch $(tail -1 "$O/patches.txt" | cut -d' ' -f2)"
	for s in clean FAIL stale unimpl incomplete; do printf '  %-10s %d\n' "$s" "$(grep -c "^$s	" "$O/rows.tsv")"; done
	echo
	{
		printf 'result\trun\tmode\tticks\tlevel\tsecs\tfirst failure\n'
		awk -F'\t' '$1 != "clean"' "$O/rows.tsv" | sort -t "$(printf '\t')" -k1,1 -k2,2
		awk -F'\t' '$1 == "clean"' "$O/rows.tsv" | sort -t "$(printf '\t')" -k2,2
	} | column -t -s "$(printf '\t')"
} > "$OUT"
cat "$OUT"
grep -q '^FAIL	' "$O/rows.tsv" && exit 1
exit 0
