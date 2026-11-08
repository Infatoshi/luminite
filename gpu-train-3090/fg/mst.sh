#!/bin/bash
# anvil: 300 s training on three starts (base, eoc, night; liquids frozen), evals per start on the vanilla game; log mst.log
G=~/dev/luminite-lanes/gpu
PL=~/dev/pufferlib-lum
W=$G/out/world
BLOB=$W/train_base.blob
ST=$W/arena-eoc.blob,$W/arena-night.blob
OUT=~/luminite-anvil/fg/runs/mst
mkdir -p $OUT
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
cd $PL
gpu() { nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader | tr "\n" ";"; echo; }
train() { # name extra-args...
  local r=$1; shift; mkdir -p $OUT/$r
  echo "== train $r $(date +%T) gpu: $(gpu)"
  ./puffer_hellstone train --env.blob=$BLOB --env.seed=1 --base.seed=42 --vec.total_agents=2048 --train.max_seconds=300 \
     --base.eval_episodes=0 --base.checkpoint_dir=$OUT/$r/ck --base.log_dir=$OUT/$r "$@" > $OUT/$r/train.log 2>&1
  grep -E "SPS" $OUT/$r/train.log | tail -1
  grep -E "fg_env: [0-9]|fg_env: cells|changed tiles|by start" $OUT/$r/train.log | tail -4
}
ev() { # label checkpoint blob
  local t0=$(date +%s)
  ./puffer_hellstone eval --headless --env.blob=$3 --env.seed=9001 --vec.total_agents=2048 --train.horizon=16 \
     --base.eval_episodes=2048 --base.load_model_path=$2 > $OUT/eval_$1.log 2>&1
  echo "EVAL $1 $(grep -oE "perf=[0-9.]+" $OUT/eval_$1.log | tail -1) | $(grep -E "fg_env: cells" $OUT/eval_$1.log | grep -oE "cells [0-9]+ reached") | $(( $(date +%s)-t0 )) s"
}
ck() { grep -oE "checkpoint [^ ]+\.bin" $1 | tail -1 | cut -d" " -f2; }
train mix3 --env.liquid_off=1 --env.starts=$ST
train mix3_arch --env.liquid_off=1 --env.starts=$ST --env.arch_slots=256 --env.arch_p=0.25
BASE=$(ck ~/luminite-anvil/fg/runs/fid1/s300_liqoff/train.log)
for p in base:$BASE mix3:$(ck $OUT/mix3/train.log) mix3_arch:$(ck $OUT/mix3_arch/train.log); do
  n=${p%%:*}; c=${p#*:}
  for b in train_base arena-eoc arena-night; do ev ${n}_on_${b} $c $W/$b.blob; done
done
for b in arena-eoc arena-night; do
  t0=$(date +%s)
  ./puffer_hellstone eval --headless --env.blob=$W/$b.blob --env.seed=9001 --vec.total_agents=2048 --train.horizon=16 --base.eval_episodes=2048 --env.random_actions=1 > $OUT/eval_random_$b.log 2>&1
  echo "EVAL random_on_$b $(grep -oE "perf=[0-9.]+" $OUT/eval_random_$b.log | tail -1) | $(( $(date +%s)-t0 )) s"
done
echo MSTDONE
