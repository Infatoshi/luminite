#!/usr/bin/env bash
# run.sh: replay the committed oracle golden set with the native tick and
# fail on any difference. No oracle, dotnet or game install is needed.
#
# oracle-golden.tar.zst holds one start world (scen/base-v2, the oracle's
# small seed-12345 world after its scenario setup), two action tapes and three
# oracle runs of 1,024 ticks each. Per tick the oracle recorded the number of
# Main.rand draws and the RNG state; on the last tick, the root digest of the
# whole world checkpoint. tick_tape replays each run from the start world and
# checks both every tick (about 1.3 s per run).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out=$root/out/golden
tt=$root/out/hellstone/tick_tape

(cd "$here" && sha256sum -c --quiet SHA256SUMS)
[ -x "$tt" ] || make -C "$root/hellstone" -s ../out/hellstone/tick_tape
rm -rf "$out"
mkdir -p "$out"
zstd -dc "$here/oracle-golden.tar.zst" | tar -C "$out" -x
python3 -I "$here/relocate.py" "$out/golden"

fail=0
for run in "$out"/golden/runs/*/; do
	name=$(basename "$run")
	if "$tt" --conf "$run/c.conf" > "$out/$name.log" 2>&1; then
		echo "PASS golden $name $(grep -o 'ticks=[0-9]* wall_s=[0-9.]*' "$out/$name.log")"
	else
		echo "FAIL golden $name (log $out/$name.log)"
		tail -3 "$out/$name.log"
		fail=1
	fi
done
exit $fail
