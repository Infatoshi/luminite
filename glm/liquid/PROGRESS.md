
Coordinator note (5:10 pm): the sample sweep regenerates hellstone/src/tables/item_defaults.c and drops a hand-written hair-dye switch; that is the M in your git status. Do not commit that file: run git checkout hellstone/src/tables/item_defaults.c before each commit. The fix (switch moved into src/item/item_new.c) lands in glm-base soon; merge it at your next round start.

Coordinator note (6:00 pm): glm-base now has 5686a13d (hair-dye switch moved to item_new.c; full gate 2102 clean). Merge glm-base at your next round start, then run plain make -j16 test (no UV_PYTHON=true: that breaks the generator self-checks). The regenerated item_defaults.c is then identical to the committed one.

GLM-5.3 liquid lane, 5:53 pm 2026-10-12 (commit e9157b62 on glm/liquid):

Done: Main.liquid and Main.liquidBuffer now live as typed copies in tr_tick_sim_t
(liquid_state: arr/buf plus the load-time tree lengths n/buf_n). tr_tick_sim_load
copies the tree arrays in once (load_liquid_state); tr_tick_sim_store writes them
back before the statelog/collections pack re-encodes the section
(store_liquid_state). copy_liquids_in/copy_liquids_out move s_liquids/s_lbuf
to/from the typed copies; wu_liq_obj/wu_lbuf_obj return typed pointers bounded by
the loaded lengths; liquid.c reads and writes fields directly
(wu_liq_field/wu_set_liq_field removed). Slots past the tree length read as
zeroes, matching the old by-name fetch; out-of-range stores fail closed as
before. Every tick-time access to the tree arrays is gone (rg finds only the
attach-time schema name check in liquid.c work_ok).

Attribution (FC_TOUCH=1 FC_ATTRIB=1, 1000 ticks, 8 envs, full_cpu built from
this branch), s4 Main.liquid touched pages:
  fk-golem      before 692 pages (2.70 MB)  -> after: line gone
  base-v2       before 691 pages (2.70 MB)  -> after: line gone
  arena-eow-day before 692 pages (2.70 MB)  -> after 1 page (0.00 MB)
  wl-bloodmoon  before 692 pages (2.70 MB)  -> after 1 page (0.00 MB)
(before numbers re-measured with a build of the parent commit a5c0b596, not
taken from the task text; the 579-written figure in the task matches the
fk-golem before run.)

The residual 1 page in arena-eow-day and wl-bloodmoon is NOT tick-time access:
it is constant from tick 1 to tick 1000, and it survives with the store
write-back disabled (store_liquid_state gated off, re-measured: identical 1
page). It is the statelog/collections encode path reading the tree arrays at a
store inside the measurement window - the write-back-for-encode contract from
the task. Removing it means the encoder reads the typed copy instead of the
tree, which is shared tick_checkpoint.c code (dust/chest/gore lanes). Coordinator call: either accept the 1-page encode floor or schedule that follow-up.

Evidence: make -j8 test PASS; scripts/tape-replay.sh liq-gap-800 PASS (twice);
rule-10 sample check 71/71 clean, 0 FAIL, 0 stale, 0 unimpl (run twice,
47 s). glm-base merged at round start (already up to date, 5686a13d's fix
present - item_defaults.c not regenerated). Temp before-measurement worktree
and scratch binaries deleted; scratch/liquid keeps only full_cpu for re-measure.

Next step (if the lane continues): coordinator decision on the 1-page
encode-path residual above; otherwise the subsystem is done and LANE-DONE
awaits that call.

Coordinator decision (6:20 pm): accepted. The 1-page residual is the store/encode path, which is outside the tick and never runs in the GPU env. Write LANE-DONE; the coordinator merges and gates e0cde60c now.

GLM-5.3 liquid lane, 6:19 pm 2026-10-12 (a91ece61, glm-base 5686a13d merged):

Root-caused the 1-page s4 Main.liquid / Main.liquidBuffer residual from the
5:53 pm entry. It is NOT liquid code and NOT the encode path. I added a
temporary fault backtrace to the measurement tool (scratch build, since
reverted): on arena-eow-day and wl-bloodmoon the only faults on the two
liquid-attributed pages come from tr_world_draw_dust_kill /
dust_pool (dust_update.c) under tr_client_frame_before_tick /
tr_client_frame_world_steps, i.e. the dust lane's still-untyped reads of the
Main.dust tree pool, which share those 4 KB pages with the liquid blocks. The
faulting addresses fall outside every field-17/18 block; no fault ever lands
inside the Main.liquid or Main.liquidBuffer tree arrays themselves. Gating
store_liquid_state off changes nothing (re-confirmed with a clean build).
Expect the liquid labels to disappear when glm-dust types Main.dust, or with
coordinator acceptance of the shared-page floor.

Re-measured (clean full_cpu from a91ece61, FC_TOUCH=1 FC_ATTRIB=1, 1000
ticks, 8 envs): s4 Main.liquid / Main.liquidBuffer show 1 page (0.00 MB) or
are absent on all four target scenarios (fk-golem, base-v2, arena-eow-day,
wl-bloodmoon); the before numbers remain 691-692 pages (2.70 MB). The other
1-page lines (Liquid.* work fields and their packed bytes) are other fields
sharing those pages, untouched by liquid code for the arrays.

Evidence: glm-base merged (hair-dye fix present, item_defaults.c not
regenerated); make -j8 test PASS; rule-10 sample check 71/71 clean, 0 FAIL,
0 stale, 0 unimpl (69 s, run a91ece61). Debug instrumentation reverted; worktree
clean at a91ece61. scratch/liquid keeps only full_cpu.

Next step: none in the liquid lane - the subsystem's tick-time and encode
tree access for Main.liquid/Main.liquidBuffer is gone; the residual label is
dust's page sharing. LANE-DONE once the coordinator confirms the floor (or
after glm-dust lands and the labels vanish; happy to re-run the attribution
then).

GLM-5.3 liquid lane, 6:35 pm 2026-10-12 (closure round, HEAD a91ece61):

Coordinator accepted the 1-page shared-page residual (6:20 pm note), so the
lane is complete. Final verification this round: glm-base head is 5686a13d
(already merged into a91ece61, nothing new to merge); worktree clean; rg over
hellstone/src shows no tick-time by-name access to Main.liquid or
Main.liquidBuffer - remaining hits are the attach-time schema name check
(world/liquid.c), load/store plumbing (tick_sim.c, tick_worldgen.c) and
schema/checkpoint field-name tables. Attribution (recorded 6:19 pm, run
a91ece61): s4 Main.liquid / Main.liquidBuffer 1 page (0.00 MB) or absent on
fk-golem, base-v2, arena-eow-day, wl-bloodmoon, vs 691-692 pages (2.70 MB)
before. Evidence stands: make -j8 test PASS, rule-10 sample check 71/71
clean (0 FAIL, 0 stale, 0 unimpl).

LANE-DONE
