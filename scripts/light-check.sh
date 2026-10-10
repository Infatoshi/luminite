#!/usr/bin/env bash
# light-check.sh ORACLE_STATELOG REPLAY_STATELOG: the light-map gate for a
# recording with light.zst. The replay's light log (tick_tape light_log=2)
# must equal the oracle's at all three stages: S (tile scan), P (per-frame
# lights), B (blurred map), with no tolerances (cs/client-mod/lightlog.py
# diff); a stage the oracle did not log is skipped. Prints "LIGHT <stages>
# equal (N records each)" and exits 0, or
# "FAIL tick=T light STAGE: ..." and exits 1. tape-replay.sh and run-sweep.sh
# (batch replays) both call it.
set -u
A=${1:?usage: light-check.sh ORACLE_STATELOG REPLAY_STATELOG}
B=${2:?usage: light-check.sh ORACLE_STATELOG REPLAY_STATELOG}
LL=$(cd "$(dirname "$0")/../cs/client-mod" && pwd)/lightlog.py
done_st=""
for st in S P B; do
	out=$(uv run -q --no-project --with zstandard --with numpy python "$LL" diff "$A" "$B" \
		--stage $st --show 1 --sparkle 0 --cosmetic 0 2>&1)
	n=$(printf '%s\n' "$out" | sed -n 's/^records differing: //p')
	cnt=$(printf '%s\n' "$out" | sed -n "s/^\([0-9]*\) vs \([0-9]*\) $st records$/\1 \2/p")
	# A stage the oracle did not log (light_log 1 has B only) is not compared.
	[ "${cnt% *}" = 0 ] && continue
	done_st="$done_st $st"
	if [ "${n:-x}" != 0 ] || [ -z "$cnt" ] || [ "${cnt% *}" != "${cnt#* }" ]; then
		t=$(printf '%s\n' "$out" | sed -n "s/^$st tick \([0-9]*\).*/\1/p; s/^header differs: A tick \([0-9]*\).*/\1/p" | head -1)
		why=$(printf '%s\n' "$out" | grep -m1 -E "^$st tick|^header|Error" | cut -c1-120)
		[ -z "$cnt" ] && why="light log unreadable: $why"
		echo "FAIL tick=${t:-0} light $st: ${n:-?} records differ (${cnt:-no} records); $why"
		exit 1
	fi
done
[ -n "$done_st" ] || { echo "FAIL tick=0 light: the oracle light log has no S, P or B records"; exit 1; }
echo "LIGHT${done_st} equal (${cnt% *} records each)"
