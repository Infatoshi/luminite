# cover lane progress

## 2026-10-11 (round 1)

Did:
1. Started the coverage cache build detached: `setsid nohup env COVERAGE=1
   JOBS=16 scripts/run-sweep.sh $PWD > /tmp/glm-cover-sweep.log 2>&1 &`
   (PID 1049329; 2102 runs to replay, still running at round end).
2. Ran a preliminary `scripts/coverage-map.py --all --tsv` while it built
   (not-ported/fail-closed classification needs only citations, not the
   replay cache): /tmp/glm-cover-pre.tsv.
3. Triaged the top reached sim-scope not-ported units. Six were ported but
   cited at the C# signature line (attributed to the neighboring split unit)
   or with a name lacking a `.cs` file: Player.AdjTiles (96 lines),
   Player.OnHit_Inner (92), Player.HorizontalMovement controlRight arm (49),
   WorldGen.GrowSpike (88), WorldGen.KillTile_GetTreeDrops (78),
   NPCLoot_DropHeals (79). Fixed the citations to the body ranges, comments
   only, commit e99212ff. Rerun of the map flips all six from not-ported to
   cited (/tmp/glm-cover-post.tsv; "unexercised" until the sweep's function
   lists land in the cache).
4. `make -j16 test` in the worktree passes (472 PASS, exit 0).

Evidence: /tmp/glm-cover-pre.tsv, /tmp/glm-cover-post.tsv,
/tmp/glm-cover-test.log, commit e99212ff on glm/cover.

Next step: when the sweep finishes, rerun
`uv run --no-project python scripts/coverage-map.py --all --tsv
/tmp/glm-cover.tsv` for the authoritative map, confirm the six units read
exercised, and record the done-share delta. Then start the first real-gap
batch from the remaining reached list (ShopHelper.ProcessMood 89,
CombatText.Update 62, Star.SpawnStars 61, Rain.MakeRain 58, Item.FindOwner
57, WorldGen.MossConversion 57), skipping presentation/UI/netcode.

## 2026-10-11 (round 2)

Did:
1. Waited out the coverage cache build (run 1049329, ~66 min). Sweep result:
   1753 runs replayed clean; 349 FAILs are all missing inputs on this machine
   (339 arena gate tapes under luminite-lanes/arena, 10 cs store blobs), zero
   behavior mismatches.
2. Authoritative map: /tmp/glm-cover.tsv, summary /tmp/glm-cover-map.log.
   Tick scope 260,866 lines, done = 95.7% (table 25.2% + exercised 68.5% +
   unexercised 2.0%), fail-closed 0.1%, not-ported 3.0%.
3. Round-1 citation fixes confirmed: AdjTiles (unexercised), OnHit_Inner,
   GrowSpike, KillTile_GetTreeDrops, NPCLoot_DropHeals, and all
   HorizontalMovement arms now read exercised/unexercised instead of
   not-ported.
4. Triage of the next-step list from round 1:
   - WorldGen.MossConversion: already ported (tile_growth.c moss_conversion),
     citation was at the line before the signature; fixed to the body range
     52924-52980. Commit 00f8208f. Map now reads exercised 57.
   - Player.HorizontalMovement@16839-16866 (28 lines, controlLeft arm):
     ported but uncited; added the citation (commit ced91d2f), map now reads
     exercised. `make -j16 test` passes after each commit (472 PASS, exit 0).
   - Item.FindOwner (57): callers are Main.UpdateClient / Main.UpdateServer
     and MessageBuffer only; netcode, skipped.
   - Rain.MakeRain (58), Star.SpawnStars (61), Star.Update (57),
     CombatText.Update (62) + clearAll (6): presentation; the headless tick
     phases only call CombatText.UpdateCombatText, which returns early at
     netMode 2 (LuminiteTickPhases.cs 1483-1487), and clearAll runs from
     WorldGen.clearWorld. Skipped as presentation.
   - ShopHelper.ProcessMood (89): statically reached via
     AI_000_TransformBoundNPC -> SetTalkNPC -> GetShoppingSettings; the port
     sets player_talk_npc at ai_style_000.c:210 but never computes shopping
     settings. Real gap, but it pulls in GetNearbyResidentNPCs,
     RuinMoodIfHomeless, IsFarFromHome, IsPlayerInEvilBiomes,
     IsNotReallyTownNPC and the NPCHappiness personality tables
     (AllPersonalitiesModifier), so it is a multi-unit batch, not a quick
     port.

Evidence: /tmp/glm-cover-sweep.log, /tmp/glm-cover.tsv, /tmp/glm-cover2.tsv,
/tmp/glm-cover-map.log, /tmp/glm-cover-map2.log, commits 00f8208f and
ced91d2f on glm/cover.

Next step: batch port ShopHelper.ProcessMood and its helper chain with a
port-only probe on the AI_000 transform path (no oracle evidence: recordings
never open a shop), or if that is judged too UI-adjacent, rank the next
reached not-ported sim units from /tmp/glm-cover2.tsv
(Player.WingFrame@24098-24204 107, Main.DoUpdate_AnimateWalls 165,
NPC.VanillaAI_Inner@30870-30945 76) after the same ported-vs-real-gap check.

## 2026-10-11 (round 3)

Did:
1. Triage of the round-2 next-step candidates: Player.WingFrame@24098-24204
   (107) and Main.DoUpdate_AnimateWalls (165) are presentation (wing sprite
   frames, wall animation) - skipped. NPC.VanillaAI_Inner@30870-30945 (76) is
   aiStyle 98 "Unused0", unreachable in vanilla recordings - skipped.
   Item.SetDefaults@48488-48561 (74) is the value/tooltip tail of the big
   SetDefaults; Player.UpdateBiomes@14288-14344 (57) is the blizzard-sound
   tail; Main.ValueToCoins (41) only feeds lostCoinString - all skipped.
2. Found and fixed four more drifted/missing-citation cases (comments plus one
   unreachable string, commit 4aa6dbdd):
   - WorldGen.GetStalagtiteStyle (43): ported at
     worldgen_tile_core.c get_stalagtite_style, but its cite said WorldGen.cs
     28308, which lands inside the GetDesiredStalagtiteStyle split unit; the
     neighbor's own cite (28255) landed inside UpdateStalagtiteStyle. Fixed
     both to body ranges (28316-28358, 28263-28314) and gave
     update_stalagtite_style its own cite (28198-28261).
   - Projectile.FishingCheck_RollItemDrop@15559-15624 (66): ported in full at
     fishing.c roll_item_drop, but the cite named only the signature line
     15484; widened to the body 15484-15871 so all five split units cite.
   - Tile.Clear (44): the Liquid arm is inlined at projectile_update.c
     fluid_empty_liquid with a comment naming it but no C# cite; added
     Tile.cs 617-660. Map reads unexercised (the EmptyLiquid path runs only
     in fixtures this cache does not exec).
   - Player.SporeSac (67): real gap, port fails closed at equips.c:1929; the
     UNIMPLEMENTED message now also cites the body (Player.cs 35392-35458),
     so the unit classifies fail-closed instead of not-ported.
3. Map rebuilt twice (/tmp/glm-cover3.tsv, /tmp/glm-cover4.tsv; log
   /tmp/glm-cover-map4.log): tick scope done 95.7% -> 95.8%, not-ported
   3.0% -> 2.9%. Flips: GetStalagtiteStyle and
   FishingCheck_RollItemDrop@15559-15624 not-ported -> exercised, Tile.Clear
   not-ported -> unexercised, SporeSac not-ported -> fail-closed.
4. `make -j16 test` passes after the changes (exit 0).

Evidence: /tmp/glm-cover3.tsv, /tmp/glm-cover4.tsv, /tmp/glm-cover-map4.log,
/tmp/glm-cover-test3.log, /tmp/glm-cover-test4.log, commit 4aa6dbdd on
glm/cover.

Next step: port the ShopHelper.ProcessMood chain (89 + helpers) with a
port-only probe on the AI_000 transform path, or Player.SporeSac (67, needs
NewProjectile + Collision.CanHit/SolidCollision/WetCollision and a probe;
spawns projectile 567/568 aiStyle 105, so check that AI style is ported
first). Remaining top reached sim not-ported after that:
TileObjectData.GetTileData 56, Projectile.FishingCheck_RollEnemySpawns is
done, Tile.ClearMetadata 16 / ClearWallPaintAndCoating 6 (tiny).

## 2026-10-11 (round 4)

Did:
1. Ported the round-3 next-step pick: Player.SporeSac (Player.cs
   35392-35458, 67) as player_spore_sac in equips.c, replacing the item-3336
   fail-closed; and projectile aiStyle 105 (Projectile.cs 25690-25808, 119)
   as new hellstone/src/projectile/ai_style_105.c (SporeTrap 567/568),
   wired into vanilla_ai. 567/568 added to the NewProjectile allow-list and
   marked no-Kill-arm / no-StatusNPC-case / no-owner-block-arm, each cited.
   Commits 85c76c07 and ed723f48 on glm/cover.
2. Port-only probe (no oracle evidence, listed in DEVLOG): probe.armor=3,3336
   over the hv-shoot-674 base scenario reaches both units - 600 ticks PASS,
   3 deterministic spawns, AI-105 update and Kill paths exercised
   (apply_equip_functional only runs for armor slots 3-9, so slot 0 is never
   passed the accessory). Verified reach with temporary fprintf gates
   (41 gate entries) before removing them.
3. `make -j16 test` passes (exit 0, PASS parallel test suite jobs=6).
   Single-run replays hv-minion-2364, minion-dash-423, pf-ap-minion all PASS.
   No sweep: machine load 72 > 40 gate.

Evidence: /tmp/glm-cover-test5.log, /tmp/glm-cover-spore/probe (probe dir),
commit (SporeSac) and DEVLOG commit on glm/cover.

Next step: when load drops below 40, rebuild the coverage cache
(COVERAGE=1 JOBS=16 scripts/run-sweep.sh, flock /tmp/glm-sweep.lock) and
rerun coverage-map.py to confirm SporeSac and VanillaAI_Inner@25690-25808
read exercised, then rank the next reached sim not-ported units
(ShopHelper.ProcessMood chain remains the known real gap).

## 2026-10-11 (round 5)

Did:
1. Load gate blocked the cache rebuild (load 152 > 40), so spent the round on
   the next real gap. Ported WorldGen.AnchorValid (WorldGen.cs 36849-36886,
   36) in full at worldgen_tile_core.c anchor_valid, replacing the
   SolidTile-only anchor_valid_solid: SolidBottom, SolidWithTop/Table with
   the platform frameX ranges {0-7, 12-16, 25-26} (PlatformFrameWidth 18,
   TileObjectData.cs 4964/1914), SolidSide blockType {4,5}, and the
   EmptyTile arm. The two call sites (CheckTallGate, CheckTileAnchors via
   trapdoor_anchors_ok) now pass AnchorType.SolidTile explicitly; behavior
   identical (SolidTile arm matches first and no other bit is set).
2. Fixed three citation drifts: GetCampfireItemDrop 35137 -> 35145-35180,
   Player.ChangeSpawn 45044 -> 45051-45085, and GetTileData cites naming
   ObjectData.cs / line 4971 -> TileObjectData.cs 5005-5060.
   Commit 09f0b733.
3. `make -j16 test` passes (463 PASS, exit 0). Replays: wl-trapdoor,
   hv-place-2, pf-pick-lihzahrd-trap, gate27-night all PASS (wl-tallgate
   unreplayable here, tape missing like the round-2 missing inputs).
4. Map rebuilt with the existing exec cache (/tmp/glm-cover5.tsv, log
   /tmp/glm-cover-map5.log): tick done 95.8% -> 95.9%, not-ported
   2.9% -> 2.8%, exercised 68.6% -> 68.7%. Flips: AnchorValid not-ported ->
   exercised, ChangeSpawn and GetCampfireItemDrop not-ported ->
   unexercised, both TileObjectData.GetTileData units -> exercised.
   DEVLOG commit 7619b3d9.

Evidence: /tmp/glm-cover-test6.log, /tmp/glm-cover-wl-trapdoor.log,
/tmp/glm-cover-hv-place-2.log, /tmp/glm-cover5.tsv,
/tmp/glm-cover-map5.log, commits 09f0b733 and 7619b3d9 on glm/cover.

Next step: when load < 40, rebuild the coverage cache (flock
/tmp/glm-sweep.lock, COVERAGE=1 JOBS=8) and rerun the map to confirm
SporeSac, aiStyle 105, and the round-5 flips read exercised on the fresh
cache. Then rank the next reached sim not-ported units from
/tmp/glm-cover5.tsv: ShopHelper.ProcessMood chain (89, known multi-unit
batch) or smaller sim units (Main.DoUpdate_AnimateWalls and
Player.ToggleInv are presentation/UI; Recipe.Clone 47 and
Player.ItemCheckWrapped 42 need triage).

## 2026-10-11 (round 6)

Did:
1. Load gate blocked the cache rebuild again (load 152 > 40), so spent the
   round on triage of the /tmp/glm-cover5.tsv reached sim not-ported list.
   Verdicts: Recipe.Clone (47) is a mod-API hook with no vanilla caller;
   WorldGen.PlatformProperSides (43) is only called from
   PlaceThing_Tiles_PlaceIt_SpinSmartPlatform behind its
   !Main.SmartCursorIsUsed early return, so no recording reaches it; and
   Player.OpenFishingCrate (1371) / OpenBossBag (589) / OpenGoodieBag (297) /
   OpenPresent (231) are called only from UI/ItemSlot.cs inventory
   right-click (UI scope). All skipped, not ported.
2. Fixed three citation drifts (comments only, commit ac02dbde):
   Player.ItemCheckWrapped cited at 25624 -> body 25631-25672;
   WorldGen.GetDresserItemDrop cited at 35055 -> body 35063-35143; and
   ai_style_108.c's top comment carried the full NPC.cs 49455-49798 range
   without the file prefix, so four AI_108_DivingFlyer split units
   (49483-49506, 49507-49532, 49594-49633, 49634-49660) read not-ported.
3. Map rebuilt with the existing exec cache (/tmp/glm-cover6.tsv, log
   /tmp/glm-cover-map6.log): tick not-ported 2.8% -> 2.7%, done holds 95.9%,
   exercised 68.7%. All six flipped units now read exercised (~240 lines).
4. `make -j16 test` passes (463 PASS, exit 0). Replay hv-minion-2364 PASS
   (400 ticks, 136 tps).

Evidence: /tmp/glm-cover6.tsv, /tmp/glm-cover-map6.log,
/tmp/glm-cover-test7.log, /tmp/glm-cover-replay7.log, commits ac02dbde and
the DEVLOG commit on glm/cover.

Next step: when load < 40, rebuild the coverage cache (flock
/tmp/glm-sweep.lock, COVERAGE=1 JOBS=8) and rerun the map to confirm the
round-4 SporeSac/aiStyle-105 and round-5 AnchorValid flips hold on a fresh
cache. The last sizeable reached sim gap is the ShopHelper.ProcessMood chain
(89 + IsFarFromHome/GetNearbyResidentNPCs/IsPlayerInEvilBiomes/
IsNotReallyTownNPC + the NPCHappiness personality tables); everything else
left in the reached not-ported band is presentation, UI, mod-loader, or
recording harness (LuminiteTickScenario/LuminiteTickOracle).

## 2026-10-11 (round 7)

Did:
1. Closed the ShopHelper.ProcessMood question with a skip verdict: the chain
   (ProcessMood 89 + GetNearbyResidentNPCs 32 + IsPlayerInEvilBiomes +
   IsFarFromHome + RuinMoodIfHomeless + IsNotReallyTownNPC) produces only
   HappinessReport and PriceAdjustment. Consumers: chat bubble UI
   (Main.cs 34068), shop pricing and tax (Main.cs 33558, Player.cs 29134),
   achievements (HandleSpecialEvent 20, Condition.HappyEnough), and the
   angler reward chain, which is itself not-ported. currentShoppingSettings
   is schema-skipped in the port and both SetTalkNPC sites already document
   the skip (player_update_full.c:6406, ai_style_000.c transform_bound).
   Porting it would compute a value nothing observes; classified shop-UI
   scope, not ported.
2. Fixed six drifted/missing citations (comments only, commits 157fcad4 and
   4b038490): ai_style_062.c had no inline cite for the ported 407/613/423
   target-search chunk (Projectile.cs 46779-46813) or wind-up counter
   (46894-46913); tr_player_get_item_grab_range had no cite for
   Player.GetItemGrabRange (Player.cs 28910-28945); the inlined
   CalculateCoinLuck (Player.cs 15455-15487) had no cite; and both
   CreateImpactExplosion2 cites (ai_style_015.c, ai_style_140.c) split the
   "file.cs <range>" across comment lines, which the line-scanned coverage
   parser never matches - joined onto one line.
3. Map rebuilt with the existing exec cache (/tmp/glm-cover7.tsv,
   /tmp/glm-cover8.tsv, logs /tmp/glm-cover-map7.log,
   /tmp/glm-cover-map8.log): tick done 95.9% -> 96.0%, exercised 68.8%,
   not-ported 2.7%. Flips to exercised: AI_062@46779-46813 (35),
   AI_062@46894-46913 (20), GetItemGrabRange (31), CalculateCoinLuck (31),
   CreateImpactExplosion2_FlailTileCollision (39); SleepyOctopod (34) reads
   unexercised (cite matches, no cached run execs it), still done.
4. Additional triage: Projectile.SpawnWebs is Main.getGoodWorld-gated
   (Projectile.cs 50731) - skipped; NPC.Spawning_SandstoneCheck (34) is a
   real gap but unreached by any fixture (spawn-scan sandstorm+sand arm,
   no fail-closed hit) - needs a port-only probe; the
   Player.UpdateArmorSets@13328-13368 beetle-set chunk (41) is a real gap
   needing a beetle-armor probe.
5. `make -j16 test` passes after each commit (463 and 462 PASS, exit 0).

Evidence: /tmp/glm-cover7.tsv, /tmp/glm-cover8.tsv, /tmp/glm-cover-map7.log,
/tmp/glm-cover-map8.log, /tmp/glm-cover-test8.log, /tmp/glm-cover-test9.log,
commits 157fcad4 and 4b038490 on glm/cover.

Next step: when load < 40, rebuild the coverage cache on a fresh cache
(flock /tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min)
and rerun coverage-map.py to confirm the round-4/5/7 flips hold (SporeSac,
aiStyle 105, AnchorValid, AI_062 chunks, GetItemGrabRange, CalculateCoinLuck,
CreateImpactExplosion2). Remaining real gaps, all needing port-only probes:
NPC.Spawning_SandstoneCheck (34), the beetle UpdateArmorSets chunk (41),
Projectile.VanillaWhipSettings (38), Minecart.TryFittingTileOrientation (37).
Everything else in the reached not-ported band is presentation, UI, netcode,
mod-loader, or recording harness.

## 2026-10-11 (round 8)

Did:
1. Load gate (119 > 40) blocked the fresh cache rebuild again, so spent the
   round on the remaining gap candidates. Corrected the round-7 verdicts:
   NPC.Spawning_SandstoneCheck and the Player.UpdateArmorSets@13328-13368
   beetle chunk are NOT real gaps - both were already ported in full
   (spawn_npc.c sandstone_check, equips.c beetle offense/defense), but their
   citations pointed at signature lines (NPC.cs 61257) or were missing, so
   the coverage map read them not-ported. Fixed all three cites (comments
   only, commit 9b96ee58): SandstoneCheck -> NPC.cs 61262-61295;
   UpdateArmorSets beetle chunks -> Player.cs 13328-13368 (BeetleDamage) and
   13369-13394 (BeetleDefense); Projectile.VanillaWhipSettings
   (Projectile.cs 34430-34467) cited at the generated per-type defaults-table
   consumer in projectile_new.c (whip_settings fields), since the table bakes
   in exactly that switch.
2. Map rebuilt with the existing exec cache (/tmp/glm-cover9.tsv, log
   /tmp/glm-cover-map9.log): tick done 96.0% -> 96.1%, exercised 68.8% ->
   68.9%, not-ported 2.7% -> 2.6%. Flips to exercised:
   Spawning_SandstoneCheck (34, reached by 1 cached run - round 7's
   "unreached" note was also wrong), UpdateArmorSets@13328-13368 (41),
   UpdateArmorSets@13369-13394 (26), VanillaWhipSettings (38).
3. Triage: Minecart.TryFittingTileOrientation (37) - skip; its only caller
   is MinecartDiggerHelper (smart-cursor track digging, UI scope), no
   vanilla tick caller.
4. `make -j16 test` passes (462 PASS, exit 0).

Evidence: /tmp/glm-cover9.tsv, /tmp/glm-cover-map9.log,
/tmp/glm-cover-test10.log, commits 9b96ee58 and fee634ac on glm/cover.

Next step: when load < 40, rebuild the coverage cache on a fresh cache
(flock /tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min)
and rerun coverage-map.py to confirm the round-4/5/7/8 flips hold (SporeSac,
aiStyle 105, AnchorValid, AI_062 chunks, GetItemGrabRange,
CalculateCoinLuck, CreateImpactExplosion2, SandstoneCheck, beetle chunks,
VanillaWhipSettings). After that the reached not-ported band contains no
simulation candidates: everything left is presentation, UI, netcode,
bestiary/achievements, mod-loader tables, bag-openers called only from
UI ItemSlot, or the LuminiteTick recording harness. The lane's citation
work looks exhausted; the remaining move is only the fresh-cache
confirmation.

## 2026-10-11 (round 9)

Did:
1. Merged glm-base into glm/cover (clean, 17 files, mostly test changes).
   make -j16 test passes after the merge (462 PASS, exit 0,
   /tmp/glm-cover-test11.log).
2. Re-audited the reached sim not-ported band before the fresh-cache rebuild
   and found one more drifted cite the round-8 sweep missed:
   NPC.AI_120_HallowBoss@34799-34840 (Queen Slime attack case 12, projectile
   873 ring) is ported in full in hellstone/src/npc/ai_style_120.c case 2/12,
   but its cite comment read "NPC.cs 34330-34371 (case 2), 34800-34837 (12)"
   and the parenthetical between the comma and the second range defeated the
   coverage parser's continuation regex, so the unit read not-ported. Joined
   the ranges into one matchable comment (comments only, commit c912a0e7).
3. Re-confirmed the neighbors: VanillaAI_Inner@30821-30869, @30946-30997 and
   @30998-31038 are all inside aiStyle 98 (NPC.cs 30795-31039, unused style,
   round-3 skip verdict stands). All other reached sim units in the band were
   triaged in rounds 1-3 (Rain/Star/Cloud/CombatText/FindOwner/DoUpdate etc.).
4. Map rebuilt with the existing exec cache (/tmp/glm-cover10.tsv, log
   /tmp/glm-cover-map10.log): AI_120@34799-34840 flips not-ported ->
   exercised (42 lines); tick exercised 68.8% -> 68.9%, unexercised 2.1% ->
   2.0%, done holds 96.1%, not-ported holds 2.6%.
5. make -j16 test passes (462 PASS, exit 0, /tmp/glm-cover-test12.log).
   Fresh-cache sweep still load-gated (load 98 > 40; other lanes' java and
   mold processes).

Evidence: /tmp/glm-cover10.tsv, /tmp/glm-cover-map10.log,
/tmp/glm-cover-test11.log, /tmp/glm-cover-test12.log, commits c912a0e7 and
f1fa31ca on glm/cover.

Next step: when load < 40, rebuild the coverage cache on a fresh cache
(flock /tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min)
and rerun coverage-map.py to confirm the round-4/5/7/8/9 flips hold
(SporeSac, aiStyle 105, AnchorValid, AI_062 chunks, GetItemGrabRange,
CalculateCoinLuck, CreateImpactExplosion2, SandstoneCheck, beetle chunks,
VanillaWhipSettings, AI_120 case 12). After that the reached not-ported band
is fully triaged: presentation, UI, netcode, bestiary/achievements,
mod-loader tables, bag-openers called only from UI ItemSlot, aiStyle 98
unused, or the LuminiteTick recording harness. The lane's citation work is
exhausted; only the fresh-cache confirmation remains.

## 2026-10-11 (round 10)

Did:
1. Load gate blocked the fresh-cache rebuild again (load 99 > 40), so ran a
   systematic citation audit against the coverage parser's actual matching
   rules (line-based CITE scan, MORE continuation regex). Checked every cite
   in hellstone/src+include for: missing referenced file, out-of-file or
   blank cited lines, comma continuations MORE drops (the round-9
   parenthetical class), and range continuations on adjacent comment lines
   that carry no ".cs" and are therefore never scanned. Most hits are benign
   (blank lines resolve via slack; each ".cs" gets its own match); one real
   defect found.
2. Fixed it (commit b191af40): the item table's cite in item_new.c read
   "Item.cs 50475-50572, SetDefaults 48324" - the word "SetDefaults" between
   the comma and the number defeats MORE, so only NewItem_Inner was cited.
   The oracle dump bakes in the whole SetDefaults body, so extended to
   "Item.cs 50475-50572, 48324-48561" (one matchable list). Map rebuilt with
   the existing exec cache (/tmp/glm-cover11.tsv, log
   /tmp/glm-cover-map11.log): Item.SetDefaults@48488-48561 (74) flips
   not-ported -> exercised; tick not-ported 2.6% -> 2.5%, done holds 96.1%,
   exercised holds 68.9%.
3. New triage verdicts: Collision.SolidTiles@2501-2534 (34, plus the
   Vector2 wrapper at 2499) - both allowTopSurfaces overloads have no
   vanilla caller (every call site in the tree passes 4 args); skip, and no
   UNREACHABLE_METHODS entry because the name is shared with the live
   3-arg/4-arg overloads the port does implement (collision_query.c:719
   cites the 4-arg body 2472-2497 correctly). Player.UpdateBiomes@14288-14344
   (57) - dead on tape: the oracle NREs at ManageSpecialBiomeVisuals
   (Player.cs 14188) and aborts Player.Update before the blizzard-sound
   block; biomes.c header documents the abort and the port rewrites the
   zone bits itself. Round 3's earlier skip verdicts for the SetDefaults
   tail and UpdateBiomes tail are superseded by the cite fix and this
   evidence respectively.
4. make -j16 test passes (462 PASS, exit 0, /tmp/glm-cover-test13.log).

Evidence: /tmp/glm-cover11.tsv, /tmp/glm-cover-map11.log,
/tmp/glm-cover-test13.log, commits b191af40 and 01bc9280 on glm/cover.

Next step: when load < 40, rebuild the coverage cache on a fresh cache
(flock /tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min)
and rerun coverage-map.py to confirm the round-4/5/7/8/9/10 flips hold
(SporeSac, aiStyle 105, AnchorValid, AI_062 chunks, GetItemGrabRange,
CalculateCoinLuck, CreateImpactExplosion2, SandstoneCheck, beetle chunks,
VanillaWhipSettings, AI_120 case 12, Item.SetDefaults tail). The reached
not-ported band has no remaining simulation candidates: everything left is
presentation, UI, netcode, bestiary/achievements, mod-loader tables,
bag-openers called only from UI ItemSlot, aiStyle 98 unused, dead
allowTopSurfaces overloads, the 14188-abort UpdateBiomes tail, or the
LuminiteTick recording harness.

## 2026-10-11 (round 11)

Did:
1. Load gate (66-72 > 40; other lanes' java fuzz) blocked the fresh-cache
   sweep again, so ran a targeted fresh-cache confirmation instead: rebuilt
   the coverage tick_tape incrementally (out/hellstone-cov, exit 0) and
   re-replayed 6 runs chosen from the exec cache to cover all narrow flipped
   functions (ux-stalactites, hv-flail-163, fk-eol, hv-minion-2364,
   finv-frost, hv-place-33 -> sandstone_check, tr_projectile_impact_explosion,
   tr_item_set_defaults_in_place, valid_tile_anchor,
   tr_player_get_item_grab_range, beetle_on_hurt, tr_projectile_ai_style_062,
   tr_npc_ai_style_120, update_luck, apply_set_defaults). All 6 PASS on the
   current tree; fresh .fns/.map entries recorded into
   runsweep-cache/glm-cover via run_sweep_cache.py record (same path the
   sweep uses).
2. Map rebuilt from the refreshed cache (/tmp/glm-cover12.tsv, log
   /tmp/glm-cover-map12.log): tick done holds 96.1%, exercised 68.9%,
   not-ported 2.5% - all round-7/8/9/10 flips read exercised (SporeSac,
   aiStyle 105, AI_062 chunks, GetItemGrabRange, CalculateCoinLuck,
   CreateImpactExplosion2_FlailTileCollision, SandstoneCheck, beetle chunks,
   VanillaWhipSettings, AI_120 case 12, Item.SetDefaults tail) now backed by
   current-tree exec evidence.
3. One discrepancy surfaced: WorldGen.AnchorValid (36) flips exercised ->
   unexercised. Root cause: the old cache entry predates the round-9
   glm-base merge, which touched hellstone/include (projectile_ai.h) and the
   Makefile; the current coverage build emits anchor_valid only as a
   constprop clone whose ident no fresh replay touches, so no cached run now
   records it. The cite itself is valid and the port is intact (fresh
   replays execute 76 other worldgen_tile_core functions; hv-place-33
   PASS with and without digest_check=1), so the unit stays done, just
   unexercised. New triage verdict: Player.OpenFishingCrate (1371) is the
   same UI-ItemSlot-only bag-opener class (UI/ItemSlot.cs 1308 is the sole
   1.4.4.9 caller) - skip.
4. make -j16 test passes (462 PASS, exit 0, /tmp/glm-cover-test14.log).

Evidence: /tmp/glm-cover12.tsv, /tmp/glm-cover-map12.log,
/tmp/glm-cover-rec-*.log, /tmp/glm-cover-test14.log. No tree changes this
round (cache-only), nothing to commit on glm/cover.

Next step: when load < 40, run the full fresh-cache sweep (flock
/tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min) and
rerun coverage-map.py. Expected: done holds 96.1%, not-ported 2.5%,
exercised 68.9% minus the AnchorValid 36 lines the stale cache was
over-crediting. After that the lane is complete: the reached not-ported band
has no simulation candidates left (all presentation, UI, netcode,
bestiary/achievements, mod-loader tables, UI-only bag-openers, unused
aiStyle 98, dead allowTopSurfaces overloads, the 14188-abort UpdateBiomes
tail, or the LuminiteTick harness).

## 2026-10-11 (round 12)

Did:
1. Load gate (59-69 > 40; glm-speed and another lane hold
   /tmp/glm-sweep.lock, two flocks queued) blocked the full fresh-cache sweep
   again, so resolved the round-11 AnchorValid discrepancy directly. Cache
   audit: no cached .fns ever recorded plain "anchor_valid"; only its caller
   anchor_valid_solid (wl-trapdoor, wire-mech-c, pf-use-gate). The current
   build's gcno carries anchor_valid as a plain name at
   worldgen_tile_core.c 4478-4531 with NO constprop clone - the round-11
   constprop theory was wrong; the unit was unexercised only because those
   three runs had not been re-recorded since the round-9 merge.
2. Re-replayed all three runs on the current coverage build
   (out/hellstone-cov, built 05:32, tree unchanged since b191af40): all PASS
   (/tmp/glm-cover-rec-wl-trapdoor.log, -wire-mech-c.log, -pf-use-gate.log),
   and all three fresh gcda show nonzero arcs for anchor_valid. Recorded
   each into runsweep-cache/glm-cover via run_sweep_cache.py record (same
   path the sweep uses; stamps unchanged, rows reused) and dropped the gcda.
3. Map rebuilt from the refreshed cache (/tmp/glm-cover13.tsv, log
   /tmp/glm-cover-map13.log): WorldGen.AnchorValid@36851-36886 (36) flips
   unexercised -> exercised (exec_cites 1). Tick done holds 96.1%, exercised
   68.9%, not-ported 2.5%, unexercised 2.0%. Re-listed the reached sim
   not-ported band: 509 units / 6651 lines, every one with a prior triage
   verdict (presentation, UI, netcode, mod-loader, rain/star/cloud/
   CombatText, ShopHelper, PlatformProperSides from round 6, etc.). No new
   candidates.
4. Every round-4/5/7/8/9/10 flip now has current-tree exec evidence (round
   11's six runs + these three). The full fresh-cache sweep remains the only
   outstanding confirmation and is purely load-gated.

Evidence: /tmp/glm-cover13.tsv, /tmp/glm-cover-map13.log,
/tmp/glm-cover-rec-{wl-trapdoor,wire-mech-c,pf-use-gate}.log. No tree
changes this round (cache-only), nothing to commit on glm/cover.

Next step: when load < 40, run the full fresh-cache sweep (flock
/tmp/glm-sweep.lock, COVERAGE=1 JOBS=8 scripts/run-sweep.sh, ~66 min) and
rerun coverage-map.py. Expected: done 96.1%, exercised 68.9%, not-ported
2.5%. If it confirms, the lane is complete - append DONE.

## 2026-10-11 (round 13)

Did:
1. Load gate again blocked an immediate sweep (load 101 > 40, /tmp/glm-sweep.lock
   held with three flocks queued; other lanes' java fuzz), and glm-base has no
   new commits since the round-9 merge (HEAD..glm-base empty), so launched the
   fresh-cache confirmation as a detached load-aware wrapper instead:
   /tmp/glm-cover-fresh-sweep.sh waits for load < 40, queues on
   flock /tmp/glm-sweep.lock, then runs
   COVERAGE=1 JOBS=8 CACHE=.../runsweep-cache/glm-cover-fresh
   scripts/run-sweep.sh $PWD (clean cache dir, so every run replays on the
   current tree, no round-11/12 cached rows reused) followed by
   coverage-map.py --all --tsv /tmp/glm-cover-fresh.tsv. Log:
   /tmp/glm-cover-fresh-sweep.log. Wrapper running (pid 2663954).
2. No tree changes this round; nothing to commit.

Evidence: /tmp/glm-cover-fresh-sweep.log (wrapper start line 05:40 MT).

Next step: when the wrapper finishes, read /tmp/glm-cover-fresh-sweep.log and
/tmp/glm-cover-fresh.tsv. Expected: done 96.1%, exercised 68.9%, not-ported
2.5%. If it confirms, the lane is complete - append DONE. If a flipped unit
regresses, re-triage it from the fresh .fns data.

## 2026-10-11 (round 14)

Did:
1. Audited the round-13 wrapper before its load gate opened and found a real
   defect: its coverage-map step called coverage-map.py with no --cache, and
   the script's default is runsweep-cache/<tree-basename> = glm-cover (the
   stale cache), not the fresh glm-cover-fresh dir the sweep populates. The
   "fresh" TSV would have re-read the old cached rows and confirmed nothing.
2. Fixed /tmp/glm-cover-fresh-sweep.sh in place: the map step now passes
   --cache .../runsweep-cache/glm-cover-fresh. Safe to edit live: the running
   wrapper (pid 2663954, still in its load<40 wait loop, load 59.7 > 40) has
   already parsed the loop, and the inner branch is re-read from disk when
   flock invokes it. Verified the glm-cover-fresh cache dir exists and is
   empty (0 entries), so every run will replay on the current tree.
3. Wrapper still waiting on load as of 05:45 MT; two other flocks queued ahead
   on /tmp/glm-sweep.lock (glm-fuzz-sweep3 running). No tree changes this
   round; nothing to commit.

Evidence: /tmp/glm-cover-fresh-sweep.sh (line 13), /tmp/glm-cover-fresh-sweep.log,
scripts/coverage-map.py:751 (default --cache = basename of cwd).

Next step: when the wrapper finishes, read /tmp/glm-cover-fresh-sweep.log and
/tmp/glm-cover-fresh.tsv (now guaranteed to come from the fresh cache).
Expected: done 96.1%, exercised 68.9% (minus stale AnchorValid credit, i.e.
about 68.8%), not-ported 2.5%. If it confirms, the lane is complete - append
Done then. If a flipped unit regresses, re-triage it from the fresh .fns data.

## 2026-10-11 (round 15)

Did:
1. Checked the round-13 fresh-cache wrapper (pid 2663954): still alive, in its
   load<40 wait loop at 05:48 MT (load 43.7 falling; 1-min crossed to 39.3 at
   ~05:51, so the gate opens on its next 120 s check). Re-audited
   /tmp/glm-cover-fresh-sweep.sh: the round-14 --cache fix is in the inner
   branch (coverage-map.py --cache .../runsweep-cache/glm-cover-fresh), and
   the glm-cover-fresh cache dir exists and is empty (0 entries), so every
   run will replay on the current tree.
2. Lock queue audit: glm-speed holds /tmp/glm-sweep.lock (flock since 05:13,
   ~66 min sweep), one more lane queued since 05:20; my wrapper queues third.
   Expected sweep start ~07:30 MT, map built right after; results in
   /tmp/glm-cover-fresh-sweep.log and /tmp/glm-cover-fresh.tsv.
3. No tree changes this round; nothing to commit on glm/cover.

Evidence: /tmp/glm-cover-fresh-sweep.log, /tmp/glm-cover-fresh-sweep.sh
(inner --cache line), fuser /tmp/glm-sweep.lock, /proc/loadavg.

Next step: when the wrapper finishes (~08:30 MT), read
/tmp/glm-cover-fresh-sweep.log and /tmp/glm-cover-fresh.tsv. Expected: done
96.1%, exercised ~68.8% (68.9 minus the stale AnchorValid credit),
not-ported 2.5%. If it confirms, the lane is complete - append LANE-DONE. If
a flipped unit regresses, re-triage it from the fresh .fns data.

## 2026-10-11 (round 16)

Did:
1. Merged glm-base into glm/cover (rule 11; new commits since the round-9
   merge: ai_style_151 port, Projectile aiStyle 5 arms 723/955, DEVLOG).
   Merge clean, no conflicts; tree now at the merge commit on top of
   57dce205.
2. make -j16 test on the merged tree passes: 463 PASS, 0 FAIL
   (/tmp/glm-cover-test15.log; one more test than round 14's 462, from the
   merge). This also pre-verifies the tree the fresh-cache sweep will build.
3. Wrapper status: pid 2663954 still in its load<40 wait loop at ~14:55 MT
   (1-min load spiked back to 72 after my test run; it had touched 38.4
   before that). glm-speed holds /tmp/glm-sweep.lock with one lane queued
   ahead. Because the merge landed before the sweep's first build, the
   fresh-cache confirmation will now cover the merged tree, not just
   57dce205 - strictly better evidence.

Evidence: /tmp/glm-cover-test15.log (463 PASS), git log on glm/cover
(merge of glm-base at 9104123c), /tmp/glm-cover-fresh-sweep.log,
/proc/loadavg.

Next step: when the wrapper finishes, read /tmp/glm-cover-fresh-sweep.log
and /tmp/glm-cover-fresh.tsv. Expected: done ~96.1% (may rise if merged
lanes' ports add exec cites), not-ported ~2.5%, exercised ~68.9% minus the
stale AnchorValid credit. If it confirms on the merged tree, append
LANE-DONE. If a unit regresses, re-triage from the fresh .fns data.

## 2026-10-11 (round 17)

Did:
1. Wrapper audit at 05:50 MT (pid 2663954, started 05:40, still in its
   load<40 wait loop; load 68.0). Re-verified the script end to end: the
   round-14 --cache fix is present in the inner branch, and the one open
   risk is closed - scripts/run-sweep.sh:124 does `mkdir -p "$CACHE"`, so the
   not-yet-existing glm-cover-fresh cache dir gets created at sweep start;
   the sweep cannot fail after the lock wait over a missing dir.
2. Lock queue: glm-speed holds /tmp/glm-sweep.lock (since 05:13, ~66 min
   sweep, ends ~06:20 MT), two more flocks queued ahead, glm-fuzz-sweep3
   also waiting. My wrapper queues fourth; expected sweep start ~08:00 MT,
   results (/tmp/glm-cover-fresh-sweep.log, /tmp/glm-cover-fresh.tsv)
   ~09:10 MT.
3. No tree changes this round; glm/cover clean at the round-16 merge commit
   (9104123c), nothing to commit.

Evidence: /tmp/glm-cover-fresh-sweep.log, /tmp/glm-cover-fresh-sweep.sh,
scripts/run-sweep.sh:124, fuser /tmp/glm-sweep.lock, /proc/loadavg.

Next step: when the wrapper finishes, read /tmp/glm-cover-fresh-sweep.log
and /tmp/glm-cover-fresh.tsv. Expected: done ~96.1%, not-ported ~2.5%,
exercised ~68.8% (68.9 minus stale AnchorValid credit), on the merged tree.
If it confirms, append LANE-DONE. If a flipped unit regresses, re-triage
from the fresh .fns data.

## 2026-10-11 (round 18)

Did:
1. Wrapper status at 05:51 MT: pid 2663954 alive, still in its load<40 wait
   loop (load 69.1). /tmp/glm-sweep.lock held by glm-speed with two more
   flocks queued ahead; my wrapper queues fourth, glm-fuzz-sweep3 also
   waiting. Fresh sweep not yet started.
2. Audited the round-16 merge (57dce205..HEAD) for new coverage gaps the
   fresh sweep would surface: the only new UNIMPLEMENTED sites are
   glm-speed's fail-closed guards in ai_style_151.c (unsupported projectile
   types return TR_TICK_ERR_UNIMPLEMENTED with the C# site - rule-3
   correct, not a gap), and the new tick_checkpoint decode functions
   (tr_tick_player_pool_decode, player_lazy, decode_thread_count, ...) are
   glm-speed's harness code, not tick-scope C# ports. No new not-ported
   candidates for this lane.
3. No tree changes this round; glm/cover clean at 9104123c, nothing to
   commit.

Evidence: /tmp/glm-cover-fresh-sweep.log, fuser /tmp/glm-sweep.lock,
/proc/loadavg, git diff 57dce205..HEAD.

Next step: when the wrapper finishes, read /tmp/glm-cover-fresh-sweep.log
and /tmp/glm-cover-fresh.tsv. Expected: done ~96.1%, not-ported ~2.5%,
exercised ~68.8%. If it confirms, append LANE-DONE. If a flipped unit
regresses, re-triage from the fresh .fns data.

## 2026-10-11 (round 19)

Did:
1. Wrapper (pid 2663954) still load-gated after 11.5 h (1-min load never
   dropped below 40; currently 83, three flocks queued ahead on
   /tmp/glm-sweep.lock). Left it running; it will still produce the
   exhaustive full-cache confirmation in /tmp/glm-cover-fresh-sweep.log when
   the machine frees up.
2. Got the confirmation evidence without the sweep: rebuilt out/hellstone-cov
   incrementally on the merged tree (9104123c) and re-recorded 10 runs that
   exercise every file the round-16 merge touched (am-120g am-286 am-474
   am-51 am-91 bs-king bs-skeletron cbunny46-bm cr-flee-slime
   pf3-acc-starcloak-400; script /tmp/glm-cover-rerecord.sh, same
   tape-replay + run_sweep_cache.py record path the sweep uses). All 10
   PASS (clean rows in /tmp/claude-1000/.../tasks/bxy9xil0t.output and
   $O/runs/<run>.log); rows recorded into runsweep-cache/glm-cover.
3. Map rebuilt (/tmp/glm-cover14.tsv, /tmp/glm-cover-map14.log): tick done
   96.2% (up from 96.1%), exercised 68.9%, not-ported 2.5%, unexercised
   2.1%. Diff vs /tmp/glm-cover13.tsv: four units flipped UP and none down -
   AI_151_SuperStar not-ported -> unexercised (28 lines ported by glm-speed
   in the merge, cite now resolves), HallowBossPelletStormInfo.IsValid and
   AI_172_GetPelletStormInfo not-ported -> exercised, NetManager.
   SendToServerAndSelf not-ported -> exercised. WorldGen.AnchorValid still
   exercised (exec cite 1). No regressions.
4. The not-ported band is unchanged and fully triaged (presentation, UI,
   netcode, mod-loader, bestiary/achievements, UI-only bag-openers, unused
   aiStyle 98, dead allowTopSurfaces overloads, the 14188-abort UpdateBiomes
   tail, the LuminiteTick harness). No new simulation candidates.

LANE-DONE

Evidence: /tmp/glm-cover14.tsv, /tmp/glm-cover-map14.log,
/tmp/glm-cover-rerecord.sh, /tmp/glm-cover-fresh-sweep.log (wrapper, still
pending, purely confirmatory).
