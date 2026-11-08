#!/bin/bash
# anvil: base at statelog, four typed-state lanes, start their drivers
set -e
cd ~/dev/luminite
git fetch -q origin statelog
git branch -f glm-base FETCH_HEAD
git log --oneline -1 glm-base
for L in dust liquid chest gore; do
    G=~/luminite-anvil/glm/$L
    mkdir -p $G ~/luminite-anvil/scratch/$L
    cp ~/luminite-anvil/glm/lanes-new/$L.TASK.md $G/TASK.md
    : > $G/PROGRESS.md
    W=~/dev/luminite-lanes/glm-$L
    if [ ! -d $W ]; then git worktree add -q -b glm/$L $W glm-base; fi
    (cd $W && git log --oneline -1)
    tmux new-session -d -s glm-$L "systemd-run --user --scope --quiet -p MemoryMax=12G -p OOMPolicy=continue bash ~/luminite-anvil/glm/driver2.sh $L"
done
tmux ls | grep glm
