#!/usr/bin/env bash
# Evaluate every Nth checkpoint of a run on the real CPU tick.
#   stardust/puffer/eval_ckpts.sh RUN [EVERY] [EPISODES] [EVALUATOR]
# Writes out/arena/runs/RUN/ckpt_real.jsonl: one line per checkpoint with
# the step count and real_eval's sampled summary.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
run="$1"; every="${2:-1}"; eps="${3:-128}"; bin="${4:-$repo/out/arena/real_eval}"
dir="$repo/out/arena/runs/$run"
hidden="$(grep -oE 'hidden_size=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
layers="$(grep -oE 'num_layers=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
fence="$(grep -oE 'env.fence=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
battle="$(grep -q arena_init_battle "$dir/args" && echo 1 || true)"
out="$dir/ckpt_real.jsonl"; : > "$out"
i=0
for ck in $(find "$dir/checkpoints" -name '*.bin' | sort); do
    i=$((i + 1))
    [ $((i % every)) -eq 0 ] || continue
    step=$((10#$(basename "$ck" .bin)))
    ${SLOT:-$HOME/dev/luminite/out/cs/statelog-dev/slot.sh} \
    "$bin" --weights "$ck" ${hidden:+--hidden $hidden} ${layers:+--layers $layers} \
        --episodes "$eps" --workers 8 --steps 1000 --seed0 70000 --greedy 0 ${fence:+--fence $fence} ${battle:+--battle $battle} --json "$dir/.ck.json" >/dev/null 2>&1 || continue
    python3 -c "import json,sys; s=json.load(open(sys.argv[1]))['summary']; print(json.dumps({'step': int(sys.argv[2]), 'real': s}))" "$dir/.ck.json" "$step" >> "$out"
done
rm -f "$dir/.ck.json"
echo "$out $(wc -l < "$out") checkpoints"
