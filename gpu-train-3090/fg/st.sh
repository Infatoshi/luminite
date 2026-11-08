#!/bin/bash
# anvil: starts (other saves in the batch): build, parity gates, bench; log st.log
until grep -q FID1DONE ~/luminite-anvil/fg/fid1.log; do sleep 5; done
G=~/dev/luminite-lanes/gpu
cd $G/stardust/world || exit 1
s=$(date +%s)
OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -E "FAIL|error:|built" | head -20
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -E "FAIL|error:|built" | head -20
(cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error:|built" | head)
echo "builds $(( $(date +%s)-s )) s"
cd $G
SC=~/dev/luminite/out/cs/statelog-dev/scen
W=$G/out/world
R=/dev/shm/st.res
export FP_STACK_KB=16
cmp1() { # results scenario
    FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/$2/scenario $1 256 2>&1 | tail -1
}
run() { # label N T [env...]
    local label=$1 n=$2 t=$3; shift 3
    local t0=$(date +%s)
    g=$(cd stardust/world && env "$@" ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R $n $t 1000 gen/cold_sites.txt 2>&1)
    echo "== $label: $(echo "$g" | grep -E "^pass 1" | sed "s/pass 1: //") | $(echo "$g" | grep -oE "ran all [0-9]+ ticks: [0-9]+") | $(( $(date +%s)-t0 )) s GPU"
    echo "$g" | grep -E "^(cold|fail) |SHARED|differs|start [0-9]:|FP_START|snaptest|error" | head -6
}
run "no starts, devreset 150, 32x300" 32 300 FP_DEVRESET=150; echo "   cpu base-v2: $(cmp1 $R base-v2)"
run "start 1 (eoc), devreset 150, 32x300" 32 300 FP_DEVRESET=150 FP_STARTS=$W/arena-eoc.blob FP_START=1; echo "   cpu arena-eoc: $(cmp1 $R arena-eoc)"
run "start 2 (night), devreset 150, 32x300" 32 300 FP_DEVRESET=150 FP_STARTS=$W/arena-eoc.blob,$W/arena-night.blob FP_START=2; echo "   cpu arena-night: $(cmp1 $R arena-night)"
run "mix base/eoc, devreset 600, 256x1000" 256 1000 FP_DEVRESET=600 FP_STARTS=$W/arena-eoc.blob FP_START=mix; echo "   cpu base-v2 half: $(cmp1 $R base-v2) | cpu arena-eoc half: $(cmp1 $R.s1 arena-eoc)"
run "start 1 (eoc) + archive reversed, devreset 100, snap 300, 128x600" 128 600 FP_DEVRESET=100 FP_STARTS=$W/arena-eoc.blob FP_START=1 FP_SNAPTEST=300; echo "   cpu arena-eoc: $(cmp1 $R arena-eoc)"
run "liquid off, mix base/night, devreset 300, 128x600" 128 600 FP_LIQUID=0 FP_DEVRESET=300 FP_STARTS=$W/arena-night.blob FP_START=mix; echo "   cpu base-v2 half: $(FC_CLIENT=0 FC_LIQUID=0 out/world/full_cpu_fg cmp $SC/base-v2/scenario $R 256 2>&1 | tail -1) | cpu night half: $(FC_CLIENT=0 FC_LIQUID=0 out/world/full_cpu_fg cmp $SC/arena-night/scenario $R.s1 256 2>&1 | tail -1)"
rm -f $R $R.s1
cd stardust/world
for cfg in "0 0" "1 0" "1 256"; do set -- $cfg
  echo "== bench starts base,eoc,night liquid_off $1 arch_slots $2, 2048 x 500 random"
  FG_STARTS=$W/arena-eoc.blob,$W/arena-night.blob FG_LIQUID_OFF=$1 FG_ARCH_SLOTS=$2 ../../out/world/fg_bench ../../out/world/train_base.blob 2048 500 1 2>&1 | grep -E "steps/s|episodes [0-9]|fg_env: |start [0-9]"
done
echo STDONE
