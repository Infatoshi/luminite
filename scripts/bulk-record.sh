#!/usr/bin/env bash
# bulk-record.sh OUT NAME CLASS ID: an oracle recording of one gap-probe
# example (scripts/gap-probe.py) outside runs/: OUT/NAME/{scenario.conf,
# scenario,run.conf,tape,statelog,c.conf}. The scenario is the probe base
# (scen/hv-shoot-674: player at 34136,6960, a zombie at 34400, ammo in
# 54-57) with the probed ID set at scenario time:
#   npc         spawn.npc = ID 160 px right of the player centre; idle, 600 ticks
#   item        inventory slot 0 = ID; select and hold use at the zombie, 300 ticks
#   projectile  spawn.projectile = ID at the player centre, velocity (1,0); idle, 300 ticks
#   buff        player.buff = ID,300; idle, 300 ticks
#   fight       as npc, with the base True Excalibur (674) swung at Main.npc[1]
#               every tick (tape npc1 aim, oracle 0093), 600 ticks
# Full mode, rng_trace, final_checkpoint = manifest, normal slot class.
# With WARM_LIST set, only the scenario is built here and the tape is queued
# for statelog-dev/warm-batch.sh (3.6-3.9x faster per tape than cold).
set -u
OUT=${1:?usage: bulk-record.sh OUT NAME CLASS ID}; name=${2:?}; cls=${3:?}; id=${4:?}
D=${STATELOG_DEV:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev}
BIN=${ORACLE_BIN:-${LUMINITE_ROOT:-$HOME/dev/luminite}/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0}
export PATH=$HOME/.dotnet8:$PATH DOTNET_ROOT=$HOME/.dotnet8
S=$OUT/$name; rm -rf "$S"; mkdir -p "$S/save" "$S/schema-v3" "$S/tmp"
ticks=300; tape=$OUT/tapes/idle.tape
mkdir -p "$OUT/tapes"
printf '# bulk idle\n0, , 34400, 6980, 0, 0, 0\n' > "$OUT/tapes/idle.tape"
printf '# bulk item use (hv-batch)\n0, hotbar1, 34400, 6980, 0, 0, 0\n2, use, 34400, 6980, 0, 0, 0\n' > "$OUT/tapes/use.tape"
printf '# bulk fight: hold use aimed at Main.npc[1] (oracle 0093)\n0, hotbar1, npc1, npc1, 0, 0, 0\n2, use, npc1, npc1, 0, 0, 0\n' > "$OUT/tapes/fight.tape"
sedx=(-e "s#^save_directory = .*#save_directory = $S/save#" -e "s#^schema_directory = .*#schema_directory = $S/schema-v3#")
case $cls in
	npc) ticks=600; sedx+=(-e "s#^spawn.npc = .*#spawn.npc = 3@34400,6960;$id@34306,6981#") ;;
	fight) ticks=600; tape=$OUT/tapes/fight.tape; sedx+=(-e "s#^spawn.npc = .*#spawn.npc = 3@34400,6960;$id@34306,6981#") ;;
	item) tape=$OUT/tapes/use.tape; sedx+=(-e "s#^inventory = 674@0#inventory = $id@0#") ;;
	projectile) extra="spawn.projectile = $id@34146,6981:1,0:0,0:10,1" ;;
	buff) extra="player.buff = $id,300" ;;
	*) echo "unknown class $cls"; exit 2 ;;
esac
{ sed "${sedx[@]}" "$D/scen/hv-shoot-674/scenario.conf"; [ -n "${extra:-}" ] && echo "$extra"; } > "$S/scenario.conf"
(cd "$BIN" && TMPDIR=$S/tmp MONOMOD_HelperDropPath=$S/tmp "$D/slot.sh" "$D/oracle-lock.sh" \
	dotnet tModLoader.dll --luminite-tick scenario --conf "$S/scenario.conf" --output "$S/scenario") > "$S/scenario.log" 2>&1 \
	|| { echo "$name scenario failed: $(tail -n 2 "$S/scenario.log" | tr '\n' ' ' | cut -c1-200)"; exit 1; }
{ cat "$D/base.conf"; echo "input = $S/scenario"; echo "ticks = $ticks"; echo "tape = $tape"; echo "statelog = $S/statelog"
  echo "player_update = full"; echo "rng_trace = 1"; echo "final_checkpoint = manifest"; } > "$S/run.conf"
# WARM_LIST=<file>: queue the tape for statelog-dev/warm-batch.sh (one
# booted oracle for the whole list, oracle strip 0129) instead of recording
# it now; run warm-batch.sh WARM_LIST after the scenarios are built.
if [ -n "${WARM_LIST:-}" ]; then
	printf '%s\t%s\n' "$S/run.conf" "$S/tape" >> "$WARM_LIST"
	echo "$name queued for warm-batch.sh $WARM_LIST"
	exit 0
fi
(cd "$BIN" && TMPDIR=$D/tmp MONOMOD_HelperDropPath=$D/tmp "$D/slot.sh" "$D/oracle-lock.sh" \
	dotnet tModLoader.dll --luminite-tick tape --conf "$S/run.conf" --output "$S/tape") > "$S/oracle.log" 2>&1
rc=$?
printf 'tape = %s\n' "$S/tape" > "$S/c.conf"
find "$S/tape/final/sections" -type f ! -name identity.json -delete 2>/dev/null
echo "$name rc=$rc $(tail -n 1 "$S/oracle.log" | cut -c1-120)"
