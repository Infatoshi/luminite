#!/usr/bin/env bash
# tape-replay.sh WORKTREE RUN [tick_tape args...]: the one way to replay a
# cached oracle run (out/cs/statelog-dev/runs/RUN) on WORKTREE's tick_tape,
# through slot.sh. check.sh and run-sweep.sh both call it, so their replays
# cannot drift apart.
#
# From the run: --conf runs/RUN/c.conf, player_update from run.conf, and for
# abort runs abort_pins=all when the binary knows the key (runs recorded with
# strip 0078 pin every abort tape like an aimed one).
# STATELOG=<dir> adds the state log: statelog=<dir>, keep_going=1,
# rng_trace=1, and rng_trace_gen=1 when the oracle run has rng-gen.zst and
# the binary knows the key (strip 0082). Extra arguments (--set ticks=N, an
# XSET) go last. The caller builds tick_tape first. A run with light.zst
# also checks the light map (below); LIGHT_CHECK=0 skips that. TICK_TAPE=<path> runs
# another build of it (run-sweep's --coverage one).
# TICK_TAPE_SERVER=1 (lane-check.sh, check.sh) replays through tick_tape's
# fork server (--client): the run's input is loaded once per binary and run,
# and every later replay forks from it (about 1.4 s less per replay).
# PENDING=1 replays pending/RUN instead of runs/RUN; RUN may also be a run
# directory path. Pending runs keep the c.conf written for runs/RUN, so its
# tape path is pointed at the run directory (conf copy in tmp/run-conf).
set -u
# Mark slot.sh replays for tick_tape: the state-log and digest-splice
# encoders default to 2 threads (the bytes are the same for any count) so
# many concurrent replays do not oversubscribe the machine.
export LUMINITE_SLOT=1
W=${1:?usage: tape-replay.sh WORKTREE RUN [args...]}
RUN=${2:?usage: tape-replay.sh WORKTREE RUN [args...]}
shift 2
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
SLOT=${SLOT:-$D/slot.sh}
# Verified-section stamps (tick_checkpoint.c): inputs hashed once, not per replay.
export TICK_VERIFY_CACHE=${TICK_VERIFY_CACHE:-$D/verify-cache}
mkdir -p "$TICK_VERIFY_CACHE"
case $RUN in
	*/*) R=${RUN%/}; RUN=$(basename "$R") ;;
	*) if [ "${PENDING:-0}" = 1 ]; then R=$D/pending/$RUN; else R=$D/runs/$RUN; fi ;;
esac
TT=${TICK_TAPE:-$W/out/hellstone/tick_tape}
[ -f "$R/c.conf" ] || { echo "no oracle run $R (c.conf)" >&2; exit 2; }
[ -x "$TT" ] || { echo "no $TT" >&2; exit 2; }
mode=$(sed -n 's/^player_update = //p' "$R/run.conf" 2>/dev/null); mode=${mode:-abort}
conf=$R/c.conf
if [ "$R" != "$D/runs/$RUN" ]; then
	mkdir -p "$D/tmp/run-conf"
	conf=$D/tmp/run-conf/$RUN.$$.conf
	sed "s#$D/runs/$RUN/#$R/#; s#$D/runs/$RUN\$#$R#" "$R/c.conf" > "$conf"
	trap 'rm -f "$conf"' EXIT
fi
args=(--conf "$conf" --set player_update="$mode")
[ "${TICK_TAPE_SERVER:-0}" = 1 ] && grep -q -- "--client" "$TT" && args=(--client "${args[@]}")
[ "$mode" = abort ] && grep -q abort_pins "$TT" && args+=(--set abort_pins=all)
if [ -n "${STATELOG:-}" ]; then
	args+=(--set statelog="$STATELOG" --set keep_going=1 --set rng_trace=1)
	[ -f "$R/statelog/rng-gen.zst" ] && grep -q rng_trace_gen "$TT" && args+=(--set rng_trace_gen=1)
fi
# A recording with a light map (light_log, statelog/light.zst): the replay
# writes its own light log and the three stages (S scan, P per-frame lights,
# B blurred map) must equal the oracle's (scripts/light-check.sh). A mismatch
# is "FAIL tick=T light STAGE ..." and exit 1, after the tick_tape output;
# run-sweep reports that line.
# Not with STATELOG (the caller's partial replays for a state key).
LIGHT=""
if [ -f "$R/statelog/light.zst" ] && [ "${LIGHT_CHECK:-1}" = 1 ] && [ -z "${STATELOG:-}" ]; then
	LIGHT=$D/tmp/light-replay/$RUN.$$
	mkdir -p "$LIGHT"
	cleanup() { rm -rf "$LIGHT"; [ "$conf" = "$R/c.conf" ] || rm -f "$conf"; }
	trap cleanup EXIT
	# The oracle's level: 1 logs B only, 2 adds S and P.
	lvl=$(sed -n 's/^light_log = //p' "$R/run.conf" 2>/dev/null); lvl=${lvl:-2}
	args+=(--set statelog="$LIGHT" --set light_log="$lvl")
	# Only the light log: no state capture.
	grep -q statelog_state "$TT" && args+=(--set statelog_state=0)
fi
if [ "$conf" = "$R/c.conf" ] && [ -z "$LIGHT" ]; then
	exec "$SLOT" "$TT" "${args[@]}" "$@"
fi
"$SLOT" "$TT" "${args[@]}" "$@"
rc=$?
# A replay that did not finish (FAIL, killed) is judged on its own line.
[ -n "$LIGHT" ] && [ "$rc" -eq 0 ] || exit $rc
"$W/scripts/light-check.sh" "$R/statelog" "$LIGHT" || exit 1
exit $rc
