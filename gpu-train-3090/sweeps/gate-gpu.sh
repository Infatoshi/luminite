#!/usr/bin/env bash
# gate the gpu worktree: full replay sweep, same settings as gate-anvil.sh
W=~/dev/luminite-lanes/gpu
cd $W || exit 1
L=~/luminite-anvil/sweeps/gpu-$1
(cd hellstone && nice make -j12 UV_PYTHON=true ../out/hellstone/tick_tape > $L.build 2>&1) || { echo BUILDFAIL > $L.log; exit 1; }
rm -rf ~/luminite-anvil/scratch/vc-gate-gpu; mkdir -p ~/luminite-anvil/scratch/vc-gate-gpu
start=$(date +%s)
systemd-run --user --scope --quiet -p MemoryMax=40G -p OOMPolicy=continue flock /tmp/glm-sweep.lock env JOBS=8 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=$HOME/luminite-anvil/scratch/vc-gate-gpu scripts/run-sweep.sh "$W" > $L.log 2>&1
echo "GATEDONE wall $(( $(date +%s) - start ))s" >> $L.log
