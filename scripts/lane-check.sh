#!/usr/bin/env bash
# lane-check.sh WORKTREE RUN [MAXTICKS]: lane.sh check's remote side. Build
# tick_tape in WORKTREE, replay the cached oracle run runs/RUN, print the
# first divergence. Two passes, like run-sweep.sh:
#   pass 1  the replay without the state log (RNG draws and state checked
#           every tick, the recorded digests at their ticks; stops at the
#           first mismatch). PASS is the gate's "clean" and ends the check:
#           the state log, its diff and the RNG trace are skipped.
#   pass 2  (pass 1 failed at tick F) the replay with the state log for
#           the window F-WINDOW..F only (statelog_from; WINDOW default 64),
#           cut at F, while statelog.py diff --follow reads it; then the RNG
#           trace comparison. When the state already differs at the
#           window's first tick, the window was too late: the replay runs
#           again with the log from tick 0. Same output as check.sh.
# FULL=1 skips pass 1 and logs the whole run (check.sh's behaviour). KEYS,
# LIMIT, LINES_MAX and XSET as check.sh. Output: WORKTREE/../out-check/NAME/RUN.
set -uo pipefail
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
WT=$1 RUN=$2 MAX=${3:-}
# PENDING=1 checks pending/RUN; RUN may also be a run directory path.
case $RUN in
  */*) R=${RUN%/}; RUN=$(basename $R); RARG=$R ;;
  *) if [ "${PENDING:-0}" = 1 ]; then R=$D/pending/$RUN; RARG=$R; else R=$D/runs/$RUN; RARG=$RUN; fi ;;
esac
[ -d $R/tape ] || { echo "no oracle run $R"; exit 2; }
mode=$(sed -n "s/^player_update = //p" $R/run.conf); mode=${mode:-abort}
mkdir -p $WT/out; cd $WT/hellstone
if ! make -j16 UV_PYTHON=true ../out/hellstone/tick_tape > ../out/check-build.log 2>&1; then
  grep -E "error|warning" ../out/check-build.log | grep -v "^cc \|^/usr" | head -20; echo BUILD FAILED; exit 3; fi
O=$WT/../out-check/$(basename $WT)/$RUN; rm -rf $O; mkdir -p $O
uextra=(); [ -n "$MAX" ] && uextra=(--set ticks=$MAX); [ -n "${XSET:-}" ] && uextra+=(--set $XSET)
# Pass 1 leaves a frozen COW state every SNAP_EVERY ticks (AUX serve_snap);
# a failing pass 2 resumes from one instead of replaying the 0..F prefix.
grep -q snap_every $WT/out/hellstone/tick_tape && uextra+=(--set snap_every=${SNAP_EVERY:-64})
# Slots 21-24 (slot.sh, /tmp/luminite-slots) are the checks' own: batch
# jobs (run-sweep, accept sweeps) use slot.sh's default SLOTS=20, so a lane
# check no longer queues behind a 20-job sweep (waits of a minute and more
# in slot.sh's 5 s poll).
export SLOTS=${CHECK_SLOTS:-24}
# Replays fork from a loaded copy of the run (tick_tape --client).
export TICK_TAPE_SERVER=${TICK_TAPE_SERVER:-1}
SECONDS=0
cut=()
if [ -z "${FULL:-}" ]; then
  $WT/scripts/tape-replay.sh $WT $RARG "${uextra[@]}" > $O/pass1.log 2>&1
  rc=$?
  line=$(grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' $O/pass1.log)
  if [ $rc -eq 0 ] && [ "${line%% *}" = PASS ]; then
    echo "tick_tape rc=0 ${SECONDS}s mode=$mode; pass 1 $line"
    grep '^AUX ' $O/pass1.log | head -5
    echo "no divergence (pass 1 PASS: rand draws and state every tick, recorded digests; state log skipped, FULL=1 runs it)"
    exit 0
  fi
  echo "pass 1 ${SECONDS}s: ${line:-rc=$rc $(tail -n1 $O/pass1.log)}"
  tick=$(printf '%s' "$line" | sed -n 's/^[A-Z]* tick=\([0-9]*\).*/\1/p')
  # The state differs at or before the failing tick: log only that far.
  [ -n "$tick" ] && [ "$tick" -gt 0 ] && { [ -z "$MAX" ] || [ "$tick" -lt "$MAX" ]; } && cut=(--set ticks=$tick)
  SECONDS=0
fi
SL="uv run -q --offline --no-project --with zstandard python $WT/scripts/statelog.py"
from=0
[ -n "${cut[*]:-}" ] && [ -z "${FULL:-}" ] && grep -q statelog_from $WT/out/hellstone/tick_tape && from=$(( ${cut[1]#ticks=} - ${WINDOW:-64} )) && [ $from -lt 0 ] && from=0
pass2() {
  rm -rf $O/statelog $O/tick_tape.done
  local win=(); [ $from -gt 0 ] && win=(--set statelog_from=$from)
  # Through the fork server the log is a delta against the server's capture
  # of the restored state (statelog_base: no full snapshot per window).
  [ "${TICK_TAPE_SERVER:-0}" = 1 ] && grep -q statelog_base $WT/out/hellstone/tick_tape && win+=(--set statelog_base=1)
  replay=(env STATELOG=$O/statelog $WT/scripts/tape-replay.sh $WT $RARG "${uextra[@]}" "${cut[@]}" "${win[@]}")
  ( "${replay[@]}" > $O/c.log 2>&1
    echo $? > $O/tick_tape.rc; touch $O/tick_tape.done ) &
  tt_pid=$!
  $SL diff $R/statelog $O/statelog --follow $O/tick_tape.done --max 1 --keys ${KEYS:-25} --limit ${LIMIT:-60} > $O/diff.txt 2>&1 &
  diff_pid=$!
  wait $tt_pid
  wait $diff_pid
}
# resume2 SOCK: pass 2 against a pass-1 frozen COW state (AUX serve_snap
# tick=T pid=P). The child opens the state log itself, with a full capture
# at its tick T and the gate from T + 1; only the ticks T..F are simulated.
resume2() {
  rm -rf $O/statelog $O/tick_tape.done
  # rng_trace and keep_going like tape-replay's STATELOG block: without
  # keep_going the child aborts at the failing tick and the log ends
  # truncated; without rng_trace the differ sees 0 draws for every tick.
  local rkeys=(--set statelog=$O/statelog --set keep_going=1 --set rng_trace=1 --set statelog_threads=1)
  [ -f $R/statelog/rng-gen.zst ] && rkeys+=(--set rng_trace_gen=1)
  ( $WT/out/hellstone/tick_tape --resume $1 "${cut[@]}" "${rkeys[@]}" > $O/c.log 2>&1
    echo $? > $O/tick_tape.rc; touch $O/tick_tape.done ) &
  tt_pid=$!
  $SL diff $R/statelog $O/statelog --follow $O/tick_tape.done --max 1 --keys ${KEYS:-25} --limit ${LIMIT:-60} > $O/diff.txt 2>&1 &
  diff_pid=$!
  wait $tt_pid
  wait $diff_pid
}
did=0
sline=$(grep -m1 'AUX serve_snap tick=' $O/pass1.log 2>/dev/null)
if [ -n "$sline" ]; then
  stick=$(printf '%s' "$sline" | sed -n 's/.*tick=\([0-9]*\).*/\1/p')
  spid=$(printf '%s' "$sline" | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
  echo "pass 1 left a frozen state at tick $stick: resuming (pid $spid)"
  resume2 /tmp/tick-tape-snap-$(id -u)/$spid.sock
  if [ "$(cat $O/tick_tape.rc)" = 4 ]; then
    echo "frozen state gone; windowed replay instead"
  elif grep -q "^  [^ ]" $O/diff.txt; then
    # Divergent keys print indented under their tick header (sldiff and the
    # Python diff alike); the resumed child's full capture at tick T means a
    # named key is a real divergence, not a window that started too late.
    did=1
  else
    echo "resume diff names no divergent key; windowed replay instead"
  fi
fi
if [ $did = 0 ] && [ -n "$sline" ]; then
  # Keep the resume attempt's own log and diff: pass2 below wipes $O/statelog
  # and rewrites diff.txt (the resumed child's evidence is otherwise lost).
  mv $O/statelog $O/statelog.resume 2>/dev/null
  cp $O/diff.txt $O/diff-resume.txt 2>/dev/null
fi
if [ $did = 0 ]; then
  pass2
  if [ $from -gt 0 ] && grep -q "^tick $from:" $O/diff.txt; then
    echo "state already differs at the window's first tick $from: logging from tick 0"
    from=0; pass2
  fi
fi
rc=$(cat $O/tick_tape.rc)
echo "tick_tape rc=$rc ${SECONDS}s mode=$mode${cut:+ (logged to tick ${cut[1]#ticks=})}; $(grep -c MISMATCH $O/c.log) mismatch lines; $(grep -m1 -E "UNIMPLEMENTED|^FAIL" $O/c.log)"
$SL rng $R/statelog $O/statelog --context 6 > $O/rng.txt 2>&1 &
rng_pid=$!
grep -v "_advancedShadows\[\|SeedArray\[" $O/diff.txt | head -${LINES_MAX:-80}
wait $rng_pid
head -20 $O/rng.txt
if [ -f $R/statelog/rng-gen.zst ] && grep -q rng_trace_gen $WT/out/hellstone/tick_tape; then
  echo "genRand:"
  $SL rng --gen $R/statelog $O/statelog --context 6 2>&1 | head -12
fi
