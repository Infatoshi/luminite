#!/bin/bash
# anvil: rebuild (lazy upload, census timer); bench equivalence; CPU path at 20,000 ticks; log cpu3.log
G=~/dev/luminite-lanes/gpu
SC=~/dev/luminite/out/cs/statelog-dev/scen
cd $G/stardust/world || exit 1
OPT="-O3" MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench 2>&1 | grep -E "FAIL|error:|built"
OPT="-O3" ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr 2>&1 | grep -E "FAIL|error:|built"
./build_cpu.sh ../../out/world/full_cpu_fg 2>&1 | grep -E "error|built"
(cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone 2>&1 | grep -E "error:|built" | head)
export FP_STACK_KB=16
for liq in 0 1; do
  t0=$(date +%s.%N)
  FG_LIQUID_OFF=$liq ../../out/world/fg_bench ../../out/world/train_base.blob 2048 500 1 2>&1 | grep -E "steps/s|episodes [0-9]"
  printf "fg_bench 2048 x 500 liquid_off %d: %.1f s wall\n" $liq $(echo "$(date +%s.%N)-$t0"|bc)
done
cd $G
echo "== CPU path, 20,000 ticks per world (day), tick loop timed inside"
for liq in 1 0; do for k in 1 8 16 24 32; do
  for i in $(seq $k); do FC_CLIENT=0 FC_LIQUID=$liq out/world/full_cpu_fg census $SC/base-v2/scenario 20000 > /dev/shm/cen.$i 2>&1 & done; wait
  mx=$(grep -ohE "ticks in [0-9.]+" /dev/shm/cen.* | awk "{print \$3}" | sort -g | tail -1)
  ok=$(grep -l "peak 20000 ticks" /dev/shm/cen.* | wc -l)
  printf "liquid %d, %2d worlds: slowest loop %s s, %d of %d ran all, %8.0f world-ticks/s\n" $liq $k $mx $ok $k $(echo "$k*20000/$mx"|bc)
done; done
rm -f /dev/shm/cen.*
echo CPU3DONE
