#!/usr/bin/env bash
# portlight.sh RUN ORACLE_RUN_DIR [MAXTICKS]: replay statelog-dev/runs/RUN's tape with the client-world
# tick_tape and light_log=2, then diff its light.zst against ORACLE_RUN_DIR/statelog (S, P, B).
S=$(cd "$(dirname "$0")" && pwd)  # sources: oracle/bootstrap/client-mod in the repo
export S
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
L=$HOME/dev/luminite-lanes/client-world
RUN=$1; B=$2; MAX=${3:-}
O=$HOME/dev/luminite-lanes/out-check/client-world/pl-$RUN; rm -rf $O; mkdir -p $O
(cd $L/hellstone && make -j16 UV_PYTHON=true ../out/hellstone/tick_tape > $O/build.log 2>&1) || { grep -E "error" $O/build.log | head; echo BUILD FAILED; exit 3; }
extra=(); [ -n "$MAX" ] && extra=(--set ticks=$MAX)
$L/out/hellstone/tick_tape --conf $( [ -f $B/c.conf ] && echo $B/c.conf || echo $D/runs/$RUN/c.conf ) --set statelog=$O/statelog --set keep_going=1 --set player_update=full --set light_log=2 --set rng_trace=1 "${extra[@]}" > $O/c.log 2>&1
echo "tick_tape rc=$? $(grep -m1 -E 'UNIMPLEMENTED|^FAIL' $O/c.log | cut -c1-200)"
cd ${CLIENT_MOD_WORK:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/client-mod}
for s in S P B; do uv run -q --no-project --with zstandard --with numpy python $S/lightlog.py diff $B/statelog $O/statelog --stage $s --show 3 | tail -4; done
cd $D
uv run -q --no-project --with zstandard python ../../parity/statelog.py diff $B/statelog $O/statelog --max 1 --keys 25 --limit 40 | grep -v "_advancedShadows\[\|SeedArray\[" | head -12
uv run -q --no-project --with zstandard python ../../parity/statelog.py rng $B/statelog $O/statelog --context 3 | head -10
