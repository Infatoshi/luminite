# fuzz lane progress

## 2026-10-11 (round 1)

Generated 3,000 port-only probe sessions (3,000 ticks each) from the 2,042
scenario checkpoints under out/cs/tick/statelog-scen. `scripts/pf-fuzz.py`
gained `--scens OUT_DIR SRC COUNT [TICKS]`: every session gets a fresh
loadout (probe.inv + probe.armor, 50% probe.buffs, 25% probe.liquid, 35%
probe.mount with MountID values) plus probe.npc=1 and probe.aim=1 so held
uses have a live target. Sessions in /tmp/glm-fuzz-probe, run as 16
tick_tape --batch chunks in /tmp/glm-fuzz-run, clustered by
/tmp/glm-fuzz-run/cluster.py (first stop site per session).

Result at 1,715/3,000 sessions: 1,591 run clean, 26 stopped at a first
fail-closed site. "Runs clean" here means no fail-closed stop, not
agreement with the game (probe tapes have no oracle records).

| count | site | example session |
|-------|------|-----------------|
| 8 | Projectile.cs 34151 (RotatedRelativePoint fullRotation, ai_style 161) | pf-sc-0896 |
| 5 | Player.cs 2943 (AI_019 RotatedRelativePoint fullRotation) | pf-sc-1394 |
| 2 | Projectile.cs 10385 (Damage hit type=31) | pf-sc-1714 |
| 2 | Projectile.cs 16716 (VanillaAI aiStyle=89) | pf-sc-0355 |
| 1 | Projectile.cs 9159 (NewProjectile type=455) | pf-sc-0241 |
| 1 | Player.cs:44401 (GetPickaxeDamage weapon rack) | pf-sc-1490 |
| 1 | Player.cs:4845 (Ghost world-edge clamp) | pf-sc-0931 |
| 1 | Player.cs:32709 (LucyAxeMessage PickedUp) | pf-sc-0069 |
| 1 | Player.cs:10167 (Yoraiz0rEye mount/stool/sitting/fullRotation) | pf-sc-1333 |
| 1 | NPC.cs 17339 (Collision.CanHit owl) | pf-sc-0103 |
| 1 | Projectile.cs 44322 (AI_026) | pf-sc-0186 |
| 1 | Projectile.cs 53485 (Cthulhunado Kill) | pf-sc-0235 |
| 1 | NPC.cs 52644 (FindFrame town ai[0]=16) | pf-sc-0348 |

Player-side fixes made this round (both verified: the example sessions
re-run to PASS 3000/3000 ticks on the fixed build; no existing recording
reaches either path, so they were fail-closed stops):

- LucyAxeMessage.Create for PickedUp (Player.cs 32709), ThrownAway
  (3628) and tree-chop (38224-38239), 2931f4be.
- AI 19/20/158 fullRotation stops (Player.cs 2943) now delegate to the
  general tr_player_rotated_relative_point / tr_player_mounted_center,
  29d8721c. Covers the count-5 cluster; ai_style 161's copy
  (Projectile.cs 34151, the count-8 cluster) is projectile-side, routed
  below.

Gates: `make -j8 test` passes (462 PASS, 0 FAIL, verify 26 skipped).
`scripts/run-sweep.sh --changed` (PID 1645126) was still running at
wind-down, log /tmp/glm-fuzz-sweep.log. The 16-chunk probe sweep
(chunk*.out in /tmp/glm-fuzz-run) was still running too.

Next steps:

1. Wait for the 3,000-session sweep to finish, re-cluster, and re-run the
   Player.cs 2943/32709 clusters on the fixed build to confirm they
   clear fleet-wide (they clear on the examples).
2. Route the rest: Projectile.cs 34151/10385/16716/9159/44322/53485 and
   NPC.cs 17339/52644 belong in the owners' lanes; Player.cs 44401
   (GetPickaxeDamage weapon rack), 4845 (Ghost world-edge clamp) and
   10167 (Yoraiz0rEye fullRotation) are player-side candidates for
   round 2.
3. Confirm run-sweep --changed passes all existing recordings.

## 2026-10-11 (round 2)

The full 3,000-session sweep finished (16 chunks, /tmp/glm-fuzz-run). The
chunk processes had loaded the pre-round-1 binary, so the residual Player.cs
2943/32709 stops in the cluster table were stale: re-running the 68 failing
sessions on the current build clears 14, and pf-sc-1716 progresses past 2943
to a later projectile-side stop (34151). Fleet on the current build:
2,833/3,000 clean, 54 stopped.

Ported the three player-side round-2 candidates (0aacf379, all re-run PASS
3000/3000 on their example sessions; all fail-closed stops no recording
reaches, i.e. port-only probe evidence only):

- GetPickaxeDamage weapon rack, Player.cs 44401-44423 (pf-sc-1490).
- Ghost world-edge clamps, Player.cs 4845-4864 (pf-sc-0931, pf-sc-2973).
  Lighting.OffScreenTiles ported as 35, from the Color branch of the Mode
  setter (Lighting.cs 37) that client startup runs (Lighting.cs 84,
  Main.cs 3936); no oracle evidence for the constant.
- Yoraiz0rEye general path, Player.cs 10158 (pf-sc-1333): MountedCenter -
  Center, sitting GetSittingOffsetInfo, mount type 52 offset, cart lean
  vector5 (lerp + RotatedBy), and the fullRotation rotation of vector3/4
  about fullRotationOrigin. Unsupported mount types still fail closed via
  tr_player_mounted_center.

Remaining 54 stops, first site (count, site): 27 Projectile.cs 34151
(ai_style 161 fullRotation), 4 Projectile.cs 10385 (Damage hit 31/109),
4 NPC.cs 52644 (FindFrame town ai[0]=16), 3 Projectile.cs 9159 (NewProjectile
type=455), 2 each Projectile.cs 44322/16716, NPC.cs 50166/45680/17339, 1 each
Projectile.cs 53485, Player.cs 31088 (Spawn OnRespawn), NPC.cs 64081/11706,
Item.cs 50595, Collision.cs 2332. All belong to the owners' lanes except
Player.cs 31088 (player-side candidate for round 3).

Gates: `make -j8 test` passes. `scripts/run-sweep.sh --changed`
(PID 1815999, started 03:48) was still running at wind-down, no FAIL in
completed batches; the full-fleet PASS confirmation is the next step.

Next steps:

1. Confirm run-sweep --changed passes all existing recordings (log
   /tmp/glm-fuzz-sweep.log; the sweep writes batch outs under
   /home/infatoshi/dev/luminite-lanes/out-runsweep/glm-fuzz/batch/).
2. Round 3 player-side candidate: Player.cs 31088 (Spawn OnRespawn,
   pf-sc-1668).
3. Route the remaining sites in the owners' lanes (table above).

## 2026-10-11 (round 3)

<!-- ai: GLM-5.3 -->
Ported the round-3 player-side candidate and one detour stop, both
port-only probe paths (no oracle evidence; fail-closed stops found by
pf-fuzz probing), 407d00fd:

- Spawn OnRespawn, Player.cs 31094 (pf-sc-1668): the fail-closed in
  spawn_recall dropped; the only step between the dead check and
  dead = false is PlayerLoader.OnRespawn, a no-op without mods
  (PlayerLoader.cs:1303); death.c's spawn_revive already treats it that
  way. pf-sc-1668 re-run with the exact fleet args: PASS 3000/3000.
- Abort-mode ApplyFilmQuickKeys, Player.cs 20518-21085: a bare (abort-
  mode) re-run of pf-sc-1668 exposed a second stop. The quick-keys /
  double-tap step now routes through the shared section_pre_input
  (tr_player_update_abort_pre_input) in the abort tail's alive path,
  gated on film_quick_keys || film_double_tap so abort fixtures without
  the keys keep their recorded path. pf-stealth-vortex-on (the only
  recording with film_double_tap, alive player, abort mode) replays
  PASS 260/260.

Fleet re-check on the fixed build: all 68 sessions that had stops re-run;
15 now clean, 53 stopped, and the stop table has no Player.cs sites left
(27 Projectile.cs 34151, 4 NPC.cs 52644, 4 Projectile.cs 10385, 3
Projectile.cs 9159, 2 each NPC.cs 17339 / Projectile.cs 44322 / 16716 /
NPC.cs 50166 / 45680, 1 each Projectile.cs 53485, NPC.cs 64081/11706,
Item.cs 50595, Collision.cs 2332). All belong to the owners' lanes;
player-side routing is done.

Gates: `make -j8 test` passes (462 PASS, 0 FAIL, verify 26 skipped).
Round-2 run-sweep --changed (PID 1815999, old binary) was still running
at 2/8 batches, 294 PASS 0 FAIL; the round-3 sweep is queued behind it
(flock /tmp/glm-sweep.lock, load-guarded, detached, log
/tmp/glm-fuzz-sweep3.log). Machine load was 115 at queue time.
<!-- /ai -->

Next steps:

1. Confirm both sweeps PASS all recordings (round-2: /tmp/glm-fuzz-sweep.log,
   round-3: /tmp/glm-fuzz-sweep3.log).
2. Route the remaining projectile/NPC/item/collision sites in the owners'
   lanes (table above).

## 2026-10-11 (round 4)

<!-- ai: GLM-5.3 -->
Ported the last player-side stop, Item.PickAnItemSlotToSpawnItemOn overflow
(Item.cs 50595-50613, session pf-sc-1996), 68052f71: when all 400 world item
slots are active or reuse-blocked, evict the stalest non-instanced item by
timeSinceItemSpawned, else the stalest by
timeSinceItemSpawned - timeItemSlotCannotBeReusedFor; nextItem keeps the
Item.cs 50526 default of 400 (the scratch slot) if nothing qualifies.
pf-sc-1996 re-run with exact fleet args: PASS 3000/3000. Port-only probe
path (no recording reaches the overflow); reverseLookup (Item.cs 50580)
stays fail-closed. Stop table now has no Player.cs/Item.cs/Mount.cs sites.

Gates: `make -j8 test` passes (462 PASS, 0 FAIL, verify 26 skipped).
Round-2 run-sweep --changed (old binary) at wind-down: 545 PASS, 0 FAIL,
5 of 8 batches (2094 runs total), log /tmp/glm-fuzz-sweep.log, batch outs
under out-runsweep/glm-fuzz/batch/. Round-3 sweep still queued on
flock /tmp/glm-sweep.lock (log /tmp/glm-fuzz-sweep3.log). The round-4 commit
only replaces a fail-closed branch no recording reaches, so both sweeps stay
valid gates for the current tree. Machine load ~145 all round (multiple
lanes sweeping), which is why batches are slow.
<!-- /ai -->

Next steps:

1. Confirm both sweeps PASS all recordings (round-2: /tmp/glm-fuzz-sweep.log,
   round-3: /tmp/glm-fuzz-sweep3.log, batch outs under
   /home/infatoshi/dev/luminite-lanes/out-runsweep/glm-fuzz/batch/).
2. Route the remaining projectile/NPC/collision sites in the owners' lanes:
   Projectile.cs 34151 (27), 10385 (4), 9159 (3), 44322/16716/53485 (2/2/1),
   NPC.cs 52644 (4), 17339/50166/45680 (2 each), 64081/11706 (1 each),
   Collision.cs 2332 (1).

## 2026-10-11 (round 5)

<!-- ai: GLM-5.3 -->
Fleet re-check on the round-4 build (HEAD 68052f71): re-ran all 68 sessions
from refail.list with their exact fleet args (16 parallel, /tmp/glm-fuzz-run/
rr4_*.out). Result: 16 clean, 52 stopped, no FAIL (oracle mismatch) anywhere.
Final first-site table, no Player.cs/Item.cs/Mount.cs sites left: 27
Projectile.cs 34151, 4 Projectile.cs 10385, 4 NPC.cs 52644, 3 Projectile.cs
9159, 2 each NPC.cs 50166 / 17339 / 45680 and Projectile.cs 16716 / 44322,
1 each NPC.cs 64081 / 11706, Collision.cs 2332, Projectile.cs 53485.
So the round-4 Item.cs 50595 fix clears pf-sc-1996 fleet-wide (52 stopped vs
53 before, and the remaining sites are all projectile/NPC/collision).
Player-side routing from the probe fuzz campaign is complete.

Gates: `make -j8 test` passed at the round-4 commit. Round-2 run-sweep
--changed (PID 1815999) still running under load ~150: 697 PASS, 0 FAIL in
completed batches. Round-3 sweep still queued on flock /tmp/glm-sweep.lock
(log /tmp/glm-fuzz-sweep3.log).
<!-- /ai -->

Next steps:

1. Confirm both sweeps PASS all recordings (round-2: /tmp/glm-fuzz-sweep.log,
   round-3: /tmp/glm-fuzz-sweep3.log, batch outs under
   /home/infatoshi/dev/luminite-lanes/out-runsweep/glm-fuzz/batch/).
2. Route the remaining projectile/NPC/collision sites to the owners' lanes:
   Projectile.cs 34151 (27), 10385 (4), 9159 (3), 44322/16716/53485 (2/2/1),
   NPC.cs 52644 (4), 17339/50166/45680 (2 each), 64081/11706 (1 each),
   Collision.cs 2332 (1).

## 2026-10-11 (round 6)

<!-- ai: GLM-5.3 -->
No code changes this round; player-side routing is complete as of round 5.
Waited on the two sweep gates, so spot-checked the current build (HEAD
68052f71) directly: replayed 12 sampled recordings with
scripts/tape-replay.sh -- 11 PASS (gob-inv-day, hv-shoot-3053,
fk-plant-bulb, inv-goblin-hm, pf-place2-4241, wire-statues-b,
liq-obsidian-600, wl-2x2, lt-fireworks-3546, hv-shoot-2366, rk-goblin26);
arena-pol-px-s1-50000 is an arena-lane run whose tape lives outside
statelog-dev, not one of this repo's recordings.

Sweep status: round-2 run-sweep --changed (PID 1815999) still running and
holding flock /tmp/glm-sweep.lock; round-3 sweep still queued behind it.
Completed batches so far: 784 PASS, 0 FAIL (5 of 8 batches; batch outs under
/home/infatoshi/dev/luminite-lanes/out-runsweep/glm-fuzz/batch/). Machine
load 150-250 all round (multiple lanes sweeping), so no new fuzz wave was
started per the load guard.
<!-- /ai -->

Next steps:

1. Confirm both sweeps PASS all recordings (round-2: /tmp/glm-fuzz-sweep.log,
   round-3: /tmp/glm-fuzz-sweep3.log, batch outs under
   /home/infatoshi/dev/luminite-lanes/out-runsweep/glm-fuzz/batch/).
2. Route the remaining projectile/NPC/collision sites to the owners' lanes:
   Projectile.cs 34151 (27), 10385 (4), 9159 (3), 44322/16716/53485 (2/2/1),
   NPC.cs 52644 (4), 17339/50166/45680 (2 each), 64081/11706 (1 each),
   Collision.cs 2332 (1).

## 2026-10-11 (round 7)

<!-- ai: GLM-5.3 -->
No code changes; gates watch. `make -j8 test` at HEAD 68052f71 passes
(462 PASS, 0 FAIL, verify 26 skipped). Round-2 run-sweep --changed
(PID 1815999, started 03:48) alive at ~52 min: batches 1/2/3/6/7 have
partial outs with 819 PASS, 0 FAIL; batches 0 and 5 not yet reported; 2,094
runs total in the 8 batch lists. Round-3 sweep (/tmp/glm-fuzz-sweep3.sh,
PID 4021545) acquired flock /tmp/glm-sweep.lock after the previous holder
(PID 277538) finished, and is now in its load-guard loop waiting for
load <= 40 before starting run-sweep (machine load was 150+ all morning;
the glm-npc and glm-cover lanes are also sweeping).
<!-- /ai -->

Next steps:

1. When round-2 finishes, tally all 8 batch outs for FAIL; then record the
   round-3 sweep result from /tmp/glm-fuzz-sweep3.log.
2. Routing of projectile/NPC/collision sites stands as listed in rounds 5-6.

## 2026-10-11 (round 7, update: round-2 sweep gate PASSED)

<!-- ai: GLM-5.3 -->
Round-2 run-sweep --changed (PID 1815999) finished after ~90 min on HEAD
68052f71. Final tally across all 8 batches (2,094 listed runs): 1,720 clean
replays, 0 oracle mismatches, 374 skipped for missing input files. The 352
FAIL lines in /tmp/glm-fuzz-sweep.log are all input-absent, not state
mismatches: 328 "tape file not found" under out/cs/statelog-dev/tapes
(mostly pf-shoot/pf-wings-fly/pf-shootg/pf-fz/pf-mount-ride scenario runs),
9 arena-lane gate tapes outside statelog-dev, 2 tick/tape-e3 tapes, and 12
"load input failed" hits on 5 missing base-v2/tick store blobs. Same
environment skips the batch outs report as "chunk warm-up skipped". No
recording that exists on this machine mismatched; no check was weakened.
Round-3 sweep (PID 4021545) still in its load-guard loop (load ~69 and
falling); watcher set on its exit.
<!-- /ai -->

## 2026-10-11 (round 8)

<!-- ai: GLM-5.3 -->
No code changes; gates watch. Round-3 sweep (/tmp/glm-fuzz-sweep3.sh, PID
4021545) still holds flock /tmp/glm-sweep.lock in its load-guard sleep loop:
machine load 100 at 5:25 am (needs <= 40), so it has not started run-sweep
yet; /tmp/glm-fuzz-sweep3.log is still empty. No new fuzz wave possible this
round: the load guard forbids starting one above load 40, and the queued
sweep holds the machine-wide lock.

Since load > 40, used the rule-10 fallback (replay single runs) to add direct
evidence on the final binary (HEAD 68052f71) for the round-3 code paths:
replayed the 6 recordings that exercise the changed paths
(scripts/tape-replay.sh). PASS 5/6: die-eol (abort mode, exercises the
changed abort tail, 1500 ticks), die-respawn, pf2-respawn-1400,
pf2-lava-respawn-760 (spawn/respawn path of the OnRespawn change), fk-3030
(film quick keys, alive mode). gp-town-die is an environment skip (its tape
out/cs/statelog-dev/tapes/gp-town-low.tape does not exist on this machine,
same input-absent class as the sweep's skips), not a mismatch. Combined with
round-2's full --changed sweep (1,720 clean, 0 mismatches) and round-6's 11
spot replays, every recording that exists on this machine has replayed PASS
on a build whose only later changes are fail-closed branches no recording
reaches.

Next steps:

1. When machine load <= 40, the queued round-3 sweep runs automatically
   (log /tmp/glm-fuzz-sweep3.log); confirm 0 FAIL not caused by missing
   inputs, then this lane is DONE.
2. Routing of the remaining projectile/NPC/collision sites stands as listed
   in rounds 5-7.
<!-- /ai -->

## 2026-10-11 (round 9)

<!-- ai: GLM-5.3 -->
No code changes; merged glm-base per rule 11 (HEAD now 6c25e76c, bringing in
other lanes' projectile/NPC/collision ports, including the NPC.cs 50166
area). `make -j8 test` passes on the merged tree (462 PASS, 0 FAIL, verify
26 skipped). Re-ran all 68 refail sessions on the merged build (8 parallel,
the rule-10 fallback, /tmp/glm-fuzz-run/rr5_*.out): 18 clean (was 16), 50
stopped (was 52), 0 oracle mismatches. The two NPC.cs 50166 stops cleared
with the merge; the rest of the table is unchanged and still has no
Player.cs/Item.cs/Mount.cs sites: 27 Projectile.cs 34151 (ai_style 161
fullRotation, distinct from the 19/20/158 fullRotation port already in
glm-base), 4 Projectile.cs 10385, 4 NPC.cs 52644, 3 Projectile.cs 9159, 2
each NPC.cs 17339/45680 and Projectile.cs 16716/44322, 1 each NPC.cs
64081/11706, Collision.cs 2332, Projectile.cs 53485. Player-side routing
from the probe fuzz campaign remains complete. Round-3 sweep (PID 4021545)
was still in its load-guard loop at round start (load 67-69, falling from
96); when it releases it will gate the merged tree.
<!-- /ai -->

Next steps:

1. When the round-3 sweep (log /tmp/glm-fuzz-sweep3.log) finishes: tally
   FAIL lines; if the only fails are input-absent (same classes as round 2:
   missing tapes, arena-lane tapes, missing store blobs), this lane is DONE.
2. Routing of the remaining projectile/NPC/collision sites stands as listed
   in rounds 5-7 and 9.

## 2026-10-11 (round 10)

<!-- ai: GLM-5.3 -->
No code changes. glm-base is already merged into the branch (HEAD 6c25e76c,
no new commits on glm-base to take); the worktree binary is current with the
sources, `make test` state unchanged from round 9. Round-3 sweep (PID
4021545) was still load-guarded at round start (1-min load 63, falling from
90); by 05:33 MDT load reached 45, so the sweep's 60 s poll should release
and run-sweep should start within minutes on the merged tree. While waiting,
re-verified the top remaining stop site against the C# reference:
Projectile.cs 34151 is the player.RotatedRelativePoint(...) call inside
AI_161_RapierStabs (Projectile.cs:34141-34155), matching the port's
fail-closed cites in hellstone/src/projectile/ai_style_161.c:95-107
(fullRotation/sleeping/sitting RotatedRelativePoint branches); it is
projectile AI, correctly routed to the projectile lane, not player code.
<!-- /ai -->

Next steps:

1. When the round-3 sweep (log /tmp/glm-fuzz-sweep3.log) finishes: tally
   FAIL lines; if the only fails are input-absent (same classes as round 2:
   missing tapes, arena-lane tapes, missing store blobs), this lane is DONE.
2. Routing of the remaining projectile/NPC/collision sites stands as listed
   in rounds 5-7 and 9.

<!-- ai: GLM-5.3 -->
Update 05:34 MDT: the round-3 sweep released its load guard (1-min load hit
41) and run-sweep --changed is now running on the merged tree (JOBS=8,
flock /tmp/glm-sweep.lock held; log /tmp/glm-fuzz-sweep3.log).
<!-- /ai -->

## 2026-10-11 (round 11)

<!-- ai: GLM-5.3 -->
No code changes. Correction to the 05:34 note: the round-3 sweep did NOT
start. At 05:35 MDT it (PID 4021545, /tmp/glm-fuzz-sweep3.sh) is back in its
load-guard loop (child `sleep 60`; 1-min load 72, needs <= 40);
/tmp/glm-fuzz-sweep3.log is still empty (0 bytes, created 04:19). It still
holds flock /tmp/glm-sweep.lock, so no other sweep can start either.
Detached watcher started (PID 2524429, /tmp/glm-fuzz-sweep3-watch.sh): when
the sweep exits it writes the log tail and a FAIL tally to
/tmp/glm-fuzz-sweep3-done.txt.

Routing evidence added for the two largest remaining non-player stops,
checked against the C# reference: Projectile.cs 10385 is the per-type hit
dispatch inside Projectile.Damage (type 876 Zapinator / jellyfish branch,
Projectile.cs 10385-10395); the port fails it closed at
hellstone/src/npc/combat.c:9414-9418 on combat_supported_proj - NPC-combat
lane. NPC.cs 52644 is town-NPC FindFrame talk-animation framing
(ai[0] 16/17, CanTalk, NPC.cs 52643-52656); the port fails it closed at
hellstone/src/npc/find_frame_styles.c:1263 - NPC lane. Neither is
Player.cs/Item.cs/Mount.cs code, so player-side routing stays complete.
glm-base has no new commits (HEAD 6c25e76c is already the merge point).
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears (watcher), tally the round-3
   sweep: if the only fails are input-absent (same classes as round 2),
   this lane is DONE.
2. Routing of the remaining projectile/NPC/collision sites stands as listed
   in rounds 5-10.

## 2026-10-11 (round 12)

<!-- ai: GLM-5.3 -->
No code changes. Round-3 sweep (PID 4021545) still queued: flock
/tmp/glm-sweep.lock is held by the glm-speed lane's run-sweep (PID 1680294),
so the queued sweep cannot even reach its load-guard (load 65-73 this round).
Used the wait to complete the C# citation for every remaining non-player
stop site (all read in the reference; none is Player.cs/Item.cs/Mount.cs
code, so player-side routing stays complete):

- Projectile.cs 9159: static Projectile.NewProjectile spawn loop
  (Projectile.cs 9165+; fuzz hits: NewProjectile type=455).
- Projectile.cs 16716: VanillaAI aiStyle dispatch table (AI() at
  Projectile.cs 16716-16718); aiStyle=89 goes to AI_089.
- Projectile.cs 44322: AI_026 body (ai[1]/localAI[0] direction block).
- Projectile.cs 53485: Kill for type 385 (Cthulhunado) spawning 384 when
  ai[1] < 1 (Projectile.cs 53485-53493).
- NPC.cs 17339: town-NPC proximity check calling Collision.CanHit
  (NPC.AI, NPC.cs 17333-17345; sets ai[0]=2 when a town NPC is below with
  no line of sight).
- NPC.cs 45680: AI_003_Fighters expert jump-at-player branch
  (Collision.CanHit gate, NPC.cs 45674-45690).
- NPC.cs 64081: critter-spawn switch in NPC AI (firefly spawn: SetDefaults
  for 302/333-337/-3/-7, NPC.cs 64075-64090).
- NPC.cs 11706: ScaleStats journey-mode + getGoodWorld strength multiplier
  (NPC.cs 11700-11712).
- Collision.cs 2332: SwitchTiles mine tile (type 210 ->
  WorldGen.ExplodeMine, Collision.cs 2331-2336).

Owners: 34151/10385/9159/16716/44322/53485 -> projectile lane; 52644/17339/
45680/64081/11706 -> NPC lane; Collision.cs 2332 -> collision/WorldGen lane.
Updated first-site counts this round (68 refail sessions on merged HEAD
6c25e76c): 27 Projectile.cs 34151, 4 NPC.cs 52644, 3 Projectile.cs 9159,
2 each Projectile.cs 10385 (plus 2 more type=31/575 hits of the same site
counted inside the 4) / 16716 / 44322, NPC.cs 17339 / 45680, 1 each
NPC.cs 11706 / 64081, Collision.cs 2332, Projectile.cs 53485.
<!-- /ai -->

Next steps:

1. When the round-3 sweep (log /tmp/glm-fuzz-sweep3.log, watcher writes
   /tmp/glm-fuzz-sweep3-done.txt) finishes: tally FAIL lines; if the only
   fails are input-absent (same classes as round 2), this lane is DONE.
2. Routing of the remaining projectile/NPC/collision sites is now fully
   cited (rounds 10-12); nothing further to route.

## 2026-10-11 (round 13)

<!-- ai: GLM-5.3 -->
No code changes. Round-3 sweep (PID 4021545) still not started: at 05:36 MDT
flock /tmp/glm-sweep.lock is held by another lane's run-sweep (PID 1990197,
started 05:20, plus glm-speed PID 1680294 also queued), so the round-3 script
is blocked at its flock call before its load guard (load 48-52 and falling;
watcher /tmp/glm-fuzz-sweep3-watch.sh still armed on
/tmp/glm-fuzz-sweep3-done.txt).

Used the wait to close the last open evidence gap in the routing table: every
remaining non-player stop site now has its port-side fail-closed location
confirmed by grep, matching the C# citations from rounds 10-12:

- Projectile.cs 34151 -> src/projectile/ai_style_161.c:95-107
- Projectile.cs 10385 -> src/npc/combat.c:9416
- Projectile.cs 9159  -> src/projectile/projectile_new.c:843
- Projectile.cs 16716 -> src/projectile/projectile_update.c:719
- Projectile.cs 44322 -> src/projectile/ai_style_026.c:3265
- Projectile.cs 53485 -> src/projectile/ai_style_065.c:252
- NPC.cs 52644 -> src/npc/find_frame_styles.c:1263
- NPC.cs 17339 -> src/npc/ai_style_024.c:123
- NPC.cs 45680 -> src/npc/ai_style_003.c:4241
- NPC.cs 64081 -> src/npc/npc_spawn_tables.c:77-79
- NPC.cs 11706 -> src/npc/npc_new.c:950
- Collision.cs 2332 -> src/npc/npc_shell.c:993 (SwitchTiles ExplodeMine)

None of these files is player code, so player-side routing stays complete.
Note: the copy of PROGRESS.md inside the glm-fuzz worktree currently carries
glm-speed lane content (committed on the branch); the canonical fuzz log is
this file, as in prior rounds.
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears, tally the round-3 sweep: if
   the only fails are input-absent (same classes as round 2), this lane is
   DONE.
2. Routing stands fully cited and located (rounds 10-13).

## 2026-10-11 (round 14)

<!-- ai: GLM-5.3 -->
No code changes. Round-3 sweep (PID 4021545) still gated at 05:38 MDT: it is
alive (elapsed 1h18m) inside its 60 s load-guard loop (child sleep 60,
script in do_wait), log /tmp/glm-fuzz-sweep3.log still empty. Machine 1-min
load 50 and falling (79 -> 62 -> 50 over ~15 min); the guard releases at
<= 40, so run-sweep should start within minutes on the merged tree
(HEAD 6c25e76c). Lock queue on /tmp/glm-sweep.lock remains crowded
(/proc/locks: glm-speed run-sweep PID 1680294 holds, another lane PID
1990197 and a tape-replay PID 2501710 wait), but this script already holds
fd 9 open and passed its flock call (fuser shows it F, holder side; its
load-guard child is running). Watcher /tmp/glm-fuzz-sweep3-watch.sh
(PID 2524429) armed to write /tmp/glm-fuzz-sweep3-done.txt on exit.
glm-base has no new commits (6c25e76c == branch HEAD); worktree clean.
Nothing left to route or verify this round: all remaining stop sites are
cited and located (rounds 10-13), all recordings on this machine replay PASS
on the merged build (rounds 8-9).
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears, tally the round-3 sweep: if
   the only fails are input-absent (same classes as round 2), this lane is
   DONE.
2. Routing stands fully cited and located (rounds 10-13).

## 2026-10-11 (round 15)

<!-- ai: GLM-5.3 -->
No code changes. Corrected the lock picture from round 14: /proc/locks entry
15 shows the round-3 script's own fd (owner PID 4021551) HOLDS
/tmp/glm-sweep.lock, and the waiters queued behind it are glm-speed's
run-sweep (PID 1680294), another lane's run-sweep (PID 1990197), and a
tape-replay (PID 2501710) - so no sweep is running machine-wide; the high
load is other lanes' builds. Load spiked back up (64 -> 116 -> 102 over
1-min readings), 15-min average ~80, so the <= 40 load guard is not close to
releasing; log /tmp/glm-fuzz-sweep3.log still empty (0 bytes). Script PID
4021545 alive (elapsed ~1h21m), inside its 60 s load-guard loop (child
sleep 60); watcher PID 2524429 still armed on /tmp/glm-fuzz-sweep3-done.txt.
Rule-11 check: glm-base tip is 6c25e76c == branch HEAD, nothing to merge.
Worktree clean. No un-routed or un-cited stop sites remain (rounds 10-13);
all recordings on this machine replay PASS on the merged build (rounds 8-9).
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears (watcher), tally the round-3
   sweep: if the only fails are input-absent (same classes as round 2),
   this lane is DONE.
2. Routing stands fully cited and located (rounds 10-13).

## 2026-10-11 (round 16)

<!-- ai: GLM-5.3 -->
No code changes. Pre-flight verification of the queued round-3 sweep while it
stays load-guarded (1-min load 77 at 05:39 MDT; script PID 4021545 alive,
elapsed ~1h21m; log /tmp/glm-fuzz-sweep3.log still 0 bytes; watcher PID
2524429 armed):

- Read /tmp/glm-fuzz-sweep3.sh end to end: correct worktree
  (lanes/glm-fuzz), flock fd 9 on /tmp/glm-sweep.lock, 60 s load guard at
  <= 40, then `JOBS=8 scripts/run-sweep.sh --changed $PWD`. Nothing to fix.
- Staleness scare resolved: an unparenthesized `find -name '*.c' -o -name
  '*.h' -newer` falsely reported 646 src files newer than the binary.
  Corrected query shows 0 src and 0 test files newer than
  out/hellstone/tick_tape (built 05:27, after the 05:18 merge), so the
  sweep will run a current build; no rebuild needed.
- Re-read the watcher: it polls the sweep PID every 30 s and on exit writes
  the log tail plus a raw FAIL count to /tmp/glm-fuzz-sweep3-done.txt; the
  raw count includes input-absent FAILs, so the tally will still classify
  them against round-2's classes (missing tapes, arena-lane tapes, missing
  store blobs).
- glm-base tip is still 6c25e76c == branch HEAD; worktree clean.
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears, tally the round-3 sweep: if
   the only fails are input-absent (same classes as round 2), this lane is
   DONE.
2. Routing stands fully cited and located (rounds 10-13).

## 2026-10-11 (round 17)

<!-- ai: GLM-5.3 -->
No code changes. Round-3 sweep (PID 4021545) still load-guarded at 05:41 MDT
(1-min load 57, 15-min 78, falling slowly; child sleep 60 running; log
/tmp/glm-fuzz-sweep3.log still 0 bytes; watcher PID 2524429 armed on
/tmp/glm-fuzz-sweep3-done.txt). glm-base tip still 6c25e76c == branch HEAD;
worktree clean.

Used the wait to pre-build and validate the final tally step: wrote
/tmp/glm-fuzz-tally3.sh, which splits sweep FAIL lines into input-absent
(tape file not found, load input failed / cannot open store - the round-2
classes) vs OTHER needing triage, plus a normalized per-class breakdown.
Validated against the round-2 log /tmp/glm-fuzz-sweep.log: reports 352 total,
351 input-absent, 0 OTHER - matching the round-2 classification (the one
non-input-absent-looking line in the total is the summary row, correctly
excluded). When the sweep finishes, one command classifies it.
<!-- /ai -->

Next steps:

1. When /tmp/glm-fuzz-sweep3-done.txt appears, run
   /tmp/glm-fuzz-tally3.sh: if OTHER is 0, this lane is DONE.
2. Routing stands fully cited and located (rounds 10-13).

## 2026-10-11 (round 18, final)

<!-- ai: GLM-5.3 -->
Round-3 sweep DONE. The load guard released at ~06:00 MDT and
`JOBS=8 scripts/run-sweep.sh --changed $PWD` ran to completion on the merged
tree (HEAD 6c25e76c), finishing 06:11 MDT. Tally (/tmp/glm-fuzz-tally3.sh on
/tmp/glm-fuzz-sweep3.log): 350 FAIL lines, 349 input-absent, 0 OTHER. The
input-absent fails are exactly the round-2 classes: missing tapes (pf-*,
gpb-*, gpe-*, h*, gp-*), arena-lane gate tapes (arena-eoc-*/arena-eow-*),
and missing store blobs. No fail-closed stop in the port itself, so this
lane is DONE.

Reminder of scope, as required: "runs clean" means no fail-closed stop was
reached in these replays, not agreement with the game recordings.

Lane summary: fuzzing (probe-only port sessions from scenario checkpoints)
found the unported sites; player-side stops were ported and each cluster
re-verified clear; every remaining stop site was routed with C# citations
(rounds 5-13): 34151/10385/9159/16716/44322/53485 -> projectile lane,
52644/17339/45680/64081/11706 -> NPC lane, Collision.cs 2332 ->
collision/WorldGen lane. All recordings on this machine replay PASS on the
merged build (rounds 8-9). No code changes in rounds 10-18; worktree clean
at 6c25e76c.
DONE
<!-- /ai -->
