#!/bin/bash
# anvil: the command ledger (every loop command timed) and the CPU path (full_cpu census, K worlds in parallel); log ledger.log
until grep -q MSTDONE ~/luminite-anvil/fg/mst.log; do sleep 5; done
G=~/dev/luminite-lanes/gpu
SC=~/dev/luminite/out/cs/statelog-dev/scen
export FP_STACK_KB=16
T() { local l=$1; shift; local t0=$(date +%s.%N); "$@" > /dev/shm/ledger.out 2>&1; local rc=$?; printf "%-58s %6.2f s  rc %d\n" "$l" $(echo "$(date +%s.%N) - $t0" | bc) $rc; }
echo "load $(cut -d" " -f1 /proc/loadavg), gpu: $(nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader | tr "\n" ";")"
cd $G/stardust/world
T "build full_gpu (no change)" env OPT=-O3 ./build_full.sh full_gpu.cu ../../out/world/full_gpu_dr
T "build fg_bench (no change)" env OPT=-O3 MAIN_FLAGS=-DFG_ENV_MAIN ./build_full.sh fg_env.cu ../../out/world/fg_bench
T "build full_cpu (no change)" ./build_cpu.sh ../../out/world/full_cpu_fg
T "build trainer (no change)" bash -c "cd ../.. && stardust/puffer/build_full_trainer.sh puffer_hellstone"
T "parity GPU 32 x 300 (two passes)" ../../out/world/full_gpu_dr ../../out/world/train_base.blob /dev/shm/l.res 32 300 1000 gen/cold_sites.txt
grep -E "^pass 1|device memory after" /dev/shm/ledger.out
cd $G
T "parity CPU cmp 32 x 300" env FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/base-v2/scenario /dev/shm/l.res 32
tail -1 /dev/shm/ledger.out
cd stardust/world
T "parity GPU 256 x 1000" ../../out/world/full_gpu_dr ../../out/world/train_base.blob /dev/shm/l.res 256 1000 1000 gen/cold_sites.txt
grep -E "^pass 1" /dev/shm/ledger.out
cd $G
T "parity CPU cmp 256 x 1000 (256 jobs)" env FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/base-v2/scenario /dev/shm/l.res 256
tail -1 /dev/shm/ledger.out
rm -f /dev/shm/l.res
cd stardust/world
T "fg_bench 2048 x 100 random" ../../out/world/fg_bench ../../out/world/train_base.blob 2048 100 1
grep -E "steps/s" /dev/shm/ledger.out
cd ~/dev/pufferlib-lum
T "trainer 10 s, 2048 worlds" ./puffer_hellstone train --env.blob=$G/out/world/train_base.blob --vec.total_agents=2048 --train.max_seconds=10 --base.eval_episodes=0 --base.checkpoint_dir=/dev/shm/lck --base.log_dir=/dev/shm/lck
grep -E "SPS" /dev/shm/ledger.out | tail -1; rm -rf /dev/shm/lck
cd $G
echo "== CPU path: full_cpu census, one world per process, headless"
for liq in 1 0; do for k in 1 16 32; do
  t0=$(date +%s.%N)
  for i in $(seq $k); do FC_CLIENT=0 FC_LIQUID=$liq out/world/full_cpu_fg census $SC/base-v2/scenario 20000 > /dev/shm/cen.$i 2>&1 & done; wait
  t1=$(date +%s.%N)
  t0b=$(date +%s.%N); FC_CLIENT=0 FC_LIQUID=$liq out/world/full_cpu_fg census $SC/base-v2/scenario 0 > /dev/null 2>&1; t1b=$(date +%s.%N)
  printf "liquid %d, %2d worlds x 20000 ticks: %6.2f s wall, load alone %.2f s, %8.0f world-ticks/s after load\n" $liq $k $(echo "$t1-$t0"|bc) $(echo "$t1b-$t0b"|bc) $(echo "$k*20000/($t1-$t0-($t1b-$t0b))"|bc)
done; done
grep -hE "tick|stop|err" /dev/shm/cen.1 | tail -2; rm -f /dev/shm/cen.*
echo LEDGERDONE
