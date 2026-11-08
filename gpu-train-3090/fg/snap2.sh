#!/bin/bash
# anvil: snaptest bisect at 256 worlds after 600 ticks; log snap2.log
G=~/dev/luminite-lanes/gpu
S=~/dev/luminite/out/cs/statelog-dev/scen/base-v2/scenario
cd $G/stardust/world || exit 1
OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -E "FAIL|error" | head -30
export FP_STACK_KB=16
for cfg in "id 1000" "rev 1" "rev 50" "rev 300"; do set -- $cfg
  R=/dev/shm/snap2.res
  echo "== map $1, 600 + $2 ticks"
  (cd $G/stardust/world && FP_SNAPMAP=$1 FP_SNAPTEST=600 ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R 256 $2 1000 gen/cold_sites.txt 2>&1 | grep -E "SNAPTEST|ran all|SHARED|error")
  (cd $G && FC_CLIENT=0 out/world/full_cpu_fg cmp $S $R 256 2>&1 | grep -vE " same after" | tail -4)
  rm -f $R
done
echo SNAP2DONE
