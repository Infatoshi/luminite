#!/bin/bash
# anvil: rebuild fg_bench + trainer; archive smoke (random actions, 2048 worlds); log arch1.log
G=~/dev/luminite-lanes/gpu
cd $G/stardust/world || exit 1
b=$(OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1); echo "$b" | grep -E "error:|built" | head; echo "$b" | grep -q "error:" && { echo ARCH1DONE; exit 1; }
(cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error|built" | head)
export FP_STACK_KB=16 FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt
for a in 0 256; do
  echo "== archive $a slots, random actions, 2048 worlds x 1000 steps"
  FG_ARCH_SLOTS=$a FG_ARCH_P=0.5 ../../out/world/fg_bench ../../out/world/train_base.blob 2048 1000 1 2>&1 | grep -E "archive|steps/s|episodes|fg_env:|error|SHARED"
done
echo ARCH1DONE
