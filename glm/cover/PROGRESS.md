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

<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 3 (2 fail-closed sites ported: coin_revenge SpawnEnemy sentinel + ReplaceTile rigged chest; dispositions listed)

Merged glm-base (PROGRESS.md conflicts resolved with the union merge
driver - the file is append-only per lane and glm-base carries no cover
entries). Two sites ported, commit 3ce40c37, DEVLOG bbc7debc on glm/cover:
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
## 2026-10-11 - cover round 4, session 7 (1 fail-closed site ported: orb_smash KillTile_MakeTileDust dust arm)

Commit 28df0bcb on glm/cover (DEVLOG entry same date):
- orb_smash.c tr_tick_orb_kill_tile_dust: the "UNIMPLEMENTED
  KillTile_MakeTileDust Dust.NewDust WorldGen.cs:51011" stop is gone.
  The per-dust loop calls tr_npc_dust_new (combat.c, Dust.NewDust
  Dust.cs 144-273) directly; the local dust_on_screen cull helper was
  deleted (the cull and the Main.rand draws live inside
  tr_npc_dust_new). Dust type per WorldGen.cs 50923-50924: crimson
  (frameX >= 36) is 5 with no genRand draw; corruption draws Next(2)
  -> 1 or 14, cite 50924 on the draw.
- tick_tape.c: new probe.orb = T. Tick T-1 lays a 2x2 tile-31 orb at
  +3..+4 columns on the two rows above the feet and selects Pwnhammer
  367 in slot 0 (tile 31 is a hammer tile: item_tools.c
  actually_use_tool's explicit "Type 31 is world-orb-smash" branch,
  Player.cs 38164-38201 - pickaxe 2786 does not break it). Ticks
  T..T+11 left-click pulse the orb with a screen-relative mouse
  (orb world px minus sim->world.screen_position; probe.screen
  re-centers per tick; tileTarget = (mouseX + screenPosition.X)/16,
  Player.cs 14227).

Evidence: gp-sand-541 base, probe.orb=100, probe.screen=1, 200 ticks,
rng_trace_gen=1 (confs scratch/cover/orb-dust/). Run twice + variant b:
all three snapshot.json root hashes identical e0644fc3...80ba; rng-gen
trace shows exactly 3 draws at genRand cite 50924 at tick 101 (the
fail=3 dust loop); runs PASS with no UNIMPLEMENTED. make -j8 test 462
PASS 0 FAIL; rule-10 foreground sample sweep (JOBS=4) 71 clean /
FAIL 0 / unimpl 0; tape-replay PASS gp-sand-541, hv-shoot-674.

Dispositions (unreachable in the tick build, keep as-is):
- orb_smash.c weak tr_item_new_item / tr_npc_spawn_on_player: weak
  link-time fallbacks for world unit tests, overridden by strong
  tick-build copies (item_new.c 523, spawn_boss.c 380).
- invasion_start.c:127: dead in the tick build - the caller gates
  event types 2-4, type 1 goblins run inline at update_world.c
  1095-1107 (SetEventFlagCleared NPC.cs 60087-60098), and the C# has
  no other event types at that arm.
- waterfall.c 6 world-edge stops (Main.tile[i-1,j] etc. with no bounds
  check, WaterfallManager.cs 71-180/374-410): the oracle itself
  crashes out-of-bounds there, so no recording can reach them.

Count: 179 -> 177 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: tick_worldgen.c's remaining ~47 direct raises
(ShakeTree, KillTile 334 rack, pot SpawnThingsFromPot, CheckNxNWall
3x3, TEWeaponsRack 334, TEItemFrame DropItem, ...), then the
unreachable/blocked disposition list for the tail. Scratch:
scratch/cover/orb-dust/ (logs + confs kept, statelogs deleted).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 10 (door.c cannon arm 209 ported; tileuse probes need player_update=full - sessions 8-9 probe evidence was weak)

Commit 9b0b6f6e on glm/cover (DEVLOG same date):
- door.c TileInteractionsUse type 209 (Player.cs 26649-26700): 4x3
  barrel shift then ShootFromCannon via the existing
  tr_world_shoot_from_cannon (wiring.c) when num53 3/4 and num54 == 2.
  Stop narrows to 494 + signs. Off-map shift fails closed.
- Finding: tileuse probes must set player_update=full - the strip
  stream never calls player.LookForTileInteractions, so the session
  8-9 dresser/rocket probe roots differed from base only because of the
  laid tile, not because the arms ran. Arms 216/335/338/510/511 remain
  reachable; rerun their probes with player_update=full before citing.
- Newly exposed fail-closed: light_tiles.inc tile 209 portal arm
  (TileLightScanner.cs:353/359, generated file; fix via
  tools/light/gen_tile_light.py). Bunny probe stops at tick 102; the
  101-tick run passes with the shot spawned.

Evidence: make test 462 PASS; sample sweep (JOBS=4) 71 clean / 0 FAIL /
0 unimpl; 10 tape-replays PASS; probes: plain cannon root 5a35770b ->
69a49f3f (frameY +54), bunny fires projectile 601 vel (0,-3) - the
exact ShootFromCannon angle-4 signature - identical over two runs.

Count: 181 -> 179 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: rerun prior tileuse arms with player_update=full as
evidence; then door.c 494 (golf tee) or tile_fall.c 162/225;
light_tiles.inc 209 portal arms via the generator.
<!-- /ai -->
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
