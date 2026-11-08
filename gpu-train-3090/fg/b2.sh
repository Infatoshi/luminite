#!/bin/bash
# anvil: rebuild full_gpu_dr, fg_bench and the trainer from the final sources; log b2.log
cd ~/dev/luminite-lanes/gpu/stardust/world || exit 1
s=$(date +%s)
OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -E "FAIL|error|built"
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -E "FAIL|error|built"
cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | tail -1
echo "B2DONE $(( $(date +%s)-s ))s"
