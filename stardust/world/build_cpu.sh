#!/usr/bin/env bash
# build_cpu.sh OUT: full_cpu (the CPU side of full_parity) against the
# hellstone tick objects built with the GPU env's slot caps (TR_SLIM_CAPS,
# in out/hellstone-slim; hellstone's own builds keep the game's caps).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
slim=(OUT=../out/hellstone-slim EXTRA_CFLAGS=-DTR_SLIM_CAPS)
(cd "$repo/hellstone" && make -s -j"${JOBS:-24}" "${slim[@]}" tick-env >/dev/null)
cmd="$(cd "$repo/hellstone" && make -s -B -n "${slim[@]}" tick-env 2>/dev/null | grep -- '-o ../out/hellstone-slim/tick_env' | head -1)"
objs="$(echo "$cmd" | tr ' ' '\n' | grep '\.o$' | sed "s#^\.\./#$repo/#" | tr '\n' ' ')"
cc -std=gnu11 -O2 -ffp-contract=off -w -DTR_SLIM_CAPS -I"$repo/hellstone/include" -I"$repo/hellstone/src/tick" \
    -I"$repo/hellstone/src/collision" -I"$repo/hellstone/src/world" -I"$repo/out/hellstone/gen" \
    -o "$1" "$here/full_cpu.c" $objs -Wl,--wrap=tr_liquid_update_liquid -lm -lcrypto -lzstd -lpthread
echo "built $1"
