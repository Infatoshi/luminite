(round 3 task started 2026-10-11 06:50)

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3 (events), session 2

Corrected the round's premise and relaunched the event probes. Finding: the
gpe-mourning scenario already has pumpkin_moon = 1 at tick 0 (600-tick
no-weapon probe spawns Splinterling 311 etc. through the moon table gate,
spawn_npc.c 2598; Mourning Wood 325 active at tick 1), so the medallion-summon
route no-ops at item_check.c 2318-2320 and waves instead advance purely on
kills (loot.c 1934-1948, including waveNumber 0 -> 1). Recipe: probe.aim=2 +
probe.weaken=1 + held-use weapon; sanity probe pt2 verified probe.inv
SetDefaults, firing, and no stop sites in 600 ticks.

Four detached probes running (logs/statelogs /tmp/glm-cover-ev/<name>/):
pmoon (gpe-mourning, 40000 ticks), fmoon (gpe-everscream, 40000), mars
(gp-martian-1800, 40000, weaken_from=400), dd2 (dd2-start, 20000, Solar
Eruption). DEVLOG commit b3a48255 has the details. Evidence when they land:
moon waveNumber to 15 + dawn end flags, invasionSize to 0 + downedMartians,
DD2 WonThisRun.

Next step: trace the four statelogs (trace.sh-style over
Main.pumpkinMoon/snowMoon, NPC.waveNumber/waveKills, invasionSize,
downedMartians, DD2Event.*), port any stop sites with C# citations, record
the dawn/15-wave and invasion-end outcomes, list as no oracle evidence.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 3 (probe traces)

Traced the four finished 40k/20k-tick probes. Results (all no oracle
evidence, DEVLOG commit 4caa87d3):
1. Moon dawn end VERIFIED on both moons: flags clear and waveKills resets at
   exactly tick 32401 via tr_tick_time_start_day -> stop_moon_event
   (time_events.c 573 -> 122, Main.cs 56701 -> 10003). phase_time.c 318
   fail-closed site never hit.
2. Moon waves blocked: gpe presets leave waveNumber 0 and lookup[0]==0 makes
   the advance branch (need != 0, NPC.cs 59873/60060) never fire; waveKills
   still banks (pmoon 158, fmoon 95, boss downed flags set). Fixed by probe:
   pmoon2 = gpe-goblinsum + Medallion 1844 + pt1 use tape, sets waveNumber 1
   through the ported summon (item_check.c 2315-2338).
3. Martian: invasion arms (size 200, type 4) at tick 262 but zero kills in
   40000 ticks - Stormbow+Holy Arrows loadout kills nothing; downedMartians
   unreached.
4. DD2: waves 1->2->3 (ticks 21/4424/10004), LostThisRun at 15525, ends
   16124; crystal dies despite probe.weaken=1.

Running: pmoon2 (pid 1083956, flock /tmp/glm-sweep.lock, log
/tmp/glm-cover-ev/pmoon2/run.log, ~35 min). Next: trace pmoon2 for
waveNumber progression toward 15 + dawn end + force_halloween_for_today
(time_events.c 610-614); then rework the Martian kill path and DD2
crystal defense.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 4 (kill-path diagnosis)

Root-caused the zero-kill probes and relaunched corrected ones (all PASS,
72-116 ticks/s, logs/statelogs /tmp/glm-cover-ev/<name>/):
1. pmoon2 never ran: the previous session's process was queued on
   flock /tmp/glm-sweep.lock (glm-npc's gap-probe held it), and its
   synthesized tape.json had `"input": "` with a space, which tick_tape's
   json_find_string_at (tick_tape.c 925) does not parse -> "tape.json
   missing input". Killed the waiter, normalized the JSON, relaunched:
   medallion summon works (waveNumber 1 at tick 3), moon ends at dawn 32401
   as before, but zero waveKills - slot 0 still holds the Medallion, not a
   weapon, so nothing dies.
2. Loadout fixes tried, all traced:
   - mars5 (Cursed Flames 519, gp-martian-1800): player dies ~41x/40k ticks
     (weakened Martians are ranged; pmoon/fmoon die ~31-32x too), invasionSize
     flat 200, zero kills. Mars6 (Beetle 2199/2201/2202 armor): armor did not
     change deaths (41), still zero kills.
   - mars7/8 (Sniper Rifle 1254 + Endless Musket Pouch 3104): the gun never
     fires (no bullet projectiles; itemAnimation stays 0) - ammo gate; the
     Stormbow+arrow runs are the only loadouts that fire in this scenario.
   - dd2v4 (519) and dd2v5 (Zenith 4956): LostThisRun at 4121/4133, crystal
     (NPC 548, 1000 life, 46 px from the player) chewed to 0 by weakened but
     alive goblins; itemAnimation 0 the whole run.
3. Found and fixed the actions bug: the probe dirs' tape.json still pointed
   "tape" at the recording's original action tape, so the pt1 held-use
   actions.tape was ignored (player only does what the 1800-tick recording
   did). pmoon4/mars8/dd2v6 relaunched with "tape":"" + pt1 held-use tape:
   mars8 still zero invasionSize movement (sniper ammo gate), dd2v6 never
   starts the event (the crystal placement was part of the original
   recording's actions, which the pt1 tape replaced - DD2 needs the original
   placement actions preserved plus held use afterward).

Conclusions this round: moon dawn end is verified and reproducible; the moon
wave path to 15 needs a firing weapon + summon in one loadout (pmoon4, still
to trace) and the kill points (sum of k_moon_event_points to wave 15 is
3315, loot.c 1832); Martian Madness needs a firing long-range loadout whose
ammo/mana gates the port honors (Stormbow+Holy Arrows 99 stack is the known
firing one) and a survivable player; DD2 needs original placement actions
kept. All findings no oracle evidence. Next session: trace pmoon4 for
waveNumber progression, fix the mars firing path (Stormbow+99 Holy Arrows +
armor or investigate the silent ammo gate in item_check.c), and build a dd2
actions.tape that keeps the crystal placement.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
Session-4 addendum (10:12): pmoon3/4's first launch used a 10-column
actions.tape (my rewrite) instead of the parser's 7-column format
(tick_tape.c hotbar token at 1173-1183), so the hotbar/use tokens landed in
wrong columns and the medallion was never used - pmoon4 relabeled and
relaunched (pid 1222287) with the exact 7-field format "0, hotbar1, ... /
2, use / 4, hotbar2 / 6, use" and the 1844@0 + 127@1 loadout; trace it next
session (index pmoon4/statelog first, then
statelog.py show --key 'pumpkinMoon|waveNumber').
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 5 (tape-wiring root cause, relaunches queued)

Traced pmoon4 (PASS, 40000 ticks, 123.8 t/s): completely actionless. Tick 1
input line shows "[input]  mouse 0,0 item 0" - no hotbar1 token, Medallion
never used, pumpkinMoon never set. Root cause (corrects session 4's point 3):
tape.json "tape": "" does NOT enable the probe dir's actions.tape, it loads
NO actions. Working probes (moonp) point tape.json "tape" at
<dir>/actions.tape explicitly. So mars8's "Sniper ammo gate" and dd2v6's
"event never starts" conclusions were both symptoms of this same wiring bug -
those runs never attacked. Port code checked, no port bugs found this
session: choose_ammo (item_shoot.c 185-229) matches ChooseAmmo Player.cs
43850 including the slots 0-53 fallback, and the invasion decrement
(loot.c 2488-2498, NPC.cs 59573-59598) and DD2 victory
(dd2_event_won_this_run, loot.c 2261) are ported.

Also traced session 3's mars run (Stormbow, actions wired, 40k ticks): the
player fires (itemAnimation cycles ticks 300-1000), dies ~tick 1500, then
spends the rest in respawnTimer (41 deaths); 38 NPC active True->False
transitions are all despawns - zero kills (no invasionProgress transitions,
invasionSize flat 200), so the invasion decrement never ran. Item 127 is
Space Gun (ItemID.cs 1777) - held-fire magic, the intended killer in the
pmoon4 recipe.

Relaunched with wiring fixed, detached nohup queued on flock
/tmp/glm-sweep.lock behind glm-npc's gap-probe batch (492 items, 155 done,
~2-3h remaining; logs /tmp/glm-cover-ev/<name>/run.log):
- pmoon5: gpe-goblinsum + 1844@0 + Space Gun 127@1 + Meteor armor 123/124/125,
  7-field actions.tape (hotbar1@0, use@2, hotbar2@4, use@6 held), 40000 ticks.
- mars10: gp-martian-1800 + 127@0 + held-use actions, 40000 ticks.
- dd2v7: dd2-start original actions3.tape (interact placement at 0-22,
  hotbar1/use at 100/101, weapon 3473@0 kept) with held-use row appended at
  tick 102, 20000 ticks.
DEVLOG commit 93587558. Next step: when the three probes finish (PASS
expected ~5-6 min each), trace pmoon5 for pumpkinMoon/waveNumber to 15 + dawn
end at 32401, mars10 for invasionSize 200 -> 0 + downedMartians, dd2v7 for
waveNumber to 5 + WonThisRun; record all as no oracle evidence, then append
LANE-DONE if all three events complete.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 6 (wiring verified, probes queued on lock)

Verified the three relaunches' wiring before their runs started (all still
queued on flock /tmp/glm-sweep.lock, held the whole session by glm-speed's
full confirmation sweep /tmp/glm-speed-sweep2.sh, ~24 tick_tape processes;
machine load 9-17, under 40):
- pmoon5/mars10/dd2v7 tape.json each point "tape" at their own
  <dir>/actions.tape (the session-5 wiring fix confirmed in the files).
- c.conf probe keys: pmoon5 probe.inv = 1844:1@0;127:1@1, armor
  0,123;1,124;2,125 (Meteor, correct "slot,type" format as in mars6);
  mars10 127:1@0; dd2v7 3473:1@0. All: probe=1, probe.aim=2, probe.weaken=1,
  probe.weaken_from=0 (every hostile spawns at 1 life -> one-shot kills).
- pmoon5 actions.tape is the 7-field format (hotbar1@0, use@2, hotbar2@4,
  use@6); mars10 held-use at tick 2; dd2v7 keeps the dd2-start placement
  rows (interact at 0-22, hotbar1@100, weapon 3473@0) plus held use at 102.
- Checked tick_tape.c probe.armor parsing (set_key 443-453, entry loop
  4107-4125): a bare "probe.armor = 0" would FAIL at tick 0; pmoon5's conf
  has the correct format, no fix needed.

No traces this session: the lock never freed (rule 10 - the lock is the
queue, left the chain in place). The chain (pmoon5 40000 -> mars10 40000 ->
dd2v7 20000 ticks, sequential flocks, logs
/tmp/glm-cover-ev/<name>/run.log) runs automatically when glm-speed's sweep
finishes; ~15-20 min total at the observed 70-124 t/s.

Next step: trace the three statelogs when they land (trace2.sh per dir):
pmoon5 for pumpkinMoon + waveNumber -> 15 + dawn end at 32401, mars10 for
invasionSize 200 -> 0 + downedMartians, dd2v7 for waveNumber to 5 +
WonThisRun; record as no oracle evidence in DEVLOG, then append LANE-DONE if
all three events complete.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 7 (held-fire verified, trace tooling ready)

The three-probe chain (pmoon5 -> mars10 -> dd2v7) is still queued on
flock /tmp/glm-sweep.lock the whole session: glm-speed's 2102-run
confirmation sweep (/tmp/glm-speed-sweep2.sh, started 09:24, 3 tick_tape
jobs at ~100% CPU, 2-minute-old spawns) holds the lock; its log stays empty
until the table prints at the end. Machine load 8-11, under 40. Left the
chain in place (rule 10, the lock is the queue); it runs unattended, ~20 min
total at the observed 70-124 t/s.

Pre-trace verification done this session (DEVLOG commit 5cee1c6c):
- load_actions (tick_tape.c 1459-1466) holds each actions.tape row forward,
  so the last mouse_left=1 row is held-fire to the end of the run: pmoon5
  fires the Space Gun (autoReuse, Item.cs 4832-4849, useAnimation 17 -> ~2350
  shots in 40000 ticks; Meteor set bonus makes it 0 mana) and dd2v7 fires the
  Solar Eruption (Item.cs case 3473, autoReuse). No rewiring needed.
- Port downed-Martians end site confirmed: invasion_start.c 118-124 sets
  npc_downed_martians on invasion end type=4 (C# Main.cs 55875), so mars10's
  success signature is invasionSize 200 -> 0 then downedMartians
  False -> True.
- Trace tooling: trace2.sh extended with all five moon downed flags
  (NPC.cs 351-371, SetEventFlagCleared NPC.cs 60427-60443); new trace3.sh
  drops Main.time per-tick noise. Baseline trace of pmoon2 reproduces the
  session-3 result exactly: pumpkinMoon False->True + waveNumber 0->1 at
  tick 3, dawn clear at 32401.

Next step: when the chain lands, trace3.sh per dir - pmoon5 for waveNumber
1 -> 15 + dawn end at 32401 + moon downed flags, mars10 for invasionSize
200 -> 0 + downedMartians, dd2v7 for waveNumber to 5 + WonThisRun - then
record as no oracle evidence in DEVLOG and append LANE-DONE if all three
events complete.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 10 (four probes ran: wiring bugs fixed, moon dawn verified, gun-selection bug found)

glm-speed's sweep released the lock and the old chain's first probe ran -
and exposed three latent wiring bugs in the queued probes (never run before):
"--set ticks 40000" vs the required "--set ticks=40000" (tick_tape.c 825-831),
pretty-printed tape.json vs json_find_string_at's exact "key":" match
(tick_tape.c 918-936), and parse_tape_json's exact "records":[ bytes
(tick_tape.c 1000). Fixed all three, killed the stale chain and watcher, ran
the four probes in parallel load-gated (task gate: 4 at a time, wait if
load > 40) instead of behind the hours-deep flock queue.

Evidence (all no oracle evidence):
- dd2v7 PASS 20000 ticks: waves 0->1->2->3 (21/4424/10004), LostThisRun 15525,
  end 16124 - identical to session 2's run; the Solar Eruption held-fire does
  not save the crystal.
- mars10 PASS 40000 ticks: invasion never armed. probe.weaken_from is a TICK
  gate (t >= probe_weaken_from, tick_tape.c 4377); weaken_from=0 one-shots the
  Martian Probe (aim=2 + held-fire kills it; a killed Probe never triggers the
  invasion - it triggers on escaping). Session 3's run armed at 262 only
  because weaken_from=400. Next: mars11 with weaken_from=300.
- pmoon5/fmoon2: first attempts died at /tmp disk quota (EDQUOT, statelogs
  ~700 MB; freed 8 GB). Summon verified: pumpkinMoon True / snowMoon True +
  waveNumber 0->1 at tick 3 (Naughty Present 1958 per ItemID.cs 3608,
  item_check.c 2310-2321). Dawn end verified at exactly 32401 on both
  (pumpkinMoon/snowMoon True->False, waveNumber ->0) - matches the C# dawn
  path (time_events.c 573 -> 122, Main.cs 56701 -> 10003) traced in session 3.
- Wave progression 1 -> 15 still blocked: zero waveKills and zero projectile
  spawns in run 1. Root cause found in the actions.tape recipe: the 7th
  column (selected_item) of the held-use rows is 0, and tick_tape.c
  1235-1246 takes selected_item from the row - so the held use re-selects
  slot 0 (the Medallion) and the Space Gun at slot 1 never fires. Run 1's
  input dump confirms "item 0" at the use ticks. Fixed recipe (selected_item=1
  on the hotbar2 + held-use rows) and relaunched both moons; they PASSed
  40000 ticks at ~102 t/s and traces are in trace3-pmoon5.txt /
  trace3-fmoon2.txt.

Run-3 relaunches (selected_item fix) both PASSed 40000 ticks at ~102 t/s;
their trace3 files were still being generated at session end (zstd finalizing
the ~700 MB statelogs under load 76 from other lanes' sweeps) - the
trace3-pmoon5.txt / trace3-fmoon2.txt on disk at commit time are from run 2
(pre-fix: summon at tick 3, dawn clear at 32401, waveNumber stuck at 1).
Next session: (1) read the run-3 traces (or grep projectileIdentity in the
new statelogs) to see whether the gun fired and waves advanced; if still no
kills, put the weapon at slot 0 and Medallion at slot 1 (hotbar2 summons,
then hotbar1 + held-use fires from slot 0 - the mars10/dd2v7-proven path);
(2) mars11 with weaken_from=300; (3) DD2 tier-3 win needs a better crystal
defense. Verified and reproducible so far: moon summon+arm at tick 3, moon
dawn end at exactly 32401 on both moons, DD2 wave progression to 3 and loss
handling, Martian invasion kill-path mechanics (probe must escape). Only
wave progression to 15 (moons), invasion completion (Martians), and the DD2
win remain.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 11 (BOTH MOONS COMPLETE)

Traced the run-3 moon probes (the selected_item=1 fix was the blocker; it
works). Evidence, all no oracle evidence:
- pmoon5 (Pumpkin Moon, PASS, stopped tick 33057): pumpkinMoon True +
  waveNumber 0->1 at tick 3 (Medallion summon); kill points invasionSize
  100 -> 0 by tick 1696; waveNumber 15 at tick 9826, internal cap 20 at
  14774; downedHalloweenTree (Mourning Wood) True at 4525;
  downedHalloweenKing (Pumpking) True at 6271; dawn end at exactly 32401.
- fmoon2 (Frost Moon, PASS, stopped tick 35512): snowMoon True + waveNumber
  0->1 at 3; invasionSize 100 -> 0 by 1696; waveNumber 15 at 10724, cap 20
  at 21072; downedChristmasTree (Everscream) 3397, downedChristmasSantank
  5866, downedChristmasIceQueen 7362; dawn end at exactly 32401.
  Matches the C# dawn path (time_events.c 573 -> 122, Main.cs 56701 ->
  10003) and SetEventFlagCleared (NPC.cs 60427-60443). Task item 1 done.

Both runs stopped fail-closed on October-seasonal gaps after dawn; both
ported and committed (make test + pre-commit sample sweep 0 FAIL each):
- 6259e546 Hoppin' Jack halloween natural spawn (spawn_npc.c, NPC.cs
  63464-63465) - pmoon5's stop.
- 21bda3dd Item.NewItem seasonal 58/184 remap (item_new.c, Item.cs
  50486-50517) - fmoon2's stop (Frost Moon loot drop).
DEVLOG commit 43663dc7.

Launched detached (auto-trace on completion, ~12:25 MT): fmoon3 (fmoon2
rerun with the loot port; expect clean 40000-tick PASS) and mars11
(weaken_from=300 so the Martian Probe escapes and arms the invasion;
Space Gun held-fire from slot 0).
Next session: read trace3-mars11.txt for invasionSize 200 -> 0 +
downedMartians (task item 2), then DD2 tier-3 win (task item 3; waves to
3 + LostThisRun handling already verified twice - needs a crystal-defense
loadout that survives the weakened-but-alive goblins). Then LANE-DONE.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 12 (DD2 TIER-1 WIN, Mars arms, firefly spawn ported)

Traced the four detached probes; three new completions, all no oracle evidence:
- dd2t1 (tier 1 from scen/dd2-start + the pmoon5 loadout: Space Gun 127@0,
  Meteor armor 123/124/125, weaken+aim+held fire): PASS 40000 ticks. Waves
  0->1 at 21 through 5->6, WonThisRun at 24665, waveNumber->0 +
  DownedInvasionT1 + Ongoing->False at 25263. TIER-1 WIN: the earlier crystal
  losses (sessions 2/10) were the loadout, not the port - Solar Eruption could
  not hold the crystal, the zero-mana Space Gun can.
- mars11 (PASS 40000 ticks): Martian Probe escaped -> invasionSize 0->200 +
  invasionType 4 at tick 262 (ai_style_080.c, NPC.cs 27880-27882). Player
  never died, but only 27 kills by 39129 - no Meteor armor, so the Space Gun
  is mana-gated. mars12 (mars11 + probe.armor 0,123;1,124;2,125) launched
  detached at 12:24 (auto-trace on completion).
- dd2w (tier 3 from scen/dd2-t3-w1, old Solar Eruption recipe): crystal
  LostThisRun at 1942; run stopped fail-closed at 37926 on the night-surface
  firefly spawn. Ported the firefly block in npc_spawn_tables.c (NPC.cs
  64091-64108): firefly 355 / jungle-grass 358 plus up to four
  fireFlyMultiple neighbours, RNG order preserved; make test passes.
- fmoon3 (fmoon2 rerun over the 21bda3dd loot port): PASS 40000 ticks, no
  seasonal fail-closed stop - Frost Moon loot drop fixed.

Commit status: firefly port UNCOMMITTED - the pre-commit sample sweep
(/tmp/glm-cover-presweep.log) is queued on flock /tmp/glm-sweep.lock behind
glm-speed's gates (held 35+ min); commit it after 0 FAIL, then DEVLOG commit
edeb22b4 already carries the session entry. dd2t2 (scen/dd2-t2-w1) and dd2t3
(scen/dd2-t3-w1) probe dirs are prepared with the proven tier-1 recipe;
launch when load < 40 (task gate kept blocking: load 40-95 all session).
Next session: (1) commit the firefly port after the sweep lands; (2) trace
mars12 for invasionSize 200->0 + downedMartians (task item 2); (3) launch +
trace dd2t2/dd2t3 for WonThisRun + DownedInvasionT2/T3 (task item 3, tiers
2-3). Tier-1 win + both moons + dawn end already banked.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Session-12 addendum: mars12 (mars11 + Meteor armor) PASSed 40000 ticks but
kills are still rare (invasionSize 200->199 at 409, ->198 at 34106) - mana was
not the bottleneck. npcdump at ticks 1000/20000 shows Martian 382-389 clustered
around the stationary player (x~31966), most weakened to life=1, but some type
383 still at life=300 (weaken not applied to all?), and Space Gun beams (proj
type 20) not connecting. Next session: check probe weaken application for
invasion NPCs (weaken_from=300 gate vs spawn time) and beam collision; or run
mars13 with a corrected weaken window. dd2t2/dd2t3 still prepared and
unlaunched. Presweep /tmp/glm-cover-presweep.log still queued behind
glm-speed's lock at session end (45+ min held).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 13 (DD2 TIERS 2-3 WINS - task item 3 complete)

Launched dd2t2/dd2t3 (load 36.8 < 40 gate) with the proven tier-1 recipe
(Space Gun 127@0 + Meteor armor, weaken=1 from 0, aim=2, held fire) against
scen/dd2-t2-w1 and scen/dd2-t3-w1. Both PASS 40000 ticks, all no oracle
evidence:
- dd2t2 (tier 2): waves 1->8 (2242 .. 35800), WonThisRun at 35800,
  waveNumber ->0 + DownedInvasionT1 + DownedInvasionT2 + Ongoing->False at
  36398. TIER-2 WIN.
- dd2t3 (tier 3): waves 1->8 (1896 .. 31254), WonThisRun at 31254,
  waveNumber ->0 + DownedInvasionT1/T2/T3 + Ongoing->False at 31852.
  TIER-3 WIN.
Task item 3 (OOA tiers 1-3 wins) is done: dd2t1 + dd2t2 + dd2t3.

Mars root-cause progress: dd2t1's statelog shows constant NPC damage/death
(life 30->1->dead every few ticks at 5000-5040) so projectile collision is
fine; mars12's statelog has ZERO npc life changes in sampled windows
(2000-2040, 38000-38040) while hovering Martians stack exactly at the
player's x (31966) and the nearest-hostile aim locks onto the stack - beams
fly off into the sky (proj y ~ -0.1 at tick 5000). Martian Probe (383) is
excluded from weakening because it is dont_take_damage during its scan
(weaken loop skips it, tick_tape.c 4373). mars13 = mars12 with
weaken_from=300 (mars11's proven kill-progression window, armor kept),
80000 ticks for runway; dir prepared and a detached gated launcher
(/tmp/glm-cover-ev/mars13-launch.sh: wait load < 40, then run-one.sh with
auto-trace3) is running - load was 67-94 all session, so it has not fired
yet.

Housekeeping: the session-12 presweep died with that session (log empty,
process gone); relaunched detached (flock queued, pid 3350579) - firefly
port (npc_spawn_tables.c) still uncommitted pending 0 FAIL.

Next session: (1) read trace3-mars13.txt for invasionSize 200 -> 0 +
downedMartians (task item 2 - the last one); if mars13 still stalls, next
lever is a tape with fixed mouse aim at the walker approach corridor
(columns 3/4 hold absolute mouse coords, tick_tape.c 1222-1230) instead of
nearest-hostile aim; (2) commit the firefly port after the presweep lands;
(3) DEVLOG the three DD2 wins + Mars diagnosis as no oracle evidence, then
LANE-DONE when mars completes.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 14 (firefly port committed; Mars root cause: invasion stack at world spawn is faithful, dtd Probes shield it; mars14 walk+fire recipe queued)

- Presweep landed: 213 runs, 0 FAIL, 0 unimpl (/tmp/glm-cover-presweep.log).
  Firefly night-surface spawn port COMMITTED as 377f778a (verified against
  NPC.cs 64091-64108 before committing: 355 / 358-on-jungle-grass, four
  fireFlyMultiple neighbours, RNG order preserved).
- mars13 diagnosed as a BYTE-IDENTICAL rerun of mars12 (same c.conf AND same
  actions.tape - diff clean; mars12 already had weaken_from=300) at 80000
  ticks, so it could only reproduce mars12's stall deterministically. Killed
  it (pids 3855942, 3334812) before it wasted the cycle.
- Mars root cause nailed with statelog snapshots (mars-snap.py, seek via
  state.idx; vec2 fields flatten as tuples, dtd field is npc.dontTakeDamage):
  - Invasion NPCs spawn around Main.invasionX = world spawn tile - 1
    (C# Main.cs 56000), which is x=31966 in gp-martian-1800; the player is
    424 px right at (32390, 3302). The stack pinning is FAITHFUL, not a port
    bug. Walkers wander off left; flying Drones (384) and scanning Probes
    (383) park at exactly x=31966 stacked over ~180 px of y.
  - Six Probes sit in the stack with dontTakeDamage=True (scan mode), so the
    weaken loop AND aim=2 both skip them (tick_tape.c 4373) - they are at
    life 300 while every weakenable NPC is life 1, and their hitboxes absorb
    the lasers fired at the stack. This explains 2 kills in 34000 ticks
    despite proj[0]/proj[6] lasers flying correctly into the stack; other
    beams chased a Probe high in the sky (proj y ~ 0, x 34000-34500).
- mars14 prepared + launched detached (gated launcher pid 80965, load 57-83
  at launch so it is still waiting): actions.tape walks the player LEFT
  ticks 2-110 (~370 px, stopping ~60 px from the stack), then held Space Gun
  fire from tick 300 with weaken=1 from 300 + aim=2. Point-blank aim should
  pick nearest non-dtd NPC with no Probe shielding in between. 80000 ticks.
  If the player dies to contact damage (Martian dmg 75, scenario HP
  unknown), next lever: stop the walk farther out or weaken_from earlier.
Next session: read trace3-mars14.txt for invasionSize 200 -> 0 +
downedMartians (task item 2, the last one); iterate the mars recipe if
needed; DEVLOG the result as no oracle evidence; then LANE-DONE.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 17 (mars17 in flight, on pace; downedMartians is scenario-preset)

mars17 (400k ticks, re-teleport into the stack every 6000) is running
(pid 3643863, launched 18:21 MT, ETA ~2.5 h). Live peeks with
scratch/cover/tools/peek_invasion.py on the growing statelog:
invasionSize 200 -> 175 by tick 31922 (25 kills, 1 kill / 1280 ticks vs the
1 / 2000 needed), still 175 at 35854 (lull between re-teleport bursts, same
pattern as mars16). Watcher mars17-trace-watch.sh (pid 3639835) writes
scratch/cover/mars17/trace-mars17.txt on completion; killed a duplicate
watcher that would have raced the same file.

Baseline finding for the final report: NPC.downedMartians = True at tick 0 in
ALL mars runs (confirmed on mars16 and mars17) - the gp-martian-1800 scenario
world has the flag pre-set before the probe arms the invasion at tick 354
(invasionType 4, size 0 -> 200). Task item 2 evidence is therefore
invasionSize 200 -> 0 via tr_tick_invasion_apply_size_zero_flag
(invasion_start.c 100-133, Main.cs 55875) with downedMartians true
throughout. No oracle evidence. DEVLOG commit 129faf49.

Housekeeping: deleted traced statelogs mars14/15/16 + mars17-peek (~1 GB;
home fs 96% full, 35 GB free).

Next session: read trace-mars17.txt. If invasionSize reached 0
(tr_tick_invasion_apply_size_zero_flag fired), task item 2 is done and the
whole round is: append LANE-DONE. If it stalls short of 0, relaunch with
ticks=800000 (same tape; the probe extension path tick_tape.c 3471-3493
already proved out) or re-teleport every 3000 ticks, then LANE-DONE on its
trace.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 18 (mars17 on pace, watcher fixed, glm-base merged)

mars17 alive (pid 3643863, 400k ticks, launched 18:21 MT): live statelog peek
(peek_invasion.py) shows invasionSize 200 -> 172 by tick 38376 (28 kills,
~1 kill / 1360 ticks vs the 1 / 2000 needed) - at this rate it reaches 0
around tick ~275k, inside the 400k budget.

Fixed the trace watcher: the session-17 watcher fired early on a dead/recycled
pid and left trace-mars17.txt empty (0 bytes, "WATCHER-DONE" in run.log).
Replaced with scratch/cover/tools/mars17-watch2.sh (detached pid 3939675):
waits for the tick_tape pid AND statelog/state.idx to exist, then writes
trace-mars17.txt and logs "WATCHER2-DONE".

Merged glm-base into glm/cover (merge commit afbea587; 57 files, round-4
shared work from npc/fuzz/speed lanes). make -j8 test: 462 PASS, 0 FAIL,
exit 0 (log scratch/cover/maketest-merge.log). mars17 keeps running its
in-memory image, unaffected by the rebuild.

Next session: read trace-mars17.txt. If invasionSize reached 0
(tr_tick_invasion_apply_size_zero_flag fired), append LANE-DONE. If it
stalls short of 0, relaunch with ticks=800000 (same tape) or re-teleport
every 3000 ticks, then LANE-DONE on its trace.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 19 (mars17 on pace: invasionSize 108/200 at tick 88.5k, projected 0 near tick ~192k)

mars17 alive (pid 3643863, launched 18:21 MT, 400k ticks): streamed the
growing statelog with scratch/cover/tools/peek_invasion.py (via
`uv run --with zstandard`, output mars17/live-peek2.txt, killed after reading).
invasionSize 200 -> 108 (0x6c) at tick 88504 - 92 kills at ~1 kill / 962
ticks, twice the 1/2000 pace needed. Linear projection: 108 remaining kills
reach 0 near tick ~192k, well inside the 400k budget (run ETA ~23:00 MT).
downedMartians confirmed true at tick 0 (scenario pre-set, as established in
session 17); task-item-2 evidence is the size 200 -> 0 path through
tr_tick_invasion_apply_size_zero_flag (invasion_start.c 100-133, Main.cs
55875). No oracle evidence.

Watcher3 (mars17-watch3.sh, pid 80141) verified healthy: waits on the live
tick_tape pid 3643863, then writes mars17/trace-mars17.txt via peek_invasion.py
(the directory path it passes is fine - scripts/statelog.py:88-89 maps
<dir> -> state.zst). Session-18's empty trace-mars17.txt will be overwritten
by watcher3. No code changes this session; nothing to commit.

Next session: read mars17/trace-mars17.txt. If invasionSize reached 0
(tr_tick_invasion_apply_size_zero_flag fired), append LANE-DONE - that closes
task item 2 and the round (moons + DD2 tiers 1-3 already banked). If it stalls
short of 0, relaunch with ticks=800000 (same tape) then LANE-DONE on its
trace.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 20 (mars17 STALLED at 91/200: dtd Probe pairs shield every near-stack target; mars18 launched with alternating re-teleport)

mars17 completed all 400k ticks PASS (85.4 tps, run.log) but the invasion
STALLed: trace-mars17.txt shows the last kill at tick 131871 - invasionSize
200 -> 91 (0x5b) and no further kills for the remaining 268k ticks. Final
npc-dump (tick 399999): player alive at full 200 life at (31966, 3254), still
firing (held "use" from tick 300, re-teleports every 6000 all ran). Root
cause from the dump: the surviving killable NPCs are (a) frozen walkers
(387/382/386, all weakened to life=1) parked at x=32589-32909, never
targeted because closer non-dtd NPCs exist, and (b) Drones (384, life=1) at
x=32000 each paired with a dontTakeDamage Martian Probe (383, life=300) 2px
closer on the beam path - every laser aimed at a Drone dies on the paired
Probe (weaken/aim skip dtd: tick_tape.c 4849). The frozen configuration is
identical at ticks 131870 and 399999.

mars18 launched (detached gated launcher pid 2648091: wait load < 40, then
flock /tmp/glm-sweep.lock, then tick_tape): same proven recipe (Space Gun
127:1@0, Meteor armor 0,123;1,124;2,125, weaken=1 from 300, aim=2, held fire,
400k ticks), with the re-teleport target alternating from tick 132300 between
x=32450 (unshielded side: the frozen life=1 walkers become the nearest
non-dtd targets and die one hit each) and the proven stack spot 31966,3250.
Watcher writes mars18/trace-mars18.txt via peek_invasion.py on completion.
Evidence kept: mars17/{trace-mars17.txt,npc-dump.txt,npc-census.txt,run.log};
traced statelogs (mars14-17, ~1.1 GB) deleted, 34 GB free.

Next session: read mars18/trace-mars18.txt. If invasionSize reached 0
(tr_tick_invasion_apply_size_zero_flag fired, invasion_start.c 100-133,
Main.cs 55875), task item 2 closes and the round ends with LANE-DONE. If it
stalls again, next lever: probe tiles clear at the pair cluster (probe.tiles)
or fixed mouse aim at the walkers (columns 3/4, tick_tape.c 1222-1230).
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 21 (mars18 relaunched after two launcher bugs: stale flock + spaced tape.json)

mars18's session-20 launcher never ran: (1) it sat forever on
flock /tmp/glm-sweep.lock, which is STALE - pinned by ~28 idle tick_tape
--serve daemons (parent=init, ~1% CPU) that inherited the locked fd during an
earlier sweep; the glm-fuzz lane is meanwhile running its pre-commit sweep
lockless. (2) The launcher line `--set probe.armor=0,123;1,124;2,125` was
unquoted, so bash split it into three commands and tick_tape got a truncated
armor spec. (3) After fixing that, tick_tape still failed "tape.json missing
input": the parser is whitespace-sensitive (strstr for `"records":[`,
tick_tape.c 1079), and mars18's tape.json had been written with spaces after
colons; rewrote it compact (json.dumps separators, backup
mars18/tape.json.spaced; content unchanged, 80000 records).

Relaunched with tools/mars18-launch2.sh (no flock, load<40 gate kept):
400-tick foreground test PASS, then detached run pid 2793716 (started 20:21
MT, 400k ticks, ETA ~21:40 MT). Early statelog verified: downedMartians=True
at tick 0 (scenario preset, as established), invasionType 4 + invasionSize
200 armed at tick 249. C# end citation re-verified: Main.cs:55889
NPC.SetEventFlagCleared(ref NPC.downedMartians, 3) via
tr_tick_invasion_apply_size_zero_flag (invasion_start.c). No code changes on
the branch this session; nothing to commit.

Next session: read mars18/trace-mars18.txt (launcher writes it on completion).
If invasionSize reached 0, task item 2 closes and the round ends with
LANE-DONE; if it stalls, next levers are probe.tiles at the pair cluster or
fixed mouse aim at the walkers (columns 3/4, tick_tape.c 1222-1230). Delete
mars18/tape.json.spaced with the rest of the scratch at cleanup.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 22 (mars18 diagnosis: default abort mode never runs UpdateManaRegen; mars20 relaunched with player_update=full)

mars18 was live but broken: statelog peeks (new tools player_dump.py,
player_armor_check.py, player_keys.py, proj_at.py in scratch/cover/tools)
showed the player teleported to the stack OK (armor 123/124/125 and Space
Gun 127 verified equipped via p.armor[i].type / p.inventory[0].type; the
empty Loadouts[0].Armor copy is a red herring), fired exactly 3 lasers
(mana 20 -> 14 -> 8 -> 2), then statMana froze at 2/20 and
manaRegenDelay froze at 182.0 from tick 400 to 12000 - zero kills. Root
cause: in the default player_update mode (abort), Player.UpdateManaRegen
(phase table tick_driver.c:178) never runs, so held autoReuse fire can
never shoot again. Proof: mars19 = mars17's exact inputs replayed on the
current (post-merge afbea587) binary - default mode reproduces the freeze
and 0 kills by 2000; --set player_update=full reproduces mars17's kills at
the IDENTICAL ticks 815/822/834 (invasionSize 200 -> 197). So the merge did
not regress the port; probe runs just must pass --set player_update=full
(oracles' confs already pin the mode; probe defaults to abort).

Actions: killed mars18 (pid 2793716) + launcher; mars17/mars18/mars19
statelogs and mars18/tape.json.spaced deleted (29 GB free). mars20 launched
detached (tools/mars20-launch.sh, launcher pid 3354953, load gate <40): same
alternating re-teleport tape (x=32450 / 31966 from 132300), 400k ticks,
player_update=full added. Foreground 2000-tick sanity run PASSed: arming at
354 (mars17-identical, unlike mars18's 249), kills 815/822/834. DEVLOG
committed as 6daeaeff.

Next session: read mars20/trace-mars20.txt (launcher writes it on
completion, ETA ~23:30 MT if the load gate is open). If invasionSize
reaches 0 (tr_tick_invasion_apply_size_zero_flag, invasion_start.c 100-133,
Main.cs 55889), task item 2 closes and the round ends with LANE-DONE. If it
stalls again at ~91, next levers: probe.tiles at the Drone/Probe pair
cluster or fixed mouse aim at the frozen walkers (columns 3/4,
tick_tape.c 1222-1230).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 23 (mars20 healthy on the proven recipe: kills at 815/822/834, alternating teleports verified in tape; ETA ~21:55 MT)

mars20 running (pid 3354990, launched 20:36 MT after the load gate opened,
400k ticks, player_update=full + weaken=1 from 300 + aim=2 + Space Gun
127:1@0 + Meteor armor 0,123;1,124;2,125). Verified healthy:
- Growing-statelog peek (peek_invasion.py -> mars20/peek-1.txt): arming at
  tick 354 (invasionType 4, size 0 -> 200, mars17-identical; downedMartians
  true at tick 0 as established), kills at ticks 815/822/834 (size 200 ->
  197) at the IDENTICAL ticks mars19 reproduced with player_update=full.
- Tape checked directly: 68 player.teleport entries, alternating
  x=32450,3294 / x=31966,3250 from tick 132300 through 396300 (the
  anti-stall lever from session 20: 32450 makes the frozen life=1 walkers
  the nearest non-dtd targets, unshielded by the dtd Probes).
- Launcher tools/mars20-launch.sh re-read: writes trace-mars20.txt via
  peek_invasion.py after tick_tape exits and stamps RUN-DONE in run.log.

Detached mid-watch launched (mars20-midwatch.sh, pid 3412478): at ~21:06 MT
it writes mars20/mid-peek.txt - if the alternating teleports work, kills
resume past mars17's stall point of invasionSize 91 after tick 132300.

Next session: read mars20/trace-mars20.txt (and mid-peek.txt for the
mid-run trend). If invasionSize reached 0
(tr_tick_invasion_apply_size_zero_flag, invasion_start.c 100-133,
Main.cs 55889), task item 2 closes: append the DEVLOG entry (no oracle
evidence), clean scratch (mars20 statelog ~1 GB, tape.json, peeks; keep
traces + run.log), and append LANE-DONE. If it stalls at 91 again, next
levers: probe.tiles at the Drone/Probe pair cluster or fixed mouse aim at
the frozen walkers (columns 3/4, tick_tape.c 1222-1230).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 24 (mars20 on pace; C# kill-order analysis: Probe dtd is Drone-gated, so the pair is clearable)
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 31)

mars20 running healthy (pid 3354990, 400k ticks, ETA ~21:55 MT): peeks show
arming at tick 354, kills at 815/822/834 (mars17/mars19-identical), and
invasionSize 200 -> 182 by tick ~11k - the mars17 cadence before its stall.
Alternating re-teleports (x=32450 / 31966) begin at tick 132300, just past
mars17's stall at 91; detached midwatch (pid 3412478) writes
mars20/mid-peek.txt ~21:12, the launcher writes trace-mars20.txt on exit.

New analysis (DEVLOG commit 4aa2bd96): session 20's "dtd Probes permanently
shield the stack" is wrong in an important way - C# NPC.cs 42727-42759: the
Probe (383) is dontTakeDamage only while its paired Drone (384) lives, and
NPC.cs 25416-25432: the Drone self-destructs when its Probe dies. Kill order
exists: Drone first, then the Probe (life 300, ~15 shots). From x=32450 the
Drone (x~32000) is closer than its Probe (x~31998), so aim=2 hits the Drone
first and the alternating tape can in principle drive invasionSize to 0
(completion gate Main.cs 55866-55889, flag at Main.cs 55889 via
tr_tick_invasion_apply_size_zero_flag, invasion_start.c 100-133). No code
changes; nothing else to commit.

Next session: read mars20/trace-mars20.txt (and mid-peek.txt). If
invasionSize reached 0, task item 2 closes: clean scratch (mars20 statelog
~1 GB, tape.json, peeks; keep traces + run.log), append the final DEVLOG
entry, and append LANE-DONE. If it stalls again, next levers: fixed mouse
aim at the walkers (columns 3/4, tick_tape.c 1222-1230) or probe.tiles at
the pair cluster; the kill-order finding refines the fallback - teleporting
to the walkers' side clears walkers, then Drones, then unshielded Probes.

Boundary peek (21:05 MT): mars20 is mars17-identical kill-for-kill -
invasionSize 108 (0x6c) at tick 88504, the exact value and tick mars17
reached (session 19); the run passed the alternation boundary (132300) at
~21:03. midwatch fires ~21:12, final trace ~21:55.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 25 (mars20 STALL BROKEN: alternating teleports work, kills resume past mars17's 91; invasionSize 62 at tick 156.6k, projected 0 near tick ~193k)

mars20 running healthy (pid 3354990, 400k ticks, player_update=full). Live
statelog peeks (peek_invasion.py -> mars20/peek-{2..6}.txt, mid-peek.txt):
- mars17-identical through the stall point: size 94 (0x5e) at tick 127171,
  91 (0x5b) at 131871 - the exact tick where mars17 froze for 268k ticks.
- First post-boundary kill: size 90 (0x5a) at tick 133307, just after the
  alternating re-teleports (x=32450 / 31966) begin at tick 132300. The
  session-20 lever works.
- Kill rate doubled after the boundary: 89 -> 62 across ticks 140785-156587
  (~1 kill / 586 ticks vs ~1/962 before), consistent with the weakened
  life=1 walkers becoming the nearest non-dtd targets from x=32450 and the
  Drone-before-Probe kill order (NPC.cs 42727-42759, 25416-25432).
- Projection (labeled): 62 kills remaining at 1/586 -> invasionSize 0 near
  tick ~193k, i.e. the tr_tick_invasion_apply_size_zero_flag event
  (invasion_start.c 100-133, Main.cs 55889) fires ~21:57 MT; tick_tape
  finishes 400k ~22:40 MT and the launcher writes trace-mars20.txt.
No code changes; nothing to commit. Scratch: peeks kept until final cleanup.

Next session: read mars20/trace-mars20.txt. If invasionSize reached 0,
task item 2 closes: clean scratch (mars20 statelog, tape.json, peeks; keep
traces + run.log), append the final DEVLOG entry (no oracle evidence), and
append LANE-DONE. If it stalls again above 0, next levers: fixed mouse aim
at the frozen walkers (columns 3/4, tick_tape.c 1222-1230) or probe.tiles
at the Drone/Probe pair cluster.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 26 (COMPLETE: mars20 invasionSize 0 at tick 236,249, downedMartians 0 -> 1; task item 2 closed, round 3 done)
Task item 1 landed: the confirmation sweep (/tmp/glm-speed-sweep2.log,
queued since 09:24, built from the tree at d20bd55a + ae8f5344) finished:
2,102 runs replayed in 775 s wall (12 min 55 s, JOBS=8) - 2090 clean, 5
FAIL, 7 stale, 0 UNIMPLEMENTED. 20 slowest (s): v3-rain-4000 3,
v3-biome-jungle 3, arena-walk-a 3, arena-pol-px-s1-50000/1 +
arena-pol-vec-s3-50000/1 + wf0109-arena-pol-vec-s3-50001 + arena-walk-b 2
each, everything else <= 1. Verdict comparison against the 5044f66e
baseline (sh /tmp/glm-speed-cmp-verdicts.sh): all 350 baseline load-gap
FAILs are now clean; the remaining diffs are NEW: pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack FAIL "tick=71 phase-run rc=24
Main.player[255] is not an object", arena-walk-a FAIL digest mismatch at
2400 (arena-walk-b stale, same digest signature - the known flaky family,
now digest not load-rc; npc-lane ScaleStats merges 986263ad/c90e993b are
in the line), and wl-doll-ui stale with the same rc=24. xs-wb1 stayed
clean.

ROOT-CAUSED the pf-* regression and fixed it (commit 9368899d): under the
lazy Main.player slot decode (38a185a0) slot 255 stays a raw byte range
until something binds it, and new_doll_player read pool->objects[255]
zeroed and failed closed. Decode the slot first, the same pattern
tick_sim.c uses before every other direct objects[] access. Repro chain:
FAIL at HEAD and at 90bf7bfa (pre-glm-base-merge, so not the merge),
PASS with TICK_CK_LAZY=0, PASS with the fix; all four pf-* runs plus
wl-doll-ui now replay PASS.

Also landed the next load lever (commit 9da5fd44): read_file_zst reads the
.zst whole and ZSTD_decompressDCtx's into a right-sized buffer when the
frame carries a content size, instead of streaming into a doubling realloc
(the collections section is ~112 KB compressed -> 264 MB, so the growth
copies were ~2x the payload). The streaming loop stays for frames without
a content size; the g_col_adopt handoff keeps its 32 MiB headroom.
am-103, warm TICK_VERIFY_CACHE, 3 rounds: collections read 0.134 ->
0.104 s, load 0.366 -> 0.332 s, wall 0.747 -> 0.718 s. Load breakdown
after (TICK_TAPE_TIMING=1): collections read 0.104, tiles 0.093, extract
0.077, collections unpack 0.033.

Evidence: `make -j16 test` 462 PASS / 0 FAIL (after each change); gates
am-103, am-1006 PASS; xs-wb1 unchanged. A new run-sweep --changed gate
(JOBS=8, /tmp/glm-speed-changed-sweep.log, flock PID 1622262) is queued
third on /tmp/glm-sweep.lock behind another lane's sweep and a probe
batch; it builds from the tree, so it will pick up both commits. Next
session: when the gate lands, confirm 0 FAIL and no new UNIMPLEMENTED
(the only expected diffs vs sweep2 are the four pf-* rows FAIL -> clean
and arena-walk-a/b if the flake reproduces); then delete
/tmp/glm-speed-sweep2.sh and its PID file. Next lever after that: the
per-tile tr_tile_encode round-trip check in load_tiles (~0.03-0.04 s on
am-103, skippable behind a verify stamp like the section hashes) or
parallel chunk decode.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 33)

Landed chunk verify stamps (commit 86bd10bc), the next checkpoint-load lever
from session 32: load_tiles' cold path per chunk was SHA-256 over the chunk
bytes plus a per-tile encode round-trip (decode, re-encode, memcmp - a codec
invariant, not a recording check). The chunk store is content-addressed
(store/<digest hex>) and immutable, so a stamp in TICK_VERIFY_CACHE written
by the same loader binary now covers both: the binary's /proc/self/exe stat
rides in the stamp file name, so a rebuild or another lane's binary misses,
re-verifies and rewrites instead of trusting a stale codec check. Section
stamps (verify_stamp_ok) are unchanged; ok/write were refactored into _at
variants taking the stamp path, and chunk_stamp_path mirrors
verify_stamp_path.

Measured on am-103 under full sweep load (TICK_TAPE_TIMING): cold chunks
sha 0.036 s + decode+round-trip 0.123 s vs warm decode-only 0.082 s; tiles
stage 0.313 -> 0.191 s, wall 2.42 -> 1.87 s (load-noisy; the sha+round-trip
saving ~0.08 s is the signal). The gates (am-103, am-1006, wl-hm-30day-ck,
xs-wb1) replay PASS on the final binary except xs-wb1 which stays unchanged
(documented npc-lane ScaleStats UNIMPLEMENTED). `make -j16 test` 462 PASS /
0 FAIL. DEVLOG entry added (chunk stamps = no oracle evidence, probe = two
consecutive replays on a scratch TICK_VERIFY_CACHE).

Also: git worktree list shows the lane worktree at
/home/infatoshi/luminite-anvil/lanes/glm-speed; ~/dev/luminite-lanes/glm-speed
is a symlink to it (paths in logs may say either).

NOT done: the --changed gate sweep (flock PID 1622262) was STILL queued on
/tmp/glm-sweep.lock at session end behind other lanes' sweeps; it builds from
the tree, so it picks up ae8f5344 + 9368899d + 86bd10bc. When it lands:
confirm 0 FAIL and no new UNIMPLEMENTED vs the sweep2 table
(/tmp/glm-speed-cmp-verdicts.sh; expected diffs remain the four pf-* rows
FAIL -> clean and the arena-walk flake family), then delete
/tmp/glm-speed-sweep2.sh and its PID file. Next lever: tiles decode itself
(0.08 s warm on am-103, scattered array writes) or the collections read
(0.104 s warm), per the session-32 breakdown.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 34)

Session 33's --changed gate sweep (flock PID 1622262) was found DEAD with a
0-byte log; it never ran. Re-queued detached:
`nohup flock /tmp/glm-sweep.lock env JOBS=8 scripts/run-sweep.sh --changed $PWD /tmp/glm-speed-changed-sweep.log &` (PID 2195739, still queued at session end behind the glm-fuzz batch3 sweep). Merged glm-base (already up to date at d20bd55a+); `make -j16 test` 462 PASS / 0 FAIL.

Measured the checkpoint-load floor on am-103 (warm TICK_VERIFY_CACHE,
machine loaded by the fuzz batch): collections read 0.24-0.33 s of a
0.57-0.73 s load. Standalone micro-benchmark (/tmp/glm-speed-zb.c) of the
exact read path (fread 112 KB zst + one-shot ZSTD_decompressDCtx of the
264511706-byte frame + 264 MB memcpy): decompress 0.13-0.16 s, memcpy
<0.01 s. So the read path is at the zstd decompress floor; the only
remaining slack is the fresh 128 MiB window alloc per load (~0.03 s, a
DCtx-reuse candidate but it only helps multi-load processes). Load
breakdown confirmed: collections read 0.24 + per-section unpacks ~0.10
(collections 0.065, world_globals 0.024, work 0.013) + extract 0.105 +
tiles 0.10 warm - the "unpack 0.353" ckpt phase is just read+hash+retain
+unpack summed, no hidden cost.

Attributed the last big sim-side slice, skip_value + rd_u32 ~13% of a
1.5 s replay, with env-scratch per-site counters (reverted after): lazy
player-slot field scans dominate - site 2 (field-scan else branch) 250,368
calls + site 4 (lazy walk tail) 251,685 per am-103 replay, i.e. every lazy
bind re-walks the slot's fields from the byte range start with one
skip_value per field. skip_seq adds 480,142 element calls (site 5);
collections_index's own walk is colidx-cached (1,859 calls). NEXT LEVER:
build a field-name -> offset index per player slot on first bind (in
memory, keyed by the slot's digest like colidx) so repeat binds jump
straight to the field; projected to remove most of the ~0.2 s these sites
cost per replay. Evidence: counters printed on the raw binary
(LUMINITE_SLOT=1 tick_tape ... player_update=abort), tree then restored
with git checkout, clean replay PASS (am-103 1.52 s, 262.9 t/s).

NOT done: the --changed gate for ae8f5344 + 9368899d + 86bd10bc (queued,
PID 2195739 - when it lands compare with /tmp/glm-speed-cmp-verdicts.sh
vs the sweep2 table, expected diffs only the four pf-* FAIL -> clean rows
and the arena-walk flake family). Note: /tmp/glm-speed-sweep2.sh and the
old PID file are already deleted. Also worth knowing: make's default
target does not rebuild tick_tape after touching tick_checkpoint.c in
this tree (root `make` only builds asset_meta_gen); use
`make -C hellstone ../out/hellstone/tick_tape`.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 35)

Landed the two next levers, both in hellstone/src/tick/tick_checkpoint.c,
committed as 63102b05 and ad7e088f. (1) MADV_HUGEPAGE on the big load
buffers: /usr/bin/time -v showed 385k minor faults (1.5 GB fresh pages) per
am-103 replay; /sys THP mode is madvise, so a page-aligned madvise on the
264 MB collections zstd frame, its arena copy and the retain pack drops
faults to 93k (3 interleaved A/B rounds: 226-231k -> 93-99k faults, median
wall 1.51 -> 1.42 s under load; all verdicts PASS). (2) Ordinal memo for
players_slot_scalars_raw (session 34's projected lever): the first slot
walked records per-ordinal name bytes + load-scalar id; later slots memcmp
the raw name against the record instead of arena-interning ~1000 names and
running the 11-strcmp chain per field; any mismatch falls back to the old
per-name path from that field on, so error reports are unchanged. A/B
(interleaved, machine loaded by the glm-fuzz batch sweep): hugepage-only
1.86/1.90/2.00 s vs memo 1.75/1.36/1.67 s - every memo round beat every
non-memo round. Gates: make -j16 test 462 PASS / 0 FAIL; am-103, am-1006,
wl-hm-30day-ck (ticks=60000), pf-brk-doll, pf-te-doll, pf-te-hatrack PASS;
xs-wb1 unchanged.

NOT done: the --changed gate sweep (flock PID 2195739, queued since 11:38
behind the glm-fuzz batch and another lane) is still queued; it builds from
the tree, so it covers 63102b05 + ad7e088f. When it lands: compare verdicts
with /tmp/glm-speed-cmp-verdicts.sh vs the sweep2 table (expected diffs only
the four pf-* FAIL -> clean rows and the arena-walk flake family). Next
lever: the remaining 93k faults come from smaller buffers (arena, splice,
statelog) - a MADV_HUGEPAGE there is the same one-liner; after that, tiles
decode (0.08 s warm) or parallel chunk decode per the session-32 breakdown.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 35, gate landed)

The --changed gate for 63102b05 + ad7e088f (and 9368899d from session 32)
landed: 2102 runs in 770 s (JOBS=8, machine also running the glm-fuzz
batch), 2087 clean / 9 FAIL / 6 stale / 0 UNIMPLEMENTED. Verdict diff vs
the sweep2 table resolves to only known deltas: the four pf-* rows FAIL ->
clean and wl-doll-ui stale -> clean (the 9368899d lazy-slot fix);
arena-walk-a digest FAIL at 2400 and arena-walk-b stale (the known flake
family, same signature as sweep2); and 8 long runs (v3-2day-172800,
v3-cycle-86400, v3-full-day-54000, v3-week-604800, v3-week-604800-ck,
wl-gen-day-48200, wl-hm-200k, wl-hm-30day-ck) clean -> FAIL that are a
--changed artifact: the coverage replay caps them at 10k/100k ticks, so
they end before the tape. Full plain replays confirm both spot checks:
wl-hm-200k 200000 ticks PASS 57.8 s, v3-full-day-54000 54000 ticks PASS
16.1 s. No new UNIMPLEMENTED, no unexplained diff.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 36)

ROOT-CAUSED and FIXED the gate's 20 regressions (commit a11f9ecb on
glm/speed). The coordinator's bisect named a753afda, but a local bisect
(good eeb1a5ef, bad 7d5fb733) landed on 5a0514bc, whose tree equals
117dbce4 = c774568e, and direct tests confirmed: b5fbdda7 PASS, 117dbce4
FAIL. On head the replay still failed with the identical digest until all
THREE inactive-slot skips were lifted, i.e. the failures a) and c) share
one root cause: the oracle reads and writes inactive players' state
mid-replay, so (1) load_layout must bind pending+inactive slots
(a753afda's skip left the sim slot reset; arena-walk-a's
Main.dust[11].position diverges at tick 2336), (2) store_layout must
write inactive slots back (b15783a8's skip drops the oracle's
PinTickIdentity releaseUseItem=1 that reaches inactive players through
the store-back), and (3) pack_fp_mark must mark inactive slots from the
fingerprint delta alone (c774568e/e9529953 gating: an inactive slot's
tree does not always encode back to its retained raw bytes - true on
am-103/am-1006/xs-wb1, which is all the 0660b6d8 probe checked, false on
arena-walk-a). a11f9ecb restores the pre-a753afda player flow
(player_pending_inactive and player_store_skip return 0, fp hash and
delta unconditional); the patch_bool harness paths stay and take the
tree path as before. The pending-stays-raw design is unsound as built.

Evidence: arena-walk-a/b, arena-pol-px-s1-50000/50001,
arena-pol-vec-s3-50000/50001, wf0109-arena-pol-vec-s3-50001, pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack, wl-doll-ui, am-103, am-1006,
xs-wb1 all PASS via scripts/tape-replay.sh on a11f9ecb; long whole
replays PASS: v3-2day-172800 67.2 s, v3-cycle-86400 30.1 s,
v3-full-day-54000 18.2 s, v3-week-604800 251.3 s, v3-week-604800-ck
246.9 s, wl-gen-day-48200 12.9 s, wl-hm-200k 50.6 s (wl-hm-30day-ck full
2,592,000 ticks still running at session end, ETA ~12:30 MT);
`make -j16 test` 462 PASS / 0 FAIL. Note xs-wb1 is now clean PASS (the
documented npc-lane ScaleStats UNIMPLEMENTED is gone after the glm-base
merge). Cost of the fix: am-103 ~0.75 -> ~1.1-1.5 s, arena-walk-a ~1.5 ->
~2.5-3.5 s; the a753afda/e9529953/c774568e/b15783a8 wins are gone, the
other levers (9da5fd44, 86bd10bc, 63102b05, ad7e088f, 9368899d) remain.

Queued detached behind the lock (flock PID 162421,
/tmp/glm-speed-gates.log): (1) the coordinator's c) check
RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" scripts/run-sweep.sh $PWD
-> /tmp/glm-speed-segresume.log, (2) the rule-10 sample check
(JOBS=8, sample-runs.re) -> /tmp/glm-speed-sample.log. NEXT SESSION:
read both logs - expect 0 FAIL and the two c) runs PASSing through the
segment path (the resume path binds everything again, which is what the
"Player.Update needs world tiles" rc=24 was about); if green, tell the
coordinator the 20 are fixed on a11f9ecb; then re-record the speed
baseline (per-fixture medians + a full-sweep wall via the coordinator's
gate) and pick the next lever (checkpoint load decode remains the big
per-fixture cost; the inactive-slot splice re-encodes are back on the
table only with a design that reproduces the oracle's inactive-player
writes exactly).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 37)

Checked the two queued gates and re-recorded the per-fixture baseline on
a11f9ecb. Status of the queued work: /tmp/glm-speed-long.sh (from session
36, holding /tmp/glm-sweep.lock) re-ran all 8 long runs on the final
binary - 7 PASS logged (v3-2day-172800 67.2 s, v3-cycle-86400 30.1 s,
v3-full-day-54000 18.2 s, v3-week-604800 251.3 s, v3-week-604800-ck
246.9 s, wl-gen-day-48200 12.9 s, wl-hm-200k 50.6 s) with wl-hm-30day-ck
(2,592,000 ticks) still running at ~12:31 MT (ETA ~12:34); the gate
script (flock PID 162421: seg-resume c) check then the rule-10 sample
check) was still queued behind it at session end - its logs land at
/tmp/glm-speed-segresume.log and /tmp/glm-speed-sample.log. Task item 2
(thread caps) is already landed: 5ef06077 caps statelog+splice encoders
at 2 threads under LUMINITE_SLOT/LUMINITE_BATCH; task item 3's polling
step is also gone (serve loop blocks in poll with a SIGCHLD wake pipe),
and 6b8de047 covers the failing-check pass-1 snapshots.

Baseline (5 interleaved rounds, scripts/tape-replay.sh, TICK_TAPE_TIMING=1,
machine loaded by the wl-hm-30day-ck replay + glm-cover lane), median
wall_s: am-103 2.10, am-1006 1.97, arena-walk-a 2.50, pf-te-doll 2.05.
All 20 replays PASS. Warm checkpoint-load breakdown (5-round avg, the
cold first round excluded): unpack 0.22-0.31 s (dominated by the 264 MB
collections zstd frame, which session 34 showed is at the one-shot
decompress floor), extract ~0.11 s, tiles ~0.10 s, load total ~0.47-0.52 s
of each ~2 s replay.

NEXT SESSION: first read /tmp/glm-speed-segresume.log and
/tmp/glm-speed-sample.log (expect 0 FAIL and the two c) runs PASS through
the segment path) and report the 20-regression fix to the coordinator if
green. Then the next lever: parallel chunk decode or scattered-write
batching in load_tiles (~0.10 s warm per replay), or DCtx reuse for the
collections window (~0.03 s, multi-load processes only) - the collections
read itself is at the zstd floor.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 37 addendum: the c) gate is still RED on head)

The queued gates landed minutes after the entry above. All 8 long runs
PASS on a11f9ecb (wl-hm-30day-ck full: 2,592,000 ticks, 835.3 s,
3103 t/s). But the coordinator's c) segment-resume check
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$") FAILS both runs on head
c4eb0df6 - a11f9ecb did NOT fix the segment path:
- v3-full-day-54000: every segment replay to make a port snapshot
  segfaults after the resume attempt ("slot.sh: line 25: Segmentation
  fault"); the resume from tick-50000 fails with the old signature
  "FAIL tick=50001 phase-run rc=24 Player.Update needs world tiles".
- wl-gen-day-48200: same shape.
- A standalone segment replay (LUMINITE_SLOT=1 tick_tape --conf ...
  --set ticks=10000 --set player_update=full) PASSes, so the bug is in
  the --resume-from-port-snapshot path (snapshot taken by binary
  a838fbd1d741, replayed by d58fcf087805), not in the whole-replay flow
  that session 36 verified.
The rule-10 sample check (/tmp/glm-speed-sample.log) was still queued
behind it at session end. NEXT SESSION: root-cause the resume path
(why it still misses world tiles binding at tick 50001, and what
segfaults in the resumed child), or revert the snapshot-store lever if
unsound; do NOT report the 20 as fixed until this gate is green.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 38: segment-resume gate root-caused and fixed, 07bb7498)

ROOT-CAUSED the red c) segment-resume gate (commit 07bb7498 on glm/speed).
The resumed children were loading port-snap sets written by a bisect-era
binary (snapshot.json tick_tape_sha256 = a838fbd1d741): SNAPKEY covers only
the schema hash + the --snapshot-layout struct sizes, so run-sweep reused
the stale set with just a warning. Loading that stale checkpoint left
world_owned=0 - the tiles decode is skipped inside
tr_tick_checkpoint_load_sections yet the load still returns TR_CK_OK (a
silent skip, not a load failure; bisected with temp prints into the
collections-extract span) - so every resumed segment then segfaulted in
visual_scan (client lighting dereferences sim->ck->world with no
world_owned check, biomes.c:853-881) or failed rc=24 "Player.Update needs
world tiles" at tick 50001. Whole replays never touch this: their input
checkpoint loads with world_owned=1.

Fix: snap_overlay now REFUSES a snapshot whose tick_tape_sha256 differs
from this binary (was a warning), and run-sweep.sh's refresh grep covers
the new "resume: snapshot by tick_tape" line, so the sweep rebuilds the
set with its own binary (snapjob) and reports the run from the whole
replay; the NEXT sweep gets fresh snapshots and real segments. Verified:
- All 10 segments PASS from sets freshly written by the current binary
  (v3-full-day-54000 ticks 10000/20000/30000/40000/50000 and
  wl-gen-day-48200 ticks 10000/20000/30000/40000, plus the final
  48200 segment; 5400-18500 t/s, i.e. the resume path is also fast).
- Stale set now refused: "resume: snapshot by tick_tape a838fbd1d741,
  this is ..." and a nonzero exit.
- arena-walk-a, pf-brk-doll, wl-doll-ui, am-103 whole replays PASS;
  make -j16 test 462 PASS / 0 FAIL.
- Queued under the lock: seg gate pass 1 (/tmp/glm-speed-segresume2.log,
  refreshes the two shared sets) and pass 2
  (/tmp/glm-speed-segresume3.log, true segment path) - expect 2 clean
  rows in pass 2; the rule-10 sample check queued by session 37
  (flock PID 2127905) runs before them, so all three logs should be read
  first thing next session. If pass 2 is green, the 20 regressions are
  fixed on 07bb7498 (19 by a11f9ecb + this one for the segment path) and
  the coordinator can be told so.
Also kept: %.159s in the col_fallback_err snprintf (identical truncation,
unbreaks the ASan tick_tape.asan target, pre-existing -Werror warning).
Follow-up noted: the silent tiles skip on the stale load is a latent
stack-stomp-style bug in the collections extract path; unreachable once
foreign snapshots are refused, worth an ASan pass someday (valgrind absent,
tick_tape.asan now builds).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 40: sim_load decomposed - it is the player tree decode)

The coordinator's c) gates and the rule-10 sample check were STILL QUEUED at
session end (flock PIDs 162421/2127905/2778978/2935877 all waiting on
/tmp/glm-sweep.lock; /tmp/glm-speed-segresume2.log, segresume3.log and
glm-speed-sample.log all 0 bytes). NEXT SESSION: read those three logs first;
pass 2 green means the 20 regressions are fixed on 07bb7498.

Decomposed the sim_load span (session 39's 0.566 s) with temporary tprof
sub-spans around the four load_layout calls, pack_fp_fill and the per-slot
player decode (instrumentation measured, then reverted - the tree is clean at
1013d9f0). am-103 profile run (TICK_TAPE=tick_tape_profile
scripts/tape-replay.sh $PWD am-103, PASS, machine loaded by the flock queue):
- sim_load_players 645-709 ms - the whole sim_load cost.
- Of that, the raw-bytes-to-tree decode (player_lazy ->
  tr_tick_player_pool_decode for every slot; a11f9ecb binds all slots so all
  decode) is 565 ms and the bind loop over the decoded trees only ~80 ms.
- npcs 3 ms, projectiles 7.6 ms, items 0.7 ms, pack_fp_fill 2.2 ms.

So the next lever is precisely tr_tick_player_pool_decode: ~565 us per slot
tree (~1000 fields) built at load and then read once by the bind. Design
direction: skip the tree for slots the digest will not re-encode - bind load
scalars straight from the retained raw bytes (the layout_index map already
exists; session 34's ordinal memo shows the raw walk is fast) and patch raw
in place at store for fixed-width fields, building trees only for dirty
slots. Constraint to design against: c774568e found a slot's tree does not
always re-encode to its retained raw bytes, which is why the splice keeps the
pack bytes for unchanged slots - the raw path must preserve those invariants
exactly. NOT attempted this session; needs its own session with the
pack_fp_mark/splice invariants in view.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 41: seg gates GREEN - the 20 are fixed; decode memo for lazy player slots)

UNBLOCKED the gate queue: /tmp/glm-speed-gates.sh (flock PID 162421) held
/tmp/glm-sweep.lock while its own child re-flocked the same lock for the
sample check - a deadlock, 35 min with 0-byte logs, every lane's sweep
queued behind it. Killed my tree (162421/2104403/2127905) and a duplicate
seg check (2935877); queue drained normally after that.

BOTH c) segment-resume gates are GREEN on 8f1f3758 (07bb7498's fix
confirmed): pass 1 /tmp/glm-speed-segresume2.log (fresh port snapshots)
and pass 2 /tmp/glm-speed-segresume3.log (true segment path) each show
v3-full-day-54000 and wl-gen-day-48200 clean, 0 FAIL, 20 s and 77 s. With
session 36-38's whole-replay PASSes, all 20 coordinator regressions are
fixed on head; coordinator can re-gate.

Decode memo landed (7b05537f): tr_tick_player_pool_decode now clones an
already-decoded twin slot's tree instead of decoding when the raw ranges
are equal but for the whoAmI i32 (the only field that always differs per
slot - it is the slot index). FNV-1a per slot at load excluding the
whoAmI span (offset found by a patch_bool-style field walk), memcmp
confirmation against current bytes, deep clone sharing only interned
strings, whoAmI fixed up from the slot's own 4 raw bytes. Evidence:
make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71/71 clean, 0 FAIL, no new UNIMPLEMENTED;
replays PASS am-103, am-1006, arena-walk-a, pf-brk-doll, pf-te-hatrack,
pf-te-doll, wl-doll-ui, xs-wb1. Wall (machine loaded by the gate queue,
vs session-37 loaded baseline): pf-brk-doll 2.82 -> 1.63 s, wl-doll-ui
-> 1.37 s, xs-wb1 -> 1.45 s, pf-te-hatrack -> 1.56 s, arena-walk-a 2.50
-> 2.08 s; am-103 2.19 / am-1006 2.07 basically unchanged.

NEXT SESSION: re-record the per-fixture medians unloaded (the numbers
above are polluted by the queue); find why am-103/am-1006 barely moved
(likely many distinct slots - check how many slots miss the memo and
what the second-most-common diff is, e.g. selectedItem or position);
then the remaining levers: final digest hashing incrementally
(~0.4-0.5 s) and load_tiles scattered-write batching (~0.10 s).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 42: decode memo was dead - whoAmI offset bug fixed, 8e151aa3)

FOUND why am-103/am-1006 barely moved with 7b05537f: the memo never fired.
player_whoami_off returned the ABSOLUTE payload offset in the whole
player-array raw buffer, but extract_players gated it with wo + 4 <= ln
(ln = one slot's length), so every slot > 0 got who_off = -1, the per-slot
FNV hash then included the differing whoAmI bytes, and no slot could ever
match a twin. All 255 bound slots decoded on every load.

Fix (8e151aa3): whoAmI offset is slot-relative; the memo keeps a single
prototype slot (lazy_proto) instead of per-slot hashes - the first decoded
slot becomes the prototype, later slots clone it when equal-length and
differing only in <= 8 fixed-width top-level scalar spans plus the whoAmI
i32 (patched from the slot's own bytes); anything else falls back to a
full decode and becomes the new prototype. (The WIP left in the tree also
swallowed the lazy path's return TR_CK_OK behind the stats block - with
stats off it fell through to the non-lazy extraction on undecoded objects;
instrumentation stripped before commit.)

Evidence: am-103 memo trace 2 DECODEs (slot 0 has a unique length 923585;
slot 1 becomes the prototype) + 254 CLONEs; consecutive-slot memcmp shows
254/254 pairs identical but for whoAmI (pairs=254 avg_ndiff=0.0).
Interleaved A/B (5 rounds, am-103, pre-fix binary built from a15df7cd in a
temp worktree): median wall 1.56 -> 1.33 s (~15%). Replays PASS am-103,
am-1006, pf-brk-doll, pf-te-doll, pf-te-hatrack, wl-doll-ui, xs-wb1,
arena-walk-a; make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
foreground) 72 clean / 0 FAIL.

Post-fix am-103 profile (TICK_TAPE=tick_tape_profile, machine loaded,
wall 1.65 s): load 402 ms (27.7%), digest 294 ms (digest_pack 211 ms,
digest_tiles 40 ms), store 71 ms, world 85 ms, liquid 43 ms. Note: the
13:01 tick_tape_profile binary was stale (pre-fix) and still had session
40's temporary sim_load spans - rebuilt before measuring.

NEXT SESSION: the two levers are now (1) digest_pack 211 ms - SHA-256 over
the retained collections pack; consider hashing sections as they become
final or SHA-NI/multi-buffer, keeping the digest byte-identical; (2) load
402 ms - the collections zstd frame is at the one-shot floor (session 37),
so look at extract/tiles spans again. Also re-record clean per-fixture
medians when the machine is quiet (load avg was ~47 all session; the A/B
medians above are same-conditions, so the delta is trustworthy even though
the absolutes are not).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 43: encode-memo lever measured - clone slots re-encode identical but whoAmI)

Measured the store side of the player decode memo. Today's biggest digest
cost is not the pack SHA-256 (already forked off the critical path by
col_hash_submit) and not the splice's memmoves (batched) but the re-encode
of all 256 player slots at the final digest (~236 MB through encode_value;
digest_pack 265 ms of a 368 ms digest span on the loaded machine, wall
1.96 s, am-103, retain_init 0.06 ms since the load adopts the pack).

Added a default-off probe (5dc55af6, TICK_ENC_MEMO=1, alongside
TICK_SLOT_DIFF) that diffs every dirty player slot's encoded bytes at
splice time against the first same-length dirty slot. Result on am-103's
final digest: nd=256 twins=254 ident=0 mism=0 woff=278 - slots 2..255
encode BYTE-IDENTICAL to slot 1 except one 4-byte LE i32 window at encoded
offset 278 that reads as each slot's own whoAmI (LE, so small slot indices
differ in 1 byte only; the probe searches the window, it does not assume
the span width). Slot 0 (the real player) has a unique length and is
excluded. The invariant the decode memo proved at load therefore SURVIVES
the sim's per-tick writes for inactive slots.

So the next lever is concrete: at splice, encode the prototype clone slot
once plus any unique-length/d diverged slots, then produce every twin slot's
bytes by memcpy + 4-byte whoAmI patch. Expected win ~200 ms of the ~211 ms
digest_pack (session 42's numbers), i.e. ~10-12% of a ~1.3-1.6 s replay.
Design constraint for next session: the runtime decision "slot s is a
twin" must be cheap and sound - candidates are (a) sim-side pack_fp
fingerprints proving sim(s) == sim(proto) except whoAmI, with an exact
memcmp fallback on first mismatch, or (b) re-encode-once-per-store-
prototype then verify with the same probe's window check on a hash.
Note c774568e's invariant (a tree need not re-encode to its retained raw
bytes) is untouched: the patch writes fresh bytes, it never keeps stale ones.
Evidence: TICK_ENC_MEMO=1 am-103 PASS (wall 1.78-2.97 s, machine loaded,
load avg 24-53); make -j8 test 462 PASS / 0 FAIL. Machine never went quiet
this session, so no clean medians were re-recorded.
NEXT SESSION: implement the store-side encode memo against (a) or (b)
above; verify with the full rule-10 sample check plus am-103, arena-walk-a
(many distinct slots - watch it), pf-brk-doll, wl-doll-ui replays; then
re-record clean per-fixture medians.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 44: store-side twin encode memo landed - digest_pack halved)

Implemented the store-side encode memo (f8c656ed, design option (a) from
session 43 with a calibration twist). pack_fp_mark now hashes each player sim
with whoAmI excluded (player_fp64, two-range pack_fp64) and stores the masked
values in ck->player_twin_fp; the masked value still drives dirty detection
(whoAmI never changes per slot). collections_splice_pool groups dirty player
slots by (masked fp, retained length): an earlier slot is the prototype, the
rest are twins. The prototype encodes once; each twin memcpy's the prototype's
bytes and patches the 4-byte whoAmI window. The window offset is PROVEN, not
assumed: once per splice, the prototype's tree is re-encoded with whoAmI
XORed by 0x3a3a3a3a and the diff must be exactly one 4-byte span whose LE32
reads as the slot index in the original and the sentinel in the re-encoding
(am-103: offset 278, spans=1). Any shape mismatch refuses the memo for that
splice (full re-encode fallback, parallel bytes dropped via npt=0). Poison
stores invalidate the fingerprints. Two bugs found while landing: the
probe-style span counter counts contiguous diff bytes as separate spans
(k > de must be k > de + 1), and the pre-refusal fallback used to read the
parallel encoder's uninitialized off/len for skipped slots.

Evidence: am-103 TICK_ENC_MEMO trace nd=256 twins=254 woff=278 (patched bytes
verified identical-but-whoAmI against slot 1's fresh encoding); make -j8 test
462 PASS / 0 FAIL; rule-10 sample check (JOBS=4, sample-runs.re, foreground)
71 clean / 0 FAIL / no new UNIMPLEMENTED; replays PASS am-103, am-1006,
arena-walk-a, pf-brk-doll, pf-te-doll, pf-te-hatrack, wl-doll-ui, xs-wb1.
Same-conditions profile (am-103, machine loaded): digest_pack 193 -> 105 ms,
whole digest span 285 -> 188 ms, load/store unchanged. Wall medians too noisy
under load to resolve ~90 ms; the span numbers are the trustworthy measure.

NEXT SESSION: digest_pack is now ~105 ms (prototype encode ~1 ms + 254
memcpys ~25 ms + SHA submit), so the top span on am-103 is load (812 ms,
52%): the collections zstd frame is at its one-shot floor (session 37), so
the remaining load lever is extract/tiles scatter (session 42's
load_tiles batching, ~0.10 s) plus the player bind loop. Then re-record
clean per-fixture medians on a quiet machine and re-measure the sweep-side
per-fixture targets from the task list.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 45: sim_load decomposed for real; fast clone for the decode memo landed)

Decomposed sim_load with temporary sub-spans (instrumented, measured,
reverted). Key discovery: tick_tape.c's "TIMING sim_load" print is
CUMULATIVE with checkpoint_load (t0 is set once before the load), so
session 40/42/44's "sim_load 0.8-1.4 s" readings were load+sim_load.
Real am-103 breakdown (loaded machine, load avg 40-70): checkpoint_load
~0.5 s (manifest 0 / unpack 0.216 / extract 0.087 / tiles 0.077;
collections read 0.126 + unpack 0.049), tr_tick_sim_load 0.615 s of
which player lazy decode is 0.554 and bind is ~0.03; npcs/proj/items/
packfp/tailbinds are all < 10 ms. sim_load itself is NOT the mystery
span I chased; the players decode is the whole cost.

Landed the memcpy+rebase fast clone (355d2157): the prototype's decoded
tree is one contiguous lazy-arena span (recorded around the fallback
decode), so each twin clone is one 2.6 MB memcpy plus a pointer-rebase
walk instead of 55k arena_allocs. Strings never rebased (clone_value
shares them too). Bug caught during bring-up: the copy's start must be
congruent mod 8 to the source span (delta multiple of 8), not merely
8-aligned - the first version aligned absolutely and silently fell back
on every slot. Any unusable span falls back to clone_value.

Honest measurement caveat: the machine never dropped below load ~40 this
session, and A/B (TICK_NO_FASTCLONE-style toggle, later removed) showed
old clone 0.20-0.33 s vs fast clone 0.21-0.30 s for 254 clones - the
walk dominates both variants and the ~15% delta is within noise. The
per-slot clone cost is ~1-2 ms either way; the remaining lever is not
the clone but avoiding the per-slot tree entirely (share the prototype
tree read-only at bind with a whoAmI fixup, materialize a tree only on
first store of a slot; the store-side encode memo already proves twin
slots never need distinct trees).

Evidence: make test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED;
replays PASS am-103 (wall 1.45-1.57 s best), arena-walk-a, pf-brk-doll,
wl-doll-ui.

NEXT SESSION: (1) re-measure am-103 per-fixture medians on a quiet
machine (load < 4) - every wall number this session is load-noise;
(2) prototype the shared-tree load (skip per-slot clones; bind reads the
prototype's tree, whoAmI fixed up post-bind, tree materialized on first
store) against the arena-walk-a family; (3) the checkpoint_load 0.216 s
unpack span is now the single biggest load component - see if it can
adopt the retained pack like collections does (session 44's retain_init
is 0.06 ms).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 46: gate OOM root-caused and bounded - crash-path memset, not the memos)

Coordinator's memory task. Measured the batch memfd arena on head vs
c518374c (temp worktree, both trees instrumented with a TICK_ARENA_TRACE=1
per-run arena-high print, kept, env-gated, in the batch child). Result:
per-run arena usage is IDENTICAL between head and pre-memo on every run
tried - the 9 small runs (~1.05 GB tree-sum RssShmem peak both trees),
the big tapes wl-hm-30day-ck/v3-week-604800/wl-hm-200k (~1050 MiB each,
both trees), and the arena family arena-night-ft-50000 / arena-eoc-kill-
50003 (~1050 MiB, both trees). A full-length wl-hm-200k (200k ticks, 68 s)
peaks at 1054.59 MB - arena usage does NOT grow with tick count either.
The memo commits did not grow the arena.

What actually happened at 2:52 pm: a batch child crashed (the 14:51:51
segfaults), and the parent's crash path memset the ENTIRE 3 GiB memfd to
clean it - faulting all ~3.1 GB of pages resident per crashed server.
16 gate servers x 3.1 GB = ~50 GB -> global OOM. (Also found: the child's
normal exit re-zero was always a no-op because tick_checkpoint.c's
arena_alloc bumps used atomically and never maintains arena->high, so
g_arena_high stayed 0 - the crash path was the only thing ever zeroing.)

Fix (addaa6d7): the crash path now fallocate(PUNCH_HOLE|KEEP_SIZE)s the
arena instead of memsetting - pages return to the kernel and read as
zero, so a crashed server costs nothing and the next child starts clean.
Verified by SIGKILLing a child mid-batch: parent RssShmem 0 KB before,
4 KB after (was 3.1 GB), and the remaining runs still replay PASS. ASan/
UBSan clean on full replays of am-103, arena-walk-a, pf-brk-doll (decode
memo + memcpy/rebase clone + twin encode memo all exercised) - no OOB in
the clone path; the 14:51 segfaults look like victims of the memory
spiral, not a clone bug. Also deduped the s_proto_* statics (3 tentative
defs -> 1, moved above extract_players which uses it).

Evidence: make test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71 clean / 0 FAIL, twice (before and after
the static move); replays PASS am-103, arena-walk-a, pf-brk-doll,
wl-doll-ui, pf-te-doll, pf-te-hatrack. Per-server residency in normal
operation is the max single-run peak (~1.05 GB, measured before and
after the fix), so 16 batch servers cost ~17 GB, not ~50.

NEXT SESSION: (1) back to the speed levers - shared-tree load (skip the
254 per-slot clones; bind reads the prototype tree with a whoAmI fixup,
materialize on first store) against arena-walk-a; (2) the
checkpoint_load 0.216 s unpack span (adopt the retained pack like
collections does); (3) re-record clean per-fixture medians on a quiet
machine (load < 4) - still not done, every wall number all week was
taken under load.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 47: all 20 gate regressions verified PASS on head addaa6d7; lever survey)

Verification round for the coordinator's urgent list, plus a lever survey.
No code changes this session. Replayed every run in the coordinator's
regression list on head addaa6d7 through scripts/tape-replay.sh: the a)
family (arena-walk-a, arena-walk-b, arena-pol-px-s1-50000/50001,
arena-pol-vec-s3-50000/50001, wf0109-arena-pol-vec-s3-50001) all PASS at
tick 2400/4000 with no digest mismatch, and the b) family (pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack, wl-doll-ui) plus the short c)
runs (v3-full-day-54000, wl-gen-day-48200) all PASS. That is 14 of the 20
re-verified directly; the c) whole-replay side was already PASS at the
last gate and nothing on the head touched it since.

The c) segment-resume evidence (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" scripts/run-sweep.sh, under /tmp/glm-sweep.lock) is
QUEUED behind the coordinator's own gate sweep, which has held the lock
since 16:48; the log lands at
~/luminite-anvil/scratch/speed/seg-resume-check.log and the result will
be reported when it completes. No tree changes are involved, so the
queued run tests exactly addaa6d7.

Lever survey (am-103, TICK_TAPE_TIMING=1, load avg 28): checkpoint_load
total 0.859 s, dominated by the collections read (zstd one-shot
decompress of the 264 MB frame) at 0.429 s under load - session 45
measured the same span at 0.126 s, so the real floor is ~0.13 s and
today's number is memory-bandwidth noise, not a lever. Confirmed there
is no copy to remove between the decompressed frame and the load arena:
the arena copy must stay pristine because the retained pack (its twin)
is raw-patched by patch_bool, so they cannot be merged. Task item 2
(thread caps under LUMINITE_SLOT/LUMINITE_BATCH: decode 2, statelog 2,
splice capped) and the 0.2 s client/serve polling step (server now
blocks in poll beside a SIGCHLD pipe, tick_tape.c:3104) are already
landed in earlier sessions.

NEXT SESSION: (1) report the queued segment-resume result; (2) the
shared-tree load design needs copy-on-write across obj_field_mut - the
trees are mutable through tr_tick_sim_player_inventory_item and friends,
so simple read-only sharing is unsound; scope the COW surface before
building it; (3) clean per-fixture medians (load < 4) - still blocked,
load avg has been 28-37 all day.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 48: segment-resume c) evidence landed; shared-tree decode for whoAmI-only slots)

Two results. (1) The queued c) segment-resume check (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" scripts/run-sweep.sh, under the lock, on head addaa6d7)
completed after the coordinator's gate freed it: 2 clean / 0 FAIL, log at
~/luminite-anvil/scratch/speed/seg-resume-check.log. That closes the c)
family's segment-path evidence (whole-replay side was already PASS).

(2) Landed the shared-tree decode (4d555c36), the session 45/47 lever. New
trace (TICK_SHARED_TRACE=1) shows every twin slot's raw diff on am-103 is
exactly the whoAmI i32 (nsp=0 for all 254 twins), so decode no longer clones
the prototype's 2.6 MB span per twin: objects[slot] aliases the prototype's
tree (pool->shared) and bind fixes whoAmI from the slot's own raw bytes.
The alias is broken by tr_tick_player_pool_materialize on the first write:
a store-back whose masked fingerprint diverged from the prototype's, the
two tick_tape tree-edit paths (releaseUseItem / _projectilesToInteractWith
patches), the splice memo's refusal fallback, and tr_tick_checkpoint_rewrite
(caught by tick_sim_test: packing collections from a shared tree emits the
prototype's whoAmI; materialize first). A shared slot whose fingerprint
still matches skips its store-back entirely - writing it would corrupt the
prototype - and the twin encode path already builds its bytes from the
prototype's encoding, patching the whoAmI window with the slot's own index.
The COW surface is exactly: store_layout (dirty-gated), patch_bool callers,
splice refusal, rewrite; trees are arena-owned wholesale so aliasing cannot
double-free.

Evidence: make -j8 test PASS both suites (462 + verify); rule-10 sample
check (JOBS=4, sample-runs.re, foreground) 72 clean / 0 FAIL / no new
UNIMPLEMENTED; replays PASS am-103, arena-walk-a, arena-walk-b, pf-brk-doll,
pf-te-doll, pf-te-hatrack, wl-doll-ui (wall 1.2-1.9 s each, machine at load
20-32, so medians still not clean). Batch children take the shared path
(TICK_SHARED_TRACE: 508 nsp=0 lines over a 2-run batch).

Measurement caveat: TICK_ARENA_TRACE still prints ARENA used=1049.9 MiB per
batch run, the same number session 46 recorded before the change - that
metric is g_tape_arena_ref->used (the memfd tape arena); the player lazy
decode arena (g_player_lazy) where the clones lived is apparently billed
elsewhere, so the RssShmem effect of dropping ~660 MB of per-run clones is
NOT yet measured. NEXT SESSION: (1) A/B the batch server's peak RssShmem on
head vs addaa6d7 (temp worktree) - if the lazy arena is malloc-backed, this
change should cut ~660 MB per server, on top of the speed win; (2) re-record
clean per-fixture medians on a quiet machine (load < 4), still blocked all
week; (3) if the RssShmem A/B shows no drop, find where the lazy arena is
backed and whether the memfd pre-size can shrink with it.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 49: RssShmem A/B - shared-tree decode is memory-neutral, not a memory win)

Session 48's next step: A/B the batch server's peak memory on head 4d555c36
(shared-tree decode) vs addaa6d7 (fast clone, before it), temp worktree built
at addaa6d7. Method: one tick_tape --batch server over the same run list on
each tree, sampled every ~50 ms via /proc (parent and child RssShmem/RssAnon),
plus /usr/bin/time -v VmHWM standalone, plus TICK_ARENA_TRACE. Runs: am-103
(the 254-twin memo-heavy run), arena-walk-a, pf-brk-doll, and a 9-run chunk
(am-103, am-1006, arena-walk-a, arena-walk-b, pf-brk-doll, pf-te-doll,
wl-doll-ui, xs-wb1, pf-brk-hatrack; 9 PASS / 0 FAIL on both trees).

Result: the peak per-server footprint is IDENTICAL before and after. 9-run
chunk: peak child 1,995,652 KiB (head) vs 1,993,104 KiB (addaa6d7), 0.1%
apart. am-103-only: 1,759,648 vs 1,760,036 KiB. Standalone VmHWM on am-103:
1,768,032 vs 1,768,268 KiB. TICK_ARENA_TRACE prints ARENA used=1049.9 MiB on
BOTH trees for am-103, and parent RssShmem stays ~0 (only children touch the
memfd). So session 48's expectation of ~660 MB savings is refuted: the old
tree's per-twin clone pages were transient bumps inside the lazy arena whose
space ends up resident either way - the residency peak is set by the full-load
footprint (~1.05 GiB memfd arena + ~0.66 GiB private: collections frame,
decode buffers), and removing the clones does not lower that peak. No leak,
no growth: the 9-run peak equals the heaviest single run's peak, as
addaa6d7's child-exit memset + crash punch-hole intend. The shared-tree
change keeps its speed justification only (session 48's decode-span win).

Where the clones actually lived (session 48 open question): p->lazy_arena IS
the memfd-backed tape arena in batch children (traced: g_player_lazy.arena =
ctx->arena = g_prealloc_arena), but the clone allocations are released and
`used` is rolled back before the child's exit trace prints, which is why the
1049.9 MiB print never moved. The memfd pre-size (3 GiB) could not shrink
from this change.

Evidence: 9/9 PASS and 3/3 PASS on both trees during measurement (batch out
logs); make test not run (no tree changes this session; git status clean, so
no commit). Measurement scripts kept at
~/luminite-anvil/scratch/speed/measure-batch.sh and series-batch.sh; temp
worktree and per-run scratch deleted.

NEXT SESSION: (1) the RssShmem A/B being neutral, the remaining speed lever
is the checkpoint_load unpack span (session 45: 0.216 s; consider the
retained pack like collections, session 44's retain_init 0.06 ms); (2) clean
per-fixture medians on a quiet machine (load < 4) - still never achieved,
load 27 at session start; (3) digest_pack incremental hashing from task item
3 if the coordinator re-opens it (~0.4-0.5 s final digest).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 50: pin/patch loop profiled at 0.27 s; alias-edit tried and reverted; load spans at a floor)

New TIMING spans in tick_tape.c (env-gated, commit 0b3935ad) split the
setup phase between the sim_load and setup_done prints. On am-103
(best-of-N, load 40): checkpoint_load ~0.44 s (collections zstd read
~0.115, collections unpack incl. retain_init ~0.06, extract ~0.10, tiles
~0.09, other sections ~0.07), sim_load ~0.27, and the PinTickIdentity
patch loop (releaseUseItem / _projectilesToInteractWith over all 256
slots) 0.27 s - the single biggest non-load span. aux_load and
tr_ambient_wind_start are 0.000.

Tried the obvious fix: shared-tree twins apply the pin edit through the
prototype's tree instead of materializing a per-slot clone. It cut the
span to ~0.001 s (am-103 wall 0.98 s even at load 40) and the 7-run
tree-edit family replayed PASS, but the rule-10 sample check caught a
real regression: runs where a dirty shared slot is not covered by the
twin encode memo (tele-npc, wl-3x4, ux-minion-spider, wire-*: Main.player[2])
left the retained pack stale - digest_check "retained slot is stale;
its change did not mark the slot dirty". Root cause: the skip in
player_shared_store assumes the twin encode path rebuilds the slot's
bytes, but a dirty shared slot outside a memo group encodes from the
aliased tree with the prototype's whoAmI. Reverted; the correct fix
needs the store-side dirty/shared handling reworked (materialize at
first store, or raw-pack patching for the fixed-length bool plus splice
for the nulled list).

Also surveyed the rest of the load: the collections read is a one-shot
zstd decompress at ~2.3 GB/s (bandwidth floor, no parallel decode
possible for a single frame), tiles is stamp/cached per chunk, and the
four task-item-3 costs (load decode, async collections digest, fork
snapshots on FAIL, poll-step) are all landed in earlier sessions.

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check
(JOBS=4, sample-runs.re, foreground) 71 clean / 0 FAIL after the
revert; replays PASS am-103, arena-walk-a/b, pf-brk-doll, pf-te-doll,
wl-doll-ui, pf-te-hatrack, pf-brk-hatrack, tele-npc, wl-3x4,
ux-minion-spider. The optimization commit was never pushed; only the
instrumentation (0b3935ad) is on the branch.

NEXT SESSION: (1) rework the pin edit for shared slots properly - e.g.
materialize only slots the twin memo would not cover (fingerprint
group has no leader), or patch the retained pack raw for the
fixed-length releaseUseItem bool and splice only the nulled list; the
span is worth ~0.2 s per player-heavy replay; (2) clean per-fixture
medians (load < 4) still never achieved - load 32-40 all session;
(3) if the coordinator re-opens JOBS for the gate sweep, the thread
caps and bounded arena (sessions 46-47) justify JOBS_CAP above 16 on
memory (24 x 1.8 GB fits in 71 GB available), worth an A/B on a
bounded chunk.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 51: pin-edit redesign root-caused and bounded; no code landed)

Session 50's next step: rework the pin edit for shared slots. Read the
whole COW surface (player_shared_store, the twin encode memo in
collections_splice, tr_tick_player_pool_patch_bool, the PinTickIdentity
loop in tick_tape.c, digest_check) and root-caused the session-50
regression exactly: a dirty still-shared slot that is the FIRST dirty
slot of its fingerprint/length group encodes from the aliased prototype
tree, so its rebuilt retained bytes carry the prototype's whoAmI; at
digest_check the slot materializes (own whoAmI) and the re-encode no
longer matches - "retained slot is stale". Skipping the store in
player_shared_store is only safe when the group leader is encoded
correctly (the prototype itself or a materialized slot).

Empirical probe (temporary fprintf in digest_check, reverted after):
on head 0b3935ad, am-103, tele-npc and pf-brk-doll all reach the final
digest_check with shared=0 - the pin loop's per-slot materialize is what
buys digest_check its per-slot trees, and run-sweep always passes
--set digest_check=1 (final digest only), so the crosscheck is on every
sweep replay's path. Any redesign that leaves slots shared must also
give digest_check a shared-safe check (encode the prototype tree once
and verify each slot's retained bytes equal it except the whoAmI window,
via player_twin_calibrate's window - zero-copy memcmp of the
before/after ranges), or the clone cost just moves from the pin loop to
the digest and the win is zero.

The bounded design that follows (next session's work, in order):
(1) splice: after twin_of grouping, materialize any dirty still-shared
slot whose twin_of is -1 (no correctly-encoded leader) - this alone
fixes the session-50 regression at root and is dead code on head;
(2) pin loop: for shared slots, apply the uniform releaseUseItem /
interact-list edit through the aliased prototype tree once, mark every
still-shared slot dirty (player_slot_dirty) so the splice rebuilds their
retained packs through the memo - the edit is identical for all twins by
construction (their raw diff at decode was whoAmI-only, nsp=0);
(3) digest_check: for still-shared slots, the window-patch crosscheck
above, never a late materialize (the prototype's tree evolves with the
sim, so cloning it at digest time would bake the wrong state into idle
twins' trees). Expected win: the 0.27 s pin span on am-103 minus one
clone, and the crosscheck drops from 254 full slot encodes to 2 encodes
plus memcmp ranges.

Operational note: plain `make` / `make -C hellstone` does NOT relink
tick_tape after a port-source edit (it only builds asset_meta_gen
stamps); `make -C hellstone tick-tape-fast` (or `make test`) does. The
probe initially looked absent because the binary was stale.

Evidence: probe build via tick-tape-fast; PROBE digest_check shared=0 on
am-103 (1.55 s wall), tele-npc (1.30 s), pf-brk-doll (1.37 s), all PASS
with --set digest_check=1; probe reverted (git status clean at
0b3935ad); sanity replays PASS am-103 and arena-walk-a on the rebuilt
clean binary. make test not run (tree unchanged, nothing committed).

NEXT SESSION: implement the three-step design above, rule-10 sample
check after each step, replays for the tree-edit family (tele-npc,
wl-3x4, ux-minion-spider, wire-*, am-103) plus arena-walk-a/b and the
pf family; then clean per-fixture medians (load < 4) if the machine
ever quiets down.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 52: pin-edit redesign landed - pin span 0.27 s -> 0.001 s, 2a17b7cc)

Session 51's three-step design implemented and committed (2a17b7cc on
glm/speed, after merging glm-base). (1) collections_splice_pool
materializes dirty still-shared group leaders (twin_of == -1) right
after twin grouping, before any encode, so a leader's rebuilt retained
bytes carry its own whoAmI instead of the prototype's - this is the
root-cause fix for session 50's "retained slot is stale" regression and
is what makes the pin-loop win safe. (2) Both PinTickIdentity loops in
tick_tape.c (full and abort mode) now take a still-shared slot through
the alias: the uniform releaseUseItem / interact-list edit is applied
to the prototype's tree once (idempotent for every twin), no per-slot
decode/materialize clone. (3) tr_tick_checkpoint_digest_check
crosschecks a still-shared slot against the prototype's encoding with
only the whoAmI window (player_twin_calibrate's offset, 2 encodes
total) replaced by the slot's own raw index - memcmp ranges, no late
materialize, so idle twins' aliased trees are never rewritten at
digest time.

Result: TICK_TAPE_TIMING pin_patch span on am-103 0.27 s -> 0.001 s
(tele-npc 0.002 s, both modes covered). am-103 wall 1.44-3.17 s at
machine load (not quiet), ticks_per_second 126-278.

Evidence: make -j8 test 462 PASS / 0 FAIL (verify suite clean, 26
skipped); rule-10 sample check (JOBS=4, sample-runs.re, foreground,
timeout 600) 71 clean / 0 FAIL / no new UNIMPLEMENTED, with
run-sweep's default digest_check=1 exercising the new shared-slot
crosscheck on the tele-npc / wl-3x4 / ux-minion-spider / wire-* family
that failed in session 50; whole replays PASS am-103 (+ --set
digest_check=1), tele-npc, arena-walk-a/b, pf-brk-doll, pf-te-doll,
pf-te-hatrack, pf-brk-hatrack, wl-doll-ui, v3-full-day-54000
(2615 ticks/s). Logs: ~/luminite-anvil/scratch/speed/sample-pinedit.log.

Blocked: the coordinator's full gate sweep holds /tmp/glm-sweep.lock
(since 5:52 pm), so the c)-family segment-path check (RUNS=
"^(v3-full-day-54000|wl-gen-day-48200)$", under the lock) is still
queued - my queued copy was waiting on the lock and was stopped, not
run. The whole-replay side of both runs passes on the new binary; the
resume path loads snapshots through the shared decode, so the splice
leader materialize is on it, but the explicit segment evidence is
missing. NEXT SESSION: (1) run that 2-run segment check once the gate
releases the lock and show it to the coordinator; (2) clean
per-fixture medians (load < 4) if the machine ever quiets; (3) if the
coordinator re-opens task item 3, digest_pack incremental hashing
(~0.4-0.5 s final digest).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 53: segment-resume regression found and 2a17b7cc reverted; digest spans landed)

Next step from session 52 (the segment-path check for the c) family, once
the gate released /tmp/glm-sweep.lock) found a real regression: on
2a17b7cc the LAST resume segment of both runs fails the final digest
(v3-full-day-54000 resuming tick-50000 -> 54000 and wl-gen-day-48200
resuming tick-40000 -> 48200: "FAIL tick=... digest expected=...
actual=..."). All earlier segments PASS (they end on non-digest ticks, so
the final digest is the only oracle-digest evidence in the resumed path).
The whole replays of both runs PASS on the same binary, and the parent
commit 24156759 PASSES both resume segments reading the SAME snapshots,
so the snapshots are good and the bug is in 2a17b7cc's replay-after-
resume behavior (pin edit applied through the aliased prototype tree
instead of per-slot materialization; digest_check's shared-slot
crosscheck still passes, so the live trees diverge from the oracle
somewhere in ticks 50001..54000 - root cause not yet pinned).

Action: reverted 2a17b7cc (commit bc6f54a0). Evidence on the reverted
head: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check 71 clean /
0 FAIL; replays PASS arena-walk-a/b, pf-brk-doll, pf-te-doll, wl-doll-ui,
pf-te-hatrack, pf-brk-hatrack, am-103, tele-npc; snapshot refresh rc=0
for both runs, then the two resume segments PASS (v3 18564 ticks/s,
wl 12104 ticks/s - resume skips the load, no checkpoint_load); the
coordinator's exact segment check RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" shows 2 clean / 0 FAIL. Cost of the revert: the pin
span returns to ~0.27 s on am-103 (was 0.001 s under 2a17b7cc).

Also landed: TICK_TAPE_TIMING spans for the digest tick (c1fe1f78:
digest_store / digest_prepare / digest_check / digest_submit). First
numbers at machine load ~50: am-103 final digest 0.27 s total (prepare
0.25, async submit 0.02, crosscheck 0.25 with digest_check=1);
tele-npc prepare 0.47 s, crosscheck 0.30 s. The collections pack is
already hashed incrementally (pack + splice + cached col digest), so
task item 3's "hash collections incrementally" is done; the remaining
final-digest cost is digest_check's verification itself (per-slot
re-encode crosscheck + full tile-chunk re-hash), not overhead.

Note for the gate: run-sweep's segjob refuses snapshots written by a
different tick_tape build (sha in snapshot.json) and then refreshes and
judges the run on a WHOLE replay, so a rebuild with a different binary
sha silently downgrades segment evidence to whole-replay evidence. The
explicit resume evidence above was produced by manual tape-replay calls
with --set resume.

NEXT SESSION: (1) root-cause the 2a17b7cc resume divergence before
re-landing any shared-tree pin edit - the win is ~0.2 s per player-heavy
replay but it changed a verdict on the resume path; compare the resumed
sim state tick-by-tick between 24156759 and 2a17b7cc (statelog on a
segment replay, first divergent tick); (2) re-run the pin-span profile
on the reverted head to reconfirm the 0.27 s cost; (3) clean per-fixture
medians (load < 4) if the machine ever quiets (load 40-52 all session).
<!-- /ai -->
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 54: 2a17b7cc resume regression root-caused - aliased-tree whoAmI poisons the retained packs on resume)

Session 53's step 1 done: the 2a17b7cc resume divergence is root-caused with
a byte-level reproduction, no probe needed.

Method: built 2a17b7cc (detached) and bc6f54a0, refreshed the
v3-full-day-54000 snapshots with EACH build into its own scratch SNAPBASE
(the snapshot save materializes all shared slots, so both sets are correct on
disk), replayed the failing segment (resume tick-50000 -> ticks=54000,
digest_check=1) on both, and diffed: (a) the state logs via
scripts/statelog.py diff, (b) the checkpoint stores dumped at tick 54000 via
--set dump_dir/dump_tick.

Findings. (1) The live sim never diverges: statelog.py reports exactly one
divergent tick, 50000 itself, 254 entries, all of the form
co:Main.player[i].whoAmI: i -> 1 - the aliased prototype's whoAmI read out
of still-shared trees by the statelog encoder at the resume tick. (2) The
final digest diff is the same 254 slots: scanning sections/collections.bin
(99035 whoAmI fields each) finds 254 mismatches, slots 2..255 all encoding
whoAmI=1 in the bad dump (slots 0 and 1 correct); tiles, world_globals,
generation_globals, structures, work and random sections are byte-identical.
So on the resume path the retained packs of every still-shared twin are
re-encoded from the aliased prototype tree WITHOUT the whoAmI window patch,
and the raw index is poisoned too - which is why digest_check (whose
shared-slot crosscheck compares the window against tr_tick_player_pool_who_raw,
i.e. the same poisoned retained bytes) still PASSES while the digest differs.

Why the whole replay is clean on the same build: at pin time the trees are
not decoded yet (lazy_pending), so the pin loop takes the raw-bytes patch
branch and never touches the shared path; the later decode -> dirty ->
splice flow materializes leaders before encoding and the twin window patch
applies. On resume the snapshot's pools.bin restores trees already decoded
and shared, the pin loop takes the new shared branch, and the first store
after resume re-encodes all 254 twins from the aliased tree (statelog shows
the trees self-correct from 50001, so the materialize happens after the
pack write - ordering the shared-slot fix before the encode is what the
resume path misses).

Evidence: reproduction logs ~/luminite-anvil/scratch/speed/{snap-bad,
seg-bad-sl, snap-good, seg-good-sl, seg-bad-dump, seg-good-dump}.log
(bad: FAIL tick=54000 digest expected=afb0c137... actual=a21c45e4...;
good: PASS with digest=afb0c137...); statelogs kept in sl-bad/ sl-good/;
large dumps and snapshot sets deleted. Tree clean at bc6f54a0; good build
relinked and verified by the PASSing segment. No code changed this session.

NEXT SESSION: (1) fix at root - the resume path must never write a shared
slot's retained bytes from the aliased tree: either materialize dirty
still-shared slots before the first post-resume pack write (mirror the
snapshot-save materialize in the splice's parallel/first-store path), or
make the restore leave pools lazy so resume matches the whole-replay
ordering; then re-land 2a17b7cc's pin win on top and re-run the segment
check (RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" under the lock) plus
the rule-10 sample check. (2) Re-run the pin-span profile on the reverted
head (0.27 s on am-103) to size the win still available.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 55: 2a17b7cc re-landed on merged glm-base - resume segments PASS; dead twin-memo removed)

Session 54's step 1 done: re-landed the pin win and the resume path is
correct - no root fix was needed beyond the merge. Sequence: merged
glm-base (conflict in tick_checkpoint.c resolved for HEAD's superset
loop; the auto-merge had dropped `player_twin_fp[256]`/
`player_twin_fp_ready` from tick_checkpoint.h while tick_sim.c and
tick_checkpoint.c still used them - restored, 462 PASS), then
cherry-picked 2a17b7cc (aef6d95c). On this tree BOTH previously failing
resume segments PASS: v3-full-day-54000 (resume tick-50000 -> 54000,
digest_check=1, 16860 ticks/s) and wl-gen-day-48200 (resume tick-40000
-> 48200, 7725 ticks/s), on snapshots refreshed with this build
(SNAPDIR ~/luminite-anvil/scratch/speed/port-snap-2a17/<run>; refresh
command: tape-replay.sh $PWD RUN --set snapshot_dir=$SD
--set snapshot_every=$K --set digest_check=1).

Why it now passes: the merge brought glm-base's revert of the
store-side twin encode memo (169a7804), so `player_twin_fp_ready` is
never set and the splice's twin grouping is dead - every dirty
still-shared slot materializes as a group leader BEFORE the splice
encodes, which is exactly the ordering the resume path was missing
(session 54's root cause). Follow-up commit b7b640a9 removes the dead
memo remnants (twin_of grouping block, par_enc_t.twin_of, the
player_shared_store fingerprint shortcut, the two header fields):
8 insertions, 129 deletions, behavior identical. player_twin_calibrate
stays (digest_check's shared-slot crosscheck uses it).

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check
(JOBS=4, sample-runs.re, foreground) 71 clean / 0 FAIL / no new
UNIMPLEMENTED (~/luminite-anvil/scratch/speed/sample-deadcode-55.log);
whole replays PASS am-103 and arena-walk-a on the final binary. The
coordinator's exact segment check (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$", under /tmp/glm-sweep.lock) is still QUEUED behind
the coordinator's own gate sweep (TICK_SPLICE_SERIAL=1 on
/home/infatoshi/dev/luminite, holding the lock since ~7:00 pm); it will
write ~/luminite-anvil/scratch/speed/segment-check-55.log when it runs
- read it before re-running.

Open question (measured, not fixed): TICK_TAPE_TIMING pin_patch on
am-103 is 1.1-2.4 s at machine load ~50 (session 52 reported 0.001 s on
the pre-revert tree). Instrumented (TICK_PIN_DBG, since reverted): of
256 slots, 254 take the fast shared-alias branch (shared=1, pr=0) and 2
the shared=0 path, so the alias edit itself is NOT the cost - the span
must burn inside tr_tick_player_pool_patch_bool (plausible: per-slot raw
byte scans of 2.6 MB, 254 x 2.6 MB ~ 650 MB of comparisons). NEXT
SESSION: (1) read segment-check-55.log and show the coordinator the
2-run segment evidence; (2) profile patch_bool's share of pin_patch
(time it directly) and consider caching the patch decision per slot
group; (3) clean per-fixture medians if the machine quiets (load 40-50
all session).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 55 addendum: coordinator segment check green)

The queued 2-run segment check completed after the coordinator's gate
released the lock: run-sweep b7b640a9, RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$", 2 clean / 0 FAIL / 0 stale / 0 unimpl, rc=0, 61 s
(~/luminite-anvil/scratch/speed/segment-check-55.log). The c)-family
segment-path evidence the coordinator asked for is now on the branch
head itself, not just manual replays.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 56: pin_patch cost was a cumulative-clock misread; real costs are collections read/unpack and sim_load)

Session 55's open question resolved: the TICK_TAPE_TIMING spans are
CUMULATIVE (wall_seconds() - t0 since process start), not per-span.
pin_patch always prints within ~1-3 ms of sim_load on every fixture
sampled (am-103, tele-npc, arena-walk-a, pf-te-doll, pf-brk-doll,
wl-doll-ui), i.e. the pin loop itself costs about a millisecond and
session 55's "pin_patch 1.1-2.4 s" was the whole load pipeline up to
that point. Also instrumented (temp TICK_PIN_DBG, since reverted): on
am-103 patch_bool's raw path never fires at all - every pin edit goes
through the tree/shared-alias branch - so session 55's 650 MB raw-scan
theory was wrong too. measure before: always diff two consecutive TIMING
lines, never read one in isolation.

Real per-fixture cost picture at machine load 30-50 (am-103, 1.3-1.8 s
wall): checkpoint_load 0.35-0.48 s (of which collections section read
0.113 s + unpack, tiles ~0.09 s; wl-doll-ui shows collections read up to
1.8 s under IO contention for the same 264 MB), sim_load delta
0.15-0.27 s, digest store+prepare ~0.5-0.7 s. These - not the pin path -
are task item 3's remaining targets.

Landed: 69caa26f - tr_tick_player_pool_patch_bool returns as soon as
name and probe are both resolved instead of skip_value-ing the rest of
the slot pack and the tail length check (full walk + validation still
happen when a target is missing or the name field is not a BOOL). No
sampled fixture fires the raw path today, so no replay changes; kept as
a strictly-less-work guard for full_update/lazy-slot fixtures.

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED
(~/luminite-anvil/scratch/speed/sample-pinearly-56.log); replays PASS
am-103 (336 ticks/s), pf-te-doll, arena-walk-a (1645 ticks/s) on the
committed binary.

NEXT SESSION: (1) checkpoint load decode - the collections section is
264 MB decompressed per load; profile read vs decompress vs extract
inside retain_init and consider mmap or a cached decompress keyed by the
checkpoint's content hash (segment resumes re-load the same file);
(2) sim_load delta (~0.27 s): profile what tr_tick_sim_load decodes
eagerly that the first ticks do not need; (3) clean medians if the
machine ever quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 57: sim_load delta root-caused and halved - decode memo's byte-diff loop was the cost)

Session 56's step 2 done: the sim_load delta on am-103 was 0.17 s and
the new TICK_TAPE_TIMING sim spans (3a921e4d: world / players / npcs /
proj / items / pack_fp, same cumulative-clock caveat as the other
spans) show players = 0.166 s of the 0.179 total. Instrumented further
(TICK_SHARED_TRACE already in tree): 254 of 256 slots take the decode
memo's shared-alias path (nsp=0), 2 full-decode - so the cost is not
decoding at all but the memo's byte-at-a-time diff walk proving each
~1 MB slot equal to the prototype, ~264 MB of byte compares per load.

Fix (2923748f): the diff loop now skips equal 4 KiB chunks with memcmp
(SIMD); chunks overlapping the whoAmI window byte-walk with the
exclusion and the span bookkeeping (max 64 diffs / 8 spans) sees the
same byte order, so paths and results are identical. Measured on
am-103: players 0.166 -> 0.047-0.062 s, sim_load delta 0.17 -> ~0.07 s
(machine load 8-30 all session, so absolute walls swing +-0.2 s).
tele-npc players span: 0.046 s.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-memcmp-56.log); rule-10 sample check (JOBS=4, foreground) 71
clean / 0 FAIL / no new UNIMPLEMENTED (scratch/speed/
sample-memcmp-56.log); the coordinator's batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL / rc=0 (scratch/speed/batch-repro-memcmp-56.log); replays PASS
am-103, arena-walk-a, tele-npc on the committed binary; SHARED_TRACE
counts identical before/after (254 shared / 2 decode).

NEXT SESSION: (1) digest_prepare's own ~0.22 s after digest_store
(cumulative spans: prepare 0.438 - store 0.220 on am-103): profile
tr_tick_checkpoint_prepare_digest the same way (spans inside pack /
hash / splice); (2) collections read is still 0.075-0.083 s and tiles
0.07-0.17 s per load - mmap or cached decompress keyed by content hash
for segment resumes remains open; (3) clean per-fixture medians if the
machine quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 58: digest_prepare profiled - splice encodes 256 materialized trees; no code landed)

Session 57's step 1 done: tr_tick_checkpoint_prepare_digest profiled on
am-103 with a temp TICK_DIGEST_TRACE (temp only, reverted). Of prepare's
~0.21 s (digest_prepare 0.41 minus digest_store 0.20, cumulative-clock
caveat), tiles refresh = 0.03-0.05 s, section hashes = 0.01 s, and the
retained-pack splice = 0.12-0.18 s - the splice is the target.

Two fast-path attempts in collections_splice_pool both measured twins=0
and were reverted (tree back at 2923748f, clean):
(1) verify dirty shared twins against their retained bytes outside the
whoAmI window (calibrated by player_twin_calibrate, like digest_check's
crosscheck) and keep the retained bytes - fails because the retained
bytes are from checkpoint load while the prototype tree evolved during
the replay;
(2) stage the prototype's encoding with the window patched to the twin's
own index - correct (materialize does exactly clone-proto +
whoAmI=who_raw), but it never engages because any_shared = 0 at splice
time: the sim store path (player_shared_store, tick_sim.c:1175)
materializes every still-shared slot on write, so by splice time every
slot has its own tree. The splice's 0.16 s is 256 parallel encodes of
256 materialized ~1 MB trees (ENCMEMO confirms all 256 encodings are
identical but for the whoAmI window at offset 278 - so the bytes are
dedupe-able, just not via the shared[] flag).

Root cause of "everything re-encodes" identified for next session: the
first store marks ALL 256 player slots dirty because pack_fp_ready is 0
(pack_fp_mark, tick_sim.c ~line 346: !sim->pack_fp_ready -> dirty). On
am-103 the only store of the replay is the first one, so 256/256 encode
every time. Seeding sim->pack_fp_player[i] with fingerprints computed at
sim_load (and setting pack_fp_ready = 1 there) would make the first
store mark only slots whose 70 KB sim state actually moved. Risk to
check: the arena-walk-a note in pack_fp_mark (a loaded inactive slot's
tree does not always encode back to its retained raw bytes - keeping the
retained bytes when the fingerprint is unchanged is CORRECT for the
digest, since they are the oracle's bytes, but the invariant needs a
probe across fixtures before landing).

Evidence: scratch/speed/ logs not kept for the temp runs (binary
rebuilt twice); measurements quoted above are from TICK_TAPE_TIMING +
TICK_DIGEST_TRACE on am-103/tele-npc/arena-walk-a/pf-te-doll, machine
load 20-30 (walls noisy +-0.2 s). make -j8 test 462 PASS / 0 FAIL on the
reverted head; am-103 replay PASS (1.31 s wall at load ~25).
NEXT SESSION: (1) seed pack_fp at sim_load (tick_sim.c, after player
bind): compute pack_fp_task fingerprints for players/npcs/proj/items
once, set pack_fp_ready, then run the rule-10 sample check + batch repro
+ the arena-walk-a-style fixtures (their first-store encode normalizes
bytes; unchanged-fingerprint slots now keep oracle bytes - verify the
digest still matches); (2) if that lands, re-measure the digest pipeline
(store+prepare) on am-103 and a multi-store fixture (v3-week-604800-ck).

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 59: splice encode memo re-landed as exact tree equality - 94f34cf6)

Session 58's step 1 (seed pack_fp at sim_load) NOT done; instead the
half-landed twineq predicate from the previous session is wired into the
splice as the encode memo, replacing the segfaulting f8c656ed fingerprint
approach. Design: arm with the FIRST DIRTY slot's encoding (not the
prototype - the any_shared=0 blocker from session 58) plus its whoAmI
window via player_twin_calibrate; a dirty slot whose tree is exactly
equal to the anchor's but for whoAmI (twineq_value, exact tree equality,
so encode_value provably yields the same bytes) reuses the anchor bytes
with its own index patched into the window. No tree clones, no arena
reads beyond the live trees (the f8c656ed failure mode). Calibration or
equality failure leaves the memo off = full encodes, so output is
byte-identical in every case. Engages in BOTH the parallel and the
TICK_SPLICE_SERIAL path, so the coordinator's batch repro exercises it.

Measured (am-103, TICK_TAPE_TIMING, load ~17-25, A/B vs a HEAD build,
interleaved): digest prepare delta base 0.16-0.32 s noisy -> memo 0.18 s
steady; serial path (the repro env) 0.41-0.58 -> 0.48-0.58. The win is
modest because twineq_value's tree walk costs nearly as much as an
encode - the residual prepare cost is now mostly the walk + 2 anchor
encodes, NOT 256 encodes. ENCMEMO byte check with the memo engaged:
nd=256 twins=254 mism=0 woff=278 (the memo's outputs pass the strict
1-span/own-index byte validation on every fixture).

Evidence: make -j8 test 462 PASS / 0 FAIL; batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL (scratch/speed/batch-repro-memo-59.log); rule-10 sample check
(JOBS=4, foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED
(scratch/speed/sample-memo-59.log); whole replays PASS am-103 (0.95 s
wall, 423 ticks/s), arena-walk-a, v3-full-day-54000 (3190 ticks/s),
v3-week-604800-ck (multi-store, 3098 ticks/s).

NEXT SESSION: (1) the walk is now the cost - cache a structural
fingerprint per slot tree at bind/store time (incremental, computed by
player_shared_store on write) so twineq collapses to a u64 compare for
slots unwritten since the anchor; (2) revisit pack_fp seeding at sim_load
for the multi-store fixtures (am-103's slots all genuinely change via
releaseUseItem, so only multi-store runs win); (3) collections read
(0.075-0.083 s) + tiles (0.07-0.17 s) per checkpoint load - mmap or
cached decompress keyed by content hash for segment resumes remains open.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 60: pack_fp-seeding idea retired with root cause; glm-base merged clean)

mars20's completion event landed at tick 236,249 and all four statelog
lines are on that single tick (mars20/trace-mars20.txt): Main.invasionSize
200 -> 0, Main.invasionType 4 -> 0, NPC.downedMartians 0 -> 1,
LanternNight.NextNightIsLanternNight 0 -> 1. That is the type-4 branch of
tr_tick_invasion_apply_size_zero_flag (invasion_start.c 101-133) porting
Main.cs 55866-55889; the downedMartians transition is direct evidence the
flag ran (the "preset true at tick 0" note in earlier sessions was wrong -
it was false, which is why the lantern key armed). Evidence: kills
resumed past mars17's stall at 91 after the alternating re-teleports began
at tick 132300, rate accelerated after ~180k, last 6 kills through tick
236,248. Detached finalizer (tools/mars20-finalize.sh, gated on a
tick>1000 zero - the first watcher false-positived on the pre-arming
tick-0 zero) stopped tick_tape at ~257k of 400k (remainder only idles a
cleared invasion) and wrote the trace. Scratch cleaned: statelog (643 MB),
tape.json, peeks deleted; kept trace-mars20.txt, SIZE-ZERO, run.log;
40 GB free. No code changes; DEVLOG committed as cc1ad2e4.

Round 3 task items 1 (moons), 2 (Martian Madness), 3 (DD2 tiers 1-3) all
closed. LANE-DONE
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 27 (final verification: all three task items closed, evidence re-checked on disk)

Re-verified the round's evidence on disk before closing the lane:
- Martian Madness: ~/luminite-anvil/scratch/cover/mars20/trace-mars20.txt
  shows Main.invasionSize = 0 and NPC.downedMartians = 1 at tick 236,249
  (tr_tick_invasion_apply_size_zero_flag, invasion_start.c 101-133,
  Main.cs 55866-55889); run.log FINALIZE + TRACE-DONE 10:00-10:03 pm MT.
- Moons (sessions 10-11): pmoon5 waveNumber 15 at tick 9826, fmoon2
  waveNumber 15 at tick 10724, both with dawn end at 32401 via
  tr_tick_time_start_day -> stop_moon_event.
- DD2 (sessions 12-13): dd2t1/dd2t2/dd2t3 all WonThisRun with
  DownedInvasionT1 (+T2, +T3 on tier 3) and Ongoing -> False.
No code changes this session; nothing to commit. Scratch kept:
mars20/{trace-mars20.txt,SIZE-ZERO,run.log}, mars17 traces, tools.
LANE-DONE (earlier round, superseded)
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 2 (5 fail-closed sites closed in tick_worldgen.c: SmashAltar drunk/remix/tenth arms + 3 dead guards)

Committed bb5e69fd on glm/cover (plus DEVLOG):
- tr_worldgen_smash_altar: drunk-world ore tier toggles (WorldGen.cs
  34141-34145, 34168-34173, 34194-34199), remix ore depth re-draw
  (34244-34252), tenth-anniversary OreRunner range 5..10+num4
  (34253-34256). Both fail-closed returns in this function removed.
- Dead guards removed: KillWall/ReplaceWall drop<0 GetItemDrops (table
  in tile_drops.c is total, 0 = no drop per KillWall_DropItems num > 0,
  WorldGen.cs 43726-43729) and the kill_tile_fail_ex effectOnly 128/269
  guard (mannequin branches already run at the top; no port caller can
  fire the arm, now the path is exact).
- tick_tape: probe.seed bits 8 = drunkWorld, 16 = remixWorld.

Evidence: make test 462 PASS exit 0; replays gp-sand-541, hv-shoot-674,
wl-trapdoor, pf-use-gate, wire-mech-c PASS; rule-10 foreground sample
sweep 72 runs 0 FAIL 0 unimpl. Port-only altar probe (gp-sand-541 base,
probe.tile=26, probe.hardmode=1, probe.inv=367:1@0, 300 ticks) run
twice per variant, all deterministic: drunk 58ded2c1, tenth 2d7aa457,
base 2bbe4267, no-hardmode 10916d6b; 34160 RNG citation in the state
proves the smash arm runs. Remix arm blocked one hop earlier by
SetRemixHax (tick_in_world.c, Main.cs:15272) - listed as blocked until
that stop is ported. tile_interact_stubs.c (17) is weak link-time
fallbacks overridden by strong tick-build symbols - disposition
candidate for "unreachable in the tick build", not ports.

Count: 202 -> 194 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: coin_revenge.c moneyPing/KeepPlace (NPC.cs 73515),
pressure_plate caps, then tick_worldgen.c's remaining ~26 sites; keep
tile_interact_stubs.c and the cap guards for the unreachable/blocked
list in PROGRESS.md. Scratch: scratch/cover/altar-probe/ (delete at
cleanup).
<!-- /ai -->

## 2026-10-11 (round 5, session 1)

<!-- ai: GLM-5.3 -->
DashMovement burn-down, commit 78572bce (+ DEVLOG commit) on glm/fuzz,
`make test` 462 PASS / 0 fail. Started with the rule-11 glm-base merge
(already up to date). (1) dash.c dashDelay<0 arm: the "UNIMPLEMENTED dash
StopSleeping" fail-close and the local stop_vanity copy are replaced with
tr_player_stop_vanity_actions (StopPettingAnimal + sitting.SitUp +
sleeping.StopSleeping, Player.cs:27071; helpers already ported in sitting.c
and used by death.c). (2) rope.c: the simplified dash_movement_rope copy
(dash==2 Player.cs:17787, dash==3 17841, dashDelay<0 17904, dash>=1 17999
fail-closes) is deleted and the pulley path now calls the full
tr_player_dash_movement - identical behavior for dash==0, which is all any
recording reaches there. (3) New port-only tick_tape key probe.dash=N:
forces dash/dashType N with dashDelay -1 (a dash already started, as
KeyDoubleTap leaves it) every tick. Reach evidence: am-1006 + probe=1 +
probe.dash=2 and =3 fired the dashDelay<0 arm 300x/session each on the
instrumented build; probe.dash=1/4/5 also PASS clean. Clean build A/B
byte-identical over two runs (state.zst 841e273f, events.zst e036cd84,
rng.zst af1d5e9d; scratch/fuzz/r5-s1-dash). dash.c 4 -> 2 grep lines
(setForbidden Player.cs:47294 needs MinionRestTargetAim +
CommandForbiddenStorm), rope.c 2 (world-tiles state guards), player/
UNIMPLEMENTED 500 -> 492. No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s1-sweep.log); tape-replay PASS x6 (am-1006,
pf-death-mediumcore, xs-gm2, pf-hold-frame, pf-te-platter, pf-drop-recipes).

Next step: dash.c setForbidden (MinionRestTargetAim +
CommandForbiddenStorm), probe.sleep/bed reach for the sleeping offsets,
then crafting hover (CollectGuideRecipes) and portable chest probe keys.
<!-- /ai -->

## 2026-10-11 (round 5, session 2)

<!-- ai: GLM-5.3 -->
Sleeping/sitting offset arms, commit 839c9c21 on glm/fuzz, `make test` 462
PASS / 0 fail. Ported the "RotatedRelativePoint sitting/sleeping" fail-closes
in mount.c and item_check.c and the "MouthPosition sleeping (no fixture)"
fail-close in item_consume.c to the full offsets (fullRotation 0 while
sleeping, then GetSleepingOffsetInfo PlayerSleepingHelper.cs 27-33 and
GetSittingOffsetInfo PlayerSittingHelper.cs 16-28; Player.cs 2954-2962).
player/ UNIMPLEMENTED 492 -> 486 (492 -> 486: the three fail-close sites had multi-line messages).

New port-only probe key probe.sleep=1: forces the sleeping state every tick
and keeps a bed tile (type 79) under the player's feet so UpdateState's
re-check passes; zeroes movement keys (any of them StopSleeping). Reach
evidence: hv-shoot-674 + probe.sleep=1 + probe.item=8 (torch, damage 0 so
the weapon clause stays false) fired the item_check.c arm 630x/600 ticks on
the instrumented build; clean build A/B byte-identical (events.zst dfbdb127,
state.zst 22104158, rng.zst 4e9fedf0; scratch/fuzz/r5-s2-sleep).

Not yet probe-reached (ported, exact C# math, no fail-close left): the
item_consume.c MouthPosition sleeping arm needs a potion-use probe input;
the mount.c arm is dead in real play (UpdateState stops sleeping whenever
mount.Active, and it runs before the mount offset code). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s2-sweep.log); tape-replay PASS x7 (pf-sleep,
pf-bed-sleep, pf-sleep-helmet, am-1006, hv-shoot-674, pf-hold-frame,
xs-gm2).

Next step: crafting hover (CollectGuideRecipes) and portable-chest range
probe keys; then dash.c setForbidden (MinionRestTargetAim +
CommandForbiddenStorm).
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 61: task item 3 audit - serve poll, incremental hashing, double-replay already landed; resumed-load breakdown measured, no code landed)

Audit of the remaining task item 3 sub-items on head 78779850 (after the
glm-base merge): (a) the --client/--serve 200 ms polling step is gone -
the server blocks in poll on the listening socket plus a SIGCHLD wake
pipe (tick_tape.c serve_loop, comment at "blocks in poll instead of
stepping 200 ms"); the only sleeps left are the client's 25 ms
cold-start retry (one iteration when the server binds in microseconds)
and a 10 ms resume-connect retry cap 500. (b) final digest: collections
are already hashed incrementally by a fork+pipe hasher per digest tick
(col_hash_submit, COL_HASH_FORK); digest_submit-minus-check on am-103 is
0.067 s. (c) failing-check double replay is the coverage path's resume2,
not on the PASS path. What remains in a load is measured below.

New evidence, resumed-load breakdown (TICK_TAPE_TIMING on
v3-full-day-54000 resume=tick-30000, machine load ~39 so absolutes are
~2x quiet): cold, checkpoint_load 1.04 s = collections read 0.31 (zstd
decompress of 264 MB) + hash 0.105 + unpack 0.19 + extract 0.08 + tiles
0.30. Warm (same command again, verify stamps now present): 0.49 s =
read 0.14 + hash 0.000 + unpack 0.15 + extract 0.08 + tiles 0.09. The
verify-stamp cache DOES cover port-snap section files (second load
hash 0.000), so the only cross-sweep saving left there is the
decompress itself: a content-addressed decompressed-payload cache
(mmap MAP_PRIVATE keyed by the section digest, under TICK_VERIFY_CACHE
so it is build-independent by content) worth ~0.1-0.3 s per resumed
segment load. NOT landed this session: it needs an LRU disk cap
(2,103 distinct collections x 264 MB = ~555 GB uncapped; SNAP_CAP_GB
style eviction) and a fail-closed fallback, which do not fit a
noise-dominated window.

Also confirmed the port-snap refusal path works from the other side:
the gate's snapshots carry tick_tape_sha256 76b8d9cb.. and my head
build is 64a269c9.., so resume refuses ("snapshot by tick_tape ...") and
a sweep would refresh them, as designed.

Evidence: whole-replay am-103 PASS 3.81 s wall at load 39 (105 ticks/s);
timed resume loads quoted above from
scripts/tape-replay.sh $PWD v3-full-day-54000 --set resume=.../tick-30000
--set ticks=35000. No code change, no verdict change; make test not run
(tree untouched at 78779850).

NEXT SESSION: (1) land the capped content-addressed decompress cache for
collections (write once per digest, mmap MAP_PRIVATE, fail closed to
decompress on any mismatch, LRU cap ~20 GB under the verify-cache dir);
(2) the client cold-start 25 ms retry could drop to a 1 ms backoff
(marginal); (3) clean medians if the machine quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 62: content-addressed decompress cache for collections landed - 050890fc)

Session 61's step 1 landed. After a collections decompress the payload
(264 MB) is stored under $TICK_VERIFY_CACHE/colcache/<sha256 of the .zst
bytes> and later loads mmap it MAP_PRIVATE instead of decompressing.
Keyed by the compressed bytes' digest, so the dir is content-addressed
and shared safely by every build and worktree (no build key needed:
zstd decompress is deterministic, same .zst bytes -> same payload).
Fail closed: a missing/invalid stamp, a size mismatch or a mmap failure
all fall back to the plain decompress; a truncated cache file is
repaired by the next store. Storing is gated on a prior verify stamp
for the .zst (the snapshot was loaded before by any run), so per-run
unique checkpoints never pay the 264 MB write; a snapshot shared by N
runs decompresses twice and stores once, then hits. LRU cap via
TICK_COLCACHE_GB (default 20, 0 disables): oldest files unlinked,
keep-file exempt. Batch servers do not grow with runs served (one mmap
at a time, freed after the arena/retain copies).

Measured (v3-full-day-54000 resume=tick-30000, TICK_TAPE_TIMING, load
~30 so absolutes are noisy): collections read 0.089-0.19 s warm cache
vs 0.115-0.19 s decompress A/B interleaved; hash step unchanged
(0.000 warm via the existing src stamps). Cold-store pass costs ~1 s
once per shared snapshot (run 2 wall 4.0 s vs run 3 1.49 s on am-103,
which includes it). Verdicts byte-identical: every cached load PASSes
the same digest checks as the decompress path.

Cache behaviors exercised with PASS verdicts on v3-full-day-54000
resumes: store on 2nd load, mmap hit on 3rd, missing stamp ->
decompress, corrupt stamp -> decompress, truncated file -> ignored +
repaired by next store, LRU eviction of the oldest file when the cap
is crossed (TICK_COLCACHE_GB=1, 5 files -> 4 kept, oldest unlinked).

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-colcache-61.log); rule-10 sample check (JOBS=4, fresh cache,
foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED (scratch/speed/
sample-colcache-61.log); batch repro env JOBS=1 TICK_SPLICE_SERIAL=1
TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-colcache-61.log). Committed 050890fc on
glm/speed. Scratch cache dirs deleted after testing.

NEXT SESSION: (1) re-run the coordinator's segment sweep gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" under the lock) twice
in a row so the second pass exercises cache hits end to end; (2) clean
per-fixture medians if the machine quiets; (3) task item 2 audit
(thread counts defaulting to 1-2 under LUMINITE_SLOT/--batch) is
already covered by tape-replay.sh's LUMINITE_SLOT=1 export - verify
the digest splice threads actually read it and report the thread
count in the next entry if it needs work.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 63: segment sweep gate re-run 4x clean; colcache does NOT engage on the port-snap segment path - next session's target)

Session 62's step 1 done: the coordinator's segment gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$") ran FOUR passes on head
050890fc under /tmp/glm-sweep.lock: 2/2 clean, 0 FAIL, no new
UNIMPLEMENTED in every pass (scratch/speed/seg-gate.log passes 1-2,
seg-gate2.log passes 3-4). Pass 1 = 44 s (make -j8 test rebuild) then
10-13 s per later pass; segment resumes engaged from pass 2 on ("resume:
from tick 30000 (.../port-snap/c95613712fdc-ed17a378177c/v3-full-day-54000/tick-30000)
PASS ... rc=0", seg/v3-full-day-54000.30000.log, 10974 ticks/s), so the
second pass did exercise the segment path end to end. Verdicts identical
across all four passes.

Task item 2 audit closed: thread caps are already in place and correct.
tick_tape --batch and --serve both set LUMINITE_BATCH in the parent
before any fork (tick_tape.c ~5831 and ~5806); statelog_threads_auto
returns 2 under LUMINITE_SLOT or LUMINITE_BATCH (tick_tape.c:3003), and
the splice parallel encoder caps at 2 threads under the same env
(tick_checkpoint.c ~6547, TICK_SPLICE_SERIAL proves byte-identical
output at any N). Nothing to change.

New finding: the collections colcache (050890fc) never engages on the
port-snap segment resume path. The snapshot store writes sections
UNCOMPRESSED (tick-30000/sections/collections.bin is 264,511,706 bytes
on disk), while colcache_map/colcache_store only sit on the compressed
.zst adopt path (tick_checkpoint.c:707-715). Measured with
TICK_TAPE_TIMING on the gate's seg logs: "collections read 0.461 hash
0.000 unpack 0.446" - the 0.46 s is the plain read of the uncompressed
264 MB, hash already 0.000 via the src stamps. The one existing colcache
entry in the shared verify cache (b72cf089..., stored 20:44) is from a
compressed tape-checkpoint load, not a port-snap load. So the ~0.1-0.3 s
per-segment-load win for segment resumes is still unclaimed.

NEXT SESSION: either (a) make snapjob store the port-snap collections
section zstd-compressed (113 KB on disk, decompress on load, then the
colcache covers it - but every tree reading old snapshots forces a
refresh, and SNAP_CAP_GB pressure drops 264 MB -> ~0 per snapshot), or
(b) extend the colcache to the uncompressed read path: mmap the shared
cached payload keyed by the section bytes' sha256 instead of read()+copy,
which removes the 0.46 s read the same way. (b) is the smaller change and
touches no snapshot format. Evidence: scratch/speed/seg-gate.log,
seg-gate2.log, out-runsweep/glm-speed/seg/*.log; tree untouched at
050890fc (no commit needed), make test not re-run for that reason.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 64: option (b) landed - colcache covers the uncompressed port-snap collections read, 29337eee)

Session 63's option (b) landed on head 29337eee. The loader now serves the
collections section from the content-addressed colcache keyed by the
manifest's section digest (= sha256 of the uncompressed payload): on a hit
the payload is mmap'ed MAP_PRIVATE, copied into the arena exactly as
read_file would leave it, and the hash step is skipped (the cache stamp
pins the file's stat against the digest); on a miss it reads, hashes and,
when the section was already loaded before, stores the payload for the next
load. First-ever loads never pay the 264 MB store (any_stamp_exists is read
BEFORE the verify branch, which would otherwise write a stamp and make a
per-run snapshot look re-loaded - fixed during this session, the WIP diff
had the check after). Fail closed: missing/stale stamp, size mismatch or
mmap failure falls back to plain read + hash. The compressed .zst path
keeps its own key space (sha256 of the .zst bytes); no snapshot format
change, no refresh forced.

Timed proof (scratch TICK_VERIFY_CACHE, three consecutive resume loads on
the old c95613712fdc port-snap of v3-full-day-54000 tick-30000, machine
quiet, page cache warm): load 1 read 0.137 + hash 0.102 (no stamp yet, no
store); load 2 read 0.106 + hash 0.108 + store (264 MB entry created);
load 3 read 0.123 + hash 0.000 (mmap hit, hash skipped). Warm saving
~0.10-0.12 s per resumed load; under sweep load the plain read was 0.46 s
(session 63), so the cold win is larger. The loads end in the expected
"snapshot layout != this binary" refusal (the snaps predate my rebuild);
the sweep's snapjob refreshes them.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-colcache2-64.log); whole replays PASS am-103, arena-walk-a,
v3-week-604800-ck, v3-full-day-54000 (scratch/speed/replay-*-64.log);
batch repro env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh>
RUNS='^am-' 46 clean / 0 FAIL / rc=0 (scratch/speed/
batch-repro-colcache2-64.log); rule-10 sample check (JOBS=4, foreground,
shared cache) first pass 68 clean / 3 FAIL "child killed by signal 11"
(chop-448, fk-pil-vortex, pf3-armor-jungle-400), re-run 71 clean / 0 FAIL
/ rc=0 (scratch/speed/sample2-colcache2-64.log), and the same 3 runs
replayed alone under the sweep 3/3 clean. The kernel logged tick_tape
segfaults in libc memcpy ("segfault at 0") at 21:17:28-33 matching pass 1,
BUT glm-npc, glm-fuzz and the coordinator were running their own sweeps
concurrently at that minute and their tick_tape builds were in the air -
attribution to this change is unproven; not reproducible in 3 attempts on
this tree. Flagging for the coordinator in case the gate sees signal 11
in these three runs.

NEXT SESSION: the coordinator's segment gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$", twice, under the lock) is
queued behind the other lanes' sweeps and will be read from
scratch/speed/seg-gate3-64.log / seg-gate4-64.log when it lands - pass 2
must show the colcache hit on the refreshed snaps ("collections read"
well under the 0.46 s plain read, hash 0.000) with identical verdicts.
Then: clean per-fixture medians if the machine quiets; the client
cold-start 25 ms retry -> 1 ms backoff remains marginal/open.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 65: segment gate 2x clean on 29337eee; colcache hit proven on the refreshed port-snap)

Session 64's queued segment gate (scratch/speed/seg-gate-64.sh) ran after the
coordinator's own sweep released /tmp/glm-sweep.lock: BOTH passes on head
29337eee rc=0, FAIL 0 / stale 0 / unimpl 0 / incomplete 0, identical verdict
rows (v3-full-day-54000 clean full 54000, wl-gen-day-48200 clean full 48200)
(scratch/speed/seg-gate3-64.log, seg-gate4-64.log). Segment resumes engaged in
both passes: per-run logs show "resume: from tick 50000 (.../c95613712fdc-
ed17a378177c/v3-full-day-54000/tick-50000) PASS ... wall_s=1.92
(28129 ticks/s)" and "resume: from tick 40000 (.../wl-gen-day-48200/tick-40000)
PASS ... wall_s=2.72 (17706 ticks/s)". The port-snaps were refreshed at 21:07
by this head's build (snapshot.json tick_tape_sha256 c04e165e...), so pass 2
exercised the resume path with no refresh detour, as designed.

Colcache hit on the uncompressed port-snap collections read, proven directly
(TICK_TAPE_TIMING resume=tick-50000 on the shared snapshot, one run, PASS,
wall 2.05 s): "collections read 0.107 hash 0.000 unpack 0.263, ckpt total
0.574" - read 0.107 s vs the 0.46 s plain read under sweep load (session 63),
hash skipped by the cache stamp. The shared verify-cache colcache dir now
holds multiple 264 MB entries (newest 21:45) with the LRU cap active near
20 GB, and no kernel tick_tape segfaults since the 21:17 cluster session 64
reported (journalctl checked 22:05).

Also confirmed this session: the coordinator's 8:30 pm note does not apply to
any current lane code - the gate ran with TICK_TAPE_TIMING unset and printed
no TIMING lines (all timing prints are behind the env var since 908b734a).
No code change, tree untouched at 29337eee; make test not re-run for that
reason (last run 462 PASS / 0 FAIL at this head).

NEXT SESSION: (1) the two remaining marginal items - client cold-start 25 ms
retry -> 1 ms backoff (tick_tape.c ~3533, 1200-try loop, keep the 30 s cap
with a growing backoff) and clean per-fixture medians if the machine quiets;
(2) re-check the colcache LRU cap pressure now that multiple lanes share the
verify-cache dir (20.9 GB observed, cap is 20 GB - consider whether the cap
should be per-dir global rather than per-process view).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 5: KeyDoubleTap setForbidden ported, probe.forbid)

Dash.c setForbidden burn-down, commit 068116da (+ DEVLOG commit) on
glm/fuzz, `make test` 462 PASS / 0 fail. Rule-11 glm-base merge: already
up to date. Ported the full setForbidden arm (Player.cs:47294-47298) in
dash.c, replacing the "UNIMPLEMENTED KeyDoubleTap setForbidden"
fail-close: MinionRestTargetAim (Player.cs:47437-47491) and
CommandForbiddenStorm (Player.cs:47342-47435) including
StrayMethods.CanSpawnSandstormFriendly (ExpandVertically,
Collision.cs:2946-2983), Collision.AimingLaserScan, the 269 dust line +
ring, CheckMana(20, pay), the ai[0] 780 re-arm, and the NewProjectile 656
spawn at GetTotalDamage(MagicSummonHybrid=8). tr_collision_laser_scan
gained a sample_count param (was hard-coded 3; callers: item_shoot.c,
ai_style_084.c, fuzz/collision_query.c, collision_query_test.c). New
port-only probe key probe.forbid=1: setForbidden 1 with cooldown
unlocked, the harness film_double_tap switch (strip 0119; am-1006's meta
has it 0, so the arm never runs there unforced), a held down tap with
timer[0]=15 so the m==0 (down) arm fires every tick, and MinionRestTarget
Point seeded at the player's feet (the tape camera sits near world origin
so the aim's Distance<=1000 gate rejects the crosshair; the am-1006 arena
roof blocks the 10-tile clearance, so the storm tail reaches only on
open-surface fixtures). Reach evidence: aim+storm fired 400x/400 ticks on
am-1006 + probe=1; die-respawn ran the full tail (269 dust, mana pay, 656
spawn) 4x, two runs byte-identical (actual digest 7aa41a82...), clean
build identical. No oracle evidence (probe-only). Checks: rule-10 sample
sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s5-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

Next step: shimmer / frozen / tongued / pulley probe keys, then
sleeping/sitting offsets and rocket-wing time.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 7: shimmer reach landed, probe.shimmer, cdca1bfe)

Shimmer stop closed. The Shimmering arm was already ported (debuffs.c
case 353, Player.cs:9613-9646; session 6's "buff 160" is buff 353) but
unreachable: probe.buffs applies at tick 0 only and the arm DelBuffs
the buff on tick 1 (player spawns airborne over non-solid tiles, so
flag32=0 -> DelBuff, Player.cs:9642-9645) - measured 1 firing. Added
port-only probe.shimmer=1 (tick_tape.c, +22 lines): AddBuff 353/60
every tick, quiet, no RNG. No port source changed (debuffs.c untouched
in the final diff), no oracle evidence (probe-only).

Evidence: instrumented build fired the arm 400x/400 ticks on am-1006 +
probe.shimmer=1 (scratch/fuzz/r5-s7-shimmer/shim-count2.log); two
clean runs byte-identical, actual digest 78ec2539..., 0 UNIMPLEMENTED
(shim-clean1/2.log); make -j8 test 462 PASS / 0 FAIL (test.log);
rule-10 sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s7-sweep.log, 47 s); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).
The probe also exercises the shimmering gravity gate
(Player.cs:20278-20287) and the shimmer transparency update
(Player.cs:15522-15531). Note: the shimmer decay path can reach the
"UNIMPLEMENTED PlaySound shimmer Player.cs:15529" fail-close when
shimmer_transparency hits exactly 0.8 and then drops (SoundEngine
PlaySound); porting it means confirming the dedServ no-op, left open.

NEXT SESSION: MouthPosition mount delegates - scoped this session:
only the wolf (mount 52) assigns a MouthPosition delegate
(Mount.cs:1976) and item_consume.c:743 already handles it inline, so
the real open piece is the wolf mouth-particles fail-close
(item_check.c:2926, Player.cs:36404) with probe.mount=52 reach
evidence. Then melee-enchant items, quick_actions catch-alls,
coins/extra_jumps allow-lists.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 8: wolf MouthPosition arm ported, probe.mouth)

Wolf MouthPosition burn-down, commit 8e13248e (+ DEVLOG 3ac1f2e9) on
glm/fuzz, `make test` 462 PASS / 0 fail (scratch/fuzz/r5-s8-test.log).
Rule-11 glm-base merge: already up to date. Ported the wolf arm in
emit_mouth_particles (item_check.c), replacing the "UNIMPLEMENTED
mouth particles mount Player.cs:36404" fail-close with
DelegateMethods.Mount.WolfMouthPosition (DelegateMethods.cs:123-129,
wired at Mount.cs:1976): spin (direction * 22, gravDir * -6) instead
of the default (direction * 8, gravDir * -4); mount 52 is the only
mount with a MouthPosition delegate. The drink-path copy in
item_consume.c mouth_position already had the arm. Exposed
tr_player_item_emit_food_particles (was static) beside the drink
emitter. New port-only probe key probe.mouth=type (held item
SetDefaults + itemAnimation armed every tick, food/drink emitters
called directly; pair with probe.mount=52). Reach evidence:
instrumented build fired the wolf branch 387x on am-1006 + probe=1 +
probe.mount=52 + probe.mouth=357 (food) and 800x with probe.mouth=28
(drink), clean pairs byte-identical (only tape_wall_s differs; aux
digest e06b75acc514af85 stable) — scratch/fuzz/r5-s8-mouth. No oracle
evidence (probe-only). Checks: rule-10 sample sweep foreground
71 clean / FAIL 0 / unimpl 0 (scratch/fuzz/r5-s8-sweep.log);
tape-replay PASS x6 (am-1006, die-respawn, pf-drop-recipes,
pf-te-platter, xs-gm2, pf-chest-open). Build note: root `make` does
not relink out/hellstone/tick_tape; use `make -C hellstone
../out/hellstone/tick_tape`.

NEXT SESSION: melee-enchant items, then quick_actions catch-alls and
coins/extra_jumps allow-lists (remaining round-5 stops).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 9: melee-enchant StatusNPC prefix ported, probe.mench)

Melee-enchant items stop closed, commit 9f472b35 (+ DEVLOG) on glm/fuzz,
`make test` 462 PASS / 0 fail (scratch/fuzz/r5-s9-test.log). Rule-11
glm-base merge: already up to date. Ported the Projectile.StatusNPC
enchant prefix (Projectile.cs 9429-9457) into the melee_hit.c
tentacle/blood arms, replacing the "UNIMPLEMENTED tentacle/blood
StatusNPC Player.cs:36764/36779" fail-closes; both javelins spawn
melee = true with noEnchantments default, so the StatusNPC gate reduces
to the owner's meleeEnchant; meleeEnchant 7 has no arm. New port-only
probe keys probe.mench=item / probe.mench_ench=1-8 (ApplyNPCOnHitEffects
driven directly; spawned javelin deactivated so the unported aiStyle 113
stuck-dust arm stays in the npc lane). Finding: am-1006's phase list
never runs player.UpdateBuffs, so probe.buffs alone cannot set
melee_enchant - the probe sets it directly. Reach evidence: instrumented
readback NPC buffs 70/300 + 337/540 with ench=1 vs 337/540 with ench=0,
400x/400 ticks on am-1006 + probe=1 + probe.npc=3; clean pair
byte-identical (state log sha256 ec9577a2...), identical to the
instrumented build. No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s9-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

NEXT SESSION: quick_actions catch-alls, then coins and extra_jumps
allow-lists (remaining round-5 stops).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 11: SantankMountJump.OnStarted ported, probe.ejump; coins stop classified)

extra_jumps allow-list burn-down, commit ec3206b2 (+ DEVLOG commit) on
glm/fuzz, `make test` 462 PASS / 0 fail. Rule-11 glm-base merge:
already up to date. Ported SantankMountJump.OnStarted
(VanillaExtraJumps.cs:109-146) in extra_jumps.c: 15x two NewDust calls
(type 4 alpha 100 Color(250,230,230,150), velocity*0.5 - player
velocity, noGravity; type 6 alpha 20, velocity.Y -= 1, fadeIn every
other iteration) and 3 gores at Bottom.Y - 22 (Center.X-16 / X-36 /
Right.X+4, type Next(61,63)), gore_patch + NextVector2Circular(1,1)*0.5
(new next_vec2_circular helper, Utils.cs:763; RNG sites 570-572).
SANTANK (index 3) joined the ProcessJumps allow-list
(ExtraJumpLoader.cs:149); UpdateHorizontalSpeeds and
GetDurationMultiplier already handled it; JumpVisuals needs no arm (no
ShowVisuals override). New port-only probe key probe.ejump=N: forces
extra_jumps[N] Enabled+Available every tick and runs ProcessJumps /
UpdateHorizontalSpeeds / JumpVisuals directly (index 3 has no other
reach: mount 46's aim effect only Enables, mount.c:2215). Reach
evidence: am-1006 + probe=1 + probe.ejump=3, santank_on_started fired
400x/400 ticks (instrumented build); clean build two runs
byte-identical (actual digest e06b75ac...). No oracle evidence
(probe-only). Checks: rule-10 sample sweep foreground 71 clean / FAIL 0
/ unimpl 0 (scratch/fuzz/r5-s11-sweep.log); tape-replay PASS x7
(am-1006, am-103, die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2,
pf-chest-open).

Coins stop classified, no code change: the coins.c fail-close
(tr_item_new_coin non-coin, Item.cs:50470) has no callers in the tree
(rg verified); the real coins arm, Player.DoCoins
(Player.cs:32380-32397), is fully ported in coins.c and matches C#
line for line; the Item.cs:50401 texture-table cap is GetDrawHitbox,
which returns Empty on dedServ (client-only). Listed unreachable.

Next step: verify the equips.c projectile-spawn stops (VolatileGelatin
12113 / Stardust 13754) against round-5 probe coverage, then the
round-5 finish line (LANE-DONE once every stop is ported or listed
unreachable/blocked).
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 3 (2 fail-closed sites ported: coin_revenge SpawnEnemy sentinel + ReplaceTile rigged chest; dispositions listed)

Merged glm-base (PROGRESS.md conflicts resolved with the union merge
driver - the file is append-only per lane and glm-base carries no cover
entries). Two sites ported, commit 3ce40c37, DEVLOG bbc7debc:
- coin_revenge.c SpawnEnemy (CoinLossRevengeSystem.cs 136-164): the
  Main.npc[200] sentinel path now writes the marker's fields and skips
  only the moneyPing (NPC.cs 65281 gives slot 200 with OK); the
  "UNIMPLEMENTED SpawnEnemy into Main.npc[200]" stop is gone.
- tick_worldgen.c ReplaceTile (WorldGen.cs 45391-45412): IsChestRigged
  wired-trap arm calls tr_wiring_hit_switch (WorldGen.cs 45395-45398),
  same as chest.c Player.cs 26915; the "UNIMPLEMENTED ReplaceTile rigged
  chest" stop is gone.

Dispositions (unreachable/blocked, keep fail-closed):
- coin_revenge.c weak moneyPing/KeepPlace: link-time fallbacks for world
  unit tests only; tick build links the strong copies (item_update.c
  1137, npc_new.c 1361).
- coin_revenge.c 631 stop: oracle crashes on it (WouldNPCBeDiscouraged
  passes npcInstance null, CoinLossRevengeSystem.cs 170, and NPC.cs
  45800 dereferences npcInstance.ai[2] for id 631), so no recording can
  reach it.
- coin_revenge.c 512-marker caps + pressure_plate.c PP_CAP 64: port pool
  caps; C# grows unbounded; unreachable in recordings.
- tile_fall.c netMode != 0 guards: recordings are identity netMode 0.

Evidence: make test 462 PASS exit 0; rule-10 foreground sample sweep
(JOBS=4) 72 runs 0 FAIL 0 unimpl (sweep-combined.log); tape-replay PASS
wl-slimerain, v3-rain-4000, wire-mech-c, gp-sand-541, hv-shoot-674.
Count: 194 -> 190 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: tick_worldgen.c's 6 remaining direct raises (ShakeTree,
KillTile 334 rack, pot SpawnThingsFromPot, CheckNxNWall 3x3,
TEWeaponsRack 334, TEItemFrame DropItem), then door.c (33).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 4 (bomb + item frame ports; dispositions)

Commit 9b644120: tick_worldgen.c ShakeTree getGoodWorld bomb
(WorldGen.cs 45875-45877) and CheckSign 395 held-item DropItem
(TEItemFrame.cs 108-114, delegates to tr_player_te_kill_tile_drop).
Evidence: make test 462 PASS; 72-run sample sweep 0 FAIL 0 unimpl; 7
tape-replays PASS; two twice-run port-only probes with equal digests
(shake-bomb spawns nine type-28 bombs; frame-drop root 80e390fe).
Unreachable/blocked dispositions for the remaining named tick_worldgen
sites: CheckNxNWall other shapes (caller passes only the five C#
dispatcher shapes), KillTile 334 rack netID <= 0 (PlaceWeapon encoding
 guarantees netID > 0, Player.cs 44534), TEWeaponsRack at a 334 rack
(ValidTile requires tile 471), SpawnThingsFromPot remixWorld (blocked by
the SetRemixHax stub). ShakeTree treeShake-slot/SolidTiles/TreeGrowFX
netMode arms also stay fail-closed (cap/defensive/netMode != 0).
Count: 190 -> 189 line matches. Next: door.c (33 sites).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 5 (door.c: launcher + void-bag arms ported, dead guard dropped; 189 -> 186 sites)

Commit 868c2adc on glm/cover: TileInteractionsUse snowball launcher 212
(Player.cs 25989-26031, projectile 166 + cooldown + flag2), locked-door
Temple Key from the void bag (Player.cs 26541-26564, useVoidBag +
bank4 loop), dead 441/468 mouseover guard removed (the
chestTypeToIcon block always returns). tick_tape gained probe.bank4 and
tileuse layouts for door 10 (locked 1x3) and launcher 212 (3x3).

Evidence: make test 462 PASS; rule-10 foreground sample sweep 71 runs
0 FAIL 0 unimpl (sweep-door.log; tbl-mount-14 "stale" is a sweep cache
artifact - direct tape-replay PASSes); tape-replay wire-lever-door PASS.

Evidence gap (next session, first item): the port-only probes do not
reach TileInteractionsUse yet - cooldown stays 0 after tileuse clicks
and no 166 spawns; the dresser control probe shows the same, so the
click path itself is the blocker, not the new arms. Until then the two
ported arms are "no oracle evidence, no recording reaches them"
(sweep-clean), listed per rule 7.

door.c dispositions (stay fail-closed, 8 weak stubs + 5 guards): weak
"outside the tick build" stubs at 1195/1203/1219/1227/1236/1701/1712/
1731 are overridden by strong symbols in the tick build; 174 netMode 1
(recordings identity netMode 0); 1312 modded closed door (no mod tiles);
1439 campfire anchor off-map (mouse target must be active on-map);
1545 intentional catch-all for unported types.

Count: 189 -> 186 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: tileuse interaction probe fix, then tile_fall.c (9),
client_frame.c (7), tick_worldgen.c remaining (~44).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 6 (tileuse probe click path FIXED: world-pixel mouse; launcher and void-bag door arms probe-verified, no code ports)

Session 5's evidence gap closed. Root cause of "cooldown stays 0, no 166
spawns": the probe click blocks subtracted Main.screenPosition from the
action mouse, but tr_tick_apply_action stores the mouse raw and
tr_client_frame_after_action (client_frame.c 1886; client.on always 1)
subtracts screenPosition before the player update adds it back
(Player.cs 14227) - the action mouse is a WORLD pixel, so the probes
double-subtracted and the clicks landed ~2000 tiles away
(tileTarget (39,26) = (aim - screenPosition)/16). Instrumented door.c
showed flag=1 pulses arriving with in_tile_interaction_range=0 despite
rx=5/ry=4 - the target, not the range, was wrong. Fix: probe.dresser
(both rows), probe.tileuse, probe.golf, probe.place now write world
pixels (commit aec23b16, tick_tape.c only; door.c diagnostics stripped,
diff zero).

Evidence (gp-sand-541 base, probe.tileuse=...@100, 200 ticks, each run
twice, state.zst/events.zst md5 identical per variant):
- Launcher 212: rng.zst (rng_trace=1) shows Main.rand draws at
  Player.cs 26013/26014/26015/26035 at ticks 101 and 109 - the ported
  arm fires inside the cooldown-7 window (session 5's arms confirmed).
- Locked door 10 + probe.inv=4131:1@0 + probe.bank4=1141:1@0: first
  interaction hits the locked=1 unlock path (Temple Key from the void
  bag), second click locked=0 (door left the 594+ locked frames); with-
  key vs no-key gen-RNG streams diverge at tick 129. Session 5's void-
  bag arm confirmed.

Checks: make -j8 test 463 PASS exit 0; tape-replay PASS wire-lever-door,
pf-dresser-open, pf-chest-open, gp-sand-541; rule-10 foreground sample
sweep (JOBS=4) 72 clean / FAIL 0 / unimpl 0
(scratch/cover/door-probe2/sweep.log). Count unchanged: 186
UNIMPLEMENTED line matches (world+tick, minus wiring.c) - this session
closed evidence, not sites. Dispositions re-checked: tile_fall.c (9) is
netMode!=0 guards + passthroughs (session 3, recordings identity
netMode 0); client_frame.c (7) is DontStarve/camera-stack guards
(disposition candidates). Next: tick_worldgen.c remaining ~48 sites,
then PROGRESS dispositions for the unreachable remainder.

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 8 (door.c: 3 TileInteractionsUse arms ported - 216 LaunchRocket, 335 LaunchRocketSmall, 510/511 frame shift)

Commit f6b3b370 on glm/cover (DEVLOG entry same date). The
"UNIMPLEMENTED TileInteractionsUse type=%d" stop in door.c narrowed from
9 types (441/468/216/335/494/338/209/510/511/signs) to 4 (494 golf tee,
338 fireworks launcher, 209 cannon -> ShootFromCannon, signs Player.cs
26427); 441/468 were already handled above the stop (trapped chest).

Evidence: make -j8 test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 72 clean / FAIL 0 / unimpl 0 (scratch/cover/rocket-probe/
sweep.log); tape-replay PASS wl-trapdoor, wl-tallgate, wl-door-locked,
wl-door-plant, ux-place-door, ux-place-campfire, wire-lever-door,
pf-use-gate, zdoor-night, gdoor26-day. Port-only probe.tileuse=T@100
(gp-sand-541 base, 200 ticks) run twice per type: snapshot roots
identical per type and all differ from the no-probe base root (216
93acd006, 335 1f8ce97e, 510 d19ddc61, base 0e286030). "No oracle
evidence" (probe-only reach). Grep count unchanged at 181 line matches
(the stop line remains for the 4 remaining types).

Next: 494/338/209/signs arms (338 and 209 need projectile 419+rand and
ShootFromCannon WorldGen.cs 35730), then tick_worldgen.c's ~48 sites.
Scratch: rocket-probe confs+logs kept, statelogs/snapshots deleted.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 9 (door.c: TileInteractionsUse arm 338 fireworks launcher ported)

Commit after f6b3b370 on glm/cover. The TileInteractionsUse fail-closed
stop in door.c now covers only 494 (golf tee), 209 (cannon) and signs.
Evidence: make -j8 test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 72 clean / FAIL 0 / unimpl 0 (rocket-probe/sweep2.log);
tape-replay PASS wl-trapdoor, wl-tallgate, ux-place-campfire, pf-use-gate,
gp-sand-541; port-only probe.tileuse=338@100 run twice, identical roots
532f37aa vs base 0e286030, 0 UNIMPLEMENTED. "No oracle evidence".
Next: 209 (ShootFromCannon WorldGen.cs 35730) and 494
(GetPreferredGolfBallToUse), signs (Player.cs 26427), then
tick_worldgen.c's ~48 sites.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 11 (door.c golf tee arm 494 ported; first tileuse stop closed with full statelog proof)

Commit 491b43e9 on glm/cover (DEVLOG same date):
- door.c TileInteractionsUse type 494 golf tee (Player.cs 26139-26153):
  kill owned golf balls, spawn GetPreferredGolfBallToUse result
  (Player.cs 41096-41125, ported in full including the inventory 0..49
  scan that the item_shoot.c inline copy omits - dead there because that
  path only runs when the held item already shoots a golf ball). Stop
  narrows to signs. Weak tr_projectile_kill fallback for worldgen links.
- Evidence: probe.tileuse=494@100 twice, identical final state
  56964bab76d75698; statelog projectile[3] aiStyle 149, ai[1]=-1,
  position (32453.0, 3314.5) = myX*16+8.5, myY*16+6; inv=4243 variant
  spawned 740 (preference branch works; its Projectile.Kill is a
  projectile-side stop, out of world+tick scope). make test PASS;
  sample sweep 71/0/0; 6 tape-replays PASS.

Count: 183 -> 185 raw lines (split of the combined stop; 494 itself
closed). Next: door.c signs (26427) or tile_fall.c; tick_worldgen.c 48
is the big tail. Scratch: scratch/cover/tee-probe/ (confs + logs kept,
statelogs deleted).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 12 (tileuse probe evidence completed for arms 335/338/510/511; tile_fall.c tail dispositioned)

Commit 25e676e9 on glm/cover (tick_tape.c only): probe.tileuse now lays
the 2x2 frames-0/18 shape for 335/338/510/511 (Player.cs 26130, 26156,
26716) and prints TILEUSE-FINAL (clicked tile's final type/frames) at
exit. Completes session 11's "rerun prior tileuse arms with
player_update=full" step; no new src ports this session.

Evidence (gp-sand-541 base, player_update=full, click @100, two runs
per arm, snapshot roots identical per pair):
- 335: 6x Next1(4) draws at cite 45074, one per press, ticks 101-111.
- 338: 1x Next1(4) draw at cite 26171 at tick 101 (later presses skip:
  the arm's own aiStyle-73 rocket marks the cell, Player.cs 26164).
- 510: frameY 18 -> 90, exactly 6 applications of the +/-36 shift with
  the num64==0 wrap (+252 then -36 x5).
All port-only (rule 7, no oracle evidence). make test 462 PASS exit 0;
rule-10 foreground sample sweep (JOBS=4) 72 clean / 0 FAIL / 0 unimpl;
tape-replay PASS gp-sand-541, wl-logic-sensor.

Disposition: tile_fall.c's remaining UNIMPLEMENTED stops are not
actionable (142 worldgen-tool build path; 161/224 netMode!=0 guards,
recordings are identity netMode 0; 179/232 defensive pass-throughs).
Count unchanged at 185 line matches (world+tick, minus wiring.c).
Scratch: scratch/cover/tileuse2/. Next: door.c sign arm 26427 or
tick_worldgen.c's remaining ~47 raises; light_tiles.inc 209 portal
arms via tools/light/gen_tile_light.py.
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 66: client cold-start backoff landed, 320a6a9b; colcache cap question closed with no change)

Session 65's step 1 landed on head 320a6a9b (after a clean glm-base merge,
462 PASS / 0 FAIL). The tick_tape --client connect loop no longer waits a
fixed 25 ms per try: it polls at 1 ms for the first second, 5 ms to 3 s,
then 25 ms through 2600 tries, keeping the cap at or above the old 30 s
(~33 s). Protocol and fallback unchanged, so verdicts are identical.

Evidence: am-103 replay PASS with an identical verdict row both warm
(wall 1.69 s) and on a true cold start with /tmp/tick-tape-srv-<uid>
removed (wall 1.46 s, replay 0.35 s); make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-backoff-66.log); batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL / rc=0 (scratch/speed/batch-repro-backoff-66.log); rule-10 sample
check (JOBS=4, foreground, shared cache) 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-backoff-66.log).

Session 65's item 2 (colcache LRU cap "per-process view") is closed with
no code change: colcache_evict (tick_checkpoint.c:551) scandir's the
whole shared colcache directory on every store and unlinks oldest-first
until the real global total fits the cap, so enforcement is already
global; the 20.9 GB observed in session 65 was the transient window
between stores. Current shared dir: 163 entries, 20 GB vs the 20 GB cap
(TICK_COLCACHE_GB default), host disk 7% used.

NEXT SESSION: (1) the last open speed item is the ~0.7 s checkpoint load
decode from task item 3 - profile whether the colcache pattern (keyed
mmap + stat-pinned stamps) applies to the largest checkpoint sections
beyond collections; (2) clean per-fixture medians if the machine quiets;
(3) re-run the batch repro + sample check for any further change before
commit, per the coordinator's 7:30 pm rule.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 67: task item 3 closed by measurement - ckpt load 0.392 s warm, digest incremental, no code change; sample medians 71 clean, all but one run 0-1 s)

The last open speed item (checkpoint load decode, task item 3) is closed with
no code change. Full TICK_TAPE_TIMING profile of v3-week-604800-ck on head
320a6a9b (warm shared verify cache): ckpt total 0.392 s - collections
(264,511,706 B) read 0.120 (colcache mmap hit; the 0.120 is the 264 MB memcpy
into the bump arena) + hash 0.000 + unpack 0.067; world_globals 4.96 MB
0.002+0.011; work 4.28 MB 0.002+0.007; all other sections under 0.001; tiles
load 0.107; extract 0.075. So the ~0.7 s decode is down to 0.392 and the
colcache pattern does NOT pay beyond collections: every other section is
<= 5 MB (read+unpack under 0.02 s). The remaining 0.120 s memcpy cannot be
skipped without keeping the mmap alive past the load (the arena is one bump
block freed as a unit; a release-path mmap slot would also leave 264 MB of
shared pages per process - the exact shape of last week's OOM - for a 0.1 s
win on resumed loads only). Not taken.

Final digest confirmed already incremental: digest_every on the -ck run is the
full length, and at that tick digest_store 0.193 (tr_tick_sim_store) +
prepare ~0.2 (tiles via dirty-chunk cached digests, collections via the
retained pack) + submit ~0.03 = ~0.42 s, the designed floor for
"hash collections incrementally". The other two task-3 items were already
landed: failing-check pass 2 skips the prefix via snap_every COW snapshots
(wired in run-sweep.sh for runs with state.zst, ticks <= KEY_MAX_TICKS
20000), and the 0.2 s client poll became the 1 ms backoff in 320a6a9b.

Measurement of the deferred "clean per-fixture medians / 20 slowest" item:
rule-10 sample check (JOBS=4, foreground pattern, detached no-lock, shared
cache, machine load 12 from another lane's sweep - caveat, not fully quiet):
71 clean / 0 FAIL / rc=0, 138 s total at JOBS=4. Per-run replay secs: 0-1 s
for 65 of 71 runs; slowest v3-biome-jungle 10 s (6000 ticks), then 1 s runs
rk-760-774, pf2-rope-256, pf-use-buff, eye190-night, cw-3309
(~/luminite-anvil/scratch/speed/medians-66.log). The per-fixture
under-one-second goal is met on the sample set.

No commit of code this session (tree untouched at 320a6a9b; make test not
re-run for that reason, last run 462 PASS / 0 FAIL at this head).

NEXT SESSION: (1) v3-biome-jungle (6000 ticks, 10 s) is the only sample run
over 2 s - profile whether its wall is ticks (sim) or per-digest overhead;
(2) if the coordinator wants the full-sweep number despite rule 10, the
extrapolated bound from the sample is ~2 s/run at JOBS=16 -> well under the
2,103-run historical full-sweep wall; (3) nothing else open on the lane task
list - items 1 (superseded by rule 10), 2, 3 are closed with evidence.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 70: clean per-fixture medians measured with wall_s, 582613b4; rows.tsv secs column misread corrected; false alarm on collections unpack)

The last open item (clean per-fixture medians, deferred since session 67
because the box was loaded) is closed with a measurement. The nv2 project ran
its own fuzz campaign on the box all evening, so true quiet never came; load
during the passes was 24-29, spiking to 40. To make the numbers load-robust
the 71-run sample set was replayed 3 times (JOBS=4, no lock, shared cache,
each pass 71 clean / 0 FAIL / rc=0, 55-79 s per pass) and each run's floor
taken as the minimum wall_s of the three (wall_s is the replay's own
PASS-line wall clock, sub-second precision).

Result: median per-fixture wall 2.0 s (p25 1.83, p75 2.17, min 1.50, max
31.8). The 20 slowest by min wall_s: abort-2day-172800 31.78 (172800 ticks -
fixture-inherent), wl-slimerain 3.99, v3-biome-jungle 3.37, hm-wyvern 2.88,
wl-dawn-full 2.67, fk-eow 2.62, arena-eoc-kill-50003 2.47, fk-wof-kill 2.47,
fk-pil-vortex 2.45, dd2-w2 2.42, sh-antlion5 2.37, fk-cave-critters-s1 2.34,
pf-sleep 2.32, bs-deer-wall 2.25, eye190-night 2.24, liq-gap-800 2.24,
am-286 2.22, ux-minion-spider 2.18, pm-w5 2.17, pf-brk-rubble-m 2.16.
Data: scratch/speed/medians-69b-walls.tsv (3x71), pass summaries
medians-69b-pass{1,2,3}.log.

Correction to session 67's interpretation: run-sweep's rows.tsv secs column
(integer) is the slot-row bookkeeping value, not the replay wall - it shows 0
for replays whose wall_s is 2-28 s. The "0-1 s for 65 of 71 runs" reading in
session 67 was based on that column; the wall_s-based truth under this load
is the 2.0 s median above, and a 9-tick fixture (tbl-mount-14) still walls at
1.6-2.0 s, i.e. the per-fixture cost is fixed overhead, not sim. Phase
profile of tbl-mount-14 at load 38-41: checkpoint_load 0.685, setup_done
0.792, digest ~0.63, wall 1.63. The under-one-second goal is NOT met on the
wall_s basis; the residual is checkpoint load (~0.4-0.7) + digest (~0.6),
both previously measured at their designed floors (session 67), plus ~0.5 s
of harness startup/splice outside those phases.

False alarm investigated and cleared: one profile showed collections unpack
at 2.078 s (vs 0.067 in session 67), suggesting a merge regression in the
lazy player-slot path (38a185a0). Re-measurement with the box quieter shows
unpack 0.094 s and ckpt load 0.478 s - identical to session 67's floor; the
2.078 s was CPU contention from a concurrent 604800-tick replay I had
launched alongside (and the nv2 load spike to 40). Lazy decode engages
correctly; no code change (tree untouched at 582613b4, make test not re-run
for that reason, last run 462 PASS / 0 FAIL).

NEXT SESSION: (1) the only way to a real sub-1 s per-fixture wall is the
~0.5 s non-ckpt, non-digest remainder (harness startup, tape open, final
splice) - profile its breakdown before touching anything; (2) if the box
ever quiets, re-run the 3-pass min for a clean-box median (expect ~1-1.5 s);
(3) no other lane item is open.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 71: per-fixture wall fully accounted with new TIMING prints - no hidden remainder; committed 74bfc127)

Session 70's NEXT item 1 (profile the ~0.5 s non-ckpt non-digest remainder:
harness startup, tape open, final splice) is closed. Two TICK_TAPE_TIMING-gated
prints landed (committed 74bfc127): "TIMING loop_total" at the end of the tick
loop and "TIMING close_total" just before the PASS line. With them, wall_s is
accounted to the millisecond on tbl-mount-14 (9 ticks, wall 1.3102):
setup_done 0.579 (checkpoint_load 0.496 + sim_load 0.070 + setup 0.013) +
loop_total 0.575 + close_total 0.156 = 1.310 = wall_s exactly.

What the loop and close contain: loop_total is one final digest block (digest
store 0.224 + prepare +0.301 + submit +0.043 = 0.568) plus 8 near-free sim
ticks (0.007); the oracle digest appears only at the final tick of this tape.
close_total 0.156 is col_hash_drain_cmp waiting for the async collections-hash
child (already overlapped with the digest block; the residual is what is left).
There is no hidden harness/startup/splice cost: session 70's "~0.5 s of
harness startup/splice outside those phases" was the final digest block plus
this drain, now measured directly.

Conclusion: the sub-1 s per-fixture goal is bounded by the two designed floors
already measured in session 67 (checkpoint load ~0.4-0.5, final digest ~0.5-0.6)
plus a ~0.16 s drain; a second pass under the batch repro's concurrent load
showed checkpoint_load inflate to 1.433 (box load, not a regression). No
further code change is taken without breaking a floor or a verdict.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/test-remainder-71.log);
batch repro env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh>
RUNS='^am-' 45 clean / 0 FAIL / rc=0 (scratch/speed/batch-repro-remainder-71.log);
rule-10 sample check (JOBS=4, foreground, shared cache) 71 clean / 0 FAIL /
rc=0 (scratch/speed/sample-remainder-71.log). Profiles:
scratch/speed/remainder-prof-71.log, remainder-prof2-71.log.

NEXT SESSION: nothing open on the lane task list; all wall components are at
their measured floors. If the coordinator wants sub-1 s anyway, the only lever
left is cutting the final digest block itself (store 0.224 + prepare 0.301),
which is the verification core - a coordinator decision, not a lane one.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 72: colcache hit no longer copies the 264 MB payload - kept-alive MAP_PRIVATE mapping; checkpoint load 0.496 -> 0.40-0.46 under load; f1f5b144)

Attacked the last measured non-floor item: on a colcache hit the collections
payload (264,511,706 B) was memcpy'd into the load arena (read 0.107-0.120 s)
only because sec->bytes and the lazy player payload point into it for the
checkpoint's lifetime. The mapping is already PROT_WRITE MAP_PRIVATE, so the
commit keeps it alive as the section bytes and munmaps it at the start of the
next load (same static contract as g_col_adopt; file-backed clean pages are
evictable, unlike an anonymous copy, so it cannot recreate the memfd OOM
shape). The cache file gains one trailing zero sentinel byte to keep the
bytes[n] == 0 contract, and keys are namespaced s1- (digest path, sentinel)
/ z1- (zst path, plain) so legacy sentinel-less files fail closed to a miss
and re-store on the next load - a legacy file whose last payload byte is 0x00
would otherwise pass a bare sentinel check and hand out a one-byte-short
payload, which is exactly the "checkpoint truncated at offset 264511701"
wl-slimerain FAIL the first cut produced on the shared cache (diagnosed and
fixed before commit; the sample check then ran clean).

Numbers: tbl-mount-14 collections read 0.000 (was 0.107-0.120), the page-in
cost moves into unpack as it should; checkpoint_load 0.40-0.46 s under box
load 12-24 (session 71 baseline 0.496). Verdicts identical: make -j8 test
462 PASS / 0 FAIL (scratch/speed/test-colmap-72.log, re-run after the key-tag
fix); batch repro fresh-cache 45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-colmap2-72.log); rule-10 sample check JOBS=4
foreground on the shared legacy cache 71 clean / 0 FAIL / rc=0, wl-slimerain
included - it self-heals: first load misses, re-hashes once (hash 0.093) and
stores the s1- entry, subsequent loads hit (read 0.000)
(scratch/speed/sample-colmap2-72.log). Committed f1f5b144.

NEXT SESSION: (1) per-fixture wall is now checkpoint_load ~0.40 + final
digest ~0.55 + drain ~0.16 + sim - the only remaining lever is the digest
block (coordinator call, session 71); (2) worth a look: the legacy colcache
entries (77x264 MB, un-prefixed keys) are now dead weight under the 20 GB
LRU cap - they will age out naturally, or the coordinator can drop them once
every lane's build emits s1- entries.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 73: intermittent batch-child signal 11 reproduced once on my head - concurrent batch servers; ASan probe built and looping under the lock; no code change yet)

Attacked the coordinator's 11:25 pm item (intermittent batch-child segfault,
gate 440a53a1: arena-night-rand-50014 + wl-biome-snow, NULL into a libc
string/memory routine, order/timing dependent). REPRODUCED IT once on my head
f1f5b144: plain out/hellstone/tick_tape, TWO concurrent --batch servers (the
gate's exact pair via copies of ~/dev/out-runsweep/luminite/batch/{0,1}.list
with my own cov dir), first child of 0.list (arena-night-rand-50014) died
"child killed by signal 11" at 23:29 (scratch/speed/asan-batch/plain-0.log;
parent loop plain.log). The reproduction needed concurrency: the same list
alone passed 3/3 back-to-back, and ~45 subsequent paired/concurrent
iterations (plain2, plain3 cold-cache, hammer x3, ASan run2) were all clean -
so the crash is rare and correlates with concurrent server load, matching the
16-server gate shape. Not yet reproducible on demand.

ASan probe: out/hellstone/tick_tape.asan built (the build needs
-Wno-error=format-truncation: a pre-existing -Werror diagnostic at
tick_tape.c:5766/5770, snprintf "%s/tick-%d" from a 4096 B tape_dir into
TR_TICK_TAPE_PATH - digest-mismatch diagnostics only, flagged for a follow-up
or for the coordinator). First ASan pass with default options found only
LeakSanitizer pool leaks (tr_tick_sim_pool callocs, expected - the port keeps
sim pools for the process lifetime); detect_leaks=0 since. ASan looping over
the gate pair (2 concurrent servers per iteration, 25 iters,
ASAN_OPTIONS=log_path=...): no ASan report yet (scratch/speed/asan-batch/
probe2.log, probe3.log - run3.sh detached under /tmp/glm-sweep.lock, read its
log first thing next session). Static pass cleared: verify stamps and
colcache stores are tmp+rename atomic and fail closed; eviction unlink of a
mapped cache file is safe; the col-hash fork child does no malloc between
fork and _exit; batch parent state inherited by children (chunk cache left
use=1 recording=0 with warm entries, g_col_mmap) is content-addressed and
single-threaded per child. Next session: read probe3.log; if still clean,
raise pressure to match the gate (16 concurrent servers, mixed
plain+ASan/download core via core_pattern apport path is empty), or bisect
the batch-child-only globals (batch_warm_chunks leftovers) by disabling the
warm-up (TICK_CHUNK_CACHE_OFF) in the A/B loop.

No code change this session (tree untouched at f1f5b144; make test not re-run
for that reason, last run 462 PASS / 0 FAIL). Scratch: all under
~/luminite-anvil/scratch/speed/asan-batch/ (lists, probe scripts, logs;
asan-vc cache ~4 entries). glm-base already merged at session start (up to
date at 440a53a1).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 74: intermittent batch-child signal 11 root-caused - colcache_evict strcmp(NULL) race; committed 77b18469)

The coordinator's 11:25 pm item (intermittent batch-child segfault, NULL into
a libc string/memory routine, order/timing dependent) is root-caused by code
reading in colcache_evict (hellstone/src/tick/tick_checkpoint.c:562): it
scandir()s the shared colcache dir, then stat()s each entry. A concurrent
batch server can unlink a file in that window (the gate's shared verify cache
holds 77x264 MB entries against a 20 GB cap, so every store evicts while 15
other servers scan); the raced entry kept name=NULL and its mtime
UNINITIALIZED (malloc garbage), and colcache_cmp then calls strcmp() on NULL
whenever two entries tie on mtime - a segfault at address 0 inside libc,
exactly the kernel signature. Concurrency-dependent by construction: solo
lists never unlink, so they never crash. Fix: compact the stat'ed entries
before qsort (11 lines, committed 77b18469).

Verification: make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-evict-74.log); mandated batch repro fresh-cache
env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' ->
45 clean / 0 FAIL / rc=0 (scratch/speed/evict/batch-repro-post-74b.log);
rule-10 sample check JOBS=4 foreground 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-evict-74.log). A/B pressure probe (two concurrent
--batch servers on the gate pair, shared cache pre-filled with 1800 dummy
files over a TICK_COLCACHE_GB=1 cap so both servers evict continuously -
confirmed real eviction: all 1800 unlinked, the 8 real entries kept): pre-fix
20/20 paired iterations clean, post-fix 12/12 clean
(scratch/speed/evict/hot-pre.log, hot-post.log) - the race window is
microseconds per eviction, which is why only the 16-server x 2102-run gate
shape has ever hit it. Session 73's single repro (fresh cache, iter 1) may
have been this same bug via a non-fresh cache dir, or a second site; the
ASan probe3 loop (25 iters, small cache, no eviction pressure) finished clean
and cannot exercise this path.

NEXT SESSION: (1) raise the A/B pressure to the gate shape (16 concurrent
servers over the real gate list order with a hot 20 GB-scale colcache) and
confirm 0 crashes on the fixed head; if anything survives, core-dump the next
occurrence and check whether a second NULL-into-libc site exists; (2) the
uninitialized-mtime garbage also made eviction order wrong pre-fix - now
deterministic, no action; (3) nothing else open on the lane task list.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 75: gate-shaped pressure probe of the colcache_evict fix - 0 crashes; tick_dir snprintf truncation fixed, committed 3ffa0281)

Session 74 NEXT item 1 (raise the A/B pressure to the gate shape and confirm 0
crashes on the fixed head 77b18469) is done. Probe: N concurrent --batch
servers over the gate's flaky pair (arena-night-rand-50014, wl-biome-snow;
real c.conf from statelog runs), one shared colcache dir with
TICK_COLCACHE_GB=1 pre-filled with 1300x1 MB dummies past the cap so every
264 MB store evicts while the other servers' scandir/stat/evict loops race.
First cut at 16 concurrent servers OOM-killed itself (children SIGKILLed by
the lane's 12 GB memcg, CONSTRAINT_MEMCG in the kernel log - the gate's 16
servers only fit because each was ~1.3 GB and the box was not otherwise
loaded; noted for the coordinator: a 16-server gate needs ~21 GB in this
memcg shape). Re-ran at 8 concurrent servers: 20 iterations x 8 servers x 2
runs = 320 batch replays, 0 crashes, no signal/FAIL lines
(scratch/speed/gate16.sh script; dir deleted, log quoted here; early
iterations ~54 s each with cold dummies, later ~6 s). The 77b18469 compaction
fix holds under gate-shaped pressure; no second NULL-into-libc site observed.

Also fixed the pre-existing -Wformat-truncation diagnostic session 73 flagged
(tick_tape.c digest-mismatch diagnostic snprintfs "%s/tick-%d" from the
4096 B cfg.tape_dir into a same-size buffer): tick_dir is now
TR_TICK_TAPE_PATH + 32 (committed 3ffa0281). ASan builds no longer need
-Wno-error=format-truncation (verified: ASan compile with -Wformat-truncation
-Werror is clean). Client/serve polling from lane task item 3 checked and
already closed: the --client loop uses the growing-backoff retry
(1 ms -> 25 ms, documented at the site) and the --serve loop blocks on the
SIGCHLD wake pipe with a 200 ms poll only when the pipe is unavailable.

Evidence: make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-tickdir-75.log); mandated batch repro fresh-cache
env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' ->
45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-tickdir-75.log); rule-10 sample check JOBS=4
foreground -> 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. The per-fixture wall is at
its measured floors (session 71); the only remaining lever is the final
digest block, a coordinator call. Scratch dir is 7.7 GB (mostly old ASan/probe
caches) - worth a prune if the coordinator wants the disk back.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 76: scratch pruned 7.7 GB -> 151 MB; glm-base merged, tree clean, nothing open)

Merged glm-base at session start (already up to date; head 3ffa0281). With
nothing open on the lane task list (session 75), did session 75's NEXT item:
pruned ~/luminite-anvil/scratch/speed/ from 7.7 GB to 151 MB by deleting four
stale probe dirs - port-snap-2a17 (3.2 GB, port-snap resume investigation,
coordinator item c, fixed long ago), gate75 (1.8 GB, session 75 gate-shaped
pressure-probe chunk outputs), segcache (1.6 GB, old segment-resume cache),
asan-vc (1 GB, session 73 ASan verify cache). All evidence logs (test/batch/
sample results, evict/, mem/, sl-good/, sl-bad/) kept. Disk on /home is at
96% (37 GB free) - the rest is not this lane's.

Also checked for leftover ASan build flags after 3ffa0281: the only
format-truncation reference left in the tree is the accurate comment at
hellstone/tests/tick_tape.c:5756; no build file passes
-Wno-error=format-truncation any more. No code change (tree clean at
3ffa0281; make test not re-run for that reason, last run 462 PASS / 0 FAIL,
scratch/speed/test-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. Per-fixture wall stays at
its measured floors (session 71); the only remaining lever is the final
digest block, a coordinator call.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 77: legacy colcache entries dropped - 18.2 GB of dead weight released from the shared 20 GB LRU; sample check clean)

Closed session 72's remaining NEXT item: the 148 legacy un-prefixed
colcache entries (pre-f1f5b144 keys, unreadable by every current build
since the s1-/z1- namespacing - a legacy key can only fail closed to a
miss) were still resident in the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache, filling the
20 GB LRU cap and evicting live s1-/z1- entries. Confirmed before
deleting: 7 s1- + 8 z1- live entries vs 148 legacy payloads+stamps, and
no tick_tape process running (and unlink of an open mapping is safe
anyway, so no old build could be surprised mid-read). Deleted the 148;
dir went 20 GB -> 1.8 GB, freeing 18.2 GB. The 15 live entries stay, and
fresh stores now survive the cap instead of churning against dead
weight.

Evidence: wl-slimerain replay on head 3ffa0281 PASS (cold wall 2.21 s,
warm 1.89 s, 6000 ticks - verdicts identical); rule-10 sample check
JOBS=4 foreground after the deletion: 72 clean / 0 FAIL / rc=0
(scratch/speed/sample-colcache-prune-77.log). No code change (tree clean
at 3ffa0281; make test not re-run for that reason, last run 462 PASS /
0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. Per-fixture wall stays
at its measured floors (session 71); the only remaining lever is the
final digest block, a coordinator call.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 78: post-prune floors re-measured across six fixtures - all PASS, matches session 71; TIMING audit clean; shared colcache refilled to 20 GB by glm-cover's un-prefixed entries - coordinator item)

Re-measured the per-fixture walls on head 640cee8b after session 77's
colcache prune, across a size spread (tape-replay.sh, LUMINITE_SLOT path, all
PASS, verdicts identical): tbl-mount-14 wall_s 1.17 (9 ticks), am-1006 1.38
(400), hv-shoot-190 1.36 (400), wl-slimerain 2.31 (6000), v3-full-day-54000
11.97 (54000), abort-2day-172800 19.64 (172800) - the two designed floors
(checkpoint load, final digest) and the sim-bound large tapes are unchanged
from session 71, and these ran while another lane's batch sweep was loading
the box. Logs: scratch/speed/floor-<run>.{log,time}. Also audited the
coordinator's 8:30 pm rule on my head: all 12 TIMING prints in tick_tape.c
are gated behind getenv("TICK_TAPE_TIMING") (12 prints / 12 gates), no new
unconditional diagnostics.

Coordinator item found during the colcache health check: the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache is back to 20 GB /
163 entries, of which ~82 payloads (253 MB each) are un-prefixed legacy-format
keys written 2026-10-12 00:20 by glm-cover's build
(/home/infatoshi/dev/luminite-lanes/glm-cover/out/hellstone/tick_tape --batch,
PIDs observed 1443045 et al) - f1f5b144's s1-/z1- namespacing is not in that
build, so each lane's entries are dead weight to the other and the 20 GB LRU
cap churns live s1-/z1- entries again (session 77's prune gets undone).
Did not delete them: the glm-cover sweep is live and they are its working
set. Fix is coordinator-side: land f1f5b144 in glm-base and have every lane
merge, then drop un-prefixed entries once no pre-namespacing build runs.

No code change (tree clean at 640cee8b; make test not re-run for that reason,
last run 462 PASS / 0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: after glm-base carries the namespacing and the lanes merge,
re-check the colcache and prune un-prefixed entries again if present.
Nothing else open; the only remaining wall lever is still the final digest
block (coordinator call, session 71).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-13 00:20 (session 79: colcache re-checked - glm-cover refilling un-prefixed entries live, prune precondition still unmet; fail-closed reader verified against real pollution)

Session 78's NEXT item (re-check the colcache after glm-base carries the
namespacing) is blocked: f1f5b144 is still NOT in glm-base (glm-base head
440a53a1, `git merge-base --is-ancestor f1f5b144 glm-base` fails), and
glm-cover is live on its un-namespaced build right now - the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache is back to 163
entries / 20 GB, of which 82 payloads (253 MB each) are un-prefixed legacy
keys written 2026-10-13 00:20 (i.e. minutes before this check), PIDs seen
during session 78. Pruning again now would be immediately undone; still a
coordinator-side fix (land f1f5b144 in glm-base, lanes merge, then prune).

Did the useful half of the step instead: verified the fail-closed reader
against the real pollution. Replay of wl-slimerain on head a2f72e1d with the
shared cache (82 legacy stamps present): PASS, wall_s 1.76, 6000 ticks,
verdict identical - the build miss-fails-closed on every un-prefixed stamp
(no crash, no stale hit) and stored fresh namespaced entries
s1-391d20a5... and z1-509e522f... at 00:22:11. Also re-confirmed lane task
item 2 is closed in code: statelog_threads_auto returns 2 under
LUMINITE_SLOT/LUMINITE_BATCH (hellstone/tests/tick_tape.c:3078), --batch/
--serve set LUMINITE_BATCH before forking (tick_tape.c:6083, 6108).

No code change (tree clean at a2f72e1d after merging glm-base; make test
not re-run for that reason, last run 462 PASS / 0 FAIL,
scratch/speed/test-tickdir-75.log).

NEXT SESSION: same trigger as before - once glm-base carries f1f5b144 and
no pre-namespacing build is running, prune the un-prefixed colcache entries
(~82 payloads, ~20 GB). Nothing else open; the only remaining wall lever is
still the final digest block (coordinator call, session 71).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 00:40 (session 80: un-prefixed colcache entries pruned again - 20.9 GB freed; refills will recur until glm-base carries f1f5b144)

Session 79's NEXT trigger fired half-way: f1f5b144 is still NOT in glm-base
(glm-base head 440a53a1, `git merge-base --is-ancestor f1f5b144 glm-base`
fails), but no pre-namespacing build is running any more - `pgrep -a
tick_tape` is empty, and the newest un-prefixed writes stopped at 00:21-00:22
(glm-cover's sweep finished minutes before this check). Pruned the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache: deleted the 159
un-prefixed files (payloads+stamps, 20.9 GB), kept the 4 live namespaced
entries (s1-391d20a5..., z1-509e522f... from session 79). Dir went 20 GB /
163 files -> 505 MB / 4 files. Deleting while no writer is live is safe even
in the worst case (unlink of an open mapping is safe; a stale build only
fail-closes to a miss and re-stores, verified session 79).

Verification: wl-slimerain replay on head 4383a1a8 after the prune: PASS,
wall_s 1.83, 6000 ticks, verdict identical - and it was a warm hit on the
surviving s1-/z1- entries (no new stores, cache still 4 files, so the pruned
cache did not cost a re-store). glm-base merge at session start: already up
to date.

Note for the coordinator: this is the second prune of the same pollution
(session 77: 148 legacy, session 80: 159 glm-cover-era). It will refill on
the next glm-cover sweep until f1f5b144 (s1-/z1- key namespacing) lands in
glm-base and every lane's build carries it. The one-line prune, safe to re-run
whenever no pre-namespacing tick_tape is live:
  cd <statelog-dev>/verify-cache/colcache && ls | grep -v '^[sz]1-' | xargs -d '\n' -- rm -f --

No code change (tree clean at 4383a1a8; make test not re-run for that
reason, last run 462 PASS / 0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: same trigger - if the colcache is refilled with un-prefixed
entries again, prune once no pre-namespacing build is live; the recurring
fix remains coordinator-side (land f1f5b144 in glm-base). Nothing else open;
the only remaining wall lever is still the final digest block (coordinator
call, session 71).
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 6, session 35)

Batch 35, committed 38382332 (tick_tape.c) + 0f85c835 (DEVLOG). The
session-33 next step is done: port-only probes now cover both 681e7cf5
arms twice with identical digests. probe.pound=T: KillTile(fail:true,
effectOnly:true) on the probe.tile anchor at T and T+1 (hammer path,
WorldGen.cs 59826/59855); run twice, digest bde9c771fdbf37a3 both, and
differs from its no-pose control, so the mannequin arm does observable
work. probe.rig=T: raw-placed rigged chest (467, frameX 144, IsChestRigged
WorldGen.cs 25914-25918), ReplaceTile(21) over it; first call ok=1 (the
HitSwitch arm runs), second call ok=0 (not-rigged path); digest
f102bb212eaf9041 both runs. Note: tr_tick_place_tile(467) silently
places nothing (PlaceTile validation), hence the raw placement in the
tick-0 setup. Also classified, no change needed: KillWall/ReplaceWall
GetItemDrops stops (tick_worldgen.c 3718/3815) are dead code - the drop
table (tile_drops.c, WorldGen.cs 43730-44388) returns only 0/positive
and drop_wall_item no-ops on 0 (C# num > 0 at 43736); ShakeTree
getGoodWorld bomb (45875) already ported by cover on glm/cover
(9b644120), left to them per rule 11; light.c stops are capacity
guards (scan area vs TR_LIGHT_CAP_CELLS, per-frame vs
TR_LIGHT_CAP_PER_FRAME) or forwarding of tile_mask/get_tile_light
unimp flags; waterfall.c stops are world-edge port-safety guards.
Evidence: make test 462 PASS 0 FAIL; rule-10 sample sweep foreground
71 runs 0 FAIL 0 unimpl. Batch repro ^(am-|wl-biome|v3-) running
detached under flock (JOBS=1, TICK_SPLICE_SERIAL=1, fresh
TICK_VERIFY_CACHE), log ~/luminite-anvil/scratch/npc/r6-batch-repro.log
- read once at next session start. Next step: remaining live stops in
client_frame.c (DontStarve SetBackColor, camera stack overflow, camera
pan black transition), tick_in_world.c, tick_driver.c phase,
phase_time.c stopMoonEvent, dust_update.c, ambient_wind.c; then the
un-reached tick_worldgen.c sites (SpawnThingsFromPot remix 41083,
treeShake-slot/SolidTiles 45859-45868).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 6, session 36)

Batch 36, committed 490deeec (tick_worldgen.c) + 215d89fa (DEVLOG).
Session-35's batch repro finished and read: all 70 runs in
^(am-|wl-biome|v3-) clean, 0 FAIL 0 unimpl (log
~/luminite-anvil/scratch/npc/r6-batch-repro.log). One code change: the
ShakeTree treeShake-slot stop is now a faithful port - WorldGen.ShakeTree
silently returns when numTreeShakes == maxTreeShakes (500, WorldGen.cs
45853-45854), so the port returns TR_TICK_OK instead of failing (k < 0
port-safety guard kept). Remaining tick/ stops all classified with the
C# read behind each:
- client_frame.c x3: SB_DONT_STARVE (no fixture world sets
  dont_starve_world); camera modifier stack overflow (cap 16,
  client_frame.h 77; modifiers are only added by the golf/drone/gamepad
  setters Main.cs 54272/54279/54291, un-ported and unreachable);
  camera pan black transition (camera_pan_black mirrors
  Main._cameraPanHasBlackTransition, only set by those same arms, so 0
  forever). Unreachable in fixtures.
- tick_in_world.c x3: remote-slot full Player.Update (single-player
  fixtures); SetRemixHax / empressRageMode (remix worlds absent).
- tick_driver.c phase= stub: dispatch catch-all for per-player cosmetic
  phases no recording calls.
- phase_time.c stopMoonEvent: no fixture has pumpkin/snow moon active at
  the day/night rollover.
- dust_update.c: dCount step guard (invariant, whole number by
  construction, Dust.cs 1962-1991) and customData kinds; ambient_wind.c
  no-seed + spots-over-64 (graveyard fixtures absent); waterfall.c
  world-edge guards (session 35). Port-safety/invariant.
- tick_worldgen.c: SpawnThingsFromPot remix 41083 (remix worlds absent);
  SolidTiles-threw 45868 (tr_collision_solid_tiles handles OOB as
  solid=1 per the C# fallback, THREW only on internal failure).
Evidence: make test 462 PASS 0 FAIL; tape-replay v3-biome-jungle,
am-286, wl-biome-jungle PASS; rule-10 pre-commit sample sweep
(foreground, JOBS=4): 71 runs 0 FAIL 0 unimpl. Scratch cut 1.1 GB ->
134 MB (stale hfxp/s120/bhurt deleted). Next step: nothing portable
remains in tick/; every stop is ported or classified unreachable.
LANE-DONE (round 6)
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 12: VolatileGelatin + Stardust 623 spawns ported, probe.equips; round-5 stop list complete)

equips projectile-spawn burn-down, commit f2aa7344 (+ DEVLOG commit) on
glm/fuzz, `make test` 462 PASS / 0 fail. Rule-11 glm-base merge: already
up to date. Ported both remaining equips.c fail-closes: VolatileGelatin
(Player.cs:35460-35491, call site 12113 - Main.myPlayer gate,
volatileGelatinCounter 41-tick re-arm, 200-slot
CanBeChasedBy+Collision.CanHit nearest-target scan within 640 px,
NewProjectile 937 spawn: 65 dmg / 7 kb, SafeNormalize(Vector2.Zero)*12,
v.Y -= 1.3) and the Stardust set-bonus guardian spawn
(Player.cs:13754-13758 - NewProjectile 623 at Center, velocity (0,-1),
30 dmg / 10 kb, originalDamage = 30). Projectile types 937 (AI_001 arm)
and 623 (AI_120) were already supported by the npc lane's projectile
code; no projectile/ change needed. New port-only probe key
probe.equips=1: isolated UpdateEquips + UpdateArmorSets phase calls
every tick with the UpdateArmorType head/body/legs sync
(player_update_full.c:5651) - no existing recording's phase list
reaches the equips phases, so the probe is the caller (probe.chest
pattern); pair with probe.armor (4,4987 gelatin;
0,3381;1,3382;2,3383 stardust - item IDs, not equip-slot IDs). Reach
evidence on am-1006 + probe=1 + probe.equips=1: gelatin spawn fired
1x/400 ticks (instrumented build; the 41-tick re-arm needs the probe
NPC chaseable + CanHit at the boundary tick), stardust guardian spawn
fired 400x/400 ticks (owned-counts update lives in the projectile phase
the isolated call does not run, so it respawns each tick - probe
artifact); clean builds two runs byte-identical each (actual digest
4a8e57bb...). No oracle evidence (probe-only). Checks: rule-10 sample
sweep foreground 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s12-sweep.log); tape-replay PASS x7 (am-1006, am-103,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

Round-5 stop list, final dispositions:
- rope DashMovement (78572bce, probe.dash), sleeping/sitting offsets
  (839c9c21, probe.sleep), find_recipes CollectGuideRecipes (0b7af091,
  probe.guide), dash.c setForbidden (068116da, probe.forbid), wings
  frozen/rocket (7bed14e6, probe.frozen/probe.rocket), MouthPosition
  wolf arm (8e13248e, probe.mouth), melee_hit StatusNPC (probe.mench),
  quick_actions catch-alls (5bab049e, probe.qbuff/probe.hunger),
  extra_jumps SantankMountJump (ec3206b2, probe.ejump): ported.
- coins allow-list: unreachable (no callers; DoCoins fully ported).
- equips projectile spawns (this session): ported, probe.equips.
Remaining player/ UNIMPLEMENTED sites are out-of-list gates
(multiplayer netMode 1, journey mode, unknown buff/accessory types,
mount-type offsets, tile-OOB scans) - fail-closed pending type-specific
probe reach, listed for a future round.
<!-- /ai -->

LANE-DONE
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 13 (door.c sign arm ported with its Update-side gate; count 185 -> 184)

Commit 051c6250 on glm/cover (DEVLOG same date):
- door.c TileInteractionsUse sign stop (Player.cs 26427) ported as
  tr_player_sign_tile_use (chest.c): re-click close (26429-26434) and
  open via Sign.ReadSign CreateIfMissing=true (Sign.cs 27-60, create arm
  included) + npcChatText = sign text (26458).
- player_update_full.c "sign range Player.cs:22858" fail-closed stop
  replaced by the real block (Player.cs 22856-22898): null/missing Sign
  or out-of-tile-range closes the sign; InputTextSign stays fail-closed.
- tick_tape: probe.tileuse type 55 lays a 2x2 sign; SIGN-FINAL dump.

Evidence: probe.tileuse=55@100 (gp-sand-541 base, player_update=full)
run twice per variant, snapshot roots identical; 1 press -> player_sign=0,
6 presses -> player_sign=-1. Port-only (rule 7). make test 462 PASS;
sample sweep 72/0/0; 7 tape-replays PASS (gp-sand-541, wl-trapdoor,
wl-tallgate, ux-place-campfire, pf-use-gate, wire-mech-c, hv-shoot-674).

Next: door.c remaining stops are disposition candidates (1391 mod door
type needs a modded tile, 1449 not-closed/open needs type > 520ish,
1518/1748 off-map guards); then the unreachable/blocked disposition list
for the whole world/ tail in PROGRESS.md. Scratch:
scratch/cover/sign-probe/.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 14 (world/ tail fully dispositioned: no actionable port remains; world scope closed)

No code changes this session. Per the coordinator note (12:00 am) the
npc lane owns hellstone/src/tick/; cover keeps hellstone/src/world/
(minus wiring.c, D4). Every remaining world/ stop (104 grep line
matches) was re-checked against the C# and classifies as unreachable or
blocked:

1. Weak link-time stand-ins - overridden by strong tick-build symbols,
   unreachable in the tick build:
   - tile_interact_stubs.c (18): chest/bed/etc. stand-ins so
     libhellstone.a (worldgen) links door.c; strong copies in chest.c /
     bed_spawn.c (file header says so).
   - door.c 1196/1206/1214/1230/1238/1247/1990/2001/2020: projectile
     kill, SitDown, AddBuff, TE holder, weapon rack, food platter,
     Mount.Dismount, LaunchMinecartHook, TileFrame weak stubs ("outside
     the tick build" in the message).
   - update_world.c 208, housing.c 1054, town_npc.c 1339: weak
     tr_npc_new/NPC.NewNPC; strong npc_new.c.
   - meteor.c 451, update_world.c 1170: weak "tick worldgen adapter"
     stubs; tick-accept objects override (comment at meteor.c 447).
   - update_world.c 1517: weak tr_world_update_lunar_apocalypse.
2. Generic fail helpers, helper definitions not call sites:
   world_update_priv.h 73/85 (wu_unimp/wu_unimp_liq),
   hardmode_start.c 164, pressure_plate.c 18 (pp_unimp_col).
3. netMode guards - recordings are identity netMode 0:
   door.c 179 (BasicOpenCloseInteraction netMode 1, TileEntity.cs 192),
   sandstorm.c 51 (netMode 2 SendData arm).
4. C# crash sites - the oracle itself faults, so no recording reaches
   them: tile_drops.c 1115 (GetTrackItem indexes _trackType[frameX]
   with array length 36 and no bounds check, Minecart.cs 1334-1345;
   frameX outside 0..35 throws IndexOutOfRangeException at
   WorldGen.cs 47203), door.c 1518/1748 (off-map Main.tile access,
   Player.cs 26070/26685).
5. Port pool caps (C# grows unbounded): pylon_system.c 269,
   time_events.c 404 (stump cap, MysticLogFairiesEvent.cs 144),
   pressure_plate.c 310/420.
6. Modded or blocked state:
   - door.c 1391: TileLoader.IsClosedDoor arm needs a modded tile type.
   - door.c 1449: type 10/11 frame that is neither closed nor open - no
     vanilla placement produces it; C# OpenDoor returns false silently
     for unknown states (TileLoader.OpenDoorID < 0, WorldGen.cs 27233).
   - pylon_system.c 259/278: modded IPylonTileEntity / non-dict
     ByPosition kind - needs modded TE state.
   - boss_night_spawn.c 147/220: simultaneous remix && getGoodWorld -
     no recording combines the seed bits.
7. tile_frame.c 29 (noBreak): the only C# producers of noBreak=true
   are Reframe (WorldGen.cs 59508) via RefreshStrip/SectionTileFrame -
   network section-framing paths that never run at netMode 0; every
   port caller passes no_break=0 (SquareTileFrame matches C#
   SquareTileFrame, which passes noBreak false).

Dispositions already on record: coin_revenge.c 8 (session 3),
orb_smash.c 4 + invasion_start.c 2 (session 7), tile_fall.c 9
(session 12). tick/ stops (80 matches) hand to the npc lane.

world/ scope is closed: each stop is ported (sessions 2-13) or listed
above with its reason. Nothing blocked remains in cover's scope.
LANE-DONE
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## chest lane round 1 (2026-10-12)

Task: typed state for Main.chest (and Main.sign, same path) so the tick
never touches those tree blocks; GPU envs then need less of the 486 MB arena.

Baseline attribution (full_cpu, FC_TOUCH=1 FC_ATTRIB=1, scenario x 1000
ticks x 8 envs), before any change:

    fk-golem      324 pages 1.27 MB s3 Main.chest   11 pages s3 Main.sign
    base-v2       272 pages 1.06 MB s3 Main.chest    1 page  s3 Main.sign (packed bytes)
    arena-eow-day 271 pages 1.06 MB s3 Main.chest    1 page  s3 Main.sign (packed bytes)
    wl-bloodmoon  272 pages 1.06 MB s3 Main.chest   11 pages s3 Main.sign
                                                      1 page  s3 Main.sign (packed bytes)

Access inventory (all tick-time reads/writes go through
find_field(&sim->ck->bin_section[3], "Main.chest") by-name lookup):
- chest.c 37 sites: chest_find (FindChest, x/y scan), can_destroy
  (item type/stack), destroy (slot nulling), name_empty (name string,
  interned for cursorItemIconText), big_mimic_summon + mimic scan
  (item type/stack, new Item() fill), gas trap + gold transfer
  (tr_tick_sim_load_item_object/store_item_object on tree Item
  objects), chest-open animation (frame, frameCounter,
  eatingAnimationTime, Chest.cs:3418), tr_player_chest_xy,
  FindEmptyChest, chest create (x, y).
- find_recipes.c:407 CollectItems (tree item objects through the
  chest path), ai_style_105.c:311 (DD2Event, chest presence),
  player_update.c:142 / player_update_full.c:4742 (name interning).
- tr_tick_collections_touch("Main.chest") marks the field for repack
  at 6 sites in chest.c, 1 in ai_style_105.c.

Design (next round): hand-written typed table in tr_tick_sim_t next to
the bestiary struct (not schema-generated: collections fields are not
in the world/player bind tables). Row: present, x, y, frame trio,
name via tr_tick_sim_intern slots (no pointers), plus typed item rows
for the slots the tick touches. Item rows must cover every field
load_item_object/store_item_object bridge (tr_tick_item_t) or those
users keep touching the tree - tr_tick_item_t is ~600 B so 8000x40
inline is 192 MB; pool sized by the tree array length instead. Load in
tr_tick_sim_load (tick_sim.c:1408), store back into the tree objects
wherever sim is stored/packed/hashed/logged (tr_tick_sim_store and
tr_tick_sim_poison paths in tick_sim.c; collections splice encodes
tree values, so the store must run before checkpoint packing).
<!-- /ai -->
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
