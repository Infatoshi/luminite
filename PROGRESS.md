
Coordinator note (5:10 pm): the sample sweep regenerates hellstone/src/tables/item_defaults.c and drops a hand-written hair-dye switch; that is the M in your git status. Do not commit that file: run git checkout hellstone/src/tables/item_defaults.c before each commit. The fix (switch moved into src/item/item_new.c) lands in glm-base soon; merge it at your next round start.
<!-- ai: GLM-5.3 -->
Round 1 (2026-10-12): baselines + access inventory, no code change yet.
Baseline attribution (full_cpu, 1000 ticks x 8 envs): Main.chest 324 pages
(1.27 MB) fk-golem, 272 base-v2, 271 arena-eow-day, 272 wl-bloodmoon;
Main.sign 11 pages fk-golem/wl-bloodmoon, 1 (packed bytes) elsewhere.
All tick access is find_field(bin_section[3], "Main.chest") by name;
main sites in player/chest.c (37), plus find_recipes.c CollectItems,
ai_style_105.c DD2Event, player_update name interning. Next: typed
table in tr_tick_sim_t (hand-written, next to bestiary), load in
tr_tick_sim_load, store back into the tree before any pack/digest;
no users in step 1. Committed 6cf4da79 on glm/chest (PROGRESS only).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 2 (2026-10-12): typed Main.chest storage in tr_tick_sim_t, no users.
sim->chest (tick_sim.h next to bestiary): sparse table of the occupied
slots, cap 256 (TR_TICK_SIM_CHEST_CAP), per chest x/y/name (inline 64 B)
and the 40 item slots' type/stack/prefix/netID. tr_tick_sim_chest_load
runs at the end of tr_tick_sim_load and copies the occupied slots from
bin_section[3]; tr_tick_sim_chest_store runs at the top of
tr_tick_sim_store and writes the captured leaves back in place, only when
a user sets sim->chest.dirty (nobody yet, tree stays authoritative).
Name write-back is length-preserving for now; renames (probe.chest_name
is the only writer) still store through the tree. Committed 60a78705.
Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample sweep
(JOBS=4, 71 runs) 71 clean, 0 FAIL, no new UNIMPLEMENTED; full_cpu
attribution fk-golem unchanged: s3 Main.chest 324 pages (1.27 MB).
Next: convert the tick-time readers to sim->chest in batches, starting
with the read-only ones (chest_find, chest_name_empty, can_destroy,
gas trap check, big-mimic scan, CollectItems), then the writers
(destroy null-slot shuffle, NPC.cs 58845 new Item, SetDefaults-with-stack)
which set dirty and need the length-preserving name rule checked.
<!-- /ai -->

Coordinator note (6:00 pm): glm-base now has 5686a13d (hair-dye switch moved to item_new.c; full gate 2102 clean). Merge glm-base at your next round start, then run plain make -j16 test (no UV_PYTHON=true: that breaks the generator self-checks). The regenerated item_defaults.c is then identical to the committed one.
<!-- ai: GLM-5.3 -->
Round 3 (2026-10-12): tick-time readers moved to sim->chest; attribution
324 -> 2 pages. Converted in chest.c: chest_find, can_destroy,
chest_name_empty, chest_xy, find_empty_chest, big_mimic_check item scan,
UpdateChestFrames (typed frameCounter/eatingAnimationTime/frame; writes set
dirty, tr_tick_sim_chest_store writes the leaves back and clears dirty).
Tree writers mirror into the copy via new tr_tick_sim_chest_recapture
(one call after each write): destroy null-shuffle, big_mimic_summon,
set_item, gas trap, chest_create, DD2 ClearAllDD2EnergyCrystalsInChests,
PurgeDD2EnergyCrystals. Load now fails closed on missing x/y/frame leaves.
Remaining tree readers of Main.chest (2 pages / 0.01 MB on all four
scenarios, appear at tick 1): CollectItems collect_world_chest (find_recipes.c),
empty_item_template, and the writer-path helpers inside destroy/summon/create.
Next: identify the 2-page reader (full_cpu shows it at tick 1, load phase is
clean), convert CollectItems to the typed item leaves, then convert the
writers to typed-only + dirty (store needs null-slot and new-object
write-back for destroy/create). Note: merged nothing yet; glm-base 5686a13d
merge is round 4's first step. Committed b782be1f on glm/chest.
Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample sweep (JOBS=4)
71/71 clean, 0 FAIL, no new UNIMPLEMENTED; full_cpu attribution (1000x8):
s3 Main.chest fk-golem 324 -> 2 pages, base-v2 272 -> 2, arena-eow-day
271 -> 2, wl-bloodmoon 272 -> 2. Main.sign unchanged (11 pages
fk-golem/wl-bloodmoon, 1 packed bytes elsewhere).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 4 (2026-10-12): CollectItems converted; remaining 2 pages identified
as the packer, not a reader. Merged glm-base (5686a13d) first; make -j8 test
462 PASS / 0 FAIL (regenerated item_defaults.c now matches the committed
one). collect_world_chest (find_recipes.c Recipe.cs:562) now walks sim->chest
via a new exported lookup tr_tick_sim_chest_at (chest.c, declared in
tick_sim.h): index range, null-slot and empty-item semantics match the tree
path; netID-less items with stack > 0 no longer produce the "item layout"
STATE fail (capture defaults net_id to 0; no recording exercises it).
Attribution fk-golem (1000x8) unchanged: s3 Main.chest 2 pages. Probed why
(instrumented all remaining tree sites under FC_TOUCH, 1000 ticks x 8 envs):
empty_item_template, the QuickPurge read (player_update.c), destroy
null-shuffle, big_mimic_summon, chest_create, DD2 ai_style_105 and
tr_tick_sim_chest_recapture never fire, and stubbing
tr_tick_sim_chest_store changes nothing. So the 2 pages are the FIRST-STORE
retained-pack build in tick_checkpoint.c: the first store encodes every
collections field from the tree, including Main.chest, and the pack is
retained after that (Main.chest is not in collections_field_always_repack
and no writer makes it sticky). Next: stop that first-store encode touching
the tree — either pre-build the Main.chest retained pack at load time
(before the attribution window, bytes identical) or add a typed pre encoder
(col_pre_fn hook, tick_checkpoint.c ~6749/7044). Writers that make the field
sticky still re-encode from the tree; converting them is the step after.
Committed 614924bb on glm/chest. Evidence: make -j8 test 462 PASS / 0 FAIL;
rule-10 sample sweep (JOBS=4) 72 clean lines, FAIL 0, no new UNIMPLEMENTED;
full_cpu attribution (1000x8) fk-golem s3 Main.chest 2 pages (unchanged),
Main.sign unchanged (11 pages).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 5 (2026-10-12): the remaining 2 Main.chest pages are page-sharing
artifacts of the dust path, not chest access. Built an instrumented
full_cpu (scratch/chest/full_cpu_instr.c, private copy of
stardust/world/full_cpu.c) that marks every block of the Main.chest tree
value and prints a backtrace + owner for each fault on a page hosting a
Main.chest block (FC_TRACE_CHEST=1). Result, 1000 ticks, all four
scenarios (fk-golem, base-v2, arena-eow-day, wl-bloodmoon): exactly 2
touches, both real=0 (fault address inside NO Main.chest block); owners
are "s3 fields" (touched by tr_world_draw_dust_kill in the client frame)
and "s3 Main.dust" (touched by tr_npc_dust_new). So during a tick no code
reads or writes Main.chest through the checkpoint tree; the attribution
line persists only because fc_attrib attributes at 4 KB page granularity
and Main.chest's tree blocks share those pages with dust blocks. The line
disappears when the dust lane flattens Main.dust (1206 pages), or if the
measure moves to exact-access attribution (the SIGSEGV fault address is
already exact; fc_attrib could label by containing block, not page).
No code change this round; chest conversion is complete. Remaining for
the lane: Main.sign 11 pages (fk-golem/wl-bloodmoon) has real tick-time
readers: ai_style_017.c ReadSign (collections_field "Main.sign"),
chest.c sign helpers (find_field "Main.sign" x2), player_update_full.c
6434. Next: typed Main.sign in tr_tick_sim_t (text inline, cap the
occupied slots), load/store, convert those three sites.
Evidence: make -j8 test 462 PASS / 0 FAIL (tick-env objects rebuilt);
instrumented traces in scratch/chest/trace5.log; uninstrumented
attribution fk-golem unchanged (s3 Main.chest 2 pages). No repo source
modified, nothing to commit beyond PROGRESS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 6 (2026-10-12): typed Main.sign; both chest and sign are off the
tree during a tick. Merged glm-base first (liquid lane changes came in).
sim->sign (tick_sim.h next to chest): sparse table of the occupied slots,
per sign index/x/y/has_pos/text (inline 256 B, text longer fails closed),
plus a null-slot bitmap and the loaded array's first-object template names.
tr_tick_sim_sign_load runs at the end of tr_tick_sim_load;
tr_tick_sim_sign_store runs at the top of tr_tick_sim_store: refreshes the
text leaf of touched slots in place and builds the tree object of slots the
tick claimed (ReadSign CreateIfMissing Sign.cs 46-56, same pool-27 field
blocks as before), so encoded bytes are unchanged. Converted: chest.c
sign_read (Sign.cs 27-60) + sign_chat_text (Player.cs 26458),
ai_style_017.c sign_read_and_text (Sign.cs 27-71) via new
tr_tick_sim_sign_claim/tr_tick_sim_sign_at, player_update_full.c sign-close
check (Player.cs 22856-22877). k_sign_type/k_sign_names/collections_field
left chest.c and ai_style_017.c. Attribution fk-golem (1000x8): s3
Main.sign 11 -> 0 pages; wl-bloodmoon/base-v2/arena-eow-day 11 -> 1
("(packed bytes)", the retained pack, same as baseline); Main.chest
unchanged at 2 pages. Block-exact instrumented trace (scratch/chest/
full_cpu_instr.c now marks Main.chest AND Main.sign blocks; FC_TRACE_CHEST=1,
1000 ticks, all four scenarios): exactly 2 touches, both real=0, owners
"s3 fields" and "s3 Main.dust" (dust page-sharing, round 5). So during a
tick no code reads or writes Main.chest or Main.sign through the
checkpoint tree; the residual attribution line is 4 KB page granularity
shared with Main.dust (1206 pages) and clears when the dust lane flattens
Main.dust or the measure labels by containing block instead of page.
Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample sweep (JOBS=4)
72 clean, FAIL 0, no new UNIMPLEMENTED; tape-replay fk-golem PASS
(ticks=1500) and wl-bloodmoon PASS (ticks=9000); committed 8ce2499f on
glm/chest.
LANE-DONE
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (glm-chest, round 7): gate divergence fixed

The coordinator's full gate on the chest merge (2c2c5fc2) diverged on
pf-chest-open, pf-chest2-open and pf-dresser-open at the tick-160 digest
(all clean before the merge; sample set unaffected).

Root cause: Player.PurgeDD2EnergyCrystals (purge_dd2_energy_crystals,
player_update.c) fires every tick while a chest is open. It read
Main.chest[p->chest] straight from the checkpoint tree, wrote purged item
objects back through the tree, then called tr_tick_sim_chest_recapture,
which re-captured the typed slot from the tree. In a plain replay (no
per-tick typed store) the tree's frameCounter/frame are still 0 at that
point, so the recapture wiped the typed UpdateChestFrames accumulation
every tick; at tick 160 the store flushed frameCounter=1/frame=1 against
the oracle's 10/2 and the spliced Main.chest pack bytes diverged. State-log
runs passed because their per-tick stores kept the tree fresh before each
recapture (129 recaptures traced via CHEST_TRACE).

Fix (c48c8ced): new tr_tick_sim_chest_purge_dd2 (tick_sim.c) decides on the
typed copy via tr_tick_sim_chest_at (no per-tick tree read, no recapture);
on an actual Etherian Mana (3822) hit it mirrors Item.TurnToAir
(Item.cs:50735) through the tree item object with
tr_tick_sim_store_item_object (same bytes as the old purge_container
write), zeroes the typed slot and marks sim->chest.dirty so the next store
agrees. Fails closed on missing typed slot/items like the old path.
Banks 1-3 keep the player-pool tree path. Citations: Player.cs:25343-25395,
loop 25360-25393. All round-7 TEMP instrumentation removed (tick_tape.c
DIGEST_FIELDS/TICK_DIGEST_CHECK_FINAL, CHEST_TRACE tags, bin dumps).

Evidence: tape-replay PASS pf-chest-open / pf-chest2-open /
pf-dresser-open (ticks=160 each); 3-run sweep (JOBS=4) 3 clean, 0
incomplete; rule-10 sample sweep (JOBS=4, foreground) all clean; make -j8
test 0 FAIL. Full_cpu attribution not rerun (purge path now touches the
tree less than round 6's measured state).
LANE-DONE
<!-- /ai -->
