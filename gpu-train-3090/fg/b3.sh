#!/bin/bash
# anvil: build fg_bench and the trainer with the state archive; log b3.log
cd ~/dev/luminite-lanes/gpu/stardust/world || exit 1
s=$(date +%s)
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -E "FAIL|error|built" | head -30
cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error|built" | head -30
echo "B3DONE $(( $(date +%s)-s ))s"
