#!/bin/bash
# anvil: liquid-sync check, then 60 s training: archive off / on / on + cell reward, evals from the save; log arch3.log
G=~/dev/luminite-lanes/gpu
PL=~/dev/pufferlib-lum
BLOB=$G/out/world/train_base.blob
OUT=~/luminite-anvil/fg/runs/arch3
mkdir -p $OUT
cd $G/stardust/world || exit 1
b=$(OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1); echo "$b" | grep -q "error:" && { echo "$b" | grep error: | head; echo ARCH3DONE; exit 1; }
(cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error|built" | head)
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
echo "== liquid check: archive 256, random, 2048 x 500"
FG_ARCH_SLOTS=256 ../../out/world/fg_bench $BLOB 2048 500 1 2>&1 | grep -E "steps/s|liquid|cells"
cd $PL
gpu() { nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader | tr "\n" ";"; echo; }
run() { # name extra-args...
  local r=$1; shift; mkdir -p $OUT/$r
  echo "== train $r $(date +%T) gpu: $(gpu)"
  ./puffer_hellstone train --env.blob=$BLOB --env.seed=1 --base.seed=42 --vec.total_agents=2048 --train.max_seconds=60 \
     --base.eval_episodes=0 --base.checkpoint_dir=$OUT/$r/ck --base.log_dir=$OUT/$r "$@" > $OUT/$r/train.log 2>&1
  grep -E "SPS" $OUT/$r/train.log | tail -1
  grep -E "fg_env: [0-9]|fg_env: cells|liquid|archive of" $OUT/$r/train.log | tail -4
  local ck=$(grep -oE "checkpoint [^ ]+\.bin" $OUT/$r/train.log | tail -1 | cut -d" " -f2)
  ./puffer_hellstone eval --headless --env.blob=$BLOB --env.seed=9001 --vec.total_agents=2048 --train.horizon=16 \
     --base.eval_episodes=2048 --base.load_model_path=$ck > $OUT/eval_$r.log 2>&1
  echo "EVAL $r $(grep -oE "perf=[0-9.]+" $OUT/eval_$r.log | tail -1) | $(grep -E "fg_env: cells" $OUT/eval_$r.log | grep -oE "cells [0-9]+ reached")"
}
SEC=60 run s60_arch_p25 --env.arch_slots=256 --env.arch_p=0.25
SEC=60 run s60_arch_p50 --env.arch_slots=256 --env.arch_p=0.5
SEC=300 run s300_off
SEC=300 run s300_arch_p25 --env.arch_slots=256 --env.arch_p=0.25
SEC=300 run s300_arch_p50 --env.arch_slots=256 --env.arch_p=0.5
echo "== random policy eval"
./puffer_hellstone eval --headless --env.blob=$BLOB --env.seed=9001 --vec.total_agents=2048 --train.horizon=16 --base.eval_episodes=2048 --env.random_actions=1 > $OUT/eval_random.log 2>&1
echo "EVAL random $(grep -oE "perf=[0-9.]+" $OUT/eval_random.log | tail -1) | $(grep -E "fg_env: cells" $OUT/eval_random.log | grep -oE "cells [0-9]+ reached")"
echo ARCH3DONE
