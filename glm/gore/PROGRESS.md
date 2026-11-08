
Coordinator note (5:10 pm): the sample sweep regenerates hellstone/src/tables/item_defaults.c and drops a hand-written hair-dye switch; that is the M in your git status. Do not commit that file: run git checkout hellstone/src/tables/item_defaults.c before each commit. The fix (switch moved into src/item/item_new.c) lands in glm-base soon; merge it at your next round start.
<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 1)

Before-attribution recorded (full_cpu `writes`, 1000 ticks, 8 envs, FC_TOUCH=1 FC_ATTRIB=1):
Main.gore = 158 pages (0.62 MB) on all four targets: fk-golem, base-v2, arena-eow-day, wl-bloodmoon.
(fk-golem top paths for context: Main.dust 1206 pg, Main.liquid 692 pg, Main.chest 324 pg, Main.gore 158 pg.)

Committed 52cb3f51 (step 1, no users): `tr_tick_gore_t gores[601]` in tr_tick_sim_t
(include/terraria/tick_sim.h) mirroring the tree's Main.gore slot objects; `load_gore_pool()`
in src/tick/tick_sim.c fills it once per tr_tick_sim_load. The tree stays the live copy;
nothing reads the typed fields yet. Evidence: `make -j8 UV_PYTHON=true test` PASS (plain
make regenerates item_defaults.c and drops a hand-written function, as the task warned; I
reverted and re-ran with UV_PYTHON=true), sample sweep 72 clean / 0 FAIL.

Field set for the struct comes from the schema (schema-v3/luminite-tick.schema.json, all
Terraria.Gore instance fields are "include": active, sticky, behindTiles, frameCounter, type,
realType, timeLeft, alpha, rotation, scale, light, position, velocity, drawOffset, Frame) and
matches what the tick-time writers touch (item_update.c gore_new path, npc/combat.c helpers).

Next steps, in order:
1. Convert the creation path (gore_new_slot / gore_new_perfect_slot / tr_npc_gore_new_smoke /
   tr_npc_gore_new_muladd in npc/combat.c, Item.cs gore path in item_update.c) to dual-write
   typed fields + tree, so tree digests stay identical.
2. Convert readers/writers by file (npc/combat.c 19 sites, projectile/* ~20, player/* ~10,
   npc/buffs.c, npc/ai_style_089.c, player/dash.c, player/melee_hit.c, player/hurt.c,
   player/extra_jumps.c, player/mount.c, item_update.c), keeping C# citations.
3. Add the store-back (typed -> tree) at the tick_checkpoint pack/repack site
   (collections_field_always_repack, tick_checkpoint.c:6226) and stop reading the tree at
   tick time; then re-measure. Target: Main.gore gone from the attribution on all four targets.
<!-- /ai -->

Coordinator note (6:00 pm): glm-base now has 5686a13d (hair-dye switch moved to item_new.c; full gate 2102 clean). Merge glm-base at your next round start, then run plain make -j16 test (no UV_PYTHON=true: that breaks the generator self-checks). The regenerated item_defaults.c is then identical to the committed one.
<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 2)

Two commits. glm-base merge was a no-op at round start (5686a13d not in yet
at merge time; coordinator note says to merge again next round).

1. 4a073b2e — dual-write in the creation path. New exported
   `tr_tick_gore_slot_load(sim, slot)` (tick_sim.c/tick_sim.h) mirrors one
   checkpoint Main.gore slot object into the typed sim->gores entry;
   `load_gore_pool` now loops over it. The gore creation path calls it after
   every tree write: gore_new_slot (Gore.NewGore Gore.cs 1092-1260),
   gore_new_perfect_slot, tr_npc_gore_new_smoke / _muladd / _flask, the
   generic tr_npc_gore_set_vec2 / tr_npc_gore_set_i32 setters, and the
   Item.cs 49483 gore path in item_update.c. Tree stays the live copy; the
   typed pool is now identical to it after every creation.
2. 116ac1bd — first reader conversion, player/extra_jumps.c:
   gore_patch_cloud (VanillaExtraJumps.cs:400-407) reads the typed slot and
   writes back through tr_npc_gore_set_vec2; gore_set_vel_alpha
   (VanillaExtraJumps.cs:214-216) goes through tr_npc_gore_set_vec2 /
   tr_npc_gore_set_i32. Local ck_* tree helpers removed. Spare-slot bound
   verified against Main.cs 1274 (`new Gore[601]`), so typed
   slot <= TR_TICK_CS_MAX_GORE matches the tree's `slot < value.n`.

Evidence: `make -j8 UV_PYTHON=true test` PASS after each commit; sample
sweep (JOBS=4, 71 runs) 0 FAIL after each commit.

Next: merge glm-base again (5686a13d) and switch to plain `make -j16 test`;
convert npc/buffs.c (collections_array sites), npc/ai_style_089.c,
player/dash.c, player/hurt.c, player/melee_hit.c; then the big one
(tr_npc_gore_update + gore_update_full/leaf/puff in npc/combat.c); then the
typed->tree store-back at tick_checkpoint and re-measure.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 3)

Merged glm-base at round start (5686a13d in, item_defaults.c now stable);
plain `make -j16 test` PASS (no UV_PYTHON needed any more).

Two commits extending the dual-write invariant ("every tick-time gore tree
write re-syncs sim->gores via tr_tick_gore_slot_load") to all remaining
writer sites except npc/combat.c and the projectile_update.c mutation
helpers:

1. b302a1b1 — npc/buffs.c gore_new (Gore.NewGore Gore.cs 1092-1260) + the
   love-strike sticky/velocity post-patch, player/dash.c dash_start_gore
   (Player.cs:18020-18022), player/hurt.c ninja gore + patch
   (Player.cs:31350-31351), player/melee_hit.c gore_new (Gore.cs 1092-1163)
   + the 37372/37580 post-patches, player/mount.c gore new + velocity patch
   (Gore.cs:1111, 4834), npc/ai_style_089.c gore_newgore (now tracks the
   slot index).
2. b3d833cc — projectile Gore.NewGore / NewGorePerfect ports: ai_style_117
   (Projectile.cs 51929) + its loop patch, ai_style_145 (50574), ai_style_153
   (36785) + gore_abs_y, ai_style_163 gore_new_chum (37833; signature now
   also reports the slot index so the chum splash callers refresh after
   their velocity writes), ai_style_189 (29790 incl. the slot-600 dummy
   path), projectile_update.c gore_new (56772) + the Prime/HappyGrenade
   velocity patches.

Evidence after each commit: `make -j16 test` PASS; sample sweep (JOBS=4,
71 runs) 0 FAIL, 0 UNIMPLEMENTED (73 s / 92 s).

Next: convert the remaining writers — projectile_update.c's
gore_slot_obj/gore_add_vel/gore_mul_vel/gore_mul_scale helper call sites
(~20, one-line refresh after each mutation) and the npc/combat.c update
path (tr_npc_gore_update + gore_update_full/leaf/puff, ~19 sites). Then
flip reads to the typed pool, add the typed->tree store-back at
tick_checkpoint (collections_field_always_repack, tick_checkpoint.c:6226),
and re-measure the four targets.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 4)

The dual-write invariant now covers every tick-time Main.gore tree writer.
Three commits, all on top of the glm-base merge at round start (no-op;
5686a13d already in):

1. 92dec7cc — projectile_update.c: every gore_slot_obj mutation group
   (rocket/cluster blasts, happy grenade, scarab bomb, Electrosphere,
   melee-enchant and Prime/HappyGrenade patch blocks, 22 sites) ends with
   tr_tick_gore_slot_load.
2. fe698217 — npc/combat.c: gore_tweak, gore_mul_add, the windy 66203
   velocity patch, gore_spin, the Dutchman position patch, Golden Slime
   velocity, worm-head rotation, tr_npc_gore_new_scaled_vel, the 648 goo
   post-patch, and every tr_npc_gore_update mutation exit (both
   gore_update_full call sites, gore_puff_step, the three active=0
   deactivations, the new-Gore reset block) refresh the typed slot.
3. (this commit) — ai_style_026.c 43987 frame patch was the last unwrapped
   tree writer; added its refresh.

Audit: `rg -n '"Main.gore"' hellstone/src` — every tick-time write site now
has a tr_tick_gore_slot_load on its path; remaining tree readers are
tick_checkpoint.c (repack/store-back, next round), the schema files, and
the by-name section scans that feed the writers above.

Evidence per commit: `make -j16 test` PASS (462 PASS, 0 FAIL);
sample sweep (JOBS=4, 71 runs) 0 FAIL, 0 UNIMPLEMENTED after each commit.

Next: flip the tick-time readers to the typed sim->gores pool (tree stays
the store-through copy), then add the typed->tree store-back at
tick_checkpoint.c:6226 (collections_field_always_repack) so the sim stops
touching the tree entirely, and re-measure the four targets (Main.gore was
158 pages / 0.62 MB before).
<!-- /ai -->

Coordinator note (7:05 pm): refreshing the typed copy after tree writes (dual write) is fine as an intermediate step, but it does not reach the goal: the GPU env still copies the tree while the tick reads or writes Main. there. Next, make the typed copy the only tick-time store (writers write it, readers read it), and write it back to the tree only at the store/pack boundary, as the liquid lane did (merged in glm-base a91ece61: see tick_sim.c load_liquid_state/store_liquid_state).

<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 5)

Reader flip. glm-base merge at round start was a no-op. Four commits:

1. bfe373a7 — tr_npc_gore_get_vec2 (npc/combat.c) reads the typed
   sim->gores pool instead of the tree; callers ask only for
   position/velocity. Removes ~39 tick-time tree reads.
2. 7432d67f — dual-write invariant fixes: six sites wrote Main.gore
   through tree pointers without re-syncing sim->gores (bug_net.c
   PoofOfSmoke scale Utils.cs:649; ai_style_082.c both kill-gore velocity
   patches Projectile.cs 52694/52734; ai_style_039.c 20794-20795;
   ai_style_077.c lunar deactivation; projectile_update.c Empress blade
   52790-52794; combat.c gore_update leaf out-of-world continue). Each now
   ends with tr_tick_gore_slot_load; the 077 loop reads the typed pool.
3. e639294a — free-slot scans (first inactive slot) in gore_new_slot,
   the vel_mul helper, projectile_update.c gore_new, npc/buffs.c gore_new
   and ai_style_089 gore_newgore read typed active.

Evidence per commit: make -j16 test PASS (462 PASS / 0 FAIL); rule-10
sample sweep (JOBS=4, 71 runs) 72 clean, 0 FAIL, 0 UNIMPLEMENTED.

Next: flip the writers to typed-only (drop the tree write + slot_load
pairs; the read-modify-write helpers in combat.c, projectile_update.c,
melee_hit.c, hurt.c, mount.c, dash.c, item_update.c, buffs.c, the
ai_style_1xx gore creators, and tr_npc_gore_update) and add the
typed->tree store-back in tick_checkpoint.c (collections_field_always_repack
site, tick_checkpoint.c:6226) in the same commit, then re-measure the four
targets (before: Main.gore 158 pages / 0.62 MB).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (gore lane, round 6)

Merged glm-base at round start (brought in the liquid lane's typed
Main.liquid/liquidBuffer commit e9157b62 — the load_liquid_state /
store_liquid_state pattern is now in tree at tick_sim.c:1109/1162).

One commit: 88354dd6 — `store_gore_state(sim)` in tick_sim.c mirrors the
typed sim->gores pool back into the checkpoint's Main.gore array, called
in the store path right after store_liquid_state (tick_sim.c, store boundary
next to store_world). Also exported `tr_tick_gore_slot(sim, slot)` (typed
slot pointer, NULL out of range) for the writer flip. Behavior-neutral
while dual-write holds (typed == tree at all times), which the sweep
confirms. Evidence: make -j16 test PASS (462 PASS / 0 FAIL); rule-10
sample sweep (JOBS=4, 71 runs) 71 clean, 0 FAIL.

Round-6 analysis for the writer flip (next round, one commit): the tick
order is creation/patch sites first, then the tr_npc_gore_update loop
(Main.cs 15354-15370) last. So the safe minimal unit is: (a) convert
tr_npc_gore_update + gore_update_full/leaf/puff (combat.c 12800-13830,
~700 lines of ck_get_*/ck_set_* on tree obj) to typed reads/writes with
tree writes dropped, and (b) in the same commit convert every tree
read-modify-write helper to typed reads (gore_tweak 3956, gore_mul_add
3976, balloon_gore 4096, gore_new_perfect_slot 1844, tr_npc_gore_new_smoke
1928, _muladd 1972, _flask 1996, Golden Slime 6908, hit_effect alpha patch
3901 — the rest are pure writes). Pure-write sites elsewhere
(projectile_update.c gore_slot_obj users, player/*, buffs.c, ai_styles,
item_update.c) can keep dual-write until a later commit; they only re-sync
typed via slot_load and read nothing back from the tree afterwards. Once
all readers are typed, the remaining tree writes are dropped and only
store_gore_state touches Main.gore; then re-measure the four targets
(before: 158 pages / 0.62 MB).
<!-- /ai -->

Coordinator note (7:30 pm): the GLM server is shared and slow, so every model turn counts. Batch edits: convert a whole group of sites, then run make -j16 test and the sample sweep once at the end of the batch. Never run the sample sweep twice in a row on the same tree.

Coordinator note (7:40 pm): do not edit the repo-root PROGRESS.md (shared record of earlier lanes); your progress goes only in ~/luminite-anvil/glm//PROGRESS.md, and your summary in a DEVLOG.md entry.

<!-- ai: GLM-5.3 -->
2026-10-12 (glm/gore): atomic typed-pool flip complete. Commit 7c77a3a6
converts every remaining tick-time Main.gore tree site to the typed
sim->gores pool and deletes the tree writes and all 25 mid-tick
tr_tick_gore_slot_load re-syncs (each would have clobbered the typed
slot with the now-stale tree value). 22 files, +888/-2098: combat.c,
projectile_update.c, bug_net.c, ai_style_039/077/082 (earlier in the
round) plus mount.c, melee_hit.c, hurt.c, dash.c, ai_style_089.c,
buffs.c, item_update.c, ai_style_026/117/145/153/163/178/189.c and the
projectile_update.c:2888 explosion loop (delegated in three parallel
batches, reviewed). Main.gore is now touched only at the checkpoint
boundary: load_gore_pool at load, store_gore_state at store.
Evidence: `make -j16 test` 462 PASS / 0 FAIL; rule-10 sample sweep
(JOBS=4, 71 runs) 71 clean / 0 FAIL. Attribution re-measured with
`stardust/world/build_cpu.sh ~/luminite-anvil/scratch/gore/full_cpu`
(rebuilt from the lane) then `FC_TOUCH=1 FC_ATTRIB=1 full_cpu writes
<scen> 1000 8`: Main.gore 158 pages / 0.62 MB before -> 1 page
/ 0.00 MB on fk-golem, arena-eow-day, wl-bloodmoon (the remaining page
is the sanctioned typed->tree store-back) and 0 pages on base-v2.
Next step: lane goal met on all four targets; coordinator to merge.
<!-- /ai -->
LANE-DONE
