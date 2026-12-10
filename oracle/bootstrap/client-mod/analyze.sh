#!/usr/bin/env bash
# analyze.sh CLIENT_RUN ORACLE_STATELOG: rngcmp + firstdiv into logs/an-CLIENT_RUN-*.txt
S=$(cd "$(dirname "$0")" && pwd)  # sources: oracle/bootstrap/client-mod in the repo
export S
HERE=${CLIENT_MOD_WORK:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/client-mod}  # work dir: tml copy, runs, logs
cd $HERE
C=runs/$1/statelog; O=$2
IG="$(cat $S/ignore-client-statics.re)|^rn:|^wk:Main\.liquid\[|^co:Main\.(dust|gore)\["
PY="uv run -q --offline --no-project --with zstandard python"
# Independent readers of the same logs: run side by side (rngcmp streams; firstdiv is the long one).
$PY $S/rngcmp.py $O $C --show 40 > logs/an-$1-rng.txt 2>&1 &
$PY $S/firstdiv.py $O $C --ignore "$IG" --top 400 > logs/an-$1-fd.txt 2>&1 &
wait
echo done $1
