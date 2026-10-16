#!/usr/bin/env bash
# Build the real-tick policy evaluator against the canonical tick objects.
#   stardust/arena/build_eval.sh          build out/arena/real_eval
# Run on Tetra (or any host with a built hellstone tick-env).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
hs="${HELLSTONE_OBJS:-$HOME/dev/luminite}"   # tree whose out/hellstone has tick objects
out="$repo/out/arena"
mkdir -p "$out"
cd "$here"
# Object list from the tick_env rule of the objects tree.
cmd="$(cd "$hs/hellstone" && make -s -B -n tick-env 2>/dev/null | grep -- '-o ../out/hellstone/tick_env' | head -1)"
objs="$(echo "$cmd" | tr ' ' '\n' | grep '\.o$' | sed "s#^\.\./#$hs/#" | tr '\n' ' ')"
[ -n "$objs" ] || { echo "no tick objects under $hs/out/hellstone" >&2; exit 1; }
cc -std=c11 -O2 -march=native -ffp-contract=off -w -I"$repo/hellstone/include" \
    -I"$repo/hellstone/src/tick" -I"$repo/hellstone/src/collision" -I"$repo/hellstone/src/world" \
    -o "$out/real_eval" real_eval.c $objs -lm -lcrypto -lzstd
echo "built $out/real_eval"
