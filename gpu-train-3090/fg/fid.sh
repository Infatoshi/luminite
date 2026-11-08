#!/bin/bash
# anvil: liquid_off switch: build, parity of the switched game (GPU vs CPU), bench archive x liquid; log fid.log
G=~/dev/luminite-lanes/gpu
cd $G/stardust/world || exit 1
s=$(date +%s)
OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -E "FAIL|error:|built"
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -E "FAIL|error:|built"
./build_cpu.sh ../../out/world/full_cpu_fg 2>&1 | tail -1
(cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error:|built" | head)
echo "builds $(( $(date +%s)-s )) s"
cd $G
S=~/dev/luminite/out/cs/statelog-dev/scen/base-v2/scenario
R=/dev/shm/fid.res
export FP_STACK_KB=16
run() { # label N T cpuenv [gpuenv...]
    local label=$1 n=$2 t=$3 ce=$4; shift 4
    local t0=$(date +%s)
    g=$(cd stardust/world && env "$@" ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R $n $t 1000 gen/cold_sites.txt 2>&1)
    c=$(env FC_CLIENT=0 $ce out/world/full_cpu_fg cmp $S $R $n 2>&1 | tail -1)
    echo "== $label: $(echo "$g" | grep -E "^pass 1" | sed "s/pass 1: //") | $(echo "$g" | grep -oE "ran all [0-9]+ ticks: [0-9]+") | $c | $(( $(date +%s)-t0 )) s"
    echo "$g" | grep -E "^(cold|fail) " | head -4
}
run "vanilla 32x300" 32 300 X=1 X=1
run "liquid off 32x300" 32 300 FC_LIQUID=0 FP_LIQUID=0
run "liquid off 256x1000" 256 1000 FC_LIQUID=0 FP_LIQUID=0
run "liquid off, devreset 600, 256x1000" 256 1000 FC_LIQUID=0 FP_LIQUID=0 FP_DEVRESET=600
run "liquid off, cpu vanilla (must differ) 32x300" 32 300 X=1 FP_LIQUID=0
rm -f $R
cd stardust/world
for cfg in "0 0" "1 0" "0 256" "1 256"; do set -- $cfg
  echo "== bench liquid_off $1 arch_slots $2, 2048 x 500 random"
  FG_LIQUID_OFF=$1 FG_ARCH_SLOTS=$2 FG_ARCH_ANY=1 ../../out/world/fg_bench ../../out/world/train_base.blob 2048 500 1 2>&1 | grep -E "steps/s|episodes [0-9]|cells|follow"
done
echo FIDDONE
