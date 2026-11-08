#!/bin/bash
# anvil: CPU path, longer: full_cpu census, K worlds in parallel x 200,000 ticks; log cpu2.log
G=~/dev/luminite-lanes/gpu
SC=~/dev/luminite/out/cs/statelog-dev/scen
cd $G
echo "load $(cut -d" " -f1 /proc/loadavg), cores $(nproc)"
for liq in 1 0; do for k in 1 8 16 24 32; do
  t0=$(date +%s.%N)
  for i in $(seq $k); do FC_CLIENT=0 FC_LIQUID=$liq out/world/full_cpu_fg census $SC/base-v2/scenario 200000 > /dev/shm/cen.$i 2>&1 & done; wait
  t1=$(date +%s.%N)
  ok=$(grep -l "peak 200000 ticks" /dev/shm/cen.* | wc -l)
  printf "liquid %d, %2d worlds x 200000 ticks: %6.2f s wall (%d ran all), %8.0f world-ticks/s after a 0.57 s load\n" $liq $k $(echo "$t1-$t0"|bc) $ok $(echo "$k*200000/($t1-$t0-0.57)"|bc)
done; done
rm -f /dev/shm/cen.*
echo CPU2DONE
