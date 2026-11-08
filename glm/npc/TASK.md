Lane: npc (branch glm/npc). Round 6 task: runtime world update stops in hellstone/src/tick/.

Round 5 is merged: all seven captured worlds generate exactly (prefix [0,107)), including your p2-worthy pass-32
fix. Now take the fail-closed stops in hellstone/src/tick/ (91; tick_worldgen.c 59 is the runtime world update:
UpdateWorld, tile growth, spreading, ShakeTree and similar). The cover lane keeps hellstone/src/world/; it already
ported ShakeTree's getGoodWorld bomb (9b644120), so check rule 11 (git log --all -S) before each port.
List: grep -rn UNIMPLEMENTED hellstone/src/tick
Reach: the long day/night/biome recordings (v3-*, wl-*), cover's event probes, and port-only probes.
Method per stop: read the C# (WorldGen.cs, Main.cs ...), port with citations, fail-closed on anything partial,
a probe that reaches the arm twice with the same digest, make test, the rule-10 sample check, tape-replay of every
recording touching the changed file, and the batch repro
  env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh dir> RUNS='^(am-|wl-biome|v3-)' scripts/run-sweep.sh $PWD
DEVLOG per batch ("no oracle evidence" unless a recording reaches it). Scratch under ~/luminite-anvil/scratch/npc/.
Finish with a line LANE-DONE when each tick/ stop is ported or listed as unreachable or blocked, with the reason.
