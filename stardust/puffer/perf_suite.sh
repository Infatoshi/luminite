#!/usr/bin/env bash
# Sim performance measurements for the report, on one otherwise idle GPU.
#   stardust/puffer/perf_suite.sh GPU OUT_DIR [TRAINER_BIN]
# 1. env-only steps/s vs env count over full 1000-step episodes (random actions)
# 2. the same without the observation kernels
# 3. trainer steps/s, L2 persistence off and on
# 4. kernel time split (env vs policy) from one nsys capture
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
gpu="$1"; out="$2"; bin="${3:-puffer_terraria}"; mkdir -p "$out"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
blob="$repo/out/arena/arena_init.bin"
export CUDA_VISIBLE_DEVICES="$gpu"
"$repo/out/arena/bench_env" "$blob" 1000 4096 8192 16384 32768 65536 131072 262144 > "$out/bench_full.txt" 2>&1
"$repo/out/arena/bench_env" --skip-obs "$blob" 1000 16384 65536 > "$out/bench_noobs.txt" 2>&1
cd "$pl"
for l2 in 0 80; do
  for agents in 16384 32768; do
    timeout 90 ./$bin train --train.total_timesteps=5000000000 --vec.total_agents=$agents \
      --policy.hidden_size=256 --policy.num_layers=2 --train.minibatch_size=131072 --env.l2_persist_mb=$l2 \
      > "$out/train_l2_${l2}_${agents}.log" 2>&1
  done
done
timeout 150 nsys profile -o "$out/train_nsys" --force-overwrite true --trace=cuda --cuda-graph-trace=node \
  --duration=30 --delay=40 ./$bin train --train.total_timesteps=5000000000 --vec.total_agents=32768 \
  --policy.hidden_size=256 --policy.num_layers=2 --train.minibatch_size=131072 > "$out/train_nsys.log" 2>&1
nsys stats --report cuda_gpu_kern_sum --format csv "$out/train_nsys.nsys-rep" > "$out/kern_sum.csv" 2>/dev/null
echo done > "$out/DONE"
