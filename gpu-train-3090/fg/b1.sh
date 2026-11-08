#!/bin/bash
# anvil: regenerate units, -O3 build of full_gpu (device reset) and fg_bench; log b1.log
cd ~/dev/luminite-lanes/gpu/stardust/world || exit 1
s=$(date +%s)
python3 gen_full.py ../../hellstone | tail -1
OPT="-O3" JOBS=${JOBS:-20} ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -v bashrc | grep -E "FAIL|error|built|units:" | head -20
echo "T full_gpu $(( $(date +%s)-s ))s"
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN JOBS=${JOBS:-20} ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -v bashrc | grep -E "FAIL|error|built|units:|warning" | head -30
echo "T fg_bench $(( $(date +%s)-s ))s"
echo B1DONE
