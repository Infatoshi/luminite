#!/usr/bin/env bash
# gate-anvil.sh TAG: full replay sweep of ~/dev/luminite on Anvil, queued on the shared sweep lock.
cd ~/dev/luminite || exit 1
(cd hellstone && nice make -j12 UV_PYTHON=true ../out/hellstone/tick_tape > ~/luminite-anvil/sweeps/$1.build 2>&1) || { echo BUILDFAIL > ~/luminite-anvil/sweeps/$1.log; exit 1; }
rm -rf ~/luminite-anvil/scratch/vc-gate-*; mkdir -p ~/luminite-anvil/scratch/vc-gate-$1
start=$(date +%s)
systemd-run --user --scope --quiet -p MemoryMax=40G -p OOMPolicy=continue flock /tmp/glm-sweep.lock env JOBS=8 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=$HOME/luminite-anvil/scratch/vc-gate-$1 scripts/run-sweep.sh "$HOME/dev/luminite" > ~/luminite-anvil/sweeps/$1.log 2>&1
echo "GATEDONE wall $(( $(date +%s) - start ))s" >> ~/luminite-anvil/sweeps/$1.log
