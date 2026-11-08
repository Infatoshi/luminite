(round 2 task started 2026-10-11 04:20; round 1 merged into statelog 9bfd668e)

## 2026-10-11 04:45 (round 2, session 1)

Re-probed all 391 types in newproj.tsv with port-only projectile probes
(probe=1 probe.projectile=TYPE on the hv-shoot-674 base scenario, 300 ticks,
8 parallel). Results: 314 clean, 77 still stop. Stop sites: 59 at
NewProjectile admission (Projectile.cs 9159), 15 at the Damage-hit gate
(combat.c:9395 / Projectile.cs 10385), 1 at StatusNPC 9427 (dart 477), and
one each at TreeTops 53423 (868) and RandomizeBackground 53426 (869)
(probe-incidental world/background code). Per-type results saved to
/home/infatoshi/luminite-anvil/glm/npc/stops-round2.tsv
(type, aiStyle, stop site; clean types not included).

Fixed (16 types, all gate/allowlist entries, no new AI):
- Golf balls 739-752 (aiStyle 149, IsAGolfBall): no Damage/StatusNPC arm in
  C# (Projectile.cs 9427-12400); added to combat_supported_proj and the
  StatusNPC no-arm gate.
- Nebula Blaze 635: only arm is the 634/635 immune[owner]=5 (11395-11397),
  already ported; added to both gates.
- Poison dart 477: retarget arm (11100) already ported; added to the
  StatusNPC no-arm gate.
Evidence: all 16 probes clean; make -j16 test PASS; tape-replay of
hv-shoot-674 and dd2-t2 PASS. Commits 0086af42, 30a60085 on glm/npc.
No existing recording uses any of these types (grep over runs).

Next step: aiStyle 31 (7 types: 146-149, 1015-1017) and aiStyle 33
(6 types: 163, 310, 1008-1011) stop at NewProjectile admission and need the
actual AI-style arm ported (ai_style_031.c / ai_style_033.c plus SetDefaults
registration in projectile_new.c). Load was 196, so no sweep was run;
run-sweep --changed under the sweep lock when load drops below 40.
## 2026-10-11 05:10 (round 2, session 2)

Cleared the two NewProjectile families the last session queued (13 types,
commit 09773727 on glm/npc):

- aiStyle 31 sprays 146-149, 1015-1017: ai_style_031.c existed but was not
  wired into tr_projectile_new_supported_type (145 was admitted explicitly,
  which is why 145 never stopped). Extended style 31 to 1015-1017
  (WorldGen.Convert conversion 5/6/7 and dust 311/312/313, Projectile.cs
  19910-19944; tr_worldgen_convert already had cases 5-7).
- aiStyle 33 flares 163, 310, 1008-1011: same missing gate wiring, plus two
  fail-closed arms now ported: 1010's hslToRgb dummy dust color
  (Projectile.cs 20142-20147) and 1008's SpelunkerProjectileHelper
  (SpelunkerProjectileHelper.cs 3-56) with its 10-frame
  OnPreUpdateAllProjectiles hook called from tick_in_world.c before the
  projectile loop (Main.cs 15068/15380), positionsChecked in
  sim->spelunker_helper, tilesChecked as pool-32 bitmap, RNG site 45.
- proj_style31_test contract updated: 1015-1017 open, 1018 (aiStyle 67) closed.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: all 13
clean. make -j16 test PASS (462 PASS, 0 FAIL). Load was 99 so no sweep;
tape-replay of hv-shoot-674 and dd2-t2 PASS (the new per-tick helper hook
changes no digest for runs without a 1008 flare; no passing run can spawn
any of these types or it would have stopped before).

Next step: aiStyle 1 (6 types: 532, 638-640, 709, 937) and aiStyle 0
(5 types: 457, 458, 832, 924, 925) - each needs per-type AI/Kill/Damage arm
review in Projectile.cs (532 at 5620/14257, 638-640 at 6411/11522/13099)
before admission; then aiStyle 25 (1005, 1013, 1021), 27 (132, 156, 157),
105 (567, 568), 106 (569-571). Load permitting, run-sweep --changed under
the sweep lock.

## 2026-10-11 05:15 (round 2, session 3)

Cleared the aiStyle 0 and aiStyle 1 families (11 types, commit 0b0de267 on
glm/npc, after the statelog merge 7ae57bde):

- aiStyle 0 (457, 458, 832, 924, 925): no AI body, no SetDefaults branch, no
  Kill/Damage special-casing in C# - admission only.
- aiStyle 1 (532, 638, 639, 640, 709, 937): ported the AI_001 per-type arms,
  the OnTileCollide bounces (new 532 arm; 640 added to the 466/580 helper;
  937 added to the 921/926 bounce), Kill visuals (532 into the 21/471 arm;
  709 into the 459 arm with its Electrosphere 443 pull/spawn; 639/640 dust
  and the 640 trail spawn with ai[1] = killTimeLeft+1 (+1 loop-cursor rule);
  638 HitTiles dust; 937 dust) and the 638-640 Damage post-hit arm
  (Projectile.cs 11522-11526). Added the types to the fail-closed gates
  (NewProjectile, Damage hit, StatusNPC, Kill visuals, Kill owner drop).
  Kill now snapshots timeLeft at entry for the 640 trail spawn ai[1].
- proj_style4_test contract updated: 709 open (was pinned closed).
- DEVLOG entry lists the port-only work as no oracle evidence.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: all 11
clean. make -j16 test PASS (462, 0 FAIL). tape-replay of hv-shoot-674 and
dd2-t2 PASS. No existing recording spawns any of these types (grep over
runs' tape.json). Load 74 (> 40), so no sweep was run; run-sweep --changed
under the sweep lock when load drops.

Next step: aiStyle 25 (1005, 1013, 1021), 27 (132, 156, 157), 105 (567,
568), 106 (569-571), then the remaining NewProjectile stops by family.
## 2026-10-11 05:30 (round 2, session 4)

Cleared the aiStyle 25, 27, 105, and 106 families (11 types, commits on
glm/npc, statelog already up to date at merge):

- aiStyle 25 (1005, 1013, 1021, plus 727): AI, OnTileCollide, and Kill arms
  were already ported in ai_style_025.c; wired
  tr_projectile_style25_supported_type into the NewProjectile, Damage-hit,
  and StatusNPC no-arm gates. No per-type Damage/StatusNPC arm in
  Projectile.cs 9427-12400.
- aiStyle 27 (132, 156, 157): same gate wiring with
  tr_projectile_style27_supported_type. The 132 damage * 0.85 cut was
  already in combat.c (11087); the num/num2/num3 block at 12909 is
  GetAlpha (presentation), not Damage.
- aiStyle 105 (567, 568): new ai_style_105.c porting the AI body
  (Projectile.cs 25690-25808: localAI[0] pulse, scale/rotation,
  identity%6 velocity wobble, ai[0] lifetime with the sporeSac pull
  multipliers, nearest-chaseable-NPC homing within 340) and the Kill
  spore-gas spawn (52673-52679; RNG sites 52674 x2 and 52677; skipped
  when the AI expired it with ai[1] = 1). StatusNPC buff 20 arm
  (9510-9511). Added to tick.mk (the file is not wildcarded).
- aiStyle 106 (569-571): ai_style_106.c already ported; admitted into the
  three gates.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: all 12
types PASS (1005/1013/1021/727/132/156/157/567/568/569/570/571).
make test PASS (462, 0 FAIL). tape-replay of hv-shoot-674 and dd2-t2 PASS.
No existing recording spawns any of these types (parsed every
runs/*/tape/tape.json for type fields).

Next step: remaining NewProjectile families, biggest first: 151 (728),
152 (729), then singles/small families 37 (186), 38 (187), 23 (188),
74 (434), 76 (441), 84 (455), 93 (514), 104 (565), 116 (607), 117 (624),
127 (656), 126 (670), 142 (708), 5 (723). Load was 74-97 the whole session,
so no sweep was run; run-sweep --changed under the sweep lock when load
drops below 40.
## 2026-10-11 05:45 (round 2, session 5)

Cleared the aiStyle 151/152 pair plus two no-arm singles (4 types, commits
on glm/npc):

- aiStyle 151 (728 Empress star): new ai_style_151.c porting AI_151_SuperStar
  (Projectile.cs 16433-16460: alpha -10 clamp 100, soundDelay RNG site 16441,
  rotation, screen-hitbox-gated gore with SelectRandom draws at 16447-16448,
  dust 228 loop with RotatedBy tail) and the Kill dust/gore body (54442-54461:
  7x dust 58, 8x+4x NewDustPerfect 278 with RNG sites 54449/54453, 7 gores
  behind the screen check). Ported the Damage per-hit arm SummonSuperStarSlash
  (11573-11574, 12007-12015) into apply_hit: it spawns 729 with the
  NextVector2CircularEdge RNG at 12008 and the parent crit/armor-pen stack
  (TML 143-159), mirroring tr_projectile_summon_monk_ghast.
- aiStyle 152 (729): AI and Kill were already ported (ai_style_152.c); admitted
  into the NewProjectile, Damage-hit, and StatusNPC no-arm gates. Shimmer arm
  for styles 151/152 was already in projectile_shimmer.
- 918 (AI_178) and 995 (AI_192): SetDefaults only, no arms (Projectile.cs
  9427-12400, 50708-57404); admission plus Damage-hit/StatusNPC no-arm gates.
  Kill chains already covered styles 178/192.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 728, 729,
918, 995 all PASS. make test 462 PASS, 0 FAIL. tape-replay of hv-shoot-674 and
dd2-t2 PASS. No existing recording spawns any of these types (grep over
runs/*/tape/tape.json). Load 47-63, so no sweep was run.

Remaining NewProjectile stops (22): 186 (37), 187/964 (38), 188 (23), 434 (74),
441 (76), 455 (84), 514 (93), 565 (104), 607 (116), 624 (117), 656 (127),
670 (126), 708 (142), 723/955 (5), 813 (108), 857 (168), 871 (172), 916 (176).
Notes for next session: 514, 857, 871, 916 already have style files supporting
their type but need their Damage/Kill arms reviewed (514: immune[owner]=1 at
11369, Kill dust 55396; 857: arm 11544; 871: 12329; 916:
EmitBlackLightningParticles 11341). 723/955 need AI_005 per-type arms. Styles
37, 74, 104, 116 have no ai_style file yet. 188, 441, 455, 624, 813, 656, 670,
708 need their style's supported-type list extended after arm review.
## 2026-10-11 06:00 (round 2, session 6)

Cleared 6 of the 16 remaining NewProjectile stops (2 commits on glm/npc,
glm-base already up to date at merge):

- 514 (93), 857 (168), 871 (172), 916 (176): admission commit d178e058.
  514's Damage immune arm (11369-11371) and Kill dust (55396) were already
  ported (combat.c 10462, projectile_update.c 7590). 857's Damage post-hit
  arm (11544-11546) ported into apply_hit next to the 642 arm. 871's
  bullet-storm Colliding arm (12329-12341, from AI_172_GetPelletStormInfo
  32551-32562: 6 storms x 3 bullets, deterministic off localAI[0]) ported
  into colliding() in projectile_shell.c, which the probe hits on tick 1
  (the probe scenario has an NPC at spawn). 916's only arm,
  EmitBlackLightningParticles (11341), is a netMode-2 no-op
  (SendToServerAndSelf does nothing at netMode 2, NetManager.cs 93-102;
  SpawnParticlesDirect skips at netMode 2).
- 723 (5) + 955 (5): commit 7a75db65. 723: tileCollide/alpha arms extended,
  the 17826-17845 visual arm (screen-gated gore 17, 3x NewDustPerfect 267
  Blue/White pairs, float angle order) and the Kill arm (54472-54492: 10x
  dust 88 noGravity with velocity.X *= 2, 3x gore SelectRandom(16, 17, 17)
  with velocity *= 2, starCloakCooldown = 60 plus the 4143 item drop;
  owner-block exclusion extended to 723-726). 955: shares the type-12 arms
  (17798-17810 visuals, 54828-54852 Kill); no Damage (the getGood reflect
  at 10468 already fails closed), StatusNPC, or owner-block arm.
  proj_style5_test contract updated: 955 open.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 514,
857, 871, 916, 723, 955 all PASS. make test 462 PASS, 0 FAIL.
tape-replay of hv-shoot-674 and dd2-t2 PASS. No existing recording spawns
any of these types (grep over runs/*/tape/tape.json). Load 74-99 all
session, so no sweep was run.

Next step: remaining NewProjectile stops (16): 186 (37), 187 (38), 964
(187, Damage cut x0.85 at 11097 unported), 188 (23), 434 (74), 441 (76),
455 (84), 565 (104), 607 (116), 624 (117), 656 (127, Damage arm 11531:
array[i] = 8, immune 0, localAI[0] += 1), 670 (126), 708 (142), 813 (108).
aiStyles 37, 38 and 104 have no AI body or dispatch in the port, so 186,
187, 964 (style 187 exists but 38 does not) and 565 need new style files;
188, 441, 455, 607, 624, 656, 670, 708, 813 have dispatch + style files and
need supported-type extension after arm review (607's Damage arm is at
11517-11520, ai[0] = 1, friendly = false; 624's at 10840; 656's at 11531).

## 2026-10-11 06:20 (round 2, session 7)

Cleared 6 more NewProjectile stops (2 commits on glm/npc, 67c95d97 + the
670 commit, DEVLOG appended):

- 188 (23), 441 (76), 455 (84), 624 (117), 813 (108): all five had their
  AI bodies already ported (each style file listed the type) and were only
  missing gate wiring plus arm review. 188: StatusNPC buff 323 arm ported
  (Projectile.cs 9724-9727; the no-arm list wrongly included 188 - removed),
  hitbox Inflate(20) and wet-Kill already ported. 624: Damage
  knockback/direction arm (10840-10853) ported into apply_hit (num21 =
  1/knockBackResist, knockBack = 4*num21, num3 update, direction arm).
  441/455/813: no Damage/StatusNPC arms (441's Kill StopAbilityCharge and
  455's beam Colliding arm already ported; 813's only extra site is
  GetAlpha, presentation). All five wired into the NewProjectile gate via
  their style supported-type fns, into combat_supported_proj, and into the
  StatusNPC no-arm list (441/455/624/813).
- 670 (126): ported the AI_126 arms the 654-only port skipped: the
  num1025 sibling shortening (28084-28086) and the ai[1] == 12 child
  spawns (28101-28113, two children at localAI[1] 0 then one per sign
  step, localAI[1] +/- 1, ApplyStatsFromSource mirror like ai_style_127).
  style126 supported-type extended to 670 and wired into NewProjectile.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks:
188, 441, 455, 624, 813, 670 all PASS. make test 462 PASS, 0 FAIL.
tape-replay of hv-shoot-674 and dd2-t2 PASS. No existing recording spawns
any of these types (grep over runs/*/tape/tape.json). Load 46-67, so no
sweep was run.

Next step: remaining NewProjectile stops (8): 656 (127) and 708 (142) need
style-file extensions (656: num1041 = 900, the damage = 0 clamp at 28220
and the owner CanHitLine scan at 28243, Damage arm 11531 array[i] = 8 /
immune 0 / localAI[0] += 1; 708: AI_142 held arm 50168-50236 with the 709
spawn at itemAnimation 2/6/10, Damage direction switch already ported).
Then the new-style-file types: 186 (37), 187 (38), 964 (38), 434 (74),
565 (104), 607 (116). 964's Damage cut x0.85 at 11097.

## 2026-10-11 06:25 (round 2, session 8)

Cleared the remaining 8 NewProjectile stops; the newproj.tsv list is done
(2 commits on glm/npc: 0565103f + d12f8507, glm-base merged first):

- 656 (127): ported the AI arms the 657-only file skipped: num1041 = 900
  lifetime (657 keeps 300), the localAI[0] >= 30 damage = 0 clamp
  (Projectile.cs 28220-28226) and the owner CanHitLine column scan
  (28243-28267), plus the Damage apply_hit arm array[i] = 8 / immune 0 /
  localAI[0] += 1 (11531-11535). No Kill or owner-block arm.
- 708 (142): ported the AI_142 held branch (50168-50240): the 709 spawn at
  itemAnimation 2/6/10 with the NextVector2Square draws kept before the
  switch overwrites vector7, and the dust 226 loop with Next(6)/Next(3)
  gates; localAI[0] decrement is now 699-only. 709 was already admitted.
- 964 (187): ai_style_187.c already supported it; admitted into the
  NewProjectile gate (its x0.85 damage cut was already in the apply_hit
  switch from the statelog merge).
- 186 (37), 187 (38), 434 (74), 565 (104), 607 (116): new style files
  ai_style_037/038/074/104/116.c (cites in each file; 186 boomerang orbit
  with SolidCollision, 187 spits 188 every 6 ticks with the
  ApplyStatsFromSource mirror, 434's body only acts once extraUpdates
  drops to 1, 565's Kill falls through to the frame/velocity lines, 607's
  orbit needs AngleLerp/miscCounter/setSolar). Damage arms ported into
  apply_hit: 607 ai[0] = 1 / friendly = false (11517-11520), 434
  numUpdates = 0 (11353-11355); 607's Colliding velocity shift
  (12368-12371) into the hit-loop chain; 434's spawn ai seed (9225-9228)
  replaced the fail-closed stop. Added the 5 files to tick.mk; the Kill
  and owner-drop gates use the new supported-type fns.
- proj_style4_test contract updated: 708 open (the merge had pinned it
  closed).

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 656,
708, 186, 187, 964, 434, 565, 607 all PASS. make -j16 test PASS (462,
0 FAIL). tape-replay of hv-shoot-674 (400 ticks) and dd2-t2 (1200 ticks)
PASS. No existing recording spawns any of these types (grep over
runs/*/tape/tape.json, prior sessions). Load 89-173 all session, so no
sweep was run.

Next step: the lane's newproj.tsv list is fully cleared. Remaining port-only
work is the wider worklist.tsv stop list; run-sweep --changed under the
sweep lock when load drops below 40.
## 2026-10-11 06:45 (round 2, session 9)

Confirmed newproj.tsv fully clear (static check) and fixed the one stop the
re-probe found (1 commit: the type 27 dust arm, plus the merge commit):

- Merged glm-base (b365f53d; one conflict in proj_style4_test.c, both sides
  asserted 708 open - took glm-base's wording).
- Statically verified the NewProjectile gate: compiled a one-off scanner
  linking the port objects and called tr_projectile_new_supported_type for
  types 0..1200 (1018 admitted); all 392 types in newproj.tsv are admitted.
  The list is confirmed done without needing 392 replays.
- Re-probe sweep (probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks,
  sequential over the 392 types) is still running in the background:
  output /tmp/glm-npc-reprobe.tsv (nohup, pid 376447). 27/392 done; the
  only stop was type 27 (Water Bolt, aiStyle 8): on-screen Dust.NewDust
  fail-closed at tick 1 in ai_style_008.c.
- Fixed: ported the real Dust.NewDust body for type 27 (Projectile.cs
  18042-18064: five NewDust 172 at position + (4,4), width - 8, height - 8,
  alpha 100, scale 1.2f, then Next(5) sixth at 0.6f; the per-slot writes
  noGravity / velocity * 0.1 / += projVel * 0.1 / position -= (v/3)*i).
  A culled call returns the 6000 dummy before any fill RNG (Dust.cs
  146-165), so recordings' culled-path behavior is unchanged. Removed the
  old dummy-only helpers. Commit 7277a4c8.

Evidence: probe type 27 PASS after the fix (was UNIMPLEMENTED tick=1).
make -j16 test PASS (462, 0 FAIL). tape-replay of hv-shoot-674 (400 ticks)
and dd2-t2 (1200 ticks) PASS. No existing recording spawns type 27 (grep
over runs/*/tape/tape.json), so no fixture is affected; the type 27 work is
port-only, listed in DEVLOG as no oracle evidence. Load 116-121 all session
(glm-speed's sweep), so no run-sweep was started.

Next step: check /tmp/glm-npc-reprobe.tsv when the sweep finishes (392
types total); port whatever else it flags, grouped by aiStyle family. The
worklist's remaining projectile sites for this lane: Damage hit
Projectile.cs:10385 (combat_supported_proj; counts likely stale - the
static scanner should be extended to it), AI_001 38211 and aiStyle 79
16716 / AI_002 16721 example types are already in their supported lists.
Run run-sweep --changed under the sweep lock when load drops below 40.
## 2026-10-11 07:15 (round 2, session 10)

Ported the Damage-side vanillaCanDamage gate and closed the gap between the
NewProjectile and Damage-hit static gates (2 commits on glm/npc: 137374c8 +
the fail-closed amendment):

- vanillaCanDamage (Projectile.cs 10188-10195) was missing entirely: minions,
  pets and state-gated projectiles would have dealt contact damage in the port
  where vanilla returns early. Now ported as vanilla_cannot_damage() in
  combat.c, using tr_proj_sets_main_proj_pet and tr_proj_sets_main_proj_frames
  for the pet clause (loader helpers return null with no mods, so pets never
  re-enable).
- Extended the Damage-gate residue block to 398 types (no per-type arm in the
  C# Damage branch, or unreachable behind vanillaCanDamage). Method: extracted
  every case label (10494-11180) and inline projectile-type site
  (10310-10494, excluding the 10188 condition itself and npc.type false
  positives) and admitted the np=1 types not in that set, grouped by aiStyle
  via the port's own k_aiStyle table.
- Kept fail-closed (16): 10 11 31 281 313 315 319 414 463 482 524 537 919 923
  977 978 - each has an unported C# Damage arm (10/11/463: post-loop NPC
  transform / AttemptToConvertNPCToEvil loops, 11727-11766). These are the
  next port targets if the Damage-hit site ever matters.

Evidence: static scan (tr_projectile_new_supported_type vs
combat_supported_proj, types 0..1199) differs only on those 16. Probes
probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 0, 18, 72, 145,
178, 411, 601, 693, 831, 841, 882, 1018 all clean. make -j16 test 462 PASS,
0 FAIL. tape-replay hv-shoot-674 (400 ticks) and dd2-t2 (1200 ticks) PASS.
Load 99-108 all session, so no run-sweep was started.

Next step: the 392-type dynamic re-probe (/tmp/glm-npc-reprobe.sh, detached
under the sweep lock, output /tmp/glm-npc-reprobe.tsv) was found dead from
the last session with no output and is restarted; check it next round. Then
run-sweep --changed under the sweep lock when load drops below 40, and the
wider worklist.tsv stop list.
## 2026-10-11 07:20 (round 2, session 11)

Committed the pending Damage-gate work and fixed the re-probe's first
dynamic stop (2 commits on glm/npc: 81d2fc0a + 06b655e5):

- Committed session 10's uncommitted working tree: 12 of the 16
  fail-closed Damage-hit residue types admitted (31 281 313 315 319 414
  482 524 537 919 923 977 978 group) with 524's ai[0] += 50 arm ported
  (Projectile.cs 10918-10922). 10/11/463 stay fail-closed.
- Fixed type 163 (Flare, aiStyle 33): the alpha < 70 trail-dust arm was
  culled-only and stopped on-screen probes at tick 4. Ported the real
  Dust.NewDust arm (Projectile.cs 20113-20148) into ai_style_033.c;
  all six flare types 163/310/1008/1009/1010/1011 probe clean.
- 392-type re-probe (/tmp/glm-npc-reprobe.tsv) running, 233/392 done;
  only stops 163 and 310, both fixed. No existing recording spawns the
  flare types.

Evidence: probes probe=1 probe.projectile=TYPE on hv-shoot-674, 300
ticks: 163, 310, 1008, 1009, 1010, 1011 all PASS. make -j16 test 462
PASS, 0 FAIL. tape-replay hv-shoot-674 (400 ticks) and dd2-t2 (1200
ticks) PASS.

Next step: finish the re-probe (159 types left), port any new stops
grouped by aiStyle. Then run-sweep --changed under the sweep lock when
load < 40, and the wider worklist.tsv stop list.

## 2026-10-11 07:50 (round 2, session 12)

Finished the 392-type re-probe and cleared both new dynamic stops plus both
worklist stops (4 commits on glm/npc: 405d56e2, 54b40935, bc7b50ac, 5b16494e;
glm-base merge was a no-op, already up to date):

- 392-type dynamic re-probe (/tmp/glm-npc-reprobe.tsv) finished: 388/392
  clean. 163/310 rows are stale (fixed by 06b655e5 in session 11, verified
  clean since). The two real stops are 868/869 at Kill tick 31:
  TreeTops.RandomizeTreeStyleBasedOnWorldPosition (Projectile.cs 53423) and
  RandomizeBackgroundBasedOnPlayer (53426). Kept fail-closed and reported:
  TreeTops._variations and the setBG background counters are world state the
  checkpoint does not flatten, and the reroll while-loops read that state, so
  a faithful port needs a checkpoint schema extension first (996 moon was
  portable because moonType is in the checkpoint).
- Worklist sweep: extracted the 32 projectile types named in worklist.tsv
  that the 392-type list does not cover and probed them the same way
  (/tmp/glm-npc-worklist-probe.tsv). Two stops, both fixed:
  - 490 (aiStyle 89): new style file ai_style_089.c, the boss-summon-portal
    AI (Projectile.cs 24749-24857: alpha ramp/clamp, scale/rotation,
    localAI[1] sound flip, alpha==0 dust 228 ring, ai[0] >= 60 dust column,
    NPC.NewNPC 454/521 at ai[0] == 300 via AnyNPCs, ai[0] == 320 Kill, the
    flag39 Kill-or-AddLight tail) wired into the dispatch, NewProjectile gate
    and tick.mk; Kill gets the shared-switch alpha drain (39522-39528),
    flag3 = false (39828-39831) and the no-owner-drop exclusion (57066).
  - 977 (AI_152): ported the SuperStarSlash 977 arms (Projectile.cs
    16509-16591) into ai_style_152.c: shared alpha clamp, soundDelay = -1,
    ai[0]/(10*MaxUpdates) rotation, velocity *= 0.96, the Next(8) dust 172
    at Center with NextVector2Circular(1,1) + velocity * 0.5, and the
    rotation tail; Kill visual is type-729 only (54463), so 977 takes the
    no-visual path in ai_style_152_kill_visuals and the Kill chain.
- No existing recording spawns 490 or 977 (grep over runs/*/tape/
  tape.json, prior sessions). Port-only, no oracle evidence; listed in
  DEVLOG as such.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 490
PASS (was UNIMPLEMENTED tick=1 aiStyle 89) and 977 PASS (was UNIMPLEMENTED
tick=1 AI_152). make -j16 test PASS (462 tests, 0 FAIL). tape-replay
hv-shoot-674 (400 ticks) and dd2-t2 (1200 ticks) PASS. Load 61-92 all
session, so no run-sweep was started.

Next step: the remaining lane stops are the 868/869 Kill world-state arms
(need a checkpoint schema extension; flag to coordinator). Then run
run-sweep --changed under the sweep lock when load < 40, and re-probe the
wider worklist (FillWhipControlPoints 34373 and the Kill 50708 sites are
the largest remaining projectile rows).

## 2026-10-11 07:35 (round 2, session 13)

Cleared every remaining projectile row in worklist.tsv for this lane and
brought the Damage-hit gate to parity with NewProjectile (3 commits on
glm/npc: 2dacd8e6, 5dcf7590 + 871b46d2, fe7d2e43):

- glm-base merge (rule 11) came late this session and conflicted: both
  lanes had ported aiStyle 89 type 490. Adopted the coordinator's
  fa2e8f8c ai_style_089.c wholesale and unified the symbol to
  tr_projectile_style089_supported_type (projectile_new.c, Kill and
  kill-visual dispatch in projectile_update.c, projectile.h). 490
  re-probed clean after the swap.
- Stale worklist rows confirmed: FillWhipControlPoints (34373) is already
  ported in ai_style_165.c - whips 841/847/848/849/912/913 probe clean.
  Kill type=400 (50708): Molotov 400-402 have no Kill arm and are
  admitted at projectile_new.c:510 - 400/401/402 probe clean. The
  AI_001 38211, aiStyle 79 16716, AI_002 16721, aiStyle 14 277, Flail
  31278/31532, Spear 32885/32890 and AI_075 47515 example types (267 344
  357 407 408 447 582 584 21 93 520 583 589 277 247 757 130 730 439) all
  probe clean (AI runs every tick, so a fail-closed AI stop would show).
- Ported the last fail-closed Damage-hit arms into
  tr_npc_combat_projectile_damage_npcs: type 10 post-loop NPC scan
  (Projectile.cs 11727-11747: 534 -> Transform(441); 687 ->
  Transform(683) + PoofOfSmoke(Center - (20,20)) +
  unlockedSlimeYellowSpawn latch) and 11/463 AttemptToConvertNPCToEvil
  (11749-11766 + NPC.cs 75004-75026). Both admitted into
  combat_supported_proj; the Damage-hit gate (10385) now matches
  tr_projectile_new_supported_type on every type. Port-only, no oracle
  evidence (no recording reaches the 534/687/evil-conversion arms).

Evidence: probes probe=1 probe.projectile=TYPE on hv-shoot-674, 300
ticks: 10, 11, 463, 490, 400/401/402 and the 20 worklist types all
PASS. make -j16 test PASS (462 tests, 0 FAIL) before the merge, after
the merge, and after the 089 reconciliation. tape-replay hv-shoot-674
(400 ticks) and dd2-t2 (1200 ticks) PASS. Load 86-95 all session, so no
run-sweep was started.

Next step: the only remaining lane stops are the 868/869 Kill
world-state arms (checkpoint schema extension, already flagged to the
coordinator). run-sweep --changed under the sweep lock when load < 40.

## 2026-10-11 07:55 (round 2, session 14)

Verified the branch end state; no new code needed (0 commits this session):

- glm-base merge (rule 11) was a no-op, already up to date at fe7d2e43.
- make -j16 test PASS (462 tests, 0 FAIL).
- tape-replay hv-shoot-674 (400 ticks) PASS, dd2-t2 (1200 ticks) PASS.
- 868/869 confirmed still failing closed with the cited sites
  (TreeTops.RandomizeTreeStyleBasedOnWorldPosition Projectile.cs 53423 /
  RandomizeBackgroundBasedOnPlayer 53426), UNIMPLEMENTED at tick 31.
- Re-checked the worklist projectile rows: all are either ported (AI_001
  38211, aiStyle 79 16716, AI_002 16721, 16524, 18420, Flail 31278/31532,
  Spear 32885/32890, AI_075 47515 - example types probe clean since
  session 13) or stale counts (NewProjectile 9159: the static scanner
  admits 1018 types; Kill 50708; FillWhipControlPoints 34373). The one
  unported site left is the hostile-player Damage section
  (Projectile.cs 11778-11786, CooldownSlot switch + flag28 + CanParryAgainst
  + player.Hurt) - it fails closed on its own (combat.c notes it), the
  probe harness only spawns friendly projectiles, and it is outside the
  projectile-spawn-coverage task scope.

DONE (projectile spawn coverage): newproj.tsv fully clear (static scan +
392-type dynamic re-probe), worklist projectile rows all ported or verified
stale, NewProjectile and Damage-hit gates at parity on every type.

Blocked, not for this lane to unblock: (1) run-sweep --changed - load
57-91 all session and /tmp/glm-sweep.lock held by another lane; a detached
watcher (/tmp/glm-npc-sweep-watch.sh, pid 2452407, log
/tmp/glm-npc-sweep.log) now runs it automatically under the lock once
load < 40, 2h deadline. (2) 868/869 Kill world-state arms need the
checkpoint schema extension, flagged to the coordinator in session 12.
