#!/bin/bash
# anvil: export boss-arena blobs the way train_base was (headless, shared tree and sim); log exp.log
G=~/dev/luminite-lanes/gpu
S=~/dev/luminite/out/cs/statelog-dev/scen
cd $G/out/world || exit 1
for sc in arena-eoc arena-night; do
  t0=$(date +%s)
  FC_CLIENT=0 FP_SIM_SHARED=1 FP_TREE_SHARED=1 FP_TOUCH_ENVS=16 FP_TOUCH_TICKS=1000 timeout 2400 ./full_cpu_fg export $S/$sc/scenario $sc.blob 2>&1 | tail -3
  echo "$sc: $(( $(date +%s)-t0 )) s, $(stat -c%s $sc.blob 2>/dev/null) bytes"
done
echo EXPDONE
