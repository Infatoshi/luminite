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
# The three caps variants build in parallel: base, _ks (-DTG_CAPS_KS) and
# _eow (-DTG_CAPS_EOW, the Eater of Worlds arena).
one() {
    local v=$1 def=""
    [ "$v" = "_ks" ] && def="-DTG_CAPS_KS"
    [ "$v" = "_eow" ] && def="-DTG_CAPS_EOW"
    g++ -std=c++17 -O2 -ffp-contract=off -fno-strict-aliasing -Wall -Wno-unused-function $def \
        -c arena_host.cpp -o "$out/arena_host$v.o" 2> "$out/host$v.log" || return 1
    cc -std=c11 -O2 -ffp-contract=off -w $def $inc -o "$out/parity$v" parity.c "$out/arena_host$v.o" \
        $objs -lm -lcrypto -lzstd -lstdc++ -lpthread 2> "$out/parity$v.log" || return 1
}
pids=()
for v in "" "_ks" "_eow"; do one "$v" & pids+=($!); done
fail=0
for p in "${pids[@]}"; do wait "$p" || fail=1; done
if [ $fail = 1 ]; then
    grep -hE "error:" "$out"/host*.log "$out"/parity.log "$out"/parity_ks.log "$out"/parity_eow.log 2>/dev/null | head -20
    exit 1
fi
echo "built $out/parity $out/parity_ks $out/parity_eow"
