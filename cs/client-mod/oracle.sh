#!/usr/bin/env bash
# oracle.sh NAME ORACLE_RUN [key=value ...] [-- launch args]: re-run an oracle tape with the
# client-mod build in tape mode (same harness; e.g. -- -luminitereseed 5000000).
# Writes oracle-runs/NAME/{run.conf,statelog,oracle.log}. Never touches the live oracle.
S=$(cd "$(dirname "$0")" && pwd)  # sources: cs/client-mod in the repo
export S
set -euo pipefail
HERE=${CLIENT_MOD_WORK:-/home/infatoshi/dev/luminite/out/client-mod}  # work dir: tml copy, runs, logs
NAME=$1; ORUN=$2; shift 2
[[ "$ORUN" = /* ]] || ORUN=/home/infatoshi/dev/luminite/out/cs/statelog-dev/runs/$ORUN
BIN=${BIN:-$HERE/tml/src/tModLoader/Terraria/bin/Release/net8.0}
export PATH=/data/gamer-home-20260916/dotnet:$PATH DOTNET_ROOT=/data/gamer-home-20260916/dotnet
R=${ORUNS:-$HERE/oracle-runs}/$NAME; rm -rf "$R"; mkdir -p "$R/tmp"
KV=(); LA=()
while [[ $# -gt 0 ]]; do if [[ "$1" == -- ]]; then shift; LA=("$@"); break; fi; KV+=("$1"); shift; done
grep -v -E "^(statelog|save_directory) *=" "$ORUN/run.conf" > "$R/run.conf"
{ echo "statelog = $R/statelog"; echo "save_directory = $R/save"; for kv in "${KV[@]}"; do echo "${kv/=/ = }"; done; } >> "$R/run.conf"
SECONDS=0
(cd $BIN && TMPDIR=$R/tmp MONOMOD_HelperDropPath=$R/tmp dotnet tModLoader.dll --luminite-tick tape --conf "$R/run.conf" --output "$R/tape" "${LA[@]}") > "$R/oracle.log" 2>&1
rc=$?
find "$R/tape/final/sections" -type f ! -name identity.json -delete 2>/dev/null; printf "tape = %s\n" "$R/tape" > "$R/c.conf"
echo "exit $rc wall ${SECONDS}s" | tee -a "$R/oracle.log"
