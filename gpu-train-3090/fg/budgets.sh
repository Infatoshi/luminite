#!/bin/bash
# anvil: timed training budgets on the full GPU tick (base-v2 headless), 2 seeds, then evals; log budgets.log
PL=~/dev/pufferlib-lum
G=~/dev/luminite-lanes/gpu
BLOB=$G/out/world/train_base.blob
OUT=~/luminite-anvil/fg/runs
N=2048; H=16; MB=8192; EVAL_EPS=2048; EVAL_SEED=9001
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
gpu() { nvidia-smi --query-compute-apps=pid,used_memory,process_name --format=csv,noheader | tr "\n" ";"; echo; }
cd $PL || exit 1
evalck() { # name ckpt extra...
    local name=$1 ck=$2; shift 2
    echo "== eval $name $(date +%T) gpu: $(gpu)"
    ./puffer_hellstone eval --env.blob=$BLOB --env.seed=$EVAL_SEED --vec.total_agents=$N --train.horizon=$H \
        --base.eval_episodes=$EVAL_EPS ${ck:+--base.load_model_path=$ck} "$@" > $OUT/eval_$name.log 2>&1
    grep -E "CUDA_EVAL|fg_env: [0-9]|fg_env: cold|fg_env: fail|SHARED|shared tree" $OUT/eval_$name.log
    grep -E "episode_length|err_rate|died|hits " $OUT/eval_$name.log | tail -4
}
evalck random "" --env.random_actions=1
for seed in 1 2; do
  for b in 1 10 60; do
    r=s${seed}_${b}s; mkdir -p $OUT/$r
    echo "== train $r $(date +%T) gpu: $(gpu)"
    ./puffer_hellstone train --env.blob=$BLOB --env.seed=$seed --base.seed=$((41 + seed)) --vec.total_agents=$N \
        --train.horizon=$H --train.minibatch_size=$MB --train.max_seconds=$b --base.eval_episodes=0 \
        --base.checkpoint_dir=$OUT/$r/ck --base.log_dir=$OUT/$r > $OUT/$r/train.log 2>&1
    grep -E "TIME_BUDGET|fg_env: [0-9]|fg_env: cold|fg_env: fail|SHARED|shared tree" $OUT/$r/train.log
    grep -E "SPS" $OUT/$r/train.log | tail -1
    ck=$(grep -oE "checkpoint [^ ]+\.bin" $OUT/$r/train.log | tail -1 | cut -d" " -f2)
    evalck $r "$ck"
  done
done
echo "== env only $(date +%T) gpu: $(gpu)"
cd $G/stardust/world
../../out/world/fg_bench $BLOB $N 300 1 2>&1 | grep -E "steps/s|episodes|fg_env: [0-9]"
../../out/world/full_gpu_dr $BLOB - $N 300 1000 gen/cold_sites.txt 2>&1 | grep -E "pass 1|ran all"
../../out/world/full_gpu_dr $BLOB - 2560 300 1000 gen/cold_sites.txt 2>&1 | grep -E "pass 1|ran all"
echo BUDGETSDONE $(date +%T)
