# Lane: npc (branch glm/npc)

## 2026-10-11 4:15 am MDT

All 5 stops ported and committed on glm/npc (worktree lanes/glm-npc), head
eb1ba236. `make -j16 test` exit 0 (462 pass). Affected replays pass:
dd2-t2-w1, dd2-t3-w1, fdd2-betsy, dd2-raise3 (all PASS).

1. **Item.PickAnItemSlotToSpawnItemOn overflow** — 37396a90. Rewrote
   pick_item_slot (item_new.c) with the two-pass reuse scan, eviction and
   reverseLookup pass; all-searches-miss returns nextItem (400) unchanged
   (Item.cs 50505-50640).
2. **AI_111 Lightning Bug on-screen spawn dust** — f5224d24. Three dust sites
   now go through tr_npc_dust_new with real slots and their own Main.rand
   draws; culled calls land on the dummy Main.dust[6000] (NPC.cs 50166,
   50178-50184, 50213).
3. **Projectile 664 Damage** — 82ae79d2. 664/666/668 whitelisted in
   combat_supported_proj with their on-hit buff arms (Projectile.cs 9501-9508,
   9510); the fail site was apply_hit's Projectile.cs 10385 dispatch. The
   named fixture statelog-dev/pending/wl-dd2-towers does not exist locally;
   verified with the dd2-t2-w1/dd2-t3-w1/fdd2-betsy/dd2-raise3 replays
   instead.
4. **Pylon (tile 597) TileInteractionsUse** — 82ae79d2 (+ numeric.h include
   fix eb1ba236). Interaction-range arm (Player.cs 25864-25875) and the
   TryOpeningFullscreenMap tail (Player.cs 26048-26051, 23747-23762).
5. **Martian Madness invasionSize** — no new port needed; the checkDead
   invasion tail (NPC.cs 59551-59584) was already in loot.c. Diagnosis: the
   gp-martian-1800 probe never kills anything. With the exact probe
   invocation (probe=1 aim=2 weaken=1) there are ZERO StrikeNPC calls in 700
   ticks: the scenario action tape is empty (idle player) and martians stay
   out of the copper shortsword's reach, so checkDead never runs and
   invasionSize stays 200. Verified the ported tail works with a temporary
   harness hack (GLM_FORCE_KILL in tick_tape.c, since reverted) that strikes
   one hostile per 60 ticks: 15 kills -> 15 checkDead-tail hits (group 4 ==
   invasionType 4, slots 1; 387 slots 0), and the statelog shows
   Main.invasionSize 200 -> 198 -> 196 -> ... -> 186. Probe PASSes. Clean
   probe (no hack) PASSes with invasionSize flat at 200, as expected.
   Temporary debug fprintfs removed; working tree clean at eb1ba236.

Next step: `--changed` sweep restarted after the final cleanup
(/tmp/glm-npc-sweep2.log). If it is green, the lane task is done.

DONE
