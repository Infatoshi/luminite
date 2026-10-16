#!/usr/bin/env bash
# build_full_trainer.sh OUT: PufferLib's native trainer with the full
# hellstone GPU tick env (stardust/puffer/hellstone over
# stardust/world/fg_env.cu), for the RTX 3090 (sm_86; NVCC_ARCH).
#
# The gen_full.py units come from build_full.sh (same OPT, same object
# directory, ccache); fg_env.cu and pufferl.cu are compiled -dc and the
# whole set is device-linked. Run gen_full.py first. OUT is relative to
# the PufferLib tree.
#
# The PufferLib tree (PUFFERLIB, default ~/dev/pufferlib-lum) must be at
# PUF_BASE with patches/0002 and 0003 applied, ocean/hellstone linked to
# stardust/puffer/hellstone and config/hellstone.ini to its ini, and NCCL
# in .venv (uv pip install nvidia-nccl-cu13).
#
# Blob for the env (headless, shared tree, sim and liquid):
#   FC_CLIENT=0 FP_SIM_SHARED=1 FP_TREE_SHARED=1 FP_TOUCH_ENVS=16 \
#     FP_TOUCH_TICKS=1000 FP_LIQ_REF=1000 full_cpu export SCENARIO BLOB
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
world="$repo/stardust/world"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
out="$1"
arch="${NVCC_ARCH:-sm_86}"
opt="${OPT:--O3}"
obj="$repo/out/world/obj-$arch$(echo "$opt" | tr -d ' -')"
export PATH=/usr/local/cuda/bin:$PATH
cuda="$(dirname "$(dirname "$(command -v nvcc)")")"
PUF_BASE=6ffa5b10dbbbe4d1e8288367c7d9d3acd3bad4a2
if [ "$(git -C "$pl" rev-parse HEAD)" != "$PUF_BASE" ]; then
    echo "PufferLib $pl is not at $PUF_BASE (patches/ were made against it)" >&2; exit 1
fi
for p in "$here"/patches/0002-*.patch "$here"/patches/0003-*.patch; do
    if ! git -C "$pl" apply --reverse --check "$p" 2>/dev/null; then
        echo "PufferLib patch not applied: $p (git -C $pl apply $p)" >&2; exit 1
    fi
done
for l in ocean/hellstone:"$here/hellstone" config/hellstone.ini:"$here/hellstone/hellstone.ini"; do
    if [ "$(readlink -f "$pl/${l%%:*}")" != "$(readlink -f "${l#*:}")" ]; then
        echo "PufferLib $pl/${l%%:*} must link to ${l#*:}" >&2; exit 1
    fi
done
nccl="$(find "$pl/.venv" -path '*nvidia/nccl' -type d | head -1)"
[ -n "$nccl" ] || { echo "no NCCL in $pl/.venv (uv pip install nvidia-nccl-cu13)" >&2; exit 1; }
t0=$(date +%s)
OPT="$opt" "$world/build_full.sh" >/dev/null
gen="$world/gen"
inc="-I$world -I$gen/hs/include -I$gen/hs/src/tick -I$gen/hs/src/collision -I$gen/hs/src/world -I$repo/out/hellstone/gen"
ccache nvcc -std=c++17 -x cu -rdc=true -DTR_SLIM_CAPS -DTR_CK_FIELD_CACHE=256 -arch="$arch" -fmad=false $opt \
    -Xptxas -w -w -Xcompiler -ffp-contract=off $inc -dc "$world/fg_env.cu" -o "$obj/fg_env-trainer.o" &
env_pid=$!
cd "$pl"
CCACHE_BASEDIR="$pl" ccache nvcc -O2 --threads 0 -arch="$arch" -std=c++17 \
    -I. -Isrc -Iocean/hellstone -Ivendor -I./raylib-5.5_linux_amd64/include \
    -I"$cuda/include" -I"$cuda/include/cccl" -I"$nccl/include" \
    -DENV_HEADER=\"ocean/hellstone/hellstone.cu\" -DENV_NAME=hellstone -DPUFFER_ENV_NAME=\"hellstone\" \
    -DPUFFERLIB_BUILD_MAIN -Xcompiler=-DPLATFORM_DESKTOP -Xcompiler=-fopenmp \
    -Xcompiler=-Wno-narrowing -Xcompiler=-Wno-unreachable-code \
    --diag-suppress=2361 --diag-suppress=111 --diag-suppress=128 \
    -DPUFFER_HELLSTONE -I"$world" -rdc=true -dc src/pufferl.cu -o "$obj/pufferl-hellstone.o"
wait $env_pid
objs="$(sed "s#^#$obj/#; s#\$#.o#" "$gen/units.txt" | while read -r o; do [ -f "$o" ] && echo "$o"; done)"
nvcc -arch="$arch" -rdc=true "$obj/pufferl-hellstone.o" "$obj/fg_env-trainer.o" $objs \
    raylib-5.5_linux_amd64/lib/libraylib.a -L"$cuda/lib64" -L"$nccl/lib" -Xlinker -l:libnccl.so.2 -Xlinker -rpath -Xlinker "$nccl/lib" \
    -lcudart -lnvidia-ml -lcublas -lcusolver -lcurand -lcuda -lcrypto -lzstd \
    -lm -Xlinker=-lpthread -lgomp -lGL -Xlinker --unresolved-symbols=ignore-in-object-files -o "$out"
echo "built $pl/$out in $(( $(date +%s) - t0 )) s"
