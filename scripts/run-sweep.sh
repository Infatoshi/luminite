#!/usr/bin/env bash
# run-sweep.sh WORKTREE [OUT]: replay every cached oracle run under
# out/cs/statelog-dev/runs against WORKTREE's tick_tape and print one table
# row per run. The integrator's pre-push gate.
#
# runs/retired/ (superseded runs, kept) is skipped.
# Every replay goes through scripts/tape-replay.sh, the same path check.sh
# uses (c.conf, player_update, abort_pins, and with STATELOG the state-log
# keys).
# Pass 1 (every run): the replay without the state log. It checks RNG draws
# and state every tick and the recorded digests, and stops at the first
# mismatch.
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
# .synced-commit (written by lane.sh sync) or else its Tetra git HEAD.
#
# Jobs go through slot.sh (machine-wide slots, free-memory guard); JOBS
# (default 20, slot.sh's limit) at a time: 543 runs took 409 s at 20 and
# 696 s at 16 on 2026-10-07. RUNS=<regex> limits the runs (testing).
# Output: OUT (default WORKTREE/../out-runsweep/NAME/table.txt) and per-run logs
# beside it. Exit 1 if any row is FAIL.
set -u
W=$(cd "${1:?usage: run-sweep.sh WORKTREE [OUT]}" && pwd)
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
STRIP=/home/infatoshi/dev/luminite/cs/strip
SLOT=${SLOT:-$D/slot.sh}
JOBS=${JOBS:-20}
KEY_MAX_TICKS=${KEY_MAX_TICKS:-20000}
O=$(dirname "$W")/out-runsweep/$(basename "$W")
OUT=${2:-$O/table.txt}
rm -rf "$O/runs"
mkdir -p "$O/runs"
SECONDS=0

(cd "$W/hellstone" && make -j16 UV_PYTHON=true ../out/hellstone/tick_tape > "$O/build.log" 2>&1) \
	|| { echo "tick_tape build failed: $O/build.log" >&2; exit 3; }

# The tree's commit: a lane synced from the Mac carries .synced-commit
# (lane.sh sync); its Tetra git HEAD is not what was synced.
if [ -f "$W/.synced-commit" ]; then
	LABEL="$(cat "$W/.synced-commit")"
else
	LABEL="$(git -C "$W" rev-parse --short HEAD 2>/dev/null || echo '?') (Tetra git HEAD)"
fi

# Patch install times, oldest first: "mtime number".
for p in "$STRIP"/[0-9][0-9][0-9][0-9]-*.patch; do
	n=$(basename "$p"); echo "$(stat -c %Y "$p") ${n%%-*}"
done | sort -n > "$O/patches.txt"
NEWEST=$(tail -1 "$O/patches.txt" | cut -d' ' -f1)
export W D SLOT O KEY_MAX_TICKS NEWEST

one() {
	local r=$1 R=$D/runs/$1 mode ticks t0 level line rc first key tick stale res t_start dc
	t_start=$SECONDS
	mode=$(sed -n 's/^player_update = //p' "$R/run.conf" 2>/dev/null); mode=${mode:-abort}
	ticks=$(sed -n 's/^ticks = //p' "$R/run.conf" 2>/dev/null); ticks=${ticks:-?}
	t0=$(stat -c %Y "$R/run.conf" 2>/dev/null || echo 0)
	level=$(awk -v t="$t0" '$1 <= t { n = $2 } END { print n ? n : "?" }' "$O/patches.txt")
	stale=0; [ "$t0" -lt "$NEWEST" ] && stale=1
	if [ ! -f "$R/c.conf" ] || [ ! -f "$R/tape/tape.json" ]; then
		printf 'incomplete\t%s\t%s\t%s\t%s\t%s\tno c.conf or tape.json\n' "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))"; return
	fi
	"$W/scripts/tape-replay.sh" "$W" "$r" > "$O/runs/$r.log" 2>&1
	rc=$?
	line=$(grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' "$O/runs/$r.log")
	if [ "$rc" -eq 0 ] && [ "${line%% *}" = PASS ]; then
		printf 'clean\t%s\t%s\t%s\t%s\t%s\t-\n' "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))"; return
	fi
	first=${line:-"rc=$rc $(grep -v '^debug' "$O/runs/$r.log" | tail -1)"}
	first=$(printf '%s' "$first" | sed -E 's/(expected|actual)=([0-9a-f]{12})[0-9a-f]{52}/\1=\2/g' | cut -c1-110)
	key=""
	tick=$(printf '%s' "$line" | sed -n 's/^FAIL tick=\([0-9]*\).*/\1/p')
	if [ -n "$tick" ] && [ -f "$R/statelog/state.zst" ] && [ "$tick" -le "$KEY_MAX_TICKS" ]; then
		rm -rf "$O/runs/$r.sl"
		STATELOG="$O/runs/$r.sl" "$W/scripts/tape-replay.sh" "$W" "$r" --set ticks="$tick" > "$O/runs/$r.sl.log" 2>&1
		key=$(cd "$W" && uv run -q --no-project --with zstandard python scripts/statelog.py diff \
			"$R/statelog" "$O/runs/$r.sl" --max 1 --keys 1 --limit 1 2>&1 \
			| grep -v '_advancedShadows\[\|SeedArray\[' | awk '/^tick [0-9]+:/ { t = $2; sub(/:$/, "", t) } /^  [^ ]/ && t { sub(/^  /, ""); print "state " t " " $0; exit } /no (observed )?divergence/ { print "state: no divergence before the failing tick"; exit }')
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
	printf '%s\t%s\t%s\t%s\t%s\t%s\t%s%s\n' "$res" "$r" "$mode" "$ticks" "$level" "$((SECONDS - t_start))" "$first" "${key:+; $(printf '%s' "$key" | cut -c1-140)}"
}
export -f one

# Longest runs first, so they do not finish last.
for d in "$D"/runs/*/; do
	r=$(basename "$d"); [ "$r" = retired ] && continue; t=$(sed -n 's/^ticks = //p' "$d/run.conf" 2>/dev/null); echo "${t:-0} $r"
done | sort -rn | cut -d' ' -f2 | grep -E "${RUNS:-.}" | xargs -P "$JOBS" -I{} bash -c 'one "$1"' _ {} > "$O/rows.tsv"

{
	echo "run-sweep $(basename "$W") $LABEL: $(wc -l < "$O/rows.tsv") runs in ${SECONDS}s, JOBS=$JOBS, newest patch $(tail -1 "$O/patches.txt" | cut -d' ' -f2)"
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
