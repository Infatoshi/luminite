#!/bin/bash
# anvil: CPU path liquid off (fixed), trainer 10 s with lazy upload, quick parity regressions; log cpu4.log
G=~/dev/luminite-lanes/gpu
SC=~/dev/luminite/out/cs/statelog-dev/scen
W=$G/out/world
cd $G
echo "load $(cut -d" " -f1 /proc/loadavg)"
for liq in 0 1; do for k in 1 16 32; do
  rm -f /dev/shm/cen.*
  for i in $(seq $k); do FC_CLIENT=0 FC_LIQUID=$liq out/world/full_cpu_fg census $SC/base-v2/scenario 20000 > /dev/shm/cen.$i 2>&1 & done; wait
  mx=$(grep -ohE "ticks in [0-9.]+" /dev/shm/cen.* | awk "{print \$3}" | sort -g | tail -1)
  ok=$(grep -l "peak 20000 ticks" /dev/shm/cen.* | wc -l)
  printf "liquid %d, %2d worlds: slowest loop %s s, %d of %d ran all, %8.0f world-ticks/s\n" $liq $k $mx $ok $k $(echo "$k*20000/$mx"|bc)
done; done
rm -f /dev/shm/cen.*
export FP_STACK_KB=16
cd ~/dev/pufferlib-lum
t0=$(date +%s.%N)
FG_COLD_SITES=$G/stardust/world/gen/cold_sites.txt ./puffer_hellstone train --env.blob=$W/train_base.blob --vec.total_agents=2048 --train.max_seconds=10 --base.eval_episodes=0 --base.checkpoint_dir=/dev/shm/lck --base.log_dir=/dev/shm/lck > /dev/shm/tr.out 2>&1
printf "trainer 10 s, 2048 worlds: %.1f s wall\n" $(echo "$(date +%s.%N)-$t0"|bc)
grep -E "SPS" /dev/shm/tr.out | tail -1; grep -E "fg_env: [0-9]|night|tree unchanged" /dev/shm/tr.out | tail -4; rm -rf /dev/shm/lck /dev/shm/tr.out
cd $G
R=/dev/shm/c4.res
g() { (cd stardust/world && env "$@" ../../out/world/full_gpu_dr ../../out/world/train_base.blob $R 32 300 1000 gen/cold_sites.txt 2>&1 | grep -E "^pass 1|SHARED|differs" ); }
g X=1; echo "  plain: $(FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/base-v2/scenario $R 32 | tail -1)"
g FP_DEVRESET=150 FP_STARTS=$W/arena-eoc.blob FP_START=mix; echo "  mix: $(FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/base-v2/scenario $R 32 | tail -1) | $(FC_CLIENT=0 out/world/full_cpu_fg cmp $SC/arena-eoc/scenario $R.s1 32 | tail -1)"
rm -f $R $R.s1
echo CPU4DONE
