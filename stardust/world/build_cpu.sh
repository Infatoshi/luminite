#!/usr/bin/env bash
# build_cpu.sh OUT: full_cpu (the CPU side of full_parity) against the
# hellstone tick objects (make tick-env first).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
cmd="$(cd "$repo/hellstone" && make -s -B -n tick-env 2>/dev/null | grep -- '-o ../out/hellstone/tick_env' | head -1)"
objs="$(echo "$cmd" | tr ' ' '\n' | grep '\.o$' | sed "s#^\.\./#$repo/#" | tr '\n' ' ')"
cc -std=gnu11 -O2 -ffp-contract=off -w -I"$repo/hellstone/include" -I"$repo/hellstone/src/tick" \
    -I"$repo/hellstone/src/collision" -I"$repo/hellstone/src/world" -I"$repo/out/hellstone/gen" \
    -o "$1" "$here/full_cpu.c" $objs -lm -lcrypto -lzstd -lpthread
echo "built $1"
