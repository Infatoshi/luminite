#!/usr/bin/env bash
# progression.sh: native worldgen to tick scenario, and the early
# progression spine, on the golden start world. Run after run.sh (it reads
# out/golden/golden/scen/base-v2 and the standard capture's boundary 0 that
# testdata.sh unpacks).
#
# 1. worldgen_scen --seed 12345 rebuilds base-v2 from native worldgen: the
#    written scenario's root digest must equal the oracle base-v2 root.
# 2. worldgen_scen --seed 2 writes a world the oracle never generated.
# 3. progression_smoke runs load, 512 idle ticks, chop, mine, ore, place,
#    and the Work Bench / Torch / Furnace / Wooden Sword crafts on base-v2,
#    the rebuilt seed-12345 world and seed 2; every rung must PASS.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
bin=$root/out/hellstone
tmpl=$root/out/golden/golden/scen/base-v2/scenario
work=$root/out/progression-check

make -C "$root/hellstone" -s ../out/hellstone/worldgen_scen ../out/hellstone/progression_smoke
rm -rf "$work"
mkdir -p "$work"
trap 'rm -rf "$work"' EXIT

"$bin/worldgen_scen" --template "$tmpl" --seed 12345 --out "$work/s12345" > "$work/s12345.log" 2>&1 &
p1=$!
"$bin/worldgen_scen" --template "$tmpl" --seed 2 --out "$work/s2" > "$work/s2.log" 2>&1 &
p2=$!
fail=0
wait $p1 || { echo "FAIL worldgen_scen seed 12345"; cat "$work/s12345.log"; fail=1; }
wait $p2 || { echo "FAIL worldgen_scen seed 2"; cat "$work/s2.log"; fail=1; }
[ $fail -eq 0 ] || exit 1

want=$(grep -o '"root":"[0-9a-f]*"' "$tmpl/manifest.json" | head -1)
got=$(grep -o '"root":"[0-9a-f]*"' "$work/s12345/scenario/manifest.json" | head -1)
if [ "$want" != "$got" ]; then
	echo "FAIL worldgen_scen seed 12345 root $got != base-v2 $want"
	exit 1
fi
echo "PASS worldgen_scen seed 12345 rebuilds base-v2 $got $(grep -o 'wall_s=[0-9.]*' "$work/s12345.log" | head -1)"
echo "PASS worldgen_scen seed 2 $(grep -o 'spawn=([0-9,]*)' "$work/s2.log")"

if "$bin/progression_smoke" --scen "$tmpl" --scen "$work/s12345/scenario" \
	--scen "$work/s2/scenario" > "$work/smoke.log" 2>&1; then
	grep '^FUNNEL' "$work/smoke.log" | sed "s|$root/||" | sed 's/^/PASS /'
else
	cat "$work/smoke.log"
	echo "FAIL progression_smoke"
	exit 1
fi
