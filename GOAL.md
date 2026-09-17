# GOAL.md - overnight program: every Terraria system, worldgen-grade harness

Written 2026-09-01. Owner: the Mac control-plane agent. Workers: Grok 4.6
lanes on Anvil (since 2026-09-16 the canonical host is Tetra; read Anvil
below as Tetra). This file is the overnight brief. `SPEC.md` stays the
product contract. `AGENTS.md` stays the workflow contract. Where this file
changes a `SPEC.md` rule, the change is listed in section 2 and the morning
DEVLOG entry must record it.

## 0. Intent

Match all of single-player Terraria 1.4.4.9 in native C, exactly, with the
same evidence quality that world generation has today: oracle capture,
one-second agent gate, exact promotion gate, serial integrator, fail-closed
evidence. World generation is one lane among many. Every other system gets
its own oracle harness of the same quality tonight, so that many Grok lanes
can grind every system at once. The only bottleneck allowed is tokens.

## 1. State at start (2026-09-01 evening)

| Fact | Value |
|------|-------|
| Anvil canonical | `e87b979`, pass 23 accepted, clean |
| Pass 24 candidate | `4cf7673`, all gates green, not promoted, under `out/agents/autopilot/runs/worldgen-pass24-v1-20260901/integration` |
| Worldgen after promotion | 36 / 107 bodies, prefix through boundary 29, next hole pass 29 Underworld |
| Worldgen flywheel | `accept-fast` 1.0 s, `accept-exact` 6.6 s, `accept` 68 s, `test-san` 450 s |
| Oracle boundaries | All 108 boundaries of the standard small world exist in `out/cs/schema-v2-20260827/standard/capture-a/` |
| Oracle tick surface | Does not exist. Only worldgen capture, restore, suffix, diff, RNG trace, tile-frame trace |
| Native tick | Fixed pools exist (1 player, 200 NPC, 1000 projectile, 400 item). No tick, no AI, no player, no phase driver |
| Oracle C# ceiling | 8.8k ticks/s headless, 3 s boot, 51 ms snapshot reset |
| NPC census | Roslyn scanner passes. Read-only input only |
| Docs | `docs/GATES.md`, `docs/SCOPE.md`, `hellstone/SPEC.md`, `hellstone/OPEN_DIVERGENCES.md` are stale (2026-08-25). Mac tree has zero commits |

Oracle size (lines, `cs/tModLoader/src/tModLoader/Terraria/`):

| File | Lines | What it is |
|------|------:|------------|
| NPC.cs | 76,671 | NPC shell, SetDefaults, 123 AI styles, combat, spawn, drops |
| WorldGen.cs | 64,056 | World generation and world update |
| Projectile.cs | 57,523 | 195 projectile AI styles, SetDefaults, damage |
| Main.cs | 54,836 | Tick order, time, invasions, events |
| Item.cs | 49,372 | 5,456 item defaults, item physics |
| Player.cs | 44,192 | Player update phases, items, buffs, collision |
| Recipe.cs | 15,858 | Recipes |
| Collision.cs | 3,095 | Pure tile collision math |
| Chest.cs | 3,073 | Chests, loot, shops |
| Wiring.cs | 2,711 | Wiring (deferred scope) |
| Liquid.cs | 1,277 | Liquid settle |

ID counts: NPC 688, Item 5,456, Tile 693, Wall 347, Buff 355, Prefix 85,
Gore 1,383, Dust 324, NPC AI styles 123, projectile AI styles 195. The tick
census pins `ProjectileID.Count`.

## 2. Decisions

These are the open choices. `*` marks the pick the overnight run uses. A
different pick in the morning changes only the marked lanes.

| # | Decision | Options | Pick |
|--:|----------|---------|------|
| D1 | When tick work starts | (a) after P1 and P2 (current SPEC rule) (b) now, from the oracle final-world checkpoint b107 | `*` (b). Tick fixtures start from oracle boundary 107, never from native worldgen. Worldgen and tick become independent lanes. SPEC rule "Do not start N0 before P1 and P2" is replaced by "tick fixtures use oracle-generated worlds until P1 closes". |
| D2 | Oracle identity for tick parity | (a) client semantics (dust, gore, sound consume RNG and read camera) (b) dedicated-server semantics (`Main.dedServ`), which suppresses dust, gore, and sound before any RNG | `*` (b). The simulation scope is dedServ single-player. The policy transfer oracle also runs dedServ. A later client presentation scope needs its own scope version and gate. |
| D3 | Data-heavy systems (item, NPC, projectile defaults; tile and wall sets; buffs; prefixes; recipes; drop rules) | (a) hand-port the C# switch statements (b) run the oracle once per ID, dump every field, generate C tables, gate on digest equality | `*` (b). Only behavior code is ported by hand. Tables are extracted, never typed. |
| D4 | Wiring | (a) port now (b) keep the SPEC first-scope rule: state exact, activation rejected | `*` (b). |
| D5 | Journey mode, crafting, shops, housing, fishing, quests | (a) port now (b) SPEC deferred-fixture rule, fail closed | `*` (b). Recipe and shop tables are still extracted under D3 because the extraction is mechanical. |
| D6 | Player scope | (a) minimal pilot player (b) full `Player.Update` split by its phase methods, with fixtures that start from a fixed loadout | `*` (b). Phase methods are the lane unit. |
| D7 | Observation and action ABI | (a) new design (b) keep the terra-rl start point: 26 buttons plus 2 axes, 96x96 tile window | `*` (b) until P7. |
| D8 | Worldgen parallel width | (a) one prefix pass per wave (current) (b) prefix lane plus isolated later-pass lanes, since every boundary fixture exists | `*` (b). Isolated later passes do not advance the prefix. They shorten future waves. |
| D9 | Integration topology | (a) one global serial integrator (b) one serial integrator per stream over disjoint directories, plus one root promoter | `*` (b). See section 5. |
| D10 | Rendering, audio, input shell | (a) start now (b) after P4 | `*` (b). Asset metadata extraction runs now because simulation reads texture dimensions and frame counts. |
| D11 | Concurrency cap on Anvil | (a) 3 lanes (current) (b) 12 lanes, raise to 16 when the 1-minute load average stays under the core count | `*` (b). Grok inference is remote. Anvil pays only for builds and tests. |

## 3. Universal harness contract

Every stream gets the same five commands. A stream cannot accept a lane
result without them. The worldgen stream has them today.

| Command | Purpose | Budget |
|---------|---------|-------:|
| `oracle capture` | Produce fixture inputs, expected outputs, RNG sidecars, identity block | < 30 s per fixture, cached under `out/cs/<stream>/` |
| `accept-fast` | Load fixture, run the unit, compare, JSON mismatch report | < 2 s |
| `accept-inspect` | Zoom into the first difference: field, slot, coordinate, draw index, expected, actual, neighborhood | < 5 s |
| `accept-exact` | The full exact gate for one unit plus every earlier gate it depends on | < 15 s |
| `accept` | Promotion: warning-clean build, parallel tests, exact, ASan, UBSan, allocator, schema | < 120 s |

Rules that carry over from worldgen unchanged:

- The oracle is read-only for workers. Fixtures are read-only. Matchers and
  fixtures are never weakened.
- Every lane names its supported IDs. Unknown IDs fail closed.
- No allocation inside the measured unit. Lifecycle allocates one arena.
- Schema includes are generated. Never hand-edit them.
- Integer state matches exactly. Float state matches by bit pattern.
- A result JSON with `status`, `summary`, `files_changed`, `tests`,
  `first_mismatch`, `remaining_gaps`, and `commit` is the only handoff.
- A focused unit test never proves parity. Only the stream gate does.

Four harness types cover every system:

| Type | Unit | Fixture | Compare |
|------|------|---------|---------|
| A pass | Worldgen pass N | Boundary N, boundary N+1, sidecar | Checkpoint digest, first field, RNG transcript |
| B phase | One tick phase on one entity slot or one world subsystem | Tick checkpoint before, tick checkpoint after, RNG sidecar | Same as A over the tick schema |
| C table | One ID table | Oracle dump per ID | Digest of generated C table equals dump digest |
| D function | One pure function group | Oracle runner echoes outputs for N random inputs | Element-wise equality over the input corpus |
| E tape | N ticks of full `DoUpdateInWorld` from one checkpoint and one action tape | Per-tick digests and per-phase digests | First divergent tick, then phase, then field |

Type B is the worldgen harness with a different checkpoint schema and a
different runner. Type C and D need no tick schema and start immediately.

## 4. Streams

Each stream owns one directory set. Lanes inside a stream own disjoint files.
Streams run concurrently.

### W worldgen (type A)

Owner dirs: `hellstone/src/worldgen`, `hellstone/include/terraria/worldgen_*`,
`hellstone/tests/worldgen_*`. Oracle: `WorldGen.cs`, `GameContent/Biomes`,
`GameContent/Generation`. Fixtures: all 108 boundaries exist.

- Prefix lane: next hole first. Pass 29 Underworld, then 30 onward.
- Isolated lanes (D8): four later passes per wave from the owner map under
  `out/cs/grok-worldgen-briefs`. Pick passes whose shared-helper owners are
  green.
- One shared-helper lane when the audit names a missing helper.
- One read-only audit lane per wave.
- Width: 6 to 8. Gate: existing `accept-fast`, `accept-exact`, `accept`.
- Remaining after tonight: whatever is still open. P2 mode matrix starts only
  after pass 106 closes.

### T tick foundation (critical path for B and E)

T0 tick schema. Extend `LuminiteCheckpointSchema` and the reflection census
to every static and instance field of `Main`, `Player`, `NPC`, `Projectile`,
`Item`, `Liquid`, `Chest`, `Sign`, `TileEntity`, `NPC` spawn state, event and
invasion state, time and weather, and every live random object. Classify
each field: simulation, presentation, or unknown. Unknown is captured. The
output is the format-3 tick schema and its generated C includes. Gate: two
fresh oracle captures of the same scenario give the same bytes. Restore
calls no `SetDefaults` and repairs nothing.

T1 oracle tick harness (C#, `cs/tModLoader/src/tModLoader/Terraria/LuminiteTick*.cs`).
Scenario config: world checkpoint digest, player spawn, loadout, entity
spawns (type, position, count), time, weather, event flags, dedServ, frame
skip, action tape. Operations: `scenario` (build the tick checkpoint from
b107), `step` (run one named phase on one slot or subsystem, emit before,
after, sidecar, diff), `tape` (run N ticks, emit per-tick and per-phase
digests), `diff`, `fuzz` (type D echo server: read inputs on stdin, write
outputs), `dump` (type C table dumps). Phase names follow
`Main.DoUpdateInWorld` order: player, npc[slot], gore, projectile[slot],
item[slot], dust, popup, time, world, invasion, and each `Player.Update*`
phase method.

T2 native tick base (`hellstone/src/tick/`, `hellstone/src/checkpoint/`).
Tick schema loader and writer. Phase driver with the same phase names.
`accept-fast` for type B fixtures. Sim-owned per-environment state for the
T0 fields. Gate: C loads and rewrites every T1 scenario checkpoint with the
same digest.

Width: T0 two lanes (census and codec, disjoint), T1 three lanes (scenario
and step, tape and diff, fuzz and dump), T2 two lanes (loader, driver). All
seven start at once. T1 fuzz and dump land first because C and D streams
wait on them.

### C tables (type C, starts immediately after T1 dump)

One lane per table. Output: `hellstone/src/tables/<table>.c` generated from
the dump, with a digest test. No hand typing.

| Table | Source | IDs |
|-------|--------|----:|
| Item defaults | `Item.SetDefaults` | 5,456 |
| NPC defaults | `NPC.SetDefaults` | 688 |
| Projectile defaults | `Projectile.SetDefaults` | pin Count |
| Buff data | `BuffID.Sets`, buff fields | 355 |
| Tile sets | `TileID.Sets`, `Main.tileSolid` and siblings | 693 |
| Wall sets | `WallID.Sets`, `Main.wallHouse` and siblings | 347 |
| Prefixes | `Item.Prefix`, `PrefixID` | 85 |
| Recipes | `Recipe.SetupRecipes` | all |
| NPC drops | `ItemDropDatabase` rules | 688 |
| NPC spawn tables | `NPC.SpawnNPC` weights by biome and condition | census |
| Shops | `Chest.SetupShop` | census, table only |
| Ammo, tools, use styles | `ItemID.Sets` | census |

Width: 12. Each lane finishes in one attempt or reports the exact blocker.

### F functions (type D, starts immediately after T1 fuzz)

One lane per group. The oracle echo server and the native echo binary take
the same input records. The corpus is seeded and committed by digest, not by
bytes.

| Group | Oracle |
|-------|--------|
| Tile collision | `Collision.TileCollision`, `SolidCollision`, `SlopeCollision`, `StairCollision`, `WetCollision`, `LavaCollision`, `SwitchTiles` |
| Line and rectangle queries | `Collision.CanHit`, `CanHitLine`, `EmptyTile`, `SolidTiles`, `DrownCollision` |
| Math | `Utils` rounding, `Vector2` helpers, `MathHelper`, angle and lerp, integer casts |
| Tile queries | `WorldGen.SolidTile`, `PlayerAlive`, `InWorld`, `TileType` helpers, `Framing` reads |
| NPC helpers | `NPC.TargetClosest`, `NPC.GetTargetData`, `DirectionTo`, `NPC.CountNPCS` |
| Player helpers | `Player.GetItemGrabRange`, gravity and fall-speed math, `Player.CheckMana` arithmetic |

Width: 6.

### N NPC AI (type B, after T2)

Lane unit: one AI style, with every type that uses it named in the lane.
Fixtures: scenario per style with ground, jump, fall, wall, slope, platform,
water, target-left, target-right cases, plus type-specific cases from the
census. The Blue Slime style 1 lane runs first alone to fix the pattern
(N0 through N4 from SPEC). Then width 8 to 16 across styles, ordered by
type count.

Combat lifecycle (N5) is one shared lane: `StrikeNPC`, `HitEffect`,
knockback, immunity, `NPCLoot` through the drop tables, `checkDead`,
despawn, and slot reuse. It owns `hellstone/src/npc/combat.c` only.

### P projectiles (type B, after T2)

Lane unit: one projectile AI style. 195 styles. Shared lane: projectile
shell, `Damage`, `Kill`, ownership, `NewProjectile` slot rules. Width 8 to 16.

### PL player (type B, after T2)

Lane unit: one `Player.Update*` phase method or one contiguous block of
`Player.Update`. Named phases from the oracle: `ResetEffects`, `UpdateDyes`,
`UpdateBuffs`, `UpdateEquips`, `UpdateArmorSets`, `UpdateBiomes`,
`UpdateImmunity`, `UpdateLifeRegen`, `UpdateManaRegen`, `UpdateJumpHeight`,
movement and input, `ItemCheck`, grappling, `Update_NPCCollision`,
`UpdateTouchingTiles`, `UpdateDead`, and the remaining blocks the census
names. Width 6. Item use behaviors inside `ItemCheck` split by `useStyle`
and by item family after the base phase lands.

### I items and drops (type B, after T2)

`Item.UpdateItem` physics and pickup, `Item.NewItem` slot rules, stacking,
`Player.GetItem`, `PickupItem`. Width 3.

### WU world update (type B, after T2)

`Liquid.UpdateLiquid` and settle queues, `WorldGen.UpdateWorld` random tile
ticks and growth, hardmode spread, `Main.UpdateTime`, day and night, moon,
rain and wind, `UpdateInvasion`, event timers named in `UpdateTime`. Width 5.
Each lane pins its fixtures to a scenario with the subsystem active and all
others inert.

### E tapes (type E, after the first N, PL, I, and WU lanes pass)

Full `DoUpdateInWorld` from one scenario with an action tape. First tape: the
three-slime Blue Slime pilot, 4,096 ticks idle, then a lifecycle tape. Then
one tape per accepted family. The tape gate is the only proof that phases
compose. Width 1 per integrator.

### A assets (type F, starts immediately)

`make assets` from the Anvil Steam install through `cs/tools/XnbDump`.
Output `out/cs/assets/manifest.jsonl`. A generated simulation metadata table
with texture width, height, and frame counts for every NPC, projectile,
item, tile, wall, and gore texture. Gate: digest of the table from two
extractions matches. Width 2.

### S stardust (after the first E tape passes)

Lift the accepted tick slice into `stardust/core` as shared host and device
code. CPU equals Hellstone by bit pattern first. CUDA equals CPU second.
Width 1. Tonight this lane probably does not start. It is listed so the E
lane keeps state slot-major and environment-indexed.

### R repository (starts immediately, width 1)

- Promote `4cf7673`. Rerun `accept` from canonical. Push with the `gh`
  credential path. Write the pass-24 DEVLOG entry.
- Refresh stale docs to current facts: `docs/GATES.md`, `docs/SCOPE.md`,
  `hellstone/SPEC.md`, `hellstone/OPEN_DIVERGENCES.md`. Delete text that
  describes the 2026-08-25 scaffold.
- Add the stream directories and one `README.md` contract per stream owner.
- Give the Mac tree a tracked base: fetch the private remote, reset the Mac
  source to canonical, keep machine-local `cs/tModLoader` ignored.
- Add the tick harness commands to the hellstone Makefile in the same
  `accept-*` shape as worldgen.
- Add an Anvil GitHub SSH key or record the `gh` path in `AGENTS.md`.

## 5. Integration topology

| Level | Who | Owns | Runs |
|-------|-----|------|------|
| Lane | One Grok in one snapshot clone | Its allowlist | Focused tests, `accept-fast`, `accept-exact` |
| Stream integrator | One Grok per stream in one integration clone | The stream directory set | `accept` for the stream, stream result JSON |
| Root promoter | The Mac control-plane agent | Canonical Anvil `main` | Fast-forward one stream candidate at a time, rerun `accept` for that stream and `make test`, push, DEVLOG |

Stream directory sets are disjoint. A stream candidate that touches another
stream's directory is rejected. Shared files (`hellstone/Makefile`,
`worldgen_sim.h`, `sim.h`, schema generators, `run_tests_parallel.sh`) are
root-promoter files. A lane that needs a shared change writes the exact patch
into its result JSON. The promoter applies it under the integration lock.

The supervisor script and watcher from `worldgen-pass24-v1-20260901` are
the launch pattern. One run directory per stream wave under
`out/agents/autopilot/runs/<stream>-<wave>-<date>/` with `prompts/`,
`snapshots/`, `results/`, `status/`, `logs/`, `integration/`. Every run
records base commit, canonical hash before and after, worker PIDs,
heartbeats, and `completed_at`.

Liveness: a lane is alive when its PID is live, its heartbeat advances, and
its log grows. The five-minute watcher stops a wave on a stale supervisor.
A stopped wave is not restarted without a root cause in the run log.

## 6. Overnight schedule

| Slot | Work |
|------|------|
| 0 to 30 min | R: promote pass 24, push, DEVLOG. Launch W wave (pass 29 prefix lane, four isolated lanes, audit). Launch T0, T1, T2 lanes. Launch A lanes. |
| When T1 dump and fuzz land | Launch all C lanes and all F lanes. Stream integrators for C and F. |
| When T0, T1 step, T2 pass their gates | Launch N style-1 Blue Slime lane alone. Launch first PL, I, WU lanes. |
| When Blue Slime N4 passes | Widen N to 8 styles and P to 8 styles. Launch N5 combat lane. |
| Every W wave end | Promote, DEVLOG, next W wave. |
| When first N, PL, I, WU candidates promote | Launch E pilot tape lane. |
| Morning | Report per section 8. |

The control-plane agent wakes every 20 minutes. Each wake: read every
watcher log, promote green candidates in order, launch the next wave for
every idle stream, write one DEVLOG line per promotion. A wake that finds
nothing to promote and nothing idle is a no-op.

## 7. Speed budgets

| Unit | Budget | Why |
|------|-------:|-----|
| Type B `accept-fast` | 2 s | Checkpoint load is a 76 MB memcpy plus one phase |
| Type C table gate | 5 s | Digest of a generated file |
| Type D fuzz gate | 5 s | 100k records through two echo binaries |
| Oracle fixture | 30 s | 3 s boot, restore, scenario, capture |
| Type E 4,096-tick tape, native | 10 s | 8.8k ticks/s is the C# ceiling; native must beat it |
| Stream `accept` | 120 s | Same shape as worldgen promotion |
| Wave turnaround | 45 min | Grok lane time, measured on pass 23 and 24 |

A gate over budget is a harness defect. It is fixed by the stream owner
before more lanes launch. Agent inference must stay the only long pole.

## 8. Morning report

One table per stream: lanes launched, lanes passed, candidates promoted,
first blocker per failed lane, wall time per wave. Then the updated numbers:
worldgen bodies and prefix boundary, tables landed of 12, function groups
landed of 6, NPC styles landed of 123, projectile styles landed of 195,
player phases landed, world subsystems landed, tapes passed. Then the list
of shared-file patches applied by the promoter. Then every decision in
section 2 that a lane result argues against, with the evidence.

## 9. Not tonight

Multiplayer, mods, menus, rendering, audio, Journey, wiring activation,
crafting behavior, shops behavior, housing, fishing, quests, world-mode
matrix before pass 106, CUDA before the first tape, policy ABI before P4.
