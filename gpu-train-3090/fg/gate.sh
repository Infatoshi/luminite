#!/bin/bash
# anvil: after b2.sh: scripted parity (plain, device reset), cold-path test, trainer smoke; log gate.log
until grep -q B2DONE ~/luminite-anvil/fg/b2.log; do sleep 5; done
cat ~/luminite-anvil/fg/b2.log
G=~/dev/luminite-lanes/gpu
cd $G || exit 1
S=~/dev/luminite/out/cs/statelog-dev/scen/base-v2/scenario
R=~/luminite-anvil/fg/gate.res
export FP_STACK_KB=16
run() { # label N T [env...]
    local label=$1 n=$2 t=$3; shift 3
    g=$(cd stardust/world && env "$@" ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R $n $t 1000 gen/cold_sites.txt 2>&1)
    c=$(FC_CLIENT=0 out/world/full_cpu_fg cmp $S $R $n 2>&1 | tail -1)
    echo "== $label: $(echo "$g" | grep -E "^pass 1" | sed "s/pass 1: //") | ran all: $(echo "$g" | grep -oE "ran all [0-9]+ ticks: [0-9]+" | sed "s/.*: //") | $(echo "$g" | grep -E "SHARED|replayed") | $c"
    echo "$g" | grep -E "^(cold|fail) " | head -4
}
run "plain 32x300" 32 300 X=1
run "devreset 150, 32x300" 32 300 FP_DEVRESET=150
run "devreset 600, 256x1000" 256 1000 FP_DEVRESET=600
rm -f $R
echo "== cold test (every 4th world goes cold at step 10)"
(cd stardust/world && FG_TEST_COLD=4 ../../out/world/fg_bench ../../out/world/train_base.blob 256 40 1 2>&1 | grep -E "steps/s|episodes|fg_env: ")
echo "== trainer smoke 10 s, 512 worlds"
cd ~/dev/pufferlib-lum && FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt ./puffer_hellstone train --env.blob=$G/out/world/train_base.blob \
    --vec.total_agents=512 --train.horizon=16 --train.minibatch_size=8192 --train.max_seconds=10 --base.eval_episodes=0 \
    --base.checkpoint_dir=$HOME/luminite-anvil/fg/runs/smoke/ck --base.log_dir=$HOME/luminite-anvil/fg/runs/smoke 2>&1 | grep -E "TIME_BUDGET|fg_env: [0-9]|shared tree|SHARED"
echo GATEDONE
