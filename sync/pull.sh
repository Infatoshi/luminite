#!/usr/bin/env bash
# pull.sh: replay working set Tetra -> Anvil over the LAN, zstd on the wire.
set -u
T=tetra-direct; C=/home/infatoshi/dev/luminite/out/cs
R="rsync -a --compress --compress-choice=zstd --compress-level=1"
mkdir -p $C/statelog-dev $C/tick $C/schema-v2-20260827/standard/capture-a $C/schema-v2-20260827/schema-a
s=$(date +%s)
$R $T:$C/schema-v2-20260827/standard/capture-a/b107 $C/schema-v2-20260827/standard/capture-a/
$R $T:$C/schema-v2-20260827/schema-a/schema $C/schema-v2-20260827/schema-a/
$R --exclude "runs/*/statelog" --exclude runsweep-cache --exclude "logs-*" --exclude "tmp" --exclude "save" --exclude "bak*" --exclude "retired" --exclude "out-world-hb*" --exclude "*.bak*" --exclude scen $T:$C/statelog-dev/ $C/statelog-dev/
ln -sfn $C/tick/statelog-scen $C/statelog-dev/scen
$R $T:$C/tick/store $C/tick/
$R $T:$C/tick/tape-e0-v1 $C/tick/
echo "small done $(( $(date +%s)-s ))s"
mkdir -p $C/tick/statelog-scen
ssh $T "ls $C/tick/statelog-scen" | xargs -P 8 -I{} $R $T:$C/tick/statelog-scen/{} $C/tick/statelog-scen/
echo "ALL DONE $(( $(date +%s)-s ))s"
