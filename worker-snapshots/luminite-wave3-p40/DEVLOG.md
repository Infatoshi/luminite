# DEVLOG

## 2026-08-25 C# headless CPU profile

`SPEC.md` defines the sim-to-oracle gates. One policy artifact must run in C
and in the C# oracle without retraining. World generation, snapshots,
open-loop replay, observations, action timing, policy outputs, closed-loop
transfer, and CPU-to-CUDA results must pass exact parity gates.

The initial profile was invalid. It skipped every `NPC.UpdateNPC` call. It
also spent most of its time handling a repeated missing-font exception. The
20 NPCs then despawned during warmup. None of those measurements remain a
baseline.

Patch `cs/strip/0031-full-headless-tick.patch` restores all 200
`NPC.UpdateNPC` calls. It gives headless code dedicated-server fallbacks for
font measurement, NPC frame height, gore texture size, item draw hitboxes,
lighting, and achievements. These fallbacks preserve simulation state and
random draws where the omitted work is visual. World generation now runs in
dedicated-server mode and completes without the prior cloud asset fault.

Patch `cs/strip/0029-tick-strip-round2.patch` now applies cleanly before
patch 0031. It skips non-policy services and update calls for inactive gore,
projectile, and item slots. It does not skip active entity updates. The old
font and benchmark hunks were removed because patch 0031 owns that code.

The benchmark fixture uses an idle and invulnerable player. It restores one
shared snapshot. It then spawns the requested NPC cohort and warms up for
4,096 game ticks. The fixture asserts that the active NPC count stays fixed.
Only `BENCH-A` blocks inactivity despawn and new NPC creation. NPC AI,
gravity, collision, animation state, buffs, and update bookkeeping still
run. The timed loop does not use IPC. Frame skip 4 only groups game ticks.
The reported rate is game ticks per second.

The CPU benchmark ran on Anvil. The host has an AMD Ryzen 9 9950X3D with 16
cores and 32 threads. The runtime was .NET 8.0.30. The oracle DLL hash was
`7d75d90f13a3a56dcbb8e05e7046e1333839b58c3947d799209c13e1764f84fd`.
The benchmark used seed 12345 and a small classic corruption world. Two full
world generations produced the same tile checksum,
`BFA259494DBB7E73`. Each snapshot used 75,925,830 bytes.

The valid fixed-population sweep produced:

| Active NPCs | Sample rates, steps/s | Median steps/s | Median ms/step |
|------------:|----------------------:|---------------:|---------------:|
| 3 | 60,747; 69,633; 67,551 | 67,551 | 0.0148 |
| 20 | 33,323; 35,172; 34,835; 31,548; 35,184 | 34,835 | 0.0287 |
| 100 | 10,149; 10,211; 9,855 | 10,149 | 0.0985 |

The five 20-NPC samples ran for 15 seconds each. The 3-NPC and 100-NPC
samples ran for 10 seconds each. All samples completed with zero episode
resets. The best valid 20-NPC result was 35,184 steps/s. The 20-NPC range was
31,548 to 35,184 steps/s. Shared-host CPU noise caused this spread. NPC count
explains most of the scaling. The median step cost increases by about 0.87
microseconds for each NPC between 20 and 100 NPCs.

`dotnet-trace` 9.0.661903 sampled the managed game thread for 10.01 seconds
during a separate 30-second 20-NPC run. That run reached 32,901 steps/s.
The phase rows below are disjoint. They apply each sampled CPU share to the
unprofiled median cost of 0.0287 ms/step.

| Tick phase | CPU share | Estimated ms/step |
|------------|----------:|------------------:|
| `NPC.UpdateNPC` and children | 53.111% | 0.015246 |
| `Player.Update` and children | 25.542% | 0.007332 |
| `Main.DoUpdateInWorld` direct work | 18.341% | 0.005265 |
| All other work | 3.006% | 0.000863 |

The function rows below use exclusive sampled time. They do not overlap.
`Main.DoUpdateInWorld` includes loop control and work that the JIT inlined
into that function.

| C# function | Exclusive CPU share | Estimated ms/step |
|-------------|--------------------:|------------------:|
| `NPC.VanillaAI` | 18.920% | 0.005431 |
| `Main.DoUpdateInWorld` | 18.341% | 0.005265 |
| `NPC.UpdateNPC_Inner` | 8.601% | 0.002469 |
| `Collision.TileCollision` | 6.719% | 0.001929 |
| `Item.Clone` from `Player.ItemCheckWrapped` | 6.261% | 0.001797 |
| `Collision.SlopeCollision` | 3.499% | 0.001004 |
| `Collision.SwitchTiles` | 3.236% | 0.000929 |
| `NPCLoader.FindFrame` | 3.074% | 0.000882 |
| `Player.Update` | 2.743% | 0.000788 |
| `Collision.WetCollision` | 2.069% | 0.000594 |

This is a valid profile of the current training tick. It is not a
parity-complete Terraria tick. Existing headless patches still skip time and
world updates, dust, vanilla NPC spawning, chest frame updates, asset loads,
autosave, network work, visual systems, bestiary scans, and found-active NPC
bookkeeping. The fixed benchmark also blocks spawn and despawn. Each skipped
state path needs a parity proof or removal before this becomes the C oracle
baseline. A sim-to-oracle parity claim still requires the gates in `SPEC.md`.

The Mac strip bootstrap and the Anvil direct Release build completed with 278
existing warnings and zero errors. The bootstrap now detects a fully applied
strip series before it patches. This prevents repeated builds from appending
whole-file patches. Patch order 0029, 0030, and 0031 passed. The patch
reverse-check passed. `make test` passed both pinned C hashes. The parity
suite still reports 26 existing skips.

## 2026-08-25 Terraria architecture and asset extraction

The architecture audit now lives in `SPEC.md`. It records the oracle tick
order, fixed entity capacities, tile arrays, C subsystem map, allocation
rules, slot handles, tModLoader boundary, random side effects, and asset
metadata rules.

The oracle inventory found 107 registered world generation passes. The main
entity files contain about 1,152 Player fields, 286 NPC fields, 157 Item
fields, and 88 Projectile fields. These counts are source-line proxies. They
show the translation surface. They are not ABI counts.

The C runtime will use one explicit simulation context. It will allocate
world state at creation. It will use fixed entity pools and resettable arenas.
The measured tick path will not allocate memory. tModLoader hooks, reflection,
and mod object graphs stay in the oracle.

`cs/tools/XnbDump` is a device-free .NET 8 extractor. It supports
uncompressed, LZX, and LZ4 XNB containers. It decodes Color, DXT1, DXT3, and
DXT5 textures to PNG. It writes PCM sounds to WAV. It writes unsupported
readers and texture formats to one binary file. It writes a deterministic
`manifest.jsonl`.

The owned Steam Content tree contained 15,994 XNB files:

| Container | Files |
|-----------|------:|
| XNBw v5 flags `0x01` | 886 |
| XNBw v5 flags `0x80` | 5 |
| XNBw v5 flags `0x81` | 15,103 |

The full Anvil extraction produced 15,123 PNG textures, 863 PCM WAV sounds,
five raw fonts, and three raw effects. It reported zero failures. The output
uses 480 MB under `out/cs/assets`. A second run skipped all 15,994 files.

All installed textures use the Color format. Synthetic gates covered DXT1,
DXT3, DXT5, and LZ4. Visual checks covered `Background_0`, `Item_1`, `NPC_1`,
`Tiles_0`, and one Bestiary icon sheet. Each image had correct dimensions and
visible content. `Camera.wav` is stereo PCM at 44.1 kHz and 16 bits. Its
duration is 0.418 seconds.

Mac and Anvil Release builds passed with zero warnings. Anvil `make test`
passed both pinned C hashes. The parity suite still reports 26 existing skips.
The missing-input asset gate exits with status 2.

## 2026-08-25 World-generation port program

`SPEC.md` now defines the oracle-first program for the 107 registered world
generation passes. It defines canonical pass IDs and 108 boundaries, oracle
identity, a versioned checkpoint codec, chunk storage, byte round trips,
fresh-process suffix closure, field-level diffs, a fixture matrix, worker
ownership, merge barriers, and the builder launch gate.

The audit invalidated the current pass labels. The live registry uses Reset
as pass 0, Terrain as pass 1, and Dunes as pass 2. The native prototype calls
its combined Reset and Terrain output pass 0. It also carries one RNG stream
through Reset, Terrain, and Dunes. The live `WorldGenerator` creates fresh
`WorldGen._genRand` and `Main.rand` streams for each registered pass. The
existing Terrain and Dunes results therefore do not prove real pass-loop
parity.

The current tile hash, `TerraRL_Snapshot` checksum, and snapshot restore are
not a canonical oracle contract. The hashes cover different fields. The
snapshot omits generation globals, structure lists, tile entities, liquid
work, random state, and many entity fields. Restore also calls spawn
finalization and rebuilds partial entities through defaults. The new
world-generation checkpoint path must not use those behaviors.

Fable reviewed the plan against the live C#, C, and parity files. Its main
corrections were the per-pass RNG reset, the split tile layouts and hashes,
the invalid snapshot restore path, the registered pass indices, and the .NET
8 host-specific floating-point cast risk. The revised plan pins Anvil x86-64
as the canonical oracle host and makes numeric semantics part of oracle
identity.

No Grok builder wave started. Read-only pass and helper mapping can start in
B5. C pass implementation remains blocked until checkpoint restore and suffix
closure, the native checkpoint loader, and Reset, Terrain, and Dunes are green
on the bootstrap matrix.

## 2026-08-26 Grok world-generation census

Fifteen read-only Grok tasks completed with exit status 0. They covered the
oracle identity, five tile arrays, world-generation globals, persistent
collections, restore and suffix behavior, numeric semantics, all registered
passes, NPC AI, simulation metadata, and the legacy C reuse boundary.

The pass registry and pass-body map cover 107 of 107 passes. The global census
found 151 `GenVars` declarations and 160 `WorldGen` class declarations. The
tile census accounts for five of five arrays, 15 bytes per tile, and 120 of
120 bits. The helper census resolved 220 methods. A second classification
assigned all 193 former unresolved names to one owner or one fail-closed
rule. The read-only B5 ownership gate is closed.

The canonical tile order is x-major with tile ID `y + x * height`. The store
uses five arrays. It preserves all liquid, visibility, frame, slope, color,
actuator, and wire bits. The old nine-field FNV misses eight tModLoader-only
bits. The snapshot checksum misses more runtime state and cannot define
checkpoint parity.

The legacy C port can keep its random sample math and parts of Terrain and
Dunes. It must replace the continuous pass RNG driver, legacy hash as a
parity claim, and pass-time surface-map allocation. Pass implementation stays
blocked by B2 through B4.

The first write wave landed the canonical five-array C tile store. It uses
x-major tile IDs and one 15-byte little-endian record. It keeps the old
nine-field hash only as a named regression test. The pinned empty-world and
legacy pass hashes did not change.

The numeric core now models .NET 8 x86-64 `conv.i4` for float and double
inputs. It handles NaN, infinity, the Int32 boundaries, and truncation toward
zero. The legacy world-generation source moved 48 double-to-Int32 casts to
this helper. One explicit low-16-bit helper replaces the implementation-
defined C cast used by the surface map.

The C# oracle now splits world generation into prepare, pass-range, and
finish phases. `WorldGenerator` can run `[start, end)` and reports each
successful boundary. Both pass RNG streams still reset inside the real pass
loop.

The new `--luminite-worldgen registry` command boots the dedicated-server
oracle, prepares boundary 0, and writes the real registry before any pass
runs. It rejects TerraRL environment variables, unknown config keys,
relative paths, existing outputs, and secret seeds. Two fresh Mac processes
produced identical 107-pass JSON. The final JSON SHA-256 was
`ffd2824f672707b8c30d9e177808d7ac0708a29fb8c362cac8e4254d7f504a34`.
The registry SHA-256 was
`2a706948ba7b263939dd4aa712d2e1e5a12092affc09b3307411def282b91bf1`.
This is a Mac smoke result. It does not freeze the Anvil identity.

The same registry command then ran twice on Anvil Linux x86-64 with .NET
8.0.30. Both fresh processes produced identical JSON with SHA-256
`01d94d854315b1deb36b07a26ece83185a5605929d4770c247ec18cafb6bc5c9`.
The oracle source and registry hashes match the Mac run. The Anvil binary
SHA-256 is
`539e850bee15e7f54601e31c93cd785da53f8f2f3c235193f7b04a6966fe2651`.
The canonical Anvil Content SHA-256 is
`f99024821d4b967a437abbf3c624ec1aa9348572e5dfd0fe92f7289d9d73a09f`.
This freezes the one small classic corruption seed-12345 registry identity.
The rest of the B0 bootstrap identity matrix remains open.

The Release C# build completed with 278 existing warnings and zero errors.
Patch 0034 reverse-check passed. Normal, ASan, and UBSan native tests passed.
The parity harness still reports 26 skips because the checkpoint writer,
reader, restore path, suffix runner, and C loader do not exist yet.

## 2026-08-26 Anvil world-generation iteration timing

Three fresh small classic corruption worlds used seed 12345 on Anvil while
the shared host load was high. Full process wall times were 17.182, 19.500,
and 19.300 seconds. The world-generation profiler totals were 12.581,
14.735, and 13.941 seconds. The median full process time was 19.300 seconds.
The median 107-pass phase time was 13.941 seconds.

An incremental C# Release build took 21.503 seconds under the same load. A
cached native Hellstone test took 0.112 seconds. A clean native build and test
took 1.988 seconds. A current C# edit, build, and one fresh full-world check
therefore costs about 40 seconds. A build plus two fresh full-world processes
costs about one minute. The registry-only boundary 0 process costs about 5 to
7 seconds.

These numbers do not measure isolated pass iteration. The canonical
checkpoint loader and suffix runner do not exist. Once they exist, measure
restore plus one pass directly. Do not infer that number from full-world
timing.

`SPEC.md` now defines the first simulation scope. Multiplayer, public
servers, platform services, mods, menu flow, and native Terraria save-file
compatibility are excluded. The first tick scope also defers wiring,
crafting, shops, housing, fishing, event scheduling, and Journey powers.
World generation still preserves their tile and object state. Unsupported
runtime features fail fixture creation instead of becoming silent no-ops.

## 2026-08-26 Current local world-generation parity probe

A fresh Anvil oracle run generated a small classic corruption world with seed
12345. A diagnostic compared the final 107-pass oracle tile arrays with the
current native legacy Terrain and Dunes prototype. The center was the final
oracle spawn at tile `(2095, 208)`. This comparison measures current product
coverage. It does not isolate a registered pass. The checkpoint loader and
suffix runner still block pass-level attribution.

| Centered window | Radius | Occupancy | Active tile type | Wall | Exact 15-byte tile |
| --- | ---: | ---: | ---: | ---: | ---: |
| 96 by 96 | 48 tiles | 46.105% | 46.105% | 52.279% | 40.831% |
| 192 by 192 | 96 tiles | 52.626% | 51.096% | 51.223% | 42.852% |
| 384 by 384 | 192 tiles | 72.773% | 56.902% | 70.545% | 46.495% |
| Full 4200 by 1200 world | n/a | 68.968% | 33.274% | 75.762% | 24.058% |

The existing 96 by 96 policy observation reports an 81.326% byte match. This
number is invalid as a tile-parity score. The observation uses zero for both
empty tiles and active tile type 0. It therefore aliases air and dirt. A
future observation schema must encode activity separately or reserve a tile
value for empty space.

The native surface profile is not aligned with the oracle. Across the 384
columns around spawn, zero columns were within five tiles of the oracle
surface. The mean absolute error was 85.799 tiles. This points first to the
registered pass driver, per-pass RNG reset, and base Terrain result. It is not
only missing decoration.

| Oracle depth zone | Active tile type | Exact 15-byte tile | Main missing class |
| --- | ---: | ---: | --- |
| Sky | 86.201% | 55.054% | Surface shape and placed objects; empty air inflates the score |
| Surface | 12.650% | 5.980% | Terrain, beaches, biome conversion, walls, and objects |
| Underground | 9.546% | 8.564% | Caves, material conversion, walls, ore, and structures |
| Cavern | 26.745% | 23.236% | Carving, liquids, walls, micro-biomes, and structures |
| Underworld | 1.809% | 1.692% | Underworld terrain, lava, buildings, objects, and cleanup |

Sparse fields also inflate raw match rates. The 96 by 96 window has no liquid
in either result, so liquid reports 100%. Shape, wire, actuator, paint, and
visibility fields are mostly zero in both results. Their high scores do not
prove implementation coverage.

No native NPC pool or NPC tick exists. The current three-slime fixture has
zero of three NPCs represented in native state. Mob AI behavior coverage is
therefore 0%. A behavioral match percentage cannot be measured until native
NPC state and one tick produce output.

## 2026-08-26 Fixed-capacity simulation batch foundation

Hellstone now has caller-owned fixed simulation storage in `src/sim`. Batch
initialization binds and clears one 64-byte-aligned arena. The simulation
module imports no `malloc`, `calloc`, `realloc`, or `free`. Spawn and reset do
not allocate.

The batch owns per-environment scalar state and fixed pools for 200 NPCs,
1,000 projectiles, and 400 dropped items. NPC mutable fields use separate
slot-major arrays. The physical index is `slot * environment_capacity +
environment`, so the same slot is adjacent across environments. Immutable
world and type data stay outside the per-environment arena. Each environment
stores a base-world ID and its own exact `Main.rand` state.

The NPC allocator matches the oracle `GetAvailableNPCSlot` scan structure.
It scans inactive slots before replaceable slots. It supports the reverse
scan used by `NPCID.Sets.SpawnFromLastEmptySlot`. Failure returns slot 200.
The update loop reads active state when it reaches each slot. A new later
slot runs in the same phase. A new earlier slot waits for the next phase.

The current arena costs 89,856 bytes per environment after alignment when
the batch has at least 32 environments. A 1,024-environment arena is 87.75
MiB. This excludes tile overlays, observations, policy buffers, and complete
projectile and item schemas.

The new native test covers alignment, size overflow, arena bounds, slot-major
indexing, environment isolation, reset isolation, generation changes,
forward and reverse allocation, replaceable slots, the failure sentinel,
and same-tick update order. Normal, ASan, and UBSan runs passed on Anvil.
The root test passed the existing native goldens and the new pool test. The
parity suite still has 26 expected skips.

This is storage infrastructure. It does not change the 0% native NPC AI
coverage. N0 still controls the complete checkpoint field list. `SetDefaults`,
wet collision, spawn hooks, AI, combat, drops, and despawn remain open.

## 2026-08-26 Canonical world-generation foundation

B0 through B4 now pass on Anvil. The registry hash is
`2a706948ba7b263939dd4aa712d2e1e5a12092affc09b3307411def282b91bf1`.
The final format-2 schema hash is
`3c8bf16862da006f80360cfa72aa6f6535ff0cbe612788723dbb27124b1acf6e`.
It has 2,719 fields, 991 included fields, 1,728 skipped fields, and 29 exact
object layouts. Two schema generations produced the same bytes.

The oracle checkpoint codec, restore path, chunk store, first-field diff,
effective secret-seed contract, and suffix runner pass. All 107 restored
suffixes reach the captured final boundary. The 12-row bootstrap matrix has
48 manifests. All use one registry, schema, oracle binary, and content
identity. The matrix covers all world sizes, evil choices, numeric edge
seeds, text seeds, and one celebrationmk10 effective seed.

The strict C loader accepts boundaries 0, 1, 2, 3, and 107 with exact root
digests. It rejects unknown types, wrong inheritance, wrong field order,
wrong kinds, wrong CLR types, duplicate fields, missing fields, trailing
bytes, and truncated generated tables. Normal, warning-clean, ASan, and
UBSan tests pass.

Native C Reset, Terrain, and Dunes match the oracle on all 12 matrix rows.
Each pass matches from its oracle input. The chained native prefix from
boundary 0 through boundary 3 also matches. The matcher compares 155 native
fields and proves 403 fields invariant. It has zero unsupported fields and
no first mismatch. Ordered structure rectangles also match.

The fixed 512 MiB worldgen arena is caller-owned. Load creates it once.
Pass execution does not allocate. Lifecycle and checkpoint-load code can
call allocators. The fixed simulation and pass objects import none.

This milestone does not complete native world generation. C implements 3 of
107 registered passes. The other 104 pass bodies and their shared helpers
remain open. Oracle RNG transcripts are not available. C-side draw counts
and final RNG states are evidence for the native run only. They are not an
oracle transcript comparison.

Mob AI behavior coverage remains 0%. Fixed-capacity pools and slot allocation
exist. NPC defaults, natural spawn, update, collision, AI, combat, drops,
despawn, and replay do not exist in the native parity path.

Canonical result:
`out/hellstone/final-worldgen/result.json`. Its SHA-256 is
`909386ade531f959792ef3ee3f7bdc2eb101fafba46d7c68fe0ef81bf590d13d`.

## 2026-08-26 World-generation builder launch

Nine Grok category jobs converted the read-only maps into staged builder
briefs. Their pass lists contain all 107 IDs exactly once, with no duplicate
or missing ID. They define 86 shared-owner briefs and 98 pass briefs. A
READY category means its ownership plan is complete. It does not mean every
brief can run before its named dependencies land.

The canonical builder command is now
`make -C hellstone accept ACCEPT_CONF=/absolute/path`. It rejects unknown
keys, relative paths, missing fixtures, unsupported passes, and missing
evidence. It runs a warning-clean build, native tests, the isolated range,
the earlier native prefix, exact checkpoint matching, native RNG state and
draw counts, and ASan plus UBSan. It reports oracle RNG transcript and draw
comparison as unavailable.

Ocean Sand, registered pass 3, now matches boundary 3 to boundary 4. The
native prefix from boundary 0 to boundary 4 also matches. Its generation RNG
uses 96,015 draws and ends at `695f946f83e54464` for seed 12345.

Dirt Wall Backgrounds, registered pass 7, now matches boundary 7 to boundary
8 in isolation. Its generation RNG uses 4,198 draws and ends at
`a479e8bdab1c73a4` for seed 12345.

The state owner now binds `GenVars.tunnelX`, `mCaveX`, and `mCaveY` with
fixed capacities 50, 30, and 30. Boundary 7 loads the exact used values. The
generated schema map reports 158 native fields, 400 proven invariants, and 0
unsupported fields. `schema-wg-check` runs from `all` and `test`, uses
`uv run --no-project python`, and rejects stale checked-in tables. Worldgen
verification keeps RNG draw counts, call counts, digests, and final states.
It does not allocate unused per-call transcript buffers.

The shared terrain owner now provides a fail-closed TileRunner slice for type
53 and type 0 with `mudWall=false`, plus Mountinater, tile rules, and worldgen
queries. Full TileRunner remains blocked on PlaceWall and wall framing. The
hot owner objects import no allocator.

Sand Patches, Tunnels, and Mount Caves now match boundaries 4 to 5, 5 to 6,
and 6 to 7. Their generation RNG evidence is:

| Pass | Draws | Final state |
|---|---:|---|
| 4 Sand Patches | 2,508,179 | `76f69a3e20582fc2` |
| 5 Tunnels | 14,513 | `c5b54c4e399f475a` |
| 6 Mount Caves | 780 | `e146e1b4fdb45d5c` |

The native prefix from boundary 0 through boundary 8 now matches exactly.
Pass 5 writes `tunnelX` values 705, 677, 3729, 3321, 3363, and 3375. Pass 6
writes `mCaveX` values 1190, 2764, 1293, and 1901 and `mCaveY` values 233,
204, 242, and 212.

Three independent walls briefs also pass in isolation. Dirt Rock Wall Runner
matches boundary 42 to 43 with 129,630 generation draws. Wood Tree Walls
matches boundary 44 to 45 with zero draws. Muds Walls In Jungle matches
boundary 96 to 97 with 2,579 generation draws and writes jungle bounds 359
and 1103.

Native C now has exact bodies for 11 of 107 passes: 0 through 7, 42, 44, and
96. The contiguous native prefix is 8 of 107 passes through boundary 8. The
remaining 96 pass bodies are open. Mob AI behavior coverage remains 0%.
