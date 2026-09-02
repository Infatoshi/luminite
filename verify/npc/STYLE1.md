# NPC aiStyle 1 (Slime)

Lane `npc_style1`. Type B. Oracle `NPC.UpdateNPC` / `UpdateNPC_Inner` / `VanillaAI_Inner` / `AI_001_Slimes` plus `UpdateCollision` as far as type 1 reaches. Frame height is 1 under `Main.dedServ`.

Supported types (census `ai_styles.json` style 1): 1, 16, 59, 71, 81, 138, 141, 147, 183, 184, 204, 225, 244, 302, 304, 333, 334, 335, 336, 377, 446, 535, 537, 658, 659, 667, 676, 685. Any other type or aiStyle returns `TR_TICK_ERR_UNIMPLEMENTED`.

Gate: `make -C hellstone tick-accept-npc-style1`

Fixtures are the existing read-only set under `/home/infatoshi/dev/luminite/out/cs/tick/npc-style1-v1/<case>/step`. Draw counts are from `sidecar.json`.

| Case | Command | Result | Draws (main) |
|------|---------|--------|-------------:|
| ground | `tick-accept-fast` `tick/confs/npc-style1/ground.conf` | PASS `npc[0]` | 0 |
| jump | `tick-accept-fast` `tick/confs/npc-style1/jump.conf` | PASS `npc[0]` | 0 |
| fall | `tick-accept-fast` `tick/confs/npc-style1/fall.conf` | PASS `npc[0]` | 0 |
| wall | `tick-accept-fast` `tick/confs/npc-style1/wall.conf` | PASS `npc[0]` | 0 |
| slope | `tick-accept-fast` `tick/confs/npc-style1/slope.conf` | PASS `npc[0]` | 0 |
| platform | `tick-accept-fast` `tick/confs/npc-style1/platform.conf` | PASS `npc[0]` | 0 |
| water | `tick-accept-fast` `tick/confs/npc-style1/water.conf` | PASS `npc[0]` | 0 |
| target-left | `tick-accept-fast` `tick/confs/npc-style1/target-left.conf` | PASS `npc[0]` | 0 |
| target-right | `tick-accept-fast` `tick/confs/npc-style1/target-right.conf` | PASS `npc[0]` | 0 |

`/home/infatoshi/dev/luminite/out/cs/tick/step-v1/npc[0]` is type 37 (Old Man), aiStyle 7. This lane fail-closes on that slot. It is not a style-1 fixture.

Tape `/home/infatoshi/dev/luminite/out/cs/tick/npc-style1-v1/ground/tape-120/tape.json` records, per full `DoUpdateInWorld` tick: `tick`, `digest` (whole checkpoint sha256), `rand_draws`, `rand_state`. There is no `npc` phase digest. A native replay of the `npc[0]` phase only cannot be matched to those records without faking a match.

Blue Slime spawn in these fixtures has `value = 0`, so `AI_001` does not draw `Main.rand.Next(20)` for the bonus-item roll. `canDisplayBuffs` is true with no buff flags, so buff VFX draws are not taken.
