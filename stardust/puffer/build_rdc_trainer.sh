#!/usr/bin/env bash
# build_rdc_trainer.sh OUT [nvcc flags...]: the PufferLib trainer with the
# terraria GPU env in -rdc units. The lift units (stardust/arena/build_rdc.sh
# UNITS_ONLY=1, make + ccache) are compiled once and reused. The trainer
# unit (pufferl.cu + terraria.cu with -DTG_RDC, the hand-written slim) is
# compiled with -dc through ccache at the same time as the lift units, then
# everything is device-linked, so an edit costs the slowest changed unit
# plus the link, and a rebuild with nothing changed is the link alone.
# The compile and link lines are PufferLib build.sh's native trainer lines
# (-O2 --threads 0, bf16) split in two. Flags (e.g. -DTG_CAPS_KS) go to
# both. Run on Tetra after out/arena/qb.sh (generated headers).
#   build_rdc_trainer.sh puffer_terraria_ks2 -DTG_CAPS_KS
# OUT is relative to the PufferLib tree, as with build.sh.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum-v2}"
out="$1"; shift
flags="$*"
export PATH=/usr/local/cuda/bin:$PATH
cuda="$(dirname "$(dirname "$(command -v nvcc)")")"
key="$(echo "trainer $pl $flags" | md5sum | cut -c1-10)"
dir="$repo/out/arena/rdc/$key"
mkdir -p "$dir"
# The PufferLib tree must be commit PUF_BASE with patches/*.patch applied
# (git apply patches/*.patch inside it) and the terraria env linked in:
# ocean/terraria -> stardust/puffer/terraria, config/terraria.ini ->
# stardust/puffer/terraria/terraria.ini.
PUF_BASE=6ffa5b10dbbbe4d1e8288367c7d9d3acd3bad4a2
if [ "$(git -C "$pl" rev-parse HEAD)" != "$PUF_BASE" ]; then
    echo "PufferLib $pl is not at $PUF_BASE (patches/ were made against it)" >&2; exit 1
fi
for p in "$here"/patches/*.patch; do
    if ! git -C "$pl" apply --reverse --check "$p" 2>/dev/null; then
        echo "PufferLib patch not applied: $p (git -C $pl apply $p)" >&2; exit 1
    fi
done
for l in ocean/terraria:"$here/terraria" config/terraria.ini:"$here/terraria/terraria.ini"; do
    if [ "$(readlink -f "$pl/${l%%:*}")" != "$(readlink -f "${l#*:}")" ]; then
        echo "PufferLib $pl/${l%%:*} must link to ${l#*:}" >&2; exit 1
    fi
done
log() { printf '%6.1f s %s\n' "$(echo "$(date +%s.%N) - $t0" | bc)" "$1" >&2; }
t0=$(date +%s.%N)
cd "$pl"
# The trainer unit, in the background while make builds the lift units.
CCACHE_BASEDIR="$pl" ccache nvcc -O2 --threads 0 -arch="${NVCC_ARCH:-native}" -std=c++17 \
    -I. -Isrc -Iocean/terraria -Ivendor -I./raylib-5.5_linux_amd64/include \
    -I"$cuda/include" -I"$cuda/include/cccl" -I/usr/include -Iraylib-5.5_linux_amd64/include \
    -DENV_HEADER=\"ocean/terraria/terraria.cu\" -DENV_NAME=terraria -DPUFFER_ENV_NAME=\"terraria\" \
    -DPUFFERLIB_BUILD_MAIN -Xcompiler=-DPLATFORM_DESKTOP -Xcompiler=-fopenmp \
    -Xcompiler=-Wno-narrowing -Xcompiler=-Wno-unreachable-code \
    --diag-suppress=2361 --diag-suppress=111 --diag-suppress=128 \
    -DPUFFER_TERRARIA -I"$repo/stardust/arena" -fmad=false -rdc=true -DTG_RDC -DTG_RDC_MAIN $flags \
    -dc src/pufferl.cu -o "$dir/pufferl.o" &
main_pid=$!
objs="$(cd "$repo/stardust/arena" && JOBS="${JOBS:-64}" UNITS_ONLY=1 bash build_rdc.sh \
    "$repo/stardust/puffer/terraria/gpu_parity.cu" /dev/null -O2 $flags)" || { kill $main_pid 2>/dev/null; exit 1; }
log "lift units"
wait $main_pid
log "trainer unit"
nvcc -arch="${NVCC_ARCH:-native}" -rdc=true "$dir/pufferl.o" $objs \
    raylib-5.5_linux_amd64/lib/libraylib.a -L"$cuda/lib64" -L/usr/lib/x86_64-linux-gnu \
    -lcudart -lnccl -lnvidia-ml -lcublas -lcusolver -lcurand \
    -lm -Xlinker=-lpthread -lgomp -lGL -o "$out"
log "link"
echo "Built: $out"
