#!/usr/bin/env bash
# build_host.sh: the CPU-only arena build against this tree's hellstone (no
# CUDA): the tick objects, the generated slim headers (gen_slim.py,
# gen_device.py), then out/arena/parity (base caps) and out/arena/parity_ks
# (-DTG_CAPS_KS). `make arena-host` at the repo root runs it; a compile
# error exits nonzero with the first errors printed.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
out="$repo/out/arena"
mkdir -p "$out"
make -C "$repo/hellstone" -j"${JOBS:-32}" tick-env > "$out/host-make.log" 2>&1 \
    || { grep -E "error:|Error [0-9]" "$out/host-make.log" | head -20; exit 1; }
cd "$here"
python3 gen_slim.py ../../hellstone/src/tick/tick_sim_layout.inc > /dev/null || exit 1
python3 gen_device.py ../../hellstone > /dev/null || exit 1
cmd="$(cd "$repo/hellstone" && make -s -B -n tick-env 2>/dev/null | grep -- '-o ../out/hellstone/tick_env' | head -1)"
objs="$(echo "$cmd" | tr ' ' '\n' | grep '\.o$' | sed "s#^\.\./#$repo/#" | tr '\n' ' ')"
inc="-I../../hellstone/include -I../../hellstone/src/tick -I../../hellstone/src/collision -I../../hellstone/src/world"
for v in "" "_ks"; do
    def=""
    [ -n "$v" ] && def="-DTG_CAPS_KS"
    g++ -std=c++17 -O2 -ffp-contract=off -fno-strict-aliasing -Wall -Wno-unused-function $def \
        -c arena_host.cpp -o "$out/arena_host$v.o" 2> "$out/host$v.log" \
        || { grep -E "error:" "$out/host$v.log" | head -20; exit 1; }
    cc -std=c11 -O2 -ffp-contract=off -w $def $inc -o "$out/parity$v" parity.c "$out/arena_host$v.o" \
        $objs -lm -lcrypto -lzstd -lstdc++ -lpthread 2> "$out/parity$v.log" \
        || { grep -E "error:" "$out/parity$v.log" | head -20; exit 1; }
done
echo "built $out/parity $out/parity_ks"
