#!/usr/bin/env bash
# Record the best of N real-tick episodes of a run's last checkpoint as a GIF.
#   stardust/puffer/final_gif.sh RUN OUT.gif [N]
# Uses the run's fence/battle settings; sampled actions; seeds 90000+.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
run="$1"; gif="$2"; n="${3:-32}"
dir="$repo/out/arena/runs/$run"
ck="$(find "$dir/checkpoints" -name '*.bin' | sort | tail -1)"
hidden="$(grep -oE 'hidden_size=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
layers="$(grep -oE 'num_layers=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
fence="$(grep -oE 'env.fence=[0-9]+' "$dir/args" | tail -1 | cut -d= -f2 || true)"
battle="$(grep -q arena_init_battle "$dir/args" && echo 1 || true)"
opts="${hidden:+--hidden $hidden} ${layers:+--layers $layers} ${fence:+--fence $fence} ${battle:+--battle $battle}"
tmp="$(mktemp -d)"
# shellcheck disable=SC2086
"$repo/out/arena/real_eval" --weights "$ck" $opts --episodes "$n" --workers 16 --steps 1000 \
    --seed0 90000 --greedy 0 --json "$tmp/pick.json" >/dev/null 2>&1
seed="$(python3 -c "import json,sys; e=json.load(open(sys.argv[1]))['episodes']; b=max((x for x in e if not x['err']), key=lambda x: x['kills']); print(b['seed'], b['kills'])" "$tmp/pick.json")"
set -- $seed
# shellcheck disable=SC2086
"$repo/out/arena/real_eval" --weights "$ck" $opts --episodes 1 --workers 1 --steps 1000 \
    --seed0 "$1" --greedy 0 --frames "$tmp" >/dev/null 2>&1
(cd "$repo/stardust/train" && uv run -q --no-project --with pillow python make_gif.py "$tmp" "$gif" 2 480)
echo "$gif seed $1 kills $2 checkpoint $ck"
rm -rf "$tmp"
