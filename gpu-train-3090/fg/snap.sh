#!/bin/bash
# anvil: build full_gpu_dr (-O3), FP_SNAPTEST gates vs full_cpu cmp; log snap.log
G=~/dev/luminite-lanes/gpu
S=~/dev/luminite/out/cs/statelog-dev/scen/base-v2/scenario
cd $G/stardust/world || exit 1
s=$(date +%s)
b=$(OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1); echo "$b" | grep -E "FAIL|error|built" | head -30; echo "$b" | grep -q "error:" && { echo BUILD FAILED; echo SNAPDONE; exit 1; }
echo "T build $(( $(date +%s)-s ))s"
export FP_STACK_KB=16
for cfg in "32 150 300" "256 600 1000" "768 300 600"; do set -- $cfg
  R=/dev/shm/snap_$1.res
  (cd $G/stardust/world && FP_SNAPTEST=$2 ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R $1 $3 1000 gen/cold_sites.txt 2>&1 | grep -E "snaptest|SNAPTEST|^pass|ran all|^cold|^fail|SHARED|error")
  (cd $G && FC_CLIENT=0 out/world/full_cpu_fg cmp $S $R $1 2>&1 | grep -vE " same after" | tail -5)
  rm -f $R
done
echo SNAPDONE $(( $(date +%s)-s ))s
