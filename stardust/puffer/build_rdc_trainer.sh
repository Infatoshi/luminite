#!/usr/bin/env bash
# build_rdc_trainer.sh OUT [nvcc flags...]: the PufferLib trainer with the
# terraria GPU env in -rdc units. The lift units (stardust/arena/build_rdc.sh
# UNITS_ONLY=1, make + ccache) are compiled once and reused; only
# pufferl.cu + terraria.cu (with -DTG_RDC, the hand-written slim) is
# recompiled for an env change. Flags (e.g. -DTG_CAPS_KS) go to both.
# Run on Tetra after out/arena/qb.sh (generated headers).
#   build_rdc_trainer.sh puffer_terraria_ks2 -DTG_CAPS_KS
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum-v2}"
out="$1"; shift
flags="$*"
export PATH=/usr/local/cuda/bin:$PATH
objs="$(cd "$repo/stardust/arena" && UNITS_ONLY=1 bash build_rdc.sh \
    "$repo/stardust/puffer/terraria/gpu_parity.cu" /dev/null -O2 $flags)"
cd "$pl"
NVCC_EXTRA="-I$repo/stardust/arena -fmad=false -rdc=true -DTG_RDC -DTG_RDC_MAIN $flags" \
    PUF_EXTRA_OBJS="$objs" ./build.sh terraria "$out" --cu
