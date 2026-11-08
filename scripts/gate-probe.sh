#!/usr/bin/env bash
# gate-probe.sh WORKTREE [RUN-REGEX]: which NPC types do recorded runs bring
# to the Projectile.Damage NPC gate (Projectile.cs 10385, combat.c
# combat_supported_npc) that its allow-list does not admit, and what happens
# when they are let through.
#
# Builds tick_tape with -DTR_NPC_COMBAT_LANE_PENDING=3 (admit every type,
# print GATE-PROBE lines) into out/hellstone-probe, replays every cached
# run (or those matching RUN-REGEX), JOBS at a time, and prints one
# line per refused type: the runs that reach it and each run's result with
# the gate open (PASS means the oracle agrees through the hit and death
# effects, so the type can be admitted on that fixture's evidence).
# Replays are light, so they skip the slot gate, as run-sweep.sh does.
# Per-run logs: ../out-gate-probe/<tree>/RUN.log.
set -uo pipefail
W=$(cd "${1:?usage: gate-probe.sh WORKTREE [RUN-REGEX]}" && pwd)
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
JOBS=${JOBS:-20}
O=$(dirname "$W")/out-gate-probe/$(basename "$W")
rm -rf "$O"; mkdir -p "$O"
SECONDS=0
CF="-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror -DTR_NPC_COMBAT_LANE_PENDING=3"
(cd "$W/hellstone" && make -j16 UV_PYTHON=true OUT=../out/hellstone-probe CFLAGS="$CF" \
	../out/hellstone-probe/tick_tape > "$O/build.log" 2>&1) \
	|| { echo "probe build failed: $O/build.log" >&2; exit 3; }
export W O
probe() {
	local r=$1
	TICK_TAPE="$W/out/hellstone-probe/tick_tape" "$W/scripts/tape-replay.sh" "$W" "$r" > "$O/$r.log" 2>&1
	local res
	res=$(grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' "$O/$r.log" | cut -c1-120)
	grep -o 'GATE-PROBE npc type=[0-9-]*' "$O/$r.log" | sort -u | sed "s/^GATE-PROBE npc type=//" \
		| while read -r t; do printf '%s\t%s\t%s\n' "$t" "$r" "${res:-no result}"; done
}
export -f probe
for d in "$D"/runs/*/; do
	r=$(basename "$d"); [ "$r" = retired ] && continue
	[ -f "$d/c.conf" ] && [ -f "$d/tape/tape.json" ] || continue
	printf '%s\n' "$r" | grep -Eq "${2:-.}" && echo "$r"
done | xargs -P "$JOBS" -I{} bash -c 'probe "$1"' _ {} > "$O/hits.tsv"
n=$(ls "$O"/*.log 2>/dev/null | grep -vc build.log)
echo "gate-probe $(basename "$W"): $n runs in ${SECONDS}s; refused types reached: $(cut -f1 "$O/hits.tsv" | sort -un | wc -l)"
sort -t "$(printf '\t')" -k1,1n -k2,2 "$O/hits.tsv" | awk -F'\t' '
	$1 != t { if (t != "") print ""; t = $1; printf "type %s:", t }
	{ printf "\n  %-28s %s", $2, $3 }
	END { if (t != "") print "" }'
