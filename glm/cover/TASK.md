Lane: cover (branch glm/cover). Round 4 task.

Round 3 is merged: moons, Martian Madness and Old One's Army all complete on the port. Now burn down the
fail-closed stops in hellstone/src/world/ (134) and hellstone/src/tick/ (91), except wiring.c, which stays
fail-closed by scope decision D4 (GOAL.md).
List them: grep -rn UNIMPLEMENTED hellstone/src/world hellstone/src/tick | grep -v wiring.c
Biggest: tick/tick_worldgen.c 59 (runtime world update), world/door.c 41, world/tile_interact_stubs.c 17,
world/tile_fall.c 12. Your event probes and the long day/night recordings (v3-*, wl-*) are the reach.

Method per stop: read the C# around the cited line (~/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/), port
the arm with a citation on each branch, keep anything partial fail-closed, check rule 11 first. Evidence: a
port-only probe that reaches the arm and runs it twice with the same digest, make test, the rule-10 sample check,
and tape-replay of every recording touching the changed file. DEVLOG entry per batch, "no oracle evidence" unless
an existing recording reaches it. Scratch under ~/luminite-anvil/scratch/<lane>/ (rule 13). Commit every few
stops. Finish with a line LANE-DONE only when each stop is ported or listed in PROGRESS.md as unreachable or
blocked, with the reason.

Coordinator note (12:00 am): the npc lane now owns hellstone/src/tick/ (runtime world update). You keep hellstone/src/world/ (except wiring.c). Do not start new tick/ ports; finish or hand off any in progress via PROGRESS.md.
