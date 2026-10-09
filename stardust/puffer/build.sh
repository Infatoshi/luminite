#!/usr/bin/env bash
# Build PufferLib's native trainer with the terraria GPU env.
#   stardust/puffer/build.sh [OUT]   (run on Tetra; PUFFERLIB=path, default ~/dev/pufferlib-lum)
# Links ocean/terraria and config/terraria.ini into the PufferLib tree,
# regenerates the arena headers, exports the init blob, builds OUT
# (default puffer_terraria) with -fmad=false so env float math rounds like
# the CPU tick.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
out="${1:-puffer_terraria}"
"$repo/stardust/arena/build.sh" >/dev/null
"$repo/out/arena/parity" --export "$repo/out/arena/arena_init.bin"
"$repo/out/arena/parity" --battle 1 --export "$repo/out/arena/arena_init_battle.bin"
ln -sfn "$here/terraria" "$pl/ocean/terraria"
ln -sfn "$here/terraria/terraria.ini" "$pl/config/terraria.ini"
cd "$pl"
NVCC_EXTRA="-I$repo/stardust/arena -fmad=false ${NVCC_EXTRA_MORE:-}" ./build.sh terraria "$out" --cu
