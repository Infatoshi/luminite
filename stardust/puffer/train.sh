#!/usr/bin/env bash
# Train the terraria GPU env with PufferLib and evaluate on the real tick.
#   stardust/puffer/train.sh RUN GPU [--section.key=value ...]
# Run on Tetra inside tmux (runs can pass 25 minutes). Writes
# out/arena/runs/RUN/: train.log (dashboard), args, checkpoints/, and,
# when training ends, real_eval.json (the last checkpoint on the real
# CPU tick, 256 episodes, sampled actions) and gpu_eval (PufferLib eval).
set -euo pipefail
run="$1"; gpu="$2"; shift 2
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
bin="${PUFFER_BIN:-puffer_terraria}"
dir="$repo/out/arena/runs/$run"
mkdir -p "$dir/checkpoints"
echo "$bin $*" > "$dir/args"
cd "$pl"
CUDA_VISIBLE_DEVICES="$gpu" "./$bin" train --base.checkpoint_dir="$dir/checkpoints" \
    --base.log_dir="$dir" "$@" > "$dir/train.log" 2>&1 || echo "train rc=$?" >> "$dir/train.log"
ck="$(find "$dir/checkpoints" -name '*.bin' | sort | tail -1)"
if [ -n "$ck" ] && [ -x "$repo/out/arena/real_eval" ]; then
    hidden="$(grep -oE 'hidden_size=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    layers="$(grep -oE 'num_layers=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    fence="$(grep -oE 'env.fence=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    battle="$(grep -q arena_init_battle "$dir/args" && echo 1 || true)"
    for g in 0 1; do
        "$repo/out/arena/real_eval" --weights "$ck" ${hidden:+--hidden $hidden} ${layers:+--layers $layers} \
            --episodes 256 --workers 24 --steps 1000 --seed0 50000 --greedy $g ${fence:+--fence $fence} ${battle:+--battle $battle} \
            --json "$dir/real_eval_g$g.json" > "$dir/real_eval_g$g.log" 2>&1 || true
    done
fi
echo "done $(date)" >> "$dir/train.log"
