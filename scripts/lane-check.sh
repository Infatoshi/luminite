#!/usr/bin/env bash
# lane-check.sh WORKTREE RUN [MAXTICKS]: lane.sh check's Tetra side. Build
# tick_tape in WORKTREE, replay the cached oracle run runs/RUN, print the
# first divergence. Two passes, like run-sweep.sh:
#   pass 1  the replay without the state log (RNG draws and state checked
#           every tick, the recorded digests at their ticks; stops at the
#           first mismatch). PASS is the gate's "clean" and ends the check:
#           the state log, its diff and the RNG trace are skipped.
#   pass 2  (pass 1 failed) the replay with the state log, cut at the
#           failing tick, while statelog.py diff --follow reads it; then the
#           RNG trace comparison. Same output as out/cs/statelog-dev/check.sh.
# FULL=1 skips pass 1 and logs the whole run (check.sh's behaviour). KEYS,
# LIMIT, LINES_MAX and XSET as check.sh. Output: WORKTREE/../out-check/NAME/RUN.
set -uo pipefail
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
WT=$1 RUN=$2 MAX=${3:-}
R=$D/runs/$RUN
[ -d $R/tape ] || { echo "no oracle run $R"; exit 2; }
mode=$(sed -n "s/^player_update = //p" $R/run.conf); mode=${mode:-abort}
mkdir -p $WT/out; cd $WT/hellstone
if ! make -j16 UV_PYTHON=true ../out/hellstone/tick_tape > ../out/check-build.log 2>&1; then
  grep -E "error|warning" ../out/check-build.log | grep -v "^cc \|^/usr" | head -20; echo BUILD FAILED; exit 3; fi
O=$WT/../out-check/$(basename $WT)/$RUN; rm -rf $O; mkdir -p $O
uextra=(); [ -n "$MAX" ] && uextra=(--set ticks=$MAX); [ -n "${XSET:-}" ] && uextra+=(--set $XSET)
# Slots 21-24 (slot.sh, /tmp/luminite-slots) are the checks' own: batch
# jobs (run-sweep, accept sweeps) use slot.sh's default SLOTS=20, so a lane
# check no longer queues behind a 20-job sweep (waits of a minute and more
# in slot.sh's 5 s poll).
export SLOTS=${CHECK_SLOTS:-24}
SECONDS=0
cut=()
if [ -z "${FULL:-}" ]; then
  $WT/scripts/tape-replay.sh $WT $RUN "${uextra[@]}" > $O/pass1.log 2>&1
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
replay=(env STATELOG=$O/statelog $WT/scripts/tape-replay.sh $WT $RUN "${uextra[@]}" "${cut[@]}")
( "${replay[@]}" > $O/c.log 2>&1
  echo $? > $O/tick_tape.rc; touch $O/tick_tape.done ) &
tt_pid=$!
cd $D
uv run -q --no-project --with zstandard python statelog.py diff $R/statelog $O/statelog --follow $O/tick_tape.done --max 1 --keys ${KEYS:-25} --limit ${LIMIT:-60} > $O/diff.txt 2>&1 &
diff_pid=$!
wait $tt_pid
rc=$(cat $O/tick_tape.rc)
echo "tick_tape rc=$rc ${SECONDS}s mode=$mode${cut:+ (logged to tick ${cut[1]#ticks=})}; $(grep -c MISMATCH $O/c.log) mismatch lines; $(grep -m1 -E "UNIMPLEMENTED|^FAIL" $O/c.log)"
uv run -q --no-project --with zstandard python statelog.py rng $R/statelog $O/statelog --context 6 > $O/rng.txt 2>&1 &
rng_pid=$!
wait $diff_pid
grep -v "_advancedShadows\[\|SeedArray\[" $O/diff.txt | head -${LINES_MAX:-80}
wait $rng_pid
head -20 $O/rng.txt
if [ -f $R/statelog/rng-gen.zst ] && grep -q rng_trace_gen $WT/out/hellstone/tick_tape; then
  echo "genRand:"
  uv run -q --no-project --with zstandard python statelog.py rng --gen $R/statelog $O/statelog --context 6 2>&1 | head -12
fi
