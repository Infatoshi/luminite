#!/bin/bash
# anvil: control: plain 256 x 1600 scripted vs CPU (env 146 check); log ctl.log
G=~/dev/luminite-lanes/gpu
S=~/dev/luminite/out/cs/statelog-dev/scen/base-v2/scenario
R=/dev/shm/ctl.res
export FP_STACK_KB=16
(cd $G/stardust/world && ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R 256 1600 1000 gen/cold_sites.txt 2>&1 | grep -E "^pass|ran all|^cold|^fail|SHARED")
(cd $G && FC_CLIENT=0 out/world/full_cpu_fg cmp $S $R 256 2>&1 | grep -vE " same after" | tail -5)
rm -f $R; echo CTLDONE
