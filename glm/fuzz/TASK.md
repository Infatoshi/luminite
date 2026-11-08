Lane: fuzz (branch glm/fuzz). Round 5 task.

Round 4 is merged (player/ classification, statelog ce225e5d). Your classification lists stops blocked only on
probe reach. Build that reach, then port what it reaches:
- new probe keys in hellstone/tests/tick_tape.c (port-only, default off): dash (dash 2/3 accessories),
  sleeping/sitting (bed and chair use), crafting hover (CollectGuideRecipes, open-chest/void-bag/alchemy
  crafting access), portable chests (piggy bank/safe/forge/void vault range), shimmer, frozen/tongued/pulley
  states, rocket-wing time, melee-enchant items;
- item SetDefaults for the probes come from the extracted tables, never typed by hand;
- then port the player/ stops each new key reaches (mount sitting/sleeping offsets, rope DashMovement,
  dash.c, item_consume MouthPosition, wings gates, quick_actions catch-alls, melee_hit StatusNPC,
  equips projectile spawns, find_recipes, coins allow-list, extra_jumps allow-list).
Multiplayer-only and mod-only arms stay fail-closed. Leave npc/ and projectile/ to the npc lane.

Method per stop: read the C# around the cited line (~/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/), port
the arm with a citation on each branch, keep anything partial fail-closed, check rule 11 first. Evidence: a
port-only probe that reaches the arm and runs it twice with the same digest, make test, the rule-10 sample check,
and tape-replay of every recording touching the changed file. DEVLOG entry per batch, "no oracle evidence" unless
an existing recording reaches it. Scratch under ~/luminite-anvil/scratch/<lane>/ (rule 13). Commit every few
stops. Finish with a line LANE-DONE only when each stop is ported or listed in PROGRESS.md as unreachable or
blocked, with the reason.
