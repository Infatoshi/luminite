Lane: dust (branch glm/dust). Typed state for Main.dust (Dust[6001], Terraria.Dust objects; NewDust, UpdateDust, every dust spawn site).

Why: the whole hellstone tick now runs on the GPU from its own source (stardust/world, DEVLOG 2026-10-12),
byte-identical to the CPU. Each GPU env still carries a copy of the checkpoint tree (486 MB arena), because
parts of the tick read and write game state by name in the tree. The tick touches only about 10 MB of it, and
your subsystem is one of the four that make up nearly all of that. When the tick stops touching the tree for
your subsystem, GPU envs need far less memory. A byproduct: the CPU tick gets faster (no name lookups).

Goal: during a tick, no code reads or writes Main.dust through the checkpoint tree. The state lives in typed
fields of tr_tick_sim_t (hand-written struct in include/terraria/tick_sim.h next to the other non-schema
fields, or a generated layout if the schema generator src/tick/gen_tick_sim_inc.py can flatten it cleanly; see
how NPC.RevengeManager was flattened in commit 9c171986). Load it from the tree in tr_tick_sim_load
(src/tick/tick_sim.c) and write it back to the tree wherever the sim is stored, packed, hashed or logged
(src/tick/tick_checkpoint.c: find every reader of Main.dust, e.g. collections_field_always_repack), so every
recording replays exactly as before. Then convert every tick-time access (rg -n 'Main.dust' hellstone/src) to the
typed fields, file by file. Keep each C# citation. Behaviour must not change at all.

Measure (the target): build the CPU tool and attribute arena pages to tree paths:
  stardust/world/build_cpu.sh ~/luminite-anvil/scratch/dust/full_cpu
  FC_TOUCH=1 FC_ATTRIB=1 ~/luminite-anvil/scratch/dust/full_cpu writes \
      ~/dev/luminite/out/cs/statelog-dev/scen/fk-golem/scenario 1000 8 | head -20
Before you start, Main.dust shows 1206 pages (4.7 MB) touched, 72 written. Done means it no longer appears (also check base-v2, arena-eow-day,
wl-bloodmoon). Record the before and after lines in PROGRESS.md.

Evidence for every commit: make -j16 test (once glm-base has 5686a13d; before that, plain make regenerates
src/tables/item_defaults.c and drops a hand-written function), the rule-10 sample check (71 runs clean), and
the attribution numbers. Work in small steps: first the typed storage with load and store and no users
(sample check clean), then move users over in batches. The coordinator runs the full 2,102-run gate and the
GPU parity check at merge time. DEVLOG entry at the end. Finish with a line LANE-DONE when the attribution no
longer shows Main.dust and the sample check is clean.

Other lanes are typing liquid, chest, gore at the same time: do not change their code paths; if a function touches
several subsystems, change only the lines for yours. Coordinate through PROGRESS.md if you must.

Where to start: src/tick/dust_update.c holds UpdateDust and the custom-data setters; many files implement their own NewDust over the tree with ck_set_* helpers (npc/combat.c, player/hurt.c, player/mount.c, npc/buffs.c, npc/death_events.c, ...). One shared typed NewDust is the clean end state, but keep every call site's exact RNG order and cull checks.
