#!/bin/bash
# anvil: after budgets.sh: headless evals (2,048 episodes, env seed 9001) of every checkpoint and a uniform random policy; log evals.log
until grep -q BUDGETSDONE ~/luminite-anvil/fg/budgets.log; do sleep 10; done
PL=~/dev/pufferlib-lum
G=~/dev/luminite-lanes/gpu
BLOB=$G/out/world/train_base.blob
OUT=~/luminite-anvil/fg/runs
N=2048; H=16; EVAL_EPS=2048; EVAL_SEED=${EVAL_SEED:-9001}
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
gpu() { nvidia-smi --query-compute-apps=pid,used_memory,process_name --format=csv,noheader | tr "\n" ";"; echo; }
cd $PL || exit 1
evalck() { # name ckpt extra...
    local name=$1 ck=$2; shift 2
    echo "== eval $name $(date +%T) gpu: $(gpu)"
    ./puffer_hellstone eval --headless --env.blob=$BLOB --env.seed=$EVAL_SEED --vec.total_agents=$N --train.horizon=$H \
        --base.eval_episodes=$EVAL_EPS ${ck:+--base.load_model_path=$ck} "$@" > $OUT/eval_$name.log 2>&1
    grep -E "CUDA_EVAL|fg_env: [0-9]|fg_env: cold|fg_env: fail|SHARED|shared tree" $OUT/eval_$name.log
    grep -E "score  |episode_length|err_rate|died|hits " $OUT/eval_$name.log | tail -4
}
evalck random "" --env.random_actions=1
evalck untrained ""
for seed in 1 2; do
  for b in 1 10 60; do
    r=s${seed}_${b}s
    ck=$(grep -oE "checkpoint [^ ]+\.bin" $OUT/$r/train.log | tail -1 | cut -d" " -f2)
    evalck $r "$ck"
  done
done
echo EVALSDONE $(date +%T)
