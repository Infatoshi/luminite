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
# XSET) go last. The caller builds tick_tape first. TICK_TAPE=<path> runs
# another build of it (run-sweep's --coverage one).
# PENDING=1 replays pending/RUN instead of runs/RUN; RUN may also be a run
# directory path. Pending runs keep the c.conf written for runs/RUN, so its
# tape path is pointed at the run directory (conf copy in tmp/run-conf).
set -u
W=${1:?usage: tape-replay.sh WORKTREE RUN [args...]}
RUN=${2:?usage: tape-replay.sh WORKTREE RUN [args...]}
shift 2
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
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
[ "$mode" = abort ] && grep -q abort_pins "$TT" && args+=(--set abort_pins=all)
if [ -n "${STATELOG:-}" ]; then
	args+=(--set statelog="$STATELOG" --set keep_going=1 --set rng_trace=1)
	[ -f "$R/statelog/rng-gen.zst" ] && grep -q rng_trace_gen "$TT" && args+=(--set rng_trace_gen=1)
fi
if [ "$conf" = "$R/c.conf" ]; then
	exec "$SLOT" "$TT" "${args[@]}" "$@"
fi
"$SLOT" "$TT" "${args[@]}" "$@"
