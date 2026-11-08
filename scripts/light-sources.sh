#!/usr/bin/env bash
# light-sources.sh WORKTREE RUN [OUT]: replay statelog-dev/runs/RUN on the
# oracle with light_log = 3 (light sources) and on WORKTREE's tick_tape with
# light_log = 2, then name the AddLight sites the port misses
# (scripts/light-sources.py). OUT (default out-light-sources/RUN beside the
# worktree) keeps both state logs. Both runs go through slot.sh; the oracle
# replay is a scratch recording, the run's own recording is untouched.
# RUN may also be an absolute run directory (bulk recordings outside runs/).
set -u
W=$(cd "${1:?usage: light-sources.sh WORKTREE RUN [OUT]}" && pwd); r=${2:?usage}
D=${STATELOG_DEV:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev}
BIN=${ORACLE_BIN:-${LUMINITE_ROOT:-$HOME/dev/luminite}/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0}
case "$r" in /*) R=$r; r=$(basename "$R") ;; *) R=$D/runs/$r ;; esac
O=${3:-$(dirname "$W")/out-light-sources/$r}
rm -rf "$O"; mkdir -p "$O/or"
grep -vE "^(statelog|output_overwrite|light_log) *=" "$R/run.conf" > "$O/or/run.conf"
{ echo "statelog = $O/or/statelog"; echo "output_overwrite = true"; echo "light_log = 3"; } >> "$O/or/run.conf"
(export DOTNET_TieredCompilation=0 PATH=$HOME/.dotnet8:$PATH DOTNET_ROOT=$HOME/.dotnet8
 cd "$BIN" && TMPDIR=$D/tmp MONOMOD_HelperDropPath=$D/tmp "$D/oracle-lock.sh" \
	"$D/slot.sh" dotnet tModLoader.dll --luminite-tick tape --conf "$O/or/run.conf" --output "$O/or/tape") > "$O/or.log" 2>&1
"$D/slot.sh" "$W/out/hellstone/tick_tape" --conf "$R/c.conf" --set player_update=full \
	--set statelog="$O/port" --set light_log=2 --set keep_going=1 > "$O/port.log" 2>&1
echo "$r: $(uv run -q --offline --no-project --with zstandard --with numpy python "$W/scripts/light-sources.py" "$O/or/statelog" "$O/port" 2>&1 | tail -1)"
