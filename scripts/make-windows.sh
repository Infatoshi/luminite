#!/usr/bin/env bash
# make-windows.sh: sampled windows for long fixtures with mid-run oracle checkpoints (tape/tick-N):
# an oracle recording of WIN ticks from each checkpoint (and from tick 0), in runs/F-wN.
# make-windows.sh F...; WIN (default 2000) ticks per window; CK=N only the tick-N window.
set -u
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
WD=${WD:-/home/infatoshi/dev/luminite-lanes/out-windows}
BIN=/home/infatoshi/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0
export DOTNET_TieredCompilation=0 PATH=/home/infatoshi/.dotnet8:$PATH DOTNET_ROOT=/home/infatoshi/.dotnet8
WIN=${WIN:-2000}
for F in "$@"; do
  S=$D/runs/$F
  for ck in "" $(ls -d $S/tape/tick-* 2>/dev/null); do
    # CK=N builds only the window from tape/tick-N (CK=0: from the run input).
    if [ -n "${CK:-}" ]; then [ "${ck##*tick-}" = "$CK" ] || { [ -z "$ck" ] && [ "$CK" = 0 ]; } || continue; fi
    if [ -z "$ck" ]; then n=0; input=$(grep -E "^input *=" $S/run.conf | sed "s/.*= *//"); else n=${ck##*tick-}; input=$ck; fi
    name=$F-w$n; R=$WD/runs/$name; rm -rf $R; mkdir -p $R
    grep -vE "^(input|ticks|statelog|checkpoint_every|output_overwrite) *=" $S/run.conf > $R/run.conf
    { echo "input = $input"; echo "ticks = $WIN"; echo "statelog = $R/statelog"; echo "output_overwrite = true"; } >> $R/run.conf
    t=$SECONDS
    (cd $BIN && TMPDIR=$D/tmp MONOMOD_HelperDropPath=$D/tmp flock -s $D/oracle-bin.lock dotnet tModLoader.dll --luminite-tick tape --conf "$R/run.conf" --output "$R/tape") > $R/oracle.log 2>&1
    echo "$name oracle rc=$? $((SECONDS-t))s"
  done
done
echo WINDOWS_DONE
