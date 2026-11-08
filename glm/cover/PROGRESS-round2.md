(round 2 task started 2026-10-11 06:20)
(round 2, 2026-10-11, ~07:00 MT)

Ported two of the four fuzz-routed projectile stop sites; commits 13e84eca,
6f083eb5 on glm/cover.

1. Projectile.cs 34151 (26 fuzz stops): ai_style_161.c RotatedRelativePoint
   fail-closed arms replaced with delegation to the shared
   tr_player_rotated_relative_point (Player.cs 2941-2965). Evidence: probe
   sessions pf-sc-2122 and pf-sc-2762 re-run PASS 3000/3000.
2. Projectile.cs 53485 (1 fuzz stop): Kill type 385 ai[1]>=1 Cthulhunado arm
   ported (tile scan + type 386 spawn, Projectile.cs 53485-53515). Evidence:
   pf-sc-0235 re-run PASS 3000/3000.
3. Projectile.cs 44322 (2 stops): root-caused, not ported. Type 195 Pygmy
   Spear reaches AI_026 walk_frames because the child NewProjectile takes the
   parent pygmy's own slot 8 (active flag false at scan) - NewProjectile 9159
   admission territory, npc lane's assignment. fail_line now includes the
   projectile type (sessions pf-sc-0186/pf-sc-2228 still stop).
4. Projectile.cs 16716 aiStyle=89 (2 stops): NOT ported yet - AI_089 body at
   Projectile.cs 24749-24848 read and scoped (alpha/scale timer, dust 228,
   NPC.NewNPC 454/521 at ai[0]==300, Kill at 320). Next step.

Gates: make -j16 test PASS; replays rk161, iv161, ux-sandshark, hv-shoot-674
PASS. Sweep skipped: load avg 116, /tmp/glm-sweep.lock busy (rule 10).
Next step: port AI_089 (Projectile.cs 24749-24848) into a new
ai_style_089.c, register in vanilla_ai, verify pf-sc-1002 passes 3000 ticks.
(round 2, 2026-10-11, ~07:50 MT)

Ported the last fuzz-routed projectile stop site; commits 6f083eb5, c64fb723
(glm-base merge) and the aiStyle 89 commit on glm/cover.

4. Projectile.cs 16716 (aiStyle 89): DONE. New hellstone/src/projectile/
   ai_style_089.c ports the full AI_089 body (Projectile.cs 24749-24848):
   alpha/scale timer, rotation += PI/210, dust 228 ring at alpha==0 and
   center dust at ai[0]>=60 with the exact RNG draw order, NPC.NewNPC 454/521
   at ai[0]==300 behind AnyNPCs(454) and netMode!=1, Kill at 320, flag39 kill
   when the tracked NPC slot is gone or not 439/454/521. Wired: vanilla_ai
   dispatch, kill-visuals no-arm entry, owner-block exemption (type 490 has
   no Kill drop arm in Projectile.cs 57066-57600), tick.mk, headers.

Evidence: make -j16 test PASS; probe=1 probe.projectile=490 on the
hv-shoot-674 base runs clean 300 ticks (NO ORACLE EVIDENCE: no recording
spawns type 490); fuzz session pf-sc-1002 (was an aiStyle 89 stop) re-runs
PASS 3000/3000; replays hv-shoot-674, rk161, iv161, ux-sandshark PASS.

Round 2 sites all addressed: 34151 ported, 53485 ported, 16716 ported,
44322 root-caused to NewProjectile 9159 admission (npc lane's site; Pygmy
Spear child takes the parent's slot). Sweep skipped: load avg 117 (rule 10).

LANE-DONE
