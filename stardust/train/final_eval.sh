#!/bin/bash
# final_eval.sh RUN GPU: evaluate RUN's policy and the baselines on the arena env,
# render one episode to a GIF. Writes runs/RUN/eval/*.
set -u
cd "$(dirname "$0")"; R=$1; G=${2:-2}
B=../../out/hellstone/tick_env
A=$(python3 -c "import json; print(json.load(open('runs/$R/config.json'))['env_args'])")
UV="uv run -q --no-project --with numpy --with torch --with pillow --index https://download.pytorch.org/whl/cu130 --index-strategy unsafe-best-match"
O=runs/$R/eval; mkdir -p $O
$UV python evaluate.py $B runs/$R/policy.pt 4 32 $G sample "$A" 2>/dev/null | tail -1 > $O/policy_sample.json
$UV python evaluate.py $B runs/$R/policy.pt 4 32 $G greedy "$A" 2>/dev/null | tail -1 > $O/policy_greedy.json
$UV python evaluate.py $B random 4 32 $G sample "$A" 2>/dev/null | tail -1 > $O/random.json
$UV python diag.py $B scripted $A 2>/dev/null | head -1 > $O/scripted.txt
$UV python diag.py $B runs/$R/policy.pt $A 2>/dev/null > $O/policy_diag.txt
# Render six seeded episodes, keep the one with the most kills.
best=-1
for s in 1 2 3 4 5 6; do
  F=/dev/shm/lum-frames-$R-$s; rm -rf $F; mkdir -p $F
  j=$($UV python evaluate.py $B runs/$R/policy.pt 1 1 $G sample "$A --frames $F" $s 2>/dev/null | tail -1)
  k=$(echo "$j" | python3 -c "import json,sys; print(int(json.loads(sys.stdin.read())['kills_max']))")
  if [ "$k" -gt "$best" ]; then best=$k; echo "$j" | sed "s/}$/, \"seed\": $s}/" > $O/gif_episode.json; rm -rf /dev/shm/lum-frames-$R-best; mv $F /dev/shm/lum-frames-$R-best; else rm -rf $F; fi
done
$UV python make_gif.py /dev/shm/lum-frames-$R-best $O/episode.gif 4 576
rm -rf /dev/shm/lum-frames-$R-best
cat $O/*.json $O/*.txt
