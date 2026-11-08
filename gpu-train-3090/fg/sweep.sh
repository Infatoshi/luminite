#!/bin/bash
# anvil: 60 s budget sweep of learning rate x entropy coef on the full GPU tick (base-v2 headless), seed 1 then best on seed 2; log sweep.log
PL=~/dev/pufferlib-lum
G=~/dev/luminite-lanes/gpu
BLOB=$G/out/world/train_base.blob
OUT=~/luminite-anvil/fg/runs/sweep
N=2048; H=16; MB=8192; EVAL_EPS=2048; EVAL_SEED=9001
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
gpu() { nvidia-smi --query-compute-apps=pid,used_memory,process_name --format=csv,noheader | tr "\n" ";"; echo; }
mkdir -p $OUT; cd $PL || exit 1
run() { # seed lr ent
    local seed=$1 lr=$2 ent=$3 r=s$1_lr$2_ent$3; mkdir -p $OUT/$r
    echo "== $r $(date +%T) gpu: $(gpu)"
    ./puffer_hellstone train --env.blob=$BLOB --env.seed=$seed --base.seed=$((41 + seed)) --vec.total_agents=$N \
        --train.horizon=$H --train.minibatch_size=$MB --train.max_seconds=60 --base.eval_episodes=0 \
        --train.learning_rate=$lr --train.ent_coef=$ent \
        --base.checkpoint_dir=$OUT/$r/ck --base.log_dir=$OUT/$r > $OUT/$r/train.log 2>&1
    grep -E "SPS" $OUT/$r/train.log | tail -1
    local ck=$(grep -oE "checkpoint [^ ]+\.bin" $OUT/$r/train.log | tail -1 | cut -d" " -f2)
    ./puffer_hellstone eval --headless --env.blob=$BLOB --env.seed=$EVAL_SEED --vec.total_agents=$N --train.horizon=$H \
        --base.eval_episodes=$EVAL_EPS --base.load_model_path=$ck > $OUT/eval_$r.log 2>&1
    echo "RESULT $r $(grep -oE "perf=[0-9.]+" $OUT/eval_$r.log | tail -1) $(grep -E "^fg_env: [0-9]" $OUT/eval_$r.log | tail -1)"
}
evalonly() { # r
    local r=$1 ck=$(grep -oE "checkpoint [^ ]+\.bin" $OUT/$1/train.log | tail -1 | cut -d" " -f2)
    ./puffer_hellstone eval --headless --env.blob=$BLOB --env.seed=$EVAL_SEED --vec.total_agents=$N --train.horizon=$H \
        --base.eval_episodes=$EVAL_EPS --base.load_model_path=$ck > $OUT/eval_$r.log 2>&1
    echo "RESULT $r $(grep -oE "perf=[0-9.]+" $OUT/eval_$r.log | tail -1) $(grep -E "^fg_env: [0-9]" $OUT/eval_$r.log | tail -1)"
}
for lr in 0.003 0.01 0.015 0.03; do for ent in 0.01 0.003; do evalonly s1_lr${lr}_ent${ent}; done; done
best=$(grep ^RESULT ~/luminite-anvil/fg/sweep.log | grep perf= | sed -E "s/.*perf=([0-9.]+).*/\\1 &/" | sort -g | tail -1 | awk '{print $3}')
lr=$(echo $best | sed -E 's/.*_lr([0-9.]+)_ent.*/\1/'); ent=$(echo $best | sed -E 's/.*_ent([0-9.]+)/\1/')
run 2 $lr $ent
echo SWEEPDONE $(date +%T)
