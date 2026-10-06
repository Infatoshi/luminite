#!/usr/bin/env bash
# Build the arena parity harness against the canonical tick objects.
#   stardust/arena/build.sh        regenerate, build out/arena/parity
# Run on Tetra (or any host with a built hellstone tick-env).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
hs="${HELLSTONE_OBJS:-$HOME/dev/luminite}"   # tree whose out/hellstone has tick objects
out="$repo/out/arena"
mkdir -p "$out"
cd "$here"
python3 gen_slim.py "$repo/hellstone/src/tick/tick_sim_layout.inc" >/dev/null
python3 gen_device.py "$repo/hellstone" >/dev/null
# Object list and flags from the tick_env rule of the objects tree.
cmd="$(cd "$hs/hellstone" && make -s -B -n tick-env 2>/dev/null | grep -- '-o ../out/hellstone/tick_env' | head -1)"
objs="$(echo "$cmd" | tr ' ' '\n' | grep '\.o$' | sed "s#^\.\./#$hs/#" | tr '\n' ' ')"
g++ -std=c++17 -O2 -ffp-contract=off -fno-strict-aliasing -Wall -Wno-unused-function \
    -c arena_host.cpp -o "$out/arena_host.o"
cc -std=c11 -O2 -ffp-contract=off -w -I"$repo/hellstone/include" -I"$repo/hellstone/src/tick" \
    -I"$repo/hellstone/src/collision" -I"$repo/hellstone/src/world" \
    -o "$out/parity" parity.c "$out/arena_host.o" $objs -lm -lcrypto -lzstd -lstdc++
echo "built $out/parity"
# Device compile of the same headers (sm_120 by default; NVCC_ARCH to change).
if command -v nvcc >/dev/null; then
    nvcc -std=c++17 -O2 -fmad=false -arch="${NVCC_ARCH:-sm_120}" -Xptxas -w \
        -c devcheck.cu -o "$out/devcheck.o" && echo "device ok"
fi
