#!/usr/bin/env bash
# Build bench_env (env-only GPU throughput) with the trainer's flags.
#   stardust/puffer/build_bench.sh [OUT]   (run on Tetra after build.sh exported the blob)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
out="${1:-$repo/out/arena/bench_env}"
"$repo/stardust/arena/build.sh" >/dev/null
cd "$pl"
nvcc -std=c++17 -O3 -fmad=false -arch="${NVCC_ARCH:-sm_120}" -lineinfo \
    -DPRECISION_FLOAT -I. -Isrc -Ivendor -Iraylib-5.5_linux_amd64/include \
    -I"$repo/stardust/arena" -I"$here/terraria" ${BENCH_FLAGS:-} \
    "$here/terraria/bench_env.cu" -o "$out" -lcurand
echo "built $out"
nvcc -std=c++17 -O3 -fmad=false -arch="${NVCC_ARCH:-sm_120}" \
    -DPRECISION_FLOAT -I. -Isrc -Ivendor -Iraylib-5.5_linux_amd64/include \
    -I"$repo/stardust/arena" -I"$here/terraria" -Xcompiler -ffp-contract=off \
    "$here/terraria/gpu_parity.cu" -o "$(dirname "$out")/gpu_parity" -lcurand
echo "built $(dirname "$out")/gpu_parity"
