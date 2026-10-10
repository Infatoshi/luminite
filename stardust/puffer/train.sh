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
# PufferLib's end-of-run eval (base.eval_episodes) is recorded in the run's
# log ini; its live dashboard frames before the eval completes count only the
# episodes that ended early (mostly errors), so print the recorded values.
ini="$(find "$dir" -name '*.ini' -newer "$dir/args" | head -1)"
if [ -n "$ini" ]; then
    echo "final eval (last point of $ini):" >> "$dir/train.log"
    grep -E '^env/(score|episode_length|err_rate|kill_share) = ' "$ini" \
        | sed -E 's/= .*,([^,]*)$/= \1/' >> "$dir/train.log" || true
fi
ck="$(find "$dir/checkpoints" -name '*.bin' | sort | tail -1)"
if [ -n "$ck" ] && [ -x "$repo/out/arena/real_eval" ]; then
    hidden="$(grep -oE 'hidden_size=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    layers="$(grep -oE 'num_layers=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    fence="$(grep -oE 'env.fence=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    battle="$(grep -q arena_init_battle "$dir/args" && echo 1 || true)"
    # The King Slime arena (blob arena_init_ks*): the arena-ks scenario, --king 1.
    king="$(grep -q arena_init_ks "$dir/args" && echo 1 || true)"
    ksin=""
    [ -n "$king" ] && ksin="$HOME/dev/luminite/out/cs/statelog-dev/scen/arena-ks/scenario"
    grep -q arena_init_ks_battle "$dir/args" && battle=1
    # The Eye of Cthulhu arena (blob arena_init_eoc*): arena-eoc, --boss 4, no natural spawns.
    boss="$(grep -oE 'env.boss=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    if grep -q arena_init_eoc "$dir/args"; then
        king=""; boss=4
        ksin="$HOME/dev/luminite/out/cs/statelog-dev/scen/arena-eoc/scenario"
    fi
    # The night surface arena (blob arena_init_night*): arena-night, no boss,
    # natural spawns on.
    nightin=""
    if grep -q arena_init_night "$dir/args"; then
        king=""; boss=""
        nightin="$HOME/dev/luminite/out/cs/statelog-dev/scen/arena-night/scenario"
    fi
    # The dawn-crossing arena (blob arena_init_dawn*): arena-dawn, no boss.
    if grep -q arena_init_dawn "$dir/args"; then
        king=""; boss=""
        nightin="$HOME/dev/luminite/out/cs/statelog-dev/scen/arena-dawn/scenario"
    fi
    steps="$(grep -oE 'env.max_steps=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
    for g in 0 1; do
        # Tetra shares heavy CPU work through slot.sh (6 machine-wide slots).
        ${SLOT:-$HOME/dev/luminite/out/cs/statelog-dev/slot.sh} \
        "$repo/out/arena/real_eval" --weights "$ck" ${hidden:+--hidden $hidden} ${layers:+--layers $layers} \
            --episodes 256 --workers 8 --steps ${steps:-1000} --seed0 50000 --greedy $g ${fence:+--fence $fence} ${battle:+--battle $battle} ${king:+--king 1 --input $ksin} ${boss:+--boss $boss --spawns 0 --input $ksin} ${nightin:+--input $nightin} \
            --json "$dir/real_eval_g$g.json" > "$dir/real_eval_g$g.log" 2>&1 || true
    done
fi
echo "done $(date)" >> "$dir/train.log"
