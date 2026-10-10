#!/usr/bin/env bash
# wf-scope.sh RUN...: record each RUN (statelog-dev/runs/RUN/run.conf) on the
# combined 0107+0109 oracle candidate into a scratch dir (never runs/), keeping
# the recording, then replay it with the port's tick_tape at
# waterfall_lights=1 and print one row per run. Adapted from harness2's
# h2-0108/scope1.sh. Env: OUT (scratch), BIN (candidate), TT (tick_tape),
# JOBS (default 8).
set -u
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
BIN=${BIN:-/home/infatoshi/dev/luminite/out/oracle-cand-0108/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0}
OUT=${OUT:-/home/infatoshi/dev/luminite-lanes/out-wf-scope}
TT=${TT:-/home/infatoshi/dev/luminite-lanes/client-world/out/hellstone/tick_tape}
JOBS=${JOBS:-8}
export DOTNET_TieredCompilation=0 PATH=/home/infatoshi/.dotnet8:$PATH DOTNET_ROOT=/home/infatoshi/.dotnet8
mkdir -p "$OUT/rows"
one() {
	local r=$1 S=$OUT/$1 m res
	if [ ! -f "$S/tape/tape.json" ]; then
		rm -rf "$S"; mkdir -p "$S/tmp"
		sed "s#^statelog = .*#statelog = $S/statelog#; /^light_log/d" "$D/runs/$r/run.conf" > "$S/run.conf"
		$D/slot.sh bash -c "cd $BIN && TMPDIR=$S/tmp MONOMOD_HelperDropPath=$S/tmp dotnet tModLoader.dll --luminite-tick tape --conf $S/run.conf --output $S/tape > $S/oracle.log 2>&1"
		# tick_tape reads only identity.json and tape.json of the final checkpoint.
		find "$S/tape/final/sections" -type f ! -name identity.json -delete 2>/dev/null
		rm -rf "$S/tmp"
	fi
	[ -f "$S/tape/tape.json" ] || { echo "$r RECORD-ERROR $(tail -n 1 $S/oracle.log 2>/dev/null)" > "$OUT/rows/$r"; return; }
	echo "tape = $S/tape" > "$S/c.conf"
	m=$(sed -n 's/^player_update = //p' "$S/run.conf")
	res=$($D/slot.sh "$TT" --conf "$S/c.conf" --set player_update=${m:-abort} --set waterfall_lights=1 2>&1 \
		| grep -m1 -E '^(PASS|FAIL|UNIMPLEMENTED)' | cut -c1-200)
	echo "$r ${res:-NO-RESULT}" > "$OUT/rows/$r"
}
export -f one; export D BIN OUT TT
printf '%s\n' "$@" | xargs -P "$JOBS" -I{} bash -c 'one "$1"' _ {}
for r in "$@"; do cat "$OUT/rows/$r"; done
