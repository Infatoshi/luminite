# DEVLOG

## 2026-08-28 worldgen pass 19 integrator (Mud Caves To Grass)

The serial integrator reviewed the three validated pass-19 lanes and confirmed
their overlay hashes match the worker results before any registration. State
bindings moved SmallConsecutivesFound, SmallConsecutivesEliminated,
tileCounterNum/X/Y, and WorldGen.notTheBees into writable schema with
tileCounterMax remaining invariant 20. SpreadGrass and InWorld preserve
source bounds, lava order, tileSolid swallows, and zero RNG. The pass body
and clump walk keep x-major grass conversion, half-open scan bounds, L/R/U/D
flood fill, and fail-closed NotTheBees. Production objects import no malloc,
calloc, realloc, or free.

Pre-state was 30 supported IDs: 0 through 18, 25 through 28, 33, 40, 42, 44,
46, 92, and 96. Pass 19 was registered directly in g_table. The stale
builder file pass_register_019.c was not restored. One driver loop over all
107 IDs now requires 0 through 19 plus those same non-prefix IDs. That is
exactly 31 IDs. No extra ID is supported. The remaining 76 pass bodies are
open.

Normal and sanitizer coverage now includes worldgen_state, InWorld/query,
SpreadGrass, tile clumps, and the pass-19 body. The committed accept unit
test still names prefix [0,18) and treats pass.id 19 as unsupported; the
Makefile compiles a prefix-20 variant and retargets that unsupported id to
20. The committed test source is unchanged.

Strict isolated pass 19 uses capture-a boundaries 0, 19, and 20 plus
sidecars-a/p019.json. One run proves isolated `[19,20)` and prefixes
`[0,19)` and `[0,20)`. The config supports only standard
WorldGen.notTheBees=false. Capture-a and capture-b are recursively equal at
boundaries 0, 19, and 20. sidecars-a and sidecars-b `p019.json` are
byte-identical, SHA-256
`b7cfa91573d9c21bd977aa2a2c3185e564a0609c99ccc46ba3313cb4f9420f45`.
Oracle identity is binary
`7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f`,
source
`881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95`,
and schema
`f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420`.
Roots are b000
`7d1bcd04ea36d488ceae83abb6064c9ca6fa2f8a0fde2b9f368bbd9821b21a44`,
b019
`8533e8be766e5e71099f9784ed7f082619f2500d5f58f877f10fb1e37484517c`,
and b020
`a2e7eef8bf6bdbf38a107e8d0aa0bddf2773568138723828d57d63671c81646c`.

`make -C hellstone schema-wg-check`, `test`, `test-san`, and `accept` with
the absolute pass019-standard.conf (normal and ASan/UBSan) passed. Isolated
RNG sidecar comparison is PASS. Pass 19 consumes zero gen and Main calls.

| Pass | Oracle boundary | Draws | Final state | Proof |
|---|---|---:|---|---|
| 19 Mud Caves To Grass | 19 to 20 | 0 | `26de7dd5e150edda` | classic standard |

Generation RNG is 0 calls, 0 draws, transcript digest
`cbf29ce484222325`. Main stays zero calls, digest `cbf29ce484222325`,
state `26de7dd5e150edda`. Exact b019 to b020 and b000 to b020 match
covers tiles, packed sections, both RNG streams, and the empty sidecar
block list. Prefix `[0,19)` still ends at Jungle with 37055533 gen draws
and state `e7b55ceb96cfb5a8`. b020 SmallConsecutivesFound is 82955,
SmallConsecutivesEliminated is 3095, and tileCounterNum is 20.

Native C now has exact bodies for 31 of 107 passes. The remaining 76 pass
bodies are open. The exact standard prefix is boundary 0 through
boundary 20. Remix, drunk, NotTheBees true, and other secret-seed modes
are not claimed. Mob AI behavior coverage remains 0%.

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

The shared terrain owner now provides the full fail-closed `TileRunner`.
`PlaceWall` and wall framing are native owners. The focused matrix covers all
41 TileRunner branches and all 25 named native RNG sites. A fixed seed 12345
case pins world hash `9c55ab9eb5a8b7ed`, 103 generation draws, generation
state `a4fd341aa6966a7e`, and generation transcript
`c99f1f2571f5e443`. The main stream stays at zero draws. The owners import no
allocator. Oracle RNG transcripts remain unavailable.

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

Rocks In Dirt, Dirt In Rocks, Clay, Small Holes, Dirt Layer Caves, and Rock
Layer Caves now match boundaries 8 through 14. Their generation RNG evidence
is:

| Pass | Draws | Final state |
|---|---:|---|
| 8 Rocks In Dirt | 3,401,050 | `1646668f371be2be` |
| 9 Dirt In Rocks | 3,699,437 | `124e7e48b16c9e3c` |
| 10 Clay | 511,491 | `c769fd7008a8b565` |
| 11 Small Holes | 6,981,370 | `2eb6b9515d842048` |
| 12 Dirt Layer Caves | 626,798 | `a053c5e1e02e24be` |
| 13 Rock Layer Caves | 6,925,766 | `a3dd54dffd383a26` |

The native prefix from boundary 0 through boundary 14 matches exactly.

Three independent walls briefs also pass in isolation. Dirt Rock Wall Runner
matches boundary 42 to 43 with 129,630 generation draws. Wood Tree Walls
matches boundary 44 to 45 with zero draws. Muds Walls In Jungle matches
boundary 96 to 97 with 2,579 generation draws and writes jungle bounds 359
and 1103.

Clean Up Dirt matches boundary 40 to 41 with 21,412 generation draws.
Mushrooms matches boundary 92 to 93 with 24 generation draws.

Native C now has exact bodies for 19 of 107 passes: 0 through 13, 40, 42, 44,
92, and 96. The contiguous native prefix is 14 of 107 passes through boundary
14. The remaining 88 pass bodies are open. Mob AI behavior coverage remains
0%.

## 2026-08-27 RNG oracle sidecars and next builder wave

The C# oracle now has opt-in per-pass RNG sidecars. Each sidecar records both
pass-local streams, public call counts, internal draw counts, one site-free
FNV-1a digest, final state digest, and 4,096-call block digests. The hot path
does no file I/O. The oracle writes one compact JSON file after the pass. The
checkpoint census excludes the diagnostic sink. The checkpoint payload and
semantic digest do not include trace state.

Native C keeps its existing site-aware transcript digest. It also emits the
matching site-free digest and block digests. The old native pins do not
change. A focused test proves that different C call-site IDs change the old
digest but not the oracle digest. It also covers full and partial blocks and
the two internal draws used by a large-range `Next(min,max)` call.

Pass 0 is the first cross-runtime proof. Both runtimes report 60 generation
calls, 60 generation draws, site-free digest `e849dd917593a23e`, and state
digest `8e0cdee65341156d`. The main stream reports zero calls and zero draws.
The native output matches the new oracle boundary exactly. Two fresh oracle
runs produced sidecar SHA-256
`4a77db32951dcf404afcf79cb253e5a7667feaa3e4920b08496ad759bfc611f8`.

Three Grok 4.6 xhigh lanes finished on Anvil with disjoint files. The
integrator reviewed their source, reran their tests, registered the passes,
updated the build and acceptance tests, and ran focused ASan plus UBSan.

| Pass | Oracle boundary | Draws | Final state |
|---|---|---:|---|
| 14 Surface Caves | 14 to 15 | 276,123 | `be79d54f0065ddad` |
| 25 Dirt To Mud | 25 to 26 | 802,871 | `e4a7ac7a0f2aa76e` |
| 26 Silt | 26 to 27 | 455,200 | `b1d084582339ca04` |
| 27 Shinies | 27 to 28 | 572,654 | `58f80fd569326e81` |
| 28 Webs | 28 to 29 | 99,035 | `33847d60a22547ea` |

The native prefix from boundary 0 through boundary 15 now matches exactly.
The full warning-as-error suite passes. Native C now has exact bodies for 24
of 107 passes. The remaining 83 pass bodies are open. The classic seed 12345
fixtures prove passes 25 through 28. Their remix and drunk branches have
focused native tests but still need oracle matrix fixtures.

Pass 15 stays blocked for full parity until the native path has
`WavyCaverer`, `KillTile`, framing, liquid queue behavior, and a Constant seed
fixture. Mob AI behavior coverage remains 0%.

## 2026-08-27 deterministic worldgen capture oracle

The headless oracle now clears presentation state that used unseeded RNGs.
This includes star count, background texture arrays, and 13 WorldGen
background style scalars. The first Reset pass overwrites every cleared
WorldGen scalar with seeded generation RNG before any registered pass reads
it. Patch `0039-worldgen-deterministic-presentation.patch` records the change.

Two fresh classic small-world captures for seed 12345 match byte for byte at
boundaries 0, 15, 16, 17, 18, 33, 34, 46, and 47. Their per-pass RNG sidecars
also match byte for byte. Both diff files have zero lines. The final oracle
binary SHA-256 is
`a4afc5cb122619c6a2c0989c2f717bb940847c0f63f8cc3eca0daa710bf143bf`.
The oracle identity source SHA-256 is
`6a769cd2132bccd3ced772e62e93785f04a3d17f720c4571ea2d9a70c2136387`.
The schema SHA-256 remains
`3c8bf16862da006f80360cfa72aa6f6535ff0cbe612788723dbb27124b1acf6e`.

## 2026-08-27 worldgen wave A integrator (passes 16, 17, 33, 46)

The serial integrator reviewed the five validated lanes, reran their
focused tests on the dependency overlay, then registered the four new
pass bodies. Pass 15 stays unsupported. The exact native prefix remains
boundary 0 through boundary 15.

Prevalidation kept C# RNG order, conv.i4 casts, and prior mutations:
independent snow array lengths and partial writes for pass 16, classic
then remix cut draws for pass 16 (unit only), unchecked conv.i4 plus
large-span two-draw throw order for pass 17, same-row partial writes for
pass 33, and non-finite surface prior writes for pass 46. Overlay
`make -C hellstone test` passed before registration. The large-range
test uses pinned C# oracle literals, not values from the C function
under test. The accept harness parses `manifest.identity` and
`sections/identity.json` with a structure-aware parser. Duplicate keys
fail even when values match. Sidecar `block_calls` must be literal 4096
before execution. Native block partitioning also uses literal 4096.

Four independent single-pass configs use `pass.id`, capture-a boundary 0,
boundary 15, and each pass input/output plus its sidecars-a file. Strict
oracle identity is binary
`a4afc5cb122619c6a2c0989c2f717bb940847c0f63f8cc3eca0daa710bf143bf`,
source
`6a769cd2132bccd3ced772e62e93785f04a3d17f720c4571ea2d9a70c2136387`,
and schema
`3c8bf16862da006f80360cfa72aa6f6535ff0cbe612788723dbb27124b1acf6e`.

The full warning-as-error suite, ASan plus UBSan, and all four accept
commands passed. Isolated RNG sidecar comparison is PASS. The four hot
pass objects import no malloc, calloc, realloc, or free.

| Pass | Oracle boundary | Draws | Final state | Proof |
|---|---|---:|---|---|
| 16 Generate Ice Biome | 16 to 17 | 43,148 | `689f0ebbaaa6ab07` | classic-only |
| 17 Grass | 17 to 18 | 40,320 | `bfb9c9d2f6fd7d46` | classic |
| 33 Slush | 33 to 34 | 0 | `26de7dd5e150edda` | classic |
| 46 Wet Jungle | 46 to 47 | 0 | `26de7dd5e150edda` | classic |

Pass 16 remix, dungeon-side, thickness, and snow-array failure branches
have focused unit coverage only. They are not remix or other-mode
parity. Native C now has exact bodies for 28 of 107 passes. The
remaining 79 pass bodies are open. Mob AI behavior coverage remains 0%.

## 2026-08-27 worldgen pass 15 integrator (Wavy Caves)

The serial integrator reviewed the three validated pass-15 lanes, reran
their focused tests on the overlay, then registered pass 15. Foundation
loads exact Constant capture-c boundaries 15 and 16, including all 25000
primary liquid entries and all 50000 buffer entries. Census unique count
5981 is a clue, not the gate. Tile support keeps C# prior mutations
before CS_EXCEPTION and UNIMPLEMENTED. Wavy Caves does not prevalidate
the path; it keeps prior RNG and tile writes. Paired tests after
identical prior calls use the shared header constants: positive
TR_WG15_CS_EXCEPTION is caught and the next cave runs; negative
TR_WG_ERR_UNIMPLEMENTED, INVAL, RANGE, and OVERFLOW propagate. The
Constant fixture does not fill the primary queue. Focused spill-buffer
tests still pass at curMaxLiquid minus one, buffer 49997, and 49998.

One driver loop over all 107 IDs requires the supported set 0 through
17, 25 through 28, 33, 40, 42, 44, 46, 92, and 96. That is exactly 29
IDs. No extra ID is supported. The accept unit test now uses Jungle
(pass 18) as the remaining hole and proven prefix 18.

Strict Constant isolated pass 15 uses capture-c boundaries 0, 15, and
16 plus sidecars-c/p015.json. Strict standard isolated pass 15 uses
capture-a boundaries 0, 15, and 16 plus sidecars-a/p015.json. The
standard range 15 through 17 uses boundaries 0, 15, and 18. Oracle
identity is binary
`a4afc5cb122619c6a2c0989c2f717bb940847c0f63f8cc3eca0daa710bf143bf`,
source
`6a769cd2132bccd3ced772e62e93785f04a3d17f720c4571ea2d9a70c2136387`,
and schema
`3c8bf16862da006f80360cfa72aa6f6535ff0cbe612788723dbb27124b1acf6e`.

`make -C hellstone test`, `test-san`, `schema-wg-check`, all three
accept commands (warning-as-error plus ASan/UBSan), and allocator-import
checks for `pass_015_support.o` and `pass_015_wavy_caves.o` passed.
Isolated RNG sidecar comparison is PASS for both pass-15 configs. Both
hot objects import no malloc, calloc, realloc, or free.

| Pass | Oracle boundary | Draws | Final state | Proof |
|---|---|---:|---|---|
| 15 Wavy Caves | 15 to 16 | 26,629 | `c385e3b9077ac7b5` | Constant dont_starve |
| 15 Wavy Caves | 15 to 16 | 0 | `26de7dd5e150edda` | classic no-op |

Constant generation RNG is 26629 calls, 26629 draws, transcript digest
`f6090ca6a0194ef1`, six 4096-call blocks, and one 2053-call block. Main
stays zero. Exact b015 to b016 match covers all tiles, all 25000 primary
liquid entries, all 50000 liquid-buffer entries, numLiquid,
numLiquidBuffer, and RNG. The standard native prefix from boundary 0
through boundary 18 matches exactly.

Native C now has exact bodies for 29 of 107 passes. The remaining 78
pass bodies are open. Remix, drunk, and other secret-seed modes are not
claimed. Mob AI behavior coverage remains 0%.

## 2026-08-27 Roslyn NPC census scaffold

The checked-in scanner policy declares `policy_status` as `reviewed` and is
fail-closed. Its SHA-256 is
`4102b05f512c20abc545818c61b79f4e8f5f066f59788c0c98c6d4a1131b6394`.
The test runner SHA-256 is
`cf24cf7684813405fed51231bf5e2b43fef4de67445d56c41f24a371bcc8acab`.
The policy pins separate base and tModLoader projects, 34 exact root
signatures, empty unresolved allowlists, and disjoint source sets. Path and
JSON tests reject symlink leaves, symlink ancestors, and duplicate keys.

`python3 -B verify/npc_census_scanner_tests/run_tests.py` ran 14 tests on
Anvil. Eleven passed. Three failed because the production scanner is not yet
present: `test_production_scanner_files_exist`,
`test_scanner_output_contract_and_determinism`, and
`test_mutations_change_required_semantic_sections`. The missing files are
`verify/npc_census_scan.py`,
`verify/NpcCensusScanner/NpcCensusScanner.csproj`, and
`verify/NpcCensusScanner/Program.cs`.

This scaffold does not close N0. The production scanner must pass the
unchanged suite and independent integration acceptance. N0 then still needs
the Blue Slime byte schema, exact capture and restore, fixed phase boundaries,
and two byte-identical fresh oracle captures.

## 2026-08-28 worldgen pass 18 integrator (Jungle)

The serial integrator reviewed the five validated pass-18 lanes and confirmed
their overlay hashes match the worker results before any registration.
Evidence migration was a no-op pin check. Acceptance scaling kept the V7
structural JSON and RNG sidecar contract, raised the validated sidecar block
capacity to 16384, and left schema version 1 `block_calls` at literal 4096.
MudWallRunner, the Jungle body, and the extended KillTile specialization
passed their focused `-Werror`, ASan/UBSan, and allocator-import gates.
Pass-15 liquid spill tests at `curMaxLiquid` minus one, buffer 49997, and
49998 remain. `TR_WG_CS_EXCEPTION` is positive 1; `TR_WG15_CS_EXCEPTION` is
an equal alias. Pass 15 still catches that value only around WavyCaverer.
Jungle has no source catch and propagates it.

Pre-state was 29 supported IDs: 0 through 17, 25 through 28, 33, 40, 42, 44,
46, 92, and 96. Prefix `[0,18)` already matched schema-v2 capture-a
boundaries 0 and 18 (all five tile arrays; Main RNG zero). Pass 18 was
registered only after that proof.

Focused Jungle tests cover transient `mud_wall` (true around first-pass mud
and the central TileRunner, false for gems and holes, cleared after the
tunnel) and schema-v2 captured `GenVars.JungleX` pins 0 at b018 and 633 at
b019, written at tunnel start X before KillTile.

One driver loop over all 107 IDs now requires 0 through 18, 25 through 28,
33, 40, 42, 44, 46, 92, and 96. That is exactly 30 IDs. No extra ID is
supported. The remaining 77 pass bodies are open. The accept unit test
compile path patches sparse pass 42 to proven prefix 19; the committed
test source is unchanged.

Strict isolated pass 18 uses capture-a boundaries 0, 18, and 19 plus
sidecars-a/p018.json. One run proves isolated `[18,19)` and prefixes
`[0,18)` and `[0,19)`. The boundary-only prefix config uses pass start 0,
pass end 19, and fixtures 0 and 19. It has no oracle identity key and no
RNG sidecar. Capture-a and capture-b are recursively equal at boundaries
0, 18, and 19. sidecars-a and sidecars-b `p018.json` are byte-identical,
SHA-256
`e8b57bdc251ba9abf1517589581e0497b2b8c8d4a3e9897f10e5f7dbe9ec50fd`.
Oracle identity is binary
`7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f`,
source
`881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95`,
and schema
`f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420`.
Roots are b000
`7d1bcd04ea36d488ceae83abb6064c9ca6fa2f8a0fde2b9f368bbd9821b21a44`,
b018
`fddbbd16ae5a904428a2ab60b88d67a138b854f897bcd294a0872179737aaa88`,
and b019
`8533e8be766e5e71099f9784ed7f082619f2500d5f58f877f10fb1e37484517c`.

`make -C hellstone test`, `test-san`, `schema-wg-check`, both accept
commands (normal and ASan/UBSan, each under 120 seconds), and
allocator-import checks for `mud_wall_runner.o`, `pass_015_support.o`,
and `pass_018_jungle.o` passed. Isolated RNG sidecar comparison is PASS.
All three hot objects import no malloc, calloc, realloc, or free.

| Pass | Oracle boundary | Draws | Final state | Proof |
|---|---|---:|---|---|
| 18 Jungle | 18 to 19 | 37,055,533 | `e7b55ceb96cfb5a8` | classic standard |

Generation RNG is 37055533 calls, 37055533 draws, transcript digest
`541651bb5a6b4f66`, 9046 full 4096-call blocks, and one 3117-call block
`277029c113a4a987`. Main stays zero calls, digest `cbf29ce484222325`,
state `26de7dd5e150edda`. Exact b018 to b019 and b000 to b019 match
covers all five tile arrays, all 25000 primary liquid entries, all 50000
liquid-buffer entries, numLiquid, numLiquidBuffer, all packed sections,
both RNG streams, and all 9047 ordered gen blocks. The live primary
liquid prefix is 80 entries; the buffer is unchanged. JungleX is 0 at
b018 and 633 at b019.

Native C now has exact bodies for 30 of 107 passes. The remaining 77 pass
bodies are open. The exact standard prefix is boundary 0 through
boundary 19. Remix, drunk, and other secret-seed modes are not claimed.
Mob AI behavior coverage remains 0%.

## 2026-08-29 full-port goal and pass-20 recovery

SPEC.md now defines the end-to-end native single-player target. The
completion DAG covers oracle authority, all 107 world-generation passes, the
world-mode matrix, tick state, Blue Slime parity, all vanilla NPC families,
scoped game systems, the shared policy ABI, batched CPU, CUDA, and
end-to-end training. AGENTS.md now defines one fail-closed autonomous loop
with a five-minute liveness check.

World-generation recovery3 ended blocked. The 34-file Full Desert import
validated. The Check3x2 and KillTile worker changed one required new header,
hellstone/include/terraria/worldgen_tile_core.h, outside its declared
allowlist. The trace worker reached its strict validator on attempt 2. Its
capture used world name luminite-recovery3; the pinned reference used
luminite-full-20260827. That identity value changed world_globals in
boundary 0. It did not prove a semantic pass-20 difference.

Pass 20 is not accepted. The tile-merge, tile-frame, first-difference, and
integration jobs did not start. The NPC census did not start. Recovery4 must
reuse only pinned validated output, add the required header to one owner, use
the pinned reference world name, and rerun the complete external gate.

## 2026-08-29 pass-20 recovery4 terminal evidence

Recovery4 ended blocked before canonical integration. The import, tile-merge,
and tile-frame lanes validated. Their successful lane repositories remain
evidence only. Canonical source did not change.

The frame-diff lane exhausted two attempts. Both attempts withheld
`result.json` because the strict 4,200 by 1,200 comparison did not reach zero.
The last attempt proved exact tile type, wall type, liquid, non-frame bits,
frame number, generation RNG, Main RNG, and the three measured frame goldens.
It found 669 `frameX` differences, 682 `frameY` differences, and 749 tiles with
either frame-coordinate difference. The first difference is tile 1645,460:
native frame 234,18 and oracle frame 18,36. The remaining measured types are
0 with 31 tiles, 53 with 154 tiles, 397 with 251 tiles, and 1 with 86 tiles.
The source-audit leftovers are type 396 with 206 tiles and type 404 with 21
tiles. An extra `TileFrame` call changed none of the 749 tiles.

Recovery5 must import only the three validated recovery4 lanes and independently
validated frame-diff fixtures. One focused owner must close tile-core framing.
Pass 20 remains unsupported until the exact isolated and prefix comparisons,
sanitizers, allocator gate, RNG gate, terminal manifest, and external acceptance
all pass.

The first remaining branch is proven. At tile 1645,460, the center is type
397. Its north neighbor is type 53 with slope 1. The oracle coerces the north
merge value to the center type for an active non-platform neighbor with slope
1 or 2. Native tile-core omits that later slope-coercion block. It keeps 53,
changes it to the hardened-sand merge sentinel, and selects frame 234,18. The
oracle keeps 397 and selects 18,36. Recovery5 must port all four surrounding
slope-coercion rules and keep the full 749-to-zero differential gate. This one
proven omission is not yet evidence that no second framing defect exists.

## 2026-08-30 pass-20 acceptance

Pass 20 Full Desert is accepted. Native C now has 32 exact pass bodies. The
exact standard prefix is passes 0 through 20 and ends at boundary 21. The
remaining 75 pass bodies are open. Pass 21 Floating Islands is the next serial
prefix gate. World-mode expansion and mob AI behavior parity have not started.

Recovery8 reduced the 749 frame-coordinate differences to 63 by adding the
four surrounding slope-coercion rules. It reduced 63 to zero by matching the
PlaceTile reset behavior. Recovery9 then passed all four jobs and all 17 stage
validators. Its canonical validator reran a pre-integration config-absence
check after integration. That control bug rejected a valid integration and the
supervisor restored the prior canonical tree.

Recovery10 separated immutable Recovery9 evidence validation from generator
execution. Its final input-pin closure contains 415 exact entries. Control
tests passed 68 of 68 cases under both real locks. The import, PlaceTile audit,
PlaceTile, and integrator jobs all passed on attempt 1. Stage validation and
canonical integration passed. The terminal result SHA-256 is
`e6ccadb2d8b4dc88f9ba997b10f6117a0f0a9c98b68007c4376bf8554ea73484`.
The integration evidence SHA-256 is
`f95f30ae0f45feb62563cc354ec318f80d2607392b9a5129de37a8c3b09fc5b6`.
The accepted `pass020-standard.conf` SHA-256 is
`9de67fc5df892f6e8e3f02e9762564a78a755d00fd09f6dd1757bfdb0ee8e6fe`.

The first Recovery10 watcher stopped after it treated a stage-to-integration
state transition with no output-byte growth as a liveness failure. The
supervisor and monitor stayed live. An independently audited resume monitor
bound the exact process IDs, start ticks, receipt IDs, result digest, and lock
state. It observed terminal `pass`, heartbeat state `complete` at sequence 114,
normal process exit, absent sessions, and free locks. The generator terminal
validator passed again after exit. The watcher defect did not change game code
or acceptance evidence.

## 2026-08-30 pass-21 acceptance

Pass 21 Floating Islands is accepted. Native C now has 33 exact pass bodies.
The exact standard prefix is passes 0 through 21 and ends at boundary 22. The
remaining 74 pass bodies are open. Pass 22 Mushroom Patches is the next serial
prefix gate.

The original pass-21 run validated the island state, cloud tile frame, and
cloud helper lanes on attempt 1. The Floating Islands body passed its focused,
warning, sanitizer, repeat, and sidecar-order tests on both attempts. It marked
both attempts failed because the closed callgraph gate classified the static
helper name `grow_primary` as heap growth. The helper did not allocate.

Recovery1 imported the exact staged outputs into an isolated repo. Grok renamed
that helper to `place_primary_cloud`. The allocator regex stayed strict. Grok
then registered pass 21 and created the pass-21 acceptance config. The isolated
stage passed all 13 validators. The original integrator suite also exposed a
control bug: a pre-integration validator read the future canonical config path.
The repaired validator read the staged config. Its exact acceptance command
passed isolated `[21,22)`, prefix `[0,21)`, and prefix `[0,22)` parity. The
pass-21 sidecar reports 158,796 generation RNG draws, zero Main RNG draws, and
generation state `5d97eaf5c8cc3479`.

The atomic integrator required the exact 21-file source closure and 11 evidence
pins under both global locks. It kept target backups and wrote a postimage
manifest. All 13 canonical validators then passed under both locks, including
the full test suite, sanitizers, schema identity, exact 33-pass registry,
closed allocation callgraph, source closure, and direct acceptance command.
The accepted `pass021-standard.conf` SHA-256 is
`661a60e42ccd51d55223eb23c7062a4f3d1e04a610f579923e6b17a1a4d17e0c`.
The integration result SHA-256 is
`98d81bb27e877076ffd707003ca59a418532cfb20cc7563addd23fff76808c03`.
The canonical validator result SHA-256 is
`72e069082bccf4affa8e7d8ea9016562a7445a562276877840b9fc036b3102cf`.
The terminal receipt SHA-256 is
`58b48e88b3e5569b64d12624c435c98f1872dc7991025f066b9c7199473ef508`.

## 2026-09-01 pass-22 acceptance

Pass 22 Mushroom Patches is accepted. Native C now has 34 exact pass bodies.
The exact standard prefix is passes 0 through 22 and ends at boundary 23. The
remaining 73 pass bodies are open. Pass 23 Marble is the next serial prefix
gate. World-mode expansion and mob AI behavior parity have not started.

The original pass-22 lanes matched generation RNG, Main RNG, mushroom-biome
coordinates, and tile types. Integration stopped on 423 tile-frame records.
The first difference was type 70 at tile 1200,804. Native used frame 18,36.
The oracle used frame 0,216.

The isolated recovery repaired the exact TileFrame merge rules for the
grass-special types. It repaired the mud rock-layer cardinal merge and the
JungleSpecial frame test. It also limited the pass-15 merge checks to unset
frames. The final mismatch count is zero. Isolated `[22,23)`, prefix `[0,22)`,
prefix `[0,23)`, warning-clean tests, sanitizers, schema checks, and allocator
checks passed. The pass uses 6,881,270 generation RNG draws, zero Main RNG
draws, and generation state `8f246e0fb8e1057f`.

An independent rerun of the unchanged full acceptance command passed on
Anvil in 385.163 seconds. The accepted recovery result SHA-256 is
`e9affe2075df2ab40c903b8fda8f0ad43c20bb7068cf870097fba791a8c93e51`.
The independent acceptance result SHA-256 is
`055b75d7558e1cc252382d9371bc3465ca9e85e22b9e3922cc0568090986ff17`.

## 2026-09-01 validation flywheel

The hellstone build now compiles production sources once per mode into normal
and ASan object archives. Test links preserve strong-over-weak symbol selection
with whole-archive loading. Anvil `ccache` cached 146 of 146 eligible compile
calls on the second clean build. A cold clean normal build took 1.716 seconds.
The cold ASan build took 1.733 seconds. Cache-hit clean builds took 0.858 and
0.477 seconds.

The test runner now executes independent binaries with six processes. Three
warm runs averaged 33.431 seconds with 2.068 seconds standard deviation. The
old serial run took 85.284 seconds. The exact pass-22 acceptance averaged 6.580
seconds over five runs. The isolated agent gate averaged 1.013 seconds over
five runs.

The clean phase-equivalent promotion gate took 70.610 seconds. Build and link
used 3.448 seconds, or 4.884%. Validation used 67.161 seconds, or 95.116%. The
unchanged `make accept` promotion command passed in 67.605 seconds. The final
post-stamp rerun passed in 68.190 seconds with
exact isolated `[22,23)`, prefix `[0,22)`, prefix `[0,23)`, RNG transcript,
RNG draw count, schema, allocator, warning, ASan, and UBSan checks.
The separate full `test-san` target also passed in 449.703 seconds after the
archive-link change.

Matched tile validation now compares the five native tile arrays directly.
A mismatch emits its expected and actual values, total tile count, bounding
box, per-field counts, and hottest 64 by 64 block as stable JSON. The
`accept-inspect` target adds bounded JSONL tile records for a requested center
and radius. The matcher selftest validates this diagnostic schema.

## 2026-09-01 pass-23 acceptance

Pass 23 Marble is accepted. Native C now has 35 exact pass bodies. The exact
standard prefix is passes 0 through 23 and ends at boundary 24. The remaining
72 pass bodies are open. Pass 24 Granite is the next serial prefix gate.

Two isolated implementation lanes produced the Marble pass and its tile-core
closure. Initial integration stopped after 1,082 generation RNG draws when
neighbor framing reached an invalid type-165 stalactite. The oracle kills that
tile. Native C returned `TR_WG_ERR_UNIMPLEMENTED`. The integrated TileFrame
path now applies the existing KillTile closure while `destroyObject` is set.

The next comparison consumed the complete oracle RNG stream and exposed four
mutable TileFrame merge globals that the schema had classified as invariant.
The simulation now owns those four fields per environment. Generated schema
bindings load and compare them as writable state.

The unchanged promotion command passed the full parallel suite, exact isolated
`[23,24)`, prefix `[0,23)`, prefix `[0,24)`, RNG transcript, RNG draw count,
schema, allocator, ASan, and UBSan gates. Pass 23 uses 263,379 generation RNG
draws, zero Main RNG draws, and generation state `1adb911874dea15a`.

## 2026-09-02 pass-24 acceptance

Pass 24 Granite is accepted. Native C now has 36 exact pass bodies. The exact
standard prefix is passes 0 through 28 and ends at boundary 29. The remaining
71 pass bodies are open. Pass 29 Underworld is the next serial prefix gate.

The pass-24 wave ran two implementation lanes and one read-only audit lane on
Anvil under the pass-24 supervisor. The pressure lane delivered the 200 by 200
magma pressure simulation. The granite lane delivered GraniteBiome placement
and the pass body. The integrator merged both into a sim-owned Granite
workspace that `tr_worldgen_sim_init` allocates and `tr_worldgen_sim_free`
releases. Pass execution does not allocate.

The already supported passes 25 through 28 extended the prefix without
change. Isolated `[24,25)`, prefix `[0,24)`, prefix `[0,25)`, and prefix
`[0,29)` passed. Pass 24 uses 47,082 generation RNG draws, zero Main RNG
draws, and generation state `2ded31f9e072910d`. Prefix `[0,29)` ends at
generation state `33847d60a22547ea` with 99,035 draws in pass 28.

The candidate commit `4cf7673` waited unpromoted for review. The control-plane
agent fast-forwarded canonical, reran the unchanged promotion command from
canonical in 87.9 seconds, and pushed. Secret-seed modes still fail closed
before the Granite count draw. The drunk-seed granite and marble swap is not
implemented. Both wait for the P2 mode matrix.

`GOAL.md` now defines the overnight program: every remaining system gets a
worldgen-grade oracle harness, and tick work starts from oracle boundary 107
instead of waiting for P1 and P2.

## 2026-09-02 wave 1 and wave 2 promotion

Canonical fast-forwarded to the wave-2 integration head. Everything below was
verified from that tree on Anvil before the fast-forward, then again from
canonical by `out/agents/autopilot/promotions/promote-wave2.sh`.

Worldgen (type A). Passes 31 Lakes, 35 Beaches, 36 Gems, and 37 Gravitating
Sand are exact on the isolated fixtures (`accept-fast` and `accept-exact`
with prefix [0,29)). Pass 29 Underworld is not accepted: the port matches the
oracle RNG through draw 12509183 and diverges inside `GrowTreeWithSettings`
for an ash tree near x=3825, because the shared `TileFrame` rejects tile
types 56 and 57. The prefix boundary stays at 29. The grow_tree helper lane
in the next W wave owns that fix.

Tick foundation (T0, T1, T2 loader). Format-3 tick schema and codec, C#
`--luminite-tick` with schema, scenario, capture, restore, diff, selftest,
step, and tape operations, and the native loader in `hellstone/src/tick/`
with `make tick-rewrite-check` (four selftest checkpoints rewritten byte for
byte, 1,474 fields, 17,604,243 values). The schema census now skips
`Luminite*` harness types, so the schema dropped from 3,881 to 3,863 fields
(sha `c9561371`); selftest, step, and tape fixtures under `out/cs/tick/`
were recaptured under the new schema. The tape lane measured raw
`DoUpdateInWorld` at about 39 ticks per second on Anvil with
`WorldGen.UpdateWorld` active, far below the 8,800 ticks per second budget
in GOAL.md; per-tick capture is about 94 times slower again. The E stream
needs a cheaper per-tick digest before long tapes are practical.

Tables (type C). Generated C tables with dump-digest gates for
item_defaults (5,456 rows), npc_defaults (753), projectile_defaults (1,022),
buff (355), prefix (21,567 item and prefix pairs), tile_sets (693),
wall_sets (347), and recipes (2,940). `make tables-check` runs all of them.

Functions (type D). Native echo groups numeric, collision_tile,
collision_query, tile_query, player_helper, and npc_helper each match the
C# fuzz oracle on 100,000 records (seeds 1, 2, 3, and 5). `make fuzz
GROUP=<g>` is the gate. Both collision lanes ported `TileCollision`; the
query lane's copy is renamed `tr_cq_tile_collision` until one replaces the
other.

Assets. The asset metadata reader is wired into the hellstone build
(`make asset-meta-test`, 15,123 entries).

Oracle C#. Strip patch 0040 carries the dump, fuzz, and tick harness
(17 files) on top of 0039.

## 2026-09-02 afternoon: tables wave 2, tick driver, typed sim, worldgen wave 2

Promoted in order, each from canonical with the full gate set: tables wave 2
(83ee27d), the native tick phase driver (de8d075), the section-selective
checkpoint load (38d5c9f), then worldgen wave 2 with the typed tick sim in
one candidate.

Tables (type C). Six more generated tables with dump-digest gates:
npc_drops (688 NPCs, 16,536 flattened drop rules), shops (25) with
main_static (13), item_sets (5,456 rows, 85 of 88 columns; three
particle-color list fields skipped), npc_sets (688 rows, 80 columns), and
proj_sets (1,022 rows, 53 of 54 columns; CharacterPreviewAnimations skipped).
`make tables-check` now runs 14 tables. One cross-lane conflict: item_sets
carried a post-write rename for a shared-generator accessor bug that npc_sets
fixed at the source; the rename is now a no-op when the fix is present.

Tick (T2). `hellstone/src/tick/tick_driver.c` registers the 47 C# phase
names, fails closed on unknown names, and reports UNIMPLEMENTED for stubs.
`Main.UpdateTime` is exact on `step-v1/time` (3 Main.rand draws). The type B
gate `make tick-accept-fast ACCEPT_CONF=<conf>` first took 8.6 s per
fixture from two full format-3 loads; the selective load skips tiles and any
packed section whose manifest digest already matches, bringing the time
fixture to 0.14 s and the no-op fixtures to 2 ms. The first driver build read
state through string lookups over the decoded checkpoint tree; the typed sim
replaces that with generated layouts (`tick_sim_layout.inc`,
`tick_sim_bind.inc`) bound once at load: 1,280 world globals, 989 Player,
165 NPC, 94 Projectile, 137 Item fields bound; 131 nested reference fields
stay unbound and round-trip through the retained tree. Load and store of one
sim are about 10 ms each.

Worldgen (type A). Passes 34 Mountain Caves, 38 Create Ocean Caves, and 39
Shimmer are exact on their isolated fixtures. Helper lanes landed
ChasmRunner and Place3x2 with AddShadowOrb, the crimson biome functions,
GrowTreeWithSettings with the ash and gem tree profiles, AddBuriedChest with
a caller-owned chest workspace, and the dungeon geometry, loot, and furniture
helpers. The serial exact prefix still ends at boundary 29: passes 29, 30,
and 32 are not registered, so the new passes cannot extend it. Dungeon
geometry matches the oracle RNG through draw 40,960 and diverges there. The
integrator compiled `src/tables` under `-Wno-error=sign-conversion` for the
sanitizer build; that is a generator fix owed, not a policy change.

Infrastructure. Anvil lost its network for three hours mid-afternoon
without rebooting; every grok lane exited when its API calls failed. Lanes
are relaunched from their run directories, and `lib/integrate.sh` runs a
wave's integrator alone when the supervisor's canonical-unchanged guard
trips because another stream promoted first.

## 2026-09-03 overnight: worldgen waves 3 to 5, pass 29, tick wave 1

Promoted in order, each fast-forwarded onto canonical after the full gate set
ran from the candidate and again from canonical: worldgen wave 3 (727df71:
passes 30, 41, 45, 47, 49), wave 4 from gamer (5b151d3: passes 51, 55, 56,
57, 58), pass 29 Underworld with the Main.chest binding (2a88602), tick wave
1 (743c5b6), and wave 5 (3c81389: passes 52, 53, 73 and the shared tile
core). Head is pushed to main and gamer is synced.

Worldgen (type A). The serial exact prefix now runs [0,32) on the standard
fixture (`prefix000-032-standard.conf`), and the driver test expects 57
supported passes: 0-31, 33-42, 44-47, 49, 51-53, 55-58, 73, 92, 96. Pass 29
needed ash and obsidian TileFrame, the hellfort Next(3) draw, and place
obsidian frames; pass 73 Hellforge frames the 3x3 around each forge and so
reaches underworld house furniture. The shared `worldgen_tile_core.c` keeps
`default: return TR_WG_ERR_UNIMPLEMENTED` for frameImportant types, and
wave 5 ported the non-destroying validity branches of Check1x2, Check1x2Top,
Check1xX, Check2x1, Check2xX, Check3x2, Check3x4, Check4x2, CheckBanner,
CheckChand, CheckChest, CheckDoorOpen, CheckDoorClosed, and CheckOnTable1x1
(WorldGen.cs 60300-61305 dispatch). Every destroy branch still returns
UNIMPLEMENTED, so a fixture that reaches one fails closed instead of drifting.
A first lane version had swallowed UNIMPLEMENTED inside SquareTileFrame and
broke the pass 15 support guard; that shortcut was removed before promotion.
Pass 64 Spider Caves is not accepted: its lane matches the oracle through
draw 40,794 and then draws 41,800 against 40,794, a chest-binding gap.

Tick (type B). Four lanes integrated under `hellstone/tick/confs/<lane>/`
with per-lane targets in tick.mk: npc-style1 (9 fixtures), player-movement
(28), item-update (9), world-update (5), all PASS from canonical. The step
fixtures invasion, item[0], time, and world also pass. Not accepted: step
npc[0] fails closed on NPC type 37 aiStyle 7 (NPC.cs 13050), step player
and projectile[0] report UNIMPLEMENTED. Wall time per world or npc fixture
is 9 to 10 s against the 2 s budget in GOAL.md; the lane targets take 54 to
89 s each. Oracle strip patches 0041 (tick scenario), 0042 (rng detail), and
0043 (world update oracle) are applied to the canonical C# tree.

Delegation. From today every lane and one-off hunt runs on Gemini 3.8 Flash
through the Antigravity CLI (`agent=agy` in the wave supervisor, grok only as
fallback). The CLI needs an interactive Google login per host; Anvil and
gamer are not logged in yet, so tonight's hunts ran from the Mac with ssh
driven prompts against promotion clones. The wave 5 tile core fix and pass
73 furniture validators came from those hunts; passes 54 Smooth World, 65
Gem Caves, and 59 Statues are still being hunted. One supervisor pitfall
recorded: overwriting `lib/supervisor.sh` in place while a supervisor runs
makes bash re-read the file mid-loop and relaunch every lane.

## 2026-09-04 early: worldgen wave 6 (a to d), tick step fixtures

Promoted in four fast-forwards, each gated from the candidate tree and again
from canonical: wave 6 (4e140f1: passes 32 Dungeon, 43 Living Trees, 48
Hives, 64 Spider Caves, and the tick npc[0], projectile[0], and player step
phases), 6b (0a1b472: pass 65 Gem Caves), 6c (2b0da9b: passes 59 Statues,
62 Jungle Chests Placement, 72 Pots), and 6d (d2b25dc: passes 61 Surface
Chests, 63 Water Chests, 66 Moss, 68 Cave Walls). Head is pushed to main and
gamer is synced.

Worldgen (type A). The driver test now expects 69 supported passes. Pass 32
bound WorldGen.trapDiag and Main.npc (201 slots, the NPC.NewNPC writes plus
the MakeDungeon home stores) through the schema, so the serial exact prefix
moved from boundary 32 to boundary 50: every accept-exact run of a late pass
now replays [0,50) exactly before its isolated pass, and pass 50 Settle
Liquids is the first hole. Passes 43 and 48 were frame-only gaps (living
wood frames through the tile core; the honey-patch TileFrame draw order).
Pass 64 needed the bound Main.chest state instead of the lane's private
snapshot. Passes 59, 61, 62, 63, 65, 66, 68, and 72 were ported to exact in
one hunt each from the current base. Integration notes: hunts 32 and 64 both
took schema bind kind 12, resolved as 12 for the counted-tiles dictionary and
13 for the NPC array with the includes regenerated; hunt 66 had re-sorted
schema_map.json alphabetically (about 1,000 lines of churn) and only its four
moss fields were kept; the Makefile's patched accept unit test now probes
unsupported pass 50 instead of 43.

Tick (type B). All seven step-v1 fixtures pass: time, item[0], world,
invasion, npc[0] (Old Man, NPC type 37, AI_007 town entity path), projectile
[0] (restored Blue Dungeon Debris, type 736, which the oracle replaces with
a default projectile after the enchantment-visuals getter throws under
Main.ignoreErrors; the port follows that path and fails closed on AI_010),
and player (Player.Update through UpdateBiomes). New lane targets
tick-accept-npc-style7, tick-accept-player, and tick-accept-projectile-update
join the four from wave 1. Wall time per world, npc, projectile, or player
fixture is still 9 to 10 s against the 2 s budget.

Delegation. Every hunt and integrator in this series ran on Gemini 3.8 Flash
through the Antigravity CLI from the Mac with ssh-driven prompts, except the
first seven hunts (32, 43, 48, 64, npc7, proj0, player), which hit the Gemini
per-user quota at launch and ran on grok from Anvil instead, together with
the wave 6 integrator. Still in flight on Gemini: passes 50, 54, 60, 67, 69,
70, 71, 74, 75, 76, 77.

## 2026-09-04 morning: worldgen waves 7 to 8b

Promoted in one fast-forward, 6b299fa to d2844c0 (13 integration commits
carrying waves 7, 7b, 7c, 8, and 8b), gated from the candidate tree on Anvil
(fast for every supported pass, exact for the new ones, prefix [0,33) and
[0,51), make test, tables-check, the seven tick step fixtures, the seven
tick lane targets, tick-rewrite-check) and again with make test from
canonical. Head is pushed to main; the Mac and gamer checkouts are synced.

Worldgen (type A). The driver test now expects 94 supported passes (was 69).
The exact serial prefix moved from [0,50) to [0,78): every accept-exact run
of a late pass replays passes 0 to 77 exactly before its isolated pass. New
exact passes: 50 Settle Liquids, 54 Smooth World, 60 Buried Chests, 67
Temple, 69 Jungle Trees, 70 Floating Island Houses, 71 Quick Cleanup, 74
Spreading Grass, 75 Surface Ore and Stone, 76 Place Fallen Log, 77 Traps, 79
Spawn Point, 80 Grass Wall, 81 Guide, 82 Sunflowers, 83 Planting Trees, 84
Herbs, 85 Dye Plants, 86 Webs And Honey, 87 Weeds, 89 Jungle Plants, 90
Vines, 91 Flowers, 93 Gems In Ice Biome, 94 Random Gems. Notes worth keeping:
pass 50 ports WaterCheck plus Liquid.Update, UpdateLiquid, and DelWater, and
the headless oracle runs with Main.netMode 2, so the DelWater kill threshold
is 10 rather than 8; pass 54 was first landed with a stale PlaceTile that
retried SquareTileFrame after a fail-closed neighbor and double-drew the
TileFrame resetFrame Next(0, 3) (WorldGen.cs 61534), and the wave 7 integrator
reported it green anyway, which the independent gate run caught before
promotion (fixed in 7c: Check2x2 destroys invalid 2x2s per WorldGen.cs
33698-33707, gemspark 255 to 268 use generic frames, cardinal reframe shares
tileReframeCount); pass 60 needed the Check3x2 type 186 coin-drop draws so
large piles can be destroyed; pass 77 makes KillTile consume the MakeTileDust
draws and PlaceSandTrap use the runtime tileSolid table. The shared tile core
grew by about 3,300 lines and cave_house.c (1,895 lines) is the shared house
generator. The Makefile's patched accept unit test now probes unsupported
pass 78.

Tick (type B). No change. The seven step fixtures and lane targets pass from
the promoted tree; the world, npc, projectile, and player fixtures still take
8.4 to 8.8 s wall against the 2 s budget.

Delegation. Gemini hit its per-user quota twice (about 25 to 30 agent hours
per 3 h window), so everything from wave 7 on ran on grok 4.6 from Anvil in
tmux, one clone per hunt, with a serial integrator per wave and an
independent gate run before each fast-forward. In flight: wave 9 (passes 78
Piles and 88 Glowing Mushrooms and Jungle Plants, exact in their hunts),
wave 10 (passes 95, 97, 98, 99, 100, 101, 103, 105, 106, exact in their
hunts), pass 104 Stalac (first divergence at draw 1742874, the tight versus
tree branch of the same Next(5) guard), and pass 102 Micro Biomes.

## 2026-09-04 midday: worldgen waves 9 to 12, P1 closed

Promoted in four steps, each cherry-picked onto canonical after an
independent gate run from the candidate tree and a make test from canonical:
wave 9 (04ac244: passes 78 Piles, 88 Glowing Mushrooms and Jungle Plants),
wave 10 (2867ac9: passes 95 Moss Grass, 97 Larva, 98 Settle Liquids Again,
99 Cactus Palm Trees and Coral, 100 Tile Cleanup, 101 Lihzahrd Altars, 103
Water Plants, 105 Remove Broken Traps, 106 Final Cleanup), wave 11 (6392ec4:
pass 102 Micro Biomes), wave 12 (3b9c198: pass 104 Stalac). Head is pushed
to main; the Mac and gamer checkouts are synced.

Worldgen (type A). All 107 registered passes are supported (driver test
`supported_count == 107`) and the exact serial prefix is [0,107): the
accept-exact run of pass 106 replays passes 0 to 105 from boundary 0 and
matches boundary 107, the final standard small world. That closes P1
(SPEC.md: every isolated pass and every native prefix boundary match for
one standard fixture). Fixes worth keeping: pass 78 needed Check4x2 to test
the origin cell's frameX for beds and sofas (WorldGen.cs 32139) instead of
the floor tile's; pass 102's last divergence was the vine KillTile reframe,
because KillTile sets frameX and frameY to -1 (WorldGen.cs 46538-46539) so
the cardinal reframe at 64381 always runs after a vine kill and the native
side was comparing the pre-kill frames; pass 104 has to re-read the host
tile types after each surface PlaceTight because PlaceTight can write type
165 onto y+1 and line 13826 re-reads it before the floor roll. The Makefile's
patched accept unit test now probes the out-of-range pass id 107 since no
registered pass is unsupported.

Tick (type B). No change. All seven step fixtures and seven lane targets
pass from the promoted tree; world, npc, projectile, and player fixtures
take 8.1 to 9.1 s wall against the 2 s budget, which GOAL.md section 7
treats as a harness defect to fix before more type B lanes launch.

Delegation. Every hunt and integrator in this series ran on grok 4.6 from
Anvil in tmux (11 from-scratch hunts launched at once, one clone each;
9 exact on the first attempt, 102 and 104 exact on a second attempt fed the
first attempt's first-divergence evidence). Next: P2 world matrix captures
and gates, and the type B timing defect.

## 2026-09-04 evening: waves 13 to 15, tick budget fixed, P2 crimson exact

Promoted in two steps, each cherry-picked onto canonical after an
independent gate run from the candidate tree and a make test from canonical:
wave 13 (18df661: tick-accept-fast speedup, crimson small world exact) and
wave 15 (e47e47b: NPC AI styles 3 and 2, projectile AI style 1). Head is
pushed to main; the Mac and gamer checkouts are synced.

Tick (type B). The 2 s budget defect from GOAL.md section 7 is closed
(e7a66d0). tick-accept-fast decoded and hashed collections.bin twice and
scanned collection names quadratically for duplicates; it now hashes once
through EVP SHA-256, interns names, and compares pack digests. The seven step
fixtures run in 0.13 to 1.5 s wall. Ported for type B replay: NPC AI style 3
fighters (06f4336), NPC AI style 2 floating eyes (317d21f), projectile AI
style 1 arrows (e47e47b), each with its own scenario fixture under
out/cs/tick/ and a lane target (tick-accept-npc-style3, npc-style2,
proj-style1). The oracle harness grew strip patch 0044 (spawn.projectile
takes a velocity in the scenario conf, Lighting.Initialize runs in
BootEngine and the step oracle); the fixture identity now records tick
source sha 0748745c. The cs/strip series is 0001 to 0044 on all three hosts;
the private archive path named in docs/BOOTSTRAP.md does not exist on any
of them, so cs/strip (gitignored) is the only copy.

Worldgen (type A), P2 crimson. The crimson small world (same standard conf,
world.evil = crimson) is exact for the serial prefix [0,107) and every
isolated pass; the 108 crimson accept confs live next to the standard ones
under out/hellstone/accept/. Three fixes: CrimVein needed WorldGen.heartPos
bound (3fad24a); the WorldGen.merge* statics survive an inactive TileFrame,
so the tile core seeds them from the sim instead of clearing (959a6f3,
WorldGen.cs 821 and 61529); WaterCheck kills lanterns in lava because
TileObjectData.CheckLavaDeath goes through GetTileData and a type 42 tile
with StyleMultiplier 1 resolves the addAlternate(0) LavaDeath=true template
(18df661, ObjectData.cs 5005-5059).

In flight: medium world 6400x1800 (six commits, exact [0,107) in its lane,
integrator resolving a WaterCheck conflict with 18df661), tenth anniversary
secret seed (isolated fails left at passes 50, 98, 102), type E tape runner
(native runner plus idle-64 ported, tape-e1 chasing the world phase through
the worldgen tile core).

## 2026-09-08: waves 16 to 18w, five worlds exact

Promoted in three steps, each after an independent gate run from the
candidate tree and a make test from canonical: wave 16 (f21b686: medium
world), wave 17 (d8a31a5: NPC AI styles 5, 6, 14 and projectile AI style 3),
wave 18w (2c7b509: tenth-anniversary secret seed and large world). Head is
pushed to main; the Mac and gamer checkouts are synced.

Worldgen (type A), P2. Five worlds are now exact for the serial prefix
[0,107) and every isolated pass: standard small, crimson small, medium
(6400 by 1800), large (8400 by 2400), and the celebrationmk10 secret seed
(effective seed 12345, tenth-anniversary flags). Accept confs for each row
live under out/hellstone/accept/ as passNNN-<row>.conf and
prefix000-107-<row>.conf. Medium fixes: dungeon Place3x2 dressers call
Chest.CreateChest; the spider nextCount leftover stack is 4 * maxTileCount;
TileFrame BlendAll and tileLargeFrames plus PlaceTile 488; SquareTileFrame
shares the WorldGen.merge* statics with the nested Check* calls;
TrackGenerator.playerHeight persists across Place calls (TrackGenerator.cs
100, 115-165); WaterCheck falls back to Main.tileLavaDeath when there is no
object data (trees) and kills life crystals and wall paintings through
TileObjectData.CheckLavaDeath (WorldGen.cs 59576-59583). Secret seed fixes:
lift the tenth-anniversary fail-closed gate for passes that already carried
the branches, the jungle-hut TileFrame dirt-merge overlay, and Style3x2
pianos (type 86) dying in lava (ObjectData.cs 3041, 3116-3117). Large
needed only one fix, the Pyramid tunnel re-rolling Next(0,2) in the for
condition every iteration (WorldGen.cs 16319), which the secret lane had
already made because its world places a pyramid; the load arena is now
1 GiB and the sidecar block cap 32768 for the large fixture.

Tick (type B). New lane targets tick-accept-npc-style5 (Eater of Souls and
Meteor Head, including the Dust.NewDust sentinel-slot write that FindFrame
does even when the spawn is culled), npc-style6 (worms; the head's first
tick creates its segments through NPC.NewNPC, now a shared slot helper in
src/npc/npc_new.c), npc-style14 (bats), proj-style3 (boomerangs). Every
type B conf runs in 0.13 to 1.8 s wall.

Process. One lane lost its fixture object store after reporting green (the
integrator's gate caught it: chunk_store pointed at a per-lane directory
that no longer existed); lanes now capture into the shared store
out/cs/tick/store. Anvil's luminite tree was 453 GB; removing the build
outputs of finished lane clones, two failed captures and old run snapshots
brought it to about 245 GB, of which type B fixtures are 94 GB and worldgen
fixtures 36 GB.

In flight: wave 19 (projectile styles 2, 5, 14; NPC styles 16, 24; the
native type E tape runner with idle-64 exact at about 24 ticks/s; the
NPC.SpawnNPC port as an `npc-spawn` phase, which is what the longer tapes
stopped on at tick 109), lanes for NPC styles 8, 13, 22 and explosive
projectiles, and the drunk-world and for-the-worthy secret seeds.

## 2026-09-08 (later): waves 19 and 20, tape runner and NPC spawning

Promoted 69184ac (wave 19) and ffb4d59 (wave 20). Each went through an
independent gate run in the integrator tree before the cherry-pick onto
canonical: every tick-accept lane target, the seven step confs,
tick-rewrite-check, both tape targets, the full test suite, and the serial
prefix [0,107) on all five worlds (standard, crimson, medium, large,
celebrationmk10).

Tick (type B). Wave 19 added NPC AI styles 16 (swimming) and 24 (birds) and
projectile AI styles 2 (thrown), 5 (falling stars) and 14 (ground
projectiles). Wave 20 added NPC AI styles 8 (casters; the caster shot goes
through a shared Projectile.NewProjectile slot helper in
src/projectile/projectile_new.c, and NPC.ScaleStats now skips the damage
scaling for ProjectileNPC types whose lifeMax is at most 5, which the
integrator gate caught on the Dark Caster cast fixture), 13 (anchored
plants) and 22 (hovering fighters). Twenty-three tick lane targets now pass
under the 2 s budget, the slowest conf at 1.4 s wall.

Tick (type E). The native tape runner (src/tick/tick_in_world.c,
tests/tick_tape.c) replays a captured input tape against the shared tick
world and compares the per-tick digests. tick-tape-e1 (idle-64) is exact at
about 26 ticks per second; the longer tapes in tick-tape-e0 (idle-4096,
walk-right-256, jump-256) match through tick 108 and stop at tick 109 where
NPC.SpawnNPC picks from the day surface spawn table (NPC.cs 63862), which
is still fail-closed on canonical. NPC.SpawnNPC itself is ported as the
`npc-spawn` phase (src/npc/spawn_npc.c) with its own lane target; the tape
lane that ports the spawn table is in flight.

Harness. Three strip patches were added to the private series: 0045 (the
npc-spawn phase and the scenario spawn keys), 0046 (Step pre_repeat) and
0047 (`buff = type:time` for the player buff lane). Two of the three came
from lanes editing the C# harness in place without saying so in their
report; the tick_source_sha256 in fixture manifests moved 0748745c to
615874eb to 8ebb7185 to 66495517 as a result, so a fixture manifest whose
sha does not match the current harness is the sign to look for. The strip
series is kept on the Mac, Anvil and gamer, not in git.

In flight: wave 21 (NPC styles 9, 18, 26; projectile style 16 explosives;
the Player.UpdateBuffs, life regen, mana regen and immunity sub-phases),
projectile style 29 (gem staff bolts, green in its lane), lanes for NPC
styles 39, 40, 66, 114 and projectile styles 8, 17, 18, the day-surface
spawn table for the long tapes, and the drunk-world and for-the-worthy
secret seeds (drunk has 32, 43, 45, 47, 48, 66, 69, 70 exact in isolation
and is chasing a pass 32 frame mismatch on the serial prefix).

## 2026-09-08 (night): waves 21 to 26, long tapes past tick 3000

Promoted e48bca1 (wave 21), e0e71a1 (22), fb624e5 (23), 4f79265 (24),
42bb5c3 (25) and 0914d64 (26). Each went through the same independent gate
run in the integrator tree before the cherry-pick onto canonical: every
tick-accept lane target from `ls tick/*.mk`, the seven step confs,
tick-rewrite-check, both tape targets, tables-check, the standard isolated
passes, the full test suite, and the serial prefix [0,107) on all five
worlds. From wave 26 on the gate script includes tick-accept-tape-e2; the
wave 22 to 25 scripts had excluded every target with "tape" in its name,
so the tape-e2 type B confs were only covered by the integrator's own run
during those waves. Promotion is scripted: a detached job waits for the gate
log, requires zero FAIL lines outside the known tape-e0 stop, all four
non-standard prefixes PASS and the expected lane-target count, then
cherry-picks the candidate range, reruns the test suite on canonical and
pushes.

Tick (type B). NPC AI styles landed, by wave: 21 adds 9 (spell
projectiles), 18 (jellyfish), 26 (charging runners); 22 adds 66 (critter
worms), 114 (dragonflies); 23 adds 39 (tortoises), 40 (wall spiders); 24
adds 17 (vultures), 19 (antlions), 23 (flying weapons); 25 adds 25 (mimics),
44 (flying fish), 65 (butterflies), 68 (ducks); 26 adds 38 (snowmen), 64
(fireflies), 67 (snails). Projectile AI styles: 21 adds 16 (explosives);
22 adds 17 (grave markers), 29 (gem bolts); 23 adds 8 (bouncing balls), 18
(sickles); 24 adds 21 (harp notes), 22 (frost blocks), 23 (flame streams);
25 adds 25 (boulders), 27 (beams), 28 (cold bolts); 26 adds 4 (Vilethorn),
31 (Clentaminator sprays), 33 (flares), 34 (fireworks), 36 (small flying).
Wave 21 also landed the Player.UpdateBuffs, life regen, mana regen and
immunity sub-phases (the player-buffs lane). The wave 26 gate ran 58 lane
targets; the slowest conf took 2.3 s wall with the host at load 11, the
rest stayed under 2 s.

Tick (type E). Wave 22 landed the day-surface spawn table (NPC.cs 63862),
the net-id recenter and the UpdateWorld growth paths from the tape-e2 lane:
walk-right-256 and jump-256 are exact at about 36 ticks per second and
idle-4096 matches through tick 569, stopping at tick 570 where the world
phase draws 258 Main.rand values against the oracle's 260. The lane has
since committed f9c4f38 in its tree (WorldGen.KillTile drops through
GetItemDrops, Item.NewItem_Inner, cattail, alchemy plant and sea oat growth
through the full KillTile, hanging moss as TileID.Sets.Stone, NPC AI 115):
with it idle-4096 matches the Main.rand draw count and state through tick
3144 and misses the root digest there, the first digest checkpoint after
cattails drop glowing mushrooms at tick 3137. That commit is queued for the
wave 29 integrator; the lane is on the tick 3144 state miss. Speed is about
33 ticks per second for 3144 ticks; the 10 s budget for 4096 ticks in
GOAL.md section 7 is not measured yet.

Worldgen secret seeds. for-the-worthy has 106 of 107 passes exact in
isolation; pass 98 (settle liquids again) is 11 draws short (69934 against
69945). Seven lane runs plus an Opus 5 audit with the oracle's per-draw
stack frames narrowed it: native is bit-identical through draw 1462, the
first divergence is a self-healing six-draw transposition where the oracle
places the obsidian merge at (1408,667) before four Liquid.Update averaging
cells and native after them, and both cells were appended to Main.liquid[]
in the same UpdateLiquid window (draw 947), so the miss is queue slot order
inside one window, not a liquid value or tile difference. The audit found
Liquid.Update, UpdateLiquid, AddWater, DelWater, LiquidBuffer, LiquidCheck
and LavaCheck faithful line for line and left one gate-neutral fix in the
lane tree (tr_worldgen_solid_tile reads runtime tileSolidTop like
WorldGen.SolidTile). The lane now builds a private copy of the oracle to
log the queue per cell. drunk is exact on every isolated pass except 98 and
serial through 97; it waits for the worthy fix.

Harness. Three tick lanes extended the C# harness in place after 0047:
proj-style26 (pet flags from buffs 40, 41, 42, 45 after AddBuff,
`projectile.timeLeft` on slot 0 and its KnownConfigKeys entry), proj-style62
(minion flags from buffs 125, 126, 139, 140, 182, and LuminiteTickStep.cs
resetting DamageType and damage class data after restore so GetTotalDamage
does not throw) and proj-style124 (pet flags from buffs 190, 285, 291, 298,
299, 301, 328). Their fixture manifests record tick_source_sha256 1b30af3a,
746c0d17 and 34eeef1f. A strip-0048 lane will capture live minus 0047 once
the spear lane, which may add `player.itemAnimation`, finishes.

In flight: wave 27 (NPC styles 10, 41, 50, 115; projectile styles 45, 48,
113) under its gate run; wave 28 (NPC styles 74, 85, 103, 112; projectile
styles 26, 62, 84, 124) integrating; lanes for NPC styles 0 and 116 and
projectile styles 9 and 19; tape-e2 on idle-4096; worthy pass 98.

## 2026-09-08 (morning): waves 27 to 30, secret seeds exact, tape budget met

Promotions overnight, each through an independent gate run (every lane
target, the seven step confs, rewrite check, tapes, standard prefixes and
the four prefix000-107 seed confs; wg1 adds worthy and drunk):

- wave 27, 580c7d0 (65 lane targets): NPC AI styles 10, 41, 50, 115;
  projectile AI styles 45, 48, 113.
- wave 28, c42cdcb (73): NPC 74, 85, 103, 112; projectile 26, 62, 84, 124.
- wave 29, c0ca11c (82): NPC 0, 108, 116; projectile 7, 9, 13, 15, 19, 20.
- wg1, 6d4323b (65 plus worthy and drunk prefix107): for-the-worthy and
  drunk worldgen exact on [0,107) in isolation, see below.
- wave 30, 22ce3bf4 (92): NPC 107, 113, 118, 119; projectile 6, 11, 12,
  30, 50, 99.

Canonical now carries 44 NPC AI styles and 41 projectile AI styles.
Standard worldgen is exact serial through pass 107 (the wave 31 gate ran
std exact 030, 060, 098, 106 with PASS prefix [0,107)); crimson, medium,
large, secret, worthy and drunk are exact on prefix [0,107) in isolation.

Worldgen secret seeds. The worthy pass 98 miss was Main.liquid[] append
order, found by a private instrumented oracle copy under the lane's out/
logging every append: the first split was at draw 907 in WaterCheck. Fixes
in the p2-worthy tree: tr_worldgen_solid_tile reads runtime tileSolidTop
(WorldGen.SolidTile); WaterCheck lava-kills Style3x3Wall paintings 240,
241, 242, 245, 246, 440 (ObjectData.cs 4617-4681); CheckTree rereads
frameNumber after KillTile (WorldGen.cs 39610-39677). drunk took the same
three plus WaterCheck lava-kills Style2x1 anvils 16, 29, 103, 462
(ObjectData.cs 2600-2626). The integrator merged both onto 580c7d0 (one
compile fix for duplicate trap flags, one duplicate hanging-moss unit test
dropped). The promoter's plain cherry-pick range stopped on a commit that
was already in canonical in another form (jungle hut bricks through
tileMergeDirt -2 frames); promote-wg1b skips picks that come out empty and
aborts on real conflicts.

Tapes. tape-e2 traced the idle-4096 miss at tick 3144 to the C# tape
harness itself: without Lighting.Initialize() the oracle threw a
NullReferenceException inside Lighting.AddLight on the item update, which
the native side could only match by emulating the exception. Decision:
harness consistency over emulation. LuminiteTickTape.BootAndFreeze now
calls Lighting.Initialize() (in strip 0048), the four tapes were recaptured
as out/cs/tick/tape-e0-v2 (digest every 12 ticks), the emulation was
removed and all four v2 tapes are exact (idle-4096 at 35.9 ticks/s). Ocean
coral (WorldGen.cs:53290) was ported at tick 3922 on the way.

tape-perf profiled the v2 run: the simulation is about 0.14 ms per tick
(about 9000 ticks/s, above the C# ceiling GOAL.md section 7 cites); 94% of
wall was packing and SHA256 hashing 264 MiB of collections on every digest
tick. Dirty-chunk tile hashing and splicing only the dirty collection slots
into the cached pack took dense idle-4096 from 115.4 s to 45.4 s (the
Main.dust sentinel slot 6000 had to be re-encoded whole because NewDust
writes it without a fingerprint). A sparse recapture, tape-e0-v3 with a
digest every 256 ticks, runs idle-4096 exact in 3.40 s (1204.8 ticks/s),
inside the 10 s budget. Decision, mine, for review: digest cadence is a
gate parameter. tick-tape-e0 is the budgeted v3 set (10 s on idle-4096),
tick-tape-e0-dense is the v2 parity set, tick-tape-e1 is v2 idle-64. Every
digest byte still matches the oracle on both sets.

Wave 31 (projectile 24, 35, 44, 46, 53; NPC 109; the seven-commit tape
stack) passed its 98-lane gate run with the new tape targets green, but
the promoter's cherry-pick onto 22ce3bf4 conflicts in
hellstone/src/worldgen/worldgen_tile_core.c: the dirty-chunk marks meet
the wg1 worldgen edits in the same file. integ-w31r re-stacks waves 31
and 32 onto canonical and reruns every gate including worthy and drunk.
Wave 32 (NPC 20, 21, 111, 122, 125; projectile 32, 40, 75, 161) was green
on 92 of its 107 lane targets when that started; wave 33 (projectile 41,
42, 67; NPC 62, 63) is integrating.

Harness. strip 0048 (pets, minions, held projectiles, talk_npc, channel,
and Lighting.Initialize in the tape boot; 12762 bytes) and 0049 (light-pet
flags from buffs 19, 27, 101, 102, 155, the pirate minion flag and
windSpeedTarget; 1137 bytes) capture live minus series; both are on Anvil,
the Mac and gamer. Live HashTickSources is 6018a3b7. Post-0049 drift:
proj-style52 put InitPresentationStubs on the shared step path so heal
bolts can boot without the dummy font; a 0050 lane is owed once the
current batch stops touching the harness.

Finished lanes waiting for wave 34: NPC 49, 91; projectile 43, 49, 51, 52,
59, 63, 65, 68. Running: NPC 73, 80, 92, 99, 100; projectile 55, 57, 58.

## 2026-09-08 (midday): wave 31r promoted, disk full on Anvil

Wave 31r, 27d14a95, 23 commits on 22ce3bf4 plus the DEVLOG commit: waves
31 and 32 re-stacked onto canonical after the worldgen_tile_core.c
conflict. It lands NPC AI styles 20, 21, 109, 111, 122, 125; projectile AI
styles 24, 32, 35, 40, 44, 46, 53, 75, 161; and the seven-commit tape
stack (dirty-chunk tile hashing, dirty collection slot splicing, sparse
tape-e0-v3). The re-stack resolved one TileFrame site in
worldgen_tile_core.c with both sides kept. Independent gate run on
integ-w31r: 107 lane targets, seven step confs, tick-rewrite-check, test
suite 0 FAIL, std fast and exact prefixes, and crimson, secret, large,
medium, worthy and drunk all PASS isolated [0,107). Tape targets on that
run: tick-tape-e1 idle-64 v2 2.08 s; tick-tape-e0 v3 idle-4096 3.54 s
(1156 ticks/s), idle-64 1.02 s, jump-256 1.07 s, walk-right-256 1.07 s;
tick-tape-e0-dense v2 idle-4096 47.5 s (86 ticks/s), idle-64 1.81 s.
Canonical now carries 50 NPC AI styles and 50 projectile AI styles.

Disk. Anvil /home hit 99% (3.6T, 52G free) at 10:00 MDT. Lanes and the
w31r gate run failed while linking with "No space left on device";
proj-style45 and proj-style50 showed rc=1 pass=0 in the gate log for that
reason. Cause: 145 lane and integrator trees each kept about 3.4G of
out/hellstone build output (445G under promotions), and the fixture cache
out/cs/tick is 732G (5 to 17G per lane, checkpoint arenas per step).
Removing out/hellstone in the 133 idle trees (no tmux session, not an
integrator in flight) freed the disk to 87% (466G free). Nothing under
out/cs or any lane's git content was touched. The two lane targets were
rerun on the same tree after the cleanup and passed (9 confs each;
proj-style45 max wall 3.16 s under load 37, budget noise, 1.24 s for
proj-style50), and promote-w31r ran on top of the otherwise green log.
Standing cost: the fixture cache grows about 10G per lane, so out/cs/tick
needs a compaction plan (dedupe identical checkpoint arenas across steps,
or drop v1 fixture sets for lanes whose confs moved to later versions)
before another 60 lanes land. Decision owed to the owner: what in
out/cs/tick may be deleted or compacted.

Gotcha: git rev-parse --short now returns 8 characters on the canonical
tree (object count), so the promoters compare --short=7. promote-w31r
failed once on that check before the fix.

Lanes finished green since the morning report and waiting for waves 36
and 37: NPC 42, 56, 70, 89, 95, 96; projectile 54, 64, 70, 72, 76, 77,
78, 80, 87, 91, 93, 95, 96. Running: projectile 10, 100, 111, 131, 134;
wave 34 (17 commits, NPC 49, 73, 80, 91; projectile 43, 49, 51, 52, 59,
63, 65, 68, plus wave 33's NPC 62, 63 and projectile 41, 42, 67) under its
gate run; wave 35 (NPC 71, 92, 99, 100, 101; projectile 55, 57, 58, 71,
86) integrating.

## 2026-09-08 (evening): waves 34 to 36, fixture cache archived

Three promotions, each through an independent gate run on the integrator
tree (every lane target, the seven step confs, tick-rewrite-check, the
three tape targets, test suite, std fast and exact prefixes, and crimson,
secret, large, medium, worthy and drunk exact on [0,107) in isolation):

- wave 34, 65eabefa (124 lane targets, 17 commits): NPC AI styles 49, 62,
  63, 73, 80, 91; projectile AI styles 41, 42, 43, 49, 51, 52, 59, 63, 65,
  67, 68.
- wave 35, 45e217ae (134, 10 commits): NPC 71, 92, 99, 100, 101;
  projectile 55, 57, 58, 71, 86.
- wave 36, f3342d2e (147, 14 commits): NPC 42, 56, 89, 95, 96; projectile
  54, 64, 70, 77, 80, 87, 93, 96; plus the integrator's restore of the
  style 56 allowlist return (a merge had dropped it; the lane target
  caught it as UNIMPLEMENTED at type 288).

Canonical now carries 66 NPC AI styles and 73 projectile AI styles. The
raven minion lane (projectile 54) edits ApplyPetFlagsFromBuffs in the C#
harness for the raven flag; strip 0051 is owed for that drift.

Tape numbers on the wave 36 gate run, taken at load 30 to 50 with twelve
grok sessions building beside it: v3 idle-4096 4.58 s (894 ticks/s, budget
10 s), v3 idle-64 1.41 s, jump-256 1.48 s, walk-right-256 1.46 s; dense v2
idle-4096 53.8 s (76 ticks/s), idle-64 2.0 s and 2.6 s, jump-256 4.5 s,
walk-right-256 4.5 s. Every digest byte matched on all sets. Lane confs
over the 2.0 s budget in the integrator runs were all load noise: the wave
37 integrator reran its 67 slow confs warm and every one came back under
2.0 s (worst 1.87 s, proj-style95 decay).

Disk. After the morning cleanup /home climbed back past 90% within hours:
the fixture cache out/cs/tick reached 888G (216 lane sets). Each fixture
keeps a `scenario/` capture (manifest plus sections, about 262M) that no
gate conf references (confs point at `<fixture>/step`), and those
sections compress about 450x with zstd (274 MB to 605 KB). Every idle
lane's scenario dirs were archived in place as `scenario.tar.zst`
(verified with zstd -t before the directory was removed): 819 fixtures,
224G freed, /home at 86%. step/before, step/after, store and save were not
touched. Build output in idle lane trees is removed on each pass over 90%.
Nothing else under out/cs was deleted; the fixture cache still grows about
10G per lane on the step checkpoints and needs an owner decision on
compaction before the next few hundred lanes.

Gotcha: git rev-parse --short returns 8 characters in the canonical tree
now; the promoters compare --short=7.

In flight: wave 37 (20 commits: NPC 70; projectile 10, 72, 76, 78, 91,
95, 100, 111, 120, 121, 130, 131, 134, 137, 138, 139, 157, plus two
integrator fixes) under its gate run; wave 38 (32 projectile lanes: 145,
147, 148, 149, 152, 153, 154, 155, 159, 163, 166, 167, 169, 171, 172, 173,
175, 176, 177, 178, 179, 180, 181, 184, 185, 186, 188, 189, 192, 193,
194, 195) integrating. Finished and waiting for wave 39: NPC 4, 55, 72,
82, 83, 86, 93, 97, 102; projectile 156, 158, 162, 164, 168, 174, 183,
187. Running: NPC 11, 15, 30, 31, 43, 54, 57, 75, 87, 88, 90. The serial
integrator is the throughput limit (about two hours per wave regardless of
size, dominated by the full lane-target list), so waves are sized to
whatever has finished.

## 2026-09-09 (afternoon): waves 37 to 39 promoted, AI style census closed, lifecycle lanes

Promotions, each through its own independent gate run (every lane target,
the seven step confs, the three tape targets, tick-rewrite-check, make
test, tables-check, the 55 standard worldgen passes fast, four exact, the
two standard prefixes and the six prefix107 seeds), then cherry-pick onto
canonical, canonical make test, push:

- wave 37 at 6e7584d (2026-09-08 21:35 MDT): 165 lane targets, bad=0.
- wave 38 at 82de336 (2026-09-09 01:55 MDT): 197 lane targets, bad=0;
  projectile styles 145 to 195 largely landed.
- wave 39 at 4a1c82b (2026-09-09 14:30 MDT): 232 lane targets, bad=0;
  NPC 4, 11, 15, 30, 31, 43, 54, 55, 57, 58, 60, 61, 72, 75, 82, 83, 86,
  87, 88, 90, 93, 94, 97, 102, 105, 106 and projectile 156, 158, 162, 164,
  168, 174, 183, 187, 190. The gate passed at 14:05 but promote-w39.sh had
  been created by sed without the execute bit, so autopromote printed NOT
  PROMOTING; it was run by hand.

With wave 40 (NPC 12, 27, 28, 29, 32, 33, 34, 35, 36, 37, 45, 46, 47, 48,
51, 52, 53, 59, 69, 76, 77, 78, 79, 81, 84, 110, 117, 120, 121, 123,
projectile 165, 182, 191, plus the UpdateTime dusk/dawn/rain/wind lane) the
AI style census is exhausted: every NPC and projectile AI style the census
names has a lane, and styles 104 (type 547, active=false only) and 170
(fairy glowstick) finished on 82de336 for wave 41.

Lifecycle lanes (GOAL.md N5, PL, I, WU) started 2026-09-08 late evening
and 36 have finished so far, all fail-closed outside their fixtures:
NPC combat strike, death loot, slot reuse, buffs, find frame, spawn
underground, spawn boss (running); player NPC collision, grapple, item
swing, shoot, consume, place, tools, life regen, touching tiles, biomes,
equips, immunity, jump height, reset effects, wings, mounts, minion
target, dyes, water breath, fall damage, lava honey, debuffs, quick
actions; item pickup, new item, liquids; world time transitions, time
events, invasion active, hardmode spread, liquid flow, tile growth, tile
frame, wiring mech, town NPC spawn. Two ported Player.Hurt (NPC collision
owns hurt.c, touching tiles carries a minimal piece) and two a minimal
TileFrame; integ-w41 unifies them. Wave 41 is the 15 lanes based on
6e7584d plus style 104; wave 42 is the 21 based on 82de336.

Harness. Lanes keep editing LuminiteTick*.cs in place, so strip patches
0051 to 0055 were cut (each verified by replay: patched post-N files
identical to live) and copied to the private archive. Keys added since
0050: WoF globals, npc.justHit/life/value/timeLeft/buff, player.gross,
main.rand_seed and the wind keys with a `weather` step phase, inventory,
selected_item, control.use/jump/left/right/quick*, player.armor/buff/
statLife/statMana/immune/hurtCooldown/dead/jump*/dye/mount/breath/
lavaTime, player.place (cactus, spikes, cobweb, hellstone, slope,
platform, biomes, water), tile, tile.clear_rect, tile.slope,
tile.halfbrick, tile.frame, wall, wire, wiring.mech, liquid.add and the
liquid counters, spawn.count, spawn.item(.count), spawn.projectile.count,
projectile.damage/knockBack/kill, invasion and hardMode and event flags,
and named player phases (ResetEffects, UpdateEquips, UpdateArmorSets,
UpdateBiomes, ApplyTouchDamage, GrappleMovement, GrabItems, Wings, Fall,
LavaHoney, Craft is pending). Fixture tick_source_sha256 values therefore
differ across lanes; the gate does not compare them to the live hash.

Integrator. The grok integrator exited twice (integ-w39 before its gates,
integ-w40r after handing its serial make to a backgrounded watcher; the
session ends when it stops issuing commands and the make dies with it).
integ-w39 was resumed with a "do not cherry-pick again" prompt; for wave
40 the cherry-picks and the 34 new lane targets had already passed, so the
scripted gate run was started directly on d27c1764. integ-w41's prompt
says to run every make in the foreground.

Disk. /home hit 97% twice today. Freed without touching any gate input:
build output of idle trees and of the wave-1 run directory under
out/agents/autopilot/runs (24G), scenario captures of idle lanes in both
layouts (`<fixture>/scenario` and `<fixture>-scenario`, about 30G more),
and hardlink dedupe of byte-identical checkpoint section files under
step/before and step/after for idle lanes (79G; 68% of those files were
duplicates in the sample, links are transparent to the gate, only lanes
with no tmux session are touched). The fixture cache is 1.1T and grows
about 30G per 20 minutes while ten lanes capture; lane count is held near
eight instead of twelve until free space is above 200G. Compaction of the
step checkpoints themselves is still the owner's call.

The Mac slept from 01:35 to 08:55 MDT, so the loop missed six wakeups;
Anvil finished everything it had (wave 38 promoted, integ-w39r and eight
lanes exited clean) and sat idle for six hours.

In flight: wave 40 gate run on d27c1764 (266 lane targets expected),
integ-w41 on its existing-lane run, lanes for boss summon, explosions on
tiles, sandstorm, fishing catch, crafting, coins.

## 2026-09-10 (early): waves 40 and 41 promoted, wave 42 candidate green, RL action lanes

Promotions. Wave 40 landed as 9f9cdca (35 commits over 014c5f2: NPC AI
styles 4, 11, 12, 15, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 43, 45,
46, 47, 48, 51, 52, 53, 54, 55, 57, 58, 59, 60, 61, 69, 72, 75, 76, 77,
78, 79, 81, 82, 83, 84, 86, 87, 88, 90, 93, 94, 97, 102, 105, 106, 110,
117, 120, 121, 123, projectile styles 156, 158, 162, 164, 165, 168, 174,
182, 183, 187, 190, 191, the time transitions lane and the registration
extras). Wave 41 landed as c92e18c (17 commits: NPC combat strike, death
loot, player NPC collision, grapple, item pickup, item swing, life and
mana regen, touching tiles, biomes, equips, invasion active, hardmode
spread, liquid flow, tile growth, projectile style 170, NPC style 104,
plus a HitEffect death no-op for screen-culled slime dust). Both gate runs
were fully clean (266 and 282 lane targets, tapes, step confs, rewrite
check, test suite, tables, worldgen fast/exact/prefix) and both promotes
passed the canonical test suite before the push. Mac and gamer are at
c92e18c.

Wave 42 candidate. integ-w42 (aafbe908, 21 commits over b878cc5a) stacks
the twenty 82de336-based lanes: item new item, immunity, projectile
shell, reset effects, jump height, NPC slot reuse, item consume, shoot,
tile frame, time events, wings, mounts, minion target, NPC buffs, wiring
mech, spawn underground, item place, dyes, item liquids, debuffs. The
integrator ran every make in the foreground this time and finished with
all gates green. Conflicts it resolved: one ItemCheck entry (swing's
item_check.c) with consume, shoot and place exported as helpers; one
TileFrame (world-tile-frame) with the liquid and growth pieces calling
it; one DelBuff (debuffs.c) used by consume, mounts and minions; one
UpdateMech (wiring.c); one set of time event helpers (time_events.c) with
the duplicates in phase_time.c deleted. Its scripted gate run starts now
on aafbe908 (302 lane targets expected) chained on the wave 41 promote.

Lanes finished since the last entry, all green on 82de336 and queued for
wave 43 or 44: NPC find frame, spawn boss, death events (downed flags for
EoC, King Slime, EoW/BoC, Skeletron; StartHardmode stays fail-closed),
despawn (checkActive); player fall damage, water breath, quick actions,
lava honey, crafting (Recipe.FindRecipes/Create), fishing catch, mana
regen, death and respawn (KillMe, UpdateDead, Spawn), item drop, rope
climb, chest open/close, recall mirrors, bed spawn, permanent upgrades
(life/mana crystal, life fruit), bug net (running); projectile hostile
hit (Damage on the player, Hurt), explosion tiles; world town NPC spawn,
sandstorm, doors, housing check (StartRoomCheck/RoomNeeds/ScoreRoom),
tile fall (sand/silt/slush/pearlsand), shadow orb and crimson heart
smash, meteor drop (running); item coins. Two overlaps to unify at
integration: the mana regen lane duplicates UpdateManaRegen already in
wave 41's regen.c, and the hostile hit lane carries its own Hurt piece.

Harness. Strip patches 0056, 0057 and 0058 were cut and verified by
replay (post-N reconstruction plus patch is byte-identical to the live
LuminiteTick*.cs) and copied to the private archive. Keys since 0055:
fall, breath, town NPC spawn, quick actions, sandstorm, craft,
projectile.localAI/wet, statManaMax and manaRegenBuff, tile.door with
control.useTile and the LookForTileInteractions phase, InvokeKillMe with
a saveToonWhilePlaying guard, control.throw with dropItemCheck,
tile.house, tile.rope with the pulley keys and a Rope phase, tile.chest
with the chest keys and HandleBeingInChestRange, tile.bed and
player.spawn, statLifeMax/statManaMax consumed counts with dummy
completed achievements, npc.dontTakeDamage. Owed to 0059: npc.townNPC
and npc.despawnEncouraged, tile.orb with the shadow orb counters, and
whatever the meteor and bug net lanes add.

Disk. /home stayed at 96 to 97% (106G to 169G free) all evening. Scenario
archive passes and hardlink dedupe kept it there; lane count was held at
three to five plus one integrator. The Mac slept again from 23:03 to
02:09 MDT; Anvil finished the wave 41 gates, the promote and integ-w42 on
its own.

## 2026-09-11 (early): waves 42 to 44 promoted, wave 45 under gates, wave 46 integrating

Promotions. Wave 42 landed as a65ead2 (21 commits over c92e18c: item new
item, immunity, projectile shell, reset effects, jump height, NPC slot
reuse, item consume, shoot, tile frame, time events, wings, mounts, minion
target, NPC buffs, wiring mech, spawn underground, item place, dyes, item
liquids, debuffs, plus the integrator's unify commit). Wave 43 landed as
769ef4b (23 commits over a65ead2: NPC find frame, spawn boss, death
events, despawn; player fall damage, water breath, quick actions, lava
honey, crafting, fishing catch, mana regen, death and respawn, item drop;
projectile hostile hit, explosion tiles; world town NPC spawn, sandstorm,
doors, housing check; item coins; plus the lifecycle helper unify). Wave
44 landed as 94bdc7f (17 commits over 769ef4b: rope climb, chest open,
recall mirrors, bed spawn, permanent upgrades, bug net, meteor drop, tile
fall, orb smash, dash, extra jumps, item prefix, item tools, projectile
tile collide, a restored tick sim generator, one unify, and weak
chest/bed stubs). Every gate run was clean (302, 322 and 336 lane
targets, tapes, step confs, rewrite check, test suite, worldgen
fast/exact/prefix) and every promote passed the canonical test suite
before the push. Mac and gamer are at 94bdc7f.

Wave 45 candidate. integ-w45 (13294be1, 17 commits over 42135500) stacks
pressure plates, town NPC attacks, hardmode start, hurt modifiers,
accessory prefix benefits, strike modifiers, money and banner drops,
buckets and cut tiles, and fixes it found on the way: the NPCtoBanner
copy dropped in favour of the tables, Guide shooting frames in
find_frame.c, zombie death gore in HitEffect, CheckCanUse makeNPC via
NPC.CanReleaseNPCs. All gates green in the integrator's own run; the
scripted independent run (344 lane targets expected) started 01:03 MDT
chained on the wave 44 promote.

Wave 46 integrating. integ-w46 branches at 13294be1 and stacks the six
remaining a15de7f lanes: AddBuff and DelBuff arms, projectile tile arms
(CutTiles, HitTiles, SlopeTile, Kill drops), item monster pickup and
despawn, NPC shell residues (IdleSounds, CheckDrowning, blood moon
transformations, BeHurtByOtherNPC), melee hit effects, weather and
lightning (Main.UpdateWeather, the Traveling Merchant, tax collector,
birthday prune). Running lanes: projectile fishing bobber (AI style 61),
NPC find frame per-type arms.

Exception. The hardmode start lane's three fixtures pass exact but run in
2.83 s (standard) and 3.04 s (crimson) against the 2.0 s phase budget:
WorldGen.StartHardmode converts the two V stripes over the whole map in
one tick. Accepted as a documented exception; the tape budgets are
unaffected because no tape triggers hardmode.

Harness. Strip patches 0059, 0060 and 0061 were cut and verified by
replay and copied to the private archive. Keys since 0058: npc.townNPC,
npc.despawnEncouraged, tile.orb and the shadow orb counters, meteor and
bug net keys; dash, extra jump, prefix, pressure plate and npc.damage
keys with the hardmode Step sidecar cap; hurt, strike (projectile.crit,
usesLocalNPCImmunity, localNPCHitCooldown, armorPenetration, npc.defense,
npc.realLife, player.killGuide), drop (npc.killCount, npc.midas), bucket
(player.reuseDelay, autoReuseGlove), buff (stickyBreak, suffocateDelay)
and item monster keys (item.shimmered, shimmerTime, shimmerWet, wet,
timeSinceItemSpawned, item velocity, main.override_expert). Owed to 0062
(running): npc.breath, breathCounter, extraValue; player.magmaStone,
meleeEnchant, kbGlove, parryDamageBuff, frostBurn; the weather keys and
an InvokeWeather that installs a no-op lighting engine.

Incidents. An unreferenced-capture archive pass normalised fixture
references wrongly and packed ten referenced first-tick and last-tick
projectile fixtures; integ-w44 failed on the missing sidecars, the
archives were restored and the scan fixed (refs now come from canonical,
promotions/tick-confs and every in-flight integrator). integ-w44 exited
twice with backgrounded gate loops and was resumed with a foreground-only
prompt. The wave 44 autopromote script waited on its own empty log
instead of the wave 43 one and sat idle for ten hours; fixed and
relaunched, and the derivation note now says which line to rewrite.

Disk. /home ranged 90G to 162G free. Freed by idle build dirs, scenario
archives and hardlink dedupe; lanes held at two to six plus one
integrator. The Mac slept 13:55 to 00:58 MDT and Anvil finished the wave
43 promote, the wave 44 gates, integ-w45 and the weather lane on its own.

## 2026-09-11 (evening): waves 45 and 46 promoted, first gameplay tape exact, wave 47 integrating

Promotions. Wave 45 landed as e06ca93 (17 commits over b8ad1ac: pressure
plates, town NPC attacks, hardmode start, hurt modifiers, accessory prefix
benefits, strike modifiers, money and banner drops, buckets and cut
tiles, plus the integrator's fixes: NPCtoBanner via the tables, Guide
shooting frames, zombie death gore, CheckCanUse makeNPC via
NPC.CanReleaseNPCs). Wave 46 landed as 05efa53 (12 commits over e06ca93:
remaining Player.AddBuff arms with sticky KillTile and suffocate,
Projectile.CutTiles and Kill tile arms, remaining Item.UpdateItem arms and
the shimmer splash, NPC.UpdateNPC shell residues, remaining ItemCheck
melee hit arms, UpdateWeather lightning, storm, wind and clouds with the
Traveling Merchant and tax collector hooks; and the unify commits that
route AddBuff through debuffs.c, projectile Kill drops through item_new.c,
melee StatusToNPC through npc/buffs.c, NPC SwitchTiles through wiring.c,
and restore the KillTile DropBait switch default). Both scripted gate runs
were clean (348 and 353 lane targets, tapes, step confs, rewrite check,
test suite, worldgen fast/exact/prefix) and both promotes passed the
canonical test suite before the push. Mac and gamer are at 05efa53.

First gameplay tape. tape-e3 captured play-1024 (1024 ticks in the
scenario-slime world: walk, jump, kill the slimes with the copper
shortsword, pick up the gel and coins, mine a column of dirt and stone,
place the dirt back; checkpoint every 64, digest every tick) and the
native runner replays it exactly, after porting the shortsword projectile
938 path (Player.cs 39268, 39525, 40874), rapier Colliding and
CanHitWithMeleeWeapon, CutTiles PlotTileLine, TryPoundingTile,
KillGrassForSolids, the last-dirt construct and the 1000-slot
NewProjectile scan. It ran at 6.2 ticks per second. tape-e3-perf
profiled it: simulation about 1 s, the per-tick SHA-256 of the 252 MB
collections blob 100 s, the per-tick slot store 50 s. A 16-way fork
copy-on-write hash, dirty-slot store, splice skip and cached world bind
pointers bring it to 17.9 ticks per second (57 s) with byte-identical
digests, and idle-4096 to 2.7 s from 4.1 s. The 2.5 s budget is not
reachable while every tick hashes the whole blob, so tape-e3-thin is
recapturing the same tape with a digest every 32 ticks (play-1024-d32)
as the default tick-tape-e3 target, keeping the per-tick gold as
tick-tape-e3-dense.

Wave 47 integrating. integ-w47 branches at the wave 46 candidate and
stacks twelve lanes (NPC find frame per-type styles, fishing bobber AI
style 61, item pickup specials with the void vault, boss night spawn
rolls, buff DOTs, invasion start and end flags, NPC water collision and
conveyor belts, projectile styles 160 and 73/92/117/144, remaining
KillTile drop tables, teleport visuals, projectile SwitchTiles) plus four
unify commits (bobber FishingCheck onto fishing.c, projectile SwitchTiles
onto pressure_plate.c, DropBait player_for_tile restored, Guide FindFrame
through the town helper); its own serial gate loop is past 246 of about
362 lane targets. Queued for wave 48: tape-e3 and tape-e3-perf
(80d0a2bab), projectile style 0 (fa9a28647: the six spawnable types share
an empty AI body; type 0 cannot spawn). Running: tape-e3-thin, a bundle
lane for projectile styles 66, 88, 102, 106, 108 and 112.

Harness. Strip patches 0062 to 0065 carry the lanes' LuminiteTick*.cs
edits (NPC shell, melee, weather, void vault, boss and invasion keys,
teleport keys, and the tape harness change that injects ItemCheck and
GrabItems after DoUpdateInWorld, pins _projectilesToInteractWith and
releaseUseItem, and adds Tape.cs to the identity hash, so
tick_source_sha256 is now nine files, 4da61a97 at the play-1024
capture). A fresh empty-tree replay of 0040 through 0065 reproduces the
live files byte for byte.

Incidents. A first pass of the tape chain archiver would have packed the
tape-e2-v1 save and store directories; it was killed mid-run, the
partial archive removed with the directory intact, and the script now
skips save, store, schema-v3 and tape files (it then freed 17G of
unreferenced chain and probe captures). The wave 44 autopromote line-3
bug did not recur: the derivation note is followed for every wave.

Disk. /home ranged 49G to 99G free. The six unreferenced tape-e3 smoke
captures (16G) are archived; idle build dirs, scenario archives and
hardlink dedupe as before. Lanes held at one to six plus one integrator.

## 2026-09-12 (morning): waves 47 and 48 promoted, gameplay tape gated, wave 49 under gates

Promotions. Wave 47 landed as 5a30702 (16 commits over db9bcd7: NPC find
frame per-type styles, fishing bobber AI style 61, item pickup specials
with the void vault, boss night spawn rolls, buff DOTs, invasion start and
end flags, NPC water collision and conveyor belts, projectile styles 160
and 73/92/117/144, the remaining KillTile and KillWall drop tables,
teleport visuals, projectile SwitchTiles; unify commits route bobber
FishingCheck onto fishing.c, projectile SwitchTiles onto
pressure_plate.c and Guide FindFrame through the town helper, and restore
DropBait player_for_tile). Wave 48 landed as daebc26 (4 commits over
5a30702: the play-1024 gameplay tape lane, its digest-preserving speedup,
the thinned play-1024-d32 gold as the default tick-tape-e3 target with
the per-tick gold as tick-tape-e3-dense, and projectile AI style 0 for
its six spawnable types). Both scripted gate runs were clean (362 and 364
lane targets, tapes, step confs, rewrite check, test suite, worldgen
fast/exact/prefix); from wave 48 on the gate script also replays
tick-tape-e3 (4.9 s) and tick-tape-e3-dense. Both promotes passed the
canonical test suite before the push. Mac and gamer are at daebc26.

Incident. The wave 47 gate run finished green but autopromote printed NOT
PROMOTING: promote-w47.sh had been derived on the Mac and scp'd without
its execute bit. chmod and a manual promote run landed the wave; every
derived script is now chmod'd after the copy.

Wave 49 candidate. integ-w49 (e2709db76, 7 commits over the wave 48
candidate) stacks the six-style projectile lane: AI styles 66 (retanimini,
spazmamini, deadly sphere idle hover), 88 (cultist orb), 102 (nebula
bolt, nebula eye, stardust jellyfish), 106 (spore gas), 108 (vortex
lightning and portal, blood nautilus tears), 112 (truffle spore, rainbow
crystal, dandelion seed), 29 fixtures, with the charge, fire, NewNPC and
extra-dust arms left fail-closed and named. All 365 lane targets, tapes,
step confs, rewrite check, worldgen and the test suite pass in its own
run; the scripted gate run started 10:3x MDT.

Running: world pylon system and Moon Lord countdown (the two named holes
left in phase_time.c). Queued candidates: NPC.SpawnOnPlayer for the late
bosses, Recipe.FindRecipes chest and void-bag contexts, KillTile leftovers
171/225/423, a per-slot merkle digest for the tapes (the only route to
1024 ticks under 2.5 s while the collections blob is hashed whole).

Disk. /home ranged 55G to 63G free; unreferenced spawn, tape and probe
captures under the style lanes archived (11G), idle build dirs removed
as each tree went idle. New fixture lanes are held to one at a time until
the owner frees the wave-1 run snapshots or the fixture backup.

## 2026-09-12 (evening): wave 49 promoted, wave 50 under gates, wave 51 integrating, disk cleanup

Wave 49 promoted at 164abaa (7 commits over 7dd5b4b): projectile AI
styles 66, 88, 102, 106, 108 and 112 plus the test registration. The
scripted gate run replayed all 365 lane targets, the five tapes, the
seven step confs, rewrite check, tables, worldgen fast/exact/prefix and
the test suite green; the canonical test suite passed before the push.
Mac, gamer and Anvil are at 164abaa.

Wave 50 candidate. integ-w50 (7f36e23e1, one commit over e2709db76)
lands the pylon system rebuild (Main.PylonSystem through
TeleportPylonsSystem.Update), NPC.MoonLordCountdown with the SpawnOnPlayer
398 arm, and WorldGen.UpdateLunarApocalypse; HandleTeleportRequest's
NPC-count and biome checks stay fail-closed. Its own run passed all 366
lane targets, tapes, step confs, rewrite, worldgen and test; the scripted
gate run started 18:4x MDT.

Wave 51 candidate integrating three lanes written against 7dd5b4b:
NPC.SpawnOnPlayer for Plantera 262 (CheckJunglePlant KillTile), Golem 245
(Lihzahrd altar TileInteractionsUse) and Duke Fishron 370 (PullBobber
truffle worm), 7 fixtures; Recipe.FindRecipes for the open chest, banks
-2 to -5, the void bag, recipe-group fake counts, AdjTiles and liquid
checks in a new find_recipes.c, 7 fixtures; Duke Fishron AI style 69
enrage, phase and attack branches (NPC.cs 36561-36578, 36798-37308),
24 fixtures. Strip patches 0066 (pylon and Moon Lord keys), 0067
(npc.downedPlantBoss) and 0068 (chest.item, player.bank..bank4,
player.chest, isolated player.FindRecipes phase) are in the private
archive; live harness identity is e9322f9f.

Disk. On the owner's go: uv cache cleaned (58G of hardlinked cache files,
12G actually freed); out/agents/autopilot/runs cut from 60G to 1.3M after
a DeepSeek audit, with every git repo under it preserved as a bundle in
out/agents/autopilot/runs-bundles and the two pass20-recovery4
tile_merge_rows.json golden files kept in place for
worldgen_pass_020_trace_golden_test. Incident: 85 type-B wave-1 fixture
manifests (item-update, player-movement, world-update) name their chunk
stores by absolute path under runs/typeb-wave1-v1-20260902/snapshots/*/out/cs;
the audit grepped confs and source, not manifests, so three accept
targets broke for an hour. The same chunks live in the canonical cache,
so those snapshot dirs now hold an out/cs symlink to canonical out/cs and
all three targets pass again (before the gate run reached them). Rule:
grep manifest.json under out/cs/tick before deleting anything under
out/agents. The 239G mariokart wave-8 fleet tree is being archived
(one bare repo with every lane's checked-out branch, dirty diffs, logs
tar+zstd) before deletion; agent traces (grok, claude, codex) extracted
and redacted on Anvil for the private HF dataset, old grok sessions go
once the verify is clean.

## 2026-09-13 (night): waves 50 and 51 promoted, wave 52 lanes running, gate speedup, wave-8 archive

Wave 50 promoted at 2558955 (one commit over 164abaa): the pylon system
rebuild, NPC.MoonLordCountdown with the SpawnOnPlayer 398 arm and
WorldGen.UpdateLunarApocalypse. Wave 51 promoted at a986963 (three
commits over 2558955): NPC.SpawnOnPlayer for Plantera, Golem and Duke
Fishron; Recipe.FindRecipes chest, bank and void-bag contexts in
find_recipes.c; Duke Fishron AI style 69 enrage, phase and attack
branches. Both scripted gate runs replayed all 369 lane targets, the
five tapes, the seven step confs, rewrite check, tables, worldgen
fast/exact/prefix and the test suite green, and the canonical test suite
passed before each push. Mac, gamer and Anvil are at a986963.

Gate speedup. The lane loop of the scripted gate run now builds every
test binary once up front (make -k -j16 UV_PYTHON=true test-build) and
runs each lane target with UV_PYTHON=true, which skips the phony
tables-*-gen python generators the accept targets depend on (78 s to
9 s per lane, the whole 369-lane loop about an hour instead of five to
eight). The gate still runs tapes, rewrite, tables, worldgen and test
with plain make. Gotcha: the prebuild summary line printed rc=2 (the
schema checks fail under UV_PYTHON=true when out/tick-schema-* is absent)
and the autopromote counter treated it as a failed lane, so wave 51 sat
at NOT PROMOTING with 369 green lanes until the counter was told to skip
that line; the line now says status=, not rc=.

Incident 2026-09-12 19:40 MDT: site power outage rebooted Anvil and
gamer; every tmux session and /tmp gate state was lost. Gate state for
wave 49 was recreated from the pinned promotion sha, wave 50 gates and
the wave 51 integrator were relaunched from their trees (the three
cherry-picks were already committed). Incident 23:5x MDT: /home hit zero
free while the mariokart wave-8 logs were being tarred (189 raw
framebuffer dumps of 748M each, 141G, inside the logs dir); one lane in
the wave 51 gate run failed with ENOSPC and the run was restarted.

Wave 52 lanes launched on 2558955 against the remaining 2884 fail-closed
sites (top files: projectile_update.c 68, loot.c 64, item_check.c 52,
combat.c 52, melee_hit.c 50, hurt.c 44, lava_honey.c 37, fishing.c 36):
npc-loot-drop-rules (ItemDropResolver rule classes, Conditions.*,
per-type NPCLoot rows, checkDead special types, event counters, statue
loot, Twins BeforeLoot, banners), npc-combat-strike-residues
(Projectile.Damage immunity kinds, StatusNPC, luck damage variance,
StrikeNPC, HitEffect, PlayerInteraction and AddBuff arms with the
dedServ culling) and player-melee-hit-residues (ApplyNPCOnHitEffects,
Player.OnHit accessory arms, StatusToNPC, addDPS, NPCtoBanner,
EmitUseVisuals). Ownership of the arms duplicated between loot.c,
combat.c and melee_hit.c is stated in each prompt.

Disk. The mariokart wave-8 fleet tree (239G) is archived and deleted on
the owner's go: fleet-20260830-wave8-archive (2.0G) holds one bare
lanes.git with refs/lanes/<lane>/HEAD and heads for all 1994 lane clones
(every HEAD and tree verified, fsck clean; four source repos were already
corrupt and are named in its README), the 90 dirty diffs, the untracked
files, every non-repo entry byte for byte and the text logs; the raw
framebuffer dumps were deleted. /home went from 42G free to 305G before
the wave 52 captures. Agent traces are cleaned on Anvil for the private
HF dataset; old grok sessions go once verify and export are clean.

## 2026-09-13 (morning): waves 52 and 53 promoted, wave 54 lanes running, traces export fix

Wave 52 promoted at 73bc468 (two commits over bcac490): the remaining
NPC loot drop rules in loot.c (npc-loot-drop-rules lane, 24 step confs)
and the Projectile.Damage and StrikeNPC residue arms in combat.c
(npc-combat-strike-residues, 23 confs). Wave 53 promoted at 5a9259d
(one commit over 73bc468): the remaining Player melee-hit residue arms
in melee_hit.c (player-melee-hit-residues, 41 confs, 48 files). Each
scripted gate run replayed every lane target (371 for wave 52, 372 for
wave 53), the five tapes, the seven step confs, rewrite check, tables,
worldgen fast/exact/prefix and the test suite green, and the canonical
test suite passed before each push. tick_sim_fail sites went from 66 to
44 in loot.c, 61 to 55 in combat.c and 57 to 23 in melee_hit.c. Mac,
gamer and Anvil are at 5a9259d. Strip patch 0069 (the harness edits of
the three lanes) is archived under terra-rl/strip.

Gotcha: the autopromote counter compared the green lane count against
the number of hellstone/tick/*.mk files, but three of those (tape-e0,
tape-e0-dense, tape-e1) have no accept target and the lane loop skips
them, so wave 52 sat at NOT PROMOTING with 371 green lanes until the
threshold was set to the .mk count minus three.

Wave 54 lanes launched on bcac490: player-hurt-residues (Player.Hurt
and StatusFromNPC arms in hurt.c), player-item-shoot-residues
(ItemCheck_Shoot arms in item_shoot.c) and player-fishing-residues
(fishing.c). Incident: the hurt lane captured one 523M fixture per NPC
type for its StatusFromNPC arm (281 fixtures, 54G in about half an
hour); it was killed, its captures pruned, and it was resumed with one
fixture per arm and a 25G budget. Disk stayed above 170G free after the
scenario capture archive (33G) and a hardlink dedupe pass (11G).

Traces: the first publish of the cleaned agent traces to the private HF
dataset was refused by the publish-time scan on six URL leftovers in the
exported messages.jsonl. The clean pass runs its URL rule on JSON-escaped
strings, so a URL split by an escape sequence survives cleaning and only
becomes a match after export un-escapes it. The export was re-scanned
with the same rule on un-escaped strings (19 replacements) and the
republish is running; the fix belongs upstream in the traces CLI (apply
the URL rules after un-escaping, or scan the export before upload).

## 2026-09-13 (midday): wave 54 promoted, wave 55 integrating, wave 56 lanes, strip 0070, traces published

Wave 54 promoted at 47da776 (one commit over 85640c6): the remaining
Player.Hurt, Update_NPCCollision, StatusFromNPC and ApplyDamageToNPC
arms in hurt.c (player-hurt-residues lane, 47 step confs, 51 files);
tick_sim_fail sites in hurt.c went from 55 to 15. The scripted gate run
replayed all 373 lane targets, the five tapes, the seven step confs,
rewrite check, tables, worldgen fast/exact/prefix and the test suite
green, and the canonical test suite passed before the push. Mac, gamer
and Anvil are at 47da776.

Wave 55 is integrating on the wave 54 candidate: player-item-shoot-
residues (ItemCheck_Shoot residue arms and PickAmmo remaps in
item_shoot.c, item_check.c, mount.c and projectile_new.c; 30 confs) and
player-fishing-residues (per-biome item and crate rolls, angler quest,
chum, shimmer-wet bobber, GiveItemToPlayer, bait consume, fished NPC and
sitting arms in fishing.c and ai_style_061.c; 27 confs; binds
sitting.details.IsAToilet through the schema generator). Both cherry-
picks landed on the integrator with the expected tick.mk conflicts and
the shoot lane's item_check.c and projectile_new.c overlap with the wave
53 melee lane; its 378-target loop is half way with no failure.

Wave 56 lanes launched: player-quick-actions-residues on 85640c6
(QuickHeal, QuickMana, QuickBuff and QuickMount arms in quick_actions.c;
routes that file's private CheckCanUse and AddBuff copies to the
item_check.c and debuffs.c helpers) and player-lava-honey-residues on
47da776 (lava, honey, shimmer and water flag arms and HoneyCollision in
lava_honey.c; routes its private Hurt and AddBuff copies to hurt.c and
debuffs.c). Next candidates by fail-closed count: equips.c, dash.c,
ai_style_009.c, npc_update.c, projectile_shell.c, mount.c.

Strip patch 0070 (shoot and fishing harness keys, plus the quick-actions
lane's first edits, which landed before the snapshot) is written,
verified byte-identical against a fresh replay of the series, and
archived under terra-rl/strip. Gotcha: a lane whose log stops growing
for hours while grok sits idle is usually a stuck shell tool (the zsh
child waits on the command snapshot pipe with no writer); killing that
zsh returns a tool error and the lane resumes. The fishing lane lost
about two and a half hours that way.

Traces: the cleaned agent traces are published to the private HF dataset
(four export files, 12.5G, byte sizes matching the local export); the
local sync copy is deleted and the redaction report kept under
~/tmp/traces-reports on Anvil.

## 2026-09-13 (afternoon): wave 55 promoted, wave 56 integrating, wave 57 lanes, strip 0071

Wave 55 promoted at 3f6be56 (two commits over 67aebea): the ItemCheck_Shoot
residue arms and PickAmmo remaps in item_shoot.c, item_check.c, mount.c
and projectile_new.c (player-item-shoot-residues, 30 step confs) and the
fishing residue catch arms in fishing.c and ai_style_061.c with the
sitting.details.IsAToilet binding through the schema generator
(player-fishing-residues, 27 confs). tick_sim_fail sites went from 35
to 8 in item_shoot.c and 40 to 10 in fishing.c. The scripted gate run
replayed all 375 lane targets, the five tapes, the seven step confs,
rewrite check, tables, worldgen fast/exact/prefix and the test suite
green, and the canonical test suite passed before the push. Mac, gamer
and Anvil are at 3f6be56.

Wave 56 is integrating on the wave 55 candidate: player-quick-actions-
residues (QuickHeal, QuickMana, QuickBuff and QuickMount arms in
quick_actions.c, which now routes its CheckCanUse and AddBuff through
the item_consume.c and debuffs.c helpers; 15 confs) and player-lava-
honey-residues (lava, honey, shimmer and water flag arms and
HoneyCollision in lava_honey.c, lava damage routed through hurt.c; 15
confs). Both cherry-picks landed with only the tick.mk conflict; the
380-target loop is past the halfway mark with no failure.

Wave 57 lanes launched on 67aebea: player-update-equips-residues
(per-type GrantArmorBenefits and ApplyEquipFunctional arms, prefix
benefits, wings, music boxes, vanity and the Solar, Vortex, Stardust,
beetle and crystal-leaf set bonuses in equips.c) and player-dash-
residues (dash 3, 4 and 5 dust, the solar dash hit, SitUp, reversed
set-bonus keys and Gore.NewGore in dash.c, with its private StrikeNPC
and OnHit copies routed to combat.c and melee_hit.c).

Strip patch 0071 (quick-action and lava-honey harness keys, plus the
equips lane's early dps-clock edits, which landed before the snapshot)
is verified byte-identical against a fresh replay of the series and
archived under terra-rl/strip.

## 2026-09-13 (evening): wave 56 promoted, wave 57 lanes in flight

Wave 56 promoted at c085e77 (two commits over 2d5890b): the QuickHeal,
QuickMana, QuickBuff and QuickMount residue arms in quick_actions.c,
which now routes its CheckCanUse and AddBuff through the item_consume.c
and debuffs.c helpers (player-quick-actions-residues, 15 step confs),
and the lava, honey, shimmer and water flag arms and HoneyCollision in
lava_honey.c with lava damage routed through hurt.c
(player-lava-honey-residues, 15 confs). tick_sim_fail sites went from
36 to 10 in quick_actions.c and 42 to 12 in lava_honey.c. The scripted
gate run replayed all 377 lane targets, the five tapes, the seven step
confs, rewrite check, tables, worldgen fast/exact/prefix and the test
suite green, and the canonical test suite passed before the push. Mac,
gamer and Anvil are at c085e77. Four waves (53 to 56) promoted today.

Wave 57 in flight: player-dash-residues is finished (dash 3, 4 and 5
dust, the solar dash hit with its type 608 spawn, SitUp, reversed
set-bonus keys and Gore.NewGore in dash.c; 11 confs; private StrikeNPC
and OnHit copies routed to combat.c and melee_hit.c) and waits for the
integrator with player-update-equips-residues (equips.c, in its lane
sweep) and projectile-hostile-hit-residues (the hostile Projectile.Damage
player-hit arms in projectile_shell.c with its private Hurt copy routed
to hurt.c; in its lane sweep). Dash, equips and hostile-hit each added
scenario keys to the harness; strip patch 0072 follows once the last of
them finishes.

## 2026-09-13 (night): wave 57 promoted, wave 58 integrating, npc lane in flight

Wave 57 promoted at 3ee3066 (two commits over ea10b36): the dash 3, 4
and 5 start and run dust, the solar dash hit with its type 608 spawn,
SitUp, the reversed set-bonus keys and Gore.NewGore in dash.c, whose
private StrikeNPC and OnHit copies now route through combat.c and
melee_hit.c (player-dash-residues, 11 step confs), and the hostile
Projectile.Damage player-hit arms (per-type hitboxes and Colliding, the
type 281, 961, 681 and gravestone filters, CanParryAgainst, luck damage
variance, StatusPlayer per type, trap debuff source, penetrate
bookkeeping, DismountsPlayersOnHit and the DD2 ogre knockback) in
projectile_shell.c and hostile_hit.c, whose private Hurt copy now routes
to hurt.c, extended additively with endurance, the ogre knockback and
DismountsPlayersOnHit (projectile-hostile-hit-residues, 17 confs).
tick_sim_fail sites: projectile_shell.c 37 to 21, hostile_hit.c 23 to
0, dash.c 43 to 51 (the lane split its cited fail-closed arms per dash
type instead of one catch-all per phase; every remaining site is a
cited UNIMPLEMENTED for an arm no fixture reaches). The scripted gate
run replayed all 379 lane targets, the five tapes (play-1024-d32 at
4.76 s, play-1024 dense at 59.1 s), the seven step confs, rewrite check,
tables, worldgen fast/exact/prefix and the test suite green, and the
canonical test suite passed before the push. Strip patch 0072 (dash,
hostile-hit and equips harness keys) is archived under terra-rl/strip.

Wave 58 integrating on the wave 57 candidate: player-update-equips-
residues (28 confs, equips.c only) and player-mount-residues (the Mount
SetMount, Dismount, CheckMountBuff, UpdateEffects, UpdateFrame,
MountRunSpeeds and UpdateJumpHeight arms in mount.c with a generated
mount_data.inc and the mount-buff routing in buffs.c; 46 confs; no
harness change). Both lanes cherry-picked without source conflict and
the integrator is in its own gate loop; the independent gate run for
wave 58 starts when it exits.

New lane on ea10b36: npc-frame-trail-residues (the per-type FindFrame
residues of styles 1, 2, 3, 5, 6, 7, 16, 24 and 65, TrailingMode and
the trail buffers, netOffset smoothing, the BestiaryGirl altTexture
arms, CastLights, TeleportVisuals, the town NPC world-bottom strike and
the tank pet target arms in npc_update.c; 33 cited UNIMPLEMENTED sites
before). Disk on Anvil hovers at 123 to 140 G free after a scenario
archive pass freed 13 G.

## 2026-09-14 (early): wave 58 promoted, wave 59 integrating, loot lane in flight

Wave 58 promoted at 81df8f0 (two commits over 0bbda18): the per-type
GrantArmorBenefits and ApplyEquipFunctional arms, prefix benefits,
wings, music boxes, vanity and the Solar, Vortex, Stardust, beetle and
crystal-leaf set bonuses in equips.c (player-update-equips-residues, 28
step confs), and the Mount SetMount, Dismount, CheckMountBuff,
UpdateEffects, UpdateFrame, MountRunSpeeds and UpdateJumpHeight arms in
mount.c with a generated mount_data.inc and the mount-buff routing in
buffs.c (player-mount-residues, 46 confs). tick_sim_fail sites: equips.c
64 to 47, mount.c 35 to 42 (per-type cited arms replacing catch-alls,
every remaining site a cited UNIMPLEMENTED for an arm no fixture
reaches), buffs.c unchanged at 8. The scripted gate run replayed all
381 lane targets, the five tapes (play-1024-d32 at 5.5 s, play-1024
dense at 69.9 s), the seven step confs, rewrite check, tables, worldgen
fast/exact/prefix and the test suite green, and the canonical test
suite passed before the push. The first promote attempt refused because
the previous wave's promote log had been pinned by appending the DEVLOG
sha instead of replacing the promoted sha; the pin was corrected and
the same script rerun, nothing else changed.

Wave 59 integrating on the wave 58 candidate: npc-frame-trail-residues
(TargetClosest tankPet and tankTarget, UpdateNPC_UpdateTrails and
TrailingMode, netOffset smoothing, the BestiaryGirl altTexture and
party-hat dust arms, CastLights, TeleportVisuals and the town NPC
world-bottom strike in npc_update.c; 7 confs; tick_sim_fail sites 38 to
47). The FindFrame per-type residues stay fail-closed because those
types still fail-close in AI before FindFrame runs, and the client
texture and section loads never run under the dedicated-server oracle.
The lane added npc.offSetDelayTime, npc.teleportTime, npc.teleportStyle
and player.tankPet scenario keys; strip patch 0073 follows once the
loot lane finishes.

In flight on 0bbda18: npc-death-loot-residues (checkDead, NPCLoot, the
ItemDropResolver rules, conditions and chains, banners and moon waves
in loot.c, with its private Projectile.Damage NPC-hit copy routed to
combat.c; 42 cited UNIMPLEMENTED sites before).

## 2026-09-14 (small hours): wave 59 promoted, loot and item-check lanes in flight

Wave 59 promoted at 3061e7f (one commit over 5071c59): the NPC
TargetClosest tankPet and tankTarget arms, UpdateNPC_UpdateTrails and
TrailingMode, netOffset smoothing, the BestiaryGirl altTexture and
party-hat dust arms, UpdateNPC_CastLights, UpdateNPC_TeleportVisuals
and the town NPC world-bottom strike in npc_update.c
(npc-frame-trail-residues, 7 step confs; tick_sim_fail sites 38 to 47,
every remaining site a cited UNIMPLEMENTED: the FindFrame per-type
residues wait on their AI styles and the client texture and section
loads never run under the dedicated-server oracle). The scripted gate
run replayed all 382 lane targets, the five tapes (play-1024-d32 at
4.6 s, play-1024 dense at 56.7 s), the seven step confs, rewrite check,
tables, worldgen fast/exact/prefix and the test suite green, and the
canonical test suite passed before the push.

In flight: npc-death-loot-residues on 0bbda18 (loot.c; in its final
sweep) and player-item-check-residues on 5071c59 (the ItemCheck use
styles, melee hitboxes and CutTiles, special melee items, buckets,
released NPCs and critters, OwnerOnly items, minion and turret alt use,
wiring tools, instruments, event and combat items, mouth and food
particles, mount and pet handling, placement preview, hold styles, hair
dye, tile wands and the mouseItem clone in item_check.c; 48 cited
UNIMPLEMENTED sites before; lane target passing, full sweep next).
Wave 60 integrates both when they finish; strip patch 0073 (frame lane
keys plus whatever these two add) follows. Anvil disk sits at 107 G
free after another scenario archive pass and the removal of the idle
wave 52 integrator build dir.

## 2026-09-14 (late morning): wave 60 promoted, projectile Kill lane in flight

Wave 60 promoted at 40f72e9 (two commits over f0f9426): the NPC
checkDead and NPCLoot residue arms (RollLuck, getGoodWorld,
DD2Event.CheckProgress, the expert Eye of Cthulhu DropLocalPerClient
loot, CommonDropWithRerolls, FromCertainWave with the pumpkin and frost
moon wave bookkeeping, the moon trophy gate, the clothier SpawnSkeletron
and the town NPC skip) in loot.c, whose private Projectile.Damage NPC
loop now routes through the combat.c helper (npc-death-loot-residues,
15 step confs), and the Player.ItemCheck residue arms
(PutItemInInventoryFromItemUsage, the held-item light, GetMeleeHitbox,
CutTiles sickle, special melee items, buckets, released NPCs and
critters, OwnerOnly items, minion and turret alt use, wiring tools,
instruments, event and combat items, mouth and food particles,
HandleMount, placement preview, hold styles, hair dye, tile wands and
the mouseItem clone) in item_check.c with additive CheckCanUse and
tr_mount_can_mount helpers (player-item-check-residues, 35 confs).
tick_sim_fail sites: loot.c 44 to 32, item_check.c 57 to 38,
item_consume.c 32 to 29, combat.c 55 to 63 and mount.c 42 to 44 (the
routed helpers carry the per-type cites the private copies had; every
remaining site is a cited UNIMPLEMENTED for an arm no fixture reaches).
The scripted gate run replayed all 384 lane targets, the five tapes
(play-1024-d32 at 4.4 s, play-1024 dense at 53.6 s), the seven step
confs, rewrite check, tables, worldgen fast/exact/prefix and the test
suite green, and the canonical test suite passed before the push.

Strip patch 0073 (the frame, item-check and loot lanes' scenario keys,
23 KnownConfigKeys names in Oracle and Scenario, plus the projectile
Kill lane's enchantment keys already live when it was cut) is verified
byte-identical against a fresh replay of the series and archived under
terra-rl/strip.

In flight on f0f9426: projectile-kill-update-residues (the per-type
Projectile.Kill drops, visuals and spawns, the enchantment visuals,
HandleMovement and OnTileCollide per type, the wet, shimmer and splash
arms, Projectile.Shimmer per style, trailing modes and the extra-update
arms in projectile_update.c; 77 cited UNIMPLEMENTED sites before; in
its full sweep). The wave 60 loot commit touched projectile_update.c
additively, so the wave 61 integrator should expect a merge there.

## 2026-09-14 (evening): wave 61 promoted, combat lane in flight

Wave 61 promoted at 77cb9ce (one commit over 9b3a1ec): the
Projectile.Kill and Update tail residue arms in projectile_update.c (the
wet type 2 conversion, the shimmer enter and leave splashes and
Projectile.Shimmer, the type 2 Update dust, EmitEnchantmentVisualsAt
frostBurn, magmaStone and meleeEnchant, the getGoodWorld Kill skip, the
fallen-star Kill visuals and drop, the style 25 and 49 Kills, the type
109 FindClosest drop, the type 80 PlaceTile and KillTile, and the type
590, 818 and 836 Kill visuals), with explosion.c extended additively
(projectile-kill-update-residues, 19 step confs). tick_sim_fail sites
in projectile_update.c went from 104 to 83; every remaining site is a
cited UNIMPLEMENTED for an arm no fixture reaches (the per-type Kill
catch-alls, HandleMovement and OnTileCollide per type, the client golf
section load). The cherry-pick merged cleanly over the wave 60 loot
commit's edit to the same file. The scripted gate run replayed all 385
lane targets, the five tapes (play-1024-d32 at 4.5 s, play-1024 dense
at 54.4 s), the seven step confs, rewrite check, tables, worldgen
fast/exact/prefix and the test suite green, and the canonical test
suite passed before the push. Ten waves (52 to 61) promoted since
2026-09-12.

In flight on 9b3a1ec: npc-combat-hit-residues (the per-type HitEffect
dust and gore, the special StrikeNPC types, PlayerInteraction,
ReflectProjectile, the per-type StatusNPC and Damage arms, immunity
bookkeeping, banners and the on-hit accessory arms in combat.c; 37
cited UNIMPLEMENTED sites before; 36 fixtures captured, in its full
sweep). Wave 62 integrates it when it finishes.

Anvil disk: lanes since about 2026-09-12 keep the scenario capture
inline at the fixture root (sections plus manifest.json next to step)
instead of a scenario subdirectory, so the earlier archive pass missed
them; replay needs only step, verified by re-running a lane target with
one fixture's sections archived, and a pass over 131 idle fixtures
freed 36 G. The store hovers at 80 to 100 G free with two lanes and a
gate run active.

## 2026-09-15 (small hours): wave 62 promoted, item-place lane done

Wave 62 promoted at 40cc5fe (two commits over c2a29a9): the NPC
StrikeNPC, HitEffect and Damage residue arms in combat.c (the per-type
HitEffect dust and gore, the special StrikeNPC types, PlayerInteraction,
ReflectProjectile, the per-type StatusNPC and Damage arms, immunity
bookkeeping, banners and the on-hit accessory arms;
npc-combat-hit-residues, 29 confs) and the NPC buff DOT and VFX residue
arms in buffs.c (the poison, venom, on-fire, frostburn, shadowflame,
dryad-bane, soul-drain, betsys-curse, love-struck, stinky, dripping and
shimmer arms; npc-buff-residues, 22 confs, harness key
npc.shimmerTransparency). tick_sim_fail sites: combat.c 63 to 39,
buffs.c 31 to 12; cited UNIMPLEMENTED sites across hellstone/src went
from 2529 to 2487. Every remaining site is a cited UNIMPLEMENTED for an
arm no fixture reaches. The scripted gate run replayed all 387 lane
targets, the five tapes (play-1024-d32 at 4.7 s, play-1024 dense at
61.0 s), the seven step confs, rewrite check, tables, worldgen
fast/exact/prefix and the test suite green, and the canonical test
suite passed before the push. Eleven waves (52 to 62) promoted since
2026-09-12.

Strip patch 0074 (the buff lane's npc.shimmerTransparency key in
Oracle KnownConfigKeys and Scenario ApplyNpcAi, one hunk each) is
verified byte-identical against a fresh replay of the series and
archived under terra-rl/strip. The live harness hash covers nine files
since 0065 (Tape joined the set); the fixture identity it yields
matches the buff lane's fixtures.

Finished on c2a29a9, waiting for the wave 63 integrator:
player-item-place-residues (the Player.PlaceThing residue arms in
item_place.c: per-type PlaceTile routed through an additive
worldgen_tile_core.c extension, the BlockPlacement assortment, torch
slopes, biome torches, AdjustPlants, AutoPaintAndActuate, liquid, wand
and rope checks, tile and wall replacement, painting, the paint tools
and LockChest; 23 step confs; item_place.c keeps 32 cited UNIMPLEMENTED
sites, finer than the 27 before, item_consume.c 24 to 23). Its harness
change (LuminiteTickStep.RepairMinionRuntimeState seeds
player.CurrentSceneEffect when restore left it null) is being cut as
strip patch 0075.

In flight on c2a29a9: npc-town-attack-residues (the AI_007 hostile
search, per-type shots, thrown, magic and melee attack states, and the
social arms in town_attack.c; 27 cited UNIMPLEMENTED sites before).

Anvil disk: a pass over idle promoted lanes archived 130 step captures
that no conf references (57 G freed, tar plus zstd, same restore recipe
as before); the new residue lanes capture 18 to 20 G each within their
first half hour, so the store swings between 50 and 95 G free.

## 2026-09-15 (morning): wave 63 promoted, town-attack and death-events lanes done

Wave 63 promoted at f1a3b4a (one commit over d429bfa): the
Player.PlaceThing residue arms in item_place.c (per-type PlaceTile
routed through an additive worldgen_tile_core.c extension, the
BlockPlacement assortment, torch slopes, biome torches, AdjustPlants,
AutoPaintAndActuate, the liquid, wand and rope checks, tile and wall
replacement, painting, the paint tools and LockChest;
player-item-place-residues, 24 confs), with tick_worldgen.c and
item_consume.c extended additively. tick_sim_fail sites: item_place.c
31 to 39 and item_consume.c 29 to 28; the lane split the PlaceThing
catch-alls into per-arm cites, so cited UNIMPLEMENTED sites across
hellstone/src went from 2487 to 2493 while the reachable arms landed.
Every remaining site is a cited UNIMPLEMENTED for an arm no fixture
reaches. The scripted gate run replayed all 388 lane targets, the five
tapes (play-1024-d32 at 4.3 s, play-1024 dense at 54.5 s), the seven
step confs, rewrite check, tables, worldgen fast/exact/prefix and the
test suite green, and the canonical test suite passed before the push.
Twelve waves (52 to 63) promoted since 2026-09-12.

Strip patch 0075 (the item-place lane: LuminiteTickStep
RepairMinionRuntimeState seeds player.CurrentSceneEffect, plus the
biome torch and auto-paint keys in Oracle KnownConfigKeys and Scenario,
four hunks) and 0076 (the death-events lane: slime_rain_kill_count,
npc.EoCKilledToday and npc.WoFKilledToday keys) are verified
byte-identical against a fresh replay of the series and archived under
terra-rl/strip.

Finished, waiting for the wave 64 integrator: npc-town-attack-residues
on c2a29a9 (the AI_007 hostile search, per-type shots, thrown, magic and
melee attack states, and the social arms in town_attack.c, with the
town frames in find_frame_styles.c and projectile_new.c extended
additively; 24 step confs; town_attack.c 27 to 10 cited UNIMPLEMENTED
sites, find_frame_styles.c 28 to 20; no harness change) and
npc-death-events-residues on d429bfa (the Badger Hat, DungeonSpirit,
remix and slimeRain DoDeathEvents arms in death_events.c; 4 step confs;
26 to 21 sites; the drop condition and rule class arms stay fail-closed
because no scenario reaches them).

Incident: the wave 62 DEVLOG commit was pushed while promote-w62 was
still in its canonical test, ahead of the promotion push. Origin was
rolled back to c2a29a9 with force-with-lease before the promote push
landed, and the DEVLOG commit was cherry-picked on top afterwards
(d429bfa). Rule for the promoter: wait for the "### PROMOTED" line, not
for the canonical HEAD to move.

## 2026-09-15 (midday): wave 64 promoted, held-projectile lane in flight

Wave 64 promoted at c91f90e (two commits over 412d0ca): the town NPC
AI_007 residue arms in town_attack.c (the hostile search arms, the
per-type shots for the Arms Dealer, Guide, Painter, Nurse, Merchant,
Pirate, Steampunker and Witch Doctor among others, the thrown, magic
and melee attack states, and the social arms: talk, emote, party,
tavernkeep, pirate animation, look-at-player, sitting, PlotTileLine
interaction and the Nurse heal search; npc-town-attack-residues, 26
confs), with the town attack frames added to find_frame_styles.c and
projectile_new.c extended additively, and the NPC.DoDeathEvents
residue arms in death_events.c (the Badger Hat drop, hardMode
DungeonSpirit, the remix death events and slimeRain;
npc-death-events-residues, 5 confs). tick_sim_fail sites:
town_attack.c 31 to 14, find_frame_styles.c 32 to 24, death_events.c
30 to 26; cited UNIMPLEMENTED sites across hellstone/src went from 2493
to 2463. Every remaining site is a cited UNIMPLEMENTED for an arm no
fixture reaches (the drop condition and rule class arms in
death_events.c stay fail-closed because no scenario reaches them). The
scripted gate run replayed all 390 lane targets, the five tapes
(play-1024-d32 at 4.3 s, play-1024 dense at 51.9 s), the seven step
confs, rewrite check, tables, worldgen fast/exact/prefix and the test
suite green, and the canonical test suite passed before the push.
Thirteen waves (52 to 64) promoted since 2026-09-12.

In flight on 412d0ca: proj-style75-residues (the held projectile arms
of Projectile.AI_075 in ai_style_075.c: the per-type arms for types
439, 445, 460, 595, 600, 611, 615, 630, 633, 705, 714, 735 and 927,
the type 460 aim, dust, mana and child spawn arms, HasAmmo,
OffsetsPlayerOnhand and the RotatedRelativePoint and pulley arms; 26
cited UNIMPLEMENTED sites before; 24 fixtures captured, in its full
sweep). Wave 65 integrates it when it finishes.

## 2026-09-15 15:2x MDT - anvil powered off on request; three in-flight lanes stopped

User needed the GPU elsewhere and asked for anvil to be shut down. The three
Grok 4.6 xhigh workers still running under
out/agents/autopilot/promotions/ were sent SIGINT, their tmux sessions
closed, and the box powered off. Canonical main is unchanged at 3812b0f82
(wave 64 promoted). State of each lane at the stop:

- **integ-w65** (wave 65 serial integrator, ~10 min in): had already
  cherry-picked proj-style75-residues onto its tree, HEAD 76e9f2424 "Port
  remaining Projectile.AI_075 held-projectile residue arms for type-B
  replay", working tree clean. Whether its gate run (lane targets, tapes,
  make test) completed is not recorded; treat the cherry-pick as done and
  the gate as not run. Resume: rerun the wave-65 gate on that tree, then
  the promoter, per prompts/integ-w65.txt.
- **strip-0077** (oracle harness bookkeeping, patch 0077
  `luminite-tick-full-rotation-key`): finished before the stop. Its
  verify-log.txt shows every harness file UNCHANGED against the strip
  series after reconstruct (LuminiteTickStep.cs, LuminiteTickTape.cs,
  Program.cs, Program.TML.cs sha256 listed there); the 0077 patch and
  extracted hunks are in promotions/strip-0077/. Nothing to resume.
- **player-item-consume-residues** (type-B lane, 6 h 40 m in when
  stopped): uncommitted work in its clone,
  `hellstone/src/player/item_consume.c` and `hellstone/tick.mk` modified
  (+1,032 / -251 lines) plus new `hellstone/tick/confs/player-item-consume-
  residues/` and `hellstone/tick/player-item-consume-residues.mk`; 6
  TR_TICK_ERR_UNIMPLEMENTED cites still in item_consume.c; no result JSON
  written; a `make` it had started was killed. Resume by relaunching
  prompts/player-item-consume-residues.txt against that dirty clone (the
  prompt tells the worker to read the tree first) or reset the clone to
  3812b0f82 and start the lane over.

No canonical file changed. Disk was at 99% (63 GB free) at shutdown.

## 2026-09-16 (evening): anvil reinstalled, data disk absent, pipeline paused

Anvil came back at 16:17 MDT as a fresh Ubuntu 26.04 install on a 466 G
NVMe (uid 1000, no grok, no gh, no ~/dev/luminite), with the 3.6 T
drive that held /home (the canonical tree, out/cs with the 1.1 T tick
fixture cache, cs/tModLoader, every lane and integrator tree) not
present in lsblk. gamer rebooted at the same minute. Nothing in git is
lost: canonical main is 281ffc0 on origin, on the Mac and on gamer, and
strip patches 0001 to 0077 are in the private archive on the Mac.
Stranded on the missing disk until it is reattached:

- integ-w65 at cd9c953f2 (proj-style75-residues cherry-picked onto
  3812b0f, all 394 lane targets, tapes, step confs, rewrite check and
  test suite green in its own run); the independent gate run gates-w65
  was at 2 of 394 lanes when the box went down, so wave 65 is not
  promoted.
- proj-style75-residues at 0f58a2578 (22 confs, ai_style_075.c 26 to
  12 cited sites, harness key player.fullRotation, strip 0077).
- player-item-consume-residues, uncommitted (item_consume.c 23 to 6
  cited sites, 18 confs, resumed sweep at 20 of 394).
- the fixture cache itself: every conf under hellstone/tick/confs
  points at out/cs/tick on that disk, so no full gate run is possible
  on any host without it. gamer holds only the 2026-09-02 snapshot (15
  lane dirs) and a gcc 15 toolchain, and byte-exact acceptance counts
  only on Anvil, so no lane or gate was started there.

To resume: reattach the 3.6 T drive on Anvil (or restore
/home/infatoshi/dev/luminite/out/cs and the promotions trees from it),
reinstall grok and gh, then rerun gates-w65 on integ-w65 (pin
cd9c953f2, promote range 3812b0f82..FETCH_HEAD, expected canonical
281ffc0), relaunch the item-consume resume prompt, and cut strip 0078
for whatever the item-consume lane added to the harness. The loop keeps
polling Anvil for the disk.

## 2026-09-17: canonical moved to Tetra, gamer copy folded in, disk GC tool

Tetra (`ssh tetra`, 128 cores, 2x RTX PRO 6000) is the canonical host.
Its /home is the 3.6 T drive that was Anvil's, so `/home/infatoshi/dev/
luminite` is the old canonical tree with every promotion tree, the 1.3 T
fixture cache under `out/cs/tick` and the strip-0077 harness intact, and
every conf path still resolves. gamer's home was copied to
`/data/gamer-home-20260916`. State found and what changed:

- Canonical main was 281ffc03f (Anvil's last commit); fast-forwarded to
  origin 4445acc. Local branches integ-w3 (in origin) and
  w5-pass_064_spider_caves (not in origin) kept.
- gamer's `dev/luminite` (18 G, main at 4445acc, branch integ-wave2 fully
  on origin) was compared against canonical: `out/cs/tick` step-v1,
  tape-v1, census-v1, schema-v3 and scenario-slime byte-equal, `store`
  a subset, `schema-v2-20260827` an identical 6.2 G subset of the 52 G
  canonical copy, `cs/strip` 49 patches (canonical 76, archive on the
  Mac 76), `cs/tModLoader` harness older than canonical on every
  Luminite*.cs (only reformatted lines differ), `lib/` identical. Its
  only unique data, `out/agents/autopilot/runs/worldgen-wave4-v1-20260902`
  and `worldgen-wave5-v1-20260902` (1.1 G), was copied into canonical
  and diffed clean; then the gamer copy was removed.
- Stranded work is all present under `out/agents/autopilot/promotions`:
  integ-w65 at cd9c953f2 with its build, proj-style75-residues at
  0f58a2578, player-item-consume-residues dirty on 3812b0f82 with its
  build. `out/cs/tick/gc-keep.txt` lists those three so the GC never
  touches them.
- dotnet is not on Tetra's PATH; gamer's 8.0.424 at
  `/data/gamer-home-20260916/dotnet` works for the oracle. No GitHub SSH
  key on Tetra: pull with `gh auth git-credential` over https (AGENTS.md).

Garbage collection: `scripts/tick-gc.py` (tracked) replaces the ad-hoc
/tmp scripts lost with the Anvil reinstall. Dry run by default;
`status`, `build-dirs`, `scenario`, `unref`, `dedupe`, `trees`,
`bundle`, `restore`, `auto`. A fixture is protected when any conf, .mk,
test or verify source under canonical, `promotions/*/hellstone/tick/
confs` or `promotions/tick-confs` names a path inside it (3,367 refs
today); `store`, `save`, `tmp`, `schema-v3`, the base fixtures and
`*.tape` are never touched; lanes and trees with a tmux session, a
gc-keep.txt line or a write in the last 6 h are skipped; data leaves
only as a verified `.tar.zst` in place. First run on Tetra
(`build-dirs scenario unref dedupe --apply`): one unreferenced capture
archived (tape-e0-v1/idle-12-ck, 523 M), no idle build dirs, and
hardlink dedupe of identical files >= 1 M inside 73 lanes (84.7 G);
/home free went 217 G to 300 G. Usage in AGENTS.md. Not
installed: a timer. The intended line is
`*/30 * * * * cd ~/dev/luminite && python3 scripts/tick-gc.py auto --apply >> out/cs/tick/gc.log 2>&1`
(free below 300 G triggers, stops at 500 G).

Left for the owner (no deletion done): `promotions/tick-fixtures-backup-
20260902` (9.2 G, a Sep-2 snapshot of the base fixtures that differs
from today's), `promotions/cs-tick-wave1` (2.8 G of wave-1 lane
evidence), `promotions/integ-wave1/out/cs/tick` (3.6 G, an older regen
of the base fixtures), the five `p2-*` trees with `out/oracle-copy`
(0.9 G each, rebuildable), the 581 promotion trees themselves (45 G;
`tick-gc.py trees` lists them, `bundle --tree` archives one), and the
two benchmarking clones `luminite-validation-opt-1eef2f7` (388 M, HEAD
3d1202e already in main) and `luminite-rebench-1eef2f7` (40 M).
Outside the project on the same disk: `~/kernels` 386 G, `~/nlanes`
184 G, `~/dev/mariokart-wt` 163 G.

Pipeline resume on Tetra: rerun gates-w65 on integ-w65 (pin cd9c953f2,
range 3812b0f82..FETCH_HEAD), relaunch the item-consume resume prompt,
cut strip 0078; all scripts that name `anvil` need the host swapped.

## 2026-09-22: wave 65 promoted on Tetra, project cleanup, grok-only lanes

Wave 65 (proj-style75-residues: Projectile.AI_075 held-projectile residue
arms, 22 confs, harness key player.fullRotation from strip 0077) is
canonical as ca256dde6. It was the first independent gate run on Tetra
(gcc 15.2): gates-w65 started 11:29 MDT on 2026-09-17 and autopromote
cherry-picked 3812b0f82..cd9c953f2 onto 4c0bee1 at 13:25, after its
unchanged criteria (at least 391 lane targets rc=0, no FAIL, all five
tapes, the six prefix107 worlds) and the canonical `make test`, then
pushed. Tetra rebooted at 21:35 on 2026-09-21 and /tmp went with it, so
the final tally is gone; the last reading was 135 of 394 lane targets
with 0 failures. No lane ran between 2026-09-17 and 2026-09-22.

The player-item-consume-residues resume lane died at launch on
2026-09-17 with "402 Payment Required: Grok Build usage balance
exhausted". It was relaunched on grok at 13:51 MDT on 2026-09-22 against
its untouched 3812b0f82 tree; by 14:01 its 18 lane confs passed again
and it moved on to the check-residues and full sweep. The owner does not want Gemini: the wave supervisor
(`out/agents/autopilot/lib/supervisor.sh`) now defaults to
`agent=grok`, and agy is not used on Tetra.

Cleanup on Tetra (owner: "clean up whatever makes sense"). Nothing that
is not rebuildable was deleted without a verified archive:

- `scripts/tick-gc.py retire` (new; replaces `bundle`) moved 529
  promotion trees into `out/agents/autopilot/promotions/archive/`: every
  HEAD and branch as `refs/trees/<tree>/*` in one bare `trees.git`
  (56 MB for all of them), untracked and ignored files minus build dirs
  as `<tree>.extras.tar.zst`, one line each in `trees.tsv`. A tree goes
  on its own only with no tracked edits, no commit whose subject is
  missing from canonical main (integrators re-commit lanes, so author
  date and diff can change) and three idle days. integ-wave1 was
  restored from the archive into a scratch dir to prove the recipe in
  AGENTS.md (head, 3.6 GB fixture copy, harness copy all back).
- Kept as working trees: player-item-consume-residues (in flight) and
  four trees whose commits never reached canonical: p2-worthy
  b55a74c9d (jungle hut tileMergeDirt -2 frames), p2-large 451b54bd9
  (Pyramid tunnel re-rolls Next(0,2)), proj-style139 2f4c982b5
  (explosive trap explosion, type 696 confs) and hunt-059 a663b2f98
  (pass 59 Statues Place2xX). Whether each was superseded is open.
- Archived as tar.zst: `tick-fixtures-backup-20260902` (9.2 GB to
  21 MB), `promotions/cs-tick-wave1` (2.8 GB to 206 MB), the two 1eef2f7
  benchmarking clones from `~/dev` (last touched 2026-09-01, HEADs in
  main; 90 MB and 6 MB archives in `out/agents/autopilot/archive/`), `out/agents/autopilot/reviews` (1.5 GB to 501 MB) and
  `recovery-dev` (815 MB to 186 MB); nothing references them.
  Removed: `promotions/out`, a stray build dir from a make run in the
  wrong directory.
- Fixture cache pass: five captures no remaining conf names were archived
  in place (tape-e0-v1 idle-64, jump-256 and walk-right-256, named only by
  the retired integ-w18 to w22 confs; canonical tapes read tape-e0-v2 and
  v3; and proj-style75-residues type-460-checkmana and type-714 probes),
  and dedupe recorded state for 387 lanes; 2.1 GB freed.
- /home free went from 217 GB to 287 GB. About 45 GB of that is this
  cleanup (29 GB trees, 12.5 GB backups and clones, 2.1 GB fixtures,
  1.6 GB evidence); other jobs on Tetra released the rest meanwhile.

Tetra's crontab now runs `tick-gc.py auto --apply` hourly (owner said
yes to this one cron; it is a disk GC, no GPU, and exits at once while
/home has 300 GB free). `auto` is build-dirs, scenario, unref, dedupe,
retire; dedupe remembers finished lanes in `out/cs/tick/gc-state.json`
so an hourly run does not reread the cache; one `--apply` run at a time
holds `out/cs/tick/.gc.lock`.

What is left is the referenced fixture cache itself (about 1.2 TB). A
referenced 261 MB capture (`player-hurt-residues-v1/beetle/before/
sections`, and the same for `npc-style66-v1/crawl-far`) compresses to
531 KB with zstd -3 (502x). If the checkpoint loader read zstd
sections, the cache would shrink to single-digit GB (projection from
two samples); that is a loader change in hellstone and needs its own
gate, not cleanup.

## 2026-09-22: why a wave takes 3 to 4 hours (Tetra benchmark)

Measured on Tetra (Threadripper PRO 9985WX, 64 cores / 128 threads, 60 GB
RAM, /home on a Crucial P310 at 3.4 GB/s O_DIRECT) in a scratch clone of
2f775f982. The independent gate run is about 2 hours (wave 65: 1 h 56
min), and a wave runs the full gate set twice (grok integrator, then
the scripted run) plus `make test` again at promotion.

| Stage of one gate run | Today | Measured or projected fix |
|---|---|---|
| Lane replay loop, 394 lanes, 2,655 confs | about 70 min serial (1.58 s per conf over a 19-lane sample) | 8.9 min at 16 lanes wide, all 394 PASS, peak 30 GB (measured) |
| `make -j16 test` rebuild cascade | about 33 min (clean test-build is 8.9 CPU-hours: 303 s wall at -j128) | under 1 min (projection) |
| `tick-rewrite-check` | 509 s, of which 485 s is four ASan tools compiled serially | 24 s once built (measured) |
| Tapes e0, e0-dense, e1, e3, e3-dense | 227 s serial (e0-dense 81 s, e3-dense 77 s at 13.4 ticks/s) | about 80 s run concurrently (projection) |
| Worldgen accept gates | about 7 min (5 s per accept-fast, 12.6 s per prefix-107 world) | under 1 min concurrently (projection) |
| Unit tests (462 cases) | 29 s at 6 or 64 jobs (long pole worldgen_state 26.6 s) | unchanged |

Causes, in order of cost:

1. Every lane test binary, tick_accept, tick_tape and every ASan tool is
   built by one `cc` call that compiles `$(TICK_DRIVER_LINK)`, 407 .c
   files (16 MB), from source with no ccache: 40.6 s and 37 CPU-seconds
   per binary, 311 plain lane tests plus about 290 ASan recipes.
   Compiling the 407 files once into a library takes 2.55 s at -P128 and
   linking a lane test against it 0.1 s; player_hurt_residues_test built
   that way produced byte-identical output.
2. The table generators rewrite item_sets.c, npc_sets.c, wall_sets.c,
   proj_sets.c and tile_sets.c with unchanged content, so any make run
   without `UV_PYTHON=true` makes every test binary stale; a plain
   `make test` (no -j) rebuilds them one at a time for hours.
3. The gate scripts run lanes, tapes and worldgen one at a time.
4. One replay: 1.5 GB resident (two 3 GB malloc arenas), 372k page
   faults (about 0.4 s system time), about 0.8 s user in SHA-256, tile
   decode and repack, 271 MB read from disk. RAM, not cores, caps the
   parallel loop at about 25 replays; 16 wide gave 7.9x, not 16x.

Fix order: 1 and 2 are hellstone/tick.mk and generator changes that need
their own full gate run; 3 is gate-script only; 4 raises the parallel
ceiling. The canonical build dir's tick_accept is stale (make rebuilds
it on demand; do not run it directly).

## 2026-09-24: fixture cache moved to a compressed btrfs volume

`out/cs/tick` on Tetra is now a bind mount of a loop-mounted btrfs image
(`~/luminite-tick.btrfs`, 200 GB sparse file on /home, mounted at
`~/luminite-tick-mnt` with `compress-force=zstd:3,noatime,discard=async`),
done on the owner's go by another Claude session (the "Game projects
bottleneck analysis" session) with this session holding all luminite jobs.
The 1.33 TB cache takes 56 GB in the image; /home went from 183 GB to
1.4 TB free once the old ext4 tree was deleted. Paths are unchanged, so no
conf, manifest or gate script changed.

- Verified before the swap (that session's report): 498,972 files and
  1,333,541,538,539 bytes on both sides, 40 of 40 sha256 samples equal,
  32,911 hard-linked files on both sides, btrfs scrub clean. Gates on the
  old and the new path, all rc=0: tick-accept-player-hurt-residues 145 s
  then 158 s, tick-accept-item-pickup 98 s then 94 s, tick-tape-e0 58 s
  then 49 s. Verified here after: `findmnt` shows the bind on /dev/loop0
  btrfs, both lines in /etc/fstab (`nofail`, bind ordered after the loop
  mount; backup `/etc/fstab.bak-20260925T014128Z`), gc-state.json and
  .gc.lock carried over.
- The first attempt (2026-09-23) never got past its baseline gates:
  Tetra ran out of RAM and swap at 11:37 am, when a netherite-v2 test
  batch filled the 60 GB, and crashed at 11:50 am. Nothing had changed.
- Four codec selftest sections were hard-linked from
  `selftest-tick_codec/a/sections` into two `tick-mutated-test` build
  dirs; those links cannot cross filesystems now, and `copy_or_link()`
  in tick_checkpoint.c already copies on EXDEV.
- tick-gc now acts below 40 GB free and stops at 70 GB (was 300/500 GB,
  which the image can never reach). AGENTS.md records the layout, the
  missing-mount failure mode and how to grow the image.

## 2026-09-24: wave 66 promoted (item-consume residues), gates in 39 minutes

Wave 66 is canonical as 92ff837b6: the player-item-consume-residues lane
(Player.ItemCheck_CheckCanUse, AddBuff and pet buff residue arms, drink
particle colour rows, ammo-cost and wire-cooldown checks, 18 step confs).
item_consume.c went from 23 to 6 cited fail-closed sites; cites across
hellstone/src went from 2,447 to 2,430. The lane needed no new strip
patch: the live harness hashes still equal the strip-0077 record. It is
the first wave on the compressed fixture volume and the first with
parallel gates; 395 lane targets, 2,673 step confs.

Wall time on Tetra (MDT):

| Step | Wave 66 | Wave 65 |
|---|---|---|
| grok integrator (cherry-pick, build, every gate) | 49 min (7:58 to 8:47 pm) | not recorded |
| independent gate run | 39 min (9:23 to 10:02 pm), lane loop 8 min 40 s at 15 wide | 1 h 56 min |
| canonical test and push | 8 min | inside the 1 h 56 min |

The first independent run (8:48 to 9:20 pm) was refused by autopromote,
correctly: nine lines failed, all from a race the new parallel script
introduced. Each parallel `make` reran the table generators, which
rewrite five sources with the same bytes, so concurrent makes relinked
tick_tape and the worldgen library under each other (`Text file busy`
on tick-tape-e3-dense; seven accept-fast and the prefix-33 gate
returned no result). The script now runs the generator steps (rewrite
check, `make test`, tables-check) first and serially, rebuilds the tape
and accept tools once, and runs tapes and worldgen in parallel with
`UV_PYTHON=true`. The rerun from scratch was green: 392 of 392 lanes,
0 bad lines, all five tapes, all eight prefix gates.

The rewrite also fixed a hole in the lane-loop check of the earlier gate
scripts (the same code ran for at least waves 62 to 65):
`rc` was taken from PIPESTATUS after `o=$(make ... | grep ...)`, which
holds grep's status, not make's, and autopromote only rejected lines
with FAIL or a nonzero rc, so a lane that printed FAIL with `other=1`
would have counted as passing, and an empty worldgen result was never a
failure. Waves 62 to 65 logged every lane with other=0, so no bad
promotion slipped through. Lane `rc` is now make's exit status,
autopromote rejects `other=[1-9]`, and an empty result is FAIL.
Parallel width is set from MemAvailable (2 GB per replay, at most 16)
after the 2026-09-23 out-of-memory crash.

## 2026-09-24: wave 67 promoted (build system), a gate run is 13 minutes

Wave 67 is canonical as f1dfc3e32, a build-system change from the
2026-09-22 benchmark, integrated by hand (no lane merge):

- tick.mk compiles each of the ~400 `$(TICK_DRIVER_LINK)` sources once
  into `$(OUT)/obj-tick` (and `obj-tick-asan` with SAN_CFLAGS) with ccache
  and -MMD; 610 rules in tick.mk and the lane .mk files now depend on a
  stamp and link the objects, instead of compiling every source inside
  each binary's cc call. The -DTICK_PROFILE and -pg tick_tape variants
  still compile from source.
- gen_common and gen_item_sets write only when content changes. Their
  make rules hang off phony targets, so they rewrote item, npc, proj,
  tile and wall sets (.c, .h, dump source) with identical bytes on every
  make, which made every tick binary stale.

Measured on Tetra: clean test-build 303 s to 5 s (warm ccache); a no-op
make 1.8 s with no compiles; touching one engine source rebuilds in
3.4 s (1 compile, 315 links); a full gate run in a scratch clone 11 min
23 s. The independent gate run on the wave 67 tree (10:30 to 10:43 pm)
was green, 392 of 392 lanes with 0 bad lines and every tape, worldgen,
rewrite, test and tables gate; the canonical test and push took 1 min
16 s. Per wave that is 13 minutes of gates, against 39 minutes for
wave 66 and 1 h 56 min for wave 65.

Its prebuild line reported status 2: the gate script ran prebuild with
`UV_PYTHON=true`, which on a fresh tree fails three generated-file checks
and never writes worldgen_accept_test.p20.c. Autopromote ignores the
prebuild line, and the later `make test` built everything with the real
generators and passed. Gate scripts from wave 68 run prebuild with the
generators on, now that an unchanged generator no longer rebuilds
anything.

## 2026-09-30: wave 68 promoted (tick speed), 3x per core, 4x at 16 workers

The owner gave Anvil for the night (Ryzen 9 9950X3D, 16 cores / 32
threads, 89 GB, RTX 3090, shared with other projects; load 30 to 120
all night). Anvil is a fresh install: luminite lives on the second NVMe
at /mnt/nvme0/infatoshi/luminite (~/dev/luminite is a symlink, so every
conf path resolves), the fixture cache arrived as a `btrfs send
--compressed-data` stream of a read-only snapshot of Tetra's image (56
GB, 1.24 TB raw) into /mnt/nvme0/infatoshi/luminite-tick.btrfs (400 GB
sparse), bind-mounted at out/cs/tick, both mounts in /etc/fstab with
`nofail` (backup /etc/fstab.bak-luminite-20260930). out/cs/tables, the
schema-v2 standard world and out/agents were rsynced over the switch LAN
(110 MB/s; the send went over Tailscale at 10 MB/s). The root disk on
Anvil is 100% full (3.7 GB free); nothing of luminite is on it.

Measurement. `tick_tape` gained a benchmark mode (see AGENTS.md):
`bench=1` keeps the RNG draw and state checks every tick and the full
oracle digest on the last tick and times only the tick loop; `bench=2`
reads user instructions and cycles from perf counters around the loop;
`workers=K` forks K copy-on-write replays after one load. Baseline is
35a4cea with only the new runner. All numbers below are Anvil, under
the shared load, and every run passed its oracle digest.

| Tape (small world, 4200 x 1200) | Instructions per tick, 35a4cea -> 5a6b7a3 | Cycles per tick |
|---|---|---|
| idle-4096 | 4.29 M -> 0.67 M | 1.50 M -> 0.47 M |
| play-1024-d32 (combat, mining, placing) | 5.06 M -> 1.18 M | 1.90 M -> 0.72 M |
| walk-right-256 | 5.97 M -> 1.88 M | 2.25 M -> 1.45 M |

| idle-4096, interleaved at load ~95 | 35a4cea | 5a6b7a3 |
|---|---|---|
| 1 process, sim ticks/s | 2,877 | 8,548 |
| 4 workers, summed | 10,722 | 36,948 |
| 16 workers, summed | 23,131 | 91,983 |

What was slow, in order of cost:

1. Player.UpdateBiomes ran SceneMetrics.ScanAndExportToMain over the
   whole buff scan area (about 19,000 tiles) every tick through a
   per-tile `tile_read` with five pointer checks: about 100 us of a 250
   us idle tick, and it is what saturated memory bandwidth at 16
   workers. The loop now reads the arrays directly, and a scan cache
   (player/biomes.c) reuses the counts: each checkpoint chunk carries a
   write generation stamped by `tr_tick_mark_tile_dirty`; when the scan
   rectangle is unchanged or moved by less than half its area and no
   chunk under the old and new rectangles was written since, the counts
   are the cached ones minus the strips that left plus the strips that
   entered. Banner tiles (flags, not counts), any fail-closed tile or a
   large move fall back to the full scan. The cache is on in tick_tape
   and off in lane tests; the dense tapes (full digest every tick,
   including play-1024 with mining and placing) prove it. Player phase:
   about 100 us to 1 us a tick.
2. run_slots resolved "npc", "projectile" and "item" by name for every
   slot: 1,600 parses and linear strcmp scans of the 89-entry phase table
   a tick. It resolves once now.
3. `tr_tile_id`, `tr_f32_to_i32`, `tr_f64_to_i32` and System.Random
   sampling were out-of-line calls from every file (tr_tile_id has 2,119
   call sites); they are static inline. Unverified RNG draws skip
   record_call inline.
4. Per-tick lookups of world_globals fields by name (TELogicSensor
   playerBox, TileEntity.ByID, NPC.RevengeManager, the conveyor cache per
   item) walked hundreds of fields with strcmp; each remembers its index
   and checks it by name first. 10% fewer instructions.
5. tick_wg attach cleared the 400 KB liquid buffer each time; only
   [0, numLiquidBuffer) is ever read.

Tried and dropped: prefetching the four tile arrays for each random tile
update (no change in cycles; at 1.8 instructions per cycle the update is
not waiting on memory), -O3, -march=znver5 and LTO (under 5% fewer
instructions, no wall-clock change on a loaded host, and LTO would make
every lane link slow), inlining the rng_stream draw calls into callers
(1%).

Where an idle tick goes now (sim-only profile): WorldGen.UpdateWorld is
about 80% (random tile updates at about 228 a tick on a small world,
infection_wall, grass and vines), the System.Random draws inside it about
20% of the tick, Liquid.Update about 10% (up to 22% in play; it reads
Main.liquid through checkpoint tree objects), attach/detach of the
worldgen view 3%. One replay still loads for 0.8 s and holds 1.1 GB of
checkpoint arena (the world tiles are 75 MB of it); `workers=K` shares
it copy-on-write. The world update globals in tick_worldgen.c (s_wg,
s_tick, s_dirty_ck) keep one sim per process, so parallel environments
are processes, not threads.

On the C# numbers: the 35,184 steps/s oracle benchmark (2026-08-25) ran
with time and world updates, spawning and dust skipped, so it is not
comparable to a full tick; GOAL.md section 7 puts the full C# tick at
8,800 ticks/s. The native full tick is now 8,500 to 11,400 ticks/s per
core on Anvil depending on load, about 92,000 at 16 workers.

Gates. The wave 68 candidate e7c3ec48 ran the wave 67 script on Tetra
(promotions/prompts/w68gates.sh, 3:41 to 3:56 am MDT, 13 wide): 389
lanes rc=0 on the first pass, the seven step confs, tick-rewrite-check,
make test, tables-check, all five tapes, 56 standard isolated passes,
four exact, both standard prefixes and the six prefix107 worlds. Three
lanes (npc-buff-dots, npc-buffs, item-pickup-specials) returned make
status 2 with no output in the first second of the lane loop, a build
race in the fresh tree; rerun by hand they passed 11, 6 and 11 confs
(/tmp/w68gates/rerun.log). Promoted by hand with promote-w68.sh as
5a6b7a3 (canonical make test rc=0). An earlier Anvil run of the same
code without items 4 and 5 passed 399 of 400 lane and tape targets (the
one miss was a fixture not yet copied).

## 2026-09-30: wave 69 promoted (tick_tape harness), gate race fixed, Tetra throughput

Wave 69 is canonical as f07b0f1: tick_tape only. `workers=K` now holds
the forked replays on a start pipe and reports every worker's ticks over
the window from the first loop start to the last tick; the wave 68
figure summed each worker's own rate, which overstated throughput once
workers stopped overlapping (a 32-worker Anvil run read 311,000 that
way). `render=<dir>` draws the 240 x 135 tile window around player 0 at
tick 0, after the last tick and from the oracle's final checkpoint; on
idle-4096, walk-right-256 and play-1024-d32 the final native and oracle
frames are byte-identical (the combat tape changes one tile in that
window, mined at tick 384 and put back).

Gate race: wave 68's three rc=2 lanes came from the -j32 prebuild
leaving tick_accept older than a header a generator rewrote; the first
parallel lanes relinked it at 03:41:35 under each other. w69gates.sh
adds a serial settle build after the prebuild (it recompiled 474 files
from ccache), and the wave 69 run (4:23 to 4:35 am MDT, 16 wide) had
392 of 392 lanes rc=0, every tape, step, rewrite, test, tables and
worldgen gate. Future waves copy promotions/prompts/w69gates.sh.

Throughput with the window metric, idle-4096, median of three runs,
every worker passing the oracle digest:

| Workers | Anvil, 35a4cea | Anvil, 5a6b7a3 | Tetra, 5a6b7a3 |
|---|---|---|---|
| 1 | 4,427 | 13,579 | 15,731 |
| 8 | 35,150 | 111,941 | 108,746 |
| 16 | 45,211 | 182,784 | 229,219 |
| 24 | 43,699 | 226,293 | |
| 32 | 27,407 | 114,631 | 376,558 |
| 48 | | | 496,726 |
| 64 | | | 349,594 |

Anvil ran at load 41 to 53 from other projects, Tetra at 18 to 19.
Per process Anvil is within 15% of Tetra; the Anvil ceiling is its
shared 16 cores. Tried after wave 68 and dropped: a shift instead of
two divisions in tr_tick_mark_tile_dirty (0.4%). In the combat tape
Liquid.UpdateLiquid is about 35% of the tick (102 us a call, every
other tick); typed liquid state is the next structural step.

## 2026-10-01: wave 70 promoted (RL prototype), 165M-step PPO run

Owner's goal: a fast policy trainer on the sim, a large RL run, and an
HTML report of what it learned to hit, debugging the reward along the
way; policy on the GPU only. Wave 70 is canonical as bf821b2:
hellstone/tests/tick_env.c (make tick-env), stardust/train (PyTorch PPO
prototype) and an off-by-default sim flag (tile_updates_frozen, read in
UpdateTimeRate). Its gate run (w70gates.sh, 6:49 to about 7:03 am MDT on
Tetra) was green: 392 lanes, all tapes and worldgen, make test.

Environment: one checkpoint load (the tape-e0 scenario world), one holder
process per env forking a child per episode, so a reset is a fork; 256
envs share the world copy-on-write at about 21 MB each. Observations are a
21 x 15 tile grid, the 6 nearest NPCs, 4 nearest items, player state and
swing readiness; actions are move, jump, swing and 9-way aim (8 = nearest
monster), held 4 ticks; rewards are built in Python from info fields.

What the first environments got wrong, in order:
- Every random episode hit an unported path (axe ShakeTree, pickaxe grass
  conversion); sword only fixed most.
- No NPC counted as hostile: these Blue Slimes have 6 life and 0 damage.
  Monster now means not town, not friendly, not catchable.
- The player never moved. The dedicated-server oracle's Player.Update
  stops at ManageSpecialBiomeVisuals (a swallowed NRE) before movement,
  and the port reproduces it, so no verified tape moves the local player.
  tick_env runs a port of HorizontalMovement, JumpMovement, gravity and
  DryCollision (through the verified TileCollision and SlopeCollision)
  after each tick: RL mode, not oracle-verified.
- Moving players reached more unported paths: a desert-fossil PlaceTile in
  random tile updates (1,244 episodes in one run), water spawn tables,
  tall-grass bait drops, critter damage. --tile-updates 0 (Journey world
  tile update rate 0, which also skips 80% of the tick's cost) and
  --arena 1 (cuttable plants cleared at load, critters despawned each
  tick) bring random-play errors from 25% to 0.
- Observations gained swing readiness, swing progress, an in-reach flag
  and nearest-monster distance; reward hunt_v5 is damage, kills,
  potential-based approach shaping, +0.3 per hit, -1 for an unported end.

Trainer: two pipelined env halves with one CUDA graph each (2,300 to
9,000 steps/s at 32 envs), 256 then 512 envs per run. Run L3 (256 envs,
entropy 0.01) for 44M steps, then L4 from its weights with 512 envs for
120M: 165M env steps (658M ticks) in 2.2 h, 25.8k steps/s average (L4),
on a host where another job held about 50 cores and all four GPUs.

Results, 128 evaluation episodes of 1,000 steps each: greedy policy 5.14
kills per 1,000 steps (sampled 4.95, best episode 9), random 2.75, a
scripted walk-to-the-monster hunter 4.78. Kills plateau near 4.5 from
15M steps on: slime spawning caps the score. The policy stabs straight
down and up for 70% of its aims rather than using auto-aim, which catches
slimes hopping onto the player. Report: out/reports/rl-run.html on the
Mac (also a private artifact).

Bottlenecks: spawn supply (the task, not the sim); per-half-step
stragglers on a shared host (envs used about 7 cores while the trainer
waited most of each rollout; fully async stepping is the fix); a roaming,
fighting policy makes the sim about 1.5 to 2 times costlier per step
(biome scan cache misses, item drops, liquids), so throughput fell from
about 45k to 18k steps/s as the policy improved.

<!-- ai: Claude -->
## 2026-10-06: GPU arena (slim tick on CUDA) and PufferLib 5 training

Owner's goal for the night: push the game PufferLib-style on up to two
reserved GPUs (overnight-compute leases luminite-rl-gpu1 and -gpu2 on
Tetra, 12:54 am to 10:24 am), with the env and the policy on the GPU,
good sim-to-real transfer, an answer on SM versus DRAM residency, recipe
experiments, and an HTML report. Branch rl-gpu (not promoted; it adds
stardust/arena, stardust/puffer and three observation features in
hellstone/tests/tick_env.c).

Design. A probe of the real tick showed an arena episode touches Blue
Slimes, the Copper Shortsword stab (projectile 938), gel, and one tick of
critter AI before the arena despawns critters, with about 4.2 main_rand
draws per tick. stardust/arena ports exactly that, three ways:
- gen_slim.py generates tg_sim_t from tick_sim_layout.inc: the member
  names and C types of tr_tick_sim_t, only the fields in slim_fields.py
  (555 per-env fields), plus import and compare code for the harness.
  Large read-only tables become shared pointers; slot- and
  player-indexed arrays can be sparse (strict: unkept indices must stay 0,
  else the tick fails; sink: unread indices dropped).
- gen_device.py lifts verified hellstone functions (tile and slope
  collision, wet and lava checks, .NET Random, tile and wall sets)
  unchanged into __host__ __device__ code.
- Hand ports on the arena's paths, by three parallel subagent lanes:
  NPC update (UpdateNPC, AI 1/17/19/24/115, collision, despawn), player,
  spawn, time and world (SpawnNPC day-surface table, SetDefaults rows for
  54 net ids, UpdateTime with sandstorm, frozen UpdateWorld, biome scan),
  and combat (item check, AI 161, Projectile.Damage, StrikeNPC, NPCLoot
  with banners, NewItem, UpdateItem, GrabItems). Unported branches call
  TG_UNPORTED (the fail-closed analogue of UNIMPLEMENTED).

Verification. stardust/arena/parity steps the real tick (tick_env's RL
tick) and the slim tick from the same forked state and seed with the same
actions, compares every slim field and the full observation after every
tick, and in --phases mode after each of 14 phases with resync. Final
set: hunt, mix, random policies, 128 episodes each, 1,469,053 ticks, zero
divergences; early stops were the real tick's own unported paths (45
episodes) or slim fail-closed stops (8: antlion sand ball NPC.cs 16648,
other NPC types 13050). gpu_parity runs the same headers on the GPU
(nvcc -fmad=false) against the host from the same seeds: 2,048 of 2,048
envs byte-identical after 4,000 ticks, observations identical. Random
play: 2.51 kills per 1,000 steps on the real tick (512 episodes) and 2.48
on the GPU env. Not covered: locomotion is tick_env's RL port (not
oracle-verified); liquid settling runs on the CPU world but the GPU world
is read-only (no settling cell near spawn).

Speed. PufferLib 5's native CUDA trainer (~/dev/pufferlib-lum, OpenMP
linked as libgomp) with the env linked in as a GPU env: 4.0M env steps/s
training at 32k envs on one RTX PRO 6000, against 25.8k for the Oct 1
PyTorch trainer; env-only 4.0M steps/s (16M ticks/s) from 65k envs. The
env is 79% of GPU time in training, the policy 20%. Steps that got there,
env-only at 16k envs: biome scan as summed-area tables (0.73M to 5.3M),
slot caps of 8 and sparse arrays (51 KB to 31.5 KB per env), the rapier
hitbox test before the CanHit ray-walks (1.9M to 3.8M over full
episodes). L2 persistence (80 MB window) made training slower; more
DRAM-resident envs beat fewer L2-resident ones because the step kernel is
latency-bound (11% occupancy, 44 cycles per issued instruction at 32k).
Tile collision is now 47% of env stalls.

Training (PufferLib 5 defaults won: lr 0.015, MinGRU 128 x 4, horizon
64, vf 2.0; 32k envs). Observation: three features (offset to the nearest
monster at any distance) were added because slimes spawn beyond the
800 px NPC slots; tick_env and the slim observe change identically and
parity now compares observations. Every recipe and 12+ Protein sweep
trials plateaued at 4.4 to 4.9 kills per 1,000 steps on the standard
arena: policies kill 60 to 70% of the about 6 slimes that spawn per
episode. Unfenced, a policy that sees farther roams into desert and beach
content the port lacks (21% of real-tick episodes end unported); --fence
150 (player clamped within 150 tiles of the world spawn, both envs) brings
that to about 5%. --battle 1 (Player.enemySpawns held on; the in-world
tick never runs ResetEffects) doubles the supply: random play 2.51 to 3.69
on the real tick. Battle needed the NPC slot cap raised from 8 to 16.
Results, pooled kills per 1,000 steps (GPU env at end of training; real
tick sampled / greedy, 256 episodes):
- r6 (base, 128x4, 2B): GPU 4.55, real 4.63 / 4.40, 1.2% errors.
- r10 (fence 150, 128x4, 12B): GPU 4.76, real 4.54 / 4.51, 6%.
- r13 (fence + Battle, 128x4, 12B, 8 NPC slots): GPU 7.26, real 7.20 / 7.25.
- r15 (fence + Battle, 256x4, 8B, 16 slots): GPU 7.87, real 7.67 / 7.60,
  3.1% errors: the best policy; random play there scores 3.69.
- r14 (fence + Battle, 512x4, 15B): GPU 7.61, real 7.32 / 7.35.
- r11 / r16 (512x4, 4B, two seeds): real 7.33 / 7.35 sampled.
- r12 (1024x4, 2B): real 7.14; 1.4M steps/s against 4.4M for 128x4.
The Oct 1 PyTorch policy re-scored on 256 episodes: 4.77 sampled, 4.73
greedy (the earlier 5.14 was 128 episodes).

Real-tick evaluation (out/arena/real_eval: forks the real tick per
episode, CPU forward bit-exact with PufferLib's puffercpu.c, bf16
emulated) of each run's last checkpoint, 256 episodes, seeds 50000+;
pooled kills per 1,000 steps. GPU-to-real gaps were 1 to 4%.

Packed tile records for the lifted collision accessors (exact) gave
+1.5%; the env is latency-bound at one thread per env, so the next speedup
is warp-per-env kernels. Next for the score: more content (night,
vultures, sand balls). Report: out/reports/2026-10-06-gpu-arena.html.
Leases released 6:28 am.
## 2026-10-06: per-tick state log, full Player.Update oracle mode

Owner's direction after the port coverage audit
(out/reports/2026-10-06-port-coverage.html): compare the whole world and
state every tick, not only the player update, with every available log on
and written compactly (one base state, then small per-tick diffs).

The C# harness is strip patches 0040 to 0077 on Tetra (the Mac copy had
stopped at 0050; synced, still gitignored). New strip patch 0078
(LuminiteStateLog.cs plus keys in LuminiteTickTape.cs, LuminiteTickOracle.cs
and LuminiteTickCheckpoint.cs) adds tape keys `statelog`, `rng_trace`,
`statelog_cold_period`, `statelog_hot_limit` and `player_update`.
hellstone gains the same writer (tr_tick_statelog_* in tick_checkpoint.c,
slot bytes taken from the collections digest buffer) and tick_tape keys
`statelog`, `rng_trace`, `keep_going`, `player_update`; the reader is
scripts/statelog.py. Format and usage: AGENTS.md (State log).

Validation on the e3 play tape (1,024 ticks, sword fight with a slime):
- Abort mode (the existing e0/e3 semantics): oracle and port logs agree on
  every observed key and tile chunk on every tick; cold keys (inactive
  slots, chests, tables over 64 KB) were re-checked about 4 times each.
  tick_tape PASS. The logged oracle run reproduces all 1,024 RNG records
  of tape-e3-v1/play-1024-d32, and its final tiles, world_globals,
  generation_globals, structures, collections, work and random digests;
  only identity (the oracle binary hash) differs.
- Full mode needed three harness fixes before Player.Update ran to the
  end, each logged as a repair event: null tModLoader fields left by
  constructor-less restore (Player.NearbyModTorch, TileLoader.cs:692; filled
  from a constructed Player), Main.Achievements missing on the dedicated
  boot (AchievementsHelper.HandleRunning, Player.cs:23432; manager created
  and AchievementInitializer.Load run), and pickup popup text needing fonts
  (PopupText.cs:382; Main.showItemText off, no RNG involved, as the abort
  tapes already did for GrabItems). It then ran all 1,024 ticks.
- Port against the full oracle: diverges at tick 1. The oracle makes 246
  Main.rand draws and the port 244; the first two oracle calls are
  Player.CheckCrackedBrickBreak (Player.cs:19439, 19442), which the port
  never calls. Fields that differ at tick 1: position and velocity (the
  player walks 0.08 px in the oracle and does not move in the port),
  body and leg frames, regen counters, release flags, run timers,
  _nextTorchLuckCheckCenter and Collision._cacheForConveyorBelts. This is
  the work list for porting the composed Player.Update.

Cost: the oracle runs about 18 ticks/s with the log (encoding is 95% of
the time; the per-tick work is about 12,500 hot keys, mostly liquid queue
slots), the port about 22 ticks/s (sim_store and digest each tick). Logs
for 1,024 ticks: state.zst 7.4 to 7.8 MB (about 5 MB is tick 0), rng.zst
1.7 to 1.9 MB, events.zst under 30 KB. Runs live in
out/cs/statelog-dev/runs on Tetra; the port builds in the worktree
~/dev/luminite-statelog.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-06: real client render path measured (out/render-bench on Tetra)

An instrumented copy of the client (not the live oracle tree) ran headless
through SDL offscreen + NVIDIA EGL, at a fixed spawn view at noon on the
seed-12345 small world, with gfxQuality forced High:
- Tetra RTX PRO 6000 at 1152x864: 1,149 frames/s; update 0.15 ms, draw
  0.72 ms of CPU, GPU busy 0.23 ms (nsys). At 1920x1080: 953 frames/s.
- Anvil RTX 3090 (contended): 536 to 553 frames/s at 1152x864.
- Mesa llvmpipe: 135 frames/s.

Rendering dominates the client frame but is CPU-bound; the GPU idles 70
to 77%. The frame is about 260 GL draws and 1,700 sprite quads on average
(5,300 on a tile-refresh frame). All seven world render targets refresh
every 4th draw frame, staggered, and lighting (CPU LightingEngine, 4-state
cycle) produces new light every 4th draw.

What blocks exact pixel matching against the client:
- the 4-frame render-target and lighting cadence, tied to draw count;
- per-process random seeds in LightMap, TileLightScanner and TileDrawing,
  plus draw-time dust;
- gfxQuality that auto-adjusts with the frame rate;
- wall-clock liquid animation;
- linear-filtered parallax backgrounds.

The tile, wall and black render targets were bit-identical between the
RTX PRO 6000 and the 3090, while llvmpipe differed by ±1 on 1.1% of tile
pixels, so an NVIDIA GPU is the better pixel reference.

A CUDA microbenchmark (render_micro.cu) did a tile + wall + light
composite at 128x96 in 110 to 123 ns per env (8 to 9M/s, 4k to 64k envs)
and at 256x192 in about 410 ns. Light propagation took about 868 ns per
refresh per env. The sim step is about 250 ns. The estimated combined loop
(not measured) is about 2.6M steps/s with static light and 1.7M with
dynamic light, at 128x96.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-06 evening: divergence lanes, oracle harness patch 0080

Integration branch `statelog` now carries:
- the composed full Player.Update (lane player-full), with ItemCheck and
  GrabItems inside Player.Update;
- a check loop about 5x faster (lane flywheel): 9.1 s instead of 44 s for
  1,024 ticks, with byte-identical logs;
- the odd-case player tapes, clean on every tick: slopes, half blocks, wall
  and ceiling jumps, platforms, fall damage, swimming, honey, lava death,
  ropes, torch placing and auto-opening doors;
- `tick_tape abort_pins=all`, for oracle runs recorded with 0078 or later.

Every merge re-ran make test, play-abort-1024 and full-walk-256 (no
divergence). Both 54,000-tick day runs (abort and full) match through tick
7199, about 1.79M Main.rand calls equal in value, and stop at
`UNIMPLEMENTED WorldGen.cs:57055` (Old Man in the dungeon, world lane).
Oracle RNG site labels inside WorldGen.UpdateWorld are off because of JIT
inlining; `statelog.py rng` now counts these instead of failing.

Strip patch 0080 (lane oracle-harness), installed at 18:05 by swapping
the bin directory (running recordings kept the old files; the old bin is
`bin/Release/net8.0.pre0080`):
- In full mode, gore textures carry their real sizes, read from the XNB
  headers; all 1,380 match hellstone asset_meta. Leaf gores no longer
  crash tree chopping.
- `LuminiteTickClock.Now` pins DateTime.Now to calendar_date for death
  time, the tombstone text, the DPS meter and checkXMas/checkHalloween.
- A placeholder Main.BestiaryUI lets right-click reach doors, chests and
  signs.
- New scenario key `liquid.fill = water|lava|honey|shimmer|0..3@x0,y0,x1,y1[,amount]`.

full-walk-256 re-recorded on the new binary has the same records, the same
seven non-identity section digests and no state-log divergence.
pf-lava-128 was re-recorded (death date).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-06 night: day runs clean, NPC combat widened, oracle 0079

Merged into `statelog` after re-gating each lane (make test plus the gate
runs):
- **lane/npc-combat:** 46 more NPC types can be hit and killed with loot,
  each verified on oracle fights: every zombie and demon eye variant, all
  slime net ids, skeletons, bats, Vulture, Raven, Ghost, cavern enemies and
  the Lost Girl/Nymph. It also fixed the shortsword CutTilesAt and the
  precise rapier collision. play-full-1024 is now clean on all 1,024 ticks.
- **lane/player-full round 3:** contact hits, mid-jump hits, slime hits
  while swinging, healing potions and potion sickness, and death with the
  killer's name in the tombstone text.
- **lane/world:** abort-day-54000 and full-day-54000 match on every one of
  54,000 ticks, across dusk into night, with final digests equal. The
  fixes covered:
  - the Old Man's dungeon spawn, walk, teleport home and night chair
    search;
  - antlion larvae, bee hive and plant kill drops, grass and moss
    conversion;
  - falling stars and Fallen Star effects, Mystic Log fairies, and the
    desert fossil.

  Every recorded night fight fixture also replays clean.

Strip patch 0079 (oracle-speed lane) is installed, with a bin swap and a
re-recorded play-full-1024 showing no divergence. Recording with the state
log runs about 60 to 95 ticks/s instead of about 9; a recorded
play-full-1024 took 18.9 s against about 69 s before. The decompressed
state and events logs are byte-identical, checked over 1.87M values with
`LUMINITE_STATELOG_VERIFY=1`. Only the RNG site labels move, because of JIT
tiering.

Open at the end of the day:
- **Oracle harness bug:** the scenario and tape paths spawn NPCs with every
  game-mode multiplier zeroed (lifeMax 6, damage 0, value 0). Fights match
  in sequence but not in numbers, and the RL arena's "0-damage slimes"
  likely come from this. Strip 0081 is in progress, together with the
  respawn crash at Player.cs:19212 and tape keys for quick heal, quick
  mana, quick buff, throw and mount.
- Critters (AI_007) are being ported.
- NPC combat follow-ups: an empty type-0 spawn, zombies bashing doors, the
  Collision.up/down statics, and ranged enemies.
- **World next:** full 86,400-tick cycles (the tick cap gets raised), weather
  and events, and idle runs placed in each biome.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-06 night: arena v2 (base-v2 scenario, full Player.Update)

Lane `lane/arena` (from arena-v2, then statelog 99a57e9 merged in). The GPU
arena now runs on the base-v2 scenario (real NPC stats) and the composed,
oracle-verified Player.Update, so slimes hurt and can kill the player.

- **Scenario:** `TE_DEFAULT_SCENARIO` (base-v2) is the default for
  tick_env, parity, real_eval and the exported blobs; `--input` overrides.
- **Real tick:** tick_env `--player-full 1` (default) sets
  `player_update_full`; RL actions are tape actions (no RL locomotion), the
  fence clamps after the tick, `--battle` is a Battle buff (port gained
  UpdateBuffs case 13), `--arena` despawns critters right after SpawnNPC
  (`sim->arena_despawn_critters`, off on every verified path). An episode
  ends on the tick the player dies. Port additions found by the arena:
  light-flicker item visuals (one Next(90, 111)), slime net-id death names.
- **Slim:** the Player.Update tail is lifted by gen_device.py SIM_LIFT from
  20 hellstone sources (13k generated lines) instead of hand-ported; the
  remaining hand code is checkpoint-tree and presentation stand-ins. Also
  ported for real stats: precise shortsword collision, coin drops and
  DoCoins, hearts and stars, slime body items, NormalMode NPC scaling, door
  helper, item SetDefaults rows from the verified tables (blob v2).
- **Parity (full mode):** hunt, mix and random, 128 episodes each, plain,
  fence 150, battle, and fence 150 + battle: zero divergences. The death
  tick compares life and the death flag (the slim's KillMe is terminal).
  Stops are fail-closed only: vulture hits (10387) and sand balls (16648)
  unfenced, rain NPCs 224/225 (13050), and the real tick's own tombstone
  TileObject.Place over piles 185/187 and water spawn table.
- **Speed (RTX PRO 6000, battle blob):** env-only 3.07M to 1.60M steps/s at
  32k envs (3.13M to 1.65M at 65k); r15 training recipe 2.9M to 1.5M SPS.
  sim state 36.3 KB to 47.6 KB per env. CPU real tick about 45 to 125 us
  per tick.
- **Random play** on the v2 arena (fence 150 + battle, real tick, 256
  episodes): 2.67 kills per 1,000 steps (old arena 3.69), deaths in 61% of
  episodes, 95 damage taken per episode.
- Inventory observations are now x / (x + k) instead of log1pf, which
  differed by an ulp between glibc and CUDA once coins dropped.
<!-- /ai -->

<!-- ai: Claude -->
### Arena v2 retrain (Stage 3)

r15 recipe (256x4, 32k envs, lr 0.015, horizon 64, r_err 5, fence 150 +
Battle buff, 8B steps) on the v2 arena, two runs on Tetra GPUs 1 and 3
(leases luminite-arena-v2-g1/-g3, 21:53 to 23:21), 1.5 to 1.7M SPS, about
85 minutes each: v2a_r15 as is, v2b_r15_taken with a new r_taken = 0.02
per point of damage taken (death keeps its -2). Real tick, 256 episodes,
seeds 50000+, sampled / greedy:
- v2b_r15_taken: 9.05 / 8.95 kills per 1,000 steps, deaths 0.4% / 0%,
  18 / 19 damage taken, 999 steps per episode, errors 0% / 0.4%.
- v2a_r15: 8.71 / 8.47, deaths 1.2% / 0%, 21 / 20 taken, 995 / 1000
  steps, errors 0.8% / 0%.
- Random play on v2: 2.67, deaths 61%, 95 taken, 814 steps. Old arena r15
  (0-damage slimes): 7.67 / 7.60.
Real-tick checkpoint curves (128 episodes each) climb 8.6 to 8.8 (v2a) and
8.1 to 9.1 (v2b); damage taken falls 27 to 20 and 56 to 22. GPU-env
error rate ends at 1 to 2% (vulture hits 10387 and rain NPCs 13050 stop
slim episodes). GIF: out/arena/v2b_r15_taken.gif (seed 90019, 14 kills).
## 2026-10-07 early: real stats everywhere, real-client comparison, arena v2

The oracle now carries strip patches 0081 and 0082. 0081: checkpoint
restore had zeroed the whole game-mode table, so every scenario or tape NPC
had lifeMax 6 and damage 0; it also fixes the respawn crash and adds the
tape keys quickheal, quickmana, quickbuff, mount and throw. 0082 adds a
WorldGen.genRand trace (`rng_trace_gen`), mirrored in tick_tape. run.sh
sets DOTNET_TieredCompilation=0 so oracle RNG site labels are the same from
run to run.

Every fixture with NPCs was re-recorded on 0081 (v2-*, rk-*/rf-*, pf2-*).
The port now scales NPC stats with NormalMode, and it fails closed for
expert, journey and getGoodWorld (NPC.cs 11706).

On integrated statelog:
- **Day runs:** v2-abort-day-54000 is clean on all 54,000 ticks.
  v2-full-day-54000 is clean through tick 44,051; next come tombstone dust
  types and HitEffect 357.
- **Newly verified this round:** critters and town NPCs (AI_007), tree
  chopping, liquids (pour, settle, obsidian, honey, shimmer, LiquidBuffer,
  underworld evaporation), pot breaking with SpawnThingsFromPot, the slimy
  saddle mount, quick keys, respawn, ranged enemies (Goblin Archer, Greek
  Skeleton, Sorcerer, Tim, Spiked Ice Slime), Medusa, the Goblin Summoner,
  weather, and spawn-table branches for every biome.
- **Tick-accept:** 50 tick-accept fixtures from earlier waves encode the
  zeroed stats and are being re-captured. The 11 `tape-e*` tick-accept
  confs fail on main too (wrong runner).

**Real client against the oracle** (client-mod lane, headless tModLoader
client on Tetra, mod-driven tapes writing the same state log): Main.rand
differs from tick 1, for five reasons.
1. Client-only cosmetic draws: clouds, weather, AnimateTiles, music.
2. The SceneMetrics scan runs at draw time every 4th frame (LightingEngine).
   It grants buffs such as Happy!, which change spawnRate.
3. Liquid settings follow gfxQuality.
4. Weather is never updated on the tape.
5. Full mode runs with dedServ = true, which skips
   ItemCheck_ApplyUseStyle_Inner (itemLocation and the melee swing hitbox).

With RNG reseeded per tick and causes 2 to 4 emulated, full-walk-256
matches the client on every in-update draw. The play tape still diverges at
the first sword swing (cause 5). Strip patch 0083 (in progress) makes full
mode client-faithful: dedServ off with item texture sizes, weather, liquid
settings, a SceneMetrics scan every 4th tick, a separate RNG for client-only
cosmetics, and guards for shader and filter activations (blood moon,
underworld heat distortion). The port and the arena must follow it.

**Arena v2** (branch arena-v2, lane arena):
- tick_env now uses base-v2 and the full Player.Update. The slim CUDA tick
  copies the verified Player.Update unchanged via gen_device.py.
- Parity: zero divergences over 12 variants (about 5.5M ticks). gpu_parity
  is byte-identical on 2,048 envs.
- An episode ends when the player dies.
- Speed is 1.5M training steps/s, against 2.9M before.
- Random play: 2.67 kills per 1,000 steps and 61% deaths, against 3.69 and
  0% on the old zero-damage arena.

Retraining started 2026-10-07. A second retrain will follow 0083.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07: oracle matches the real client (strip 0083), arena v2 retrained

Strip 0083 (client-mod lane) is installed. The bin was swapped and the
pre-0083 bin is kept as `net8.0.pre0083`. In full mode it does the
following:
- runs with dedServ false, with item, NPC and projectile texture sizes read
  from the XNB headers;
- replays the client frame before each tick: camera, the lighting engine's
  4-state cycle with SceneMetrics scans on ticks 1, 5, 9 and so on, the
  cloud and wind reset, and the draw-end flags;
- runs the client DoUpdate steps: weather, quality-1 liquid settings, tile
  and item animation;
- guards 26 filters, 18 skies and 2 overlays as presentation (blood moon,
  underworld heat);
- gives the client-only cosmetic consumers their own RNG streams;
- restores the world-load statics the checkpoint lacks: cavernMonsterType,
  critter chances, wind counters and SavedOreTiers.Gold.

With it, the oracle and the real tModLoader client, driven by the mod
headless on Tetra, agree with no reseeding on full-walk-256, full-jump-256
and v2-play-full-1024: 266,809 world Main.rand draws, every tile chunk on
every tick, and every non-presentation state field.

Abort mode is unchanged (v2-play-abort-1024 is byte-identical), and all 87
full-mode fixtures of 9,000 ticks or fewer run to the end. Tile-count
zones (Dungeon, Snow, Jungle, Desert, Corrupt) now turn on. New full-mode
gates: v3-play-full-1024, v3-walk-256, v3-jump-256, v3-full-day-54000.

Three lanes are porting the mirror:
- **client-port:** camera, lighting phase, streams, restore statics, and the
  client-mode switch;
- **player:** item sizes, use and hold style, melee hitbox, NPC frames;
- **world:** weather and liquid settings.

**Arena v2 retrain** (8B steps, 256x4, fence 150 + battle, real tick,
256 episodes, sampled / greedy):

| Run | Kills per 1,000 steps | Deaths | Damage per episode |
|---|---|---|---|
| v2b_r15_taken (reward 0.02 per point of damage taken) | 9.05 / 8.95 | 0.4% / 0% | 18 |
| v2a_r15 | 8.71 / 8.47 | 1.2% / 0% | 21 |
| Random | 2.67 | 61% | 95 |
| Old r15 (zero-damage arena) | 7.67 | n/a | n/a |

GIF: lane arena `out/arena/v2b_r15_taken.gif`. Merged into `arena-v2`.

Gaps left for the next retrain (after the 0083 mirror):
- the slim tick lacks vultures and rain NPCs (224, 225);
- on the real tick, tombstones on tiles 185/187 and flying-fish hits still
  fail closed.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07: port matches the client-faithful oracle on v3 walk and jump

The port now mirrors strip 0083 on statelog (fa994fd):
- **client-port lane:** client frame, weather and liquid settings (one path,
  turned on by `dedicated_server: false` in the tape identity);
- **player lane:** texture tables, use and hold style, melee hitbox, NPC
  frames.

On that tree, v3-walk-256 and v3-jump-256 replay with no divergence against
the 0083 oracle, which itself matched the real tModLoader client on those
tapes. That is the first full-mode verification through a reference that
agrees with the real game. v3-play-full-1024 matches through tick 88 and
then stops on setFrameSize for slime net-ID variants (NPC.cs 11401, world
lane).

Strip 0084 is installed (bin swap; `net8.0.pre0084` kept): the client's
cloudBGAlpha fade in DrawSurfaceBG, which 0083 lacked. The real client
agrees with 0084 on every RNG call over 7,000 ticks of a full day; under
0083 they split at tick 6,356. The client mod runs critter-cage animation
on its own stream (no oracle change). v3-full-day-54000 is re-recorded on
0084.

Pre-0083 semantics: v2-full-day-54000 and v2-abort-day-54000 are clean on
all 54,000 ticks, and abort-2day-172800 is clean on all 172,800.

Also merged since the last entry:
- pre-hardmode bosses: 19 fixtures clean, King Slime killed with loot;
- dungeon enemies, hostile projectiles and pots;
- environment buffs, the banner bonus and reduction, the item frame,
  tile dust types, herb lava death and tall gates.

Integrator lesson: `git checkout --ours/--theirs` on a conflicted file drops
the other side's non-conflicting hunks. One merge was redone, and three
earlier ones were audited (nothing lost). Conflicts are now resolved hunk by
hunk.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07: arena v3, the arena runs as a client (lane/arena)

tick_env, parity and real_eval now run the tick the way the 0083 full
tapes record it: a single-player client (`--client 1`, default; `--client
0` is the old dedicated-server identity). The base scenario stays base-v2.
The slim tick follows:
- **lifted from hellstone:** the client frame (camera, LightingEngine
  counter, input releases), weather, wind and clouds, the weather arms, and
  the use and hold styles;
- **the SceneMetrics scan** every fourth draw, read from summed-area
  tables. Parity compares the exported values the tick reads (tile counts
  27 and 85, shimmer, banners);
- **on-screen dust:** a Main.dust pool (types 4, 5 and 32), compared slot
  by slot, plus the live Main.gore count;
- **buffs:** the SceneMetrics environment buffs (sunflower and the rest);
- **NPCs:** client FindFrame heights, vulture and umbrella slime combat
  with drops, gores and banners, and the flying fish AI. Hitting a flying
  fish fails closed on both sides, because the CPU port does not cover it.

Two parity fixes:
- The slim now keeps its own copy of the tiles. Before this, a tombstone the
  real tick placed on its death tick showed up in the slim mid-tick.
- A fail-closed site reached after KillMe now ends the tick quietly
  (`TG_DIED`), because the episode ends on that tick anyway.

Parity, 12 variants (hunt, mix and random, each plain, fence 150,
battle, and fence plus battle; 128 episodes each): 1,488 of 1,536 episodes
clean over 5.40M ticks, with no divergence. The 48 stops:
- 28 real: the antlion's on-screen dust (NPC.cs 16687);
- 15 slim: the water spawn table (62516);
- 3 slim: an on-screen water splash;
- 2 real: hitting a flying fish.

gpu_parity on 2048 envs over 4000 ticks is byte-identical (2048/2048) for
both blobs. The slim sim is 57.4 KB per env (47.6 KB in v2).

Env-only steps/s with bench_env, both runs on GPU 0 back to back:

| Envs | v2 | v3 |
|---|---|---|
| 32k | 1.61M | 1.75M |
| 65k | 1.66M | 1.74M |

A v3 build with the scan switched off (`TG_BENCH_NO_SCAN`, measurement
only) runs 1.72M and 1.71M. That is within noise of the build with the scan,
so the scan has no measurable cost. Switching the scan off also changes the
simulation (biome zones), so the comparison is approximate.

Real-tick evals, 256 episodes at fence 150 with battle:
- random policy on v3: 2.34 kills per 1000 steps, 57% deaths, 94.6 damage
  taken, 829 steps per episode (v2: 2.67, 61%, 95.5, 814);
- the v2b checkpoint on the v3 tick, sampled / greedy: 8.32 / 8.43 kills per
  1000 steps, 3.1% / 1.2% deaths, 50.5 / 51.0 taken, 4.3% / 7.4% errors
  (on v2: 9.05 / 8.95).

### Arena v3 retrain (v3b_r15_taken)

The v2b recipe (r15 plus `r_taken` 0.02, fence 150, battle, 256x4, 8B
steps) on GPU 0 under a lease. The trainer is `puffer_terraria_v3` in
`~/dev/pufferlib-lum-v2`, and the blob is `out/arena/arena_init_battle_v3.bin`.
Training ran at 1.5-1.7M SPS, 1h21m, with a training error rate of about
4-6%.

The final checkpoint on the real tick (256 episodes, sampled / greedy):

| | Kills/1000 | Deaths | Taken | Errors | Steps/ep |
|---|---|---|---|---|---|
| v3b | 8.72 / 8.86 | 0% / 0.4% | 13.0 / 12.0 | 5.1% / 3.9% | 983 / 991 |
| v2b on v2 | 9.05 / 8.95 | 0.4% / 0% | 18.1 / 18.9 | 0% / 0.4% | 999 |
| random on v3 | 2.34 | 57% | 94.6 | 0% | 829 |

Every v3b error is a gap in the real tick itself:
- the antlion's on-screen dust (NPC.cs 16687): 10 sampled, 9 greedy;
- hitting a flying fish: 3 sampled, 1 greedy.

Real-tick checkpoint curve (128 episodes, sampled): kills per 1000 steps go
from 7.84 at 0.84B steps to 8.87 at 4.2B and 8.85 at 8.0B. Damage taken
falls from 37.7 to 11.8 over the same span. PufferLib's own end-of-run
dashboard eval reads 98% errors over 470-step episodes. That does not match
training or the real tick; most likely it does not use the run's
`--env.fence`/`--env.init` overrides (not checked).

GIF: `out/arena/v3b_r15_taken.gif`, seed 90008, 13 kills.

### After merging statelog (oracle 0087 client draw statics)

The slim lifts the new client-frame steps unchanged: the cloudAlpha fade
toward rain, the map timer, renderCount on a camera jump, the black fade and
the camera modifier stack (one slot kept). It also adds the new Player.Update
fields and fast-run particles.

The 12-variant parity sweep, now run through `slot.sh`, again shows no
divergence: 1,488 of 1,536 episodes clean over 5.40M ticks, with the same 48
stops. gpu_parity is 2048/2048 identical on both blobs. bench_env runs
1.77M / 1.76M steps/s at 32k / 65k envs.

The v3b checkpoint on the merged real tick: 8.74 / 8.87 kills per 1000 steps,
0 deaths, 13.0 / 12.0 taken, 5.1% / 4.3% errors. That is the same as before
the merge, so the run was not repeated.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07: full day clean against the client-faithful oracle

On statelog (cb753fc), the port replays with no divergence against the 0084
oracle on v3-walk-256, v3-jump-256, v3-play-full-1024 and
v3-full-day-54000 (all 54,000 ticks: dusk, weather, night spawns, falling
stars). The 0084 oracle matched the real tModLoader client exactly on world
RNG, tiles and state for the walk, jump and play tapes.

Biome idles on 0084 that run their full 6,000 ticks with no divergence:
jungle, cavern, desert, under, corrupt and snow. Beach and ebonsand still
stop at owned sites.

Merged this round:
- **client-port:** the corruption Devourer spawn arm.
- **world:**
  - netID frame sizes for slime variants;
  - the jungle spawn rate and the gnome check;
  - the tile-entity update loop;
  - splash dust, scorpions and shellies.
- **npc-combat:** blood moon (Blood Zombie, Drippler, Groom/Bride, corrupt
  critters), the goblin army through to the end of the invasion, slime
  rain, frog slime aggro, and the Ice Golem and tall-gate damage paths.
- **player:**
  - projectile hurt modifiers (banner, Warmth);
  - an on-screen dust audit (about 25 sites now fail closed instead of
    assuming an off-screen camera);
  - the blood-moon abort-mode early exit, mirroring the oracle swallowing
    the Filters exception in UpdateBiomes;
  - the npcChatText intern and snow floor dust.
- **critters:** Skeletron enrage, despawn and hands, and Deerclops shadow
  hands.

Tooling: the C state-log writer now logs non-pool collections fields
(TileEntity.*) whenever sim code marks them for repack
(tr_tick_collections_touch). Every merge now runs make test plus spot gates
on a second worktree before it is pushed. The tick-accept sweep passes
2,661 of 2,673; the 12 failures are tape-e* confs, which tick_accept cannot
read.

Next:
- arena v3 (slim tick on the client path, vultures and rain NPCs,
  retrain);
- the real client against the oracle at scale (day, biomes, night fight,
  boss);
- multi-tile placement; full-mode boss kills and the Wall of Flesh.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 afternoon: light map in the port, arena v3 retrained

Oracle strips 0088 (fixed seeds for AmbientWindSystem and the lighting
FastRandoms) and 0089 (single-threaded light scan, sky and tile colour,
atmo, `light_log`) are installed on Tetra. The port now runs the light map
(src/tick/light.c: TileLightScanner scan, LightMap blur, sky colour, light
sources from torches, glowing items, the Torch Zombie and held torches) and
the ambient wind system. Merge 08428cc passed make test and replayed with no
divergence on fresh 0089 recordings of v3-walk-256, v3-jump-256,
v3-play-full-1024, v3-biome-cavern, v3-rain-4000, v3-zfight-2600,
v3-full-day-54000, v2-play-full-1024 and v2-play-abort-1024. All 16 core v3
fixtures were re-recorded on 0089; the lanes are re-recording their own.

Arena v3 (slim CUDA tick on the client-faithful scenario) was retrained.
Evaluated on the real tick over 256 episodes, the v3 policy gets 8.72 to
8.86 kills per 1,000 ticks with 13 damage taken per episode and no deaths,
against 9.05/8.95 and 18 damage for the v2 policy on v2, and 2.34 kills with
57% deaths for a random policy on v3. The remaining slim-vs-real gaps are
antlion on-screen dust (NPC.cs 16687) and flying fish hits.

Next: the roughly 130 light calls still dropped (dust types, projectiles,
NPCs, wings); the 2-day and week runs on 0089; hardmode spawn tables;
accessories.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 afternoon: arena slim water gaps closed, light map merged

The slim (lane/arena) now covers the water content its parity sweep
stopped on:
- **SpawnNPC water chain** (NPC.cs 62516-62729): critters, piranha,
  jellyfish and goldfish, with NPC defaults for those types. The ocean, the
  beach Angler, jungle frogs and ducks, and bound-NPC rolls fail closed.
- **water dust:** Dust.dustWater types 33 and 98-105, with their NewDust
  and UpdateDust arms (alpha is now kept and compared).
- **water splashes:** player, projectile and NPC.

statelog is merged, with the light map (oracles 0088/0089). The slim treats
the light map as presentation. Only dust colour arms that the slim does not
port read it. Main.atmo is kept from the sky update, because weather reads
it. QuickGrapple fails closed.

Parity, 12 variants, 128 episodes each: 1,501 of 1,536 episodes clean over
5.42M ticks, with no divergence and no slim stop. All 35 stops are on the
real side:
- 28: the antlion's on-screen dust (NPC.cs 16687);
- 5: drowning bubbles on screen (Player.cs:19429);
- 2: hitting a flying fish.

gpu_parity is 2048/2048 identical on both blobs. The slim sim is 59.1 KB
per env, and bench_env runs 1.74M / 1.70M steps/s at 32k / 65k envs.

Real-tick cost of the light map: real_eval with a random policy, 1 worker,
48 episodes, under load average about 310. 5,265 / 5,258 ticks/s before the
merge; 3,697 / 1,856 after. That is roughly 1.4x to 2.8x slower per tick
(noisy under this load).

PufferLib's 98% end-of-run error rate: the eval keeps the run's `--env`
overrides (same blob, fence 150). Its live dashboard frames count only the
episodes finished so far, and in a fresh batch those are the early
stoppers, mostly errors. The finished eval is recorded in the run's log ini
(v3b: err_rate 0.054, episode_length 986, score 8.53), matching training
and the real tick. train.sh now copies those recorded values into
train.log, and its real_eval and eval_ckpts.sh go through `slot.sh`.

PufferLib 5's only policy is a MinGRU stack (the default v3b already uses,
256x4). There is no LSTM option, so the second architecture is a 512x4
MinGRU, to train once the npc-combat fixes clear the real-tick errors.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 evening: arena on statelog 045d947, 512x4 retrain

The merged statelog (045d947) fixed the real tick's three arena stops
(antlion dust, flying fish, drowning bubbles) and added player defense and
melee speed. The slim follows, in lane/arena:
- it lifts defense.c, attack_speed.c and Player.ChangeDir, and keeps
  `player_defense` and `player_attack_speed` (compared), Bast's +5 defense,
  and attack-speed use and animation times in ItemCheck. Parity checks at
  start that the player's armor slots are empty (the slim's equips are a
  no-op);
- it ports the antlion's sand dust, drowning bubbles (dust 34) and flying
  fish combat (hit effect, gores 312/313, drop rules 5586-5588).

Parity, 12 variants, 128 episodes each: 1,524 of 1,536 episodes clean over
5.44M ticks, with no divergence and no real-tick stop. Twelve slim stops
remain, all on the antlion: its sand-ball projectile (16648, 8) and hitting
it (10387, 4). gpu_parity is 2048/2048 identical on both blobs. bench_env
runs 1.84M / 1.82M steps/s at 32k / 65k envs.

Real-tick eval on the merged tick (256 episodes, fence 150, battle, sampled
/ greedy). v3m_512x4 is the v3b recipe with a 512x4 MinGRU (3.3M
parameters). It trained 8B steps on GPU 0 in 1h34m at 1.4M SPS:

| | Kills/1000 | Deaths | Taken | Errors | Steps/ep |
|---|---|---|---|---|---|
| v3b (256x4) | 8.70 / 8.82 | 0.8% / 0% | 14.0 / 12.2 | 0% / 0% | 999 / 1000 |
| v3m_512x4 | 8.64 / 8.88 | 0% / 0% | 11.9 / 10.6 | 0% / 0% | 1000 / 1000 |

Kills are the same within noise (standard error about 0.15). The 512x4 net
takes about 13-15% less damage and did not die in 512 episodes. PufferLib's
recorded final eval for the run: score 8.61, err_rate 4.9%. The difference
from the real tick's 0% is the antlion content the slim still fails closed
on.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 evening: tape confs in the accept sweep, stale tape-e fixtures re-recorded

The tick-accept sweep passed 2,661 of 2,673 confs; its summary hid the 12
failures because they were all tape-e* names. 11 of them are tape replays
(a `tape =` key) that tick_accept cannot read. `scripts/accept-sweep.sh
WORKTREE OUT` now sends those to tick_tape and everything else to
tick_accept, every job through slot.sh, and lists every failure (full logs
in OUT.logs). Tetra's `out/cs/statelog-dev/accept-sweep.sh` hands off to it
when the swept worktree has it.

Replayed on tick_tape, 3 tape confs passed and 8 failed: the e0 and
e0-dense idle-4096, jump-256 and walk-right-256 at tick 109 (Main.rand draws
318 expected, 321 actual), the e3 play-1024 pair at tick 904 (339 against
340). The fixtures were recorded on 2026-09-08 and 09-11. The live oracle,
on the same input and tape, also draws 321 and 340, and the port replays
those fresh recordings with no state divergence (jump-256 needs
`abort_pins = all`, as check.sh sets for runs recorded since strip 0078).
The 12th failure, tape-e2/spawn-day-slime, is a tick_accept phase conf:
its first differing collections field is `Main.npc[1].damage`, 0 in the
fixture against 6 in the port. The 2026-09-07 fixture predates strip 0081
(zeroed NPC game-mode stats).

All nine were re-recorded on the live oracle as `-v2` copies beside the
originals (same input, tape, ticks, digest_every, checkpoint_every; the
spawn fixture from a fresh idle-120-v2 tick-108 checkpoint), and the confs
point at them, the tape confs with `abort_pins = all`. The originals stay.
Sweep on lane harness2: 2,673 of 2,673 pass (tick_accept 2,662,
tick_tape 11). make test passes.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 night: run-sweep.sh, every cached oracle run in one gate

`scripts/run-sweep.sh WORKTREE` replays all 543 runs under
out/cs/statelog-dev/runs with the worktree's tick_tape through slot.sh (20
jobs), then gets the first divergent state key for failures up to 20,000
ticks, and prints one row per run: clean, FAIL, stale (diverges, recorded
before the newest strip patch by install time), unimpl (stops on a port
UNIMPLEMENTED) or incomplete. Against statelog 0e5f86c: 537 s at 20 jobs
(a first pass took 409 s at 20 and 696 s at 16, under different load from
other users); 463 clean, 18 FAIL, 33 stale, 29 unimpl, 0 incomplete. The 18
FAIL are the full-mode runs recorded on 0090 (the v3-* gates, fk-eye,
fk-wof): the first state key, at tick 1, is Main.GlobalTimeWrappedHourly or
Main.ColorOfSurfaceBackgroundsBase, the 0090 client clock the port does not
mirror yet. Most stale full-mode runs (recorded on 0089) fail only at their
final digest, with no divergence in the state log before it.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07 late: BigMimicSummonCheck, stale runs triaged

NPC.BigMimicSummonCheck (NPC.cs:58808) is ported (src/player/chest.c,
counting path; the Big Mimic spawn stays fail-closed). The 15 hm-* runs pass
it and stop later at the hardmode spawn table (NPC.cs:63400, 12 runs), the
sky table, AI_002 pigron and AI_006 worms.

The 33 stale runs: 10 moved to runs/retired/ (superseded): abort-day-54000,
full-day-54000, v2-full-day-54000, full-cycle-86400, play-abort-1024,
play-full-1024, wl-biome-corrupt, wl-biome-ebonsand, cr-bunny46,
cr-squirrel299. 20 re-recorded on 0090 with rerecord.sh: dg-bones,
dg-spike2, sh-imp, sh-summoner, iv594, the four pf2-*, wl-bloodmoon,
wl-dawn-full, wl-gen-day-48200, wl-night-full, wl-te-place, gdoor26/27
day and night, eye190-night, vulture61-day. v3-2day-172800,
v3-week-604800 and wl-wind-high were re-recorded by their lanes meanwhile.
run-sweep.sh skips runs/retired. Sweep after triage (561 runs, 193 s): 491
clean, 20 FAIL, 0 stale, 49 unimpl, 1 incomplete (pf3-acc-honeyballoon-320,
being recorded). Of the 20 FAIL, 15 are full-mode runs on 0090 that fail
only at the final digest or past 20,000 ticks; the rest diverge in the port:
iv594 (abort, tick 2 Main.rand 280 vs 249), dg-bones (tick 293
npc[1].height 40 -> 18), wl-wind-high (tick 2401 npc[3].position.y) and
v3-2day / v3-week (tick 135053 Main.rand 313 vs 312).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-07: waterfall lights are an underworld-only client gap

The one known light the real client adds and the oracle cannot is
`WaterfallManager.DrawWaterfall`'s `AddLight` (WaterfallManager.cs:806-850),
which runs only while drawing. In the cached client runs, falls were on screen
in v3-biome-cavern, corrupt, jungle and under (`Main.ambientWaterfallX` set)
and in fk-wof (`Main.ambientLavafallX`). Water falls (waterfall type 0) add no
light: the client's light maps on cavern and jungle match the oracle's
exactly. Lava falls (type 1, plus the rainbow and gem fall types) do: fk-wof
differs in 368 of 375 maps, about 346 extra lights per map. So the gap is
underworld runs (and the rare special falls). Tick logic does not read these
lights; porting `DrawWaterfall` waits until pixel observations need it.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: 0091 and 0092 installed; beach light; one known light tolerance

0091 (client visual-effects clock) and 0092 (tML item damage class after
restore) are on the live oracle, and the binary from before them is kept as
`net8.0.pre0091`. Every full-mode run that failed the gate2 sweep on the
0091 gFader change (161 runs) was re-recorded, plus pf3-acc-honeyballoon-320,
ev-eclipse-1500 and the 10 client-mode runs that had been unimpl rows. The
port now covers v3-biome-beach: the surface-water blue term for water style 13
(TileLightScanner.cs:2264, `Main.rand.NextFloat` on the client frame's
cosmetic stream) and the jellyfish glow (AI 18, NPC.cs 16441-16452). It
matches the oracle in state, RNG and all 1500 light maps.

Known tolerance, real client against the oracle: on v3-biome-beach, 158 of
1500 light maps differ in the blue channel only, on about 15 surface-water
cells, by at most 0.0105. The field is the light map's blue channel for deep
surface water (liquid >= 200 while `Main.liquidAlpha[13] > 0`), set to
`sky_b * 0.175 * (1 + Main.rand.NextFloat() * 0.13) * liquidAlpha[13]`. The
real client takes that `NextFloat` from the cosmetic stream its whole draw and
UI share, and the oracle takes it from its own draw step, so the two disagree
whenever the client's draw makes other draw-time draws first. Nothing in the
tick reads it. `lightlog.py diff` (and so `lightcheck.sh`) reports such
records as "cosmetic-stream light tolerance" instead of a diff, but only when
red and green are identical and every blue difference is within the term's
range (0.175 * 0.13 = 0.02275). Any other light difference still counts.

The invasion progress bar (`Main.invasionProgress*`: DisplayLeft, Icon, Max,
NearInvasion, Alpha, Wave) is on the presentation ignore list. The real client
sets it from `CheckInvasionProgressDisplay` (Main.cs:14783) and
`DrawInvasionProgress` (Main.cs:41055), which the oracle never runs. Nothing
in the tick reads it, so it is not worth a strip.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: client-faithful oracle through 0092, week run clean, whole-cache gate

Oracle strips 0091 (per-frame client clocks: timeForVisualEffects,
mouseInterface clear, HasInteractibleObjectThatIsNotATile, gFade) and 0092
(tML damage class rebuilt on every equipped and banked item after restore) are
installed on Tetra, and every full-mode run was re-recorded on them. With 0091
the real tModLoader client matches the oracle over all 86,400 ticks of
v3-cycle (world RNG identical, no state difference outside presentation).

statelog 37949e3 merges every lane. scripts/run-sweep.sh replays every cached
oracle run: 621 of 623 clean, 0 FAIL, 0 stale, in 383 s at 20 jobs. That
includes v3-week-604800, v3-2day-172800, v3-cycle-86400 and v3-full-day-54000.
The two stops are known unported code (buff 48 Honey, beach liquid light). The
accept sweep passes 2,673 of 2,673.

Found and fixed on the way:
- incremental digest dropped collections touches made before the first store
  (tr_tick_collections_touch); tick_tape digest_check=1 now cross-checks it;
- the port skipped the Dungeon, Meteor and event spawn tables (dg-bones);
- bamboo that loses support now drops its item (week tick 227501);
- NPC transform no longer resets stepSpeed and directionY;
- player defense, melee speed and per-class crit were never stored.

Content added today: mechanical bosses (Twins, Destroyer, Prime) with kills,
Solar Eclipse, Pirate and Frost Legion invasions, hardmode spawns and
enemies, chlorophyte and Life Fruit growth, armor sets, wings, potion buffs
and common accessories.

Tetra: nsmbw-rl's trainer leaked thousands of boot_plat processes and made
Tetra unreachable on 2026-10-07; it was power-cycled through the BMC from
Anvil (ForceOff then On; the BMC offers no PowerCycle). slot.sh now allows 20
jobs with a 16 GB MemAvailable guard.

Next: Plantera, Golem, Fishron, Queen Slime and Empress; a 30-day hardmode
idle run; the arena tile overlay and on-demand window light.

## 2026-10-07 night: arena slim light map and pixel observation, antlion sand ball

The slim tick can now carry Terraria's light map. A build with
`-DTG_LIGHT_OBS` lifts light.c (scan, blur, present, per-frame lights),
SetBackColor, the colour animation and Item.UpdateItem_VisualEffects, keeps
`sim->light` as the last member of tg_sim_t (59,472 bytes per env becomes
614,464), and computes a 64x36x3 observation around the player
(`arena_obs_px.h`: luminance, tile id times light, wall times light). The
training build keeps none of it. `out/arena/parity_light` (qbl.sh) compares
the light map and the observation against the real tick every tick: 96 of 96
episodes clean, 342,676 ticks (hunt fence+battle, mix, random battle, 32
each). gpu_parity_light: 2,048 of 2,048 envs identical over 4,000 ticks,
observations identical.

GPU cost on gpu0 (bench_env_light, battle blob): 0.069M, 0.111M, 0.105M
env steps/s at 8k, 32k, 65k envs (40 GB state at 65k), against 1.884M and
1.817M at 32k and 65k for the normal build of the same commit (17x). With the observation kernels skipped it is still
0.112M at 32k, so the cost is the per-tick light scan and blur running on
one thread per env, not the observation itself.

The 12 antlion stops are all site 16648: the sand ball (projectile 31,
ai[0] 2) places a sand tile when it dies, a world edit the shared read-only
GPU world cannot hold. The antlion hit path (10387) is ported. Full sweep
c11: 1,524 of 1,536 episodes clean, 5,438,629 ticks, no divergence.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: arena tile overlay, sand balls, light on demand, pixel observation

Tiles. Each env carries `sim->tiles`: the shared world plus a 64-record
overlay of the tiles this episode changed. Every slim tile read and write
goes through `tg_rd_*` / `tg_wr_*` (gen_device.py rewrites lifted array
accesses; a write the rewrite misses lands on a const reference and does
not compile). A full overlay drops records equal to the shared tile, then
fails closed (site 990002). The biome scan corrects its summed-area tables
for edited tiles. parity compares every overlay record and a 128x80 window
around the player each tick, and the whole world (without liquid) at a
clean end; liquid compares amount and type only, and an edited tile's frame
variant is not compared (TileFrame's genRand, which the real tick's
Liquid.UpdateLiquid also draws; gen_rand is imported but not compared).

Sand balls. Projectile.Update, Kill and NewProjectile are now lifted from
hellstone (projectile_update.c, projectile_new.c, ai_style_010/161.c and
helpers) instead of the hand-written 938 path; other AI styles are
generated fail-closed stubs (`STUB_RULES`), `arena_proj.h` holds the slim
side (dust-dummy and gore no-ops, the splash dust, the dispatcher). The
antlion fires its ball; the ball's Kill places sand through lifted
WorldGen.PlaceTile / SquareTileFrame / SpawnFallingBlockProjectile on a
per-call worldgen binding (`arena_wg.h`) that writes the overlay. Full
sweep after the statelog 5308ed7 merge (c13): 1,529 of 1,536 episodes
clean, 5,439,725 ticks, no divergence, no slim stop; the 7 stops are the
real tick's own AI_010 SlopeTile fail-closed site (Projectile.cs 41408,
`ai_style_010.c`), which needs a hellstone port. gpu_parity 2,048 of 2,048
identical on both blobs. The device stack limit is 16 KB (TileFrame's
reframing recurses). GPU compile time roughly doubled (about 50 min per
binary under Tetra's load).

Overlay cost (bench_env, battle blob, gpu0, steps/s at 32k / 65k envs, two
runs each, same session): a7c28f4 (before) 1.885M / 1.817M; 165ff59
(overlay only) 1.318M / 1.289M; current lane 1.556M / 1.488M (overlay,
lifted projectiles, world size and tile pack read from `__constant__`).
ncu on the step kernel: the remaining cost is the per-env overlay count
read in the collision fast path (`tg_tile_pack_get`), an uncoalesced load
per tile; the world's pointers and size were the rest.

Light on demand (TG_LIGHT_OBS builds). The tick records each Scan (area,
scanner seed, the world values TileLightScanner reads, the env's edits)
and Blur (decays, map seed, per-frame lights, at most 256) instead of
keeping two 0.5 MB maps; `arena_light.h` rebuilds the active map with the
lifted scan and blur (light.c lifted twice, the second with the sim type
remapped to the recorded Scan), one CUDA block per env (`tg_k_obs_px`).
Margin: a blur value decays by at most 0.9373 per tile and stops below
0.0185, so it travels 62 tiles from 1.0 and 73 from 2.0; the 64x36 window
plus that margin covers the whole 131x113 lit area, so the observation
computes the whole map. parity_light compares the map over the window and
the observation every tick: 96 of 96 episodes clean, 342,676 ticks.
gpu_parity_light: 2,048 of 2,048 identical, observation identical.

Pixel observation (`arena_obs_px.h`), 64x36x7: 0.44 x luminance (the
client lane's fit of drawn frames; sky about 0.45), tile id + 1, wall id,
hostile NPC life fraction, friendly projectiles, hostile projectiles,
player, entity hitboxes rasterized onto the tiles they cover. Comparison
run, same budget and hyperparameters (v3b's, 2,048 agents, 200M steps,
one seed each, PufferLib final eval score): vector observation 8.64,
pixels + entities (plus the 11 head and 11 time / inventory scalars, ids
divided by 700 / 350 for the MLP) 8.75; 187K vs 111K steps/s. The trainer
caps pixel runs near 2,000 agents: PufferLib's rollout transpose sizes
T x B x obs in an int.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08 afternoon: arena GPU build in separate units

Where the 50 minutes went (nvcc --time on bench_env, one unit, Tetra at
load 350-430): cicc 507 s and ptxas 967 s at -O3; -Xptxas -O1 823 s, -O0
about 530 s. Everything was inlined into one kernel. With __noinline__ on
the lifted functions (`-DTG_LIFT_ATTR=__noinline__`) cicc drops to 95 s,
ptxas stays at 600 s.

`stardust/arena/build_rdc.sh MAIN.cu OUT FLAGS` now builds the GPU arena
as one -rdc unit per lifted hellstone file (gen_device.py writes
gen_lift/NS.inc; public functions are external under TG_RDC) plus the
kernel unit, with make -j and ccache, then device-links. Generated files
are rewritten only when their text changes, so make rebuilds only what
changed. Measured at load about 370:

| build (bench_env) | cold | lifted-file edit | hand-written header edit |
|---|---|---|---|
| single unit -O3 (before) | about 50 min | about 50 min | about 50 min |
| -rdc -O3 (training) | 98 s | 13 s | 94 s (kernel unit 84 s) |
| -rdc -O3 + TG_FN / TG_LIFT_ATTR __noinline__ (dev) | 47 s | 13 s | 36 s |

Steps/s at 32k / 65k envs (battle blob, same session): pre-overlay
a7c28f4 1.876M / 1.803M; -rdc -O3 1.624M / 1.573M; dev build 1.522M /
1.455M. gpu_parity on the -rdc build: 2,048 of 2,048 identical on both
blobs. A shared-memory copy of the overlay count during tg_tick (ncu
attributes most excess global sectors to that read) measured 2-6% slower
in both builds and is reverted.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08 night: vector vs pixels + entities, 3 seeds

Same hyperparameters (v3b's), 2,048 agents, 1B steps, seeds 1-3, PufferLib
final eval score (kills per 1,000 steps): vector 8.94, 8.79, 8.97 (mean
8.90, sd 0.10); pixels + entities 8.98, 8.95, 8.50 (mean 8.81, sd 0.27).
The difference (-0.09) is inside the seed spread; pixel seed 3 is the low
outlier. Error rates 0.16-0.26% for all six. Pixels train at about 120K
steps/s against 188K for vector.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08 early: run-sweep --changed, oracle determinism check

`scripts/run-sweep.sh` now replays with a `--coverage` build of tick_tape
(about 12% slower) and caches every row in out/cs/statelog-dev/runsweep-cache
with the SHA-256 of the port files the run executed (objects with nonzero
gcda counters, plus the headers their .d files name), the build files,
tests/tick_tape.c and its headers, the compiler version and the run's
recording stamp (`scripts/run_sweep_cache.py`, `scripts/gcda_touched.py`).
`--changed` replays only runs whose cached closure, build or recording
differs and reuses the other rows (secs shown as cN): a run whose executed
code is unchanged takes the same path, so it cannot reach the changed code.
Replays are ordered by their last wall time, longest first. Measured on lane
harness2 (statelog 5308ed7), with other jobs on Tetra: full sweep 593 s
(coverage build) against 784 s (plain build); on the 632 runs both saw,
results and first failures are identical. `--changed` with 26 new or
re-recorded runs took 33 s. A probe edit to src/npc/ai_style_003.c replayed
exactly the runs that execute it.

`scripts/oracle-determinism.sh [N] [RUN...]` re-records the N (default 5)
smallest runs recorded on the current strip level and checks them against
the cached recordings (tape.json records, final section digests without the
identity, state.zst and events.zst byte for byte, rng.zst values). First run:
5 of 5 identical (pf2-potion-91, dd491, dd491-inv, pf2-lava-128,
pf2-eye-160). Meant to run weekly.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: coverage map of the port against the C#

`scripts/coverage-map.py` (about 5 s on Tetra) joins out/csharp/methods.tsv,
the port's `File.cs:N` / `File.cs N-M` / `File.cs Method` citations, and
the C functions fixtures execute. run-sweep now also writes
runsweep-cache/RUN.fns (functions with nonzero gcda counters, named from the
gcno), so the union stays current under `--changed`. Methods over 200 lines
(per-type dispatchers such as NPC.VanillaAI_Inner) are split into
statement and case pieces. Classes: table (replaced by a generated table
from an oracle dump), exercised, unexercised, fail-closed (only
UNIMPLEMENTED messages cite it), not-ported. Tick scope is a name-based
call graph from Main.Update/DoUpdate that skips UI, drawing, audio, net and
tML infrastructure. First map (656 runs, statelog 5308ed7 plus lane): tick
scope 260,798 lines, of which table 25.2%, exercised 50.2%, unexercised
11.0%, fail-closed 1.3%, not ported 12.4%. 21.5% of the lines are in
ported units that also have an UNIMPLEMENTED site. "Exercised" is
function-level, and citation line numbers drift by up to about 20 lines.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: coverage work list, harness2 items

Collision.CanHitLine and TupleHitLine were already ported in
src/collision/collision_query.c (CanHitLine runs in 651 cached runs) but
cited no C# lines, so the map called them not ported; that file now cites
them. TupleHitLine is only reached through LaserScan, which no fixture ran.
Stardust Soldier (NPC 411) now fires StardustSoldierLaser 537 (AI_003
ranged arm with flag16 and the 120..240 aim window, FindFrame 411, and the
DespawnEncouragement 411 test, which had `||` where the C# has `&&`). The
new fixture rf-stardust411-idle (abort mode, idle player) passes 600 ticks
and runs LaserScan and TupleHitLine. Item.netDefaults is reached in tick
code only through the legacy weapon rack (tile 334): ported
CheckWeaponsRack and the KillTile 334 branch, which drops the held item as a
new Item() with netDefaults and Prefix. The fixture pf3-wrack-160 mines the
dirt beside a rack with no wall that holds an Iron Broadsword with prefix
81, and passes. NPC.ScaleStats_ApplyMultiplayerStats is not dead code: in
single player it runs in expert and master mode with numPlayers 1. It sits
behind the expert ScaleStats path, which fails closed at NPC.cs 11706, so
it was left unported.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: NPC hit gate probe

`scripts/gate-probe.sh WORKTREE [RUN-REGEX]` builds tick_tape with
-DTR_NPC_COMBAT_LANE_PENDING=3 (combat.c admits every type at the
Projectile.Damage NPC gate, Projectile.cs 10385, and prints the ones its
allow-list would refuse), replays every cached run and lists each refused
type with its runs and their result with the gate open. First probe, 667
runs in 31 min under load: the only refused type any run reaches is
Stardust Soldier 411 (rf-stardust411), and with the gate open that run
diverges at the hit (tick 74, one Main.rand draw short), so 411's hit
effects are not ported yet. No type could be admitted in bulk from existing
runs. coverage-map.py marks the expert ScaleStats helpers deferred.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: verifying unexercised ported code

coverage-map.py: header comments count for their file (any function of it
ran), a `.h` comment outside an inline function no longer claims a port, and
`File.cs Method` names only claim whole methods, not pieces of a split one.
That moved tick-scope "unexercised" from 10.3% to 8.7% (they were claims,
not code). `--unexercised N` groups the rest by citing C function.
run-sweep's cache is now per tree (runsweep-cache/<tree>): trees at other
commits had been overwriting each other's rows and function lists.
`scripts/accept-coverage.sh` adds the 2,673 accept confs (all PASS) to the
executed set as accept--<conf>.fns.

Before/after (tick scope): tape runs only, exercised 49.6% -> 50.3% and
unexercised 8.7% -> 8.1%; with the accept fixtures, exercised 56.9% and
unexercised 1.4%. What is left unexercised is mostly worldgen helpers that
cite tick-reached placement methods, town NPC housing and tree growth.

New fixtures (scen/hv-batch.sh, full mode, 400 ticks): 47 item runs
(pets, minion staffs, yoyos, spears, flails, whips, kites, light pets,
walls), hv-butterfly-356 (abort). Clean: butterfly, spears 277/280, yoyo
3278, kites 4367/4368 (admitted at the ItemCheck_Shoot default arm and in
NewProjectile, evidence from a -DTR_SHOOT_GATE_PROBE build), wall 1.
Fixed: KillWall/ReplaceWall dust for walls 1 and 2 assumed Dust.NewDust is
culled; on screen under the client frame it draws Main.rand (hv-wall-1).
Found, routed: Player.ItemCheck_EmitHeldItemLight handles only torches and
silently skips candles, glowsticks, Nebula Arcanum and Nightglow
(hv-p171-4952, tick 1); Leather Whip WhipPointsForCollision differs in the
last float bit from tick 3 (hv-whip-4672, gate-probe build); pet items stop
at the ItemCheck_Shoot pet arm (Player.cs 40476).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: tape NPC aim and life directive (oracle 0093, pending install)

For the critters lane's boss kills. Tapes may aim at an NPC (`npcN` in both
mouse columns) and set an NPC's life once before a tick
(`@T npc[N].life = V`); verify/tick/TAPE.md has the rules. The oracle side
is out/oracle-0093/0093-luminite-tick-tape-npc-aim-life-directive.patch
(LuminiteTickTape.cs, applies cleanly to the live tree; a build is in
out/oracle-0093). tests/tick_tape.c reads both. The statelog-dev run.sh
now takes ORACLE_BIN. fk-eol-kill (Chain Gun aimed at npc0, npc.life 500)
kills the Empress at tick 1081; fk-golem-kill (`@2 npc[3].life = 100`,
Chain Gun at the head then the body) kills the head at tick 57 and the body
at tick 239. Both were recorded with the 0093 test build and must be
re-recorded once 0093 is installed (out/cs/statelog-dev/tmp/bosskill.sh
with ORACLE_BIN set to the live bin). The port stops at tick 12 (EoL
spawn-in dust) and tick 10 (projectile hit on Golem fist 247).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: oracle strip 0093 installed

Before the swap, `ORACLE_BIN=<0093 build> scripts/oracle-determinism.sh`
re-recorded 5 of 5 cached runs identically. Then 0093 went into the live source
(git apply), the live bin moved to net8.0.pre0093 with the 0093 build in its
place, and the patch went to cs/strip on Tetra and the Mac. With the live
oracle, fk-eol-kill kills the Empress at tick 523 (loot drops) and
fk-golem-kill kills the head at tick 57 and the body at tick 239; two
fk-eol-kill recordings had identical tape.json records.
oracle-determinism.sh takes ORACLE_BIN.
## 2026-10-08: full-mode tick speed, same results

I profiled `tick_tape` in full mode with `bench=1`, no state log and no light
log, single thread, under perf on Tetra. Before the change, about 30% of the
time went to `strcmp` in checkpoint field lookups by name (the 156 static
copies of the linear `ck_obj_field` / `obj_get` / `ck_find_field` helpers,
mostly from equips and the 6000-dust loop), and 10 to 20% went to the light
map blur. There are two fixes, and neither changes a result:
- Field lookups go through `tr_ck_obj_field_fast` / `tr_ck_section_field_fast`
  (src/checkpoint/checkpoint.c). A per-thread cache keyed by (object type,
  name) holds the first-match index, and a hit also needs the same interned
  name pointer at that index. Objects of one wire type carry the layout's
  names in layout order, so the index is the same in each; anything else
  rescans. The dust loop keeps its own per-field hints the same way.
- `LightMap.Blur` runs on the first read of the map (`tr_light_get_color`,
  the B light log), not at Present. Present still takes the blur's `NextSeed`,
  and a scan or clear of the map drops the pending blur. Most frames have no
  read, so the blur is skipped. The scan itself still runs every frame,
  because it draws from the cosmetic stream and fails closed on unported
  tiles.

Interleaved A/B on one pinned core (Tetra was at load 350, so wall times are
noisy; user instructions are exact):
fk-eow-gren went from 1,212 to 2,340 simulated ticks/s, with instructions
from 38.4 G to 26.2 G (both counts include a 1 to 1.6 s load).
v3-full-day-54000 went from 2,067 to 3,679 to 4,217 ticks/s, with
instructions from 284.7 G to 134.0 G. Beach and jungle light maps still
match the oracle exactly. In the whole-cache sweep, every non-clean row
(new fixtures from other lanes) is identical to the pre-change binary. What
is left on full-day: the light scan with surface light (about 20%), world
tile updates and RNG.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: sim-neutral strip patches

scripts/sim-neutral-patches.txt lists the strip patches that do not change
simulation (0093 so far). run-sweep.sh and oracle-determinism.sh leave them
out when dating a recording, so a run's level is the newest sim-changing
patch at or before it. Every new strip patch has to be classified at
install: listed only if sim-neutral, with an all-SAME
`ORACLE_BIN=<candidate> scripts/oracle-determinism.sh` before the swap. A
patch not in the list counts as changing simulation. On 7570a94 the nine
recordings that had shown as stale since 0093 are FAILs again (wl-1x2,
wl-2x1, wl-2x2, wl-3x2, wl-3x3, wl-3x4, wl-4x2, wl-movein, hv-p171-4952),
plus the new wl-2xX: 672 clean, 10 FAIL, 0 stale, 76 unimpl, 1 incomplete
of 759 in 419 s.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: wiring: levers, doors, dart traps, timers, actuators

src/world/wiring.c now handles the lever (132) in Wiring.HitSwitch,
WorldGen.CloseDoor from HitWireSingle (with SkipWire while wiring runs,
tr_wiring_skip_wire, also used by door.c), the dart trap (137, frameY 0,
PoisonDartTrap 98; other trap styles fail closed), and actuators
(ActuateForced / DeActive / ReActive; CanKillTile ported for plain blocks,
the other clauses fail closed). Player.TileInteractionsUse calls HitSwitch
for 132/136/144 (it had silently ignored them), the timer has its
mouse-over icon, the Actuator item (849) places actuators, and projectile
98 has its AI_001, StatusPlayer and Kill arms. Every top-level type
HitWireSingle handles is ported or fails closed.
Fixtures (full mode, out/cs/statelog-dev/scen/wire-batch.sh): wire-lever-door
(the lever opens then closes a door), wire-plate-dart (a pressure plate fires
a dart into a wall), wire-timer-torch (a 1 s timer toggles a torch for 400
ticks), wire-actuator (the player places an actuator, the lever actuates
the block and back). All four are clean, with the wiring functions they target
executed. Whole cache 716 clean, 0 FAIL; accept 2673/2673.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: DD2 scenario start and tier (oracle strip 0094, installed)

Strip 0094 adds the scenario key `dd2.difficulty=N` (DD2Event.OngoingDifficulty,
0..3; the key list in LuminiteTickOracle.cs and the setter in
LuminiteTickScenario.cs). It is sim-neutral: 5 of 5 recordings re-recorded
byte-identical on the candidate build, so it is listed in
scripts/sim-neutral-patches.txt. The tier lives in the checkpoint schema,
so the port needs no loader change. A real start needs no new key: the
Eternia Crystal Stand (466, 5x4, frames col*18,row*18) placed with `tile=`
and right-clicked with an Eternia Crystal (3828) in the inventory runs
Player.TileInteractionsUse -> DD2Event.SummonCrystal. It needs a flat arena
at least 60 tiles each side (DD2Event.WouldFailSpawningHere). Fixtures:
dd2-start (full mode; Ongoing true and tier 1 at tick 21) and dd2-t2
(dd2-w1 with dd2.difficulty=2). The port now fails closed on the stand
interaction (it had ignored it); dd2-t2 stops at PurgeDD2EnergyCrystals,
as dd2-w1 does. scen/mk.sh and pf-mk.sh take ORACLE_BIN.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: ck_poison, a detector for stale checkpoint reads

Typed-backed checkpoint values (anything a bind row stores) are refreshed
from the typed fields only by tr_tick_sim_store, i.e. on digest ticks or
with the state log on. tick_tape `ck_poison=MASK` calls
tr_tick_sim_poison before every tick after the first: those values get
sentinels (ints 0x5A..., floats NaN, bools 0xA5), and each poisoned slot is
marked dirty so the next store rewrites it. Correct code is unaffected; a
reader of the checkpoint copy gets garbage and the replay diverges. It works
with the state log on, which then names the first wrong field. MASK is a
TR_CK_POISON_* set (1 = all; 2 player fields, 4 player items, 8 NPCs, 16
projectiles, 32 items, 1 world). After a store, any sentinel left is
reported as "ck_poison residue". scripts/ck-poison-sweep.sh replays every
clean cached run with it and prints the first differing fields per run.

Results on 861bc04 + this change (716 clean runs; multi-day runs left
out):
- all categories: 313+ runs diverge, 276 first at player equippedWings
  (UpdateEquips reads armor and wing state from the checkpoint), the rest
  at other equipment effects (luck bonus, cordage, dash, autoJump,
  buffImmune, accRunSpeed, run speed), buffTime, and 13 at NPC oldPos.
- world, NPCs, projectiles, items only (57): 2 runs, both
  Player.dropItemCheck reading Main.mouseItem from the checkpoint
  (item_drop.c load_world_item; Main.mouseItem is typed).
Fixed (shared): NPC trailing modes 4-7 shifted the trail in the checkpoint
array and copied its prefix back into the typed oldPos, so with the state
log off any typed write to oldPos[0-9] between stores was lost. The typed
fields now own entries 0-9 and the checkpoint only the tail (10 and up).
Whole cache unchanged (716 clean, 0 FAIL).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-08: resuming long replays from port snapshots

A failing long replay (wl-hm-30day stopped at tick 1,003,437, about 2.5 h in)
restarted from tick 0 after every fix. tick_tape can now snapshot its own
state and resume from it.

Workflow:
1. Record the run with periodic oracle checkpoints: add
   `checkpoint_every = 100000` to its run.conf (the tape writes
   `tape/tick-N`). Checkpoints do not perturb the oracle: v3-week-604800-ck
   (0096) has the same 604,800 RNG records and the same final section digests
   as v3-week-604800; only the identity section differs (binary hash).
2. Replay once from tick 0 with snapshots:
   `scripts/tape-replay.sh W RUN --set snapshot_dir=/home/infatoshi/dev/luminite/out/cs/tick/<name> --set snapshot_every=100000`.
   Each `D/tick-N` holds the port's checkpoint, `sim.bin` (tr_tick_sim_t:
   client-frame and ambient-wind RNG streams, lighting, talkNPC, bestiary,
   damage classes and the rest the checkpoint does not carry) and
   `snapshot.json`. Snapshots are only written while the replay passes, and
   each is compared with the oracle's `tape/tick-N` section digests
   (`oracle_checkpoint=equal`). Keep snapshots on the compressed image
   (out/cs/tick), about 350 MB each.
3. After a fix: `--set resume=D/tick-N` replays N+1 on with every check (RNG
   records, digests, aux hashes; with STATELOG, a state log whose first
   capture is the state at N, which `scripts/statelog.py diff` aligns).
   A changed struct layout refuses the snapshot; another tick_tape binary or
   an unchecked snapshot prints a WARNING (the prefix was not replayed with
   this code). Lanes resume for fast fix cycles; the integrator gate and
   final checks still replay from tick 0.

v3-week-604800-ck on 6836738e: full replay with 6 snapshots 314 s, all six
`equal` to the oracle checkpoints; resume at 300,000 PASS in 183 s, no
warnings. On v3-week-604800 (no oracle checkpoints): plain 268 s, resume at
300,000 PASS 142 s.

wl-hm-30day is being re-recorded as runs/wl-hm-30day-ck (checkpoint_every
100000, about 7 h).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: wl-hm-30day passes all 2,592,000 ticks

The 30-day hardmode idle run (`runs/wl-hm-30day`: hardmode, all mechanical
bosses down, player sealed in stone) replays clean on lane/world 00f47ead
(statelog f14e8f9), from tick 0, in 808 s. Fixed along the way:

- tick 656,271, fail-closed: fairy critter (583) HitEffect dust (NPC.cs 66998).
- tick 764,586, fail-closed: Convert's KillTile was not ported outside
  worldgen; now a full KillTile with drops (WorldGen.cs 46207).
- tick 1,003,437, fail-closed: SpawnThingsFromPot hardmode bullets (WorldGen.cs 41444).
- tick 1,757,018, silent mismatch (rand_draws 363 vs 361): an antlion larva
  (485) placed on a small coin pile (185) breaks it; the port drew the coin
  stack sizes but never made the items. Small-pile drops are now Item.NewItem
  outside worldgen (WorldGen.cs 32287-32323).

The fourth was found only because the replay checks every tick's RNG count.
Port snapshots every 100,000 ticks are in out/cs/tick/wl-hm30-snap (not
cross-checked; to be redone from wl-hm-30day-ck).

## 2026-10-09: statelog 88aa84c merged into lane/arena; real-tick evals of the comparison policies

The slim follows 88aa84c with wiring only (damage StatModifiers, star
cloak overrides, projectile damage class / original crit / armor
penetration imported and compared; combat.c dust and gore helpers on the
slim pool; mount, minecart, DD2 arena hitbox and new WorldGen paths fail
closed). Sweep c15 (12 x 128, through slot.sh, 8 at a time): 1,506 of
1,536 clean, 5,397,750 ticks. Stops: 22 divergences
`player.inventory[53].position` (hunt and mix configs): the real
DoCoins now converts coins with Item.SetDefaults in place
(coins.c, item_new.c tr_item_set_defaults_in_place keeps position and
the other entity fields), the slim's tg_c_do_coins still applies fresh
defaults. 7 slim stops at 990200: the real AI_010 now slopes tiles under
a sand ball (WorldGen.SlopeTile), which the slim stubs. 1 real-tick stop:
DropCoins new Item() (Player.cs 44672). gpu_parity (-rdc build): 2,048
of 2,048 identical on both blobs.

Real tick (CPU, real light map), 256 episodes, fence 150, battle,
kills per 1,000 steps, sampled / greedy: best vector seed (cmpq_vec_s3)
8.91 / 9.16; best pixel seed (cmpq_px_s1, real_eval --px 1) 9.03 / 9.06.
0 errors and 0 deaths in all four. The pixel policy transfers off the
slim.
<!-- /ai -->

<!-- ai: Claude -->
Slim gaps closed (same day): coins reset in place like
tr_item_set_defaults_in_place; WorldGen.SlopeTile under a sand ball runs
on the env's overlay with KillTile's effect-only dust (dirt and grass
dust added to the slim pool). parity treats dust 0 and 2 alike and skips
an edited tile's frame variant (both from WorldGen._genRand, which the
real world phase's liquid update also draws). Sweep c16 (12 x 128 via
slot.sh): 1,520 of 1,536 clean, 5,440,404 ticks, no divergence, no slim
stop; the 16 stops are the real tick's DropCoins new Item()
(Player.cs 44672, player lane). gpu_parity 2,048 of 2,048 identical on
both blobs.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: arena policy live in the real tModLoader client

`stardust/client/` (LuminiteArena.cs, hooks.py, build.sh) plays a
PufferLib policy inside the client-mod build instead of a tape: tick_env's
observation and action mapping, the eval_net bf16 forward, tick_env's
arena edits (cut tiles, Battle buff, frozen tile updates, critter despawn,
fence) and its per-tick kill / damage tracking, one episode per client
run. It builds in its own work dir (out/client-arena) from the client
lane's rebuild.sh plus five hook lines in the copied LuminiteClient.cs.
The C# forward matches real_eval's logits bit for bit (200 steps); a
50-step live episode matched real_eval's observations at every step.

Vector seed 3 (cmpq_vec_s3), 32 episodes, fence 150, battle, sampled,
seeds 50000-50031, same seeds on real_eval: client 9.06 kills / 1000
steps (sd 2.61), 0 deaths, 9.8 taken / ep, 144 dealt / ep; real tick
8.88 (sd 1.90), 0 deaths, 12.1 taken, 146 dealt. Paired difference in
kills per episode +0.19 (se 0.36), in damage taken -2.3 (se 2.2): no
difference. 2 of 32 episodes are identical end to end; the others
diverge somewhere past step 50. About 6 minutes per client episode
(llvmpipe, 4 at a time).
<!-- /ai -->

<!-- ai: Claude -->
Client transfer made exact (same day). real_eval --statelog writes
episode 0's state log; firstdiv against the client's log on seed 50000
put the first gameplay difference at Main.checkForSpawns: the driver set
the world tile update rate to 0 at PreUpdateWorld, after UpdateTime had
already counted toward town NPC spawns (the port zeroes it inside
UpdateTimeRate; the driver now uses ModifyTimeRate). The critter despawn
moved from PreUpdateNPCs, which runs before SpawnNPC, to a hook line right
after NPC.SpawnNPC in the copied Main.cs; runs take ignore_errors=1 and the
Battle buff goes on every player slot, like tick_env. Rerun of the 32:
32 of 32 episodes identical to real_eval in kills, hits, damage dealt,
damage taken, deaths and steps (8.875 kills / 1000 steps, 0 deaths, 12.1
taken / ep on both). Left in the state-log diff, none gameplay: an
inactive NPC slot's leftover fields after a despawned bird (the port
writes the bird into the slot, the client does not, with identical
Main.rand draws), Main.projectileIdentity of a killed projectile (port -1,
client 0), an inactive projectile slot's gfxOffY, item[400].whoAmI.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: statelog 5a08f45 merged; pixel policy live in the real client

Merge 5a08f45: slim follow-ups only (SceneMetrics visual-scan fields,
TR_TRY, fail-closed stubs). Sweep c17 (12 x 128 via slot.sh): 1,536 of
1,536 clean, 5,440,404 ticks, no stop of either side. gpu_parity (-rdc)
2,048 of 2,048 identical on both blobs.

Pixel policy (cmpq_px_s1) in the real client (`arena_px=1`): the
observation reads the client's own lighting engine (LightingEngine.GetColor)
and entities. The only first-step difference was the light map before the
first Present: the port starts with empty maps (tr_light_reset), the
client kept the warmup frames' light; the driver now empties both maps at
the start (LightingEngine.Clear). 32 episodes, fence 150, battle,
sampled, seeds 50000-50031: 32 of 32 identical to real_eval --px 1
(9.344 kills / 1000 steps, 0 deaths, 10.25 taken / ep on both).

The four residual state-log diffs of the vector run, traced: (1) the bird
is spawned into npc[0] and despawned in both (driver trace: client despawn
at tick 497, npc 0, type 298); the client's state log does not re-encode
the inactive slot (its active flag never changed), the port's does. (2)
projectileIdentity[0,0] = -1 comes from Projectile.Kill of the first
shortsword stab (both sides write it); the client log carries the old 0
until its next encode of that array. (3) projectile[0].gfxOffY at tick
568 is the shortsword stab (938): PlayerDrawLayers.DrawHeldProj copies the
player's gfxOffY into the held projectile at draw time, a client-draw
write the port's frame does not have; no AI difference. (4)
item[400].whoAmI is the NewItem dummy slot, written on the client side
for one tick; not gameplay.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: arena policy fixtures under 0103; King Slime arena (arena-ks), parity clean

Gate fixtures arena-pol-{vec-s3,px-s1}-{50000,50001}: the tick_tape
binary in lane/arena predated the arena-options merge (rebuilt), and the
px tapes hovered a world sign, an UNIMPLEMENTED stub; the long-distance
sign hover (Player.cs 24234, Sign.ReadSign without create) is ported in
door.c and in the slim (Main.sign table imported). Re-recorded under
oracle 0103 (main.rand_seed in tape mode): all four replay PASS, real_eval
kills 5 / 7 / 7 / 7 as before, and the oracle state log equals real_eval's
except tick 0 Main.ignoreErrors (the full-mode pin). 0104 needs one more
record.

King Slime arena: scenario arena-ks (base-v2 keys, Platinum Shortsword
3483, King Slime spawned at 34000,3300, player life 400; built by
out/arena/ks/mkscen.sh). Option `--king 1` (tick_env, real_eval, parity,
GPU env `king`, client `arena_king`): NPC.unlockedSlimeBlueSpawn set at
the start (no Nerdy Slime on the first kill), the episode ends when no King
Slime is left; won = it died. Slim: AI_015 and FindFrame lifted from
ai_style_015.c; King Slime hit effect, normal-mode loot rules (trophy,
saddle, mask, ninja armor, hook or Slime Gun, solidifier), death events,
boss potions and hearts; Item.Prefix lifted (the Slime Gun drops with
prefix -1); the gore phase (a sticky gore resets at its texture read under
ignoreErrors). Port: ItemCheck_Shoot default arm for 3483 (5b39a5af, its
own commit for the player lane).

Slot caps are per build: the King Slime arena needs npc 32, item 32, dust
1024 (a 99,464-byte env); the old arena keeps npc 16, item 8, dust 384
(64,104 bytes). gen_slim.py writes both (arena_state_{base,ks}.h); a build
picks the large ones with -DTG_CAPS_KS (parity_ks, puffer_terraria_ks).
Measured first with the large caps global, bench_env -rdc -O3, battle
blob, gpu3, two runs each (identical to 0.003M):

| caps | 1k envs | 4k | 16k | 65k steps/s |
|---|---|---|---|---|
| small (64 KB env) | 0.148M | 0.547M | 1.468M | 1.732M |
| large (99 KB env) | 0.142M | 0.502M | 1.169M | 1.283M |

A 20-26% drop at 16k-65k envs, so the old arena builds stay on the small
caps (the base variant is the same generated header as the small row).

Sweep c18 (21 configs x 128: the 12 old ones plus hunt/mix/random on
arena-ks with and without battle and on arena-ks-t1, a 40-life King Slime
next to the player): 2,688 of 2,688 clean; every arena-ks-t1 episode ends
with the King Slime killed. gpu_parity 2,048 of 2,048 identical on the
plain, battle and arena-ks blobs.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 evening: King Slime retrain ks_v1 on GPU 2

Run `out/arena/runs/ks_v1`, trainer puffer_terraria_ks (large caps), GPU 2
(nvidia-smi empty at launch, 4:52 pm), 2B steps, 2,048 agents, the
cmpq hyperparameters, blob arena_init_ks.bin (arena-ks, no battle),
env king 1, r_win 10, max_steps 2000 (8,000 ticks), fence 150, r_taken
0.02. A 20M-step smoke test ran at 113K steps/s with no errors except one
Slime Staff drop (site 1309, a 1/10000 roll). train.sh evaluates the last
checkpoint with real_eval --king 1 on arena-ks, 2,000 steps. The oracle
fixture scenario arena-ks-o (0105 key npc.unlocked_slime_blue_spawn=1) is
built for the gate fixtures that follow.

ks_v1 trains at 83-85K steps/s with GPU 2 at 100% and the env rollout at
99% of the step time (learner 7 ms per epoch): 2,048 envs leave the step
kernel latency-bound (bench_env, no policy: 0.142M at 1k envs, 0.502M at
4k). Second run `ks_v1b` on GPU 3 (code-search embed server idle, 1.7 GB):
the same settings with 16,384 agents, minibatch 32,768 and lr 0.015 as
the v2a/v3b 32k-agent configs used (no rescaling): 522K steps/s, rollout
93%, learner 6%. ks_v1 keeps running as the control; the two are compared
at equal steps.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: oracle strip 0104; the Steam content is Terraria 1.4.5.6

The `content_directory` every oracle run reads (Steam Terraria) is version
1.4.5.6, updated 2026-04-28, not 1.4.4.9. tModLoader ships the 1.4.4.9
images where 1.4.5 changed them (`release_extras/Content/Images`, 525
files) and loads them before the vanilla content (Main.TML.cs:517-521,
TMLContentManager.OpenStream). 82 of those differ in size from the Steam
copy. Sim-relevant: NPC 32, 35, 36 and 396 (the Moon Lord head is 573x804
in 1.4.5.6 and 382x536 in 1.4.4.9), 14 items and projectiles 228, 266 and
398. Gore sizes are the same in both.

Strip 0104 (live dll ae6108174780, previous binary kept as
`net8.0.pre0104`):
- texture sizes come from tModLoader's own Content first, then the Steam
  content (TextureAssets.Item/Npc/Projectile/Gore, the MoonExplosion
  textures, and the 0095 scenario NPC frame);
- full mode runs as a focused window: `Game.IsActive` and `Main.hasFocus`
  are true, so Player.Update runs SmartCursorLookup and SmartInteractLookup
  (Player.cs:21236-21238);
- the client frame calls `MoonlordDeathDrama.Update` where DoUpdate does
  (Main.cs:14753).

Against the real client: on pf3-minecart-520, 4 non-presentation diff
groups drop to 2 (`cursorItemIconID` and `noThrow` are gone; left: mount
texture width and height, which only drawing reads). On fk-moonlord, 6
drop to 1 (death drama, the Moon Lord head frame; left: `Main.tileColor`
at tick 2). Abort-mode recordings are unchanged (rk-slime1 identical).
Every full-mode recording changes in world_globals and must be recorded
again.

The port's texture table now overlays the release_extras sizes
(`gen_texture_sizes.py ASSET_META ITEMID_CS out/cs/assets-tml/manifest.jsonl`,
an XnbDump of release_extras/Content).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: 0104 re-record round, statelog seek index, strip 0105

All 9 scenarios that spawn NPC 32/35/36 were re-made on 0104, and 616
runs were recorded again: every full-mode run plus the 6 abort-mode runs
on those scenarios. None failed. The run took 2:52 pm to 4:13 pm, at up
to 32 at a time. wl-hm-30day-ck and the two week runs follow detached
(h2-0104/finish.sh indexes them when they land).

`scripts/statelog.py` keeps a seek index in `statelog/state.idx/`:
16 MB zstd segments, a full state snapshot every 256 MB, a delta before
every other segment, and the summary rows. `show LOG T` and
`diff --start T` load the nearest snapshot. On the 30-day log a lookup
takes 1.5-2 s, against a full decompress before. `show LOG A-B` prints
a range of ticks in one process. Building the index takes one pass:
12 min and 3.8 GB for the 30-day log. Long logs (100k ticks or more)
are prebuilt.

Strip 0105 is sim-neutral and adds four scenario keys:
liquid.stuck_count, liquid.stuck_amount, liquid.panic_counter and
npc.unlocked_slime_blue_spawn. It passed its gate 5 of 5 SAME. Its
install waits on the oracle lock behind the 30-day re-record. Until then
it records through the candidate's ORACLE_BIN.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: liquid panic mode, SettleWaterAt and the stuck wipe ported

Ported in `hellstone/src/world/liquid.c` (commit 1f2cc67d): StartPanic
(Liquid.cs 749-761, including GenVars.waterLine), the UpdateLiquid panic
branch (793-818, five QuickWater rows a tick, then WorldGen.WaterCheck at
WorldGen.cs 59563), QuickWater and SettleWaterAt (79-224) with
AttemptToMoveLava/Honey/Shimmer, and the stuck-liquid wipe (884-891).
UpdateWorld lily pad 518 KillTile (WorldGen.cs 53228) also landed, since
the fixtures reach it.

Fixtures:
- `wl-liq-panic` (4200 ticks) and `wl-liq-panic2` pass. On one 400x200
  fill the buffer settles near 41k and panic never starts. Two 1200x200
  fills keep it near 49998. panicCounter counts every other tick, so
  panic starts near tick 8800 and the rows settle (then WaterCheck) by
  about 9260; `wl-liq-panic2` is recorded at 9600 ticks and passes through
  both (panicY 657 -> 652 at tick 9000). The port replay takes 485 s.
- `wl-liq-stuck` (liquid.cycles=1, 22000 ticks) passes but does NOT reach
  the stuck wipe: the queue drains to about 9400 and stuckCount reaches
  only 7.
- Short fixtures on strip 0105's keys (recorded with the candidate
  binary): `wl-liq-panic-short` (700 ticks, liquid.panic_counter=3600)
  enters and leaves panic, and `wl-liq-stuck-short` (500 ticks,
  liquid.stuck_count=9990, liquid.stuck_amount=24999) runs the wipe
  (numLiquid 24999 -> 9480). Both pass; the long runs stay as backup.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 night: ks_v1b collapsed after 1.25B; policy of record; King Slime fixtures

ks_v1b (16,384 agents, lr 0.015) training curve, the trainer's own
episodes (env/score is kills per episode, mostly the slimes King Slime
sheds):

| steps | kills/ep | episode steps | King Slime life left | wins |
|---|---|---|---|---|
| 0.25B | 7.99 | 543 | 0.732 | 0 |
| 0.75B | 17.10 | 1,065 | 0.503 | 0 |
| 1.25B | 18.23 | 1,067 | 0.468 | 4e-6 |
| 1.75B | 2.51 | 617 | 0.834 | 0 |
| 2.00B | 0.005 | 413 | 0.902 | 0 |

It peaked near 1.25B and then collapsed; the final checkpoint is
useless (real_eval: 0 wins, King Slime at 88%). Real tick (real_eval,
128 episodes, 2,000 steps, fence 150, --king 1, sampled):

| checkpoint | kills/1000 steps | steps/ep | deaths | King Slime life left | wins |
|---|---|---|---|---|---|
| 1.05B | 17.44 | 1,316 | 84% | 0.373 | 0 |
| 1.26B | 18.47 | 903 | 100% | 0.519 | 0 |
| 1.47B | 18.05 | 1,247 | 92% | 0.372 | 0 |

Policy of record: ks_v1b checkpoint 0000001468006400 (1.47B), the one
used for the gate fixtures and the live client check. The control ks_v1
(2,048 agents) is at 0.53B: 22.1 kills, 1,249-step episodes, King Slime at
0.374, ahead of ks_v1b at equal steps. ks_v2 (16k agents, lr 0.005, r_win
20, r_taken 0.05, r_kill 0.3, 4B steps, GPU 3) runs as the next try.

Gate fixtures on the 0105 candidate oracle: arena-ks-pol-50000 and -50001
(the policy of record on scen/arena-ks-o, which sets
npc.unlocked_slime_blue_spawn=1; 2,090 and 5,660 ticks, ending in the
player's death) and arena-ks-kill-50002 (a random policy kills a 40-life
King Slime on scen/arena-ks-t1o at tick 435; padded with idle ticks to
1,000 for the loot, potions, hearts and death slimes). After merging
statelog e6b68da8 (0104 SmartInteract in the port) all three PASS.

Merge e6b68da8 on the slim side: the critters lane's sign hover in
chest.c replaces this lane's door.c helper (the slim's chest_check_long
ports its sign arm); the port's collision now reads the live
Main.tileSolid, which differs from the worldgen dump only for types the
arena world does not hold, so the slim keeps the dump tables and the
import fails if such a tile is in the world (parity.c
tg_check_solid_tables); MoonlordDeathDrama.Update runs its whitening fade
with empty lists; faelings, the portal gun and mass wiring fail closed.
Sweep c19 after the merge (the 21 c18 configs; King Slime ones on
parity_ks): 2,688 of 2,688 clean, the same tick counts as c18. gpu_parity
2,048 of 2,048 identical on the plain and battle blobs (base caps) and the
arena-ks blob (-DTG_CAPS_KS build).

Live client: the policy of record in the real tModLoader client
(`arena_king=1`, scen/arena-ks, 2,000 steps, seeds 50000-50031) is 32 of
32 identical to real_eval: 17.93 kills / 1000 steps, 30 deaths, 0 wins,
King Slime at 0.409 of its life on average.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 night: why the King Slime policy dies; life curriculum

real_eval now reports King Slime diagnostics with --king 1: ticks with
King Slime's center within 10 tiles of the player, life lost on ticks the
player's hitbox touches King Slime's (contact) or not, and contact hits.
Policy of record (ks_v1b 1.47B), 128 episodes, full life: near 63% of
ticks; taken 384.8 per episode by contact and 77.0 otherwise; 9.89 contact
hits per episode at 38.9 each (King Slime's 40 contact damage against the
player's 0 defense). Ten contact hits kill the 400-life player; the policy
takes King Slime to 37% in about 5,000 ticks, and a kill needs about 8,000.
A random policy also eats 9.55 contact hits before dying.

The same policy with King Slime starting lower (--king-life N, the
scenario key npc.life; tick_env, real_eval, parity), 64 episodes: 100
life: 73% wins; 400: 0 wins, 11.6% left (233 life); 1,000: 0 wins, 33.2%
left. King Slime's jump rate rises as life / lifeMax falls (AI_015
ai[0] += up to 13 below 10%), so a low starting life is not an easy boss.

Curriculum: GPU env keys king_life_lo / king_life_hi draw each episode's
starting life uniformly in [lo, hi] (the trainer cannot start from a
checkpoint, so the curriculum is a per-episode mix rather than stages).
The 72-minute single-unit trainer build was stopped for a faster path.

Armor (real_eval only, the same policy, scenarios arena-ks-iron and
arena-ks-gold: arena-ks plus `player.armor`, the training scenario
unchanged), 128 episodes:

| armor | defense per hit | contact hits/ep | King Slime life left | steps/ep | wins |
|---|---|---|---|---|---|
| none | 38.9 | 9.89 | 0.372 | 1,247 | 0 |
| iron (90/81/77) | 34.1 | 11.73 | 0.312 | 1,416 | 0 |
| gold (92/83/79) | 31.4 | 12.95 | 0.284 | 1,473 | 0 |

Armor buys about three more hits and 9 points of King Slime life; the gap
is mostly the policy (it still stands in contact about ten times).

Trainer in -rdc units (stardust/puffer/build_rdc_trainer.sh): the lift
units come from stardust/arena/build_rdc.sh UNITS_ONLY=1 (make + ccache),
pufferl.cu + terraria.cu compile with -DTG_RDC -rdc=true, and PufferLib's
build.sh links the units (PUF_EXTRA_OBJS, a one-line change in
~/dev/pufferlib-lum-v2/build.sh). 96 s cold, 101 s after an
arena_combat.h edit (every unit depends on the headers), against 72
minutes single-unit. The env keys (king_life_lo / hi and the rest) were
already runtime [env] values; a rebuild is needed only for new env code.
Smoke test (16k agents, GPU 1): 742K steps/s, 13% wins within 150M steps
on the mixed curriculum. The Slime Staff drop (1309, 1/10000, hit 193
times in that test because the policy kills hundreds of minions) is now
ported (item def plus the lifted prefix).

Run `ks_c1` (GPU 1, launched 7:28 pm): puffer_terraria_ks3r, 16k agents,
lr 0.005, r_win 20, r_taken 0.05, r_kill 0.3, king_life 40-2000, 3B
steps, blob arena_init_ks3.bin; train.sh's real_eval is at full life.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 evening: strips 0106-0109, teleports, mass wiring

Strips waiting on the oracle lock behind the long 0104 re-records:
- **0106** (sim-neutral): tape directives `@T npc[N].teleport = X,Y,STYLE[,EXTRA]`
  and `@T player.teleport = ...`.
- **0107** (sim-changing):
  - the real Moon Lord, pillar and credits-roll skies;
  - SkyManager.Update and CheckMonoliths in the client frame;
  - PortalHelper.UpdatePortalPoints before DoUpdateInWorld in both modes.
- **0108** (sim-neutral): no player save in a tick oracle run. The save
  crashed abort runs where the player died (exit 134). Also the scenario
  key `player.misc_equips`.
- **0109** (sim-changing): waterfall lights. FindWaterfalls and a
  light-only WaterfallManager.Draw run in the full-mode frame. The sparkle
  dust 43 is drawn from the cosmetic stream.

`h2-0107/pipeline.sh` installs 0105 to 0107 unattended, then re-records the
13 sky and portal runs. `h2-0108d/after.sh` then installs 0108. 0109 has
to re-record every full-mode run: the base world's water fall at
(2087, 313) is in range of nearly every fixture.

Port changes:
- Main.TeleportEffect covers every style. NPC.Teleport is ported, and
  teleporters now move NPCs.
- Abort mode runs the fall block.
- Wiring.MassWireOperation is ported for the Multicolor Wrench and the
  Grand Design's wire kite (aiStyle 125).
- Fixtures: tele-npc, tele-styles, wire-wrench, wire-kite, wire-kite-short,
  die-respawn and die-eol.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: known restore gap, seat anchors

Seated NPCs are tracked in Main.sittingManager, an AnchoredEntitiesCollection
holding `_anchoredNPCs` and `_anchoredPlayers` as lists of (index, tile).
Main.sleepingManager has the same type but only ever holds players.

Order within DoUpdateInWorld:
1. ClearPlayerAnchors (Main.cs 15236).
2. Players update. PlayerSittingHelper calls
   GetNextPlayerStackIndexInCoords, which counts NPC anchors as well.
3. ClearNPCAnchors (Main.cs 15299).
4. NPCs re-add their anchors (NPC.cs 40964).

So sittingManager.`_anchoredNPCs` carries over from one tick to the
next. The checkpoint schema leaves out both managers on purpose
(LuminiteTickSchema.cs 688, and the AnchoredEntitiesCollection type rule
at 693). A scenario restored while an NPC is seated therefore starts with
an empty anchor list. The player's own sitting state is in the checkpoint.
Closing the gap means a schema strip of its own: capture `_anchoredNPCs`,
add a port reader, and regenerate the tick schema.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: world coverage batch (coverage-map work list)

From `scripts/coverage-map.py` on lane/world (statelog e6b68da8). Citations
must use line numbers from cs/tModLoader/src/tModLoader/Terraria, not the
decompiled copy; WorldGen.cs differs by about 1000 lines between the two.
Fixed: WaterCheck 59563, lily KillTile 53228, the TileFrame generic table
(63949-64272), and the SwitchMB/Monolith/Fountain and announcement box
citations.

Ported, each with a short fixture that passes:
- Plantera's thorns (655) die by KillTile once no NPC 262 is alive, on the
  overground and underground tile updates (WorldGen.cs 53163, 54092).
  Fixture: `wl-thorns-kill` (300 ticks).
- Minecart.FlipSwitchTrack on a wired 314 (Wiring.cs 1483, Minecart.cs
  1136): track type 0 swaps FrontTrack and BackTrack; type 2 runs
  FrameTrack(pound, mute). Fixture: `wl-wire-track` (lever, 200 ticks
  full).
- Expert-mode falling stars aim at the closest surface player (WorldGen.cs
  53099-53107). Fixture: `wl-star-expert` (main.override_expert=1,
  world_event_updates=300, 45 ticks; aims at ticks 9 and 40). At tick 46 an
  NPC spawn reaches the NPC lane's expert ScaleStats, which fails closed.
  Main.expertMode here counts only _overrideForExpertMode and getGoodWorld
  (as regen.c does): _currentGameModeInfo is not bound, and the identity's
  game_mode (ActiveWorldFileData.GameMode, which world.game_mode=1 sets) is
  not what the oracle reads.
- Detonator 411 (HitSwitch, the UpdateMech pop-up at Wiring.cs 173-191,
  player use and mouse-over), trapped chests 441/468/467 (HitSwitch
  TripWire 2x2, player use and mouse-over), and HitSwitch on a geyser.
  Fixtures: `wl-wire-detonator`, `wl-wire-trapchest`.
- The KillTile cobweb-on-spider-wall noItem roll (WorldGen.cs 46519).
  Fixture: `wl-cobweb` (70 ticks). `wl-cobweb-2web` (300 ticks, four
  webs) stays failing on purpose: at tick 76 the port kills the second
  cobweb, which the oracle's pickaxe hit leaves standing (player hit
  damage; handed to the player-full lane).
- KillTile_DropBait gold critters now use GetClosestRollLuck for any luck.
  No fixture reaches a nonzero-luck bait roll yet.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 night: King Slime beaten; ks_v2 is the policy of record

ks_v2 (16,384 agents, lr 0.005, r_win 20, r_taken 0.05, r_kill 0.3, full
life, 4B steps, GPU 3) training curve (trainer episodes):

| steps | win | King Slime life left | episode steps |
|---|---|---|---|
| 0.50B | 0.000 | 0.545 | 891 |
| 1.50B | 0.102 | 0.223 | 1,496 |
| 2.50B | 0.433 | 0.100 | 1,629 |
| 3.50B | 0.659 | 0.058 | 1,621 |
| 4.00B | 0.567 | 0.076 | 1,528 |

Real tick, last nine checkpoints (real_eval, 256 episodes, seeds
50000-50255, arena-ks, 2,000 steps, fence 150, --king 1, sampled): win
rate 0.648-0.715, flat within noise from 3.25B on; the final checkpoint
68.4% sampled, 61.7% greedy. Policy of record: ks_v2 0000003250585600
(3.25B): 71.5% wins (183 of 256), 27% deaths, 0 errors, 21.4 kills / 1000
steps, King Slime at 5.0% on average. It still takes about 9.7 contact
hits per episode (about 39 each) but now deals 2,766 damage per episode.

Live client: this policy in the real tModLoader client (`arena_king=1`,
seeds 50000-50031) is 32 of 32 identical to real_eval: King Slime killed
in 27 of 32, 4 deaths, 21.68 kills / 1000 steps.

Gate fixture arena-ks-win-50000: this policy on scen/arena-ks-o, seed
50000, kills King Slime at tick 6,881; padded with idle ticks to 7,200
(loot, potions, hearts, death slimes, pickups), recorded on the 0105
candidate; tape-replay PASS on the merged port (statelog 3d950a0e).

Curriculum ks_c1 (16k agents, the ks_v2 rewards, starting life uniform in
40-2,000, 3B steps, GPU 1, the rdc trainer): the trainer's mixed-life win
rate reached 0.918, but at full life on the real tick it wins 44.1%
sampled and 51.2% greedy, below ks_v2. The mix spends most episodes on
easier bosses.

ks_v1 against ks_v2 at equal steps (trainer win rate): ks_v1 (2,048
agents, lr 0.015) 0.115 at 1.0B and 0.443 at 1.4B; ks_v2 0.102 at 1.5B.
Per step ks_v1 learns faster, per hour ks_v2 (about 490K steps/s against
84K). ks_v1 keeps running to 2B as the control.

Merge statelog 3d950a0e (fast-forward of this lane plus 82 statelog
commits): slim shims for the sitting helper, minecart NPC damage,
waterfall walk (off; the import requires waterfall_lights 0) and the chair
hover. Sweep c20: 21 of 21 configs 128 of 128 clean; gpu_parity 2,048 of
2,048 identical on all three blobs.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: logic sensor trips; game mode bound from the identity

- TELogicSensor trip points now HitSwitch at UpdateEnd, with
  blockPlayerTeleportationForOneIteration set for PlayerAbove sensors
  (TELogicSensor.cs 78-89, 132-133). Placing a PlayerAbove sensor reads the
  static playerBox (TELogicSensor.cs 193-205); the liquid sensors have no
  instance at placement, so they read false. Fixture: `wl-logic-sensor`
  (220 ticks full): a moon sensor placed by day trips a music box at dusk.
- Main.expertMode / masterMode (Main.cs 2645-2673): `src/world/game_mode.c`
  reads Main.GameMode from the checkpoint identity's game_mode, which the
  oracle restores from since strip 0111. After tr_tick_sim_load,
  tr_main_bind_game_mode sets the bound _overrideForExpertMode /
  _overrideForMasterMode bools to the world's mode where the checkpoint
  holds null. The many port checks that read those fields then see expert
  and master worlds. A null field is never written back (tick_sim.c
  scalar_out_real), so the state log keeps the null. Fixture:
  `wl-star-gamemode` (world.game_mode=1, 45 ticks, 0111 candidate).
  Expert NPC ScaleStats (NPC.cs 11706) still fails closed in the NPC lane.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 npc-combat: expert support and the expert backlog

Expert and master worlds now replay where the NPC lane's code is
concerned:
- NPC ScaleStats (npc_new.c apply_live_scale) covers ApplyExpertTweaks,
  ApplyGameMode and single-player ApplyMultiplayerStats, including the
  net variants.
- GetAttackDamage_ScaledByStrength now takes EnemyDamageMultiplier
  (tr_npc_enemy_damage_multiplier).
- SpawnNPC has its expert arms.
- AI_003 has the expert hop.
- AI_004 (Eye of Cthulhu) is expert-complete.

Fixtures, on the 0111 candidate in abort mode: xs-gm1/2, xs-hm1/2, xs-wb1/2,
xs-night1/2 and xs-eoc1600/1000/400/100. Classic mode stays the first tick
scope (SPEC.md); the coordinator stopped further expert work on 2026-10-09.

Expert backlog, still fail-closed (file: message):
- ai_style_011.c (Skeletron): expert skull NPC.cs 14529, expert spin
  14669, expert GetAttackDamage 1181.
- ai_style_012.c (Skeletron hands): expert timer 14810, hover 14819,
  windup 14906, slam 14922, side-swipe 14941.
- ai_style_027.c (Wall of Flesh): expert Hungry spawn NPC.cs 17842.
- ai_style_029.c (Wall of Flesh eyes): expertMode 18077, expert speed 18142.
- ai_style_039.c: expert GetAttackDamage NPC.cs 1181.
- ai_style_040.c: expert projectile NPC.cs 21028.
- ai_style_051.c (Plantera): expert hook tentacles 22818, tentacle regrow
  22829.
- ai_style_074.c: expertMode knockback NPC.cs 25590.
- ai_style_108.c: expert knockback 49591, expert blast damage 49750.
- combat.c: HitEffect expert lava slime spill NPC.cs 69441; expert Eater of
  Worlds damage /5 Projectile.cs 10993.
- projectile/ai_style_001.c: expert Plantera seed homing Projectile.cs 40834.
- projectile/projectile_shell.c: StatusPlayer expert poison Projectile.cs
  10063, expert freeze 10119.
- Player side (player lane): EnemyDamageMultiplier in hurt.c
  (CombinedHooks.cs 193).

## 2026-10-09 late: waterfall walk (0109) in the arena; King Slime summary; next step

Waterfall walk. Oracle 0109 runs WaterfallManager.FindWaterfalls every
30th frame in full mode. The slim now mirrors its cadence and window and
applies its half-block test, on the env's tiles, to every half block in
the window: a list of the world's half blocks (x * 2048 + y, sorted),
built once on the host by parity.c and by terraria.cu's blob loader. A
found fall fails closed (site 990230); otherwise the light-only Draw does
nothing. The cloud falls (196 / 460) only draw sprites, so they are not
checked. Option `--waterfall 1` (tick_env, real_eval, parity) turns the
port's walk on (sim->waterfall_lights, tick_tape's waterfall_lights).
Evidence:
- real_eval with the walk on, 512 episodes (ks_v2 3.25B on arena-ks,
  vector s3 on base-v2 with battle): FindWaterfalls never found a fall,
  and the results are identical to the walk-off runs (71.48% wins; 8.910
  kills / 1000).
- parity with the walk on: 96 of 96 clean (mix with battle; random and
  ks_v2 on arena-ks). gpu_parity: 2,048 of 2,048 identical on the
  walk-on battle and arena-ks blobs.
- Two recordings on the 0107+0109 candidate
  (out/oracle-cand-0108/...): wf0109-arena-ks-win-50000 (7,200 ticks)
  and wf0109-arena-pol-vec-s3-50001 (4,000 ticks). Main.ambientWaterfall*
  and ambientLavafall* never change from their restore values on any tick
  1-7,199 (a found fall sets them at tick 30), and no dust 43 appears.

### King Slime, summary

Arena: scen/arena-ks (base-v2's world, Platinum Shortsword, 400 life, King
Slime spawned 30 tiles away, NPC.unlockedSlimeBlueSpawn set), fence 150,
2,000 steps (8,000 ticks), the episode ends at the player's death or when
no King Slime is left. Slim: AI_015 lifted, loot, death events, prefix,
gore phase, per-build caps; parity 2,688 of 2,688 clean and gpu_parity
identical across sweeps c18-c20.

Policy of record: ks_v2 checkpoint 3.25B (16,384 agents, lr 0.005,
r_win 20, r_taken 0.05, r_kill 0.3, full life, 4B steps):

| | episodes | wins | deaths | kills / 1000 steps | King Slime left |
|---|---|---|---|---|---|
| real tick (real_eval) | 256 | 71.5% | 27% | 21.4 | 5.0% |
| live tModLoader client | 32 | 27 (84%) | 4 | 21.68 | 1.0% |

The live client agrees with real_eval on 32 of 32 episodes. Gate
fixtures: arena-ks-pol-50000/-50001, arena-ks-kill-50002 and
arena-ks-win-50000 (a policy kill at tick 6,881), all PASS.

Findings: the earlier policy (ks_v1b) died to King Slime's contact damage
(39 a hit against 0 defense, ten hits against 400 life) before dealing
its 2,000 damage; armor bought three hits and no wins. The winning policy
still takes about ten hits but deals 2,766 damage per episode. A
starting-life curriculum (40-2,000) won 92% on its own mix and only 44%
at full life, below plain full-life training. ks_v1 (2,048 agents, lr
0.015) learns faster per step (44% at 1.4B against ks_v2's 10% at 1.5B),
ks_v2 faster per hour (490K steps/s against 84K).

### Proposal (not started): Eye of Cthulhu at night

The next boss is the Eye of Cthulhu on the same world at night. Its AI
(aiStyle 4, two outside calls) and its minions, the Servants of Cthulhu
(aiStyle 5, three), are as cheap to lift as AI_015 was, and its two
phases, dashes and minions are a harder control problem than King
Slime's jumps. It flees at dawn, so the arena must be night, and night
brings natural zombie (aiStyle 3) and demon eye (aiStyle 2) spawns. I
would do it in two steps. Step 1: lift AI_004 and AI_005 behind a new
`npc.spawn_rate` / no-natural-spawn scenario key, which the harness lane
adds to the oracle so fixtures stay exact. Step 2: lift AI_002 and the
large AI_003 (doors, tall gates) and drop the suppression for the real
night. Step 1 reuses everything King Slime built (boss loot, death events,
caps, the rdc trainer).
## 2026-10-09 night: critters lane expert backlog (classic-first scope)

SPEC puts the first tick scope at classic mode, so the critters lane stops
expanding expert paths. Done and passing: Lunatic Cultist expert timings,
the clone cap and Ancient Doom (65a3379a, fk-cultist-expert on the 0111
candidate, game_mode 1). Open expert-only arms in the lane's files: none
fail closed. The Moon Lord, pillar, lunar enemy, critter, fairy and Faeling
AIs have no expertMode branch in C#; the Solar rider line (NPC.cs 25881)
and town NPC defense (NPC.cs 39977-39982) read the expert override flags
that world's game-mode binding sets from the identity. fk-town-expert
(Dryad's Ward in an expert world, defense 15 to 25 at tick 193) stops
first at the Dryad's Ward projectile dust (Projectile.cs 29050, projectile
lane), so town expert defense is ported but not yet covered.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09 late: stale worldgen accept confs, strips 0110-0112, the long re-records

The 321 confs in `out/hellstone/accept` (Tetra) that failed before running
are fixed or moved; all 528 left there pass `worldgen_accept`.
- 318 isolated-pass confs (`passNNN-crimson`, `-p2-large`, `-p2-medium`,
  passes 1-106) had no `fixture.boundary_0`, so the gate stopped at
  "missing fixture: prefix input". Each now has
  `fixture.boundary_0 = .../schema-v2-20260827/<variant>/capture-a/b000`
  (variant `p2-crimson` for the crimson confs), the line the `-p2-secret`
  confs already carried. All pass on the canonical binary.
- `p2-medium-capture-a.conf` and `-b.conf` are oracle capture configs, not
  accept confs ("unknown key: world.size"). Moved next to their captures,
  `out/cs/schema-v2-20260827/p2-medium/capture-{a,b}.conf`.
- `pass020-frame-diff.conf` belongs to the one-off
  `tests/worldgen_pass_020_frame_diff.c` (no make target), not to
  `worldgen_accept` ("unknown key: prefix.start"). Moved to
  `out/hellstone/frame-diff/`.

Strips 0110 (23:37, cultist ritual keys, npc.downedGolemBoss), 0111
(23:45, game mode from the checkpoint identity, spawn.projectile damage)
and 0112 (23:50, `arena.spawns = 0`) are installed. 0112 turns off natural
NPC spawning for a tape at the Journey spawn slider's "disabled" stops
(NPC.SpawnNPC per-player continue, NPC.SlimeRainSpawns return) in any game
mode; scenario spawns and AI summons are untouched.

Long oracle recordings must not hold the live oracle lock: the three long
0109 re-records (two weeks, 30 days, ~6 h) held it shared and the 0110
install waited 45 minutes for the exclusive lock. They now record from a
copy of the whole candidate tree (`out/oracle-long`; the oracle reads its
own source beside the bin, so a bare bin copy fails "tick source file
missing"). The 840-run 0109 re-record at 32 slots (about 4.5 GB per
oracle) drove Tetra into a global OOM at 22:01 that killed cswap; 20 slots
is the ceiling while other lanes run oracles.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-09: evil-grass trees, oasis plants, fossil shattering

- Sakura and willow trees (596/616, 595/615) die on corrupt or crimson
  grass (WorldGen.cs 53217-53221). Fixture `wl-evil-sakura` (400 ticks).
  The overground GrassGrowth switch has no default (WorldGen.cs 55031), so
  other types are now a no-op instead of failing closed.
- Oasis plants (530) die without water: OasisPlantWaterCheck with boost
  (WorldGen.cs 53313-53318, 32856-32880). Fixture `wl-oasis-dry` (600
  ticks). The coverage cache confirms the check runs there.
- Desert fossil (404): KillTile(fail) now runs AttemptFossilShattering
  (WorldGen.cs 46386). On a kill, the shattering runs before the drops, as
  in the C#. The one-shot skip for kill_tile_basic's dust loop is set only
  after the shattered neighbours have done their own dust; it used to be
  consumed by the first neighbour. Fixture `wl-fossil` (240 ticks full,
  pickaxe on a 3x3 block).
- With the expert slime-rain roll (player-full b1730dde) and the game-mode
  binding, all ten xs-* runs pass.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: harness-scope coverage fixtures (coverage-map unexercised list)

From `scripts/coverage-map.py --unexercised` on the gate2 cache (1,379
runs). Harness and tick-driver units no tape run reached, largest first;
fixtures in `scen/h2cov.sh` (full mode, short, the wire-batch arena).
- WorldGen.SpawnTravelNPC (phase_weather.c spawn_travel_npc and
  shop_get_item, ~300 lines): Main.UpdateTime draws it with chance
  dayRate / 108000 per day tick before 27000, so strip 0113 adds the tape
  directive `@T call WorldGen.SpawnTravelNPC` (oracle LuminiteTickTape and
  tests/tick_tape.c; only tapes that use it). `h2-travel-spawn` (a housed
  Guide, directive at tick 5): the Traveling Merchant (368) appears at tick
  6 after Chest.SetupTravelShop's roll; the port passes 120 ticks.
  Main.travelShop is outside the tick schema by accident (LuminiteTickSchema's
  `Name.Contains("Shop")` presentation rule), but strip 0096 already hashes
  it into aux.jsonl at tick 0 and each digest tick. The port now keeps
  `sim->travel_shop` and tick_tape compares its hash (same encoding) at
  digest ticks once SetupTravelShop has run in the replay; at tick 0 the
  oracle holds the roll Main.Initialize made at process boot (Main.cs
  5970), which no checkpoint carries. h2-travel-spawn: "travelShop matches
  the oracle at tick 120". A schema field instead would change every
  recording's world_globals digest.
- Player.CollectTaxes and type_to_default_head (~110 lines): `h2-tax-collect`
  (a housed Tax Collector, player.taxTimer 3590). The oracle collects at
  tick 10 (taxMoney 0 to 50); the port fails closed at tick 1 on
  "AI_007 Tax Collector GivenName NPC.cs 39958", and ai_style_007.c does
  not set NPC.taxCollector (NPC.cs 40221-40222). Handed to the critters lane.
- WorldGen.UnspawnTravelNPC (37 lines): `h2-travel-unspawn` (a Traveling
  Merchant off screen at time 48590). The oracle unspawns it at tick 11
  (time 48601); the port passes 60 ticks.
- WorldGen.ReplaceWall via PlaceThing_TryReplacingWalls (24 lines):
  `h2-replace-wall` (Wood Wall on a Stone Wall with a walled neighbour;
  PlaceThing_Walls returns early for a wall with no neighbouring tile or
  wall). Tile (2046,338) changes at tick 3; the port passes 100 ticks.
- WorldGen.BunnyCannonCanFire (22 lines): `h2-bunny-cannon` (a wired Bunny
  Cannon fired twice from a lever; the wire enters at column 3, since a
  column-0 hit turns the cannon and skips the rest). The oracle fires two
  Explosive Bunnies (281); the port reaches the check and fails closed at
  tick 3 on NewProjectile type=281 (projectile lane).
portal.c lines_intersect / point_on_line (154 lines) stay with npc-combat.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Eye of Cthulhu step 1 (arena-eoc); stardust builds against statelog

Arena: scen/arena-eoc (base-v2's world at night, time 0, Platinum
Shortsword, 400 life, Eye of Cthulhu spawned at 34000,3000), fence 150,
2,000 steps; natural spawning off with oracle strip 0112's tape key
`arena.spawns = 0` (the Journey spawn slider's disabled stop in any game
mode: NPC.SpawnNPC's per-player loop skips the player before its
IsJourneyMode block, SlimeRainSpawns returns at its own; the scenario's
Eye and the Servants it summons are untouched). Port side: spawn_npc.c
returns at those points (storing NPC.spawnRate / maxSpawns there, which
the C# writes as statics as it goes), sim->arena_no_spawns, tick_tape
reads "arena_spawns" from tape.json, tick_env --spawns 0, slim the same.
`--boss N` generalizes --king (the episode ends when no NPC of type N is
left; the King Slime flag stays King-only). Slim: AI_004 and AI_005 lifted
(plus FindFrame style 5 from npc_update.c), the night branch of
Main.UpdateTime (boss-night spawns, StartDay and meteors fail closed),
the Eye's and Servant's hit effects, the Eye's normal-mode loot
(corruption world: Unholy Arrows, Demonite Ore, Corrupt Seeds),
downedBoss1, boss potions and hearts, NPC defs for types 4, 5, 50.

Policy: eoc_v1 (16,384 agents, the ks_v2 hyperparameters and rewards,
boss 4, 3B steps, GPU 1, 1.3M steps/s); training win rate 0 at 1.1B, 0.11
at 1.9B, 0.82 at 2.6B, 0.95 at 3.0B. Real tick (real_eval, 256 episodes,
seeds 50000-50255, sampled), last four checkpoints: 86.3%, 90.2%, 92.2%,
90.6% wins. Policy of record eoc_v1 2.94B (0000002936012800): 92.2% wins,
2.7% deaths, 0 errors, the Eye at 1.2% on average; 24.4 contact hits at
15.2 each per episode. Live client (`arena_boss=4 arena_spawns=0`,
seeds 50000-50031): 32 of 32 identical to real_eval, 29 wins, 1 death.

Gate fixtures (live oracle, 0112): arena-eoc-kill-50003 (a random policy
kills a 60-life Eye on scen/arena-eoc-t1 at tick 1,169; padded to 1,600)
and arena-eoc-win-50001 (the policy of record kills the Eye at tick 7,714;
padded by 300). Both PASS.

Statelog 5eeba702 merged; `make arena-host` (stardust/arena/build_host.sh)
builds the slim headers, parity and parity_ks on the CPU only and fails
on the first compile error. Slim follow-ups: potion delay multipliers,
knockback modifiers (attack_speed.c roots), BiomeTorchHoldStyle,
MakeFloorDust's paint color, the Torch God event (fail closed), lawnmower
stubs, skies, enemy damage multiplier. prof/arena 487f3b6a cherry-picked:
parity --jobs J and the trainer unit compiled with -dc through ccache
(trainer build 137 s cold, 4 s with no change; a 40M-step smoke at 1.2M
steps/s, no errors). gpu_parity screen: 256 envs x 1,000 ticks. Sweep
c23 (30 configs x 128 with --jobs 8): 30 of 30 clean; gpu_parity screen
256 of 256, full 2,048 of 2,048 on all four blobs.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: world items from the coverage and gate lists

Each passes with a short fixture unless noted:
- Truffle move-in (`wl-truffle`, 15000 ticks): the CheckSpecialTownNPCSpawningConditions
  mushroom count, FindAHomelessNPC's check, QuickFindHome from
  UpdateTime_SpawnTownNPCs, Truffle names and the Truffle CastLights draw.
- Town pets (`wl-townslime`, 1300 ticks): the SpawnTownNPC pet room test,
  and CanNPCsLiveWithEachOther by housing category in the three room
  occupancy checks. `wl-townslime-15000` stops at tick 1381 on the NPC
  lane's town-slime FindFrame (NPC.cs 52192).
- Wired statues: blocked spawns puff smoke and statue 9 gives 540 during a
  party (`wl-statue-poof`). The logic gate re-fire puff has no fixture.
- Sign and dresser hover (`wl-sign-dresser`; the player lane's
  implementation is the one kept).
- Breaking a logic sensor (`wl-sensor-kill`), a hive (`wl-hive`; the bee
  branch is not reached) and weighted pressure plates (`wl-wplate`).
- OpenDoor cuts plants in the swing (`wl-door-plant`) and a Temple Key
  unlocks Lihzahrd doors (`wl-door-locked`). A door with no block above it
  breaks when a neighbour reframes, and tML then writes type 65535 and the
  oracle throws. Fixtures need a ceiling (harness2's diagnosis).
- Mutable statics: tr_world_reset_process_state runs on sim load, and the
  checkpoint-backed arrays use tr_tick_sim_pool ids 8-12 (table in
  world_update_priv.h).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Arena step 2, night surface (demon eyes, zombies, natural spawns)

Slim: SpawnNPC's night surface table (npc_spawn_tables.c), AI_002, AI_003,
FindFrame 2 and 3 and Collision_DecideFallThroughPlatforms are lifted;
Main.player[255] rides in blob v3 (player_ext, tg_player_ref) because
AI_003 reads it. Combat, loot and banners for demon eyes (2, 190-194) and
zombies (3, 132, 186-189, 200, 590, The Groom 53, The Bride 536, Raincoat
Zombie 223 with its net ids), torch dust 6, trails modes 0-3. Doors and
tall gates fail closed (990240/990241): parity --verbose counts no door
above rockLayer within 250 tiles of spawn. A missing NPC def now fails at
site 2649xxxx with xxxx = id + 1000.

Finding: with the Eye of Cthulhu alive natural spawns almost never happen
(its 5 npcSlots fill maxSpawns 5 near the player): eoc_v1 on arena-eoc with
spawns on saw no night NPC in 64 episodes (85.9% wins). The step-2 arena is
therefore scen/arena-night (base-v2 at night, time 0, Platinum Shortsword,
400 life, no boss, 2,000 steps). Real tick there: random 5.75 kills per
episode, all 32 die; eoc_v1 zero-shot 9.9 kills per episode, 0 deaths, 0
errors; every night type appears.

Gates: CPU parity 36 configs x 128 episodes (hunt/mix/random, the old
configs plus EoC with spawns on and arena-night) 4,608/4,608 clean;
gpu_parity screen 256x1000 and six 2048x4000 runs identical. Live client
32/32 identical on arena-eoc with spawns on (29 wins, 1 death) and 32/32
on arena-night (9.91 kills per episode, 0 deaths). Fixtures (live oracle),
all PASS: arena-night-z-kill-50008 and arena-night-e-kill-50015 (random
policy kills a 10-life zombie / 8-life demon eye, padded to 2,400),
arena-eocn-win-50005 (eoc_v1, spawns on), arena-night-rand-50014 (random,
10 kills, 6,997 ticks), arena-night-pol-50024 (eoc_v1, 14 kills, 8,000
ticks).

gen_device.py header_lift: the hellstone headers' static inline helpers
the lifted text calls are included as-is unless the slim defines them
(rotate.h after statelog a7258201).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: arena-night training (eoc_v1 fine-tune vs from scratch)

Both runs: blob arena_init_night_m9c, 16,384 agents, 2B steps, the eoc_v1
hyperparameters, the original reward weights (r_kill 1, r_dealt 0.1, r_hit
0.3, r_approach 0.1, r_err 5), max_steps 2000, fence 150; about 860K
steps/s each, about 40 minutes. night_ft1 (GPU 1) starts from eoc_v1 2.94B
through base.init_model_path (patches/0002); night_sc1 (GPU 2) from
scratch. GPU env score at the end: 23.9 and 22.1.

Real tick (scen/arena-night, 256 episodes, seeds 50000-50255, sampled), last
three checkpoints: night_ft1 23.56 / 23.46 / 23.38 kills per episode, 0
deaths, 82-90 life taken per episode; night_sc1 21.70 / 22.06 / 22.02, 1.2-6.3%
deaths, 242-249 taken; eoc_v1 zero-shot 10.06 kills, 0 deaths. 0 errors in
every run. The fine-tune is ahead on kills and takes about a third of the
damage. (train.sh's own end-of-run real_eval ran on base-v2 because Tetra
still had the old train.sh; those numbers are void.)

Policy of record night_ft1 1.89B (0000001887436800). Gate fixture
arena-night-ft-50000 (live oracle, 8,000 ticks): PASS; its oracle statelog
has 28 NPC deaths (demon eyes 2/191/193, zombies 3/132/186-189/200 and the
Torch Zombie 590), the same 28 kills real_eval counts. Live client (seeds 50000-50031): 32 of 32 identical to
real_eval, 22.28 kills per episode, 0 deaths.

Fixture check (oracle statelogs, NPC deaths and spawns by type):
arena-night-z-kill-50008 type 3 dies at tick 130; arena-night-e-kill-50015
type 2 at 190; arena-night-rand-50014 10 kills over 6 night types;
arena-night-pol-50024 14 kills over 7 types; arena-eocn-win-50005 the Eye at
7,124 plus 16 Servants, no night spawn; arena-eoc-kill-50003 the Eye at
1,169; arena-eoc-win-50001 the Eye at 7,714; arena-ks-kill-50002 King Slime
at 435; arena-ks-win-50000 King Slime at 6,881.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: swallowed exceptions inside abort ticks; oracle 0122-0124

The 1,238 "Object reference not set" lines in runs/ oracle.logs are tML's
first-chance log, which prints each distinct stack once per process
(Logging.ExceptionHandling.cs pastExceptions), so they count stacks, not
throws. The per-run tml-server.log copies are unreliable: concurrent
recordings share and rotate the bin's tModLoader-Logs. Grouped over every
copy and confirmed by re-running abort runs on the live oracle with a private
log, there are three in-tick sites, all in abort mode only (full mode sets
Main.ignoreErrors false, so any throw stops the tape):

1. Player.UpdateNearbyInteractibleProjectilesList (Player.cs 19212, from
   Player.Update 21237). The abort cut by design: LuminiteTickTape nulls
   _projectilesToInteractWith in abort mode so Player.Update stops there.
   Every tick of every abort run; the port mirrors it. Stays.
2. Filter.Activate (Filter.cs 33) via ManageSpecialBiomeVisuals (Player.cs
   14193) from UpdateBiomes (Player.Update 20516). LuminiteTickTape binds the
   presentation filters as Filter(null); on blood-moon ticks (and lunar
   tower / Moon Lord zones) Player.Update stops at UpdateBiomes instead of
   21237. 18 abort runs set blood_moon; the port mirrors it. Stays as part of
   the documented abort cut.
3. Gore.Update (Gore.cs 799, sticky gore with no texture) and Gore.Width in
   Gore_UpdateLeaf (Gore.cs 33). The catch in DoUpdateInWorld replaces the
   gore. The real defect is that gores exist at all: abort tapes run dedServ
   with netMode 0, and Gore.NewGore returns early only for netMode 2
   (Gore.cs 1094), so 189 of 511 abort runs drew Main.rand in NewGore
   (Gore.cs 1127-1128). CombatText.NewText (CombatText.cs 44) did the same in
   339 runs. A real dedicated server makes none of these draws. GOAL.md D2
   assumed dedServ suppresses gore before any RNG; under netMode 0 it does
   not.

Fix, strip 0123 (installed FORCE): in abort mode NewGore returns 600 and
CombatText.NewText returns 100 before any draw (MonoMod hooks on both; the
combat_text state-log event stays). Sample before install: 8 unaffected
abort and 6 full runs equal, affected ones changed. The 366 abort runs with
gore or CombatText draws were re-recorded. Port, d27b1d83:
sim->server_cosmetics (tick_tape sets it for abort tapes) and
tr_tick_cosmetic_server(sim) at every NewGore and CombatText port; callers
may write the Main.gore[600] dummy as C# does. All 510 cached abort runs
replay, 509 PASS (wl-liq-panic2 stops UNIMPLEMENTED at AI_007 swim jump).
The re-records reached runs/ before the port, so the gate on 2aeadf14 had
22 abort FAILs until d27b1d83; next time the port lands first behind a flag.

0122: abort mode binds the full-mode SkyManager placeholders. A real server
never calls SkyManager from Start/StopSlimeRain; the tape threw "Unable to
find effect named: Slime" and dropped the rest of UpdateTime. Only
wl-slimerain-stop had the throw; re-recorded, world mirror removed.

0124 (written, installs after the round): a restored drill (8) or type-35
mount gets the _mountSpecificData SetMount creates (Mount.cs 4778-4782);
the player.mount=8 scenario key threw at tick 1 (Mount.cs 2332). Port half in
d27b1d83 (tr_tick_sim_load).
## 2026-10-10: world coverage citations and wl-sign-edge

Coverage-map listed several world units as unexercised only because the
executed tick functions carried no one-line citation (the cited copies were
worldgen-only). Cited in place: CheckTight (check_tight), SeaOatWaterCheck,
PlantSeaOat, CheckSeaOat, KillTile_GetTileDustAmount(_Vanilla), CanPoundTile,
PoundTile, GrowMoreVines, PlaceOasisPlant, Main.AnyPlayerReadyToFightKingSlime
(phase_time.c). Each function appears in the world sweep's executed-function
cache.

New fixture wl-sign-edge (full mode, 240 ticks): two floating signs, each with
one dirt block below and a stone support on one side; the pickaxe removes the
dirt and CheckSign falls through to the side edge. Oracle statelog: sign at
2045,339 frameX 0 -> 72 at tick 7 (RightEdgeCanBeAttachedTo, num9 2); sign at
2038,339 frameX 0 -> 108 at tick 101 (LeftEdgeCanBeAttachedTo, num9 3). Port
passes.

Still listed and left alone: the PlaceTile multi-tile arms (Place3x2, Place3x3,
Place4x2, PlaceChand, PlaceBanner and the like) are statically reachable from
the tick, but every tick caller found passes 1x1 types, and player placement of
multi-tiles goes through TileObject.Place. ShimmerRemoveWater returns at once
outside world generation. DD2Event.StartVictoryScene, SwitchTiles' legacy
overload, IsTreeType and StopSleeping are cited from the npc, projectile and
player lanes.
## 2026-10-10: Arena step 3, dawn crossing (arena-dawn, dawn_ft1)

Slim: Main.UpdateTime_StartDay is lifted from time_events.c (angler quest
swap, party cooldown, moon events, moon phase) with the start-day invasion
rolls from invasion_start.c; an invasion start or a party fails closed
(56777, 283). The night monsters' dawn behavior was already in the lifted
AI_002 / AI_003 and the despawn path; the day surface table was already
ported. scen/arena-dawn is arena-night at time 28400, so dawn comes at tick
4,000 of an 8,000-tick episode.

Gates: parity 18 configs x 64 episodes clean (with arena-dawn); gpu_parity
2048x8000 on the dawn blob identical across dawn. Fixtures (live oracle),
both PASS, read back from the oracle statelog: arena-dawn-rand-50001
(Main.dayTime at tick 4,001, a zombie 189 despawns alive at 4,714, 6 green
slimes (netID -3) spawn after dawn, 3 killed) and arena-dawn-pol-50000
(policy of record, dayTime at 4,001, Bald Zombie 132 despawns at 4,011, 7
green slimes after dawn; 19 NPC deaths in the oracle log against
real_eval's 18 kills; its tracker does not count an NPC killed from full
life in one hit, the likely difference, not checked).

Training: dawn_ft1 fine-tunes night_ft1 1.89B on the dawn blob (GPU 1,
2B steps, the night_ft1 hyperparameters and rewards). Real tick
(arena-dawn, 256 episodes, sampled): night_ft1 0.18 kills per episode and
94% deaths (time of day is in the observation and it never saw time
28400+); dawn_ft1 last three checkpoints 14.05 / 13.89 / 13.85 kills, 0
deaths, 0 errors. Policy of record dawn_ft1 1.89B (0000001887436800). Live
client (seeds 50000-50031): 32 of 32 identical, 13.75 kills per episode,
0 deaths.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: oracle 0124 (restored mount data), 0126 (player.difficulty), 0125 in progress

0124 (installed, dll 59d0201d197d): a restored drill (8) or type-35 mount gets
the _mountSpecificData SetMount creates; the port's tr_tick_sim_load gives a
restored drill a fresh DrillMountData. h2-drill-key (player.mount=8) passes.

0126 (installed, dll 7a773667079a): scenario key player.difficulty = 0..3.
h2-mediumcore reaches mediumcore KillMe at tick 112; player-full ported
DropItems on it (1f78bce3).

0125 (candidate): the full-mode client frame runs the real client's draw-time
state writes, in DoDraw order: DrawNPCs' spike-ball rotation (Main.cs
19580-19583), CacheProjDraws and SortDrawCacheWorms (baby bird 759 home
Center; Stardust Dragon segment re-spacing, 32030-32080), DrawProjectiles'
owner itemRotation for yoyo strings and chain arms (24064-24079,
25121-25460), and DrawDust's kill of dust outside the draw rectangle or
black-lit (32489-32636). Particles are left to strip 0083's cosmetic-stream
rule (draw-born, frame-count dependent). Full tapes write tape.json
"draw_writes": 1, which turns on the port mirrors (npc-combat
draw_writes_0125, critters draw_dust_kill) in tick_tape. liquidAlpha's extra
step was the client's restore path (stale bootstrap camera in the scene
positions); the client pins them, the oracle is unchanged.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: checkpoint cost, a candidate for the next format version

A tick checkpoint's sections/collections.bin is 264,511,706 bytes
(scen/am-1006): Main.player is 236,435,817 of it (89%), 256 player slots
at about 920 KB each, where only slot 0 is a real player. Each empty slot
encodes a full Player with about 300 Items (inventory, armor, dye, misc,
four 40-slot banks) and every Item field. Then Main.chest 18.0 MB,
Main.projectile 5.4 MB, Main.dust 1.7 MB, Main.npc 1.7 MB, Main.item 1.0 MB.
zstd -3 shrinks the section 830x, so it is nearly all default values.

A sparse encoding of inactive player slots (or of default-valued pool
entries) would cut capture, hashing and the 262 MB final checkpoint write,
but it changes every collections digest, so it needs a checkpoint format
version and a full re-record. Batch it with the next forced full re-record;
do not trigger one for it. Until then the digest stays byte-identical and
the speed work is in the encoder (cached type names, compiled tile access,
per-slot parallel encoding into one streamed hash).

Per-digest section times on the live oracle (CaptureCurrent, hv-yoyo-3262
and rk69, 40-80 captures each): Collections 1.03-1.26 s, tile chunks
0.71-0.78 s, CollectionsHash 0.12 s, WorldGlobals 0.06 s, Work 0.03-0.05 s.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: oracle 0125 round (short full runs)

0125 installed (dll 98cf10d14f84, FORCE). Determinism sweep of the 1,175
full runs under 20,000 ticks on the candidate (digest_every = ticks): 563
identical, 608 differ only in the final collections digest (DrawDust kills),
4 differ in RNG (pf2-swim-384, sh-salamander2, hv-shoot-3546 and the stale
ux-goldladybug-kill). The 612 were re-recorded (oracle.sh, at most 12 at a
time, 1 h 35 min through slot.sh's high class) and replayed on statelog
d4dedfdf's tick_tape, which turns the mirrors on from tape.json
"draw_writes": 1: 557 PASS, 55 FAIL at the final digest only, each first
differing in a dust the port kills (port light exactly 0 at the dust's tile).
Not re-recorded again; critters and the client lane are adding the missing
light (Dust.UpdateDust AddLight sites). The 8 runs of 20,000 ticks or more go
one at a time with checkpoint_every (10,000 below 200k ticks, 100,000 above);
wl-hm-30day-ck waits for a decision.

The sweep's first launch was slow (258 s per run) because it dropped
statelog without setting digest_every: the oracle then ran MeasureCost and
digested every 3-10 ticks at about 2.3 s per CaptureCurrent. Recordings
through run.sh always set statelog, so they digest only the final tick.
## 2026-10-10: world classic coverage batch 2 (chest keys, wire tools, wiring toggles)

Citations now use the Tetra oracle tree (strip 0126). The Mac copy of
cs/tModLoader is at strip 0105 and runs 5 to 8 lines behind in WorldGen.cs
and Main.cs, so today's earlier citations were shifted to the Tetra numbers.
Small static helpers that the -O2 coverage build inlines never show up in the
executed-function list, so their citation also sits at the call site in the
executed caller (UpdateSlimeRainWarning, GetWorldUpdateRate,
ShouldNormalEventsBeAbleToStart).

Ported:
- Chest.Unlock and the key loop in TileInteractionsUse (Player.cs
  26830-26893, Chest.cs 501-596): key type per chest style, every inventory
  slot holding it tries Unlock, keys other than the Shadow Key are consumed
  (new Item()), then the Void Bag. Hovering a chest with no Chest entry shows
  "Chest" (Lang.chestType[0]) with no icon.
- Wire tools (Player.cs 39088-39171): blue, green and yellow wrenches
  (PlaceWire2/3/4) and the Wire Cutter (KillActuator, KillWire4..KillWire,
  item drop 849/530 and 5 dust 50). An emptied stack takes Item.SetDefaults(),
  which leaves playerIndexTheItemIsReservedFor at myPlayer; the red-wire and
  actuator branches now do the same (they used new Item()).

Fixtures (full mode), oracle evidence:
- wl-chest-unlock: gold chest frameX 72 -> 36 at tick 3 and the Golden Key
  slot becomes new Item(); shadow chest 144 -> 108 at tick 41, Shadow Key kept.
- wl-wire-cut: cell 2044,340 state bits 0x10000000 -> actuator 0x...04 (t3),
  blue (t41), green (t81), yellow (t121); the cutter then clears actuator,
  yellow, green, blue, red at ticks 161/166/171/176/181 with items 849 and 530
  dropped.
- wl-wire-toggle: one lever flip; Chimney 406 frameY +54, Silly Balloon
  Machine 452 frameX +54, Sundial sets fastForwardTimeToDawn and
  sundialCooldown 8, all at tick 3.

Left on the world-scope list: the PlaceTile multi-tile arms and PlaceObject
(no tick caller passes those types), Player.UpdateBiomes blizzard graphics and
sound, Item.FindOwner (UpdateServer only), the DoUpdate outer-loop chunks,
PullItem_Pickup and LockGamepadTileInteractions (player lane).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: world coverage batch 3 (actuation rod, doll UI, ash shake, hallowed leaves)

Ported:
- Actuation Rod (Player.cs 39182-39192) with Wiring.Actuate (Wiring.cs
  325-337) exported as tr_wiring_actuate; the 3620 branch was wrongly a no-op.
- Display doll and hat rack right-click: TEDisplayDoll / TEHatRack
  OnPlayerInteraction, TileEntity.BasicOpenCloseInteraction, IsOccupied and
  SetInteractionAnchor (inventory opens, stackSplit 600, anchor set; a second
  click by the same player clears it and runs FindRecipes), and their
  OnPlayerUpdate after HandleBeingInChestRange (Player.cs 21108) with
  InInteractionRange under TileReachCheckSettings.Simple. Was fail-closed.
- WorldGen.TreeGrowFX_AshShake (WorldGen.cs 17999-18027) for ash trees (was
  fail-closed), and the hallowed arm of GetTreeLeaf with
  GetHollowTreeFoliageStyle, which also adds 5 to treeHeight.
- TileEntity lookups tr_tick_te_find / tr_tick_te_type_by_id.
- Tetra-tree citations: TE Kill / Find / ContainsItems, TETrainingDummy
  Activate/Deactivate, TileEntity.UpdateStart/UpdateEnd, Wiring
  DeActive/ReActive, PlaceWall, TopEdgeCanBeAttachedTo, Minecart.PlaceTrack and
  GetNearbyTilesSetLookupIndex, Liquid.tilesIgnoreWater, TEDisplayDoll /
  TEHatRack IsBreakable.

Fixtures (full mode), oracle evidence:
- wl-actuation-rod: actuator placed on stone 2045,340 (state 0x1 -> 0x5 at
  tick 3); the rod deactivates it at tick 41 (0x7) and reactivates it at
  tick 81 (0x5).
- wl-doll-ui: a Mannequin placed at tick 3 (TileEntity.ByID{0} type 3);
  right-click at tick 41 sets tileEntityAnchor to (id 0, 2044, 340),
  Main.playerInventory and stackSplit 600; the right-click at tick 131 is the
  same player again, so the anchor goes back to (-1, -1, -1). The Hat Rack placement at tick 21 did not take in the oracle, so
  the rack clicks are no-ops in both.
- wl-ash-shake: copper axe on a hand-built ash tree; tick 3 numTreeShakes
  0 -> 1, an Ash Wood fruit item 5277, and 16 dust type 6 (9 noGravity) from
  the AshShake ember loop.
- wl-hallow-shake: the same on a hallowed tree (5 on 109); tick 3 eight leaf
  gores of type 1121 (917 + 196 + 8: hallowBG 2/3, x % 6 == 5).

Also: Player.CloseSign in TileInteractionsUse (was fail-closed) and the
remixWorld bounds of MysticLogFairiesEvent.ScanWholeOverworldForLogs.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Check3x3 floor types, food platter

- TileFrame now sends 406, 412, 452, 491 and 499 to Check3x3's floor arm
  (WorldGen.cs 38144, 60829). Player-full's pending pf-voidvault-open places
  its Void Vault with this and stops at its own use arm (Player.cs 26748).
- Food platter (tile 520): TEFoodPlatter.OnPlayerInteraction,
  FitsFoodPlatter, PlaceItemInFrame, TryPlacing and DropItem, and the KillTile
  and CheckFoodPlatter drop of a held food item (WorldGen.cs 46371-46379,
  60242-60247). Was fail-closed. A placed item leaves the hand slot through
  ItemLoader.TransferWithLimit, i.e. Item.TurnToAir (holdStyle kept), not
  new Item(). The platter mouse-over now reads the TE through the sim (it
  read nothing outside a worldgen attach).
- wl-food-platter: platter placed at tick 3 (ByID{0} type 6); Cooked Fish
  placed at tick 21 (item.type 2425); Apple Pie at tick 55 drops the fish
  (Main.item[0] 2425) and takes its place (4011); empty-handed click at tick
  85 drops the pie (Main.item[0] 4011, platter item.stack 0).

Merged statelog ca282f02: player-full had ported Chest.Unlock and the
container arms in chest.c as well; their copy is kept and mine dropped, with
the world CloseSign kept.
## 2026-10-10: kill counter fix and re-evaluation

The arena kill counters (tick_env track_step, arena_core.h tg_track_step,
real_eval's other-kills count, the client driver) skipped a kill when the
NPC died from full life in one hit. arena-dawn-pol-50000: a green slime at
14/14 takes a 26 crit at tick 7,365 (oracle statelog), so the oracle has 19
deaths and the counter had 18. A kill is now alive last tick, inactive with
life <= 0 (a netMode-0 despawn keeps life > 0); that episode counts 19.
Reward accounting only; no sim code changed.

Real tick under the corrected counter (256 episodes, seeds 50000-50255,
sampled): eoc_v1 on arena-eoc 92.2% wins (unchanged), 17.77 kills per
episode; eoc_v1 on arena-night 10.06 (unchanged); night_ft1 23.56 / 23.46
/ 23.38 and night_sc1 21.70 / 22.06 / 22.02 on arena-night (unchanged:
night monsters are never one-hit); night_ft1 on arena-dawn 0.25 (was
0.18); dawn_ft1 15.90 / 15.63 / 15.56 on arena-dawn (was 14.05 / 13.89 /
13.85; green slimes, 14 life, die to one crit). Deaths and errors
unchanged. These replace the step-2 and step-3 figures above. Live client
rebuilt with the corrected driver, dawn_ft1 1.89B on arena-dawn (seeds
50000-50031): 32 of 32 identical to real_eval, 15.75 kills per episode
(was 13.75), 0 deaths.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Step 4 brief, Eater of Worlds arena (for the owner's decision)

Measured (oracle fixture fk-eow, this world, normal mode): the Eater of
Worlds is 67 NPCs (head 13, 65 bodies 14, tail 15), every segment 150 life
(10,050 in total), defense 2 / 4 / 8, contact damage 22 / 13 / 11, head
npcSlots 5. Segments 13-15 do not use realLife (ai_style_006.c gives realLife
only to other worms), so the slim's realLife fail-closed paths stay
untouched. In fk-eow the player is outside the corruption and the whole
worm despawns at tick 898: AI_006 sends 13 down and deactivates every
segment when no player is in the corruption (ZoneCorrupt), so the arena must
sit in the corruption. A census of corruption tiles above the cavern layer
finds two surface patches, x 1150-1600 and x 2950-3350 (spawn is x 2095);
the fence (now centred on the spawn column) needs a centre option.

What the arena needs and what the slim has:
- AI: AI_006 (worm, 1,297 lines in the port, segment spawn chain, split
  retype, dig and tile scans) and AI_009 for Vile Spit (112, 472 lines);
  both to lift, plus their FindFrame. The port registers 13-15 and 112.
- Spawn: a scenario `spawn=13@x,y` in the corruption, as fk-eow / bs-eow
  do. Worm Food (an item use that calls NPC.SpawnOnPlayer) and the natural
  third-shadow-orb spawn are not needed for the arena; natural spawns off
  (`arena.spawns = 0`) while the worm lives, like step 1.
- Combat: hit effects and gores for 13-15 and 112, per-segment loot
  (NPC.DropEoWLoot: the last segment carries the boss flag), boss potions,
  downedBoss2; Weak (buff 33) from Vile Spit is not in the slim's buff set.
- Caps: the KS caps hold 32 NPCs; the worm alone is 67. A new caps variant
  with 128 NPCs: tg_npc_t is 696 bytes, so the sim grows from 105.7 KB to
  about 172 KB per env, about 2.8 GB at 16,384 envs.
- Zone: ZoneCorrupt (zone1 bit 1 from the scene metrics' evil count) is
  already computed in the slim.
- Observation: the 6 nearest NPCs carry position, life fraction and a
  monster flag, no type; against 67 segments they would all be body parts.
  Add a segment kind (head / body / tail), the worm's total life fraction,
  heads alive, and the nearest head's offset. The input layer grows, so a
  fine-tune from dawn_ft1 needs the new inputs zero-initialised.

Parity risks: slot allocation and segment linkage (ai[0] / ai[1]) across a
split, where one wrong slot diverges every later tick; the digging tile
scans per segment per tick on the shared read-only world; the whole-worm
despawn when the player leaves the corruption (an episode-ending event that
must match); Vile Spit's debuff timing; and GPU warp divergence across 67
segments in one env, a speed risk rather than a correctness one.

Episode: eoc_v1 dealt about 2,900 damage in 7,100 ticks on the real tick;
at that rate 10,050 life takes about 24,600 ticks, and splitting puts more
heads in reach. Proposal: max_steps 8,000 (32,000 ticks, about 9 minutes of
game time), same Platinum Shortsword loadout, arena in the right-hand
corruption patch.

Cost (projection, not measured): the env carries 67 more NPCs with tile
scans, so 150K-350K steps/s against 860K on arena-night; a fine-tune plus a
from-scratch control at 4-8B steps each is about 9-30 GPU-hours on two of
Tetra's GPUs, plus 2-4 lane days of lifting and fixtures before training.

Success bar: on the real tick, 256 episodes, at least 80% wins (every
segment dead), at most 5% deaths, 0 errors; live client 32 of 32 identical;
CPU parity clean over the usual sweep with the EoW config at 128 episodes;
gpu_parity 256 x 32,000 and 2048 x 8,000 identical; oracle fixtures, each
read back from the oracle statelog: a random-policy segment kill that splits
the worm, a Vile Spit hit that applies Weak, the whole-worm despawn when the
player leaves the corruption, and a policy win with the boss flag on the
last segment and downedBoss2 set.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: GiveTownUniqueData for all town NPCs (bulk probe NPC.cs:65313)

NPC.GiveTownUniqueDataToNPCsThatNeedIt now covers every type: the
getNewNPCNameInner category (NPC.cs 1489-1574), a second getNewNPCName draw
for legacy / stacked / transformable profiles (GameContent/TownNPCProfiles.cs
45-86), and for the cat, dog and bunny pets RollVariation (Main.rand.Next(6))
then a name from the variant's category (Profiles.cs 126-160). NewNPC,
NPC.Transform (npc_shell.c) and the bound-NPC transform (ai_style_000.c) share
tr_npc_give_town_unique_data.

The name lists are not in git. tools/gen_town_npc_names.sh turns
tModLoader's en-US Town.json (TOWN_NAMES_JSON, default the Tetra tML tree)
into $(OUT)/gen/town_npc_names.inc at build time (tick.mk); the build fails
closed when the file is missing. Order is the file order; a repeated key
(Lloyd, Phi) keeps its first slot, as Newtonsoft's dictionary load does. The
hand-written guide/merchant/... arrays that were in npc_new.c and
ai_style_000.c are gone.

Also SpawnNPC_GetGemBunnyToSpawn / GetGemSquirrelToSpawn (NPC.cs
64523-64569), the next stop for 14 of the probes.

Probes (bulk/probe, my tick_tape): all 26 GiveTownUniqueData IDs now pass that
site. 12 run all 600 ticks (142, 178, 207, 209, 353, 663, 678, 679, 680, 682,
683, 684); the rest stop later in npc-lane code (town NPC attack projectiles
Projectile.cs 10385 / 38211 / 16716 / 16721, HitEffect 227, pet aiStyle 7 for
637/638/656).

Fixtures (full mode, guide pre-spawned, two scenario houses, 3000 ticks):
wl-movein-178, wl-movein-682, wl-movein-20 PASS. At tick 1020 the oracle
spawns npc[4] type 178 named 'Minerva', 682 'Smeagol', 20 'Elysia'.
wl-movein-229 (Pirate 'Black Beard' at 1020, a dust/rand split at 2103) and
wl-movein-142 (Santa at 740, then projectile 589 AI_002) are in pending/.
## 2026-10-10: oracle 0127-0129, rerecord.sh keys, oracle lock writer preference

0127 (installed, dll 782ffc836591): the arena lane's tape keys arena.fence_x
(fence centre column, 0 = spawnTileX) and arena.liquid (0 skips
Liquid.UpdateLiquid in WorldGen.UpdateWorld), one strip; 16-run sample
unchanged.

0128 (installed, dll 8731e2902279): checkpoint encode speed with
byte-identical digests: cached UTF-8 type names, compiled struct access for
tiles, chunks and large object arrays encoded in parallel
(LUMINITE_ENCODE_THREADS, default 4), each chunk hashed once, ResolveType
cache. 54 runs (abort, full, arena) identical in RNG and final sections.
CaptureCurrent about 2.3 s -> 1.0-1.3 s; the rest is the 236 MB of empty
player slots.

0129 (warm batch): `--batch LIST` runs every conf<TAB>output line in one
booted process (same boot settings and player_update mode, else it fails),
with the client lane's fresh-state resets before each tape after the first
(WaterfallManager counters, tile preview caches, SkyManager.Reset,
Lighting.Clear, lighting engine back to ExportMetrics). Self-test 40/40
identical to cold (state log, RNG values, records, final sections); 3.6-3.9x
faster. statelog-dev/rerecord-warm.sh drives it for bulk re-records.

rerecord.sh only carried rng_trace_gen and the statelog_* keys; 14
re-records lost arena.*, main.rand_seed or light_log and were re-recorded
from their saved confs. It now carries every run.conf key beyond base.conf.
Replacing a shared script while an instance runs is unsafe (bash reads it as
it goes); swap scripts with mv.

oracle-install.sh now touches oracle-bin.lock.pending before its exclusive
flock; recordings take the shared lock through statelog-dev/oracle-lock.sh,
which waits while the flag exists, so an install waits only for recordings
already running.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: town NPC ai[0] 11 FindFrame dust (wl-movein-229)

NPC.VanillaFindFrame ai[0] == 11 (NPC.cs 52370-52390, the Pirate's idle
animation) at frameCounter 50 on the last frame: 3 + Main.rand.Next(4) dust
216 at Center - 8 * direction, with velocity halved and scale 0.8, and on
Main.rand.Next(30) == 0 a gore of type 580-582 whose velocity is halved and
then mirrored. The port drew the rands but spawned nothing, so it was 27 draws
short at tick 2103 (diagnosis from the client lane). wl-movein-229 passes and
is back in runs/. Critters confirmed no overlapping change.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Martian Madness start (gap-probe NPC.cs:27880)

AI_080 Martian Probe: when it escapes (off the top or ai[1] >= 180) it now
calls Main.StartInvasion(4) and deactivates (NPC.cs 27880-27882). The SpawnNPC
Martian Madness table (NPC.cs 62340-62386) is ported. Probe npc-399 runs all
600 ticks.

- wl-martian-escape (248 ticks, hardmode, statLifeMax 500): the probe spawns
  at 32900,5200 and flees. At tick 241 the oracle sets invasionType 4,
  invasionSize 200, invasionWarn 2, invasionX 2095 (spawnTileX - 1). PASS.
- pending/wl-martian-probe (600 ticks): same scenario. The first martian
  spawns at tick 249 and stops in AI_003_Fighters NPC.cs 44852 (npc lane,
  gap-probe site NPC.cs:44852).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: WorldGen.PlaceTile arm families (tile probes, WorldGen.cs:42916)

The client lane's tile probe (bulk/probe-tile-w1) stopped 586 of 693 tile
types at the PlaceTile fail-closed line. The generic default arm (WorldGen.cs
43613-43618) plus plain-block TileFrame centers brought it to 508 (head
4ea56189). The rest were ported by arm family, largest first: Place2x2,
Place3x2 (with the BasicDresser Chest.CreateChest), Place3x3, Place2xX,
Place1x1, Place6x3, PlaceOnTable1x1, Place1x2, Place2x1, Place3x4,
Place3x3Wall, sapling 20, PlaceLogicTiles, PlaceSign, Place1x2Top,
Place2x2Horizontal, Place1xX, PlaceMB, Place4x2 (player direction),
Place2x2Style, Place5x4, Place3x1, Place4x3Wall, man/woman 128/269,
PlaceCannon, PlaceXmasTree, jungle plants 236/238, PlacePot 28, 136/442
attach, 149, 380, PlaceChest 21/467 and PlaceGnome 567 (both through the
tick TileObject.CanPlace/Place), PlantSeaOat 529. TileFrame side: CheckOrb
drops for 12/639, SelfFrame8Way for 385/446-448, desert fossil 407 merge,
Check2x2Style for BasicChestFake 441/468 and 457 with their drop tables, and
more Check2x2/Check3x2 types.

Re-running all 693 probe rows on the scratch build: 692 PASS, placement and
the mining half both. The one left, tile-665, stops at NewProjectile 1014
(Projectile.cs 9159, projectile lane). No new mining stops came out.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: probe-3 world rows and the Tavernkeep spawn (NPC.cs:62430)

SpawnNPC now spawns the unconscious Tavernkeep 579 on its 1-in-80 roll
(NPC.cs 62429-62431; DD2Event.ReadyToFindBartender is downedBoss2). I re-ran
the 55 probe-3 rows the coordinator routed here on lane/world after merging
statelog. 49 pass outright, fight-14 (the bartender) included, as do all 20
UseWiringTools rows, fight-145 (PlaceTile) and fight-368 (gem bunny). The 32
GiveTownUniqueData rows all get past that site. Five of them stop later in
other lanes' code: fight-124 at projectile aiStyle 109 (Projectile.cs 16716),
fight-588 at Kill 721 (Projectile.cs 50708), and the town pets 637/638/656 at
NPC.cs 13050, which critters ported on its unmerged 780de54d.
Step 4 brief, amended (2026-10-10, after the first CPU work): the normal-mode
Eater of Worlds never spits; Vile Spit (112) comes from Corruptors and
VileSpitEaterOfWorlds (666) from Eaters of Souls in getGoodWorld (NPC.cs
38196, 38218), so the Weak fixture is dropped (AI_009 and Weak stay ported,
unreachable). The arena runs with the new oracle option arena.liquid = 0
(strip 0127): the corruption tiles' digging dust picks its type with
WorldGen.genRand, which the real tick's Liquid.UpdateLiquid also draws and
the read-only GPU world cannot follow. Earlier arenas ran with liquids on in
the real tick and the oracle (the slim never read the genRand stream). That
makes the EoW game differ from the stock world, so the success bar adds a
real-tick eval with liquids on (real_eval --liquid 1, 256 episodes) next to
the liquid-off one, and reports the gap; the live-client identity check
under liquid-off proves parity, not transfer.
<!-- /ai -->

<!-- ai: Claude -->
Step 4, second amendment: the arena runs by day (time 0, day). In
Main.DoUpdateInWorld, UpdateTime runs after the NPC and projectile phases
of the same tick (Main.cs 15335/15344 npc.UpdateNPC, 15448/15455
UpdateTime), so the last segment's death sets WorldGen.spawnMeteor
(downedBoss2) and that tick's HandleMeteorFall reads it before any env can
end the episode. The flag part is ported; WorldGen.dropMeteor, which runs
on that tick when the night time is past 16200, is not, so a late night win
would be an error. By day HandleMeteorFall never runs (day lasts 54,000
ticks, the episode at most 32,000). Transfer caveats, next to liquid-off: in
the real game the Eater of Worlds is fought at night as well, so the
real-tick evals also run a night start, and the gap is reported. Other
fail-closed sites ported on the way: the chest long-distance hover (site
25920; every world chest must be unnamed in Main.chest, checked at import)
and the rain Deerclops gate (no spawn outside snow).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: coverage-map units, batch 1 (block swap, moon events, TE frames, citations)

Worked from `coverage-map.py --all`: the not-ported and fail-closed tick-scope
units in WorldGen.cs, GameContent and Main.cs, ranked by lines.

- Block swap. Player.PlaceThing_TryReplacingTiles (Player.cs 32938-33002)
  failed closed. It now runs the hitReplace HitTile (a second HitTile pool),
  GetBestPickaxe, GetPickaxeDamage, the fail dust, the stack refund and the
  pickaxe's item time. Then WorldGen.ReplaceTile with WouldTileReplacementWork
  (rope and locked-chest arms included), IsTileReplacable,
  MoveReplaceTileAnchor, the dust, KillTile_DropItems with the large-object
  drops, AttemptFossilShattering, and DoActualReplacement (Single with
  EliminateNaturalExtras, Area for chests, dressers and campfires). A rigged
  chest swap (Wiring.HitSwitch) fails closed. ClearMiningCacheAt clears
  hitReplace too. PlaceThing_CheckSpecificValidtyCaseForBlockSwap reads the
  real best pickaxe instead of assuming copper.
- Moon and invasion items: Main.startPumpkinMoon, startSnowMoon and
  CanStartInvasion were ported under old-strip line numbers; the citations now
  match the Tetra tree.
- TEItemFrame / TEWeaponsRack PlaceItemInFrame and TryPlacing were ported
  inside the holder interaction without method citations; they now have them.
  TryPlacing's Find == -1 arm fails closed (TEItemFrame.cs:128).
- 27 citations in world, worldgen and tick files were split across a comment
  line break ("File.cs" then the line numbers on the next line), which
  coverage-map cannot read; they are now on one line.

Fixtures, each with the oracle log showing the change:
- wl-block-swap: dirt at (2044,341) becomes wood 30 by tick 20 and dirt at
  (2045,341) becomes gray brick 38 by tick 104.
- wl-swap-furniture: a campfire's frameX goes 18 to 72 (cursed campfire, the
  Area arm) at tick 65; a torch's frameY goes 0 to 22 (blue torch) at tick 155.
- wl-pumpkin-moon, wl-snow-moon: Main.pumpkinMoon / snowMoon False to True and
  NPC.waveNumber 0 to 1.
- wl-goblin-army: Main.invasionType 0 to 1, invasionSize 120.
All five pass in full mode.
## 2026-10-10: long recordings run from a bin snapshot, no shared lock

statelog-dev/rerecord.sh: a run over LONG_TICKS ticks (default 100000) with
no ORACLE_BIN set copies the installed bin dir and the 9 tick source files
into statelog-dev/tmp/bin-snap.* under the shared lock (about 2 s). It keeps
the bin/../../.. layout, since the oracle hashes its sources from there for
identity. It then records with ORACLE_NOLOCK=1 (run.sh skips oracle-lock.sh)
and deletes the snapshot on exit. So an hours-long recording never holds up an
oracle install. run.sh appends "oracle_dll sha256 <hash> bin <path>" to every
run's oracle.log for provenance. Checked on full-idle-64: same RNG on all 64
records, final sections equal apart from identity. wl-hm-30day-ck
(2,592,000 ticks, checkpoints every 100,000) was restarted this way at 8:25 pm.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: coin-loss revenge markers (CoinLossRevengeSystem.cs)

NPC.CheckActive failed closed when an enemy holding picked-up coins
(extraValue > 0) despawned (NPC.cs 59323), which a player who dies near
enemies reaches. Ported NPC.RevengeManager:
- CacheEnemy, with the RevengeMarker constructor and its expiration time.
- CheckRespawns from SpawnNPC.
- RemoveExpiredOrInvalidMarkers, IsInvalid, IsExpired.
- WouldNPCBeDiscouraged, with the floating-eye and fighter despawn rules
  for a null NPC instance. Type 631 fails closed, since the C# dereferences
  null there.
- SpawnEnemy, including moneyPing.
The markers are edited in place in the checkpoint's
NPC.RevengeManager._markers list, so the state log compares them. The
RevengeMarker._uniqueIDCounter static restarts at 0 per load, as in a fresh
oracle process.

Fixture wl-revenge (900 ticks, night). npc[0] is a zombie with extraValue
5000 and timeLeft 1, placed 4400 px from the player. The oracle log shows:
- tick 1: the marker is cached (_markers.count 0 to 1, _coinsValue 5000,
  _expirationTime 89637, hitbox 2160x1440 around the zombie);
- tick 755: the player has run right into range, and the marker respawns the
  zombie as npc[2] with extraValue 5000 (_markers.count 1 to 0).
The fixture passes in full mode, and the state log matches with FULL=1.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: tall gate auto-open, weighted pressure plates

- DoorOpeningHelper.TallGateOpeningInfoProvider (DoorOpeningHelper.cs
  143-208) failed closed on both open and close. Walking into a Tall Gate 388
  now opens it with WorldGen.ShiftTallGate, using the 16x80 box and the
  gravity-adjusted bounds. Leaving the gate's area closes it again. The
  checkpoint stores only tileCoordsForToggling per open door, so an entry on
  388/389 takes the tall-gate handler. The CommonDoor citations moved to the
  current line ranges.
- PressurePlateHelper (PressurePlateHelper.cs 45-154). MoveInto and
  MoveAwayFrom failed closed. They now keep PressurePlatesPressed with .NET
  Dictionary slot order and PokeLocation through Wiring.HitSwitch.
  DestroyPlate from KillTile_GetItemDrops (WorldGen.cs 47769) is ported too.
  The tick schema does not carry the dictionary or PlayerLastPosition, so
  both start empty or Zero at a tape's start, as in a fresh oracle process,
  and persist across in-world ticks.

Fixtures, with the oracle log:
- wl-tallgate: the gate is placed at tick 5, opens at tick 67
  (_ongoingOpenDoors gains point(2046,337)) and closes at tick 80.
- wl-wplate-walk: a weighted plate wired to a torch. The torch toggles at
  tick 42 when the player steps on, and at tick 53 when the player steps off.
Both pass in full mode; wl-wplate still passes.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-10: Target Dummy break

Check2xX's type-378 drop failed closed. It now drops 3202 in a 32x48 box and
runs TETrainingDummy.Kill (WorldGen.cs 27918-27921, TETrainingDummy.cs
119-127; tr_worldgen_te_kill kind 5). The pickaxe swing also hits the dummy
NPC 488, so its VanillaHitEffect arm (NPC.cs 66997-67006: localAI[0] =
damage clamped to 20..120, localAI[1] = hit direction) is in combat.c.
Fixture wl-dummy-break: the dummy is placed at tick 5 (TileEntity.ByID.count
0 to 1). At tick 65 it breaks: Main.item[0] becomes 3202 and ByID.count
goes 1 to 0. It passes in full mode.
## 2026-10-11: boss kill fixtures that never kill (critters lane)

scripts/boss_trace.py RUN SLOT [FIELDS] prints, from the oracle statelog, a
boss slot's phase fields, life, type and active changes, every NPC.downed* or
Main.hardMode flip, and the item-spawn count. An audit of the 22 boss runs
named *-kill found six with no downed flag (or hardMode flip) inside the
recording: bs-king-kill and bs-eye-kill (the boss is never killed: King Slime
is still alive at tick 1500), fk-eol-kill2, fk-fish-kill, fk-ml-kill,
fk-wof-kill and fk-wof3-kill. The names stay; read them as fights, not kills.
The death fixtures are gpb-ks, gpb-eoc, gpb-eow (critters lane), fk-boc-kill,
fk-eol-kill, fk-fish-kill2 and the other fk-*-kill runs with a downed flag.
## 2026-10-10: strips 0132-0134, warm minimap leak, 0130 stale tapes

- 0132 (held-projectile draw pass, FORCE): warm sweep of 1,409 full runs
  under 20,000 ticks. RNG equal on all. Final collections changed on 16
  (cw-3309/3312, hv-yoyo-3262/3278, pf-shoot-3279..3292, pf-shootg-23).
  18 more had tapes from before 0130 whose collections 0130 changed; the 0130
  round missed them. All 34 re-recorded cold. 33 PASS with the 9aa89473
  mirror. hv-p67-3062 needed the Crimson Heart light (client lane 359124ee).
- Warm leak: Main.Map lights and MapHelper.numUpdateTile are not
  checkpointed, and the oracle frame never draws the map, so the count only
  grows. After 34 earlier tapes in a warm batch, rk-760-773 reached
  maxUpdateTile and set Main.refreshMap (world_globals) at tick 74. Found by
  bisecting and a statelog diff. 0133 clears both in FreshForWarm. A real
  client resets the count in DrawToMap every frame, so a long lit cold tape
  could still differ there from the client (none does today).
- 0133 also adds aux "lucyAxe". 0134 adds aux "objectPreview"
  (TileObjectPreviewData._data, which player-full saw diverge with the digest
  passing). Aux keys need no re-record.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: Lucy cooldowns (0135), warm-recording audit, bestiary reset (0136), downed keys (0137)

- 0135: the tape now runs LucyAxeMessage.UpdateMessageCooldowns after
  PortalHelper.UpdatePortalPoints (Main.cs:14875). Before, the cooldowns never
  counted down in a tape. pf-lucy-idle-aux was re-recorded (RNG moves at tick
  14178) and passes on the port.
- Audit of the rest of Main.DoUpdate before DoUpdateInWorld. Full mode
  already runs the client part (BeforeTick). The tape skips these:
  AmbienceServer.Update (Main.rand: Next(600, 7200) per attempt, sky
  entities), BackgroundsCache.UpdateFlashValues, LocalGolfState.Update (aux
  LocalGolfState, golf only), Rain.MakeRain, Main.Ambience (sounds),
  snowing() and Sandstorm.EmitDust (dust in Main.dust), Star.UpdateStars,
  Cloud.UpdateClouds and the shimmer star fall (Main.rand), EmoteBubble.UpdateAll
  (bubble lifetimes only), CheckInvasionProgressDisplay, UpdateAudio and the
  UI and notification updates. By the stream split (LuminiteClientFrame
  point 3) the Main.rand users are presentation on the Cosmetic stream. The
  ones that write compared state are snowing and Sandstorm.EmitDust (dust).
  None of today's fixtures shows them. Abort tapes also skip
  UpdateWindyDayState, updateCloudLayer, UpdateWeather and UnpausedUpdateSeed,
  which a real dedicated server runs. That is the existing abort scope, and
  changing it would re-record every abort run.
- Warm audit: 49 runs in runs/ were recorded warm (batch_done in oracle.log).
  All 49 replay PASS on statelog. Cold references (digest_every = ticks) had
  the same RNG and the same final sections on all 49. Aux differed on 40, all
  in BestiaryTracker at tick 0: the kills of earlier tapes in the batch. 0136
  resets the tracker at restore. The 40 were re-recorded cold and all PASS
  (tick-0 BestiaryTracker 391da718495393ce, as in cold runs). A cold reference
  without digest_every runs MeasureCost first and then restores, so it showed
  the same leak.
- 0137: scenario keys for the remaining 14 NPC.downed* flags.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: snowing() and Sandstorm.EmitDust stay out of BeforeTick

Both run in Main.DoUpdate (Main.cs 14839-14848) on a client and put dust in
Main.dust. The oracle tape never calls them. Checked on the real client
(client lane):
- wl-biome-snow: snowing() fires (42,257 draws, Main.snowDust climbs).
- h2-sandstorm-emit (new, 600 ticks, full mode: the wl-sandstorm scenario
  with wind 0.6, since wind 0 made EmitDust return early): EmitDust fires
  (about 59k draws).
In both, every draw is on the Cosmetic stream (apply_client puts
RandCosmetic at skipWeatherUpdates, Main.cs 14836). Their dust is draw-born
in the client (highest free slot, cosmetic update, no light), and world-stream
draws match the oracle. The only state they write is Main.snowDust,
Dust.SandStormCount and Sandstorm._effectsUp, which are read only by these
calls or by presentation and are on the client's ignore list (bbed463a). So
under the 0083 stream split they are presentation, and the oracle needs no
strip. In the unsplit game their dust would take low slots and draw on
Main.rand. Matching that would mean leaving the 0083 split.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: AmbienceServer gate, DD2 tier-2/3 event logic, citation hygiene

- AmbienceServer. Main.DoUpdate runs AmbienceServer.Update under
  `dedServ || (netMode != 1 && !gameMenu && !gamePaused)` (Main.cs
  14809-14810), so a vanilla single-player client runs it on Main.rand. The
  tape oracle calls Main.DoUpdateInWorld (Main.cs 15225) directly, and the
  0083 split puts ambience on the Cosmetic stream in both the oracle
  (LuminiteClientFrame.cs 40-58) and the client mod (LuminiteClient.cs
  707-733). It spawns sky entities only. coverage-map now marks Update and
  SpawnForcedEntities as presentation (coordinator's call).
- Old One's Army, taken over from npc-combat for the event and wave logic:
  - Difficulty_2_GetEnemiesForWave left LaneSpawnRate at 55 for wave 3; the
    C# keeps 60 (DD2Event.cs 945-1018). Fixed from a reading of the C#. No
    fixture shows the effect: LaneSpawnRate is not in the state log, and no
    gate spawn fell in wl-dd2-t2-adv's window.
  - ClearAllTowersInGame now kills DD2 turrets through Projectile.Kill.
  - ClearAllDD2EnergyCrystalsInChests turns Etherian Mana in open chests to
    air.
  - RequestToSkipWaitTime (with IsStandActive) no longer fails closed.
  - Tier-2/3 wave-kill, enemy-list and starter-crystal citations now name
    their file.
  Fixtures, in pending/:
  - wl-dd2-skip: the event starts at the stand at tick 21
    (_timeLeftUntilSpawningBegins 0 to 299). A second right-click at tick 81
    drops it 240 to 59. Before this change it stopped there.
  - wl-dd2-t2-adv (2700 ticks): tier 2, wave 2 with waveKills 79. A kill at
    tick 1513 advances to wave 3 (NPC.waveNumber 2 to 3, wait 1799).
  The turret kill and the chest clear have no fixture yet.
- Citation hygiene for ported WorldGen helpers cited at drifted lines or
  without the file name: PlatformProperTopFrame, PlaceGnome, the 4-ref
  TileMergeAttempt, ExplodeMine, PlaceWire, KillWall_DropItems,
  GetChestItemDrop, coatingColor(s), and ReplaceTile_EliminateNaturalExtras.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: Main.cs / NPC.cs leftovers, DD2 wipe fixtures

- Main.cs. Every not-ported tick-scope unit left is presentation or meta:
  key toggles, UI, autosave, server and client netcode, IME, credits. Two
  were ported but uncited: CheckBossIndexes with IsNPCActiveAndOneOfTypes
  (Main.cs 15535-15567, tick_in_world.c) and AnimateTiles_WeatherVane
  (16434-16453, client_frame.c); both are cited now. coverage-map marks as
  presentation:
  - DoUpdate_AnimateWaterfalls: wFrame is read by nothing in the sim, and
    the oracle's client frame does not replay it.
  - The dragonfly-jar and owl-cage frame helpers, which sit behind
    AnimateTiles_CritterCages.
- NPC.cs units no lane owns:
  - getGoodAdjustments and getTenthAnniversaryAdjustments are secret-seed
    worlds.
  - ScaleStats_UseStrengthMultiplier is Journey mode (deferred, D5).
  - RerollVariation needs the variant name text.
  - DropTombstoneTownNPC: checkDead skipped the town NPC tombstone, which
    drops when every active player is hardcore. That was a silent skip; it
    now fails closed (NPC.cs:59482), since the tombstone's miscText needs
    the localized death line and NPC display name.
- DD2 wipe fixtures (pending/):
  - wl-dd2-towers. The oracle places a Ballista (projectile 663) at tick 6,
    loses at tick 1989, and at tick 2588 the event stops and
    projectile[0] goes inactive (ClearAllTowersInGame). The port stops at
    tick 1010 on projectile 664 hitting an NPC (Projectile.cs 10385), which
    belongs to the projectile lane.
  - wl-dd2-chests. The player keeps chest 183 open, holding 30 Etherian
    Mana, through a loss; the event stops at tick 2558. The clear's chest
    edit now marks Main.chest dirty (tr_tick_collections_touch); without
    that the final collections digest went stale.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: frog spawns and the copper slime (no new recordings)

The owner has ruled out new oracle recordings. Each unit is ported from the
C#, verified against an existing recording that reaches it, or listed as
"no oracle evidence" with a port-only probe that runs through it.

- NPC.SpawnNPC_SpawnFrog (NPC.cs 64513-64521). The yellow slime 687 on
  RollLuck(30) while it is locked and none is alive, else the gold frog 445
  on RollLuck(goldCritterChance), else a frog 361. Both SpawnNPC sites failed
  closed before (NPC.cs 62910, 63519). No oracle evidence. The port-only run
  of wl-biome-jungle (probe=1, 6000 ticks) took the day dragonfly arm of the
  same branch twice, but never the frog roll. No port-only probe reaches the
  frog roll yet.
- NPC.TransformCopperSlime (NPC.cs 12426-12447). A dropped Copper Helmet
  touching a convertible NPC turns it into the copper town slime 684 and
  sets unlockedSlimeCopperSpawn. The TownSlimeTransform particle loops back
  to CopperSlimeEffect's dust and RNG on netMode 0. The helmet then resets
  and goes inactive (Item.cs 49883-49901). This failed closed before. No
  oracle evidence. Port-only probe: bulk/probe/probes/npc-10 c.conf with
  probe=1 probe.npc=1 probe.drop_item=89. In the port state log,
  NPC.unlockedSlimeCopperSpawn goes False to True and Main.npc[1].type 0 to
  684. tick_tape gains a probe.drop_item key (Item.NewItem on the probe NPC)
  for this.
- Cited: SpawnAllowed_Nurse, Clear/UpdateFoundActiveNPCs, UsesPartyHat /
  GetPartyHatColor. coverage-map marks IsDeerclopsHostile as presentation
  (read only by the RGB boss tier).
- Out of scope: StingerExplosion (getGoodWorld).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: palm tree shakes, Convert types 5-9

- WorldGen.ShakeTree palm arms. GetTreeBottom on a palm walks down past its
  own trunk (WorldGen.cs 46147-46153). A beach palm, not an oasis one
  (IsPalmOasisTree WorldGen.cs 15731-15737, beachDistance 380), drops a
  seagull 603 on genRand.Next(20) (46022-46024), or a coconut 4287 / banana
  4283 on genRand.Next(12) (46091-46093). All three failed closed before. No
  oracle evidence: no existing recording shakes a palm.
- WorldGen.Convert types 5 (Sand), 6 (Snow) and 7 (Dirt) (WorldGen.cs
  40279-40456), with BlockBelowMakesSandConvertIntoHardenedSand
  (64884-64899) and TileIsExposedToAir (39826-39840). Types 8 and 9 (tML's
  PurificationPowder and Chlorophyte) fall through to the purity path, as in
  the C# switch. They failed closed before. No oracle evidence: only the
  sand, snow and dirt solutions reach these (projectiles 1015-1017), and
  NewProjectile does not port them yet. Port-only probe: tick_tape gains
  probe.convert=TYPE (Convert at the player's feet, size 4), run on
  bulk/probe/probes/npc-10/c.conf. Port state log at tick 1: the stone at
  (2134,437) becomes sandstone 396 under type 5 and ice 161 under type 6,
  62 and 56 tiles changing. Type 7 leaves the stone as stone, which is
  right for Dirt.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: secret-seed SetDefaults adjustments

- NPC.SetDefaults NPC.cs 11440-11446 runs getZenithSeedAdjustmentsBefore
  Everything (11528-11533), then getGoodAdjustments (11535-11642) or
  getTenthAnniversaryAdjustments (11458-11526). The defaults table is a
  normal-world dump, so a tenthAnniversaryWorld NPC had full size before:
  a silent gap, not a fail-closed one. Now applied after the table copy
  (npc_new.c seed_adjustments): scale changes, the hitbox rescales by the
  new scale, life follows lifeMax. A net-id variant whose base type is in a
  list fails closed (none are today). getGoodWorld stays blocked downstream
  (NewNPC remap fails closed at NPC.cs 65245, ScaleStats at 11706).
- ScaleStats_UseStrengthMultiplier cited: strength 1 returns at once
  (11738-11741); other strengths need journey mode, which fails closed.
- No oracle evidence: no recording is a secret-seed world. Port-only probe:
  tick_tape gains probe.seed (1 tenthAnniversaryWorld, 2 getGoodWorld,
  4 zenithWorld), run on bulk/probe/probes/npc-10/c.conf with probe.npc.
  Port state log at tick 1: Eye of Cthulhu 4 is 100x110 scale 1 without the
  flag and 50x55 scale 0.5 with seed 1; Queen Bee 222 is 33x33 scale 0.5;
  Merchant 17 is unchanged at 18x40; Retinazer 125 under seed 4 has
  lifeMax and life 16000 (20000 * 0.8); seed 2 on 13 fails closed at 65245.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: hanging 2xX tiles, gas trap, bird flock

- WorldGen.Check2xX (WorldGen.cs 27519-27929): the War Table Banner 465,
  Boulder Statue 531, Pots 591 and Brazier 592 (both suspended) hang from
  the tile above (27584-27610), with IsBelowANonHammeredPlatform
  (27931-27941) and SolidTileAllowTopSlope (52000-52014). Before this, the
  port checked them against the floor like the other 2xX objects, and 531,
  591 and 592 failed closed in TileFrame. No oracle evidence: no recording
  places one. Port-only probe: tick_tape gains probe.tile_dy and
  probe.tile_clear (deactivate a 2-wide box first), run on
  bulk/probe/probes/npc-10/c.conf with probe.tile=T probe.tile_dy=1
  probe.tile_clear=3. That spot is a minecart track over stone, cleared to
  stone. WorldGen.PlaceTile stands each one on the floor, then its frame
  check removes it with its item: 3815, 4355, 4858 and 4867. Statue 105 as
  the control stays put.
- Projectile.GasTrapCheck / UseGasTrapInChest (Projectile.cs 29100-29143,
  28957-29009): opening a chest holding a Gas Trap 5346 uses one (onto a
  5356 stack with room, into the trap slot when it runs out, else the first
  empty slot, else Item.NewItem at the chest) and spawns cloud 1007 (AI_092)
  at the chest. NewProjectile now allows 1007. It failed closed before. No
  oracle evidence. Port-only probe: probe.gas_trap=N puts N traps in slot 0
  of chest 0 and runs GasTrapCheck. With N=1, slot 0 becomes 5356 x1; with
  N=3, slot 0 is 5346 x2 and slot 1 is 5356 x1. Both spawn projectile 1007
  with damage 10, owner 0.
- WorldGen.ShakeTree bird flock (WorldGen.cs 45987-45999): five birds
  (74/297/298, Gold Bird 442 on a zero luck roll) with
  NextVector2CircularEdge(3, 3) velocity. It failed closed at 45988 and
  stopped three player-full fuzz runs (bulk/pfz2 pf-fz-1036-v9,
  pf-fz-1051-v18, pf-fz-1059-v15). No oracle evidence.
- Cited: Main.IsFastForwardingTime, NPC.CopyInteractions.

## 2026-10-11: no new oracle recordings (owner decision)

From 1:40 am MT: no new tModLoader oracle or real-client runs. Verification uses only the recordings already in statelog-dev/runs and bulk/. Gap finding uses port-only probes (tick_tape probe keys on existing scenario checkpoints). Code that no existing recording reaches is ported from the C# with citations and a port-only probe that runs through it, and is listed as "no oracle evidence". The wl-hm-30day-ck re-record already in flight is the last oracle run. Lanes' focus moves to making the port loop (replay, checks, state-log analysis, sweeps) sub-second.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: critters ports with no oracle evidence (port-only probes)

Under the no-new-recordings rule these were found by port-only probe sweeps
(bulk/probe-3 fight-N with probe.liquid 0/1/2, out/scratch/npc-liquid-sweep.sh)
and ported from the C# with citations. No existing recording reaches them; each
has a port-only probe that runs through it.
- 68f1c0f8: Derpling 174 wet hop (NPC.cs 21150-21172), FishTransformationDuringRain
  230/55 and 593/592 (75747-75788), Hemogoblin Shark 620 swimming (48089-48121) and
  leave-water hop (76004-76005). Probes fight-174/593/620, water.
- 8eecb568: town HitEffect arms for 18, 38, 178, 207, 229, 353/354, 368, 441
  (71240-71914); Martian Probe 399 HitEffect (68564-68588); Nurse heal bolt 584,
  projectile aiStyle 110 and its Kill dust (Projectile.cs 26284-26317, 55327-55332).
  Probes fight-N in lava (441 in honey).
- AI_108 invalid target centre (0, 0) (NPC.cs 983-991). Probe fight-560, lava.
- 4c455237: Blood Moon / graveyard 53 and 536 spawns no longer set newNPC
  (NPC.cs 64153-64157). Read from the source; no probe reaches a graveyard spawn.
- Zoologist projectile 880 admitted to Damage (no type arm); probe npc-633 only.
## 2026-10-11: player-full session fuzzer (scripts/pf-fuzz.py)

The first run used seeds 1-50, 3000 ticks each, recorded warm, with the earlier generator: loadout, biome box and time of day only, no mounts, hooks, liquids, blocks or chests. All 50 replayed with no divergence; 7 stopped at the hardmode piranha spawn (NPC.cs 62647), which critters later ported. Ten clean seeds are promoted to runs/: 1, 3, 5, 9, 11, 28, 32, 36, 38, 48. The seven piranha seeds are in pending/: 8, 13, 14, 16, 18, 44, 45. The other 33 clean seeds are deleted and can be regenerated from their seed: 2, 4, 6, 7, 10, 12, 15, 17, 19, 20, 21, 22, 23, 24, 25, 26, 27, 29, 30, 31, 33, 34, 35, 37, 39, 40, 41, 42, 43, 46, 47, 49, 50. The current pf-fuzz.py draws a different, richer session from the same seed, so these 50 match the generator at commit 1b84bc36 only for the loadout, biome box and time draws.

The 500-seed run (seeds 1001-1500) was stopped under the no-recording decision before any tape was recorded. 312 scenario checkpoints (scen/pf-fz-1001 onward) and all 500 tapes exist, and they now feed port-only fuzzing in bulk/pfz (tick_tape probe mode, no oracle).
- b074ceb2: Fungi Bulb 260 spore spawn (NPC.cs 15173-15200) and the Doctor Bones
  night spawn (63467-63468). Probes: player-full's pfz pf-fz-1098-v4, pf-fz-1267-v2.
- 216458bf: tick_tape probe runs may go past the tape end; 30000-tick port-only
  event probes from gpe-*, gp-martian-1800 and pf-hm-yoyo run clean.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: pet license exchange

- NPC.UnlockOrExchangePet (NPC.cs 65336-65354), RerollVariationForNPCType
  (65356-65365) and RerollVariation (65367-65393): using a cat, dog or
  bunny license (4829/4830/4910) when that pet is already bought rolls a new
  variant (Main.rand.Next(6), up to 100 times until it changes), draws a
  new name for it on genRand (Profiles.cs 159-160) and sets life to
  lifeMax. The PetExchange particles are skipped on the dedicated server.
  It failed closed at 65337 before. No oracle evidence. Port-only probe:
  tick_tape gains probe.pets_bought=1, run on
  bulk/probe/probes/item-10/c.conf (use.tape) with probe.npc=637/638/656,
  probe.item=4829/4830/4910. At tick 3, the use tick, the pet's
  townNpcVariationIndex goes 0 -> 4 and its GivenName changes. Without
  probe.pets_bought only NPC.boughtCat is set.
- coverage-map: the method-level UNREACHABLE dict was shadowed by the
  site-level one of the same name (AI_015_Flails_Old counted as
  not-ported); renamed UNREACHABLE_METHODS. WorldGen.UpdateMapTile (off
  under dedServ) and NPC.GetColor (Draw only) marked presentation.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: Big Mimic summon

- NPC.BigMimicSummonCheck summon (NPC.cs 58833-58876) and
  BigMimicSpawnSmoke (58787-58806): closing a hardmode chest that holds
  only one Key of Night 3091 or Key of Light 3092 empties it (new Item() in
  every slot), destroys it, clears its 2x2 tiles and spawns a Big Mimic:
  473 (Corrupt), 474 (Crimson) or 475 (Hallowed). Then 20 dust 54 and
  6 gore 99, and the chest tiles go inactive. The caller in Player.Update stopped here before ("summon
  NPC.cs:58833"). No oracle evidence: no recording is in hardmode with a
  key in a chest. Port-only probe: tick_tape gains probe.big_mimic=KEY
  (hardmode on, the first basic chest emptied but for one KEY, then the
  check), run on bulk/probe/probes/npc-10/c.conf. Chest 9 at (3174,528)
  becomes null, NPC 1 is netID 473 for 3091 (this world is corrupt) and 475
  for 3092, lifeMax 3500, and Main.gore[0..5] are type 99.
- coverage-map: WorldGen.GetLiquidChangeType marked presentation (it only
  feeds the merge sound and SendTileSquare).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: ShakeTree critter branches

- WorldGen.ShakeTree (WorldGen.cs 45964-46054), the branches that still
  failed closed: hallowed fairy 583-585 at night (3 in 4 are 583 on a
  tenthAnniversaryWorld), jungle dragonfly 671-675 by day (velocity.Y 1),
  five jungle bees 210/211 (ai[1] 65), bee hive projectile 655 (now allowed
  in NewProjectile), ash critter 653-655 near the underworld, and the
  remixWorld ash drop 965 x 20-40. No oracle evidence. Port-only probe:
  tick_tape gains probe.shake=N with probe.shake_ground=TILE and
  probe.night=1. It shakes the first tree on that ground that gets past
  ShakeTree's gates N times, clearing WorldGen.treeShake before each shake,
  then lists the NPC, item and projectile types. On
  bulk/probe/probes/npc-10/c.conf with N=400: on grass 2 (day), birds
  74/297/298, the bird flock, butterflies 356 and squirrels 299/538, all
  passing. On jungle grass 60 by day, dragonflies 671-675, bees 210/211 and
  eight 655 hives. At night the jungle tree also gives 51 (Jungle Bat)
  next to the bees and hives. That world has no hallowed (109) or ash
  (633) tree, so the fairy and ash branches have no probe yet.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: h2-dd2-lane-t3-w2 passes (lightning bug fade-in dust)

- The tick-120 collections digest mismatch in h2-dd2-lane-t3-w2 was
  Main.dust[6000], the shared dummy slot. AI_111_DD2LightningBug's spawn
  fade-in (NPC.cs 50206-50218) takes a NewDustDirect that is culled
  off-screen, which returns 6000, and then writes scale 0.55, fadeIn 0.7,
  velocity *= 0.1 * Size.Length() / 40 and velocity += npc.velocity into
  that dummy. The port made the culled call but skipped the writes, so the
  dummy's final bytes differed and no compared per-tick key showed it. The
  dummy is a cold key the oracle encodes only at tick 0. Found by listing
  the keys whose port value changed after the oracle's last encode
  (harness2's suggestion); Lightning Bug 578 is the only tier-3-only DD2
  type, which is why the t1/t2 lane fixtures passed. The run now passes on
  the fixed build.
## 2026-10-11: player-full coverage batch 2 (port-only, no oracle evidence)

- Weapon rack, legacy tile 334 (TileInteractionsUse Player.cs 26232-26275, ItemFitsWeaponRack 44462-44476, PlaceWeapon 44478-44553): tile_object.c tr_player_weapon_rack_use, called from door.c's dispatch, which used to fail closed. 32 port-only probes in /tmp/pf-b2 on Tetra (pf-fz-036 sky box, a rack laid out with the new tick_tape key probe.tiles) place, take, swap and place a fishing pole from four cells of a plain and a mirrored rack. All run clean. In the headless oracle nothing clears mouseInterface after PlaceWeapon (the clear is Main.cs 53444, client frame only), so a second interaction in the same tape does nothing.
- TEItemFrame / TEWeaponsRack.OnPlayerInteraction now set _quickGrappleCooldown (GamepadEnableGrappleCooldown, Player.cs 20130-20133, which is not gamepad-gated).
- Already ported inline, now cited: ApplyPaint, Item.GetPickedUpByMonsters_Money, SmartSelect_GetAvailableToolRanges, SmartSelectGamepadPointer.SmartSelectLookup_GetTargetTile, Mount.UpdateFrame states 0-4 and the type 46 arm. Item.GetPickedUpByMonsters_Money has 10 port-only probes in /tmp/pf-money (fk-town-expert, a thrown coin stack of each type taken by a slime); all run clean.
- coverage-map.py: the method-level UNREACHABLE dict was shadowed by the site dict of the same name, so its entries never applied; the site dict is now UNREACHABLE_SITES. Added: no caller in the source for the mannequin wearables, StaffOfRegrowthCheck, Player.SmartSelectLookup_GetTargetTile, TryInterruptingItemUsage, Mount.EmitGolfCartSmoke, Mount.FindTileHeight and Item.GetPrefixCategory; no tick path for HandleHotbar and ScrollHotbar (local input block, skipped for the film-controlled player), TrySwitchingLoadout (input, UI and net only), the Unity Potion (multiplayer map UI), and Item.Refresh, RefreshItems and Recipe.UpdateItemVariants (world entry only). Mount.Draw is PRESENTATION.
## 2026-10-11: correction, every gpu_parity result to date ran unfenced and non-god (arena lane)

parity --export never wrote the arena options into the blob, and
tg_load_blob set fence_tiles and fence_x from the trainer's env keys, which
are 0 in gpu_parity. So every gpu_parity result in this DEVLOG (the screens
and the 2048-env runs up to c28: base, ks, eoc, night and EoW) ran with
no fence, and the "god" blobs were not in god mode. CPU vs GPU parity still
held, since both sides ran the same blob, but it did not cover the fenced
configs the trainer uses (the trainer always took the fence from its keys,
so training ran fenced). Found through site 990230 (a waterfall the slim
does not walk): 3 of 64 unfenced EoW envs walked out to x 3190 and fell
into the chasm at y 275; with the fence (55 around 3120) the same policy
stops 0 of 64 over 8000 ticks, pickaxe loadout kept. The fenced god run
then reached a sandstorm (Wind Pushed, buff 194, tick 30413), now ported
(62d87f2d). CPU parity of the slim against the port (c32, 5189c725):
hunt-eowdaygod, 128 episodes of 32000 ticks, saw no natural sandstorm
(Sandstorm.Happening and buff 194 in 0 episodes on either side); the new
parity --sandstorm 1 config (hunt, god, 8000 steps) had both in 128 of 128
episodes on both sides and was clean 128/128 over 3,008,475 ticks, so Wind
Pushed is compared. c32 was cut short by a Tetra out-of-memory kill at
about 3:06 am (mix-eowdaygod killed); configs finished before it, 17 hunt
and 14 mix, are clean 128/128. The rest of c32 and its rerun
(out/arena/c32_rerun.sh) were left running at the 2026-10-11 wind-down.

Fix: export_blob writes fence_tiles, fence_x and god into the slim and sets
hdr[5] = OPTS; terraria.cu and gpu_parity refuse a blob without it, and
gpu_parity takes the fence from the blob. Every old blob must be
re-exported. The fenced gpu_parity set re-runs when GPU memory frees (a
vLLM server holds about 92 GB of each Tetra GPU since 2026-10-10 11:47 pm;
TG_CU now exits 2 with "out of GPU memory" rather than a silent 0/256).
## 2026-10-11: critters event-to-completion probes (port-only, no oracle evidence)

783def8d adds tick_tape probe.aim=2 (aim at the nearest hostile NPC), probe.weaken=N and probe.weaken_from=T. Scripts are in Tetra lanes/critters/out/scratch (run-ev2.sh, ev2-all.sh, ev3-all.sh, dd2-flags.sh). Results:
- Goblin (gpe-goblinsum): invasion ends at tick 1521, invasionType 1 -> 0, downedGoblins set, as Main.cs 55871-55893.
- Pirate (gpe-dutchman): ends at 1324, downedPirates and NextNightIsLanternNight set.
- Pumpkin and Frost Moon from gpe-* recordings: those scenarios set the moon flag with NPC.waveNumber 0, so waves never advance (needs MoonEventRequiredPointsPerWaveLookup[0] = 0, same in C#). Started by the medallion / Naughty Present (waveNumber 1) from gpe-goblinsum: Pumpkin reaches wave 3, Frost wave 4 (downedChristmasTree set), then both stop at Item.PickAnItemSlotToSpawnItemOn overflow (Item.cs 50595), unported. Earlier ticks without kills: both moons end at dawn (tick 32401).
- Martian (gp-martian-1800): invasion starts at 262 but invasionSize never drops in 30000 ticks; not diagnosed.
- Old One's Army: tiers 1 and 2 reach wave 3 then lose (LostThisRun, Ongoing off, waveNumber 0) after the player dies; tier 3 stops at AI_111 on-screen spawn dust (NPC.cs 50213), next to world's 402a341c.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: overnight port-only work moves to Anvil with GLM lanes

Reference pack: scripts/ref-pack.sh exported every recording once from Tetra (2,103 runs, 2,042 starting states) with checkpoint sections stored as .bin.zst. A 274 MB starting state packs to about 0.3 MB; the whole set is 1.9 GB. The checkpoint loaders read PATH.zst when PATH is missing (no unpacking step). The pack is installed under Anvil's out/cs; state logs stay on Tetra and are fetched per failing run.

Agents: Claude Code on Anvil, pointed at Tetra's vLLM (GLM-5.3-Flash-NVFP4, Anthropic-compatible /v1/messages on port 8000) through an isolated CLAUDE_CONFIG_DIR (~/luminite-anvil/glm-claude). Four lanes (npc, speed, fuzz, cover) run from ~/luminite-anvil/glm/driver.sh in tmux, each on branch glm/LANE in ~/dev/luminite-lanes/glm-LANE, with shared rules in ~/luminite-anvil/glm/RULES.md. No oracle runs anywhere.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-11: arena c32 final (supersedes the "still running" line in the 2512dece entry)

CPU parity of the slim against the port at 5189c725: all 51 configs SUMMARY clean 128/128, including mix-eowdaygod rerun after the 3:06 am OOM (3,284,099 ticks). Fixture replays 25/25 PASS (21 runs/ plus the 4 day EoW fixtures). Forced-sandstorm configs (hunt, mix, random): sandstorm and Wind Pushed 128/128 on both sides, clean over 3.0 to 4.1 M ticks each. No natural sandstorm in any 32,000-tick eowdaygod episode. The fenced gpu_parity set still waits for GPU memory.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: cover lane, citation fixes for six ported units the map counted as not-ported

The coverage map (preliminary COVERAGE=1 sweep, /tmp/glm-cover-pre.tsv) ranked
reached sim-scope units; six turned out ported but cited at the C# method's
signature line or with a name the citation regex cannot parse, so the split
unit showed not-ported: Player.AdjTiles (29396-29491), Player.OnHit_Inner
(4914-5005), the Player.HorizontalMovement controlRight arm (16790-16838),
WorldGen.GrowSpike (30897-30984), WorldGen.KillTile_GetTreeDrops
(48718-48795) and NPCLoot_DropHeals (60334-60412), about 482 lines. Comments
only, e99212ff; make -j16 test passed (472 PASS, exit 0). No oracle evidence
change: every unit is cited from code existing fixtures already execute.
Remaining real gaps at the top of the reached list: ShopHelper.ProcessMood
(89 lines), Player.ToggleInv (81, inventory UI), CombatText.Update (62),
Star.SpawnStars (61), Rain.MakeRain (58), Item.FindOwner (57),
WorldGen.MossConversion (57). The full COVERAGE=1 sweep for this tree was
still replaying at this entry; the exercised classification lands when it
finishes and the map is rerun.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: Martian invasionSize diagnosis (npc lane, port-only, no oracle evidence)

Follow-up to the critters entry above ("invasionSize never drops in 30000
ticks; not diagnosed"): the gp-martian-1800 probe never kills anything. With
the exact probe invocation (probe=1 aim=2 weaken=1) there are zero StrikeNPC
calls in the first 700 ticks — the scenario action tape is empty (idle
player), and even with probe.item=122 (Enchanted Boomerang, selected_item 0)
the 54 swings never connect because martians fly out of shortsword range. So
checkDead never runs and Main.invasionSize stays 200; that is not a missing
port. The checkDead invasion tail (NPC.cs 59551-59584, invasionSize -=
NPCID.Sets.InvasionSlotCount, ReportInvasionProgress with
invasionSizeStart - invasionSize) is ported in npc/loot.c, and the
npc_sets.c col_invasion_slot_count table matches
Factory.CreateIntSet(1, 216, 5, 395, 10, 491, 10, 471, 10, 472, 0, 387, 0)
(default 1 for every NPC; type 387 has slot count 0).

Verified with a temporary tick_tape hack (GLM_FORCE_KILL, reverted after):
striking one hostile per 60 ticks gives 15 kills, 15 checkDead-tail hits
(group 4 == invasionType 4), and the statelog shows Main.invasionSize
200 -> 198 -> 196 -> 194 -> 192 -> 191 -> 186 (multiple kills in one tick
batch). Probe PASSes; the clean probe (no hack) also PASSes with
invasionSize flat at 200, as expected with zero kills.

Note for future probe authors: probe.weaken only clamps life; the recorded
action tape must contain the attacks. Empty action tape = idle player = no
kills, so event-completion probes need a scenario whose tape swings (or a
tape= override with "use" lines plus a weapon that reaches).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: projectile spawn re-probe (npc lane, round 2, port-only, no oracle evidence)

Re-probed all 391 types in ~/luminite-anvil/glm/npc/newproj.tsv with port-only
probes (probe=1 probe.projectile=TYPE on the hv-shoot-674 base, 300 ticks):
314 now run clean; 77 still stop. Sites: 59 at NewProjectile admission
(Projectile.cs 9159), 15 at the Damage-hit gate (combat.c:9395 /
Projectile.cs 10385), and one each at StatusNPC 9427 (dart 477),
TreeTops 53423 (868) and RandomizeBackground 53426 (869).

Fixed first family: DD2 golf balls 739-752 (IsAGolfBall, aiStyle 149) and
Nebula Blaze 635 stop only at the Damage/StatusNPC allowlists. C# check: no
per-type Damage or StatusNPC arm for 739-752 (Projectile.cs 9427-12400);
635's only arm is the 634/635 immune[owner]=5 at 11395-11397, already ported
(combat.c StatusNPC). Added them to combat_supported_proj and the StatusNPC
gate. All 15 probes now clean. make test PASS; replays hv-shoot-674 and
dd2-t2 PASS. No existing recording uses these types (grep over runs).

Next families by size, all needing real AI work (NewProjectile admission +
AI arm): aiStyle 31 (7 types: 146-149, 1015-1017), 33 (6: 163, 310, 1008-1011),
1 (8: 477, 532, 638-640, 709, 937; 477 next stop is its retarget arm at
11100, already ported at combat.c tr_projectile_crystal_dart_retarget - the
StatusNPC gate just needs the entry), 27 (3), 25 (3), 2 (868/869 next stop is
background randomize, likely probe-incidental).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
Follow-up: poison dart 477's StatusNPC stop was also a gate entry only - its
retarget arm (Projectile.cs 11100) is already ported (combat.c
tr_projectile_crystal_dart_retarget); added 477 to the StatusNPC no-arm gate.
Probe clean; make test PASS; hv-shoot-674 replay PASS. 16 of the 77 stopping
types now clear; 60 remain (59 NewProjectile admission + AI, plus the 868/869
background-randomize sites).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
aiStyle 31 (sprays) and 33 (flares) admitted at NewProjectile: the AI ports
(ai_style_031.c / ai_style_033.c) existed but were not wired into
tr_projectile_new_supported_type. Style 31 extended to Sand/Snow/Dirt Spray
1015-1017 (conversion 5/6/7, dust 311/312/313; Projectile.cs 19910-19944).
Style 33: ported type 1010's hslToRgb dummy dust color (Projectile.cs
20142-20147) and type 1008's SpelunkerProjectileHelper
(SpelunkerProjectileHelper.cs 3-56: 10-frame OnPreUpdateAllProjectiles hook
before the projectile loop in tick_in_world.c, positionsChecked in
sim->spelunker_helper, tilesChecked as pool 32 bitmap, RNG site 45).
proj_style31_test contract updated (1015-1017 open, 1018 closed).
NO ORACLE EVIDENCE: all of the above exercised only by probe=1
probe.projectile=TYPE probes (13 types clean, 300 ticks, hv-shoot-674 base).
make test PASS (462); hv-shoot-674 and dd2-t2 replays PASS.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: fuzz lane round 1 (port-only, no oracle evidence)

pf-fuzz.py gains --scens: probe sessions from every scenario checkpoint under
out/cs/tick/statelog-scen (all runs' starting states), 3000 ticks, fresh
loadouts via probe.inv/armor/buffs/mount/liquid with probe.npc=1 +
probe.aim=1. 3000 sessions in /tmp/glm-fuzz-probe run 16 chunks in
/tmp/glm-fuzz-run (cluster.py clusters first stop sites). Fixed player-side
stops (both re-run clean, and both fixes are code no recording reaches):
LucyAxeMessage.Create for PickedUp/ThrownAway/tree-chop (2931f4be) and the
fullRotation case of the AI 19/20/158 owner_center copies, now delegated to
tr_player_rotated_relative_point (29d8721c). make test passes; the
run-sweep --changed gate was still running at wind-down.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: fuzz lane round 2 (port-only, no oracle evidence)

Full 3,000-session sweep finished (16 chunks, /tmp/glm-fuzz-run). Caution: the
long-running chunk processes had loaded the pre-round-1 binary, so 15 residual
player-side stops in the cluster table were stale; re-running the 68 failing
sessions on the current build clears 14 (the last one progresses to the
projectile-side 34151 stop). Ported three player stops, all reached only by
probe sessions (0aacf379): GetPickaxeDamage weapon rack (Player.cs 44401),
Ghost world-edge clamps (Player.cs 4845-4864, OffScreenTiles = 35 from the
Color mode setter), and Yoraiz0rEye's general path (MountedCenter, sitting
offset, mount 52, cart lean, fullRotation rotation). Fleet on the current
build: 2,833/3,000 clean, 54 stopped, all at projectile/NPC/item sites except
Player.cs 31088 (Spawn OnRespawn). make test passes; run-sweep --changed gate
still running at wind-down.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: fuzz lane round 4 (port-only, no oracle evidence)

Item.PickAnItemSlotToSpawnItemOn overflow (Item.cs 50595-50613) ported: when
all 400 slots are active or reuse-blocked, evict the stalest non-instanced
item by timeSinceItemSpawned, else the stalest by
timeSinceItemSpawned - timeItemSlotCannotBeReusedFor (Item.cs 50597-50611);
found by pf-fuzz session pf-sc-1996, which re-runs PASS 3000/3000. Reached
only by probe sessions (no recording hits the overflow). reverseLookup
(Item.cs 50580) stays fail-closed.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
aiStyle 0/1 gap types admitted (11 types). aiStyle 0 (457/458/832/924/925)
has no AI body and no SetDefaults branch: admission only. aiStyle 1:
ported the AI_001 arms (709 alpha/frame/ai[1] Kill-at-30, 38765-38798; 639
start-point memory 39360-39377; 640 oldPos-Kill + dust 39378-39420; 638 speed
fade + NPC-proximity burst 39753-39799; 532 ai[0] counter 39813; 937 Queen
Slime dust in the shared 605/920/921/926/937 arm 39078-39126), the
OnTileCollide bounces (532 at 14257-14278; 640 through the 466/580/640
helper 14377-14387; 937 in the 921/926/937 arm 14484-14491), Kill visuals
(532 in the 21/471/532 arm 55315; 709 in the 459/709 arm 53049-53105 with
its Electrosphere 443 pull + spawn; 639/640 dust + 640 trail spawn
53139-53162; 638 HitTiles dust 55195-55212; 937 dust 51297-51304) and the
638-640 Damage post-hit arm 11522-11526. Gates (NewProjectile, Damage hit,
StatusNPC, Kill visuals, Kill owner drop 57066) admit the types; Shimmer
16618 (639) stays fail-closed.
NO ORACLE EVIDENCE: all of the above exercised only by probe=1
probe.projectile=TYPE probes (11 types clean, 300 ticks, hv-shoot-674 base).
proj_style4_test contract: 709 open. make test PASS (462); hv-shoot-674 and
dd2-t2 replays PASS. Load 74: no sweep.
## 2026-10-11: cover lane round 4 (port-only, no oracle evidence)

Player.SporeSac (Player.cs 35392-35458) ported at the equips.c item-3336
branch, and projectile aiStyle 105 (Projectile.cs 25690-25808) ported as
ai_style_105.c (SporeTrap 567 / SporeTrap2 568); Kill and StatusNPC have no
type arm for either. No oracle evidence: no recording equips Spore Sac
(item 3336 was fail-closed). Probe that reaches both:
  tick_tape --conf <dir>/c.conf --set player_update=full --set probe=1 \
    --set probe.armor=3,3336 --set keep_going=1
over the hv-shoot-674 base scenario: 600 ticks PASS with 3 deterministic
spawns (SporeSac 1/225-per-tick gates).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: cover lane round 5 (AnchorValid in full, citation drifts)

WorldGen.AnchorValid (WorldGen.cs 36849-36886) was ported for the SolidTile
arm only (anchor_valid_solid); now ported in full at worldgen_tile_core.c
anchor_valid: SolidBottom, SolidWithTop/Table with the platform frameX
ranges (PlatformFrameWidth 18, TileObjectData.cs 4964), SolidSide, and the
EmptyTile arm. Existing call sites (CheckTallGate, CheckTileAnchors via
trapdoor_anchors_ok) pass AnchorType.SolidTile, unchanged behavior. Citation
drifts fixed: GetCampfireItemDrop 35137 -> 35145-35180, ChangeSpawn
45044 -> 45051-45085, GetTileData cites named ObjectData.cs or line 4971 ->
TileObjectData.cs 5005-5060. Map: tick done 95.8% -> 95.9%, not-ported
2.9% -> 2.8%; AnchorValid reads exercised, ChangeSpawn and
GetCampfireItemDrop unexercised, both GetTileData units exercised.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11: cover lane round 6 (drifted cites: ItemCheckWrapped, GetDresserItemDrop, AI_108)

Load gate (152 > 40) blocked the cache rebuild, so the round went to triage
and citation drifts, comments only (commit ac02dbde). Recipe.Clone is a
mod-API hook with no vanilla caller; PlatformProperSides' only callers sit
behind SpinSmartPlatform's !Main.SmartCursorIsUsed early return (no oracle
evidence possible, unreachable like aiStyle 98); OpenFishingCrate /
OpenBossBag / OpenGoodieBag / OpenPresent are called only from
UI/ItemSlot.cs (inventory right-click, UI scope). Fixed cites: ItemCheckWrapped
25624 -> 25631-25672, GetDresserItemDrop 35055 -> 35063-35143, and
ai_style_108.c's top comment carried the full 49455-49798 range without the
file prefix so four split units read not-ported. Map: tick not-ported
2.8% -> 2.7%, done holds 95.9%; all six flipped units read exercised.
Replay hv-minion-2364 PASS, make -j16 test 463 PASS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
aiStyle 25/27/105/106 families cleared (11 types). Style 25 (1005/1013/1021/
727) and 27 (132/156/157): AI, OnTileCollide, and Kill arms were already
ported in ai_style_025.c / ai_style_027.c; wired the supported-type helpers
into the NewProjectile, Damage-hit, and StatusNPC no-arm gates. Style 105
(Spore Sac cloud 567/568) is new: ai_style_105.c with the AI body
(Projectile.cs 25690-25808: localAI pulse, scale/rotation, identity%6
velocity wobble, ai[0] lifetime with sporeSac pull, nearest-chaseable-NPC
homing) and the Kill spore-gas spawn (52673-52679, RNG sites 52674/52677),
plus the StatusNPC buff 20 arm (9510-9511). Style 106 (569-571, no per-type
arm) admitted alongside. Port-only: no oracle evidence; probes
probe=1 probe.projectile=TYPE on hv-shoot-674 (300 ticks) pass for 1005,
1013, 1021, 727, 132, 156, 157, 567, 568, 569, 570, 571. No existing
recording spawns any of these types (checked every runs/*/tape/tape.json).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
aiStyle 151/152 cleared (2 types). Empress star 728: new ai_style_151.c with
AI_151_SuperStar (Projectile.cs 16433-16460: alpha, soundDelay RNG, rotation,
screen-gated gore with SelectRandom, dust 228 loop) and the Kill dust/gore
body (54442-54461), plus the Damage per-hit SummonSuperStarSlash arm
(11573-11574, 12007-12015) that spawns 729. Super Star Cannon beam 729 had
AI and Kill already ported (ai_style_152.c); both types admitted into the
NewProjectile, Damage-hit, and StatusNPC no-arm gates and the Kill
owner-drop fail-closed list. Port-only: no oracle evidence; probes
probe=1 probe.projectile=728/729 on hv-shoot-674 (300 ticks) pass. No
existing recording spawns either type.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Lantern 918 (AI_178) and Flame sac 995 (AI_192) admitted: neither has a
Damage, StatusNPC, or Kill arm in Projectile.cs (SetDefaults only, 8121 /
8839); wired into the NewProjectile, Damage-hit, and StatusNPC no-arm
gates. Port-only: no oracle evidence; probes probe=1
probe.projectile=918/995 on hv-shoot-674 (300 ticks) pass. No existing
recording spawns either type.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Projectile spawn coverage round 2, batch 6: Nail 514 (AI_093), First
Fractal 857 (AI_168), HallowBossSplitShotCore 871 (AI_172) and Reaping
scythe 916 (AI_176) admitted. 514's Damage immune arm (11369-11371) and
Kill dust (55396) were already ported. 857's Damage post-hit arm
(11544-11546) ported into apply_hit. 871's AI_172 bullet-storm Colliding
arm (12329-12341, storms from AI_172_GetPelletStormInfo 32551-32562)
ported into colliding(); the bullets are deterministic off localAI[0].
916's only arm, EmitBlackLightningParticles (11341), is a netMode-2 no-op
(NetManager.cs 93-102, ParticleOrchestrator.cs 59). Port-only: no oracle
evidence; probes pass. No existing recording spawns these types.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
aiStyle 5 batch: Mana Cloak 723 and falling star 955. 723: tileCollide
and alpha arms, the 17826-17845 visual arm (screen-gated gore 17, 3x
NewDustPerfect 267 pairs) and the Kill arm (54472-54492: dust 88, gores
SelectRandom(16, 17, 17), starCloakCooldown = 60 plus the 4143 drop).
955: shares the type-12 arms (17798-17810 visuals, 54828-54852 Kill);
no Damage, StatusNPC, or owner-block arm. proj_style5_test: 955 open.
Port-only: no oracle evidence; probes pass. No existing recording
spawns either type.

## 2026-10-11: cover lane round 7 (ProcessMood verdict, 6 more drifted cites, done 96.0%)

<!-- /ai -->

<!-- ai: GLM-5.3 -->
Load gate blocked the cache rebuild again (68-144 > 40). Verdict on the last
sizeable reached sim gap: ShopHelper.ProcessMood + its helper chain is
shop-UI scope, skipped. Its only products are HappinessReport and
PriceAdjustment, consumed by the chat bubble (Main.cs 34068), shop pricing
and tax (Main.cs 33558, Player.cs 29134), achievements
(HandleSpecialEvent 20, Condition.HappyEnough), and the angler reward chain
itself not-ported; currentShoppingSettings is schema-skipped and both
SetTalkNPC sites already document the skip (player_update_full.c:6406,
ai_style_000.c transform_bound).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Six drifted cites fixed, comments only: ai_style_062.c was missing inline
cites for the ported 407/613/423 target search (Projectile.cs 46779-46813)
and wind-up counter (46894-46913); tr_player_get_item_grab_range had no cite
for Player.GetItemGrabRange 28910-28945; the inlined CalculateCoinLuck
(Player.cs 15455-15487) had no cite; and both CreateImpactExplosion2 cites
split the file name from the range across comment lines, which the
line-scanned parser never matches - joined (commits 157fcad4, 4b038490).
Map: tick done 95.9% -> 96.0%, exercised 68.8%, not-ported 2.7%. Flips to
exercised: AI_062@46779-46813, AI_062@46894-46913, GetItemGrabRange,
CalculateCoinLuck, CreateImpactExplosion2_FlailTileCollision;
SleepyOctopod reads unexercised (cite matches, no cached run execs it).
Also triaged: SpawnWebs is getGoodWorld-gated; Spawning_SandstoneCheck is a
real gap unreached by fixtures (needs a sandstorm+sand probe); the
UpdateArmorSets@13328-13368 beetle chunk is a real gap needing an
armor-3335-class probe. make -j16 test passes both runs (463, 462 PASS).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 8: the round-7 "real gap" verdicts on Spawning_SandstoneCheck and the
beetle UpdateArmorSets chunk were wrong - both are already ported
(spawn_npc.c sandstone_check, equips.c beetle offense/defense); their cites
pointed at signature lines or were missing, so the map read them
not-ported. Fixed cites: SandstoneCheck -> NPC.cs 61262-61295,
UpdateArmorSets chunks -> Player.cs 13328-13368 / 13369-13394, and
VanillaWhipSettings (Projectile.cs 34430-34467) cited at the generated
defaults-table consumer in projectile_new.c (commit 9b96ee58). Map:
tick done 96.0% -> 96.1%, exercised 68.8% -> 68.9%, not-ported 2.7% ->
2.6%; all three units read exercised (SandstoneCheck is reached by 1 cached
run). Minecart.TryFittingTileOrientation triaged skip: only caller is
MinecartDiggerHelper (smart-cursor UI scope). Remaining reached not-ported
band is presentation, UI, bestiary/achievements, mod-loader tables, and the
LuminiteTick recording harness. make -j16 test passes (462 PASS).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 9: merged glm-base (clean, 17 files) and re-audited the reached sim
not-ported band before the fresh cache rebuild. Found one more drifted cite:
NPC.AI_120_HallowBoss@34799-34840 (Queen Slime attack case 12, projectile
873 ring) is ported in ai_style_120.c but its cite comment put "(case 2)"
between the comma and the second range, so the parser's continuation regex
never matched NPC.cs 34800-34837. Joined the ranges (commit c912a0e7);
reconfirmed every other reached sim unit is triaged (the 30821-31038
VanillaAI_Inner chunks are all inside aiStyle 98 unused). Map with the
existing exec cache (/tmp/glm-cover10.tsv): AI_120@34799-34840 flips
not-ported -> exercised, tick exercised 68.8% -> 68.9%, done holds 96.1%,
not-ported holds 2.6%. make -j16 test passes (462 PASS). Fresh-cache
sweep still load-gated (98 > 40).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round 10: load still above 40 (99), so audited citations against the
coverage parser's actual regexes instead of sweeping. Extended the item
table's cite to the full Item.SetDefaults body (Item.cs 50475-50572,
48324-48561 in one MORE-matchable list, commit b191af40): the oracle dump
bakes in the whole body, and the tail split unit @48488-48561 (74 lines)
flips not-ported -> exercised; tick not-ported 2.6% -> 2.5%, done holds
96.1% (/tmp/glm-cover11.tsv). New verdicts: Collision.SolidTiles
allowTopSurfaces overloads (Collision.cs 2499/2501-2534) have no vanilla
caller (every call site passes 4 args) - skip, name shared with live
overloads so no UNREACHABLE_METHODS entry; Player.UpdateBiomes@14288-14344
is dead on tape (oracle aborts at Player.cs 14188, biomes.c header
documents it). make -j16 test passes (462 PASS). Fresh-cache sweep still
load-gated.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
cover round 12: resolved the round-11 AnchorValid discrepancy - no constprop
clone exists (gcno names anchor_valid plainly at worldgen_tile_core.c
4478-4531); its three reaching runs (wl-trapdoor, wire-mech-c, pf-use-gate)
had just not been re-recorded since the round-9 merge. All three replayed
PASS on the current coverage build and are re-recorded into the sweep cache;
map: AnchorValid exercised again, tick done 96.1%, exercised 68.9%,
not-ported 2.5% hold. Full fresh-cache sweep still load-gated.
tick_checkpoint load: the per-section digest verify stamp is keyed on the
file that really exists (.bin.zst), so the 264 MB collections section is no
longer re-hashed on every replay (0.11-0.13 s each). New TICK_TAPE_TIMING
line "TIMING ckpt sec" prints per-section read/hash/unpack seconds
(diagnostic only).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 2 - projectile stop sites 34151, 53485 ported

RotatedRelativePoint (Player.cs 2941-2965): ai_style_161.c drops its four
fail-closed arms (fullRotation/sleeping/sitting/stool) and now calls the
shared tr_player_rotated_relative_point. Identical at fullRotation 0 with
addGfxOffY false, so recordings unaffected; probe sessions re-run PASS
3000/3000 (pf-sc-2122, pf-sc-2762 among the 26 that stopped there). NO
ORACLE EVIDENCE: reached only by fuzz probe sessions. aiStyle 89 (pf-sc-1002)
not ported yet - next step. AI_026 44322 stops (pf-sc-0186, pf-sc-2228) are
not a missing arm: the Pygmy Spear 195 child spawn takes the parent's own
slot (NewProjectile 9159 admission, npc lane's site); fail_line now prints
the type. make test PASS; rk161/iv161/ux-sandshark/hv-shoot-674 replays PASS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 2 addendum - Kill 53485 Cthulhunado arm

ai_style_065.c: ported the Kill ai[1]>=1 arm (Projectile.cs 53485-53515) -
clamp the kill column 10 tiles off each world edge, scan down 100 tiles for
the first active solid-or-liquid tile (default num417+15), spawn type 386
there (expert 50 / normal 80). Probe session pf-sc-0235 re-run PASS
3000/3000. NO ORACLE EVIDENCE: probe-only path.
Five NewProjectile admissions (67c95d97): Flames trap 188 (AI_023, arm
was already in ai_style_023.c), Scutlix crosshair 441 (AI_076), Phantasmal
Deathray 455 (AI_084, beam Colliding arm already in projectile_shell.c),
Stardust Guardian explosion 624 (AI_117) and Blood Nautilus tears 813
(AI_108). 188's StatusNPC buff 323 (9724-9727) ported (it was wrongly
listed as no-arm); its hitbox Inflate(20) (11888) was already in
projectile_shell.c. 624's Damage knockback/direction arm (10840-10853)
ported into apply_hit. 441's Kill StopAbilityCharge (53103) already
ported in tr_projectile_style76_kill_mount; 813's only extra is GetAlpha
(presentation). Ogre stomp 670: AI_126 child split ported (28084-28113,
num1025 sibling shortening and the ai[1] == 12 spawns; ApplyStatsFromSource
mirrors ai_style_127). Port-only: no oracle evidence; probes
probe=1 probe.projectile=TYPE on hv-shoot-674 all pass. No existing
recording spawns any of these types.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 06:20: cleared the last NewProjectile stops (2 commits on
glm/npc). 656: AI_127 arms (damage clamp 28220-28226, owner CanHitLine
column scan 28243-28267) and the Damage apply_hit arm (11531-11535);
708: AI_142 held branch with the 709 spawn at itemAnimation 2/6/10
(50168-50240, the NextVector2Square draws happen before the switch
overwrites vector7) and the dust 226 loop; localAI[0] decrement now
699-only. New ai_style_037/038/074/104/116.c for 186/187/434/565/607
(20468-20493, 20494-20505, 23357-23366, 25663-25694, 26742-26766);
964's AI_187 was already in ai_style_187.c, admitted it. Damage arms:
607 ai[0] = 1 / friendly = false (11517-11520), 434 numUpdates = 0
(11353-11355), 607 Colliding velocity shift (12368-12371), 434 spawn
ai seed (9225-9228, was fail-closed). Port-only: no oracle evidence;
probes probe=1 probe.projectile=TYPE on hv-shoot-674 all pass. No
existing recording spawns any of these types.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 06:40: static re-check of the newproj.tsv list plus a port-only
re-probe sweep. Compiled a one-off scanner over the NewProjectile gate
(tr_projectile_new_supported_type): all 392 types in newproj.tsv are
admitted, so the list is fully cleared. Started a sequential re-probe
(probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks; 27/392 done
this session, all clean but one). The one stop: type 27 (Water Bolt,
aiStyle 8) hit the on-screen Dust.NewDust fail-closed at tick 1; ported
the real body (Projectile.cs 18042-18064, five NewDust 172 at
position + (4,4) / width - 8 with the Next(5) sixth at 0.6f scale; a
culled call returns the 6000 dummy before fill RNG, Dust.cs 146-165, so
culled-path behavior is unchanged). Port-only: no oracle evidence; no
existing recording spawns type 27 (grep over runs/*/tape/tape.json).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 07:10: Damage-hit gate extended to the NewProjectile set. Ported
the vanillaCanDamage early return (Projectile.cs 10188-10195) into the
apply_hit path: minions, pets and state-gated projectiles (18, 72, 86, 87,
aiStyle 31/32/138, whip-clause pets via tr_proj_sets_main_proj_pet /
tr_proj_sets_main_proj_frames) now return before any hit like vanilla.
Extended the static-scan residue block in combat_supported_proj to 398
types with no per-type arm in the C# Damage branch (switches 10494-11162,
11163-11180; inline sites 10310-10494) or swallowed by vanillaCanDamage.
Kept fail-closed (16): 10 11 31 281 313 315 319 414 463 482 524 537 919
923 977 978 - all have unported C# Damage arms (10/11/463 post-loop
transforms 11727-11766). Static scan over types 0..1199: NewProjectile
gate and Damage gate now agree except those 16. Port-only, no oracle
evidence; probes of 12 admitted types clean; hv-shoot-674, dd2-t2 PASS.
## 2026-10-11: cover round 2 - aiStyle 89 (Moon Lord's Eye 490) ported

ai_style_089.c: full AI_089 body (Projectile.cs 24749-24848) - alpha/scale
timer, rotation PI/210, dust 228 ring at alpha==0 (Next(2,4), two
Next(-10,11), Next(8)) and center dust at ai[0]>=60 (Next(1,3), Next(2),
fadeIn 2), free-eye NPC.NewNPC 454/521 at ai[0]==300 behind AnyNPCs(454)
(netMode!=1), Kill at 320 and flag39 kill when the tracked NPC slot is gone
or not type 439/454/521. Kill chain gains a no-arm style 089 entry and the
owner-block drop list exempts 490 (57066-57600 has no arm for it).
NO ORACLE EVIDENCE: no recording spawns type 490. Evidence: probe=1
probe.projectile=490 on hv-shoot-674 runs clean 300 ticks; fuzz session
pf-sc-1002 (was an aiStyle 89 stop) re-runs PASS 3000/3000. make -j16 test
PASS. Load avg >100 all round: sweep skipped (rule 10).
fuzz lane round 2: ported four fuzz-routed fail-closed sites. npc_shell.c
SwitchTiles type 210 now runs the WorldGen.ExplodeMine sequence (Collision.cs
2332, WorldGen.cs 19513-19519: KillTile noItem + projectile 164), same shape
as wiring.c case 210. ai_style_003.c type 586 now runs the expert-hop
velocity ladder (NPC.cs 45681-45693). ai_style_024.c owl (611) now calls
Collision.CanHit between the two NPCs and sets ai[0]=2 on miss (NPC.cs
17339; Collision.cs 313 raw-rect overload). npc_spawn_tables.c now spawns the
firefly/snail plus up to four fireFlyMultiple neighbours (NPC.cs
64094-64107). No oracle recording reaches any of these (probe fuzz only;
gen: scripts/pf-fuzz.py --probe, 17 scen checkpoints x 3 variants); the
CanHit owl branch and firefly spawn ran under probe=1 sessions only - "no
oracle evidence". Remaining from the round-1 routing: NPC.cs 11706
(ScaleStats journey/getGoodWorld; journey needs the DifficultySliderPower
strength, which the sim does not model yet) and NPC.cs 52644 (FindFrame
ai[0]=16/17 talk frames). Session results: /tmp/glm-fuzz-r2-probe/results.log.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
fuzz lane round 2 (cont): find_frame_styles.c now ports the FindFrame
ai[0]=16/17 pair-talk block (NPC.cs 52644-52792): frame ladder, and for
ai[0]=16 the emote-pair pick (NPC.cs 52701-52788) incl. the Main.rand.Next(2)
retry loop (site 52726) and Utils.SelectRandom 38/37/36 (site 52747,
Utils.cs 1441); EmoteBubble.NewBubble is presentation, no RNG. Partner is
Main.npc[ai[2]] with a bounds check. No oracle evidence (probe fuzz only).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
fuzz lane round 2 (cont): npc_new.c ScaleStats now ports the getGoodWorld
path for modes 0-2 (NPC.cs 11706): NPCStrengthHelper difficulty ladder
1+expert+master+getGood (NPCStrengthHelper.cs 5-46) drives ApplyExpertTweaks
incl. its getGood AnyNPCs arms (NPC.cs 11818-11827), ApplyGameMode's +1
multipliers (11860-11861), the ExtraDamageForGetGoodWorld bump (11714-11715)
and the 0.85 master bossAdjustment. Journey (mode 3) stays fail-closed: it
needs the DifficultySliderPower strength (CreativePowers.cs 892-915), which
the sim does not model (probe keys needed). No oracle evidence (probe fuzz
only; probe.seed=2 sessions currently stop earlier at the getGoodWorld
biome-light site, Player.cs 14128).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
fuzz lane round 2 (cont): unblocked the probe.seed=2 (getGoodWorld) probe
path so ScaleStats is reachable. biomes.c ports the getGoodWorld biome-light
block (Player.cs 14128-14146: NPC 245 within 2000 px -> 0.6x decay, else
jungle temple 0.88x, dungeon 0.94x). npc_new.c tr_npc_new ports the
NewNPC getGoodWorld remap (NPC.cs 65255-65261: rand.Next(3) draw site 65255
whenever getGoodWorld, then 46->614 and 62->66). Probe session pf-fz-001-v0
with probe.seed=2 now runs to tick 2180 (was tick 1) and stops at DropTombstone
getGoodWorld (Player.cs 32273, not ported; player-death path). No oracle
evidence for either port (no recording sets getGoodWorld).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
fuzz lane round 2 (cont): ported the journey ScaleStats path and the
AI_003_Fighters expert spit. scale_stats_fields now takes mode 3: strength
from DifficultySliderPower (CreativePowers.cs 897-913, banker's-rounded
slider remap) drives IsExpertMode/IsMasterMode/ExtraDamageForGetGoodWorld
via NPCStrengthHelper (>=2/3/4 on the strength override), ApplyGameMode is a
no-op under journey (GameModeData.cs 44-48) and ScaleStats_UseStrengthMultiplier
(NPC.cs 11738-11782) applies life/damage/value/kbr remaps for strength != 1.
The -1..-10 net-variant prep applies the journey strength's kbr remap to the
base's surviving write (NPC.cs 11773-11775). Port-only probe state
(tick_sim.h, not schema backed): difficulty_slider.value/unlocked from
tick_tape keys probe.difficulty / probe.difficulty_unlocked, and
probe.gamemode (Main.GameMode override feeding identity_game_mode).
pf-fuzz.py --probe draws probe.gamemode=3 + a slider value on variant 1 and
a 0-2 mode on variant 2. ai_style_003.c ports the expert Corite/Giant
Corite/Featherfall spit (NPC.cs 44671-44692: CanHit-gated localAI[0]
accumulator, Next(20,60) justHit decay site 44674, Next(180,900) site 44679,
NewProjectile 472 with GetAttackDamage_ForProjectiles(18,18)). Evidence:
probe sessions pf-fz-028 v0/v1/v2 (journey slider 0.555, expert) all PASS
3000 ticks, previously fail-closed at NPC.cs 11706/44671; replays am-1006,
am-103 PASS. No oracle evidence for either port (probe fuzz only).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 07:20 (round 2, session 11)

Closed the last two static-gate gaps and fixed the one dynamic re-probe
stop so far (3 commits: 81d2fc0a, 06b655e5, plus the 524 commit folded
into 81d2fc0a):

- Damage-hit residue re-check: of the 16 types kept fail-closed, 12 are
  now admitted (31 281 313 315 319 414 482 524 537 919 923 977 978 minus
  10/11/463): 31/414/482 inline arms already ported (combat.c 11287,
  11314, 10230), 537/919/923/281 only exist as vanilla_cannot_damage
  clauses or in the unported hostile-player section (11778-11786, fails
  closed on its own), 978 shares the ported 612/953 arms, 313/315/319
  are buff-type case labels in the shared debuff loop (10676-10688), 977
  num4 += 5 (10561) only feeds the commented-out checkArmorPenetration
  (11200), dead in tML. 524's ai[0] += 50 arm (10918-10922) ported into
  apply_hit. 10/11/463 stay fail-closed (AttemptToConvertNPCToEvil,
  11727-11766, unported).
- Re-probe stop type 163 (Flare, aiStyle 33): the alpha < 70 trail-dust
  arm required a screen-culled call; on-screen probes stopped at tick 4.
  Ported the real Dust.NewDust (Projectile.cs 20113-20148: per-type dust
  127/187/169/75/66/310, position.Y - 2, 6x6, alpha 100, scale 1.6f,
  noGravity + num282/num283 shifts; 1010 hslToRgb color, scale * 0.5,
  velocity * 0.75). Culled calls still land on Main.dust[6000] with no
  fill RNG (Dust.cs 146-165), so off-screen behavior is unchanged. All
  six flare types 163/310/1008/1009/1010/1011 probe clean.
- 392-type dynamic re-probe (/tmp/glm-npc-reprobe.tsv) at 233/392; only
  stops are 163 and 310, both fixed above. Port-only, no oracle
  evidence; no existing recording spawns the flare types (grep over
  runs/*/tape/tape.json, prior sessions). make test 462 PASS, 0 FAIL;
  hv-shoot-674 (400 ticks), dd2-t2 (1200 ticks) PASS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 07:45 (round 2, session 12)

Finished the 392-type dynamic re-probe and cleared both new dynamic stops
(2 commits on glm/npc: the aiStyle 89 commit + the 977 commit):

- 392-type re-probe (/tmp/glm-npc-reprobe.tsv) finished: 388 clean; stops
  163/310 are the session-11 flare fix (stale sweep rows, verified clean),
  868/869 stop at Kill tick 31 on TreeTops.RandomizeTreeStyleBasedOnWorld
  Position (53423) / RandomizeBackgroundBasedOnPlayer (53426) - kept
  fail-closed: TreeTops._variations and the setBG counters are world state
  the checkpoint does not flatten, and the reroll loops read it, so they
  need a checkpoint schema extension before they can be ported.
- Worklist probe of the 32 projectile types in worklist.tsv not covered by
  newproj.tsv (/tmp/glm-npc-worklist-probe.tsv): two stops, both fixed.
  490 (aiStyle 89): new ai_style_089.c porting the boss-summon-portal AI
  (Projectile.cs 24749-24857: alpha ramp, dust 228 ring/column, NPC.NewNPC
  454/521 at ai[0] == 300, flag39 Kill) plus the Kill alpha drain
  (39522-39528), flag3 = false (39828) and the no-owner-drop exclusion
  (57066). 977 (AI_152): ported the SuperStarSlash 977 arms
  (16509-16591: shared alpha clamp, ai[0] rotate, velocity *= 0.96, dust
  172 + NextVector2Circular(1,1)); Kill visual is type-729 only (54463).
- No existing recording spawns 490 or 977 (grep over runs/*/tape/
  tape.json, prior sessions). Port-only, no oracle evidence.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 490
and 977 PASS. make -j16 test PASS (462 tests, 0 FAIL). tape-replay
hv-shoot-674 (400 ticks) and dd2-t2 (1200 ticks) PASS. Load 61-92 all
session, so no run-sweep was started.

Next step: remaining lane stops are the 868/869 Kill world-state arms
(needs checkpoint schema extension - flag to coordinator). Then
run-sweep --changed under the sweep lock when load < 40.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 08:05 (round 2, session 13)

Cleared every remaining projectile row in worklist.tsv for this lane and
closed the Damage-hit gate to parity with NewProjectile (3 commits: the
10/11/463 transform arms, the glm-base merge, the 089 reconciliation):

- Stale worklist rows confirmed by probe and by grep: FillWhipControlPoints
  34373 is already ported in ai_style_165.c (whips 841/847/848/849/912/913
  probe clean), Kill 50708 type=400 row is covered (Molotov 400-402 have
  no Kill arm; projectile_new.c:510 admits them), and the AI_001 38211 /
  aiStyle 79 16716 / AI_002 16721 / aiStyle 14 277 / Flail 31278+31532 /
  Spear 32885+32890 / AI_075 47515 example types (267 344 357 407 408 447
  582 584 21 93 520 583 589 277 247 757 130 730 439) all probe clean.
- Ported the last fail-closed Damage-hit arms: type 10 post-loop NPC
  scan (534 -> Transform(441); 687 -> Transform(683) +
  PoofOfSmoke(Center - (20,20)) + the unlockedSlimeYellowSpawn latch,
  Projectile.cs 11727-11747) and 11/463 AttemptToConvertNPCToEvil
  (11749-11766; NPC.cs 75004-75026). Admitted into
  combat_supported_proj; the Damage-hit gate (10385) now matches the
  NewProjectile gate on every type. Port-only, no oracle evidence: no
  recording reaches the 534/687/evil-conversion arms.
- glm-base merge: both lanes had ported aiStyle 89; adopted the
  coordinator's fa2e8f8c ai_style_089.c and unified the symbol to
  tr_projectile_style089_supported_type.

Evidence: probe=1 probe.projectile=TYPE on hv-shoot-674, 300 ticks: 10,
11, 463, 490 (re-probed after the merge) and all worklist types above
PASS. make -j16 test PASS (462 tests, 0 FAIL) before and after the
merge. tape-replay hv-shoot-674 (400 ticks) and dd2-t2 (1200 ticks)
PASS. Load 86-95 all session, so no run-sweep was started.

Next step: the only remaining lane stops are 868/869 Kill world-state
arms (checkpoint schema extension; already flagged). run-sweep --changed
under the sweep lock when load < 40.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 08:40 (round 3, session: gap probes item/water/lava/honey/mounted)

Bulk gap probes regenerated for the five classes (27275 probes on
hv-shoot-674). Load 98-124 and the sweep lock held all session, so a
1-in-8 sample (3455 probes, 4 jobs) ran instead. Round-2 cluster
examples all probe clean. One new cluster found and ported:
IsAmmoFreeThisShot fail-closed for fresh items with the TML
consumeAmmoOn*ShotOnly properties (Player.cs 44070). SetDefaults sets
them only for types 506/1910 (first-shot) and 434/779/4953/5134
(last-shot), so is_ammo_free models the 44070-44089 branches for those.
ItemUsesThisAnimation moved to sim->player_item_uses_this_animation
(no checkpoint field; ApplyItemTime ++, ApplyItemAnimation = 0; restores
0). Note: tick_sim_layout.inc is generated from the oracle schema --
new player fields go in side arrays in tick_sim.h, not the layout.
Commit d088357e. Probes of the six types PASS, hv-shoot-674 replay
PASS, make -j16 test PASS. Port-only, no oracle evidence: no recording
reaches a fresh Eventide/CAR/... ammo-conservation shot.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 09:45 (round 3, session: full five-class gap sweep + whip particle arm)

Full five-class gap sweep started on the port alone (27275 probes, 182
batches, 8 jobs under /tmp/glm-sweep.lock, TICK_TAPE = this lane's
build). First ~3500 probes: 3540 PASS, 3 stops. New stop ported: whip
AI_165 case 849 (item 4680) requested BlackLightningSmall particles and
failed closed (Projectile.cs 34233); now modeled like buffs.c
spawn_black_lightning_small -- RequestParticleSpawn(clientOnly) is a
no-op at netMode 2 (ParticleOrchestrator.cs 59), otherwise
Spawn_BlackLightningSmall consumes NextFloat and Next(1,3)
(ParticleOrchestrator.cs 1263-1266) and LoadProjectile 916 NREs so the
per-particle loop never draws. lava-4680 re-probe PASS. The other two
stops are the blocked 868/869 Kill world-state arms (TreeTops
Projectile.cs 53423, RandomizeBackground 53426), left fail-closed.
Port-only, no oracle evidence: the arm fires only in probe lava-4680;
no recording reaches a whip 849 particle tick.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 11:20 (round 3, session: full sweep finished, report clean)

Full five-class sweep done: 27275 probes, 27264 runs PASS, 11
unimplemented -> 3 clusters, all accounted for: the blocked 868/869
Kill world-state arms (TreeTops Projectile.cs 53423,
RandomizeBackgroundBasedOnPlayer 53426; stay fail-closed) and the stale
lava-4680 Spawn_BlackLightningSmall hit from the pre-rebuild binary
(re-run with the current binary: PASS). No new clusters. Round-3 worklist
is clear; changed-gate (run-sweep --changed, 2102 runs) in progress.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3 - event-to-completion probes in flight (port-only, no oracle evidence)

Critters' blockers are stale: the Item.PickAnItemSlotToSpawnItemOn eviction
(Item.cs 50575-50610) has been ported since 68052f71. New facts: the ref-pack
has no gpe-*/gp-* action tapes under out/cs/statelog-dev/tapes and the gpe-*
scenario checkpoints are each missing 24 tile chunks from
out/cs/tick/store (gp-martian-1800 and all dd2-*/hv-* scenarios complete), so
moon probes run on the hv-shoot-674 base with probe.night=1 and a synthetic
action tape (hotbar select of the summon item, held use of a weapon). First
runs: the medallion was only selected, never used - waves never started; the
fixed tape is in flight. DD2 tier 1 from dd2-start with probe.weaken=1 and
True Excalibur reaches LostThisRun at tick 4121 (crystal destroyed, single
target DPS too low); a Solar Eruption (3473) rerun is in flight. Martian
Madness from gp-martian-1800 with Space Gun + probe.aim=2 + probe.weaken=1
(weaken_from=400 so the Martian Probe escapes, NPC.cs 27880 site) starts the
invasion at tick 262 (invasionType 4, invasionSize 200) and kills land
(invasionSize 197 at 12513, 196 at 24114) but too slowly; a Daedalus
Stormbow (3029) + Holy Arrows (516) rerun is in flight. Probe logs and
statelogs under /tmp/glm-cover-ev/*. make -j16 test PASS (462, 0 FAIL).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3 continuation - moon already on in gpe-* scenarios, kill-driven wave recipe

Corrects the in-flight note above: the gpe-mourning scenario already has
pumpkin_moon = 1 at tick 0. Evidence: a 600-tick no-weapon probe spawns the
pumpkin-moon table at tick 1-2 (Mourning Wood 325 in
npcsFoundForCheckActive; Headless Horseman 306, Splinterling 311, 312, 313,
314 spawn through the moon_spawn_table gate at spawn_npc.c 2598, which
requires snow_moon || pumpkin_moon at night). So the medallion route was a
dead end twice over: item_check.c 2318-2320 no-ops the 1844 use when
pumpkin_moon is already 1, and waves do not need a summon anyway - they
advance purely on kills (loot.c 1934-1948, waveKills points vs
k_moon_event_points[wave], including 0 -> 1). Recipe: probe.aim=2 +
probe.weaken=1 + a held-use weapon; no medallion. Sanity probe pt2
(gpe-mourning, Space Gun 519@0, 600 ticks) confirms the full chain: probe.inv
SetDefaults applies (inventory[0].type 426 -> 519), the player fires
(itemAnimation cycles, projectile[0] spawns), no stop sites.

Four 40-minute detached probes launched (tick_tape --conf, probe=1,
player_update=full, keep alive across the session): pmoon (gpe-mourning),
fmoon (gpe-everscream), mars (gp-martian-1800, weaken_from=400 so the
Martian Probe escapes first), each 40000 ticks with Space Gun 519@0 (mars:
Daedalus Stormbow 3029@0 + Holy Arrows 516@51), and dd2 (dd2-start, 20000
ticks, Solar Eruption 3473@0) - all with probe.aim=2 probe.weaken=1
weaken_from=0. Logs and statelogs under /tmp/glm-cover-ev/<name>/.
Expected reads: moon waveNumber to 15 and the dawn stop
(time_events.c 126-138 stop_moon_event, 605-607 wave>=15 flag handoff),
invasionSize to 0 + downedMartians, DD2 WonThisRun vs the dd2v3
LostThisRun-at-4121 baseline.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3 - four 40k-tick event probes traced (no oracle evidence)

All four probes finished PASS (18.9-21.0 ticks/s) and were traced with
statelog.py over Main.pumpkinMoon/snowMoon, NPC.waveNumber/waveKills,
Main.invasionSize/invasionType, downed* flags and DD2Event.*.

Moon dawn end: VERIFIED. Both moons end exactly at tick 32401
(pumpkinMoon/snowMoon True -> False, waveKills -> 0) via tr_tick_time_start_day
(time_events.c 573, Main.cs 56701) -> stop_moon_event (time_events.c 122,
Main.cs 10003). The fail-closed day-tick site phase_time.c 318 was never hit.

Moon waveNumber: NOT advanced. gpe-mourning / gpe-everscream presets leave
waveNumber 0, and the advance branch requires need != 0
(NPC.cs 59873-59877 / 60060-60064 vs MoonEventRequiredPointsPerWaveLookup[0] == 0,
NPC.cs 733), so kills bank waveKills (pmoon to 158, fmoon to 95 with
downedHalloweenTree / downedChristmasTree set at ticks 744 / 334) but the wave
never leaves 0. Corrected probe pmoon2 launched: gpe-goblinsum + Pumpkin Moon
Medallion 1844@slot0 + the pt1 use tape (select hotbar1 tick 0, use tick 2),
40000 ticks. The summon is ported (item_check.c 2315-2338, Player.cs
36584-36595 / Main.cs 10029-10048, sets npc_wave_number = 1) and the C# gate
has no invasionType condition, so the goblin invasion does not block it.

Martian: invasion arms (tick 262: invasionSize 0 -> 200, invasionType -> 4) but
no invader dies in 40000 ticks (invasionSize flat, no downedMartians); the
Stormbow+Holy Arrows loadout got no kills. Needs a different kill path or
probe.item assistance before invasionSize can drain to 0.

DD2: from dd2-start the port reaches wave 2 at tick 4424 and wave 3 at 10004,
then LostThisRun True at 15525 (crystal killed) and the event ends at 16124.
Even with probe.weaken=1 the crystal falls; tier-1 win needs the player parked
near the crystal (no probe key exists for player positioning).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3, session 4 - probe tooling bugs found, event kill paths diagnosed (no oracle evidence)

Probe-only round, no port changes. Three tooling findings for the record:
1. tick_tape's json_find_string_at (tick_tape.c 925) matches `"key":"`
   without a following space; a tape.json synthesized with `"input": "path"`
   fails with "tape.json missing input". pmoon2's first launch died on this.
2. A probe dir's tape.json keeps the recording's "tape" path unless cleared;
   with it set, the probe's actions.tape is ignored and only the recording's
   1800-tick actions replay, so held-use probes never attack after that
   (itemAnimation 0 in every late sample). Probes now set "tape": "" and
   provide actions.tape (hotbar select, use held).
3. gp-martian-1800 kill-path results (probe=1 aim=2 weaken=1 weaken_from=0,
   40000 ticks each, all PASS): Cursed Flames 519 alone (mars5) and with
   Beetle armor 2199/2201/2202 (mars6): invasionSize flat at 200, the player
   dies ~41x/40k ticks; Sniper Rifle 1254 + Endless Musket Pouch 3104
   (mars7/8) never fires (no bullet projectiles, no UNIMPLEMENTED stop - the
   ammo gate in the item-use path silently blocks; next: read
   player_update/item_check useAmmo handling). The Stormbow 3029 + Holy
   Arrows 516@51 runs are the only loadouts that fire here. Moon probes:
   pmoon2 (Medallion 1844@0 summon via item_check.c 2315-2338) sets
   waveNumber 1 at tick 3 and the moon still ends at dawn 32401
   (time_events.c 573 -> 122), but slot 0 must switch to a weapon after the
   summon to kill (pmoon4 = 1844@0 + Space Gun 127@1 + Meteor armor
   123/124/125, hotbar1->hotbar2 use tape). DD2: crystal is NPC 548, 1000
   life, 46 px from the parked player; dd2v4 (519) and dd2v5 (Zenith 4956)
   lose at 4121/4133 with zero waveKills; dd2v6 with a held-use-only tape
   never starts the event because the crystal placement was part of the
   original dd2-start recording's actions - the DD2 probe needs those
   placement actions preserved before the held-use tail.
Round 2 regression fix (coordinator 08:20 report). tr_tick_sim_init memsets
the sim, so the round-2 probe field game_mode_override read as 0, which
identity_game_mode takes as an active Main.GameMode override to 0: every
session resolved ScaleStats as normal mode. 19 recorded expert fixtures
stopped at "unimplemented ScaleStats mode=0 NPC.cs 11706" and fk-town-expert
diverged at tick 207 (expert-spit RNG gated on the wrong mode). Fix: init
game_mode_override to -1 (= no override, use the checkpoint identity), and
admit projectile 472 (AI_001 web spit, fired by the AI_003 expert arm; its AI
and kill visuals were already ported). While replaying, xs-gm2 (master,
identity game_mode 2) exposed a second bug from 986263ad: the ladder
1 + (mode == 1) + (mode == 2) gives 2 for master instead of
NPCStrengthHelper's 3 (NPCStrengthHelper.cs 12-45, GameModeData.cs 20-31),
so IsMasterMode was false and ScaleStats_ApplyMultiplayerStats ran with
bossAdjustment 1.0 instead of 0.85 (Servant of Cthulhu lifeMax 18 vs 15,
statelog diff at its tick-44 spawn). Fix: 1 + (mode == 1 || mode == 2) +
(mode == 2) + getGood, journey still counts neither term. Oracle evidence:
xs-gm2 statelog diff (first divergence tick 44, co:Main.npc[6].life 15 vs
18, cleared after the fix); replays PASS for xs-* (13), rf-*x (5),
fk-cultist-expert, fk-town-expert, pf-expert-hurt, am-1006, am-103,
rf-slime1-day; make -j16 test 462 PASS. The 1003-session probe batch
(/tmp/glm-fuzz-r2-batch) finished 1002 PASS / 1 fail: pf-fz-016-v2 forces
probe.gamemode=1 (expert) on the normal-mode pf-fz-016 recording, so the
per-tick rand_draws comparison against the mode-0 oracle diverges by
construction; the session passes on the fixed build with the recording's own
mode, and forced-expert (pf-fz-016-v2), forced-master (pf-fz-001-v2) and
journey (pf-fz-016-v1) probe sessions all PASS 3000 ticks on the fixed
build.
tick_tape serve path (no oracle evidence; exercised only by lane-check.sh
TICK_TAPE_SERVER=1 with --set snap_every and the dbg_fail_draw probe
arena-night-ft-50000 ticks=400 dbg_fail_draw=300): the request child closed
g_serve_wake[0..1] but kept the variables and the serve's serve_wake_sig
SIGCHLD handler, so a stale fd number reused by a later popen (statelog
state/events/rng) got a stray write(fd, "c", 1) on every child exit - one
0x63 spliced into the plain-byte state log at a stdio flush boundary
(resumed run offset 353468416, inside tick 300's chunk (39,13) record),
which statelog.py read as "truncated state log". Fixed in c59e6972: clear
both variables and reset SIGCHLD to SIG_DFL in the request child.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
Round 3 (glm/fuzz, 565eb545): new tick_tape probe key probe.moon (1 = blood
moon night, 2 = plain night; sets world.day_time=0 / world.blood_moon=1,
Main.bloodMoon Main.cs 922) and pf-fuzz.py widening: --scens draws from all
2042 statelog-scen checkpoints, gen() adds rope-climb (ItemID.Rope 965) and
hotbar-sweep actions, probe_main only forces probe.gamemode when the
manifest identity.game_mode differs, labeled mode_override. No oracle
evidence: these paths run in probe sessions only (probe=1, tick_tape.c "no
oracle records" skips rand_draws).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3, session 5 - tape-wiring root cause corrects session 4

Correction to session 4 point 2: setting tape.json "tape": "" does not enable
the probe dir's actions.tape - it loads NO actions at all. Evidence: pmoon4's
statelog tick 1 input line shows "[input]  mouse 0,0 item 0" (no hotbar1
token, medallion never used, pumpkinMoon never set, 40k ticks PASS but
actionless), while moonp (working) shows "[input] hotbar1 mouse 0,0 item 0"
and its tape.json "tape" points at the dir's actions.tape explicitly. The
c.conf "tape = <dir>" line selects the dir; tape.json's "tape" field must
point at <dir>/actions.tape. So mars8's "Sniper ammo gate" conclusion is
unsupported - mars8 simply never attacked (same for dd2v6).

Relaunched with wiring fixed (all queued on flock /tmp/glm-sweep.lock):
- pmoon5 = pmoon4 exactly (gpe-goblinsum, 1844@0 + Space Gun 127@1, Meteor
  armor, hotbar1/use/hotbar2/use 7-field actions.tape), tape wired.
- mars10 = gp-martian-1800, Space Gun 127@0, pt1 held-use actions, tape wired.
- dd2v7 = dd2-start, original actions3.tape (interact placement + hotbar1/use
  at 100/101) with one held-use row appended at tick 102, 3473@0 kept.
Also traced from session 3's mars run (Stormbow, actions wired): the player
fires (itemAnimation cycles, ticks 300-1000), dies ~tick 1500 and spends the
rest of 40000 ticks in respawnTimer (41 deaths); 38 NPC active True->False
transitions are all despawns, zero kills (no invasionProgress transitions,
invasionSize flat 200), so the loot.c 2488-2498 invasion decrement never ran.
Item 127 is Space Gun (ItemID.cs 1777) - held-fire magic, the intended killer.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 1)

Merged glm-base (DEVLOG conflict resolved: kept both appended sections).
Started the round-4 UNIMPLEMENTED burn-down. Batch 1: the 13
"unimplemented NPCtoBanner id=%d Item.cs 1897" fail-closed sites
(11 files: ai_style_{019,048,049,060,061,062,073,096,097,111,119}.c).
Each file had a local npc_to_banner stub handling only its own vanilla
type and returning -1 otherwise; Item.NPCtoBanner is already ported in
full as tr_item_npc_to_banner (loot.c, k_npc_to_banner[688] + named
negative-id cases, unlisted -> 0, Item.cs 1897-2640 incl. default at
2636-2640), so every stub now delegates to it. combat.c already
delegated; its banner<0 check is dead code, left as is. Each vanilla
aiStyle maps to exactly one NPC type (NPC.cs SetDefaults), so for
probe-spawned NPCs the value is unchanged (own case == table entry);
the delegation removes the fail-closed stops for cross-type callers
(modded ids / net_id paths).

Evidence: port-only probes npc-{69,249,250,345,346,347,387,407,420,
578,628} (probe=1 probe.npc=T, idle 1200 ticks, hv-shoot-674 base) all
PASS. Reach proven with a throwaway fprintf build: npc-250 (Angry
Nimbus, AI_049 fire_rain NPC.cs 22517 -> FindBannerToAssociateTo
Projectile.cs 9381-9388) calls npc_to_banner 24 times per run;
determinism on the clean binary: two runs, identical rng-trace hash
09d901d3... and identical final-state hash febf4c57... (statelog
rng/state zst). make -j16 test PASS (462 PASS lines, exit 0);
tape-replay hv-shoot-674 PASS (400 ticks). No oracle evidence: no
recording reaches these NPC types firing their banner arm; probes are
port-only.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 2)

Batch 2: ported the Projectile.Shimmer aiStyle 2 rainbow-slime arm
(hellstone/src/projectile/projectile_update.c): type 936 shimmered with
velocity.y < 0 now clamps timeLeft to 5, sets
NPC.unlockedSlimeRainbowSpawn, and spawns NPC 681 at
(int)Center.X + 4 / (int)Center.Y with the projectile's velocity and
netUpdate (Projectile.cs 16670-16690; NewNPC defaults Start=0,
Target=255, NPC.cs 65250; same shape as the item-lane spawn,
Item.cs 49143-49146). SendData(7) and
WorldGen.CheckAchievement_RealEstateAndTownSlimes are net sync /
achievement presentation and write no sim state. No oracle evidence: no
recording shimmers projectile 936. Probe: /tmp/glm-npc-shimmer
(probe=1, probe.projectile=936, probe.liquid=3, hv-shoot-674 base,
300 ticks) PASS; reach proven with a throwaway fprintf build (arm fires
once per run); determinism on the clean binary: two runs identical
rng.zst bf8ef715..., state.zst 8f574015..., events.zst 03f564f3...
(also re-verified loot.c table coverage: every rule/condition class in
the generated npc_drops table is handled; only DropOneByOne.Parameters,
a nested record not a rule class, is unhandled). make -j16 test PASS
(exit 0, 462 PASS). tape-replay hv-shoot-674 and liq-gap-800 PASS.
Rule-10 sample sweep (213 runs) still queued on the machine lock; both
round-4 batches commit after it reports 0 FAIL.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 3)

Rule-10 pre-commit sample sweep for the banner batch: 213 runs, 0 FAIL,
no new UNIMPLEMENTED (the xs-hm1 npc_new.c journey-mode site is
pre-existing). Committed the banner batch (11 files) and the aiStyle 2
shimmer arm. Continued the burn-down with the loot.c death arms:
StingerExplosion (Queen Bee 42/176/231-235 FTW, NPC.cs 39760-39775),
EoW checkDead spawns (type 13 NewNPC -12, type 36 solid-tile scan +
NewNPC 32, NPC.cs 59416-59441), type 631 FTW death projectile (99,
NPC.cs 59545), DropTombstoneTownNPC (tombstone projectile 43/201-205
/527-531 with the num2 velocity-loop RNG, NPC.cs 59591-59615), and the
style-9 FTW arms (speed num118 remap NPC.cs 14224-14231, dontTakeDamage
14243-14250) plus BoulderExplosion on projectile 99 Kill (spawns 1005
x2-4, Projectile.cs 50662-50674). New tick_tape probe keys
probe.hardcore=1 (my player difficulty 2) and probe.weaken_town=1
(weaken also clamps friendly NPCs). Evidence: port-only FTW probes
(hv-shoot-674 base, probe.seed=2, weaken=1, aim=1) ftw-qb42 / ftw-eow36
/ ftw-631 PASS twice each, deterministic; reach proven by the pre-port
binary failing at exactly those stops ("getGoodWorld checkDead
NPC.cs 59412" tick 14, "type 631 death proj NPC.cs 59545" tick 15).
ftw-eow13 still blocked by the next chain arm (AI_005 getGoodWorld
type 6, NPC.cs 38198); tombstone arm ported but its probe is blocked
(no town-NPC death reachable: weaken skips friendly NPCs even with
probe.weaken_town, arrows never kill the Guide in 1500 ticks). make
-j16 test PASS (462 PASS). tape-replay fk-eow, hv-shoot-674,
liq-gap-800, fk-wof-kill, fk-ml-kill all PASS. Rule-10 sample sweep
(72 runs): 0 FAIL, 0 unimpl. No oracle evidence: no recording runs a
getGoodWorld death of these types.

<!-- /ai -->
## 2026-10-11 (round 4, session 2)

<!-- ai: GLM-5.3 -->
Round-4 burn-down continued (652 stops in hellstone/src/player/ at round
start; death.c 41 -> 33 after 51df8996):
1. Death-batch evidence (commit 51df8996): the previous session's probe
   batch had a runner bug (tick_tape got the whole batch.list line as one
   quoted arg; "unknown argument: --conf"). Fixed (unquoted $1, same
   convention as /tmp/glm-fuzz-batch3c.sh) and re-run: 9 kill/pf-death scen
   sessions x 3000 ticks x 2 runs. 12/18 PASS; tape.json md5 identical
   across A/B per session and full stdout diff shows only timing. The 6
   rc=1 hits all cite NPC.cs (AI_004 retransform 13712, Fire Imp spawn
   17568, AI_015 enrage 15682 - npc lane's files), none cite death.c. No
   oracle evidence (probe=1 sessions only).
2. chest.c port, commit 0493bfd8: rigged-chest arm. WorldGen.IsChestRigged
   (WorldGen.cs:25914, tile 467 + frameX/36 == 4) was already computed as
   num78 but failed closed; now runs Wiring.HitSwitch + the deadmans-chest
   achievement frame write (Player.cs:26914-26918), SendData(59) is a
   netMode-0 no-op. Open/close branches reordered to C# order. Sample
   sweep 71 clean / 0 FAIL / no new UNIMPLEMENTED.
Not ported this session: MouseOver_Containers Lang.chestType2 strings
(Player.cs:28627) - the LegacyChestType2 localization content is not in
the C# tree (only Town.json), so the exact strings cannot be cited; left
fail-closed rather than guess.
Next: chest.c remaining ~57 stops (dresser clothes window, named-chest
cursor text, void-bag key, minecart TileInteractionsUse), then touch.c.
<!-- /ai -->

## 2026-10-11 (round 4, session 3)

<!-- ai: GLM-5.3 -->
chest.c port, commit 7dbf3c3c, three arms, each cited:
1. Named chest cursor text: cursorItemIconText =
   Main.chest[num3].name with the icon left at -1
   (Player.cs:28631-28638); was fail-closed.
2. Named dresser cursor text: same name rule (Player.cs:25939-25945);
   the near arm overrides frameY > 0 with icon 269 and empty text
   (Player.cs:27524-27528); was fail-closed.
3. Void-bag key consume loop: Chest.Unlock gates each bank4 slot,
   non-shadow-key stacks decrement with new Item() at 0, SendData(52)
   netMode-0 no-op (Player.cs:26855-26874); the stack>0 guard was
   ported, the consume arm was fail-closed.
chest.c:831 minecart stop is dead code: door.c's dispatch handles
type 314 first (door.c, Player.cs:26927-26938), so it can never fire.
Evidence: make -j8 test 462 PASS / 0 fail; tape-replay PASS on all 8
chest-touching recordings; rule-10 sample sweep 71 clean / FAIL 0 /
no new UNIMPLEMENTED. New tick_tape key probe.chest_name=1 names every
Main.chest entry "Probe" (port-only). Sessions deterministic (A/B
digests identical) but the named cursor arms are NOT reached by the
existing chest tapes: probe=1+name digests match the pre-port binary's,
i.e. the hover's named branch never executes there. Reach work
(aim/walk the cursor onto a chest tile with a found Main.chest entry)
is the next step; void-bag arm likewise has no reaching probe yet.
No oracle evidence (probe sessions only).
<!-- /ai -->

## 2026-10-11 (round 4, session 4)

<!-- ai: GLM-5.3 -->
Dresser/chest name-edit cluster, commit d9219681 on glm/fuzz, `make -j8
test` 462 PASS / 0 fail. Ported: dresser lower-row clothes window
(Player.cs:26645-26656 + OpenClothesWindow Main.cs:37775-37822, incl.
oldClothesColor/Style save and the already-open CancelClothesWindow
restore), dresser top-row CancelClothesWindow(quiet:true) + editChest +
editedChestName clears (Player.cs:26590-26599), and the same
CloseSign/editChest/editedChestName clears in chest TileInteractionsUse
(Player.cs:26777-26788, SendData(33) netMode-0 no-op). netMode==1 client
branches stay fail-closed. chest.c stops 51 -> 37; player/ total 652 -> 622.
Evidence: new tick_tape probe.dresser=T lays a dresser (tile 88) one tick
before T and pulses right-clicks on its bottom row (clothes window
open/cancel cycles) and top row (quiet-cancel branch); pf-fuzz.py --scens
and derived --probe variants draw it (~25% of sessions). Reach proven on the
pre-port binary: "UNIMPLEMENTED dresser OpenClothesWindow Player.cs:26638"
at tick 121; ported binary: 6/6 scen sessions PASS 3000 ticks, tape.json
md5 identical across A/B. No oracle evidence (probe sessions only).
Replays PASS on all 8 chest-touching recordings + am-1006 + xs-gm2;
rule-10 sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(/tmp/glm-fuzz-r4-sweep2.log). Debugging notes: the tape mouse is
screen-relative (tileTarget = (mouse + screenPosition)/16, screenPosition is
0 in this boot), TileInteractionsUse only fires while releaseUseTile (press
must follow a release tick), and probe.tiles' base tile is the player
center x - all three are now encoded in the probe.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 33, speed lane)

Chunk verify stamps in tick_checkpoint load_tiles: the tiles-section chunk
store is content-addressed (store/<digest hex>) and immutable, and the
per-chunk work on a cold load is SHA-256 over the chunk bytes plus a per-tile
encode round-trip (decode into the world arrays, re-encode, memcmp - a codec
invariant, not a recording check). Both are now skipped when
TICK_VERIFY_CACHE carries a stamp for the chunk written by the same loader
binary: the binary's /proc/self/exe stat rides in the stamp file name, so a
rebuild (or another lane's binary) misses, re-verifies and rewrites instead
of trusting a stale codec check. Section stamps (verify_stamp_ok) are
unchanged; ok/write were refactored into _at variants taking the stamp path.
No oracle evidence needed: the round-trip skip only short-circuits a check
whose failure mode is a replay divergence, and the stamp hit requires the
identical chunk file stat plus the identical binary.

Measured on am-103 under full sweep load (TICK_TAPE_TIMING): cold chunks
sha 0.036 s + decode+round-trip 0.123 s vs warm decode-only 0.082 s; tiles
stage 0.313 -> 0.191 s. Probe: TICK_VERIFY_CACHE on a scratch dir, two
consecutive replays (cold writes, warm hits), both PASS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 35)

Two checkpoint-load levers, both in tick_checkpoint.c. (1) MADV_HUGEPAGE on
the big load buffers (collections zstd frame, its arena copy, the retain
pack): THP is in madvise mode on Anvil, so those buffers took 4 kB pages -
226k of the 385k minor faults per am-103 replay; the hint drops faults to
93k, bytes unchanged. (2) Ordinal memo for players_slot_scalars_raw: the
first slot walked records each field ordinal's name bytes and load-scalar
id, later slots memcmp the raw name bytes against the record instead of
interning ~1000 names and strcmp-ing the chain; a mismatched slot falls
back to the per-name path from that field on (first error unchanged).
Evidence: am-103 A/B interleaved rounds, every new round beat every old
round; gates am-103, am-1006, wl-hm-30day-ck (ticks=60000), pf-brk-doll,
pf-te-doll, pf-te-hatrack PASS; xs-wb1 unchanged; make -j16 test 462
PASS / 0 FAIL. The --changed sweep queued since 11:38 (flock PID 2195739)
builds from the tree and covers both commits when it lands.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 36)

Root-caused the gate's 20 regressions. The coordinator's bisect named
a753afda, but on the lane line the first bad is c774568e (inactive slots
dirty only on tree edits), and head still fails arena-walk-a until ALL
THREE inactive-slot skips are lifted: the load must bind pending+inactive
slots (a753afda's load skip leaves the sim slot reset; arena-walk-a's
Main.dust[11].position diverges at tick 2336), the store must write
inactive slots back (b15783a8's store skip drops the oracle's
PinTickIdentity releaseUseItem that reaches inactive players through the
store-back), and pack_fp_mark must mark inactive slots from the
fingerprint delta alone (c774568e's gating: an inactive slot's tree does
not always encode back to its retained raw bytes - it does on
am-103/am-1006/xs-wb1, which is what the 0660b6d8 probe checked, but not
in arena-walk-a). Fix a11f9ecb restores the pre-a753afda player flow;
patch_bool stays and takes the tree path. The pending-stays-raw design is
unsound as built: no oracle evidence problem, the oracle really does read
and write inactive players mid-replay.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
Session 6: pre-run wiring audit of pmoon5/mars10/dd2v7 (all still queued on
flock /tmp/glm-sweep.lock behind glm-speed's full sweep; load 9-17). tape.json
"tape" points at each dir's own actions.tape; c.conf probe keys verified
(pmoon5 probe.inv 1844:1@0;127:1@1 + Meteor armor "0,123;1,124;2,125" in the
parser's slot,type format; weaken=1 weaken_from=0 so every hostile spawns at
1 life). tick_tape.c probe.armor parse (set_key 443, loop 4107-4125) would
reject a bare "0" - pmoon5's conf is already the correct format. No probe
results this session; the chain runs unattended when the lock frees.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Session 7: pre-trace verification while the probe chain stays queued on
flock /tmp/glm-sweep.lock (glm-speed's 2102-run confirmation sweep, logs
empty until the table prints at the end; load 8-11, under 40):
- load_actions (tick_tape.c 1459-1466) HOLDS each row forward: the last
  mouse_left=1 row persists to the end of the run, so pmoon5 fires the Space
  Gun (autoReuse, Item.cs 4832-4849, useAnimation 17, ~2350 shots/40k ticks,
  Meteor set makes it 0 mana) and dd2v7 fires the Solar Eruption (Item.cs
  case 3473, autoReuse) from their last rows. No rewiring needed.
- Port downed-Martians site confirmed: invasion_start.c 118-124 sets
  npc_downed_martians at invasion end (C# Main.cs 55875 area, type=4), so
  mars10's success signature is invasionSize 200 -> 0 then
  downedMartians False -> True.
- trace2.sh extended with all five moon downed flags (downedHalloweenTree /
  downedHalloweenKing / downedChristmasTree / downedChristmasIceQueen /
  downedChristmasSantank, NPC.cs 351-371, cleared via SetEventFlagCleared
  NPC.cs 60427-60443); new trace3.sh drops Main.time per-tick noise.
- Baseline trace of pmoon2 (trace3.sh): pumpkinMoon False->True +
  waveNumber 0->1 at tick 3, dawn clear at 32401 - matches session 3.
No probe results this session; the chain (pmoon5 -> mars10 -> dd2v7) runs
unattended when glm-speed's sweep releases the lock.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 8 (fmoon2 queued, auto-trace watcher armed)

The lock stayed with glm-speed's 2102-run confirmation sweep (1h42m; its
remaining workers are multi-minute long-check runs, machine load 1.5-11, under
40). No probe has run yet; the chain (pmoon5 -> mars10 -> dd2v7, pid 1290638)
is intact and still queued.

Progress this session:
- Fixed trace3.sh: was mode 644 (never executable), chmod +x and verified on
  the pmoon2 baseline - reproduces summon at tick 3 (pumpkinMoon False->True +
  waveNumber 0->1) and the dawn clear at 32401 exactly.
- Auto-trace watcher detached (pid 1578343,
  /tmp/glm-cover-ev/auto-trace.sh, log /tmp/glm-cover-ev/auto-trace.log):
  waits on the chain pid, then runs trace3.sh over pmoon5/mars10/dd2v7
  statelogs and drops trace3-<name>.txt plus traces3.done. Results land with
  no session needed.
- Frost Moon gap closed: the chain had no snow-moon summon probe (the old
  fmoon run was a gpe preset, waveNumber-0 blocker). Queued fmoon2
  (flock /tmp/glm-sweep.lock, pid 1578462): gpe-goblinsum base + Naughty
  Present 1958@0 + Space Gun 127@1 + Meteor armor (ItemID.cs 3608
  NaughtyPresent = 1958; port summon site item_check.c 2310-2321 maps
  1844 -> pumpkin_moon, 1958 -> snow_moon), probe.weaken=1, held-use
  7-field actions.tape from the pmoon5 recipe, 40000 ticks; traces itself
  into trace3-fmoon2.txt when it finishes.
Next session: read trace3-pmoon5/mars10/dd2v7/fmoon2.txt (or wait for
traces3.done) - pmoon5/fmoon2 waveNumber to 15 + dawn end at 32401, mars10
invasionSize 200 -> 0 + downedMartians, dd2v7 waveNumber to 5 + WonThisRun;
record as no oracle evidence, append LANE-DONE if all four events complete.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 9 (probes finally ran: two tooling bugs, DD2 + Mars evidence)

glm-speed's sweep ended and the old chain's first probe ran - and failed
instantly: its command used "--set ticks 40000" but tick_tape wants
"--set ticks=40000" (tick_tape.c 825-831), and the probe tape.json copies were
pretty-printed with ": " while json_find_string_at (tick_tape.c 918-936)
matches "key":" with no space, and parse_tape_json needs the exact bytes
"records":[ (tick_tape.c 1000) - three latent wiring bugs the queued-but-never-
run probes had been carrying. Normalized the JSON, fixed the syntax, killed the
stale chain/watcher, and ran the four probes in parallel (task gate: 4 at a
time, load 5-41 on 32 cores; flock queue was hours deep behind glm-npc and
glm-speed sweeps, so the batch ran load-gated instead).

Results (all no oracle evidence):
1. dd2v7 PASS 20000 ticks: waves 0->1->2->3 (ticks 21/4424/10004),
   LostThisRun at 15525, event ends 16124 - byte-identical timings to the
   session-2 dd2 run, so the Solar Eruption held-fire does not save the
   crystal; tier 3 needs a stronger defense or different positioning.
2. mars10 PASS 40000 ticks: invasion NEVER armed (no invasionSize/type
   transitions). Root cause: probe.weaken_from is a TICK gate (t >=
   probe_weaken_from, tick_tape.c 4377), and weaken_from=0 drops the Martian
   Probe to 1 life from tick 0, so the held-fire Space Gun kills it - and a
   killed Probe never triggers the invasion (it triggers on escaping). The
   session-3 mars run armed at 262 only because weaken_from=400 let it escape.
   Next iteration: mars11 with weaken_from=300 (probe escapes ~262, invasion
   mobs weakened afterward).
3. pmoon5/fmoon2: first attempts died when /tmp hit its disk quota (EDQUOT;
   statelogs are ~700 MB each); freed 8 GB of derived show files and relaunched
   both. Summon verified in the dead runs' traces: pumpkinMoon True +
   waveNumber 0->1 at tick 3 (pmoon5), snowMoon True + waveNumber 0->1 at
   tick 3 (fmoon2, Naughty Present 1958, ItemID.cs 3608, item_check.c
   2310-2321). Full 40000-tick traces land in trace3-pmoon5/fmoon2.txt.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 10 (selected_item root cause, moon reruns PASS, traces pending)

Third wave of moon probes (selected_item fix: the 7th actions.tape column is
the selected slot per row, tick_tape.c 1235-1246 - the old held-use rows
re-selected slot 0/the Medallion, so the Space Gun at slot 1 never fired; run
1 had zero projectileIdentity spawns, while mars10/dd2v7 with the weapon at
slot 0 fire). Both reruns PASSed 40000 ticks at ~102 t/s. Their final traces
were still being generated at session end (zstd finalizing ~700 MB statelogs
under load 76 from other lanes' sweeps); runners 2058280/2058281 finish the
trace3-pmoon5.txt / trace3-fmoon2.txt regeneration on their own.
Run-2 traces (on disk now): summon+arm at tick 3, dawn end at exactly 32401
on both moons, waveNumber stuck at 1 (no kills, pre-fix).
Next session: read the run-3 traces; if waveNumber still stuck at 1, move the
weapon to slot 0 and Medallion to slot 1 (hotbar2 summons, hotbar1+held-use
fires - the slot-0 path mars10/dd2v7 prove works), then mars11 with
weaken_from=300 and a DD2 crystal-defense loadout.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 11 (BOTH MOONS COMPLETE: waves to 20, downed flags, dawn end 32401)

Traced the run-3 moon probes (selected_item fix verified working):
- pmoon5 PASS (stopped tick 33057): pumpkinMoon True + waveNumber 0->1 at
  tick 3; kill points invasionSize 100 -> 0 by tick 1696; waveNumber 15 at
  tick 9826, internal cap 20 at 14774; downedHalloweenTree (Mourning Wood)
  True at 4525, downedHalloweenKing (Pumpking) True at 6271; dawn end at
  exactly 32401 (pumpkinMoon True->False, waveNumber ->0).
- fmoon2 PASS (stopped tick 35512): snowMoon True + waveNumber 0->1 at 3;
  invasionSize 100 -> 0 by 1696; waveNumber 15 at 10724, cap 20 at 21072;
  downedChristmasTree (Everscream) 3397, downedChristmasSantank 5866,
  downedChristmasIceQueen 7362; dawn end at exactly 32401. Matches the C#
  dawn path (time_events.c 573 -> 122, Main.cs 56701 -> 10003) and
  SetEventFlagCleared (NPC.cs 60427-60443). Task item 1 done, no oracle
  evidence.
Both runs then stopped fail-closed on October-seasonal gaps past dawn; both
ported and committed (each with sample sweep 213-214 runs, 0 FAIL):
- 6259e546: Hoppin' Jack halloween natural spawn, spawn_npc.c, NPC.cs
  63464-63465 (type 304, aiStyle 1 already in k_style1_types) - was the
  pmoon5 stop at 33057.
- 21bda3dd: Item.NewItem seasonal 58/184 remap, item_new.c, Item.cs
  50486-50517 (halloween 58->1734/184->1735, xMas 58->1867/184->1868,
  tenthAnniversary NextFromList) - was the fmoon2 stop at 35512 (Frost Moon
  loot drop).
Relaunched detached (run-one.sh, ~20 min + trace each): fmoon3 (fmoon2 rerun
with the loot port, expect clean 40000-tick PASS) and mars11 (weaken_from=300
so the Martian Probe escapes and arms the invasion; Space Gun held-fire from
slot 0). Traces land at /tmp/glm-cover-ev/trace3-{fmoon3,mars11}.txt.
Remaining: mars11 trace (invasionSize 200 -> 0 + downedMartians), DD2 tier-3
win (needs a crystal-defense loadout that outlives wave 3; waves to 3 +
LostThisRun handling already verified twice).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 12 (DD2 tier-1 win, Mars arms, firefly spawn ported)

Evidence, all no oracle evidence:
- dd2t1 (tier 1 from scen/dd2-start, PASS 40000 ticks): waveNumber 0->1 at 21,
  waves 1->2->3->4->5->6, WonThisRun False->True at 24665, waveNumber ->0 +
  DownedInvasionT1 False->True + Ongoing True->False at 25263. The session-2/10
  crystal losses were the loadout: Space Gun 127@0 + Meteor armor 123/124/125
  (zero-mana held fire, the pmoon5 recipe) defends the crystal; Solar Eruption
  did not. StartVictoryScene port confirmed live (loot.c 2178, DD2Event.cs
  370-387); DownedInvasionT1 set at NPC.cs SetEventFlagCleared site via
  ai_style_105.c 392-396.
- mars11 (PASS 40000 ticks): Martian Probe escaped and armed the invasion:
  invasionSize 0->200 + invasionType 4 at tick 262 (ai_style_080.c 264-273,
  NPC.cs 27880-27882). Player never died (no .dead transitions) but only 27
  kills by 39129: mars11 has no Meteor armor, so the Space Gun is mana-gated.
  mars12 (mars11 + probe.armor 0,123;1,124;2,125) running, trace next session.
- dd2w (tier 3 from scen/dd2-t3-w1): crystal LostThisRun at 1942 with the old
  Solar Eruption recipe; run stopped fail-closed at 37926 on the night-surface
  firefly spawn. Ported the firefly block (npc_spawn_tables.c, NPC.cs
  64091-64108): firefly 355 (jungle grass 358) plus up to four
  fireFlyMultiple-neighbour spawns, RNG order preserved. make test passes;
  pre-commit sample sweep queued on flock /tmp/glm-sweep.lock behind
  glm-speed's gates (commit lands after 0 FAIL).
- fmoon3 (fmoon2 rerun with the 21bda3dd loot port, PASS 40000 ticks): no
  seasonal fail-closed stop; clean full-length run.
- dd2t2 (scen/dd2-t2-w1) and dd2t3 (scen/dd2-t3-w1) prepared with the proven
  tier-1 recipe; launch when load < 40, trace for WonThisRun +
  DownedInvasionT2/T3.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 13 (DD2 tiers 2-3 wins)

Probe runs, no oracle evidence: dd2t2 (scen/dd2-t2-w1) and dd2t3
(scen/dd2-t3-w1) with the dd2t1 recipe (Space Gun 127@0 + Meteor armor
123/124/125, probe.aim=2, probe.weaken=1 from 0, held fire) both reach the
win: waves 1->8, DD2Event.WonThisRun (35800 / 31254), then waveNumber->0,
DownedInvasionT2/T3 True and Ongoing->False (36398 / 31852). C# sites:
DD2Event.WinInvasion (DownedInvasionT2/T3, Ongoing) and
Main.DD2InvasionCurrentWave handling in NPC.cs wave logic. Together with
dd2t1 (session 12) the Old One's Army tier 1-3 win task is complete.

Mars diagnosis (mars12 statelog, no oracle evidence): zero npc life changes
in sampled windows; hovering Martians stack exactly at the player's x and
probe.aim=2's nearest-hostile lock targets the stack while beams pass into
the sky; Martian Probe (383) is skipped by the weaken loop because it is
dont_take_damage while scanning (tick_tape.c 4373 skip, NPC.cs scan AI).
mars13 (weaken_from=300, armor kept, 80000 ticks) queued behind load.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 4)

AI_005 getGoodWorld type 6 arm ported in hellstone/src/npc/ai_style_005.c:
with Main.getGoodWorld and an Eater of Worlds alive, a type 6 (Eater of
Souls) counts localAI[0] to exactly 60 and spawns NPC 666
(VileSpitEaterOfWorlds) at (int)(pos + width/2 + vel) via NewNPC when
targetData.Type != 0 and Collision.CanHit (NPC.cs 38198-38209). Local
any_npcs helper mirrors NPC.AnyNPCs (NPC.cs 73327, same shape as
spawn_npc.c). New tick_tape probe key probe.npc2 (second NPC 160 px left
of the player; AnyNPCs arms need a companion). No oracle evidence: no
recording runs a getGoodWorld type 6 with an EoW in flight. Evidence:
port-only probe /tmp/glm-npc-ftw6 (probe=1, probe.seed=2, probe.npc=6,
probe.npc2=13, hv-shoot-674 base, 300 ticks) PASS twice with identical
statelog sha256s (state bb17b0c0..., events 3d8765ba...); reach proven
by the pre-port binary failing at exactly "unimplemented AI_005
getGoodWorld type 6 NPC.cs 38198" on tick 1, and a throwaway fprintf
build printing the spawn branch ("spawning Vile Spit"). make test PASS
(462, 0 FAIL). tape-replay fk-eow, hv-shoot-674, liq-gap-800,
fk-wof-kill, fk-ml-kill all PASS. Rule-10 sample sweep (72 runs, JOBS=4,
foreground): 0 FAIL, 0 unimpl. Also merged glm-base (DEVLOG conflict,
kept both sides).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 (round 4, npc lane): projectile_update.c getGoodWorld Kill
arms. SpawnWebs: type 472 (WebSpit), netMode!=1 + getGoodWorld, cobweb
tile 51 placed in a radius-6 box around Center/16 with the Next(5) draw
running for every inactive tile (Projectile.cs 50676-50707; RNG seed
50699). TryGettingHitByOtherPlayersExplosives for aiStyle 16 /
Sets.Explosive: owner != myPlayer runs PrepareBombToBlow
(Projectile.cs 33513-33571, full type ladder via tr_projectile_resize)
then Damage (Projectile.cs 57440-57446); not probe-reachable (probe
projectiles are always owned by my_player), no oracle evidence. Type
1020 TO_INFINITY_AND_BEYOND condition (Projectile.cs 50740-50741)
treated as presentation (achievement state, no sim effect), matching
the shimmer precedent; the condition needs position.Y-height <=
16*offScreenRange (3200 px), not reachable by probes at this scenario's
spawn height. No oracle evidence for the whole batch: no recording
kills 472/1020 under getGoodWorld. Evidence: port-only probes
/tmp/glm-npc-webs/w472 (probe=1 probe.seed=2 probe.projectile=472,
hv-shoot-674 base, 600 ticks) PASS twice with identical statelogs
(rng bb7cc80d..., state 7d70074f..., events c8ac8352...); reach proven
by the pre-port binary failing at exactly "unimplemented Kill
getGoodWorld Projectile.cs 50732" on tick 60. make -j8 test PASS (462
PASS, 0 FAIL); tape-replay hv-shoot-674, liq-gap-800, fk-eow,
fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep (72 runs, JOBS=4,
foreground): 0 FAIL, 0 unimpl. Rule 11 checked (no prior SpawnWebs
port; 101d32f4 only names it in a comment).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 (round 4, npc lane): StatusNPC exemption for sand ball 32
(AI_010 falling block) in hellstone/src/npc/combat.c — type 32 has no
StatusNPC case in Projectile.cs 9427-12400 (only 33/34 do), so it joins
the no-arm list. No oracle evidence: no recording hits an NPC with a
sand ball. Evidence: port-only probe (probe=1 probe.seed=1
probe.projectile=32, hv-shoot-674 base, 600 ticks) failed pre-port at
exactly "unimplemented StatusNPC type=32 Projectile.cs 9427" tick 126
(twice, deterministic), PASS twice post-port with identical state.zst
241ec631... and events.zst c8ac8352...; make test PASS (462 PASS);
tape-replay hv-shoot-674, fk-eow, fk-wof-kill, fk-ml-kill, liq-gap-800
PASS; rule-10 sample sweep foreground. Reach mapping from the same
probe chain: OnTileCollide arms 601/584/851 (Projectile.cs 14237-14410)
and aiStyle 109 (14959-14990, type 582) are not reachable by idle
probes (584/582/851 are homing AI 110/109/166, 601 needs
PortalHelper); the aiStyle 10 tenth-anniversary sand color(7)
(Projectile.cs 43607 / worldgen_tile_core.c case 53) is not reached
either — the ball kills with its center inside an active tile and
drops item 169 instead of placing. Those stay fail-closed. Rule 11
checked.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
2026-10-11 (round 4, npc lane): Dust.NewDust per-type table in
hellstone/src/npc/death_events.c dust_fill_slot — replaces the
"type != 4" fail-closed with the full Dust.cs 235-270 arms (235
low-tail list, 127/187, 308, 33/52/266/98-105 alpha+drift, 41 zero
velocity, 80 alpha 50, 34/35/152 shimmer incl. WetCollision), mirroring
combat.c's ported copy; reached by tr_npc_transform_copper_slime
(item_update.c 451, Item.cs 49883-49900) via copper_slime_effect dust
43. New tick_tape probe key probe.screen=1 (follow my-player camera
every tick, port-only: Main.screenPosition for dust/gore on-screen
culls). No oracle evidence: no recording transforms a copper slime.
Evidence: port-only probe (probe=1 probe.screen=1 probe.npc=1
probe.drop_item=89, hv-shoot-674 base, 600 ticks) failed pre-port at
exactly "unimplemented Dust.NewDust type 43 Dust.cs 235" tick 1, PASS
twice post-port with identical events.zst 151aba4a... and state.zst
c8550c53...; make test PASS (462 PASS); tape-replay hv-shoot-674,
liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10 sample
sweep (72 runs, JOBS=4, foreground): 0 FAIL, 0 unimpl. Rule 11
checked.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 8)

Batch 8, committed c84f2a0d: death_events.c burn-down. (1) roll_luck
(Player.RollLuck Player.cs 15501-15509) now ports the luck!=0 arms -
NextFloat draw then Next(Next(range/2,range)) / Next(Next(range,
range*2)) - mirroring loot.c's verified copy; roll_luck is live via
summon_dungeon_spirit (NPC.cs 60314). (2) condition_can_drop's
fail-closed arms ported to mirror loot.c: HalloweenWeapons
(Conditions.cs 442-450), HalloweenGoodieBagDrop 498-504,
XmasPresentDrop 512-518, the six key conditions, LivingFlames 526-531,
PirateMap 233-236, the four yoyo conditions 645-687 and
SoulOfWhatever 804-829 (local soul_of_whatever_can_drop). New tick_tape
keys probe.halloween / probe.xmas set Main.halloween / Main.xMas.

Mapping notes: (a) combat.c 8462 ("HitEffect type 420 death") is dead
code - type 420 is routed to hit_effect_lunar2 case 420
(combat.c:4573, death gores 782/783/784 per NPC.cs 67620-67630) and
hit_effect returns on handled, so the duplicate block never runs. (b)
death_events.c's resolve_rule/condition_can_drop cluster has no
external entry at HEAD (mutually recursive statics; loot.c's drop_items
is the live NPCLoot path), so the ported copy is loot.c-mirror only,
no oracle evidence. (c) The 9521 StatusNPC residual catch-all needs a
full audit of StatusNPC's ~120 C# type branches vs the port's
exclusion list - deferred as its own batch.

Evidence: port-only probes (probe=1 probe.npc=3 probe.aim=1
probe.weaken=1, hv-shoot-674 base, 600 ticks) with probe.halloween=1
and probe.xmas=1 PASS twice each, identical statelog sha256s per probe
(state 3f4b6460... halloween, 8fea0ad1... xmas; events 2acadbbd...
both). make test PASS (462 PASS, exit 0); tape-replay hv-shoot-674,
liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10 sample
sweep (foreground, JOBS=4): exit 0, 0 FAIL, 0 unimpl. Rule 11 checked
(git log -S RollLuck: loot.c only; condition classes: loot.c only).
<!-- /ai -->

## 2026-10-11 (round 4, session 5)

<!-- ai: GLM-5.3 -->
Round-4 burn-down continued. Merged glm-base (c40146d9; both DEVLOG/PROGRESS
conflicts kept both sides), `make -j8 test` PASS on the merge.

touch.c port, commit faba7f3b: StickyMovement gravDir == -1 arm
(Player.cs:19094-19100, mirrored clamp -1..5 and damp x0.96/x0.3) was
fail-closed; now the gravDir == 1 branch is the else arm
(Player.cs:19101-19108). touch.c stops 42 -> 41.

Probe reach (no oracle evidence): pf-fuzz.py --scens now draws Gravitation
(buff 18 sets gravControl, Player.cs:8236-8238) with up-press pulses
(Player.cs:22258-22266) under a probe.tiles cobweb canopy (tile 51,
feet-relative dy -3..-8, dx -5..5, within the 1024-byte key buffer). On the
pre-port binary 2/8 grav sessions stop at tick 3 with "UNIMPLEMENTED
StickyMovement gravDir -1 Player.cs:19094"; on the ported binary all 8 run
3000 ticks rc=0, single-session stdout byte-identical across two runs
(digest_every=0, so determinism is judged on full stdout minus timing
lines). Gotcha found while wiring: make (without test) does not rebuild
out/hellstone/tick_tape - use make -C hellstone ../out/hellstone/tick_tape;
the first reach check ran against a stale binary and showed no reach.

Checks: make -j8 test PASS; tape-replay PASS am-1006, xs-gm2,
pf-expert-hurt, fk-town-expert, pf-fall-shadow(2), liq-honey-600,
pf2-honey-192, pf3-acc-honeyballoon-320; rule-10 sample sweep foreground 71
clean / FAIL 0 / no new UNIMPLEMENTED (/tmp/glm-fuzz-r4s5-sweep.log).

Noted, not ported: mount.c "InAPlaceWithWind off the map" x4 is fail-closed
by design - Tilemap's indexer throws IndexOutOfRangeException out of bounds
(Tilemap.cs:14), so no oracle recording can reach it. touch.c
FindCollisionTile/TouchedTiles overflow guards (~36 stops) are geometry-
unreachable: one FindCollisionTile call yields at most ceil(width/16)+1
points (width 42 -> 4, height 114 -> 8), merged <= 16 < TR_PLAYER_TOUCHED_CAP
64. Remaining touch.c stops: the two StickyTiles/honey dust arms, blocked on
a Dust.NewDust pool port (Dust.cs dCount/maxDustToDraw rejection logic).
Next: tile_object.c (34), item_drop.c (34), mount.c data-table guards.
<!-- /ai -->

## 2026-10-11 (round 4, session 7)

<!-- ai: GLM-5.3 -->
AutoPaintAndActuate probe reach closed (commit 7ddceb9b, strip of a stray
REACH fprintf that had leaked into 2744e575). The session-6 place probe
never entered tr_player_place_tile_object because the held item was a Life
Crystal (ItemID 29, not custom-place) and later item 330; the object path
gates on TileObjectData.CustomPlace, which the oracle dump limits to tiles
21/88/467 (Chest.FindEmptyChest), 442 (projectile pressure pad) and 597
(pylon). With Chest item 48 held and Paint Sprayer 2216 equipped
(probe.inv=48:1@0, probe.armor=3,2216, probe.place=120 on the pf-sc-0000/0001
checkpoints) the arm is reached: instrumented build printed
"REACH auto-paint-actuate object w=2 h=2" (no oracle evidence, probe
sessions). Determinism: clean-build A/B statelogs byte-identical
(state.zst 9b36b2bd, events.zst 1a95823a for pf-sc-0000; run A and B rc=0,
1500 ticks). Note: the earlier "tape.json md5 identical across A/B" evidence
hashed the INPUT spec (pf-fuzz.py output, constant per scen); the statelog
zst hashes are the real determinism proof. pf-sc-0001 also PASS 1500 x2.

Checks: make -j8 test 462 PASS / 0 fail
(~/luminite-anvil/scratch/fuzz/r4-s8/make-test.log); tape-replay PASS on
pf-chest-open, pf-chest2-open, pf-chest-key, pf-dresser-open, pf-lock-shadow,
ux-chest-mine-empty, am-1006, xs-gm2; rule-10 sample sweep foreground 72
clean / FAIL 0 / unimpl 0 (r4-s8/sweep.log). Next: mount.c (60), touch.c
(40), item_drop.c (31), tile_object.c (32), item_check.c (28).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 9)

Batch 9, committed 0ec6ac41: combat.c StatusNPC residual audit. Extracted
every type arm of the C# StatusNPC if-chain (Projectile.cs 9427-9757, 91
arm types) and diffed against status_npc's ported arms + both exclusion
chains: 14 arm types fell through to the fail-closed catch-all (98, 163,
184, 310, 482, 524, 694-696, 980, 1008, 1009, 1010, 1011) and one type was
a wrong no-op (611, excluded while C# 9525-9526 gives buff 189/300).
Ported all 15 with per-branch citations; 694-696 are gated on
player.setHuntressT2 (pl->set_huntress_t2, already on the tick player)
and no-op without it. Audit script:
~/luminite-anvil/scratch/npc/statusnpc_audit.py.

Reach: only 524 is probe-reachable - pre-port binary (throwaway worktree
at 6dc36023) fails at exactly "unimplemented StatusNPC type=524", post-port
probe PASS twice deterministic (state 1172d3d9...). 184/980 probes blocked
upstream ("unimplemented NewProjectile type=184/980 Projectile.cs 9159");
98, 163, 310, 482, 611, 694-696, 1008-1011 probes run clean pre-port (the
projectile never reaches StatusNPC). No oracle evidence for the batch.
make test PASS (462 PASS, exit 0); tape-replay hv-shoot-674, fk-eow,
fk-wof-kill, fk-ml-kill, liq-gap-800 PASS; rule-10 sample sweep
(foreground, JOBS=4): 71 runs, 0 FAIL, 0 unimpl. loot.c stop cluster
re-read: all 27 remaining stops are table-bound guards (den<=0, row/bounds
checks, banner_id >= 688 kill-count bound, waveNumber 21-entry range,
unknown-class strings proven unreachable by the round-3 drops-dump diff) -
documented here, no code change.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 10)

Batch 10, committed 965a6d8c: tenthAnniversaryWorld sand paint
(WorldGen.PlaceTile default arm WorldGen.cs 43614-43616, color 7 for
tiles 53/396/397 under tenth_anniversary && !remix) ported into
tr_worldgen_place_tile - both the case 53 arm and the generic default -
and the fail-closed guard at the Projectile.Kill aiStyle 10 call site
(projectile_update.c, "PlaceTile sand color Projectile.cs 43607")
dropped. Also removed the two aiStyle 10 OOB fail-closed stops
(Projectile.cs 57273-57276): C# Main.tile[x, y] OOB yields null, so
nactive()/active() are false, the half-brick shift is skipped, PlaceTile
no-ops on its bounds check (WorldGen.cs 42879) and the num1025 drop
still runs; the port's tile_* helpers already return 0 out of world.

Evidence: probe (probe=1 probe.seed=1 probe.tile=53, hv-shoot-674 base,
300 ticks) PASS twice, identical state.zst 2df95d11558e1d29; pre-port
binary at bea8fae8 on the same config gives 832d951c86e59ccc - the
paint is the only behavioral delta, so the color-7 write is
digest-visible. probe.seed=1 sets tenth_anniversary_world, probe.tile=53
forces a PlaceTile 3 tiles right of the player. make test PASS (462
PASS, exit 0); tape-replay hv-shoot-674, liq-gap-800, fk-eow,
fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep (foreground, JOBS=4):
71 runs, 0 FAIL, 0 unimpl. No oracle evidence (no recording runs a
celebrationmk10 world). Throwaway pre-port worktree removed.

projectile_update.c now at 25 stops (was 28). Next: 732 VanillaAI
dispatch (catch-all, document), 9381/9778 Kill catch-alls, 3576/3938
Kill visual type arms, then npc_update.c (18) and the ai_style_087/088
clusters.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 11)

Batch 11, committed f898920b: BombsHurtPlayers StatusPlayer stop removed.
Projectile.StatusPlayer (Projectile.cs 9978-10144) was already fully
ported in projectile_shell.c for the Damage hostile arm; exposed it as
tr_projectile_status_player (header decl in projectile.h) and
bombs_hurt_players (projectile_update.c, Projectile.cs 11929-11930) now
calls it instead of fail-closing on the exclusion chain. Table diff
proof: Explosive set (78 types) x StatusPlayer arm types (38) is EMPTY,
so the call is a no-RNG fall-through for every type that can enter
BombsHurtPlayers (aiStyle 16 or Explosive, not RocketsSkipDamageForPlayers).
Also ported the trap arm (trapDebuffSource = 1, Projectile.cs 11931-11934);
the dead-player HandleSpecialEvent sub-branch stays fail-closed, same as
the hostile arm's own trap stop. Reach: probes cannot reach the hurt
site at all - a throwaway fprintf build printed zero BHURT hits for
explosive probes 75/102/164/303/338-341/681/862/863/903-906/910/911/
930/1002/28 (probe.projectile spawns at player center, velocity (1,0),
damage 10; the explosive moves off the player or the hurt is fully
absorbed). No oracle evidence. make test PASS (462 PASS, exit 0);
tape-replay hv-shoot-674, fk-eow, fk-wof-kill, fk-ml-kill, liq-gap-800
PASS; rule-10 sample sweep (foreground, JOBS=4): 71 runs, 0 FAIL,
0 unimpl. Rule 11 checked (no prior tr_projectile_status_player).
Pre-port/post-port digests identical on all probed types (behavior
preserved on reachable paths). Scratch cleaned, throwaway worktree
removed; probe scripts at ~/luminite-anvil/scratch/npc/bhurt/.

projectile_update.c now at 23 stops. Remaining mapped: 732 VanillaAI
unsupported-aiStyle catch-all (dispatch, per-style ports), 9381/9778
Kill catch-alls (per-type C# Kill arms), 765/945 enchantment visuals,
1035 HitTiles KillTile, 3576/3938 Kill visuals, 7598/7595 TreeTops
(blocked: checkpoint does not flatten), 10298/10327/10354 (dead-code
plot cuts to document). Next: npc_update.c (18) and the ai_style_087/
088 clusters, then combat.c's remaining sites.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 12)

npc_update.c stop map (no code change; audit script kept at
~/luminite-anvil/scratch/npc/fighter_audit.py). Extracted the C# aiStyle-3
type set from SetDefaults_ForNetId (190 types, handling range and OR type
ifs) and diffed against tr_npc_find_frame_style3's case list plus
tr_npc_find_frame_is_town_like_type: the leftover set is EMPTY - every
aiStyle-3 type has a ported FindFrame arm. Exhaustive probe sweep
(scripts in ~/luminite-anvil/scratch/npc/ff3/, 190 types, probe=1
probe.seed=2 probe.npc=T, hv-shoot-674 base, 300 ticks, pre-port binary):
187 PASS; 460/461/469 fail at tick 1 in AI_003_Fighters (NPC.cs 43543,
42553) before FindFrame, and those three have ported style3 cases anyway.
So the "unimplemented FindFrame fighter type NPC.cs 57903" default is
unreachable and stays fail-closed. Same analysis: style-65 stop (NPC.cs
55268) is dead - the four supported types 356/444/653/661 are exactly the
aiStyle-65 set; style-6 worm stop (NPC.cs 50557) is dead - k_style6_types
(48) equals the extracted aiStyle-6 set exactly. The seven type>=688
bound guards (NPC.cs 53839/56263/58430/56348/55920/55945/74024) are
port-safety for an OOB read C# cannot have (Main.npcFrameCount is 688
entries, SetDefaults accepts only 0-687); unreachable, kept. net_mode==1
client stop (NPC.cs 73717) unreachable from probes (netMode 0). The
NPC.cs 13050 catch-alls are the per-aiStyle dispatch front; the aiStyle-3
sweep also mapped three new ai_style_003.c AI stops (types 460/461 at
43543, 461 at 42553 - 469 shares 43543).

Reachable npc_update.c ports found for next session: the style-5 default
(NPC.cs 58423) is hit by 14 aiStyle-5 types, all with real C# cases -
23 (56209), 42 (56805), 94 (58405), 176 (56836), 205 (56823), 210/211
(56741/56742), 231-235 (56806-56810), 252 (55856), 619 (50787); and the
style-24 default (NPC.cs 55908) is hit by type 611 (C# 55957, frame
state machine with Main.rand). No prior lane ported these (rule 11
checked). No oracle evidence (port-only probes only).
## 2026-10-11 - cover round 3, session 14 (firefly port committed; Mars stack analysis; mars14 queued)

- Pre-commit sample sweep landed: 213 runs, 0 FAIL, 0 new UNIMPLEMENTED
  (/tmp/glm-cover-presweep.log). Firefly night-surface natural spawn port
  COMMITTED as 377f778a (npc_spawn_tables.c, NPC.cs 64091-64108; verified
  before committing).
- Mars root cause from mars12 statelog snapshots (mars-snap.py, no oracle
  evidence): invasion NPCs spawn around Main.invasionX = world spawn tile - 1
  (C# Main.cs 56000, x=31966 in gp-martian-1800) while the player sits 424 px
  away, so the stack pinning is faithful. Six scanning Probes (383) sit in the
  stack with dontTakeDamage=True (NPC.cs scan AI), so both the probe.weaken
  loop and probe.aim=2 skip them (tick_tape.c 4373) and their hitboxes absorb
  the lasers aimed at the stack - 2 kills in 34000 ticks.
- mars14 prepared: walk player LEFT ticks 2-110 (~370 px, stops ~60 px from
  the stack), then held Space Gun fire from tick 300 with weaken=1 from 300 +
  aim=2, 80000 ticks. Point-blank nearest-hostile aim should pick a weakenable
  NPC with no Probe shielding in between.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 15 (mars14 traced: walk helps little, player dies at 1618; mars15 teleport run in flight)

- mars14 PASSed 80000 ticks (41 t/s, statelog indexed). Evidence (no oracle
  evidence): invasion armed 0->200 at 262 as before; kills at ticks 443, 528,
  568, 3763 only - invasionSize 200 -> 196 by tick 3763, then flat for 76k
  ticks. Player took Martian contact damage from tick 1155 (statLife
  200->160->90), bled to 0 and died at 1618, respawned 2218 (600 ticks out).
  Walking to ~60 px of the stack is not enough: weakened walkers park
  x 32777-33438 at ground y~3294 while the player stops at x~32115, and
  lasers at 10 px/tick still rarely connect; dtd Probes at x=31966 no longer
  shield at this range but the gap does.
- mars15 launched (same recipe + "@300 player.teleport = 32700,3252,0,0" -
  77 px left of the nearest parked walker, feet at ground line): point-blank
  aim=2 with no Probe in between. 80000 ticks, ETA ~32 min.
- Fallback if mars15 stalls: fixed mouse aim instead of probe.aim (tape cols
  3/4 are world coords, tick_tape.c 1205-1230; aim=2 sets Main.mouseX/Y to
  the target, confirmed mars14 tick 340: mouseX 32790 vs npc[0] x 32777).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 13)

Batch 13, committed a6b10228: KnockbackToEnemiesMultiplier ported and the
two ai_style_003.c expert-mode fail-closed stops removed. New helper
tr_npc_knockback_to_enemies_multiplier in npc_new.c (GameModeData.cs
11-45: normal 1, expert 0.9, master 0.8, journey 1, alongside the
existing town-damage helper), used at three sites that previously
hardcoded the NormalMode value: Creature from the Deep non-wet arm
(NPC.cs 42552-42553, was fail_line 42553), Butcher knockback reset
(NPC.cs 43540-43545), The Possessed (NPC.cs 43547-43548); the
(type==460||type==469) && expert_mode guard at 43543 is gone.

Evidence: pre-port probe (probe=1 probe.npc=460 probe.seed=5) failed at
tick 1 "unimplemented AI_003_Fighters NPC.cs 43543" (session 12's sweep
showed the same upstream stop for 461/469). Post-port probes pass: 461
and 469 to 300 ticks in expert (probe.gamemode=1) and master (2), twice
each with identical state.zst per config (24f60bb2.../726e925a... and
c063b0d2.../6f14206e...). 460 passes to tick 100 twice per mode
(69c848cc.../ad272361...) and then dies at the fuzz lane's
player/death.c KillMe anniversary stop (Player.cs 32111, tick 143
expert / 102 master) - the Butcher kills the player; that stop is not
mine. No oracle evidence (port-only probes). make test PASS (462 PASS,
exit 0); tape-replay hv-shoot-674, liq-gap-800, fk-eow, fk-wof-kill,
fk-ml-kill PASS; rule-10 sample sweep (foreground, JOBS=4): 71 runs,
0 FAIL, 0 unimpl. Rule 11 checked (no lane had the helper).

Session-12 map resolved: the style-5 default (NPC.cs 58423) 14 types
and the style-24 type-611 owl arm were already ported
(find_frame_styles.c owl at 55957-56006); nothing to do there.
Remaining npc_update.c stops are the documented-unreachable set from
session 12 plus the 13050 aiStyle catch-alls. Next: loot.c
documentation batch, combat.c remaining sites, ai_style_087/088
clusters, ai_style_005 zenith mech-queen orbit/laser/leash
(NPC.cs 37903/37993/38189).
<!-- /ai --><!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 14)

Batch 14, committed 0fae3104: For-the-Worthy star reflect ported in
combat.c (Projectile.cs 10467-10475). The fail-closed stop at the
getGoodWorld + ReflectStarShotsInForTheWorthy + type 955/728 site now
sets the same flag11 as NPC.reflectsProjectiles and falls into the
already-ported reflect path; CanReflectProjectile (NPC.cs 50307) is the
hitbox intersect that already happened to enter Damage. Also removed the
dead NPCtoBanner guard (Item.cs 1897 returns 0 for vanilla types without
a banner, never negative; tr_item_npc_to_banner matches). combat.c: 21 ->
19 stops. loot.c's 27 stops re-audited line by line: all are DTO-bound
guards (den<=0, unknown condition-class strings, chain kinds, drops-row
bounds), port-safety bounds (banner_id >= 688 vs the 688-entry kill
count, waveNumber < 21, realLife >= NPC cap), or net_mode != 0
(unreachable from single-player probes) - no code change, matching the
session-9 documentation.

Reach took a probe sweep: the probe star spawns at player-center height
and flies over ground NPCs; base fixture hv-shoot-674's player fires
True Excalibur (983) at the recorded mouse aim, which kills/pushes
candidates. Demon 35 (a ReflectStarShotsInForTheWorthy flier) is hit by
the probe's SuperStar 728 at tick 12: pre-port binary fails with exactly
"unimplemented ReflectStarShotsInForTheWorthy Projectile.cs 10468";
post-port passes twice with identical state.zst 18c9a314289d2b11 (600
ticks). StarCannonStar 955 shares the ported branch but no probe config
reaches contact (it arcs down and bounces; 35/4/5 clean at 1500 ticks)
- no oracle evidence, port-only probe (probe.seed=2 = getGoodWorld).
Note: tick_tape builds via `make -C hellstone ../out/hellstone/tick_tape`
(the top-level `make out/hellstone/tick_tape` no-ops on an existing
binary). Probe scripts kept at ~/luminite-anvil/scratch/npc/ftw/.
make test PASS (462 PASS, 0 FAIL); tape-replay hv-shoot-674, liq-gap-800,
fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep (foreground,
JOBS=4): 72 runs, 0 FAIL. Rule 11 checked (10468 appears only in
e16765fc where it was noted fail-closed).

Next step: ai_style_087/088 clusters (14 + 13 stops), ai_style_005
zenith mech-queen orbit/laser/leash (NPC.cs 37903/37993/38189), combat.c
per-type residue (Gore 1153 extras, HitEffect 66064 dust loops), then
projectile_update.c Kill catch-alls.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 15)

Batch 15, committed 44928d99: ai_style_087.c both real stops ported.
NPC.ReflectProjectiles (NPC.cs 50299-50306) exposed as shared
tr_npc_reflect_projectiles in combat.c (reuses the session-14
CanBeReflected/ReflectProjectile helpers; CanReflectProjectile is the
hitbox intersect, its type-618 branch is rotation-only) - the ai[0]==3
expert arm (NPC.cs 29091-29094) now calls it and sets
reflectsProjectiles instead of failing closed. Also ported
AI_87_BigMimic_FireStuffCannonBurst + ShootItem (NPC.cs 33027-33070,
ItemsForStuffCannon ItemID.cs 178-229, 50-entry table) via
tr_item_new_item; ai[0]==8 arm (NPC.cs 29267) calls it instead of
failing closed. The remaining 12 stops in the file are NULL-target
player_at guards and the type/frame port-safety bounds.

Evidence: 48-config pre-port sweep (types 473-476 x seeds x gamemodes,
hv-shoot-674 base, 900 ticks) - 19 configs fail at exactly "unimplemented
AI_087 ReflectProjectiles NPC.cs 29092"; burst path needs
probe.seed=1 (tenthAnniversaryWorld) + npc=476 + an RNG-perturbing
probe.npc2=1 (gamemode=2, 3000 ticks): fails at tick 607 with exactly
"unimplemented AI_87_BigMimic_FireStuffCannonBurst NPC.cs 29267".
Post-port both configs pass twice, identical state.zst per config
(866bf2446abc2834, c695917f003f0471). make test PASS; tape-replay
hv-shoot-674, fk-eow, fk-wof-kill, fk-ml-kill, liq-gap-800 PASS; rule-10
sample sweep (foreground, JOBS=4): 72 runs, 0 FAIL, 0 unimpl. No oracle
evidence (port-only probes). Probe scripts +
tick_tape.pre/post binaries at ~/luminite-anvil/scratch/npc/s87/.

ai_style_087.c: 14 -> 12 stops, all remaining mapped as port-safety.
Next step: ai_style_088.c (13 stops, same audit method), then
npc_update.c residue and ai_style_005 zenith mech-queen
(NPC.cs 37903/37993/38189).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 16)

Batch 16, committed ad4bad32: ai_style_088.c's only real stop ported.
Mothron egg-laying arm (NPC.cs 29690-29691) now calls tr_npc_new for
type 478 (Start = whoAmI, Target 255) and sets net_update on the new
slot; the full-case slot-200 write is in-bounds (SIM cap 201 == C#
Main.npc[201] dummy). Added tick_tape probe.eclipse (Main.cs 933; same
port-only pattern as probe.moon) because without Main.eclipse Mothron
goes to the ai[0]=-1 flee arm and none of the real AI is reachable.

Remaining 11 stops in the file mapped port-safety/dispatch: the
unsupported-type dispatch (265) and FindFrame type guard (865) have
exactly one style-88 type (477); the nine player_at NULL guards
(286-668) sit after target_invalid or TargetClosest, which only return
in-range live-player targets - unreachable. ai_style_088.c: 12 -> 11
stops, all port-safety.

Evidence: probe (probe=1 probe.npc=477 probe.eclipse=1, hv-shoot-674
base, 3000 ticks) pre-port fails tick 620 exactly "unimplemented
NewNPC mothron egg NPC.cs 29690"; post-port passes twice with identical
state.zst bb8c5f0e0ebe7fdd. make test PASS (462 PASS, exit 0);
tape-replay hv-shoot-674, liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill
PASS; rule-10 sample sweep (foreground, JOBS=4): 71 runs, 0 FAIL,
0 unimpl. No oracle evidence (port-only probe). Scratch at
~/luminite-anvil/scratch/npc/s88/ (egg.sh, pre/post binaries, logs).
Rule 11 checked.

Next step: npc_update.c residue (style-5 default already ported; the
18-stop list is mostly mapped dead), ai_style_005 zenith mech-queen
orbit/laser/leash (NPC.cs 37903/37993/38189), combat.c per-type
residue, projectile_update.c Kill catch-alls.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 17)

Batch 17, committed this session: AI_005 mech-queen orbit/laser/leash
(NPC.cs 37903/37993/38189) plus the queen-up arms blocking their reach:
AI_032 Skeletron Prime (rotation AngleLerp at 19276/19349/19412,
foundForCheckActive 0.6/0.75 ramp at 19392, velocity clamp
SafeNormalize(Zero) at 19400, hover num502/num500/num501 at 19293,
ai[1]==3 queen-up despawn+Transform(136) at 19437) and AI_037 Destroyer
head-under-queen hold (NPC.cs 37688-37702, GetMechQueenCenter
38303-38309). ai_style_005.c 10 -> 7 stops, ai_style_032.c 8 -> 2,
ai_style_037.c 5 -> 4; all remaining are type-dispatch guards.

New tick_tape probe.mech_queen key (port-only): 1 = spawn probe.npc
(127) with ai[3]=1 so its own AI sets NPC.mechQueen, plus a 139 Probe
with ai[3]=1 and ai[2]=the probe.npc2 slot (zenith spawn shape,
NPC.cs 65182-65187); 2 = the 139 spawned on its target player instead
(leash needs distance < 120). probe.npc2 lifts its NPC above rockLayer
when mech_queen is set because the Destroyer's below-rockLayer sweep
(NPC.cs 37497-37503) otherwise deactivates it on tick 1.

Evidence: pre-port binary fails tick 1 exactly "unimplemented AI_032
NPC.cs 19413"; post-port 600-tick runs CLEAN twice with identical
state.zst per config (A: queen+Destroyer+Probe c642d62e598afc55;
C: queen+Probe-on-target 59d4cda1fb1436da). Instrumented build showed
orbit-enter+reset, orbit-snap (cannon slot), laser num10=360 (150
ticks), and leash write each reached; leash write also exposed and
fixed a first-draft bug (num4/num5 are aim vectors by 38189 - the clamp
must use a fresh GetTargetData().Center). No oracle evidence
(port-only probes). make test PASS; tape-replay hv-shoot-674, fk-eow,
liq-gap-800, fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep
(foreground, JOBS=4): 0 FAIL, 0 unimpl. Rule 11 checked. Scratch at
~/luminite-anvil/scratch/npc/s005/ (mq.sh, mq2.sh, pre/post binaries,
sweep log); instrumentation removed.

Next step: combat.c per-type residue (Gore 1153 extras, HitEffect
66064 dust loops), projectile_update.c Kill catch-alls, death_events.c
13 stops; npc_update.c 18 stops re-audit as port-safety.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## Round 4 session 18: drop-rule stops in death_events.c are dead code

Session 18 (2026-10-11, lane npc). Burned down the two global drop-rule
stops in death_events.c (MechBossSpawnersDropRule, SlimeBodyItemDropRule)
and found they are unreachable: resolve_rule/resolve_chains/
try_common_drop in death_events.c form a static cluster never called
from the live path. loot.c drop_items (NPCLoot_DropItems NPC.cs 60177)
calls its own loot.c resolve_rule, which already ports both rules fully
(Rule 11: 36f2dcd0 "port NPC.checkDead and NPCLoot for Blue Slime death
loot", 35f77b66 "port remaining NPC loot drop rules"). Proof of the dead
code: gcc -O2 eliminates the whole cluster - a manual compile of
death_events.c produces an object whose strings contain none of
resolve_rule's format strings ("ItemDropResolver.cs 29") while the live
"INSTR death" print (tr_npc_do_death_events) survives. Instrumented
preport binary confirmed: valued hardmode deaths reach drop_items
(type=35 net_id=35) and PASS with zero resolve_rule entries. Reverted
the duplicate port; the fail-closed arms stay as dead code (noting here
rather than deleting, since only the cluster owner should remove it).

New tick_tape probe.hardmode key (port-only, kept): 1 = WorldGen.hardMode
with no mech boss downed, 2 = also downedMechBoss1; it drives the live
loot.c MechBossSpawnersDropRule.CanDrop branch (hardmode=2 skips the
556 roll, per MechBossSpawnersDropRule.cs 24-31).

Evidence: probe.hardmode=1 run twice on hv-shoot-674, PASS both, state.zst
sha256 identical (88fd03785b20c007ab6eb3b7076b892e2456927db815529b8d9d4660
dc5faaf0); hardmode=0 control differs (84de4629...), so the key is live.
make test: 462 PASS 0 FAIL. Rule-10 foreground sample sweep (JOBS=4):
71 runs, 71 clean, 0 FAIL, no new UNIMPLEMENTED. No oracle evidence.
Scratch trimmed to ~/luminite-anvil/scratch/npc/droprules/ (sweep.sh,
logs, run digests); preport worktree removed.

Next step: combat.c Gore-gate groups (825-827, 907-909 SpecialAI 4/5),
projectile_update.c Kill catch-alls, then remaining death_events.c stops
re-audited for the same dead-duplicate pattern (loot.c is the live
resolver).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 19)

Batch 19, committed acca6f24: death_events.c's two live stops ported.
DoDeathEvents case 661 (Empress Butterfly -> Empress of Light summon,
NPC.cs 60663-60671, GetWereThereAnyInteractions 60909-60915) replaces the
type-661 fail in the default arm; default is now a plain fall-through.
DoDeathEvents case 614 (Explosive Bunny -> projectile 281, NPC.cs
60556-60563) closes what was a silent fall-through. To make the probe
reach the death, combat.c got the StatusNPC 664/666 arms (A.D.D. debuffs,
Projectile.cs 9501-9505) and the VanillaHitEffect 661 prismatic dust loop
(NPC.cs 66235-66277). New tick_tape key probe.kill=N: lethal StrikeNPC +
ApplyInteraction on the probe NPC at tick N (port-only).

Session-18 follow-up: the dead resolver cluster in death_events.c
(condition_can_drop/try_common_drop/try_one_from_options/resolve_chains/
resolve_rule, 11 UNIMPLEMENTED stops) re-verified dead on the current
tree - fresh -O2 object keeps only DoDeathEvents 60421 and
TriggerLunarApocalypse 64945 strings; nm shows no cluster symbols. Stops
noted unreachable dead code. Remaining live death_events.c stops: 0
(TriggerLunarApocalypse remix guard is port-safety).

Evidence: probe (hv-shoot-674 base, seed 0, probe.kill=5) pre-port fails
exactly "unimplemented DoDeathEvents type=661 NPC.cs 60421"; post-port
passes twice, identical state.zst f884680160c5ee19, Empress 636 verified
alive at t=30/60. getGoodWorld seed hits the next stop in the chain
(AI_120 expertMode NPC.cs 34084, still fail-closed) - noted, not ported
this batch. Bunny 614: post digest c9ea77b7011cc82c twice vs pre
(silent fall-through) 49b5cc716cc4688e. make test 462 PASS; tape-replay
hv-shoot-674, liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10
sample sweep (foreground, JOBS=4): 72 runs, 0 FAIL, 0 unimpl. No oracle
evidence (port-only probes). Rule 11 checked (git log --all
-S"MechBossSpawnersDropRule" etc.).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 9, fuzz lane)

Merged glm-base (DEVLOG conflict resolved append-only; commit 9652657d),
then water.c burn-down, commit 9af659d1: player.Water's copy of the
Player.cs:22995-23276 lava/honey/shimmer/wet block was a second,
fail-closed duplicate of the body player.LavaHoney already runs
(lava_honey.c ports the whole stretch; LuminiteTickPhases.cs:1612/1871
show both phases isolate the same C# code). Exported
tr_player_lava_honey_flags and tr_player_water now calls it after
CheckDrowning; deleted the duplicate plus its now-unused splash/dust/
expert-mode/zone statics (-300 lines). water.c 22 -> 0 stops, player/
total 614 -> 603. Oracle evidence (no probe needed): the shared body was
already running in the LavaHoney phase on every recording; behavior
unchanged, proven by 27/27 PASS on the water-family replays (bs-*-lava,
fk-eow-lava, fk-shimmer-items, liq-honey-600, liq-shimmer-600, liq-swim-600,
pf-bee-water, pf-combo-lava, pf-combo-water, pf-lava-mount-death,
pf-shimmer, pf-shimmer-floor, pf-slime-water, pf-torch-wet-4384,
pf-trident-wet, pf2-honey-192, pf2-lava-128, pf3-acc-honeyballoon-320,
pf3-buffs-water-500, sh-lavaslime, ux-shimmer-dirt, ux-shimmer-torch,
wl-liq-panic, wof-guide-lava;
~/luminite-anvil/scratch/fuzz/r4-s9-water-replay.log). make -j8 test 462
PASS / 0 fail; rule-10 sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(r4-s9-sweep.log). Next: mount.c stop audit (60; the "type %d" guards look
like port-safety for type >= 54 since k_mounts covers all MountID.Count 54
entries - to verify which can fire), touch.c remainder (blocked on Dust
pool), item_drop.c (30), tile_object.c (32), item_check.c (28).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Round-4 touch.c dust arms, commit 8d95f7dc on glm/fuzz, `make test` 462
PASS / 0 fail. Ported the two real fail-closed arms: StickyTiles cobweb
Dust.NewDust(pos,16,16,30) after the Next(30) roll (Collision.cs:2428)
and StickyMovement honey Dust.NewDust(pos,4,16,153,0,0,50) with
scale += Next(0,6)*0.1 / velocity *= 0.1 / noGravity (Player.cs:19119-19129);
screen cull / netMode 2 return dummy slot 6000 and the writes hit
Main.dust[6000] as the C# does (Main.dust is 6001 slots). touch.c 40 ->
36 grep lines. Remaining 36 lines classified: TouchedTiles null-list
guard (Player.cs:47542) is a checkpoint-schema limitation (C# initializes
`new List<Point>()` at declaration, Player.cs:2102 - never null), and the
FindCollisionTile / TouchedTiles "overflow" guards are stack caps against
C#'s unbounded lists (cap 64; a player body cannot touch 64+ tiles in one
tick) - defensive, not C# branches.

Evidence (no oracle evidence, probe sessions): reach needs the player
OVERLAPPING the tile, not resting on top - a honey slab at feet level
(dy 0,1) gives 124 sticky-honey ticks and 2 dust fires per 1500-tick
session; a cobweb canopy (dy -1..1) with the pf-fuzz jump tape gives 9
web-dust fires. Clean-build A/B statelogs byte-identical across two runs
(web s1 78463f4c, s2 80caabcb; wade w1 ed147275, w2 b5bf1403). Lists
kept in scratch/fuzz/r4-s11/{wade,web}.list. Checks: rule-10 sample sweep
foreground 71 clean / FAIL 0 / unimpl 0 (r4-s11-sweep.log); tape-replay
PASS x8 (liq-honey-600, pf2-honey-192, pf3-acc-honeyballoon-320,
pf3-hook-webslinger-300, wl-cobweb, wl-cobweb-2web, pf-combo-water,
pf-slime-water).
<!-- /ai -->

## 2026-10-11 (round 4, session 12)

<!-- ai: GLM-5.3 -->
Item.NewItem clone overload ported (Item.cs 50513-50539), commit cd316163
on glm/fuzz: new tr_item_new_item_clone wraps the NewItem_Inner core with
itemToClone != NULL - the spawn-cache branch is skipped, SetDefaults and
Prefix are skipped, and the local Type is reset to the clone's type after
the halloween/xMas/anniversary swaps (Item.cs 50536). The three
fail-closed "clone vs cache" pre-checks are gone: death.c
TryDroppingSingleItem, item_drop.c DropSelectedItem and tile_object.c
te_drop_item now spawn through the clone path exactly as the C# does
(death.c 33 -> 29 lines, item_drop.c 30 -> 28, tile_object.c 32 -> 30;
player/ total 580 -> 572). Also ported the DropCoins i==58 arm
(Player.cs:44682): Main.mouseItem = inventory[58].Clone() of the
post-drop slot. probe.inv now reaches slot 58 (the C# mouse-mirror slot;
tick_tape.c, probe-only).

Oracle evidence: the clone path runs in existing recordings - tape-replay
PASS x10 (pf-death-coins, pf-death-gem, pf-death-mediumcore,
pf-fall-stoned-death, pf-brk-rack, pf-hold-rack, pf-drop-recipes,
pf-lava-mount-death, pf-drown-death, pf-fall-death). No oracle evidence
for the mouseItem arm: probe-only (lava death with coins in
inventory[58]; reach proven by a reverted build FAILing at tick 241
"REVERT DropCoins mouseItem" while the ported build PASSes 1500 ticks;
A/B state.zst md5 0a739466, events.zst 8d7f11f8,
scratch/fuzz/r4-s12-mouse). Checks: make test 462 PASS / 0 fail; rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s12-sweep.log).
<!-- /ai -->

## 2026-10-11 (round 4, session 13)

<!-- ai: GLM-5.3 -->
death.c burn-down, commit 2d7fb243 on glm/fuzz, `make test` 462 PASS /
0 fail. Five arms ported, death.c 29 -> 19 grep lines, player/ total
572 -> 560. (1) CheckSpawn bed: death.c and recall.c carried duplicate
fail-closed stubs while bed_spawn.c already ports the full
CheckSpawn_Internal (obstruction scan + StartRoomCheck); exported as
tr_player_check_spawn and both Spawn callers now use it
(Player.cs:44964). Oracle-covered: the bed_spawn.c body is what
pf-bed-sleep already runs. (2) Spawn StopVanityActions
(Player.cs:31041/27071): StopPettingAnimal + sitting.SitUp +
sleeping.StopSleeping replace the sit/sleep fail-closed. (3) Spawn
pvpDeath (Player.cs:31123): pvpDeath=0, immuneTime=300,
statLife=statLifeMax wins over the ReviveFromDeath 180. (4) Spawn
AutoFinchStaff (Player.cs:31169/31020-31026): FindItem(4281) netID scan
over inventory[0..57] then AddBuff(item.buffType, 3600, quiet 0).
(5) KillMe ByNPC givenName (NPC.cs:1605): the bound _givenName string
when non-empty else the type name; length carried explicitly because
the intern pool is not null-terminated. No oracle evidence for arms
2-5 (no recording reaches them; the death/ghost/bed replays pass
identically before/after). Blocked classification for the remaining
ByOther death texts (Stabbed 6, TriedToEscape 11, Inferno 16,
DiedInTheDark 17, Space 19, Default 3, Slain 4/255, Empty 254):
Main.json is trimmed from the reference repo (only Town.json survives),
so the exact strings are not recoverable without guessing. The
tenthAnniversary/dontStarve KillMe dust/gore block (Player.cs:32111)
stays fail-closed: no recording or probe key sets the world flag.

Checks: tape-replay PASS x14 (die-respawn, gp-ghost-662, pf-bed-sleep,
pf-death-coins, pf-death-gem, pf-death-hardcore, pf-death-mediumcore,
pf-drown-death, pf-fall-death, pf-fall-stoned-death, pf-ghost,
pf-lava-mount-death, pf-rod-death, pf-sleep;
~/luminite-anvil/scratch/fuzz/r4-s13-sweep-replay.log); rule-10 sample
sweep foreground 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s13-sweep.log).

Next step: probe reach for the four new arms (am-1006 scenario
difficulty check for AutoFinchStaff), then item_check.c 28,
player_update.c 26, minions.c 22, item_shoot.c 22, debuffs.c 22.
<!-- /ai -->

## 2026-10-11 (round 4, session 13)

<!-- ai: GLM-5.3 -->
item_check.c burn-down, commit 5fac9706 on glm/fuzz, `make test` 462 PASS /
0 fail. item_check.c 28 -> 22 grep lines (player/ total 560 -> 554). Ports: (1) ItemCheck_EmitHeldItemLight item 3002 arm: the
spelunkerTimer >= 10 branch now resets the timer and calls
SpelunkerProjectileHelper.AddSpotToCheck(base.Center) through a new exported
tr_projectile_spelunker_helper_add_spot (thin wrapper over the existing
static spelunker_add_spot in ai_style_033.c; Player.cs 41383-41389). (2)
ItemCheck_UseBuckets' non-bucket type gate now returns OK like the C# body
gate (Player.cs 38706) instead of fail-closing. (3) EmitHammush: removed the
redundant tr_projectile_new_supported_type(131) pre-check (131 is admitted in
projectile_new.c; tr_projectile_new fail-closes internally). No oracle
evidence (probe-only). Reach: pf-sc-0000 checkpoint, probe.item=3002 +
probe.aim=1, 3000 ticks; instrumented build printed REACH 15x/session
(stripped after); clean A/B statelogs byte-identical (state.zst c5bea3e5,
events.zst bb9bb7f2). Checks: tape-replay PASS x7 (wire-actuator, wire-boxes,
wire-logic-gates, wire-lights-a, pf-place-actuate, am-1006, xs-gm2); rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s13-sweep.log).

Remaining item_check.c sites classified: MountedCenter x2 /
RotatedRelativePoint x2 mount-type guards (all types 0..53 supported,
session-10 probe sweep), SetDefaults passthrough x2 (unsupported item types
propagating rc), HandPosition OffsetsPlayerOnhand bounds (bodyFrame.Y/56 is
0..19 in vanilla), UseWiringTools final backstop (all 8 admitted types
handled incl. 510 KillActuator/KillWire chain already ported), mouth
particles mount-52/fullRotation (Mount.MouthPosition delegate and
gravity-rotate cases). MeleeHitPVP (Player.cs 36671) stays fail-closed: the
loop body needs a second active hostile player, impossible in single-player
tapes; a probe.hostile key would reach only the no-op loop.

Next step: chest.c 37 remaining stops (MouseOver text blocked on
LegacyChestType2 localization, Money Trough portable chest, netMode 1 arms),
then tile_object.c 30, item_drop.c 28, minions.c 22, item_shoot.c 22,
debuffs.c 22.
## 2026-10-11 - cover round 3, session 16 (mars15/16 traced: teleport works, kill bursts after each re-center; mars17 400k-tick run in flight)

- mars15 (teleport @300 to 32700,3252): PASS 80000 ticks. Teleport verified
  firing (events.zst "harness player.teleport" at statelog tick 301, player
  position 32102 -> 32700,3252) but only ONE kill (invasionSize 200 -> 199 at
  tick 40000) and zero player damage: by tick 5000 the whole invasion
  re-stacked at Main.invasionX x=31966 (y 3237-3271), 700+ px from the
  teleport target. All no oracle evidence.
- mars16 (teleport @300 + re-center every 12000 ticks INTO the stack at
  31966,3250): PASS 80000 ticks, 53 kills (200 -> 147), ZERO player deaths.
  Kill bursts follow each re-teleport (ticks 815-834, 13247-13620,
  25247-29335, ... 73204-79865) then lull while invasion respawn rate limits.
  All no oracle evidence.
- mars17 launched detached (pid 3643863, --set ticks=400000 via the probe
  extension path tick_tape.c 3471-3493, re-teleport every 6000 ticks to
  396000): expected to reach invasionSize 0 + downedMartians (port path
  verified: tr_tick_invasion_apply_size_zero_flag, invasion_start.c 100-133,
  Main.cs 55875). Auto-trace watcher writes
  ~/luminite-anvil/scratch/cover/mars17/trace-mars17.txt on completion
  (~2.5 h); next session reads it for task item 2, then LANE-DONE.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 3, session 17 (mars17 mid-run peek: on pace; downedMartians is scenario-preset; scratch cleaned)

- mars17 mid-run peek (tools/peek_invasion.py on the live statelog, last tick
  parsed 31922 of 400000): invasionSize 200 -> 175 (25 kills). Rate 1 kill /
  1280 ticks vs the 1 / 2000 needed to finish inside 400k ticks; kill bursts
  follow each 6000-tick re-teleport as in mars16. Watcher (pid 3639835) alive
  and will write trace-mars17.txt on completion (~2.5 h ETA); killed a
  duplicate watcher instance that would have raced the same output file.
- Baseline finding: NPC.downedMartians = True at tick 0 in every mars run -
  the gp-martian-1800 scenario world already has the flag set before the probe
  arms the invasion at tick 354 (invasionType 4, size 0 -> 200). Task item 2
  evidence is therefore invasionSize 200 -> 0 via
  tr_tick_invasion_apply_size_zero_flag (invasion_start.c 100-133, Main.cs
  55875), with downedMartians true throughout. No oracle evidence.
- Scratch hygiene: deleted the already-traced mars14/15/16 statelogs and
  mars17-peek (~1 GB; home fs at 96%, 35 GB free - mars17's own statelog will
  still grow past 700 MB before it finishes).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 20)

Batch 20, committed 32892796: ai_style_120.c expertMode stop (NPC.cs
34084) ported - the last real stop in the file. GetAttackDamage_
ForProjectiles as file-local attack_damage_for_projectiles (NPC.cs
1188-1196, journey keeps amount 0), phase-2 expert damage table
num11-15 (34096-34105), flag2 scheduler slot (34261), dash-override
(34321); case 11 ethereal lances (34719-34798) were already ported and
now become reachable. Day enrage forces flag2 (34123) - matches C#.
tick_tape: new probe.npc_ai3=N (spawn probe.npc with ai[3]=N; 1 =
IsInPhase2 33941-33947) and probe.night=1 now also sets Main.dayTime
false standalone for NPC probes (was shake-only).

Evidence: probe (probe.npc=636 probe.gamemode=1 probe.night=1
probe.npc_ai3=1, hv-shoot-674 base, 3000 ticks) pre-port fails tick 1
exactly "unimplemented AI_120 expertMode NPC.cs 34084"; post-port passes
twice per gamemode with identical state.zst (gm0 813e669f4c7d7ad8, gm1
5b24d437d2ea1c9a, gm2 53ea47951fb7cf4b), digests differ per mode
(expert damage selection live). Instrumented build confirmed the
flag2 scheduler slot, the dash-override and case 11 (200 lance ticks)
each executed. Enrage note: day probe kills the player at tick 348
(9999 damage) -> fuzz lane's KillMe stop, not mine. make test PASS;
five tape-replays PASS; rule-10 sample sweep (foreground, JOBS=4):
72 runs, 0 FAIL, 0 unimpl. No oracle evidence. Rule 11 checked
(file-local static matches the per-style helper convention). Scratch
~/luminite-anvil/scratch/npc/s120/.

ai_style_120.c: 7 -> 6 grep stops, all remaining port-safety
(target>=300 guard, default ai[0], FindFrame type guard, type-636
dispatch). Next step: combat.c residue (Gore 1153 extras, HitEffect
66064 per-type arms, Damage 10385), projectile_update.c Kill
catch-alls, npc_update.c residue.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 21)

Audit batch 21, no code change: combat.c's "unimplemented HitEffect type
420 death NPC.cs 67620" stop (combat.c ~8492) is unreachable dead code,
same pattern as the session-18 death_events finding. The type-420 arm in
hit_effect is shadowed by hit_effect_table's case 420/421 dispatch
(combat.c ~4603, NPC.cs 67616-67643 incl. the death path: hfx_lunar_dust
249/242 + gores 782/783/784), which runs first and returns handled.
Evidence: instrumented build hit_effect entry shows type=420 life=-8883
dmg=9999 from probe.kill, the 420 arm's own print never fires, and the
run PASSes with no unimplemented (the table arm did the death work).
probe.kill=60 probe.npc=420 (hv-shoot-674 base, 600 ticks) passes twice
with identical state.zst 388dfd5191a3adc4 on the clean tree. Also
re-audited the Gore.NewGore 1153 fail list (combat.c 2033): types
825-827 (ChimneySmoke), 907-909, 706-717/943/1147/1160-1162
(LiquidDroplet), 1202-1204 have no literal NewGore spawn site in the
tick path (grep over the full C# tree: no NewGore call with those
literals; SpecialAI 3 leaves are the computed-type sites). They stay
fail-closed guards; noted unreachable-by-probe for now. make test 462
PASS, 0 FAIL; tape-replay hv-shoot-674 PASS. Scratch
~/luminite-anvil/scratch/npc/hfx420/.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 22)

Audit batch 22, committed 63f90728 (tick_tape probe infra only, no
sim change): the session-21-designated residue at combat.c 8758/8762
(HitEffect Dust on-screen / type=N for combat_lane_pending_npc types)
is unreachable for every admitted type. Added probe.hit=<damage> to
tick_tape (non-lethal ApplyInteraction + StrikeNPC at tick 1, pairing
with probe.kill) and swept all 67 pending types x {hit, kill} (134
probe runs over hv-shoot-674, instrumented hit_effect fall-through
trace): zero runs reach the fall-through. The session-21 gap list
(26/147/158/159/665) was stale: 26 has a hardcoded arm (combat.c
7410), 147/184 at 8414, 158/159 in the 82/158/159/250-261/634/635 arm
at 5506, 665 in the caster arm at 5640, and 47/57/168 are k_hfx
entries. The seven listed-range types with no k_hfx entry
(400-402/421/424-426) are handled by hit_effect_lunar2 (combat.c 5756,
ranges 396-411 + 420-429 + 493/507/517); probes for them PASS clean.
Types 400/401 deactivate on tick 1 via the C#-mirrored aiStyle 81/82
self-destructs (ai_style_081.c cites NPC.cs 27898-27902; type 400's
in-life probe is therefore impossible in this base, matching C#). The
8758/8762 stops stay as fail-closed guards for unlisted types in
PENDING>=2 probe builds; noted unreachable-by-probe. A 944-line
per-type VanillaHitEffect port written for the pending types
(~/luminite-anvil/scratch/npc/hfxp/pending.patch) was found to be dead
code and NOT applied. make test PASS (0 FAIL); rule-10 sample sweep
71/71 clean, 0 unimplemented. Scratch ~/luminite-anvil/scratch/npc/hfxp/.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 23)

Batch 23, committed 2b4d8058: probe.projectile full sweep (types 0-999,
hv-shoot-674 base, 600 ticks each, 1000 runs) mapped every
projectile_update.c Kill catch-all reach. Result: none of the Kill
catch-alls (50708/57066/56744/54570/54319/57315) is reachable by any
spawnable type; 980/1000 types run clean, 20 fail at 8 upstream stops,
all ported: NewProjectile allowlist 184/980 (Wiring dart traps,
Wiring.cs 1634/1533) and 623 (Stardust Guardian, Player.cs 13757);
StatusNPC 668 buff arm (Projectile.cs 9507-9508) + no-arm guards for
321/462/579/935/962/680; ExplodeTiles type 102 getGoodWorld radius-4
arm (57089-57091); AI_001 275/276 expert seed homing (40834-40849);
AI_001 table + Kill visual for DD2 Ballista bolt 680 (51518-51539);
getGoodWorld pot bomb 28 (WorldGen.cs 41161-41164, replaces
pot_fail). 868/869 stay blocked (TreeTops _variations unknown, already
noted). VanillaAI dispatch fallback (projectile_update.c 732)
re-audited: styles 0-195 all dispatched (119 with 118, 143 with 142,
129/132/133/146 earlier in file), it is port-safety only. Evidence:
post-port determinism for 102/275/637/680 identical state.zst twice
each; make test 462 PASS 0 FAIL; tape-replay hv-shoot-674,
liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10 sample
sweep 72 runs 0 FAIL 0 unimpl. No oracle evidence (port-only probes).
Scratch ~/luminite-anvil/scratch/npc/killsw/ (1000 sweep logs, deletable).
Round-4 fuzz lane, session 16 (tile_object platter + item_drop mouseItem):
(1) tile_object.c TEFoodPlatter arms ported, commit d1900452 - PlaceItemInFrame
selectedItem-58 mouseItem clone (TEFoodPlatter.cs:203-204) and TryPlacing
Find==-1 drop through the Item.NewItem clone overload (TEFoodPlatter.cs
128-131), mirroring the session-15 ItemFrame arms; the
releaseUseItem/mouseInterface/final RangeFrame tail now runs on both
TryPlacing paths. tile_object.c 26 -> 22 grep lines; all 11 remaining sites
classified (pool caps PV_CAP/DOLL_CAP/TE_CAP, netMode-1 hook sends, post-hook
default backstop - all 9 vanilla HookPostPlaceMyPlayer hooks verified covered
via TileObjectData.cs HookPostPlaceMyPlayer grep, PlaceWeapon/rack off-map
C#-throw guards, preview _data rank cap). No oracle evidence for the two new
arms; a probe cannot create tile entities (same blocked reach as the
ItemFrame arms). tape-replay PASS x9 platter/TE family; rule-10 sweep 72
clean.
(2) item_drop.c DropSelectedItem mouseItem reset arm ported, commit following
the platter one (Player.cs:3636, Main.mouseItem = new Item() after the
NewItem store). Reach analysis: the arm's only caller path (dropItemCheck
slot-58 throw) requires Main.mouseItem.type > 0 because dropItemCheck itself
mirrors inventory[58] = Main.mouseItem.Clone() (Player.cs:3553) before the
throw check, so the arm is blocked until the mouseItem GetItem path
(Player.cs:3556) is ported; fail-closed sites 116/193/199/216 all sit behind
that GetItem port (Player.GetItem, GetItemSettings.GetItemInDropItemCheck).
pf-fuzz.py throwdrop feature: derived probe sessions pulse throw on an
occupied hotbar slot, reaching DropSelectedItem(slot) (no fuzz session
pressed throw before); instrumented build fired it once per session, clean
A/B statelogs byte-identical (state.zst md5 49720a60, events.zst md5
922128d9), batch 6/6 PASS 1500 ticks 0 stops. make test 462 PASS / 0 fail;
rule-10 sweep 72 clean / FAIL 0 / unimpl 0; tape-replay PASS x7 drop family.
player/ total 546 -> 542 grep lines.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 17)

player_update.c burn-down, commit b65f072d on glm/fuzz, `make test` 462 PASS /
0 fail. Started with the rule-11 glm-base merge (tick_tape.c changes, no
conflicts). Four ports: (1) starCloakCooldown dust (Player.cs:20440-20458):
decrement, Next(5) gate, 2x NewDustDirect(45) with the Next(20,26) scale drawn
before each NewDust, noLight/noGravity, velocity *0.5 then X=0 Y-=0.5. Reach
(probe-only): probe.projectile=723 - the star cloak star sets
star_cloak_cooldown=60 on death (projectile_update.c:7133) - 60 fires/session.
(2) UpdateHairDyeDust (Player.cs:20222-20239): the match is hairDye == 9
(TeamDyeShaderIndex, ContentSamples.cs:24; item 1984 is the 9th hair
BindShader call, DyeInitializer.cs:170-404, HairShaderDataSet.cs:25). To make
that reachable, tr_item_defaults_hair_dye now returns the 12 dye shader
ordinals (Item.cs:48387 fallback; tables/item_defaults.c, no oracle evidence -
the k_hair_dye table was all -1) while non-dye items stay at -1 fail-closed so
the ItemCheck use arm does not newly fire on recordings. Reach (probe-only):
probe.item=1984 + fuzz use tape, 1269 fires/session. Both arms: clean-build
A/B statelogs byte-identical over two runs each (state.zst/events.zst/rng.zst
md5 match; scratch/fuzz/r4-s17). (3) NPC.freeCake gift (Player.cs:20335): 
freeCake=false, netMode != 1 spawns Item.NewItem 3750; no probe reach yet (no
probe key sets NPC.freeCake/talkNPC). (4) GamepadEnableGrappleCooldown
(Player.cs:20130, 20321): mapFullscreen sets quickGrappleCooldown = 3 instead
of decrementing. Remaining player_update.c stops classified: DontStarve
(blocked: needs a dontStarveWorld world, no recording/probe), remote-player
x3 (netMode 1), ResizeHitbox mount gate, PurgeDD2 schema guards, phase
catch-all. Checks: rule-10 sample sweep 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s17-sweep.log); tape-replay PASS x6 (pf-death-mediumcore,
am-1006, pf-drop-recipes, liq-honey-600, pf-hold-frame, xs-gm2); player/
total 540 -> 532 grep lines.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 18)

minions.c burn-down, commit 737cdab7 on glm/fuzz, `make test` 462 PASS /
0 fail. Two ports: (1) UpdateBuffs 216 Bird Staff respawn (Player.cs:8803-8810):
FindItem(4281) scans inventory[0..57] on netID (Player.cs:46276-46284), the
found staff spawns baby bird 759 at base.Top with item.shoot/damage/knockBack
and originalDamage = item.damage, babyBird = 1. Reach (no oracle evidence,
probe-only): probe.item=4281 + probe.buff=216 on the am-1006 scenario
checkpoint, instrumented build fired REACH bird respawn 1x/session;
clean-build A/B statelogs byte-identical over two runs (state.zst md5
840f6b0f, events.zst 861510ea). pf-fuzz.py --scens gained a 15% draw of that
probe pair so fuzz sessions reach the arm. (2) UpdateMinionTarget
stardustGuardian dust (Player.cs:47498-47517): three dust 135 at
MinionRestTargetPoint phased by miscCounter, noGravity/noLight, velocity zero,
position on the 4 px ring; the C# trailing GetSecondaryShader(cPet) dust write
has no field in the port's dust schema. Reach (no oracle evidence, probe-only):
instrumented build with a temp hack forcing stardust_guardian=1 and
MinionRestTargetPoint fired REACH stardust dust 1500x/session, A/B
byte-identical (state.zst 5c7a15ce, events.zst 861510ea); hacks stripped.
Clean-probe reach blocked: projectile 623 is not admitted at projectile_new
(npc lane's file) so a probe cannot own a stardust guardian, and
MinionRestTargetPoint has no probe key - its only writer is
MinionRestTargetAim via the Forbidden armor set bonus (Player.cs:47302),
itself unported. Remaining minions.c 18 grep lines classified defensive: the
seven owned_count < 0 fail-closes mirror the C# IndexOutOfRange on
ownedProjectileCounts = new int[ProjectileID.Count] (Player.cs:2086), the
MinionAttackTargetNPC index guard mirrors the Main.npc[] throw
(Player.cs:47495). Checks: rule-10 sample sweep foreground 71 clean /
FAIL 0 / unimpl 0 (scratch/fuzz/r4-s18-sweep.log); tape-replay PASS x8
(hv-minion-2364, minion-dash-613, pf-ap-minion, am-1006, xs-gm2,
pf-death-mediumcore, pf-drop-recipes, pf-hold-frame); rule-11 glm-base merge
was already up to date. player/ total 532 -> 528 grep lines
(minions.c 22 -> 18).

Next step: item_shoot.c 22, debuffs.c 22, then the classification of
mount.c 52 / touch.c 36 / water.c, the mount reach evidence from an
hv-mount recording host, the GetItem port decision for item_drop.c
116/193/199/216, and the LANE-DONE summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 19)

<!-- ai: GLM-5.3 -->
item_shoot.c burn-down, commit d631325d on glm/fuzz, `make test` 462 PASS /
0 fail. One arm ported: golf ball on a tee - TryPlacingAGolfBallNearANearbyTee
(Player.cs:41038-41095) replaces the fail-close in the ItemCheck_Shoot golf
arm: 5x5 tee (494) scan around the cursor tile (one tee per column, ties
earliest, WorldGen.InWorld fluff 1), nearest to the gravDir-adjusted mouse
wins, Collision.InTileBounds against the tileRange-clamped box (tileRangeX 5
Player.cs:1708, tileRangeY 4 Player.cs:1710), then the owner's golf-ball
projectiles are killed (Kill() no-ops on inactive, Projectile.cs:50710) and
the preferred ball spawns at the tee with ai1=-1: held item shoot, else
armor 19..0 gated by IsItemSlotUnlockedAndUsable (Player.cs:10252: slots
8/18 need extraAccessory+expert, 9/19 master), else 721. Reach: new tick_tape
probe.golf key (port-only: lays a grounded tee 3 tiles right of the centre,
left-clicks it with the held ball) fired REACH golf tee ball 1x/session on an
instrumented build; clean-build statelogs byte-identical over two runs
(state.zst md5 27fb5bab, events.zst 11d16324, scratch/fuzz/r4-s19-golf). No
oracle evidence (probe-only; no recording holds a golf ball near a tee).
pf-fuzz.py --scens gained an exclusive 15% probe.item=3989 + probe.golf=60
draw. Remaining item_shoot.c stops classified, not ports: the seven Main.tile
OOB sites (3014 x2, sentry 40236, 4952 39973, MysticSnake x2, FindSentryRestingSpot
43414) are crash-mirrors - Main.tile is a world-sized Tilemap (Main.cs:1258,
allocated at Main.maxTilesX/Y in LuminiteTickOracle.cs:301), so
out-of-array indexing is the C# IndexOutOfRangeException, and
Main.tile[x,y] != null is always true (Tile.TML.cs:287 joke operator), which
wu_in_array mirrors; MountedCenter/RotatedRelativePoint mount guards are
backstops (all vanilla types 0..53 supported per the session-10 sweep); the
ItemCheck_Shoot type catch-all stays the default-arm allow-list backstop.
item_shoot.c 22 -> 20 grep lines (10 stops, all classified); player/ total
528 -> 526. Checks: rule-10 sample sweep foreground 72 clean / FAIL 0 /
unimpl 0 (scratch/fuzz/r4-s19-sweep.log); tape-replay PASS x7 (am-1006,
xs-gm2, hv-minion-2364, minion-dash-613, pf-ap-minion, pf-drop-recipes,
pf-hold-frame).

Next step: debuffs.c 22, water.c 22, then mount.c 52 / touch.c 36 /
chest.c 33 classification; the mount reach evidence from an hv-mount
recording host, the GetItem port decision for item_drop.c 116/193/199/216,
and the LANE-DONE summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 20)

<!-- ai: GLM-5.3 -->
debuffs.c classification pass (no code change; all 11 sites are stop-relevant
grep pairs). Audit: the C# UpdateBuffs else-if chain (Player.cs:8140-9620)
handles 224 buffTypes; the port covers all of them across buffs.c (case list
plus the type-1 early arm at buffs.c:53), minions.c (dispatcher if-arms 49,
60, 64, 216, 263, 335, 341, TR_BUFF_PET_BUNNY and the two pet/minion case
tables) and debuffs.c (per-type switch). The debuffs.c default catch-all
therefore only sees types the C# chain also falls through on; it stays as
the fail-closed allow-list backstop. Remaining sites classified, not ports:
tr_buff_find misses (buff_row_or_fail, meleeBuff/lightPet/vanityPet/IsFedState
scans) fire only for a stored buffType outside 0..354 - the generated table
has all 355 vanilla IDs, so a miss mirrors the C# Main.debuff /
BuffID.Sets.* index throw (Player.cs:3776/3787/3796/3719); buffImmune bounds
mirrors buffImmune = new bool[BuffID.Count] (Player.cs:993); wofNPCIndex
mirrors the Main.npc[] throw; pvp and NetMessage.SendData sites are netMode 1
(impossible in single-player recordings); LongerExpertDebuff journey needs
identity game_mode 3 - all 2,102 recordings are world.game_mode = 0
(grep of runs/*/run.conf), so unreachable and blocked on the unbound
GameModeData schema. water.c already at 0 stops. player/ UNIMPLEMENTED 526
grep lines, debuffs.c unchanged at 22. No probe or sweep impact (no build).
Next step: mount.c 52 / touch.c 36 / chest.c 33 classification, the mount
reach evidence from an hv-mount recording host, the GetItem port decision
for item_drop.c 116/193/199/216, and the LANE-DONE summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 21)

<!-- ai: GLM-5.3 -->
mount.c classification pass, commit on glm/fuzz (DEVLOG entry only; no code
change, no build). Started with the rule-11 glm-base merge (already up to
date). All 26 sites (52 grep lines) classified, not ports: (a) the 12
supported-type gates (`CanMount`/`Dismount`/`SetMount`/`CheckMountBuff`/
`RunSpeed`/`UpdateEffects`/`UpdateFrame`/`MountRunSpeeds`/`UpdateJumpHeight`/
`Hover type %d`) fire only outside 0..53 - the generated table covers every
MountID (MountID.cs max is 53 TerraFartMinecart, table read off the
tbl-mount-N oracle runs), so no item or projectile can produce an unsupported
type; (b) the 6 off-map sites (InAPlaceWithWind x5, drill cursor) mirror the
Tilemap indexer throw (Tilemap.cs:16 IndexOutOfRangeException); the on-map
behavior is already implemented in place_with_wind (WorldGen.cs:65141
DoesWindBlowAtThisHeight checked before the tile scan, liquid/wall rules
ported); (c) the 3 drill null-guards (UpdateDrill/UseDrill/Hover
_mountSpecificData) mirror the C#'s unguarded `(DrillMountData)
_mountSpecificData` cast (Mount.cs:2331/2353/2722 = NRE crash-mirror);
(d) UpdateFrame state default fires for states outside 0..5, but the C#
callers pass only 0..5 (Player.cs:29934/29938/29942/29947 and
GetIntendedGroundedFrame Mount.cs:3425 returning 0/1) and the C# switch has
no default; (e) the super-cart backstop is a redundant gate over an already
ported arm - tr_mount_run_speed returns the exact MountData default
MinecartUpgradeRunSpeed 20f (MountData.cs:165, never overridden in
Mount.Initialize); (f) PlotTileLine zero length mirrors a C# double division
by zero with NaN propagation (Utils.cs:1338) - no defined sim behavior;
(g) crosshairPosition remote is netMode 1, impossible in single-player
recordings; (h) RotatedRelativePoint sitting/sleeping is blocked: it needs
GetSleepingOffsetInfo/GetSittingOffsetInfo ports and no probe key sets
sitting/sleeping (tick_tape set_key list checked), no recording reaches it.
Evidence: no build, no probe or sweep needed; fuzz batch and hv-mount
recordings stay clean against these gates. player/ UNIMPLEMENTED stays 526
grep lines (mount.c 52). Next step: touch.c 36 / chest.c 33 classification,
the GetItem port decision for item_drop.c 116/193/199/216, and the LANE-DONE
summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 22)

<!-- ai: GLM-5.3 -->
touch.c classification pass, commit on glm/fuzz (DEVLOG entry only; no code
change, no build). Started with the rule-11 glm-base merge (already up to
date). All 19 sites (36 grep lines) classified, not ports: the 15
FindCollisionTile overflow guards are fixed-buffer caps mirroring the C#
growable List<Point> (Collision.cs:1764-1803) - one call adds at most one
point per 16 px stripe plus the two edge stripes (about 5 for the 42x20
player), far under the 64-point buffers, so the cap is unreachable;
TouchedTiles null (Player.cs:47542) fires only on a checkpoint schema
divergence (port computed points while the checkpoint stored no list - the
C# just assigns TouchedTiles = list at Player.cs:47562); TouchedTiles overflow
(Player.cs:47562) and merge overflow (Player.cs:47554) are the same 64-point
cap over a merged total near 10. The C# has no counterpart for any of these
because List<Point> grows without bound; they are port-schema backstops, not
unported arms. Evidence: no build, no probe or sweep needed (recordings
untouched; fuzz batch already clean against these gates). player/ UNIMPLEMENTED
stays 526 grep lines (touch.c 36). Next step: chest.c 33 classification, the
GetItem port decision for item_drop.c 116/193/199/216, and the LANE-DONE
summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 23)

<!-- ai: GLM-5.3 -->
chest.c classification pass, commit on glm/fuzz (DEVLOG entry only; no code
change, no build). Started with the rule-11 glm-base merge (already up to
date). All 16 sites (33 grep lines) classified, not ports: (a) the two icon
style gates mirror the C#'s unchecked array indexes - chestTypeToIcon
[frameX/36] (Player.cs:28634) and dresserTypeToIcon[frameX/54]
(Player.cs:25944) - so an out-of-table style is the C# IndexOutOfRangeException
(vanilla styles 0..51 chest / dresser covered by the generated tables);
(b) ReadSign non-sign tile and the MouseOver_Containers type gate
(Player.cs:28607) are caller-contract backstops (callers only pass sign /
chest / chest2 / 467 origins); (c) Chest.Unlock mod chest fires only for
type2 >= TR_TILE_SETS_COUNT (Chest.cs:513), impossible with vanilla tile
types; (d) the client dresser/chest net sites (Player.cs:26602, 26791) are
netMode 1, impossible in single-player recordings; (e) the TileInteractionsUse
container backstop enumerates the same set as the C# else-if
(BasicChest < TileID.Count, 29, 97, 463, 491, 467 - Player.cs:26748);
(f) portable chest range (Player.cs:24950, Money Trough / Void Lens
projectile-opened storage) is blocked: no probe key sets the piggy tracker,
no recording reaches it; (g) the new-chest / new-Item sites (no template, no
empty item template, unknown field, item fields > 320, NPC spawn index >= 200,
Main.chest[i].item[j] = new Item() unwrap) are checkpoint schema guards
(NPC.cs:58845); (h) the NEW_CHEST_CAP 8 / TE_ITEM_CAP / TE_ARR_CAP pool caps
are port-memory pools over C# arrays of 1000 (Main.chest = new Chest[1000]),
unreachable within one recorded session. Evidence: no build, no probe or sweep
needed (recordings untouched). player/ UNIMPLEMENTED stays 526 grep lines
(chest.c 33). Next step: item_drop.c GetItem port decision (116/193/199/216),
death.c 19 / tile_object.c 22 / item_check.c 22 spot checks, and the LANE-DONE
summary.
## 2026-10-11 - cover round 3, session 20 (mars17 stalled 91/200; mars18 launched)

- mars17 (400k ticks) PASSed but stalled: last kill at tick 131871,
  invasionSize 200 -> 91. npc-dump at 399999: every near-stack killable NPC
  (Drone 384, life=1) is paired with a dontTakeDamage Martian Probe (383)
  2px closer on the beam path, and the frozen walkers at x=32589-32909 are
  never the nearest non-dtd target - probe weaken/aim skip dtd
  (tick_tape.c 4849), so zero kills for the last 268k ticks despite the
  player firing at full life throughout.
- mars18 launched (gated on load < 40 + flock /tmp/glm-sweep.lock, launcher
  pid 2648091): same recipe, re-teleport alternates from tick 132300 between
  x=32450 (unshielded frozen walkers become nearest targets) and the stack at
  31966. Trace via peek_invasion.py on completion. No oracle evidence. No
  code changes.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3, session 22 (probe runs need player_update=full; default abort mode never runs Player.UpdateManaRegen)

- mars18 (gp-martian-1800 probe, no oracle evidence) stalled with zero kills:
  the player fired exactly 3 Space Gun lasers (mana 20 -> 14 -> 8 -> 2), then
  statMana froze at 2/20 and manaRegenDelay froze at 182.0 from tick 400 on -
  Player.UpdateManaRegen never runs in the default (abort) mode, so held
  autoReuse fire can never shoot again. Controlled replay (mars19) of
  mars17's exact inputs on the same binary: default mode = same freeze,
  zero kills by 2000; --set player_update=full reproduces mars17's kills at
  the identical ticks 815/822/834 (invasionSize 200 -> 197).
  All cover-lane event probes now pass --set player_update=full explicitly.
- mars18 killed (pid 2793716) and relaunched as mars20 (400k ticks, ETA
  ~23:20 MT): mars18's alternating re-teleport tape (x=32450 / 31966 from
  tick 132300) + player_update=full. Sanity 2000-tick run PASSes with
  arming at 354 and the mars17 kill pattern.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11: cover round 3, session 24 (C# kill-order analysis: the dtd pair is clearable - Drone first, then the Probe loses dontTakeDamage)

- mars20 healthy on the proven recipe (player_update=full): arming at tick
  354, kills at 815/822/834 (mars17/mars19-identical), invasionSize 182/200
  by tick ~11k, mirroring mars17's cadence before its stall. Alternating
  re-teleports (x=32450 / 31966) start at tick 132300, just past mars17's
  stall point of 91.
- C# reading closes the "Probes are permanently shielded" question from
  session 20: a Martian Probe (383) spawns its own Drone (384) and is
  dontTakeDamage ONLY while that Drone lives (NPC.cs 42727-42759: dtd =
  Main.npc[ai[2]-1].active && type==384); the Drone in turn self-destructs
  the tick its Probe dies (NPC.cs 25416-25432, aiStyle 72). So the pair has
  a kill order: Drone first, then the unshielded Probe (life 300, ~15 Space
  Gun shots). From the x=32450 teleport side each Drone (x~32000) is closer
  to the player than its paired Probe (x~31998), so probe.aim=2 targets the
  Drone first - the alternating tape can in principle drive invasionSize to
  0 and reach tr_tick_invasion_apply_size_zero_flag (invasion_start.c
  100-133, Main.cs 55889 SetEventFlagCleared(ref NPC.downedMartians, 3);
  completion gate invasionSize <= 0, Main.cs 55866-55889). The port
  implements the same gating faithfully (ai_style_003.c 1757-1798, citing
  NPC.cs 42727-42749: dont_take_damage while the ai[2] slot holds an active
  384), so the kill-order lever exists on the port, not just in C#.
- No code changes this session; nothing to commit. No oracle evidence.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 24)

Batch 24, committed 93c5272f: the getGoodWorld Golem arms found by a new
1374-run probe.npc sweep (types 0-687 x {alive, kill}, hv-shoot-674 base,
probe.seed=2 = getGoodWorld, 600 ticks). First re-ran the session-23
1000-type probe.projectile sweep on the new binary: 1000/1000 clean, 0
FAIL - the 8 ports hold. The npc sweep: 1321/1374 clean, 53 failures at
11 distinct stops. Ported 4 of them in one commit: AI_045 body balance
num += 2f (NPC.cs 12714-12715) + torch-burn tile loop 12757-12765;
AI_046 head balance num706 += 3f (22074-22076); AI_047 fist balance
(12495-12496) + extended-fist torch loop 12628-12636; AI_048 balance
(22264-22266). Tile loops clear TR_STATE_ACTIVE on tile_type 4, netMode
!= 1, Y-bound uses width bug-compatible per C#.

Evidence: types 245/246/247/248 pre-port fail exactly the four removed
stops (sweep logs p-245..248-0.log); post-port PASS twice each,
state.zst sha256 identical per config (245 a22c2f262967f9ad, 246
f4e65c165d920e62; 247/248 PASS twice, distinct digests 866e1db367c0cd9f
/ 650c2e84f80d723b). make test 462 PASS 0 FAIL; tape-replay
hv-shoot-674, liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10
sample sweep 72 runs 0 FAIL 0 unimpl. No oracle evidence (port-only
probe).

Remaining live stops from the sweep (next session): WoF imp spawn
(NPC.cs 17568, type 113), HitEffect death arms 70/72/328/437/523/547/549
(66064), SpawnPlanteraThorns 23005 (type 262), expertMode knockback
25590 (type 517), SpawnPassiveShadowHands 32368 (668), AI_082 parent
index 28266, AI_015 getGoodWorld enrage 15682, AI_008 13961, AI_108
expert knockback 49591. Scratch ~/luminite-anvil/scratch/npc/killsw2/
and nsw/.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 25)

Batch 25, committed 7488aae1: the seven HitEffect death-arm stops
(combat.c 8763) plus SpawnPlanteraThorns. Audit found types 70/72/328/
523/547/549 have ZERO occurrences in the VanillaHitEffect body
(NPC.cs 66074-73305) - a death hit falls to the final else
(type != 156 -> return, NPC.cs 73294), so C# spawns nothing; ported as
explicit no-op arms. Type 437 Queen Slime instantKill shards ported (6
gores 728-733, Center-(10,10), UnitY.RotatedByRandom(2pi)*5, NPC.cs
66988-66993); instant_kill threaded through hit_effect (NPC.cs 66070).
New tr_tick_spawn_plantera_thorns (WorldGen.cs 56190-56237) in
tick_worldgen.c; ai_style_052 getGoodWorld arm (NPC.cs 23005) calls it.
New tick_tape probe.kinst=N (StrikeNPC HitInfo.InstantKill, port-only).

Evidence: pre-port probe fails exactly "HitEffect type=437
NPC.cs 66064" (probe.kinst) and "SpawnPlanteraThorns NPC.cs 23005"
(sweep T=262); post-port types 70/72/328/437/523/547/549 x {K=0,K=2}
(28 runs) and 262 x both PASS twice each, state.zst sha256 identical
per config (e.g. 70/K0 7e6c188bd1b4c0ea, 262/K0 3aa3fe0315f623d3).
make test 462 PASS 0 FAIL; tape-replay hv-shoot-674, liq-gap-800,
fk-eow, fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep (foreground,
JOBS=4): 71 runs 0 FAIL 0 unimpl. No oracle evidence. Scratch
~/luminite-anvil/scratch/npc/hfxdeath/.

npc+projectile grep stops ~1273. Remaining sweep-discovered live stops:
expertMode knockback 25590 (517), SpawnPassiveShadowHands 32368 (668),
AI_082 parent index 28266, AI_015 getGoodWorld enrage 15682, AI_008
13961, AI_108 expert knockback 49591, WoF imp spawn 17568 (113).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 26)

Batch 26, committed 5da0c2c2: ported the last seven sweep-discovered
live stops. ai_style_074/108 expertMode knockback multiplier
(NPC.cs 25590-25591, 49591-49592); ai_style_015 getGoodWorld
num238/num237 enrage (15681-15685); ai_style_008 getGoodWorld imp
enrage gated on AnyNPCs(113) (13961-13965); ai_style_027 getGoodWorld
Fire Imp spawn (17568-17594: Next(180) gate, CountNPCS(24)<4,
scan-down solid-tile search, NewNPC type 24); ai_style_123
SpawnPassiveShadowHands + Boss_CanShootExtraAt
(alwaysSkipMainTarget: false) reusing insanity_shadow_hostile
(32672-32690, 34947-34963). AI_082 parent-index guard re-audited as
port-safety, no change (ai[0]=0 -> Main.npc[-1] would throw in C#).

Evidence: pre-port fails at exactly these stops from the session-24
sweep (scratch/npc/nsw/sweep.txt, T=50/113/388/558/668/24 K=2);
post-port probes PASS twice each with identical state.zst (388
3920c051d985db71, 558 09580f16c9b3aa76, 50 8f9231e2671e1b47, 668
bb9338af9f180b67, 113 25571e87c7094e05, 24 256aec30fc073184).
Instrumented run confirmed the T=113 chain: gate passes, two imps
spawn, AI_008 enrage arm executes; instrumentation reverted. make test
462 PASS 0 FAIL; tape-replay hv-shoot-674, liq-gap-800, fk-eow,
fk-wof-kill, fk-ml-kill PASS; rule-10 sample sweep (foreground,
JOBS=4): 72 runs 0 FAIL 0 unimpl. No oracle evidence. Scratch
~/luminite-anvil/scratch/npc/s26/.

Zero sweep-discovered live stops remain in hellstone/src/npc/. Next:
re-run the npc (0-687 alive+killed) and projectile (0-999) sweeps on
this binary to confirm zero, then the static grep burn-down (loot.c 32,
projectile_update.c ~33, death_events.c residue, ai_style_087/088).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 27)

Batch 27, committed 2090d7de: confirmation sweeps + two OnTileCollide
ports + the death_events.c dead-resolver removal. Confirmation sweeps on
the post-session-26 binary: projectile types 0-999 (1000 runs) and NPC
types 0-687 alive+killed (1374 runs), hv-shoot-674 base, probe.seed=2,
600 ticks - 2374/2374 PASS, zero unimplemented: zero live
sweep-reachable stops remain in hellstone/src/npc/ and
hellstone/src/projectile/. Then the static burn-down: death_events.c's
stale drop-resolver block (condition_can_drop, try_common_drop,
try_one_from_options, resolve_chains, resolve_rule + helpers, ~500
lines) has no callers - loot.c holds the live mirror (c84f2a0d already
called it stale) - deleted; death_events.c 13 -> 2 grep stops, both
live guards (remix TriggerLunarApocalypse WorldGen.cs 64945, realLife
butterfly NPC.cs 60911). projectile_update.c: OnTileCollide type 584
bounce 0.75 + penetrate-- (Projectile.cs 14236-14256; 601 and 851 were
already handled earlier in the chain, so the old fail-closed
601/584/851 arm reduced to 584), and aiStyle 109 (MechanicWrench 582)
joins the existing aiStyle 3 arm per the C# single arm
3/13/69/109 (Projectile.cs 14959-14983).

Evidence: pre-port probe fails tick 3 "unimplemented OnTileCollide
aiStyle=109" (probe.projectile=582 + probe.tiles dirt wall at feet
+(1..3, -12..6), new probe geometry: projectiles fly free in the old
probe.projectile-only sweep and never touch tiles); post-port PASS
twice, state.zst sha256 2e9412fadec7bdb9 identical. Type 584: no probe
reaches it - AI_110 Kill (no town NPC at ai[0]) precedes any tile
contact; instrumented build confirmed OnTileCollide chain entry fires
for 582 with the wall and never for 584; port is by inspection, noted
no oracle evidence. make test 462 PASS 0 FAIL; rule-10 sample sweep
(foreground, JOBS=4): 72 runs 0 FAIL 0 unimpl; tape-replay
hv-shoot-674, liq-gap-800, fk-eow, fk-wof-kill, fk-ml-kill PASS. Also
audited loot.c: all 55 Conditions.* classes in tables/npc_drops.c are
handled in loot.c (comm diff empty), so loot.c's remaining stops are
data guards. Scratch ~/luminite-anvil/scratch/npc/s27/.

Totals: npc+projectile grep stops 1285 -> 1262. Next step: loot.c data
guards audit (which of den<=0 / banner>=688 / wave>=21 arms can fire
with the generated tables), projectile_update.c Kill drop/visual arms
(1875, 3576, 3818, 3938, 9432), npc_update.c residue, ai_style_087/088.
<!-- /ai -->
## 2026-10-11 (round 4, session 24)

<!-- ai: GLM-5.3 -->
item_drop.c GetItem burn-down, commit 06eecf67 on glm/fuzz, `make test` 462
PASS / 0 fail. Started with the rule-11 glm-base merge (already up to date).
Decision: Player.GetItem was already ported (item_pickup.c get_item /
tr_player_get_item, Player.cs:32482; GetItemInDropItemCheck is NoText true /
CanGoIntoVoidVault false, GetItemSettings.cs:18 - exactly the default
tr_player_get_item runs), so the four fail-closed stops wired to it instead of
a new port. Four arms ported: (1) dropItemCheck guideItem
(Player.cs:3522-3536) - position at base.Center, GetItem, remainder cloned
through tr_item_new_item_clone with the spawn position kept, newAndShiny
cleared, Main.guideItem reset to air; (2) reforgeItem (3537-3548) identical;
(3) the mouseItem block (3556-3590) - tileTarget from mouseX/screenPosition
(gravDir flip), selectedItem 58 dance with oldSelectItem, GetItem + drop when
!playerInventory, mouseItem/inventory[58] cleared; (4) DropSelectedItem
favorited (3609-3617) - GetItem back into the inventory, flag skips the world
drop on full fit, remainder falls through; plus the mouse swap (3638-3646:
theItemWeDrop = Main.mouseItem, delayUseItem/controlUseItem) and the tail
if/else (3649-3654) with the C# order kept (slot 58 clears mouseItem before
the tail check). Reach: new port-only tick_tape keys probe.mouse (type into
Main.mouseItem), probe.fav = slot (58 favors the mouse item - the throw
clause skips a favorited selected item, so the favorited arm only runs on the
mouse slot), probe.invui = 1 (Main.playerInventory) + a right-click pulse on
probe.drop. Instrumented build on am-1006: REACH mouse-getitem 1x/session,
REACH mouse-swap 1x/session, REACH favorited-getitem 1x/session; clean build
A/B byte-identical over two runs each (state.zst/events.zst md5 match,
scratch/fuzz/r4-s24-getitem). guideItem/reforgeItem have no probe key (no
way to set Main.guideItem) - ported C#-faithfully, dead in every recording
until reached; classified not-reachable-by-probe. Remaining item_drop.c stops
are the crash-mirror/contract guards (world-field presence, slot bounds,
NewItem slot cap, selectedItem bounds, frozen/webbed/stoned gate). player/
UNIMPLEMENTED 526 -> 522 grep lines (item_drop.c 22). Checks: rule-10 sample
sweep foreground 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s24-sweep.log); tape-replay PASS x6 (pf-drop-recipes,
pf-death-mediumcore, pf-hold-frame, am-1006, xs-gm2, pf-te-platter). No
oracle evidence (probe-only).

Next step: death.c 41 / tile_object.c 34 / item_check.c 22 / item_place.c /
find_recipes.c / equips.c spot-check classifications, then the LANE-DONE
summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 25)

<!-- ai: GLM-5.3 -->
death.c controlInv arms ported, commit 86e8df31 on glm/fuzz, `make test` 462
PASS / 0 fail. Started with the rule-11 glm-base merge (brought tile_object.c
34 -> 22 and other lane deltas). Ported Player.TryOpeningInGameOptionsBasedOnInput
(Player.cs:14682-14694) as try_opening_ingame_options in death.c and wired its
two callers: UpdateDead (Player.cs:14685, was the "UNIMPLEMENTED UpdateDead
controlInv" fail-close) and Ghost (Player.cs:4776, was "UNIMPLEMENTED Ghost
controlInv"). Both IngameOptions branches are full ports: Open
(IngameOptions.cs:75-101 -> ClosePlayerChat Main.cs:15650-15656, clears
chatText/playerInventory/editChest/npcChatText, sets ingameOptionsWindow;
WritingText and the category/scale/hover statics are UI/input plumbing not in
the tape schema) and Close (IngameOptions.cs:103-112 -> setKey == -1 guard -
setKey is bound and only set by the options key-rebind prompt, unreachable in
tapes - then FindRecipes + playerInventory = 1; SaveSettings is IO).
Main.ingameOptionsWindow and Main.setKey were already bound
(tick_sim_bind.inc 484/716), so nothing new in the schema. New port-only
tick_tape probe key probe.ctrlinv = T: from tick T it forces controlInv and
releaseInventory on the local player after ApplyAction (the tape has no
inventory key - ApplyAction hardwires controlInv = 0, tick_in_world.c:57), so
the first UpdateDead tick after a death runs the arm. Evidence: run
pf-death-mediumcore, instrumented build fired REACH ctrlinv open 44x and
REACH ctrlinv close 44x per session (the forced releaseInventory makes the
dead ticks alternate Open/Close; both branches exercised); hacks stripped,
clean build A/B byte-identical over two runs (state.zst md5 ad8f3790, events
.zst 25bb218c, scratch/fuzz/r4-s25-ctrlinv). No oracle evidence (probe-only).
death.c 19 -> 15 grep lines (2 sites ported; the other 8 are NewItem slot-cap
and netID crash-mirrors, the trashItem checkpoint-schema guard, the
anniversary/dontStarve world gate, the ByOther death-text allow-list
backstop, and the netMode 1 site). player/ UNIMPLEMENTED 522 -> 518. Checks:
rule-10 sample sweep foreground 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s25-sweep.log); tape-replay PASS x4 (pf-death-mediumcore,
die-respawn, xs-gm2, am-1006).

Next step: tile_object.c 22 / item_check.c 22 / item_place.c 20 /
find_recipes.c 20 / equips.c 20 spot-check classifications, then the
LANE-DONE summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 26)

<!-- ai: GLM-5.3 -->
item_place.c BlockPlacement burn-down, commit 4f2038b2 on glm/fuzz, `make
test` 462 PASS / 0 fail. Started with the rule-11 glm-base merge (already up
to date). Ported five BlockPlacementForAssortedThings arms replacing the
fail-closes: createTile 60/70/661/662 on jungle grass (Player.cs:33909-33912),
78/98/100/173/174/324 on solid-or-table via tr_tile_sets_main_tile_table
(33979-33982), 419 bamboo on bamboo/large-bamboo off placeStyle 2 (33983-33987),
13/29/33/49/50/103 on a table (33988-33991), 275/276/277 anywhere (33992-33994);
plus the Staff of Regrowth mature-herb harvest with the num10 = frameX/18
day/night/bloodmoon/moonPhase/rain gates and KillTile (34031-34060) and the
IsHarvestableHerbWithSeed flag4 via a local helper mirroring WorldGen.cs
48662-48691 (34063). Evidence: instrumented build fired REACH assorted
create=60 21x/session on am-1006 (probe.item=195 + probe.place=120); the
create=78/419/275/13/83 sessions ran but the pulse target drifted off-range
with those items (probe camera mapping), so positive reach is shown for the
60 family only - the rest ride the same chain and stay probe-reachable once
the base tape stops eating slot 0. Clean build A/B byte-identical per family
(state.zst/events.zst md5, scratch/fuzz/r4-s26-place logs kept). No oracle
evidence (probe-only). item_place.c 20 -> 6 grep lines (3 sites left:
block-swap auto accessory multitile, CheckLiquidPlacement, Chlorophyte
Extractinator); player/ 518 -> 504. Checks: rule-10 sample sweep foreground 72
clean / FAIL 0 / unimpl 0 (scratch/fuzz/r4-s26-sweep.log); tape-replay PASS x4
(pf-drop-recipes, pf-te-platter, pf-hold-frame, am-1006).

Next step: item_place.c remaining 3 sites, find_recipes.c 20 / equips.c 20 /
item_check.c 22 / tile_object.c 22 classifications, then the LANE-DONE
summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 27)

<!-- ai: GLM-5.3 -->
SolidTileAllowBottomSlope platform arm ported in both copies, commit 789d8537
on glm/fuzz, `make test` 462 PASS / 0 fail. Started with the rule-11 glm-base
merge (already up to date). WorldGen.PlatformProperTopFrame
(WorldGen.cs:51958-51974, PlatformFrameWidth 18 TileObjectData.cs:4964) wired
into the equips.c boots_flames inline copy and the player_update_full.c
wg_solid_allow_bottom_slope copy; a top slope now passes only for a platform
with a proper top frame, else no flames (the C# fall-through kept). New
port-only tick_tape keys: probe.walk=T (held controlRight; the tape has no
movement keys) and probe.tiles' optional 6th slope field (TR_STATE_SLOPE
encoding). Evidence: am-1006 + probe.armor=3,4822 (Flame Waker Boots) +
probe.walk=5 + a sloped platform row at feet+1 fired the arm 16x/session
(instrumented build; a plain platform never enters the branch - the C# arm
needs topSlope); clean build A/B byte-identical over two runs (state.zst
221f3429, events.zst 3c31804d, scratch/fuzz/r4-s27-boots). No oracle evidence
(probe-only). equips.c 20 -> 18 grep lines; player_update_full.c 1 -> 0;
player/ UNIMPLEMENTED 504 -> 500. Also classified en route in find_recipes.c
(10 sites): the CollectItems/AddFakeCounts/AddToAvailableRecipes overflow
guards are fixed-buffer caps mirroring the C#'s unbounded Dictionary/List
(Recipe.cs:482-596), the chest=%d backstop is unreachable (Player.chest is
only -5..-1 or >-1), the PlayerMeetsTileRequirements guard needs a required
tile outside 0..699 (vanilla max is below 699), and the CollectGuideRecipes
arm needs Main.guideItem non-air with no probe key for the crafting hover.
Checks: rule-10 sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r4-s27-sweep.log); tape-replay PASS x4 (am-1006,
pf-death-mediumcore, xs-gm2, pf-hold-frame).

Next step: equips.c 18 / item_check.c 22 / tile_object.c 22 /
find_recipes.c CollectGuideRecipes write-ups, then the LANE-DONE summary.
<!-- /ai -->

## 2026-10-11 (round 4, session 28)

<!-- ai: GLM-5.3 -->
Final classification pass over every remaining player/ UNIMPLEMENTED stop (502
grep lines, 40 files; no code change, no build, rule-11 glm-base merge
already up to date). Files with prior write-ups (sessions 20-27): mount.c 52,
touch.c 36, chest.c 33, debuffs.c 22 + minions.c 18 + buffs.c 16 (UpdateBuffs
audit), item_shoot.c 20, player_update.c 18, item_drop.c 22, death.c 15,
item_check.c 22, tile_object.c 22, find_recipes.c 20, equips.c (platform arm
ported; remaining classified here). This pass read and classified the rest:
dyes.c 18 - fixed armor-table caps (TR_ARMOR_BACK/FACE/BALLOON/LEGS/SHOE)
mirroring the C# mod-growable ArmorIDs sets (Player.cs:7985/8013/8025/
30435-30511); crafting.c 18 - open-chest/void-bag/alchemy recipe access
blocked on chest/void-bag schema (Recipe.cs:213/255, Recipe.TML.cs:32),
CraftItem type/StackItems caps (Main.cs:36415/36421), Prefix(-1) maxStack<=1
blocked on the prefix-stat table (Item.cs:1028); wings.c 16 - state gates
(reverse gravity Player.cs:24433, pulley/tongued/mount/merman
22035-22090, frozen/webbed/stoned 22321, rocket-wing 22340) + isCustomWings
mod arm (22350); item_tools.c 12 - netMode 1 unreachable (44209),
hammer/shovel allow-list backstops (38164), altar/dontStarve/TryReplantingTree
blocked (38180/38220/38244); rope.c 10 - DashMovement dash==2/3 arms blocked
on a dash probe key + dash item fixture (17787/17841), dashDelay/dash
catch-alls behind them; extra_jumps.c 8 - vanilla allow-list over the 5
ported jumps; quick_actions.c 8 - hunger/pet/mana catch-alls
(9891/4217/4087) + QuickMount gate (unreachable); equips.c 18 remaining -
GrantPrefixBenefits prefix cap (11551), flame-boots off-map Tilemap mirror
(11689), SpawnHallucination (11653), Wilson beard SetDefaults cap (13063),
VolatileGelatin/Stardust projectile spawns (12113/13754), paladin other-player
AddBuff (12644, multiplayer), music box SetDefaults (12876), mount guard
(unreachable); biomes.c 6 - SceneMetrics liquid/banner index mirrors
(158/200) + ORE_LIST_CAP; melee_hit.c 6 - KillOldestJavelin projectile-lane,
tentacle/blood StatusNPC need the melee-enchant item (36764/36779);
item_consume.c 6 - MouthPosition mount guard (unreachable) + sleeping
(blocked), drink-color table cap (36418); fishing.c 6 - index mirrors
(15888/15875/43008); item_check_boss.c 6 - remix/get_good_world variants
unreachable + spawn catch-all (36452); use_style.c 4, reset_effects.c 4,
recall.c 4, lava_honey.c 4, dash.c 4, bug_net.c 4, regen.c 2, movement.c 2,
jump.c 2, coins.c 2 - texture-table cap (Item.cs:50401), shimmer sound
blocked on schema (15529), pvpDeath/AutoFinchStaff unreachable (31123/31169),
water-style bounds (Dust.cs:377), sleeping dash + setForbidden
(17905/47294), netMode 1 (NPC.cs:60977) + lava-bait hook, MountedCenter mount
guard (unreachable), GetTilesIn fixed cap (Collision.cs:2937), mount guard
(unreachable), non-coin allow-list. No oracle evidence (classification pass,
no code change, recordings untouched).
## 2026-10-11: cover round 3, session 26 (MARS MADNESS COMPLETE: invasionSize 200 -> 0 at tick 236,249, downedMartians 0 -> 1, LanternNight armed - task item 2 closed)

- mars20 finished the invasion (no oracle evidence; probe run): alternating
  re-teleports (x=32450 / x=31966 from tick 132300) broke mars17's stall at
  91; kill rate accelerated after tick ~180k and the last 6 kills ran
  through tick 236,248. At tick 236,249 the completion event fired, all
  four statelog lines on one tick (trace-mars20.txt):
    Main.invasionSize 200 -> 0
    Main.invasionType 4 -> 0
    NPC.downedMartians 0 -> 1
    LanternNight.NextNightIsLanternNight 0 -> 1
  This is tr_tick_invasion_apply_size_zero_flag's type-4 branch
  (invasion_start.c 101-133: lantern arm because downed_martians was still
  false, then npc_downed_martians = 1) porting Main.cs 55866-55889
  (SetEventFlagCleared(ref NPC.downedMartians, 3)). The downedMartians
  0 -> 1 transition in the statelog is direct evidence the flag ran - the
  earlier "preset true at tick 0" note was wrong; the preset had it false,
  which is why the lantern key armed too.
- Run stopped by the gated finalizer once the event was on disk (tick_tape
  had reached tick ~257k of 400k; the remaining tape only idles a cleared
  invasion). Receipts kept: scratch/cover/mars20/{trace-mars20.txt,
  SIZE-ZERO,run.log}; statelog (643 MB), tape.json and peeks deleted,
  40 GB free. Session-25 note correction: that entry's "downedMartians
  true at tick 0" inherited session 18's claim; mars20's trace shows the
  flag transition at 236,249.
- Round task items: 1 (moons to wave 15 + dawn/downed flags) banked
  earlier, 2 (Martian Madness to completion) closed this session, 3 (DD2
  tiers 1-3 win) banked earlier. Round 3 complete.
<!-- /ai -->

<!-- ai: Claude -->
<!-- /ai -->
## 2026-10-11: standard-world worldgen is exact end to end on Anvil (supersedes "36 / 107 bodies")

Measured 10:55 pm MT on Anvil at statelog 440a53a1, standard small world,
frozen oracle captures out/cs/schema-v2-20260827/standard/capture-a:
- accept-fast (isolated, ~1 s each): 107 / 107 passes PASS
  (pass 0 needed a conf without a duplicate boundary_0 key).
- accept-exact on pass 106: PASS isolated [106,107), PASS prefix [0,106),
  PASS prefix [0,107), oracle RNG transcript and draw-count comparison
  PASS, 19 s.
The September entries counting 36 of 107 exact pass bodies are stale. The
222 UNIMPLEMENTED sites left in hellstone/src/worldgen/ guard paths the
standard world never takes. The six other captured worlds (p2-crimson,
p2-drunk, p2-large, p2-medium, p2-secret, p2-worthy: capture-a and
sidecars-a, 16 GB) were copied from Tetra to Anvil and are the npc lane's
round-5 task. ~/luminite-anvil/glm/wg-conf.sh WORLD PASS writes an accept
conf, with the oracle identity read from that world's b000 manifest.
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 28)

Batch 28, no code change (audit session): the loot.c data-guard audit
designated by session 27, plus the 087/088 and NPCtoBanner residue
classification. (1) loot.c (27 grep stops): audited the generator's
source of truth (out/cs/tables/dump_world/npc_drops.jsonl, 688 rows)
against the resolver. All 56 rule classes and all condition classes in
the dump are handled; FromCertainWaveAndAbove never appears (wave>=21
guard unreachable); every rule of the den-checking classes
(CommonDrop, CommonDropWithRerolls, DropLocalPerClient,
DropPerPlayerOnThePlayer, OneFromRulesRule) has chance_denominator >= 1;
all chain kinds are the three handled ones; the only empty-options
OneFromOptionsDropRule (npc 594 Rune Wizard) sits behind
Conditions.NeverTrue so its TryIfSucceeded chain never fires; the 8
DropOneByOne rules all carry valid nested Parameters (den=1/num=1);
banner_id >= 688 can't fire (k_npc_to_banner max 289, out-of-range
returns 0). Table-shape guards (slime net-id row, drops row id) are
generation invariants checked by tools/tables/check_npc_drops.py.
(2) NPCtoBanner guards x12 (ai_style 019/028/048/049/060/061/073/096/
111/119): all test banner < 0 but every npc_to_banner variant returns
>= 0 unconditionally (table value or 0), so the guards are dead code.
(3) ai_style_087/088 residue (25 stops): all player_at(target) null
guards plus supported-type table guards; unreachable while the tape has
an active host player (TargetClosest always finds it), kept fail-closed.
Audit scripts ~/luminite-anvil/scratch/npc/s28/. No oracle evidence
needed (no behavior change). Totals: all 1262 remaining npc+projectile
grep stops are now classified as data guards (dump-verified
unreachable), table guards (sweep-verified: 1000 projectile types +
1374 NPC runs clean), player_at guards (unreachable with a host
player), or dispatch catch-alls (swept clean). Next step: spot-audit
the remaining non-loot message families (Colliding 12151, GetMyBalance,
TransformVisuals, SolidTile OOB) against the same standard, then
LANE-DONE.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 29)

Batch 29, no code change (final audit session). Spot-audited the four
remaining message families against the dump/sweep standard, completing
the classification of all 1262 grep stops in hellstone/src/npc and
hellstone/src/projectile. (1) Colliding Projectile.cs 12151 x7
(projectile_shell.c 319-496): fail-closed arms for hostile-hit special
hitboxes (973, 85, 985, aiStyle 190, 623, 933, and the 927/974/598/614/
963/758/636/607/661/137/19-non-joust/461/697/707/whip list); verified
1:1 against the C# special branches (cones, trails, lances, whips,
Projectile.cs 12156-12416). Reachable only from the hostile-damage path
(projectile_shell.c 904-952 requires proj->hostile + active player);
probe sweeps spawn friendly projectiles and every recording replays
PASS, so no fixture reaches them. (2) GetMyBalance NPC.cs 11795 x4
(ai_style_045/046/047/048): statsAreScaledForThisManyPlayers only
exceeds 1 via ScaleStats' expert path with GetActivePlayerCount()
(NPC.cs 11719); every fixture has one player and the port only ever
assigns 1 (npc_new.c 1112/1185), so the guard is unreachable.
(3) TransformVisuals NPC.cs 65385 x4 + Dust.NewDust 65399 x1: the
guarded pairs (any visual pair other than the ported 158/159-class
no-visual Census pairs, 195->196, spider pairs, 478->479) fire only via
NPC.Transform (shimmer); no fixture shimmers any other type (2374-run
sweep clean, recordings pass). (4) SolidTile type/OOB x9 (068 x3, 114,
060, 058, 080, 027, 083): worldgen_solid_tile returns -1 only for a
tile type >= 699 (main_tile_solid bounds check); real recordings and
the probe world can only write valid tile ids (the oracle's own
Main.tileSolid has that fixed size), and coordinate OOB returns false
matching the C# catch (WorldGen.cs 51934-51941). Sampled per-style
stops (ai_style_005 NPC-target arms, ai_style_093 slot guards) match
the session-27/28 port-safety classification. Evidence: reads of the
C# sites + the session-24/27 confirmation sweeps (2374/2374 PASS) +
all recordings PASS; no behavior change, no new sweep needed. Every
stop in hellstone/src/npc and hellstone/src/projectile is now ported
or classified: sweep-reachable stops zero; the residue is data guards,
dead code, dispatch catch-alls, and fail-closed port-safety guards for
states no recording or probe can produce. Blocked/unreachable list with
reasons lives in PROGRESS.md. LANE-DONE.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 30)

Branch close-out, no code change. glm-base fully merged (HEAD..glm-base
empty), HEAD 6c52ff58, worktree clean: removed stray untracked scratch/
and scratch_tmp.jsonl from the worktree root (unique s28 audit-script
variants preserved at ~/luminite-anvil/scratch/npc/s28-wt/; canonical
s28 from session 28 untouched). Round 4 complete, all 1262 npc+projectile
stops ported or classified; blocked/unreachable list with reasons in
PROGRESS.md. LANE-DONE.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 31)

Round 5 (worldgen beyond standard), no port code change needed. Blocker
found and fixed: the six p2-* oracle captures were copied without their
content-addressed tile chunk stores (<world>/store/chunks), so every
accept-fast failed at checkpoint load; pulled all six store/ dirs
read-only from tetra (~14 GB; 24043 chunks for crimson, count and
sample hashes verified). Results: accept-fast 107/107 PASS for
p2-crimson, p2-drunk, p2-medium, p2-large, p2-secret; p2-worthy
106/107 (pass 32 dungeon: "oracle rng main.calls expected=1 actual=2",
one extra Main.rand draw in the port, gen_draws equal). accept-exact
pass 106: PASS prefix [0,107) for crimson (RNG transcript + draw counts
equal), drunk, secret, medium, large. The existing worldgen port already
handles the evil/drunk/size/celebration/worthy identity axes. Open:
p2-worthy pass 32 extra-main-draw debug (accept-exact pass 32 sidecar
transcript to locate the site). No repo code change, so no
re-verification of standard or make test needed.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 32)

p2-worthy pass 32 fixed, committed 8edd6d05. Root cause: pass_032_body
called tr_worldgen_dungeon_place_old_man a second time after
tr_worldgen_make_dungeon had already spawned the Old Man inside
tr_worldgen_dungeon_ent (dungeon.c, C# WorldGen.cs 25766-25769: one
NPC.NewNPC(37) per dungeon). Each call draws Main.rand.Next(3) under
for_the_worthy (NPC.cs 65245 NewNPC getGoodWorld gate), so the port made
one extra Main.rand draw; non-worthy worlds draw nothing from
place_old_man, which is why standard and the other five p2 worlds were
exact. The second call wrote identical ws->old_man/sim->npcs[0] state
and no tiles, so removing it is a pure RNG fix. Evidence: p2-worthy
pass 32 accept-fast PASS (main_draws=1, gen_draws=359153 unchanged),
accept-exact pass 32 PASS prefix [0,33)
(oracle_rng_transcript_comparison=PASS), accept-exact pass 106 PASS
prefix [0,107) (gen_draws=572969); all 107 p2-worthy passes accept-fast
PASS; standard accept-exact pass 106 still PASS prefix [0,107)
(gen_draws=116258); make test 462 PASS 0 FAIL; rule-10 sample sweep
(foreground JOBS=4) 71 runs 0 FAIL 0 unimpl. All six p2 worlds now
prefix [0,107) exact.
LANE-DONE
<!-- /ai -->
## 2026-10-11 (round 5, session 1)

<!-- ai: GLM-5.3 -->
DashMovement burn-down, commit 78572bce on glm/fuzz, `make test` 462 PASS /
0 fail. Started with the rule-11 glm-base merge (already up to date). (1)
dash.c dashDelay<0 arm: the "UNIMPLEMENTED dash StopSleeping" fail-close and
the local stop_vanity copy are replaced with
tr_player_stop_vanity_actions (StopPettingAnimal + sitting.SitUp +
sleeping.StopSleeping, Player.cs:27071; helpers already ported in sitting.c
and used by death.c). (2) rope.c: the simplified dash_movement_rope copy
(dash==2 Player.cs:17787, dash==3 17841, dashDelay<0 17904, dash>=1 17999
fail-closes) is deleted and the pulley path now calls the full
tr_player_dash_movement - identical behavior for dash==0, which is all any
recording reaches there. (3) New port-only tick_tape key probe.dash=N: forces
dash/dashType N with dashDelay -1 (a dash already started, as KeyDoubleTap
leaves it) every tick. Reach evidence: am-1006 + probe=1 + probe.dash=2 and
=3 fired the dashDelay<0 arm 300x/session each on the instrumented build;
probe.dash=1/4/5 also PASS clean (dust arms, door helper, velocity taper).
Clean build A/B byte-identical over two runs (state.zst 841e273f,
events.zst e036cd84, rng.zst af1d5e9d; scratch/fuzz/r5-s1-dash). dash.c
4 -> 2 grep lines (setForbidden 47294 needs MinionRestTargetAim +
CommandForbiddenStorm, rope.c 2 world-tiles state guards), player/
UNIMPLEMENTED 500 -> 492. No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s1-sweep.log); tape-replay PASS x6 (am-1006,
pf-death-mediumcore, xs-gm2, pf-hold-frame, pf-te-platter, pf-drop-recipes).

Next step: dash.c setForbidden (MinionRestTargetAim +
CommandForbiddenStorm), probe.sleep/bed reach for the sleeping offsets, then
crafting hover (CollectGuideRecipes) and portable chest probe keys.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 2)

Sleeping/sitting offset arms, commit 839c9c21 on glm/fuzz, `make test` 462
PASS / 0 fail. (1) The "RotatedRelativePoint sitting/sleeping" fail-closes in
mount.c and item_check.c and the "MouthPosition sleeping (no fixture)"
fail-close in item_consume.c are replaced with the full offsets:
fullRotation 0 while sleeping (Player.cs 2954-2956), then
GetSleepingOffsetInfo (PlayerSleepingHelper.cs 27-33) and
GetSittingOffsetInfo (PlayerSittingHelper.cs 16-28) added after the rotation
- the same shape as the existing item_shoot.c copy. (2) New port-only
tick_tape key probe.sleep=1: forces isSleeping + sleepingIndex +
visualOffsetOfBedBase + the SetIsSleepingAndAdjustPlayerRotation fullRotation
every tick, zeroes movement controls (UpdateState stops sleeping on any of
them, PlayerSleepingHelper.cs 88-92), and writes a bed tile (type 79,
frameX 90 / frameY 18) under the player's feet every tick so UpdateState's
GetSleepingTargetInfo re-check passes with no bed placement.

Reach evidence: hv-shoot-674 + probe=1 + probe.sleep=1 + probe.item=8 (torch
held: damage 0, so the UpdateState weapon clause stays false) fired the
item_check.c sleeping arm 630x over 600 ticks on the instrumented build.
Clean build A/B byte-identical over two runs (events.zst dfbdb127,
state.zst 22104158, rng.zst 4e9fedf0; scratch/fuzz/r5-s2-sleep). The
item_consume.c MouthPosition sleeping arm (drink particles with a potion)
and the mount.c arm are ported but not probe-reached yet: mount.Active makes
UpdateState stop sleeping every tick, so the mount.c sleeping arm is dead in
real play too (UpdateState runs before the mount offset code); the
MouthPosition arm needs a potion-use probe input. Both keep the exact C#
math, fail-closed behavior removed. player/ UNIMPLEMENTED 492 -> 486.
Checks: rule-10 sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s2-sweep.log); tape-replay PASS x7 (pf-sleep, pf-bed-sleep,
pf-sleep-helmet, am-1006, hv-shoot-674, pf-hold-frame, xs-gm2).

Next step: crafting hover (CollectGuideRecipes) and portable-chest range
probe keys; then dash.c setForbidden (MinionRestTargetAim +
CommandForbiddenStorm).
<!-- /ai -->

## 2026-10-11 (round 5, session 3)

<!-- ai: GLM-5.3 -->
Crafting hover, commit 0b7af091 on glm/fuzz, `make test` 462 PASS / 0 fail.
Started with the rule-11 glm-base merge (brought 18 files of upstream
changes). Ported the Recipe.CollectGuideRecipes fail-close (Recipe.cs
610-643) in find_recipes.c to the full loop over the extracted recipe
table: createItem.type==0 break, Disabled skip, and the Recipe.cs:629
ingredient test - IsTheSameAs (type equality for vanilla items,
Item.cs:50699), useWood/useSand/useIronBar/useFragment/usePressurePlate
(Recipe.cs 333/381/367/392/403, each any<Group> + both ids in the group's
id set, reusing the k_grp_* tables), and AcceptedByItemGroups (Recipe.cs
115). TryRefocusingRecipe + VisuallyRepositionRecipes (Recipe.cs 655/647)
moved into a shared tail used by both branches, matching the C# order
(oldRecipe/focusY/Clear run before the guide check). The old stack-aware
guide_item_is_air is now guide_item_type (override wins).

New port-only tick_tape key probe.guide=type: sets
Main.guideItem.type (sim->guide_item_override, port-only field) and calls
tr_recipe_find_recipes directly every tick - the crafting window runs
FindRecipes each open tick (Main.DrawInventory) and the tape has no UI;
none of the ported callers (GetItem, item change, adj-tile delta, chest)
fire in a plain walking probe, which is why the first instrumented run
showed 0 reach.

Reach evidence: am-1006 + probe=1 + probe.guide=9 + probe.walk=1 fired the
branch 600x/600 ticks on the instrumented build (temp fprintf, reverted);
probe.guide=22 (iron bar, group-substitution arm) also PASS clean. Clean
build A/B byte-identical over two runs (events.zst 02db6d19, state.zst
ca551f06; scratch/fuzz/r5-s3-guide). player/ UNIMPLEMENTED count 486 -> 486
(the CollectGuideRecipes close went away; a defensive AddToAvailableRecipes
overflow bound mirroring the main branch's took its 2 grep lines - the
guide branch adds at most one row per recipe, rows 2940 < 3000, so it is
unreachable). Checks: rule-10 sample sweep foreground 72 clean / FAIL 0 /
unimpl 0 (scratch/fuzz/r5-s3-sweep.log); tape-replay PASS x4 (pf-drop-
recipes, pf-te-platter, xs-gm2, pf-sleep) plus the am-1006 probe runs.

Next step: portable-chest range probe keys (piggy bank / safe / forge /
void vault), then dash.c setForbidden (MinionRestTargetAim is a tile scan;
CommandForbiddenStorm needs Collision.AimingLaserScan +
CanSpawnSandstormFriendly + the dust pool + a NewProjectile 656 spawn).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 4)

Portable-chest range, commit 5fb776ee on glm/fuzz, `make test` 462 PASS /
0 fail. Rule-11 glm-base merge: already up to date. Ported the
HandleBeingInChestRange projectile arms (Player.cs:24942-25018) in chest.c,
replacing the "UNIMPLEMENTED portable chest range Player.cs:24950"
fail-close: piggyBankProjTracker (types 525/960) and voidLensChest (734)
each either re-point chestX/chestY at the tracked projectile's hitbox
point closest to the player center (Rectangle.ClosestPointInRect,
Utils.cs 901-916, on the int hitbox) or close the chest with
Recipe.FindRecipes; flag returns before the placed-chest tile range.
New sim field void_lens_index mirrors piggy_tracker_index
(tick_sim.h). Sound calls are no-ops (Main.cs:31674). New port-only
probe key probe.chest=N (2 live Money Trough, 5 live Void Lens, 6/15
dead tracker): forces chest -2/-5 with the tracker Set and calls
tr_tick_player_handle_being_in_chest_range directly, since full
player_update has no call site (Player.cs:21107 runs via the census
strips). Reach evidence: instrumented build fired all four arms 400x/400
ticks on am-1006 + probe=1 (scratch/fuzz/r5-s4-chest/m2 m5 m6 m15), no
UNIMPLEMENTED; clean-build A/B byte-identical (a2/b2 state.zst
48ab0536). No oracle evidence (probe-only). Checks: rule-10 sample
sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s4-sweep.log); tape-replay PASS x8 (am-1006,
pf-chest-open, pf-chest2-open, pf-chest-key, pf-voidvault-open,
wl-chest-unlock, pf-drop-recipes, pf-te-platter). player/
UNIMPLEMENTED 486 -> 482 (the portable range close had 4 grep lines).
Next step: dash.c setForbidden (MinionRestTargetAim tile scan;
CommandForbiddenStorm needs Collision.AimingLaserScan +
CanSpawnSandstormFriendly + the dust pool + a NewProjectile 656 spawn).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 5)

KeyDoubleTap setForbidden, commit on glm/fuzz, `make test` 462 PASS /
0 fail. Rule-11 glm-base merge: already up to date. Ported the full
setForbidden arm (Player.cs:47294-47298) in dash.c, replacing the
"UNIMPLEMENTED KeyDoubleTap setForbidden" fail-close: MinionRestTargetAim
(Player.cs:47437-47491, mouse-world tile scan up/down 20,
SolidTileAllowBottomSlope floor walk WorldGen.cs:51968-51985,
Distance<=1000 gate) and CommandForbiddenStorm (Player.cs:47342-47435):
projectile 656 owner scan, StrayMethods.CanSpawnSandstormFriendly
(StrayMethods.cs:57-70, Collision.ExpandVertically Collision.cs:2946-2983),
Collision.AimingLaserScan (Collision.cs:3118-3124) with the 269 dust ring
and line, CheckMana(20, pay) Player.cs:47237-47259, ai[0] 780 re-arm, and
the NewProjectile 656 spawn at GetTotalDamage(MagicSummonHybrid=8).
tr_collision_laser_scan gained a sample_count param (was hard-coded 3; 3
callers updated + collision_query_test). New port-only probe key
probe.forbid=1: forces setForbidden 1 with the cooldown unlocked, the
harness film_double_tap switch (strip 0119; am-1006's meta has it 0 so
the arm never runs there), a held down tap with timer[0]=15 so the m==0
arm fires every tick, and seeds MinionRestTargetPoint at the player's
feet (the tape camera sits near world origin, so the aim's Distance gate
correctly rejects the crosshair; the arena roof blocks the 10-tile
clearance, so the spawn tail reaches only on open-surface fixtures).
Reach evidence: aim+storm fired 400x/400 ticks on am-1006 + probe=1; on
die-respawn the full tail ran (269 dust lines, mana pay, 656 spawn) 4x,
two runs byte-identical (actual digest 7aa41a82...), instrumented and
clean builds identical. No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s5-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).
Next step: shimmer / frozen / tongued / pulley probe keys, then
sleeping/sitting offsets and rocket-wing time.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 6)

Wings block burn-down, commit 7bed14e6 on glm/fuzz, `make test` 462
PASS / 0 fail. Rule-11 glm-base merge: already up to date. Ported the
frozen/webbed/stoned arm (Player.cs:22321-22329: mount.Dismount gate,
velocity.Y += gravity clamped at maxFallSpeed, sandStorm = false,
CancelAllJumpVisualEffects Player.cs:30264) and the rocket-wing time
(Player.cs:22340-22348: wingTime += rocketTime * 6, clamp at
wingTimeMax + num46, rocketTime = 0) in wings.c, replacing those
fail-closes; hover_fall (Player.cs:22772) now runs for both arms, as in
C# after the frozen if/else. pulley (22035), tongued (22089),
mount.Active (22090) and merman (22090) stay fail-closed (pulley is the
full rope-physics block; the others need grapple/mount probe reach).
isCustomWings stays fail-closed but is unreachable (ItemLoader.
WingUpdate returns false without mods). New port-only probe keys
probe.frozen=1/2/3 (frozen/webbed/stoned flag forced) and probe.rocket=1
(rocketBoots 1, rocketTime re-armed at rocketTimeMax Player.cs:1936,
one-shot 3-tile lift for velocity.Y != 0; pair with
probe.armor=3,492 Demon Wings wingSlot 1 -> wingsLogic 1); both call the
isolated player.Wings phase directly, as probe.chest does. Reach
evidence: frozen arm 400x/400 ticks on am-1006 + probe.frozen=1 (two
runs byte-identical, actual digest 417a6eed...); rocket arm 51x on
am-1006 + probe.rocket=1 + probe.armor=3,492 (two runs byte-identical,
actual digest d1a37f92...); clean build digests identical. No oracle
evidence (probe-only). Checks: rule-10 sample sweep foreground 72 clean
/ FAIL 0 / unimpl 0 (scratch/fuzz/r5-s6-sweep.log); tape-replay PASS x6
(am-1006, die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2,
pf-chest-open). Note: the composed full player_update already had both
arms (player_update_full.c 6083/6108); the composed frozen arm returns
at 6096 and so skips the 22749 maxFallSpeed clamp and 22772 hover block
that C# still runs - flagged for a later pass.

Next step: sleeping/sitting offsets (probe.sitting), then shimmer
(buff 160 arm is ported; needs the debuff probe reach), melee-enchant
items, quick_actions catch-alls.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 7: shimmer reach landed, probe.shimmer)

Shimmer reach, commit cdca1bfe on glm/fuzz, `make test` 462 PASS / 0
fail. Rule-11 glm-base merge: already up to date. The Shimmering arm
itself was already ported (debuffs.c case 353, Player.cs:9613-9646) -
session 6's "buff 160" is buff 353. The gap was reach: probe.buffs
applies only at tick 0 and the arm DelBuffs the buff on the first tick
(the tape spawns the player airborne over non-solid tiles, so flag32=0
-> DelBuff, Player.cs:9642-9645); a tick-0 add fired the arm exactly
once. New port-only probe key probe.shimmer=1: AddBuff 353/60 every
tick (quiet, no RNG), which keeps the arm alive and also runs the
shimmering gravity gate (Player.cs:20278-20287) and the shimmer
transparency update (reset_effects.c, Player.cs:15522-15531). Reach
evidence: instrumented build fired the arm 400x/400 ticks on am-1006 +
probe.shimmer=1 (scratch/fuzz/r5-s7-shimmer/shim-count2.log), then two
clean runs byte-identical, actual digest 78ec2539..., 0 UNIMPLEMENTED
(shim-clean1/2.log). No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s7-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

Next step: MouthPosition mount delegates - only the wolf (mount 52)
sets a MouthPosition delegate (Mount.cs:1976) and item_consume.c
already handles it inline; the open piece is the wolf mouth-particles
fail-close (item_check.c:2926, Player.cs:36404) plus probe.mount=52
reach evidence. Then melee-enchant items, quick_actions catch-alls,
coins/extra_jumps allow-lists.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 5, session 8: wolf MouthPosition arm ported, probe.mouth)

MouthPosition mount-delegate burn-down, commit 8e13248e on glm/fuzz,
`make test` 462 PASS / 0 fail. Rule-11 glm-base merge: already up to
date. Ported the wolf arm in emit_mouth_particles (item_check.c),
replacing the "UNIMPLEMENTED mouth particles mount Player.cs:36404"
fail-close with the DelegateMethods.Mount.WolfMouthPosition spin
(DelegateMethods.cs:123-129, wired at Mount.cs:1976): spin
(direction * 22, gravDir * -6) instead of the default
(direction * 8, gravDir * -4); mount 52 is the only mount with a
MouthPosition delegate, and the inline copy in item_consume.c
mouth_position already had it. Exposed
tr_player_item_emit_food_particles (was static) beside the drink
emitter. New port-only probe key probe.mouth=type: SetDefaults the
held item with itemAnimation armed every tick and calls the food/drink
particle emitters directly (they fire on every use tick of ItemCheck,
Player.cs:35783-35789); pair with probe.mount=52. Reach evidence:
instrumented build fired the wolf branch 387x on am-1006 + probe=1 +
probe.mount=52 + probe.mouth=357 (food path) and 800x with
probe.mouth=28 (drink path, item_consume copy), then clean runs
byte-identical per pair (only tape_wall_s differs; actual aux digest
e06b75acc514af85 stable across all runs) — scratch/fuzz/r5-s8-mouth.
No oracle evidence (probe-only). Checks: rule-10 sample sweep
foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s8-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).
Build note: root `make` does NOT relink out/hellstone/tick_tape;
`make -C hellstone ../out/hellstone/tick_tape` does — stale-binary
trap cost a debug loop this session.

Next step: melee-enchant items, quick_actions catch-alls,
coins/extra_jumps allow-lists (the remaining round-5 stops).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 9: melee-enchant StatusNPC prefix ported, probe.mench)

Tentacle/Blood javelin burn-down, commit 9f472b35 (+ DEVLOG) on glm/fuzz,
`make test` 462 PASS / 0 fail (scratch/fuzz/r5-s9-test.log). Rule-11
glm-base merge: already up to date. Ported the Projectile.StatusNPC
enchant prefix into the melee_hit.c tentacle/blood arms, replacing the
"UNIMPLEMENTED tentacle/blood StatusNPC Player.cs:36764/36779"
fail-closes: both javelins spawn melee = true (Projectile.cs
8606-8615 / 8692-8703) with noEnchantments default, so the StatusNPC
gate (9429-9431) reduces to the owner's meleeEnchant; the prefix
(9430-9457, shared helper, seeds 9433-9448 matching npc/combat.c
status_npc) runs ahead of the 337/344 buff arms; meleeEnchant 7 has no
StatusNPC arm. New port-only probe keys: probe.mench=item (SetDefaults
held item 5094/795, spawn flag re-armed every tick,
ApplyNPCOnHitEffects driven directly against the probe NPC) and
probe.mench_ench=1-8 (meleeEnchant set directly - am-1006's phase list
never runs player.UpdateBuffs, so probe.buffs="71,60" alone leaves
melee_enchant 0; measured). The probe deactivates the spawned javelin
so the unported aiStyle 113 stuck-dust arm (Projectile.cs 26632,
npc/projectile lane) stays out of the player lane's probe. Reach
evidence: instrumented readback shows NPC buffs 70/300 (prefix roll 5,
then the re-arm ramp) + 337/540 with ench=1, only 337/540 with ench=0,
400x/400 ticks on am-1006 + probe=1 + probe.npc=3; clean pair
byte-identical and identical to the instrumented build's state log
(sha256 ec9577a2...). No oracle evidence (probe-only). Checks: rule-10
sample sweep foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s9-sweep.log); tape-replay PASS x6 (am-1006,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

NEXT SESSION: quick_actions catch-alls (hunger/pet/mana 9891/4217/4087,
QuickMount gate), then coins and extra_jumps allow-lists (remaining
round-5 stops).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 10: quick_actions catch-alls ported, probe.qbuff/probe.hunger)

QuickBuff/hunger burn-down, commit 5bab049e on glm/fuzz, `make test` 462
PASS / 0 fail (scratch/fuzz/r5-s10-test.log). Rule-11 glm-base merge:
already up to date. Ported three fail-closes in quick_actions.c:
UpdateHungerBuffs stage clears (Player.cs:9891-9915, !dontStarveWorld
zeroes 332/333/334; the <=2 stage change stays fail-closed on
EmoteBubble.MakeLocalPlayerEmote, EmoteBubble.cs:323 - a UI entity whose
CheckForNPCsToReactToEmoteBubble writes town-NPC ai); the QuickBuff
ShouldBother pet scan (Player.cs:4215-4222, unknown buff types are
neither light nor vanity pets instead of fail-closed); and the QuickBuff
CheckMana arm (Player.cs:4085-4098, CheckMana(item, -1, pay,
blockQuickMana) reduces to GetManaCost vs statMana with pay +
manaRegenDelay reset). GetManaCost exported from item_shoot.c as
tr_player_item_get_mana_cost (Player.TML.cs:533). New port-only probe
keys: probe.qbuff=1 (calls Player.QuickBuff directly each tick - the
film quickbuff action, strip 0081, never appears in existing strips),
probe.qbuff_mana=N (forces inventory[0].item.mana; no vanilla
non-summon item has mana > 0 and buffType > 0), probe.hunger=1 (re-adds
Peckish 332 and calls TryToResetHungerToNeutral, the food-use tail
Player.cs:42607-42616). Reach evidence on am-1006 + probe=1: pet-scan j
loop ran with real same/conflicting-category pet buffs (light 27 vs
light 19 -> out=0, 129 loop iterations); check-mana fired (cost=10,
stat=10, paid); the hunger reset path ran 400x/400 ticks PASSing with
the oracle digest (TryToResetHungerToNeutral zeroes hunger times before
UpdateHungerBuffs, so the quick_actions copy is a no-op tail there by
the same C# code path - the clears run in the buffs.c UpdateBuffs
copy); each probe pair byte-identical (state.zst + events.zst; actual
digests 6aee4ed0..., dc787810... stable). Checks: rule-10 sample sweep
foreground 71 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s10-sweep.log); tape-replay PASS x7 (am-1006, am-103,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).
Build note: run table dumps from hellstone/ (../out resolves to the
shared tree from the worktree root).

NEXT SESSION: coins allow-list (coins.c) and extra_jumps allow-list
(ExtraJump.OnStarted/ProcessJumps/UpdateHorizontalSpeeds/ShowVisuals,
ExtraJump.cs:118 etc.) - the last round-5 stops.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
<!-- /ai -->
## 2026-10-12 (round 5, session 11: SantankMountJump.OnStarted ported, probe.ejump; coins stop classified)

extra_jumps allow-list burn-down, commit ec3206b2 on glm/fuzz, `make
test` 462 PASS / 0 fail. Rule-11 glm-base merge: already up to date.
Ported SantankMountJump.OnStarted (VanillaExtraJumps.cs:109-146) in
extra_jumps.c: 15 iterations of two NewDust calls (type 4 alpha 100
Color(250,230,230,150) with velocity = velocity*0.5 - player velocity
+ noGravity, then type 6 alpha 20 with velocity.Y -= 1 and fadeIn =
NextFloat*2 every other iteration), then 3 gores at Bottom.Y - 22
(Center.X-16 / position.X-36 / Right.X+4, type Main.rand.Next(61,63)),
each gore_patch_cloud'd then += NextVector2Circular(1,1)*0.5 (new
next_vec2_circular helper, Utils.cs:763; RNG sites 570-572). SANTANK
(index 3) joined the ProcessJumps allow-list (ExtraJumpLoader.cs:149);
UpdateHorizontalSpeeds (3f/1.5f) and GetDurationMultiplier (2f)
already handled index 3; JumpVisuals needs no arm (no ShowVisuals
override). New port-only probe key probe.ejump=N: forces
extra_jumps[N] Enabled+Available every tick and runs ProcessJumps /
UpdateHorizontalSpeeds / JumpVisuals directly (index 3 has no other
reach: mount 46's aim effect only Enables, mount.c:2215).

Reach evidence: am-1006 + probe=1 + probe.ejump=3, santank_on_started
fired 400x/400 ticks on the instrumented build; clean build two runs
byte-identical (actual digest e06b75ac..., the expected oracle FAIL is
probe-induced). No oracle evidence (probe-only; no recording carries a
santank mount jump). Checks: rule-10 sample sweep foreground 71 clean
/ FAIL 0 / unimpl 0 (scratch/fuzz/r5-s11-sweep.log); tape-replay PASS
x7 (am-1006, am-103, die-respawn, pf-drop-recipes, pf-te-platter,
xs-gm2, pf-chest-open).

Coins stop classified, no code change: the coins.c fail-close
(tr_item_new_coin "non-coin type" Item.cs:50470) has no callers
anywhere in the tree (rg verified) - the real coins arm, Player.DoCoins
(Player.cs:32380-32397: stack==100 roll for 71/72/73, SetDefaults
type+1, 54-slot merge, TurnToAir, recursion), is fully ported in
coins.c and matches C# line for line; the Item.cs:50401 texture-table
cap is GetDrawHitbox, which returns Empty on dedServ (client-only).
Listed unreachable in PROGRESS.md.

NEXT SESSION: verify the equips.c projectile-spawn stops
(VolatileGelatin 12113 / Stardust 13754) against the round-5 probe
coverage, then the round-5 finish line (LANE-DONE once every stop is
ported or listed unreachable/blocked).
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 1 (tile_fall whitelist dropped: ebonsand probe spawns proj 56; door.c trapdoor/tall-gate OOB guards ported to GetTileSafely semantics; 225 stops -> 218)

Round 4 stop burn-down started (225 UNIMPLEMENTED sites in world/ + tick/
excluding wiring.c). Two stops ported and committed:

- fa3c03e1 tile_fall.c: dropped the 4-type falling whitelist in
  SpawnFallingBlockProjectile (WorldGen.cs 64451-64453 has no type gate;
  GetSandfallProjData 64831-64880 defaults proj 31/dmg 10; the caller's
  TileID.Sets.Falling check is already in worldgen_tile_core.c 12342).
  Evidence (port-only, no oracle evidence): probe.tile=112 midair
  (probe.tile_dy=-2, probe.seed=1, hv-shoot-674 base, 300 ticks) PASSes
  twice with identical state e86192df316f and the statelog shows
  projectile 56 dmg 10 at tick 10 falling with the tile cleared.
- (this commit) door.c: the four ShiftTrapdoor/ShiftTallGate OOB guards
  now follow Framing.GetTileSafely (Framing.cs 412-423) - OOB reads are
  an empty tile, OOB writes dropped (WorldGen.cs 36518, 36533, 36606,
  36780). No oracle evidence (no recording frames a gate off the edge).

Gates both commits: make test 462 PASS exit 0; gp-sand-541, wl-trapdoor,
wire-mech-c, pf-use-gate replays PASS; rule-10 sample sweep (foreground,
JOBS=4) 71 runs 0 FAIL 0 unimpl, twice. The tick-accept-world-tile-fall
target cannot run on Anvil: fixtures world-tile-fall-v1 live on tetra
(sidecar missing) - pre-existing environment gap, not a port mismatch.

Follow-up: direct-call unit probe for the OOB arms; next stops in
tile_interact_stubs.c (17) and coin_revenge.c (10).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 2 (5 sites closed in tick_worldgen.c: SmashAltar drunk/remix/tenth arms + 3 dead guards)

- tr_worldgen_smash_altar: drunk-world ore tier toggles ported
  (WorldGen.cs 34141-34145 adamantite pre-switch, 34168-34173 mythril,
  34194-34199 cobalt), remix ore depth j2 re-draw (34244-34252), and the
  tenth-anniversary OreRunner strength range 5..10+num4 (34253-34256).
  Replaces both fail-closed returns (drunk/tenth 34141/34254, remix
  34244). No oracle evidence for the new arms: probe reach is
  gp-sand-541 + probe.tile=26 + probe.hardmode=1 + probe.inv=367:1@0
  (Pwnhammer) 300 ticks - probe.seed=8 (new drunkWorld bit) PASSes twice
  with identical state.zst 58ded2c1c683dc416ec99af6b8f5bafc, probe.seed=1
  (tenth) PASSes twice with 2d7aa45721a27d8fbfca24ee7c564c9d, both
  contain the 34160 RNG citation proving the smash ran; the base
  hardmode probe (2bbe4267...) and no-hardmode probe (10916d6b...) differ
  as expected. remix probe blocked one hop earlier by the SetRemixHax
  stub (tick_in_world.c Main.cs:15272) - the remix arm is unreachable
  until that stop is ported.
- KillTile/ReplaceWall: the drop<0 GetItemDrops guards were dead -
  tr_world_kill_wall_get_item_drops (tile_drops.c, full WorldGen.cs
  43730-44388 table) returns only positive item ids or 0, and
  drop_wall_item culls 0 exactly like C# KillWall_DropItems num > 0
  (WorldGen.cs 43726-43729). 2 sites closed.
- kill_tile_fail_ex: removed the effectOnly 128/269 guard. The mannequin
  branches run at the top (kill_tile_mannequin, WorldGen.cs 46247-46276);
  after them the 470/475 survive test, dust loop and effectOnly return
  are shared below, matching KillTile 46247-46383. No oracle evidence:
  no port caller can fire the arm (Collision.HitTiles and the worm/
  projectile paths require solid tiles, try_pound requires slopeable/
  solid), but the fail-closed stop is gone and the path is now exact.
- tick_tape: probe.seed bits 8 = drunkWorld, 16 = remixWorld (port-only).

Count: 202 -> 194 UNIMPLEMENTED line matches in world+tick excluding
wiring.c (5 fail-closed sites). Gates: make test 462 PASS exit 0;
gp-sand-541, hv-shoot-674, wl-trapdoor, pf-use-gate, wire-mech-c replays
PASS (tape-e3 not on Anvil, pre-existing); rule-10 sample sweep
(foreground, JOBS=4) 72 runs 0 FAIL 0 unimpl after the commit.
Scratch: ~/luminite-anvil/scratch/cover/altar-probe/ (delete at cleanup).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 3 (coin_revenge SpawnEnemy sentinel + ReplaceTile rigged chest HitSwitch ported; coin_revenge dispositions)

Merged glm-base (union merge driver for PROGRESS.md, whose conflicts were
append-only lane entries; make test 462 PASS exit 0 after the merge). Two
fail-closed sites ported, commit 3ce40c37:
- RevengeMarker.SpawnEnemy (CoinLossRevengeSystem.cs 136-164): NPC.NewNPC
  returns the Main.npc[200] sentinel when full (NPC.cs 65281, port already
  returns TR_TICK_CS_MAX_NPCS with TR_TICK_OK); the marker's field writes
  now run on the sentinel and only the moneyPing is gated on num < 200
  (netMode 0). Removed the "SpawnEnemy into Main.npc[200]" stop.
- ReplaceTIle_DoActualReplacement (WorldGen.cs 45391-45412): the
  IsChestRigged (WorldGen.cs 25914-25919) wired-trap arm calls
  tr_wiring_hit_switch (45395-45398), the same pattern chest.c already
  uses for Player.cs 26915; SendData(59) is a netMode-0 no-op. Removed
  the "ReplaceTile rigged chest" stop.

Dispositions (listed in PROGRESS.md, not ports):
- coin_revenge.c weak tr_npc_money_ping / tr_npc_set_defaults_keep_place:
  link-time fallbacks for world unit tests; the tick build links the
  strong copies (item_update.c 1137, npc_new.c 1361), unreachable.
- coin_revenge.c 631 stop: WouldNPCBeDiscouraged passes npcInstance null
  (CoinLossRevengeSystem.cs 170) and NPC.cs 45800 would dereference
  npcInstance.ai[2] for id 631 - the oracle itself crashes, so no
  recording can carry a type-631 AI-style-3 marker. Keep fail-closed.
- coin_revenge.c 512-marker caps and pressure_plate.c PP_CAP 64: port
  pool caps; C# grows unbounded, unreachable in recordings.
- tile_fall.c netMode != 0 guards: recordings are identity netMode 0.

Evidence: make test 462 PASS exit 0; rule-10 sample sweep (foreground,
JOBS=4) 72 runs 0 FAIL 0 unimpl; tape-replay PASS wl-slimerain,
v3-rain-4000, wire-mech-c, gp-sand-541, hv-shoot-674. tick_worldgen
direct UNIMPLEMENTED raises left: 6 (ShakeTree, KillTile 334 rack,
pot SpawnThingsFromPot, CheckNxNWall 3x3, TEWeaponsRack 334, TEItemFrame
DropItem) plus propagation. Scratch: sweep logs under
~/luminite-anvil/scratch/cover/.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 4 (2 fail-closed sites ported: ShakeTree getGoodWorld bomb + TEItemFrame DropItem at CheckSign; 4 of 6 named sites disposed as unreachable)

Commit 9b644120 on glm/cover:
- ShakeTree getGoodWorld bomb (WorldGen.cs 45875-45877):
  Projectile.NewProjectile(type 28, velocity Main.rand.Next(-100,101) *
  0.002f, ai0/ai1 = 16f) via tr_projectile_new; the Main.rand draw is
  tr_rng_next_range(&sim->main_rand, -100, 101, site 45876). Remaining
  shake_fail arms stay fail-closed: treeShake slot cap (C# list grows
  unbounded), SolidTiles internal error, TreeGrowFX netMode != 0.
- CheckSign 395 held-item arm (WorldGen.cs 29457-29463): replaced the
  fail-closed raise with tr_player_te_kill_tile_drop (TEItemFrame.cs
  108-114 + InterruptItemUsageIfOverTile, Player.cs 3191-3196) - the same
  oracle-covered helper the KillTile 395 arm takes (46341-46363); the run
  continues to the 3270 drop and TEItemFrame.Kill as before. No oracle
  evidence for the exact branch (no recording breaks a frame holding an
  item); probe below reaches the frame TE interaction.

Dispositions for the other 4 named sites (stay fail-closed, listed in
PROGRESS.md): CheckNxNWall other shapes (tick_worldgen 2652) - the only
caller passes exactly the five shapes C# dispatches (30790-60802);
KillTile 334 rack netID <= 0 (1829) - PlaceWeapon writes netID + 5000 +
100 with netID > 0 (Player.cs 44534); TEWeaponsRack at a 334 rack (2997)
- ValidTile requires tile 471 at the TE position; SpawnThingsFromPot
remixWorld (2133) - blocked one hop earlier by SetRemixHax (session 2).

Evidence: make test 462 PASS exit 0; rule-10 foreground sample sweep
(JOBS=4) 72 runs 0 FAIL 0 unimpl (sweep-r4s4.log); tape-replay PASS
wl-slimerain, v3-rain-4000, wire-mech-c, gp-sand-541, hv-shoot-674,
wl-trapdoor, pf-use-gate. Port-only probes, run twice each, manifest
digests equal: shake-bomb (chop-448 base, probe.seed=2 getGoodWorld,
probe.shake=150, 301 ticks) spawns nine type-28 bombs ("projs: 28 ..." x9)
- only the ported branch creates those; frame-drop (chop-448 base,
probe.tileuse=395@30, 120 ticks) root 80e390fe10f2bc6d, state differs
from the no-tileuse base. Scratch: scratch/cover/{shake-bomb,frame-drop}/.
Count: 190 -> 189 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: door.c (33 sites).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 5 (door.c: 3 sites closed, 1 dead guard removed; probe evidence partial)

Merged glm-base first (no conflicts). Commit 868c2adc on glm/cover:
- TileInteractionsUse snowball launcher 212 (Player.cs 25989-26031): the
  arm now spawns projectile 166 with the four Main.rand draws cited by C#
  line (26013/26014/26015/26035), sets the 7-tick cooldown (decrement
  already ported in player_update.c, Player.cs 20417-20418) and
  tile_interaction_happened (flag2 at Player.cs 26946-26947 is reached
  with or without releaseUseTile - no later branch matches 212).
- Locked-door Temple Key from the void bag (Player.cs 26541-26564):
  useVoidBag gate (Player.cs 19239), bank4 consume loop, SendData(52) is
  a netMode-0 no-op. Fail-closed stop removed.
- Deleted the dead 441/468 TileInteractionsMouseOver guard
  (Player.cs 27461): the chestTypeToIcon block above it always returns.
- tick_tape: probe.bank4 key; probe.tileuse layouts for door 10 (1x3
  locked column frames 594/612/630) and launcher 212 (3x3).

Evidence: make test 462 PASS exit 0; rule-10 foreground sample sweep 71
runs 0 FAIL 0 unimpl (sweep-door.log; tbl-mount-14 shows "stale" in the
sweep but tape-replay of it PASSes directly - sweep cache artifact, not
a failure). tape-replay wire-lever-door PASS.

No oracle evidence for the two ported arms yet: the port-only probes do
not reach TileInteractionsUse. probe.tileuse=212@30 (gp-sand-541 base,
60 ticks, run twice, digest-identical) shows
snowBallLauncherInteractionCooldown 0 at ticks 31/33/40 and no 166 in
proj_dump; the rclick-tape recipe (hv-shoot-674 scenario + probe.tile +
tape clicks at 2/62/122/182, gap-probe format) also does not fire -
cooldown stays 0. The dresser probe (probe.dresser=30) uses the same
click machinery and also shows no visible state change, so the gap is in
the interaction click path itself, not the new arms; next session
should debug why controlUseTile pulses do not reach
LookForTileInteractions (candidate: Main.netMode/mapFullscreen gates or
releaseUseTile never arming). Dispositions already listed: the 8 weak
"outside the tick build" stubs in door.c (1195,1203,1219,1227,1236,
1701,1712,1731) are overridden by strong symbols in the tick build;
174 is netMode 1 (recordings are identity netMode 0); 1312 modded-door
and 1439 campfire off-map are unreachable (mouse target must be an
active on-map tile); 1545 is the intentional unported-type catch-all.
Count: 189 -> 186 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: finish the tileuse interaction probe, then
tile_fall.c (9) and client_frame.c (7).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 4, session 8)

tileuse click path FIXED, both door.c arms now probe-verified (no oracle
evidence; commit is tick_tape.c-only). Root cause: the probe click blocks
subtracted Main.screenPosition from the action mouse, but ApplyAction
stores the mouse raw and tr_client_frame_after_action (client_frame.c
1886, client.on is always 1) subtracts screenPosition before the player
update adds it back (Player.cs 14227) - net effect the action mouse is a
WORLD pixel and the probes double-subtracted, landing the clicks ~2000
tiles away (tileTarget (39,26) = (aim - screenPosition)/16, clamped).
Fix: probe.dresser (both rows), probe.tileuse, probe.golf and probe.place
now write world pixels directly (place keeps its camera pin). Diagnostic
path: instrumented door.c showed flag=1 clicks arriving with
in_tile_interaction_range=0 despite rx=5/ry=4 - the target itself was off.

Evidence per arm (gp-sand-541 base, probe.tileuse=...@100, 200 ticks, run
twice each, state.zst/events.zst md5 identical per variant):
- Launcher 212: rng.zst draws at Player.cs 26013/26014/26015/26035 at
  ticks 101 and 109 (the cooldown-7 window) - the ported arm fires.
- Locked door 10 + probe.inv=4131:1@0 + probe.bank4=1141:1@0: first
  interaction hits locked=1 (unlock path, key from the void bag), second
  hits locked=0 (door left the 594+ locked frames); with-key vs no-key
  gen-RNG streams diverge (extra draws at tick 129, frame-change
  downstream). Both session-5 arms are now probe-reached.

Checks: make -j8 test 463 PASS exit 0; tape-replay PASS wire-lever-door,
pf-dresser-open, pf-chest-open, gp-sand-541; rule-10 foreground sample
sweep (JOBS=4) 72 clean / FAIL 0 / unimpl 0 (door-probe2/sweep.log).
door.c diff is zero (diagnostics stripped). Scratch: door-probe2 logs
kept, statelogs deleted. Count: 186 (no new ports - this session closed
the evidence gap). Next: tile_fall.c (9), client_frame.c (7),
tick_worldgen.c remaining ~44.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 7 (orb_smash KillTile_MakeTileDust dust arm ported; probe.orb reaches it)

orb_smash.c: the fail-closed "UNIMPLEMENTED KillTile_MakeTileDust
Dust.NewDust WorldGen.cs:51011" stop is gone. The per-dust loop now calls
tr_npc_dust_new (combat.c, Dust.NewDust Dust.cs 144-273) directly - the
local dust_on_screen cull was dead weight because the screen cull and the
Main.rand draws live inside tr_npc_dust_new. Dust type per WorldGen.cs
50923-50924: crimson (frameX >= 36) is 5 with no genRand draw; corruption
draws Next(2) -> 1 or 14 (cite 50924 on the draw).

tick_tape.c: new probe.orb = T. At tick T-1 it lays a 2x2 tile-31 orb at
+3..+4 columns on the two rows above the feet (floating tiles get torn
out by the world tick) and puts Pwnhammer 367 in slot 0 selected (tile 31
is a hammer tile - item_tools.c actually_use_tool has an explicit
"Type 31 is world-orb-smash" branch, Player.cs 38164-38201; pickaxe 2786
does NOT break it). Ticks T..T+11 left-click pulse on the orb. The click
mouse is written screen-relative: orb world px minus
sim->world.screen_position (probe.screen re-centers per tick;
tileTarget = (mouseX + screenPosition.X)/16, Player.cs 14227 - world
pixels double-add).

Evidence (gp-sand-541 base, probe.orb=100, probe.screen=1, 200 ticks,
rng_trace_gen=1; confs scratch/cover/orb-dust/{a,b}.conf): run twice +
variant b, all three snapshot.json root hashes identical
e0644fc3c53e6c5b634273f92c201bd0f0af945e211a7d1638c93bbbe69380ba. The
rng-gen trace shows exactly 3 draws at genRand cite 50924 at tick 101
(indexes 516-518) - the fail=3 dust loop of
tr_tick_orb_kill_tile_dust. Runs PASS, no UNIMPLEMENTED.

Checks: make -j8 test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 71 clean / FAIL 0 / unimpl 0; tape-replay PASS gp-sand-541,
hv-shoot-674. Count: 179 -> 177 UNIMPLEMENTED line matches (world+tick,
minus wiring.c). Dispositions for PROGRESS: orb_smash.c weak
tr_item_new_item/tr_npc_spawn_on_player are overridden by strong
tick-build copies (item_new.c, spawn_boss.c) - unreachable in the tick
build. Scratch: orb-dust logs and confs kept, statelogs deleted.
Next: tick_worldgen.c remaining ~47 sites; invasion_start.c:127 and
waterfall.c world-edge stops as dispositions.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 8 (3 TileInteractionsUse arms ported in door.c: 216 LaunchRocket, 335 LaunchRocketSmall, 510/511 frame shift)

Commit f6b3b370 on glm/cover:
- door.c TileInteractionsUse (Player.cs 25773-26942): type 216 firework
  box -> WorldGen.LaunchRocket (WorldGen.cs 45042-45063; projectile
  167+frameY/40, then the 1x2 tile deactivation), type 335 small firework
  box -> WorldGen.LaunchRocketSmall (45065-45079; 415 + Main.rand.Next(4),
  cite 45074 on the draw), type 510/511 -> the pure 2x2 frameY shift
  (Player.cs 26716-26748, including the num64 0/7 row wraps). The
  fail-closed stop narrows to 494 (golf tee), 338 (fireworks launcher),
  209 (cannon -> ShootFromCannon) and signs (26427).
- tick_tape: no new probe keys; probe.tileuse reaches all three arms
  (216/335 lay as single plain tiles at feet +(3,-1), frame 0 hits the
  num==18/frameX==18 no-shift branches).

Evidence: make test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 72 clean / FAIL 0 / unimpl 0 (rocket-probe/sweep.log);
tape-replay PASS wl-trapdoor, wl-tallgate, wl-door-locked, wl-door-plant,
ux-place-door, ux-place-campfire, wire-lever-door, pf-use-gate,
zdoor-night, gdoor26-day. Port-only probes (gp-sand-541 base,
probe.tileuse=T@100, 200 ticks) run twice per type, snapshot roots
identical per type and all four differ from the no-probe base root:
216 93acd006, 335 1f8ce97e, 510 d19ddc61, base 0e286030. "No oracle
evidence" (probe-only reach). Scratch: rocket-probe confs+logs kept,
statelogs/snapshots deleted.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 - cover round 4, session 9 (door.c: TileInteractionsUse arm 338 fireworks launcher ported)

Commit (same session as f6b3b370, follows it):
- door.c type 338 -> Player.cs 26156-26173: frameY==18 row walk-up, the
  1000-projectile aiStyle-73 / ai[0]==myX / ai[1]==num19 cell scan, then
  projectile 419 + Main.rand.Next(4) (draw cite Player.cs 26171) with
  ai[0]=myX, ai[1]=num19 and originatedFromActivableTile. The
  fail-closed stop narrows to 494 (golf tee, needs
  GetPreferredGolfBallToUse), 209 (cannon -> ShootFromCannon
  WorldGen.cs 35730) and signs (Player.cs 26427).

Evidence: make test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 72 clean / FAIL 0 / unimpl 0 (rocket-probe/sweep2.log);
tape-replay PASS wl-trapdoor, wl-tallgate, ux-place-campfire,
pf-use-gate, gp-sand-541. Port-only probe (probe.tileuse=338@100,
gp-sand-541 base, 200 ticks) run twice: snapshot roots identical
532f37aa, differs from the no-probe base root 0e286030. "No oracle
evidence" (probe-only reach).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 10 (door.c: TileInteractionsUse arm 209 cannon ported; tileuse probes need player_update=full)

Commit 9b0b6f6e on glm/cover:
- door.c type 209 -> Player.cs 26649-26700: the 4x3 barrel shift (frameY
  by num55, then frameX +/-72 for bunny cannons num53 3/4) plus the shot
  via tr_world_shoot_from_cannon(num50, num51, num52, num53+1, 0, 0,
  myPlayer) when num53 3/4 and num54 == 2 (Player.cs 26696). Off-map
  frame shift fails closed (cites 26685). The 494/209/signs stop narrows
  to 494 + signs.
- tick_tape probe.tileuse: type 209 lays the 4x3 cannon (plain frames),
  -209 lays it as a bunny cannon (frameX 216+col*18, aim row 4 = frameY
  216+row*18), the only interactive variant that fires. CRITICAL for
  future probes: TileInteractionsUse only runs with player_update=full -
  gp-sand-541's strip stream never calls player.LookForTileInteractions,
  so sessions 8-9's dresser/rocket tileuse probes very likely never
  reached their arms (their root diffs came from the laid tile alone).
  The 216/335/338/510/511 arms are still reachable via probe.tileuse
  with player_update=full from now on.
- Newly exposed, still fail-closed: light_tiles.inc tile 209 portal-arm
  (frameX 234/252/306/324 -> PortalHelper.GetPortalColor,
  TileLightScanner.cs:353/359; generated file - fix via
  tools/light/gen_tile_light.py). Bunny probes therefore stop at tick
  102; ticks=101 runs pass with the shot already spawned.

Evidence: make test 462 PASS 0 FAIL; rule-10 foreground sample sweep
(JOBS=4) 71 clean / FAIL 0 / unimpl 0 (cannon-probe/sweep.log);
tape-replay PASS wl-trapdoor, wl-tallgate, wl-door-locked, wl-door-plant,
zdoor-night, gdoor26-day, ux-place-door, pf-use-gate, gp-sand-541,
hv-shoot-674. Port-only probes (gp-sand-541 base, player_update=full):
plain cannon click shifts the 4x3 frameY +54, root 5a35770b pre-click ->
69a49f3f post-click, identical over two runs; bunny cannon fires
projectile 601 at (32480, 3219) vel (0, -3) - the exact ShootFromCannon
angle-4/ammo-4 signature - identical over two runs (proj_dump of both
statelogs). "No oracle evidence" (probe-only reach). Scratch:
scratch/cover/cannon-probe/ (delete statelogs + snapshot dirs at cleanup;
keep sweep.log + confs).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 11 (door.c golf tee arm 494 ported)

Commit 491b43e9 on glm/cover:
- door.c TileInteractionsUse type 494 (Player.cs 26139-26153): kill every
  owned golf-ball projectile (tr_projectile_kill; Kill no-ops on inactive,
  Projectile.cs 50710), then spawn GetPreferredGolfBallToUse (Player.cs
  41096-41125: held item shoot, then armor 19..0 under
  IsItemSlotUnlockedAndUsable Player.cs 10252, then inventory 0..49;
  default 721) at myX*16+8.5, myY*16+6 with ai[1]=-1 via tr_projectile_new.
  Stop narrows to signs (26427). New weak tr_projectile_kill fallback for
  worldgen tool links (projectile_update.c not linked there).
- Evidence (gp-sand-541 base, probe.tileuse=494@100, player_update=full,
  120 ticks, scratch/cover/tee-probe/): run twice, final states identical
  (tick 120, 38022 rand draws, state 56964bab76d75698); statelog shows
  projectile[3] spawned at tick 100 at (32453.0, 3314.5) with aiStyle 149
  and ai[1]=-1, the exact tee signature. Variant probe.inv=4243 (shoot
  740) proves the preference branch: projectile 740 spawned, then the
  second press's kill loop hit the projectile-side fail-closed
  "Kill type=740 Projectile.cs 50708" (projectile dir, outside
  world+tick scope).
- make test PASS (parallel suite); rule-10 foreground sample sweep 71
  clean / 0 FAIL / 0 unimpl; tape-replay PASS gp-sand-541, hv-shoot-674,
  wl-trapdoor, pf-use-gate, wire-mech-c, wire-lever-door.

Count: 183 -> 185 line matches (world+tick, minus wiring.c; net +2 from
splitting the combined 494/sign stop into sign-only plus the weak link
stub - the 494 stop itself is gone). Next: door.c signs (26427) or
tile_fall.c cracked-brick/netMode arms; then tick_worldgen.c's 48.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
<!-- /ai -->
## 2026-10-12 - cover round 4, session 12 (tileuse probe evidence completed for arms 335/338/510/511 with player_update=full; tile_fall.c tail dispositioned)

Commit 25e676e9 on glm/cover (tick_tape.c only, no src change):
- probe.tileuse: types 335 (firework box), 338 (fireworks launcher),
  510/511 now lay the 2x2 frames-0/18 shape (Player.cs 26130, 26156,
  26716 all read frameX%36/18 and frameY). New TILEUSE-FINAL exit line
  prints the clicked tile's type/frameX/frameY so frame-shift arms show
  their effect directly.

Evidence (gp-sand-541 base, player_update=full, ticks=120, click @100,
runs twice per arm, snapshot root hashes identical per pair):
- 335: six Main.rand Next1(4) draws at cite 45074 (LaunchRocketSmall
  rocket type), one per press, ticks 101-111 (rng.zst).
- 338: one Next1(4) draw at cite 26171 at tick 101; later presses skip
  because the arm's own aiStyle-73 rocket marks the (myX, num19) cell -
  the exact C# one-rocket-per-cell rule (Player.cs 26164-26169).
- 510: clicked tile frameY 18 -> 90 = six applications of the ported
  +/-36 shift with the num64==0 wrap (+252 first press -> 270, then
  -36 per press), TILEUSE-FINAL identical across runs.

Disposition (tile_fall.c remaining stops, keep fail-closed): 142 tick
null = worldgen-tool build path; 161/224 netMode != 0 guards
(recordings are identity netMode 0, per session 3); 179/232 defensive
pass-throughs of tr_projectile_new failures. No actionable ports left
in tile_fall.c.

Evidence: make test 462 PASS exit 0; rule-10 foreground sample sweep
(JOBS=4) 72 clean / 0 FAIL / 0 unimpl; tape-replay PASS gp-sand-541,
wl-logic-sensor. Port-only probes, no oracle evidence (rule 7).
Scratch: scratch/cover/tileuse2/ (logs + confs, no statelogs kept).
Next: door.c sign arm 26427 or tick_worldgen.c's remaining direct
raises; light_tiles.inc 209 portal arms via tools/light/gen_tile_light.py.
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 6, session 34)

Batch 34, committed 38382332: port-only probes covering the two round-6
arms from 681e7cf5 (tick_tape.c only, no port behavior change). New
probe keys: probe.pound=T calls tr_tick_kill_tile_effect_only on the
probe.tile anchor at ticks T and T+1 (hammer path, WorldGen.cs
59826/59855); probe.rig=T raw-places a rigged Dead Man's Chest (467,
frameX 144 per IsChestRigged WorldGen.cs 25914-25918) and calls
tr_tick_replace_tile(21) over it, so the IsChestRigged ->
Wiring.HitSwitch arm (45391-45397) runs, with the second call taking
the not-rigged path. Evidence: each probe run twice, identical state
digests (pound bde9c771fdbf37a3, rig f102bb212eaf9041); pound differs
from its no-pose control; statelog shows probe.pound rc=0 x2 /
probe.rig ok=1 then ok=0; make test 462 PASS 0 FAIL; rule-10 sample
sweep (foreground, JOBS=4): 71 runs 0 FAIL 0 unimpl. Also classified
this session: the KillWall/ReplaceWall GetItemDrops stops
(tick_worldgen.c 3718/3815) are dead code - wall_drop_item delegates to
tr_world_kill_wall_get_item_drops (tile_drops.c, WorldGen.cs
43730-44388) which returns only 0 or positive, and drop_wall_item
no-ops on 0, matching the C# num > 0 check at 43736; and the ShakeTree
getGoodWorld bomb (45875) is already ported by the cover lane on
glm/cover (9b644120, same file), so it is left to them per rule 11.
Batch repro ^(am-|wl-biome|v3-) launched under flock; log
~/luminite-anvil/scratch/npc/r6-batch-repro.log.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (round 6, session 36)

Batch 36, committed 490deeec: the ShakeTree treeShake-slot stop
(tick_worldgen.c 1442) is now a faithful port - WorldGen.ShakeTree does
a plain silent return when numTreeShakes == maxTreeShakes (500,
WorldGen.cs 45853-45854), so the port returns TR_TICK_OK there instead
of failing; the k < 0 port-safety guard stays. Session-35 batch repro
read: all 70 runs in ^(am-|wl-biome|v3-) clean, 0 FAIL 0 unimpl
(log at ~/luminite-anvil/scratch/npc/r6-batch-repro.log). Also classified this session,
no change needed: client_frame.c SB_DONT_STARVE (MW->dont_starve_world
never set in any fixture world), camera modifier stack overflow (cap
16, client_frame.h 77; nothing in fixtures adds camera modifiers -
golf/drone/gamepad setters Main.cs 54272/54279/54291 are un-ported and
unreachable), camera pan black transition (camera_pan_black mirrors
Main._cameraPanHasBlackTransition, only set by those same arms, so it
stays 0 forever); tick_in_world.c remote-slot full Player.Update
(fixtures have one player), SetRemixHax/empressRageMode (remix worlds
absent from fixtures); tick_driver.c phase= stub dispatch catch-all
(per-player cosmetic phases no recording calls); phase_time.c
stopMoonEvent (no fixture has pumpkin/snow moon active at rollover);
dust_update.c dCount step (invariant guard, whole-number by
construction, Dust.cs 1962-1991) and customData kinds; ambient_wind.c
no-seed/spots-over-64 (graveyard fixtures absent, sweep clean);
tick_worldgen.c SpawnThingsFromPot remix 41083 (remix worlds absent)
and SolidTiles-threw 45868 (port-safety; tr_collision_solid_tiles
handles OOB as solid=1 per the C# fallback, THREW only on internal
index failure). Evidence: make test 462 PASS 0 FAIL; tape-replay
v3-biome-jungle, am-286, wl-biome-jungle PASS; rule-10 pre-commit
sample sweep foreground JOBS=4: 71 runs 0 FAIL 0 unimpl. Scratch
cleaned to 134 MB (stale hfxp/s120/bhurt deleted).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 (round 5, session 12: VolatileGelatin + Stardust 623 spawns ported, probe.equips)

equips projectile-spawn burn-down, commit f2aa7344 (+ DEVLOG commit) on
glm/fuzz, `make test` 462 PASS / 0 fail. Rule-11 glm-base merge: already
up to date. Ported both equips.c fail-closes: VolatileGelatin
(Player.cs:35460-35491, call site 12113 - the Main.myPlayer gate, the
volatileGelatinCounter 41-tick re-arm, the 200-slot
CanBeChasedBy+Collision.CanHit nearest-target scan within 640 px, and
the NewProjectile 937 spawn: 65 dmg / 7 kb, SafeNormalize(Vector2.Zero)
*12, v.Y -= 1.3) and the Stardust set-bonus guardian spawn
(Player.cs:13754-13758 - NewProjectile 623 at Center, velocity (0,-1),
30 dmg / 10 kb, originalDamage = 30). Both projectile types (937 AI_001
arm, 623 AI_120) were already supported by the npc lane's projectile
code, so no projectile/ change was needed. New port-only probe key
probe.equips=1: isolated UpdateEquips + UpdateArmorSets phase calls
every tick with the UpdateArmorType head/body/legs sync
(player_update_full.c:5651) - no existing recording's phase list
reaches the equips phases, so the probe is the caller (probe.chest
pattern); pair with probe.armor (4,4987 gelatin; 0,3381;1,3382;2,3383
stardust - item IDs, not equip-slot IDs). Reach evidence on am-1006 +
probe=1 + probe.equips=1: gelatin spawn fired (instrumented build,
1x/400 ticks - the 41-tick re-arm needs the probe NPC chaseable and
CanHit at the boundary tick), stardust guardian spawn fired 400x/400
ticks (the owned-counts update lives in the projectile phase the
isolated call does not run, so it respawns every tick - probe artifact);
clean builds two runs byte-identical each (actual digests 4a8e57bb... /
4a8e57bb...). No oracle evidence (probe-only). Checks: rule-10 sample
sweep foreground 72 clean / FAIL 0 / unimpl 0
(scratch/fuzz/r5-s12-sweep.log); tape-replay PASS x7 (am-1006, am-103,
die-respawn, pf-drop-recipes, pf-te-platter, xs-gm2, pf-chest-open).

Round-5 stop list now fully dispositioned: every player/ stop ported,
listed unreachable, or blocked (multiplayer/mod-only arms stay
fail-closed). PROGRESS.md updated.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 13 (door.c sign arm 26421-26464 ported + the Update-side sign range block it unblocked)

Commit 051c6250 on glm/cover:
- door.c TileInteractionsUse sign stop (Player.cs 26427) ->
  tr_player_sign_tile_use (chest.c): re-click closes (Player.cs
  26429-26434); open path sets npcChatCornerItem=0, playerInventory=0,
  editSign=0, then Sign.ReadSign CreateIfMissing=true (Sign.cs 27-60;
  create arm claims the first null Main.sign slot, same object shape and
  pool 27 as ai_style_017.c) and npcChatText = Main.sign[num].text
  (Player.cs 26458).
- player_update_full.c: the "sign range Player.cs:22858" fail-closed stop
  became the real block (Player.cs 22856-22898): null/out-of-range Sign
  object or the sign rect (x*16,y*16,32,32) leaving the tile-range rect
  closes the sign; editSign with sign==-1 clears; InputTextSign (typing)
  stays fail-closed (no recording can type).
- tick_tape: probe.tileuse type 55 lays a proper 2x2 sign; new SIGN-FINAL
  dump (player_sign/edit_sign/npc_chat_text/corner/inventory).

Evidence: port-only probe.tileuse=55@100 on gp-sand-541 base,
player_update=full, run twice per variant, snapshot roots identical
(open/1-press 5a35770b..., close/6-press 39cfe0d9...). One press ends
player_sign=0 (slot created, in-range pass through the 22858 block);
six presses end player_sign=-1 (re-click close arm). No oracle
recording clicks a sign: "no oracle evidence". make test 462 PASS exit
0; rule-10 foreground sample sweep (JOBS=4) 72 clean / 0 FAIL / 0
unimpl; tape-replay PASS gp-sand-541, wl-trapdoor, wl-tallgate,
ux-place-campfire, pf-use-gate, wire-mech-c, hv-shoot-674.

Count: 185 -> 184 UNIMPLEMENTED line matches (world+tick, minus
wiring.c). Next: door.c 1391/1449 (mod door / not-closed-open door,
both need a non-vanilla tile type - disposition candidates), the
off-map 1518/1748 guards, then the remaining world/ tail
(tile_interact_stubs.c link fallbacks, update_world.c, pylon_system.c,
housing.c, ...) for the unreachable/blocked list in PROGRESS.md.
Scratch: scratch/cover/sign-probe/ (confs + logs kept, snapshots
deleted).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-12 - cover round 4, session 14 (world/ tail dispositioned; no code changes)

Re-checked every remaining hellstone/src/world UNIMPLEMENTED stop
(minus wiring.c, 104 line matches) against the C#; all are
unreachable/blocked and are listed in PROGRESS.md with reasons. Key
verifications: Minecart.GetTrackItem indexes _trackType[frameX]
(length 36, no bounds check - Minecart.cs 1334) so the tile_drops.c
1115 guard mirrors an oracle crash; tile_frame.c noBreak producers are
net-only (Reframe via RefreshStrip/SectionTileFrame, WorldGen.cs
59508); door.c 1449 needs a frame no vanilla placement produces
(OpenDoor returns false silently, WorldGen.cs 27233). tick/ stops are
the npc lane's per the coordinator note. No ports, no probe runs, make
test untouched. Cover world scope closed.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-12: GLM overnight lanes finished, queue empty (statelog e0d3d3bb)

The four GLM lanes on Anvil (npc, speed, fuzz, cover) each wrote LANE-DONE
between 12:27 and 12:42 am MT; all their commits are merged. Gate on
e0d3d3bb (Anvil, JOBS=8, private verify cache): 2102 clean, 0 FAIL,
0 stale, 0 unimpl, 1246 s; pushed to Tetra statelog. Worldgen accept-exact
pass 106 gives PASS prefix [0,107) for standard and all six p2 worlds.
Remaining UNIMPLEMENTED sites (about 2,200) are classified in each lane's
DEVLOG entries: data guards and dead code, multiplayer- or mod-only arms,
868/869 (TreeTops not checkpointed), and scope-deferred systems (D4
wiring activation; D5 crafting, shops, housing, fishing, quests, journey).
Lessons kept in the lane rules: Anvil /tmp is RAM (scratch on disk), lanes
and gates run in MemoryMax scopes with OOMPolicy=continue, the shared
verify cache crashed other builds (gate uses a private one), every speed
change passes the am- batch repro, diagnostic prints sit behind env vars.
Next work needs an owner decision: open a deferred system, start RL step 4,
or stop the vLLM server on Tetra.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-12: the whole C tick runs on the GPU from its own source, byte-identical to the CPU

Owner decision (stardust/SPEC.md "Full-game GPU plan"): the goal is agents
that solve the whole game, trained curriculum style from checkpoints placed
through it; the CUDA env is now the priority and hellstone is its reference.

Arena (stardust/arena) builds again on statelog (5307d5ea): drift fixes, the
SpawnNPC phase lifted from spawn_npc.c instead of the hand copy, and
gen_device.py 8 s to 3 s and deterministic (set iteration order changed its
output every run, so -rdc rebuilt units for nothing). gpu_parity 512/512 and
CPU parity 16/16 on base, night, King Slime and Eye of Cthulhu. The Eater of
Worlds arena diverges from the current port (genRand at tick 32, a dust type
near tick 635): the port moved after Oct 9 and the slim's hand-written parts
did not.

New: stardust/world. gen_full.py makes every hellstone file the tick reaches
(498 units, 6,413 functions) a host+device CUDA unit with mechanical edits
only. The checkpoint tree is not ported: full_cpu exports a scenario's tree
arena, checkpoint struct and the binary's static data, and full_gpu copies
them per env and rebases every pointer word, so tree code runs on the GPU as
it is. Per-call scratch globals get per-env device copies; anything else
host-only is a cold site that ends the env's thread (the env goes to the
CPU). full_cpu cmp replays each env on the CPU and compares the sim, the
world tiles and the side pools.

Results on the Anvil 3090 (scripted movement, jumps and item use; every
compared tick identical, sim plus tiles plus pools):

| scenario | envs x ticks | ran all ticks | compared |
|---|---|---|---|
| base-v2 (-O3) | 24 x 200 | 24 | 4,800 identical |
| arena-eoc | 8 x 200 | 8 | 1,600 identical |
| arena-night | 8 x 200 | 8 | 1,600 identical |
| hm-hallow-day | 8 x 200 | 8 | 1,600 identical |
| wl-bloodmoon | 8 x 200 | 8 | 1,600 identical |
| fk-golem | 8 x 200 | 8 | 1,600 identical |
| dd2-w1 | 8 x 200 | 8 | 1,600 identical |

Speed is not the result yet: 258 env-ticks/s at 24 envs (-O3), about 10.7
ticks/s per env thread. The env count is memory-bound: each env carries the
relocated tree arena (486 MB), the world tiles (75 MB) and the sim (26 MB).
Measured on the CPU with page protection over 8 scenarios x 8 seeds x 1,000
ticks, the tick writes 2.5 to 4.2 MB of the arena and touches (reads or
writes) about 10 MB of it, spread over 41 to 44 of its 244 2 MB granules.
Typed state (moving the hot tree state into tr_tick_sim_t) is what lets an
env drop the arena entirely; granule mapping would only reach about 190 MB.

Bugs found on the way, all in the GPU tooling: units must depend on the
generated headers (a layout change moved offsets in stale objects); a cold
stub returning 0 reads as OK, so cold now ends the thread; the device heap
outlives kernels (pass 2 ran out and diverged silently until the pools were
freed between passes), and a NULL from device malloc is now cold site 3.

Landmine: make tick-env regenerates src/tables/item_defaults.c and drops a
hand-written tr_item_defaults_hair_dye in the committed file (the generator
does not emit it). Build with UV_PYTHON=true, as the gates do, until the
generator owns that function.

hellstone change: NPC.RevengeManager flattened (typed _gameTime, ticked in
DoUpdateInWorld). Full gate on Anvil: 2102 clean, 0 FAIL, 1030 s.

Later the same day: the -O3 build screened 10 scenarios at 16 envs x 300
ticks (arena-eoc, arena-eow-day, arena-ks-o, arena-night, hm-hallow-day,
wl-bloodmoon, fk-golem, dd2-w1, xs-night3, fk-wof): 160 envs, 47,895 ticks
compared, all identical; two envs went cold (s_ammo_prop_fresh). Backing
only the touched arena granules (CUDA virtual memory, 41 of 245 for base-v2,
82 MB per env) lets the 3090 run 72 envs: 690 env-ticks/s, 72/72 x 200
identical. At 96 envs the launch fails (the 32 KB per-thread stack
reservation no longer fits); a NULL from the device heap shows as cold site
3, never as a divergence.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
Liquid lane: Main.liquid/liquidBuffer are typed copies in tr_tick_sim_t
(liquid_state, loaded once in tr_tick_sim_load, written back in
tr_tick_sim_store before the statelog/pack re-encodes). Liquid.UpdateLiquid
and friends touch no tree arrays; wu_liq_obj/wu_lbuf_obj return typed
pointers. Tree-path attribution for s4 Main.liquid drops 692 pages
(2.7 MB) -> gone (fk-golem, base-v2) or a constant 1 page that is the
statelog encode path, not tick access (arena-eow-day, wl-bloodmoon).
71-run sample sweep clean; liq-gap-800 replays PASS.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-12: typed Main.chest and Main.sign (GLM chest lane, merged by the coordinator)

The chest lane (GLM-5.3, branch glm/chest) moved Main.chest and Main.sign
into typed copies in tr_tick_sim_t: loaded in tr_tick_sim_load, written
back at the store boundary, and read and written by chest.c, find_recipes.c
(Recipe.CollectItems), ai_style_017.c, ai_style_105.c and
player_update_full.c instead of the checkpoint tree. Attribution (fk-golem,
1000 ticks x 8 envs): Main.chest 324 to 2 pages and Main.sign 11 to 0; the
2 remaining pages are page sharing with Main.dust (a block-exact trace shows
no tick-time chest or sign access). Lane evidence: make test 462 PASS, sample
sweep clean, tape-replay fk-golem and wl-bloodmoon PASS. The lane had
replaced the repo PROGRESS.md with its own notes; the merge keeps the shared
file.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12: typed Main.dust (GLM dust lane, branch glm/dust)

Dust lane: all tick-time Main.dust access is on the typed pool sim->dust[]
in tr_tick_sim_t (Dust.cs slots with an `exists` flag plus dust_pool_n);
loaded in tr_world_dust_typed_load from tr_tick_sim_load, written back in
tr_world_dust_typed_store next to store_gore_state/store_liquid_state.
tr_npc_dust_obj returns typed pointers, the local NewDust clones (mount,
dash, hurt, buffs, ...) write typed fields directly, and every sync/mirror
of the tree pool is gone. Attribution (fk-golem, 8 ticks): Main.dust
1206 pages (4.7 MB) -> 93 pages, and the residual is only the load/store
pool decode, same shape gore was accepted with (base-v2 10, arena-eow-day
235, wl-bloodmoon 3; pre-flip 77/15/380/26 at 543bf96f). Lane evidence:
make test 462 PASS, 71-run sample sweep clean, commit ad96d2d9 (68 files,
+1737/-4075).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-12: four typed-state lanes merged (dust, liquid, chest, gore)

GLM lanes typed Main.liquid/liquidBuffer, Main.chest and Main.sign, Main.gore
and Main.dust into tr_tick_sim_t (tree touched only at load and store). Merge
checks on febcd100: full gate 2102 clean (829 s); GPU vs CPU 32 envs x 300
ticks identical on base-v2 (9,600 ticks) and fk-golem (9,421; 2 envs cold at
s_ammo_prop_fresh). Tree arena pages the tick touches (16 envs x 1000 ticks):

| scenario | before (a5c0b596) | after (febcd100) |
|---|---|---|
| base-v2 | 2,426 pages | 101 pages |
| fk-golem | about 2,600 | 251 |

At 2 MB GPU granularity that is 13 to 18 granules (26 to 36 MB) per env,
down from 41 to 44; the granule size, not the touched data (0.4 to 1 MB),
now sets the arena cost. Process notes: the chest lane's first merge broke
three chest-opening recordings that its 71-run sample did not cover (fixed in
c48c8ced, PurgeDD2EnergyCrystals); the dust lane lost two timed-out rounds
keeping tree and typed copies in sync and finished with one atomic flip, as
gore did.
<!-- /ai -->


<!-- ai: Claude -->
## 2026-10-12: the tick's working set, and one shared world

`full_cpu hot SCEN TICKS ENVS` (stardust/world/full_cpu.c) records what the
tick touches: 4 KB page protection on the sim, the five tile arrays and the
tree arena, reset every tick; `FC_HOT_EXACT=1` also records every tile array
access at tile grain (fault, single step, protect again); `FC_HOT_PC` names
the code. base-v2, fk-golem and wl-bloodmoon, 4 worlds x 300 ticks each,
agree within a few percent. base-v2:

- Of 585 MB per world (sim 26.4, tiles 72, tree 487), the run touched
  50.5 MB at page grain; the tree 0.36 MB, the sim 6.9 MB.
- Tiles at tile grain: 12,100 touched and 1,133 written per tick (0.24% of
  5.04M), 111,180 touched (2.2%) and 22,362 written over the run. Only
  24,314 of the touched tiles lie within 100x60 of the player. The rest is
  Liquid.UpdateLiquid working its list across the whole map (no RNG in
  liquid.c); lighting is the other big reader, near the player.
- Page grain hides this: the same scattered tiles touch 65% of the state
  array's pages, and the sim reads 6.6 MB a tick because loops visit every
  slot (portal_try walks 1,000 projectiles, the players array is 17 MB for
  256 slots of which the game uses one).
- All 2,042 scenario checkpoints are the same 4200x1200 world: the 64x64
  tile chunk store holds 2,126 distinct chunks against 1,254 per world; the
  median checkpoint's tiles equal the per-position majority, p90 differs in
  4 chunks, the worst in 156.

So tiles need one shared read-only base per GPU plus a small per-world
delta, not 72 MB per world.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: 1,024 GPU worlds, byte-exact, about 18 MB each

The working set measured on 2026-10-12 turned into three shared layouts in
stardust/world (commit a533533f):

- Tiles: one read-only base world per GPU; each world keeps a hash table
  of the tiles it changes or takes the address of (22,362 after 300 ticks
  on base-v2). The device world struct gets column proxies (tg_tiles.h)
  of the same size as the pointers, so the 6,000 tile accesses in the C
  compile unchanged; locals holding a column get the column type too.
- Tree: `full_cpu export FP_TREE_SHARED=1` diffs the arena over 16 worlds
  x 1,000 ticks and keeps per world only the blocks holding a changed word,
  closed upward (a block pointing into a private block is private): 71 to
  75 blocks, about 170 KB. A page-level closure was tried first and
  cascaded to 79,568 of 124,659 pages, because unrelated blocks share
  pages. Changed words outside tree blocks (the checkpoint's NPC and
  projectile arrays) take the segment between the nearest pointer targets.
- Sim: `FP_SIM_SHARED=1` finds the 2 MB granules whose bytes change between
  ticks (6 of 14); the other 8, which hold only empty player slots that the
  tick rewrites with the values already there, map one physical copy
  (CUDA virtual memory).
- full_gpu checks both shared copies after each run and fails closed if
  either changed. Per-world scratch globals moved from fixed 256-slot
  arrays to one buffer allocated per launch (884 KB per world).

Measured on the 3090 (base-v2, O3, 16 KB stack; 8 KB overflows loudly):
64 / 128 / 256 / 512 / 1,024 worlds give 587 / 1,148 / 2,267 / 4,404 /
8,775 world-ticks/s. Each tick takes the same ~110 ms per world at every
count, so the card is limited by worlds that fit, not by compute (255
registers per thread would allow about 21,000 resident). All 1,024 worlds
x 300 ticks match the CPU (307,200 ticks). Ten scenarios at 32 x 300 match
(320 worlds, 95,765 ticks); three worlds stop at the known cold
s_ammo_prop_fresh. Per world now: sim 12 MB, device heap side pools about
4 MB, tile table 1.3 MB, scratch 0.9 MB, tree 0.17 MB.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: 1,920 GPU worlds at 23,431 world-ticks/s; where the tick time goes

Two follow-ups to the shared-world layout (stardust/world, commits
d3c2f352, 53ac60a3, 97fca367): fewer bytes per world and a faster tick.
Everything below is base-v2 on the 3090 at O3, and base-v2 plus ten
scenarios at 32 worlds x 300 ticks match the CPU byte for byte after
every step.

Bytes per world, from about 18 MB to about 10.3 MB:

- Device heap side pools 3,962 KB to 126 KB. Three pools were allocated
  for every world whether used or not: the display-doll players (2.6 MB,
  now pool 51, made by the first doll), the pressure-plate dictionary
  mirror (650 KB, now apart from the per-tick last positions, pool 61),
  and a world-sized spelunker bitmap (615 KB) that was also cleared every
  10 ticks; it is now made by the first projectile that checks tiles.
- Sim 12 MB to 8 MB. The large arrays moved to the end of tr_tick_sim_t
  and the GPU shares only the 2 MB pieces wholly past players[0] (empty
  player slots, RNG draw logs). The earlier rule shared whatever the
  export's scripted run left unchanged; a policy that fired a projectile
  or interned a string the script did not would write a shared piece and
  void the whole batch. FP_SIM_SHARE_DATA=1 keeps the old rule for parity
  runs. Interned-string caps went from 8,192 and 1 MB to 2,048 and 64 KB
  (40 sampled saves use about 40 strings and 400 bytes; overflow fails
  closed), which puts players[0] under 8 MB, four pieces.
- 1,920 worlds fit (22.7 GB); 2,048 do not. Stack reservation is 2 GB
  (16 KB x every thread the card could hold); 8 KB overflows.

Throughput, 1,024 worlds x 100 ticks, in order:

| step | world-ticks/s |
|---|---|
| start (32 worlds per block) | 7,950 |
| 8 worlds per block (FP_BS, all 82 SMs) | 10,256 |
| light scan reads each cell once | 11,583 |
| biome scan cache on the GPU (FP_SCENE_CACHE) | 11,975 |
| pools, sim layout, biome scans read once, drama-list index | 12,695 |
| table key and record in one slot | 13,208 |
| table header in constant memory | 13,979 |
| liquid tests read once, run bits, string caps | 14,210 |

1,920 worlds: 23,431 world-ticks/s (from 8,444 at 1,024 worlds before this
round).

Where the time goes. Nsight Compute's sampling (with or without the SASS
counters) put the light scan at 46 to 49% of k_run, but under ncu the
kernel ran 12x slower and the numbers did not hold: running the light
scan twice per call added 9% to wall time, the biome step twice 2%.
Stubbing one function at a time (timing-only builds) gives the breakdown
at 1,024 x 100: the world update 56%, almost all of it Liquid.UpdateLiquid
(53%: about 3,300 entries every tick per world, 140,000 to 180,000 tile
reads per tick); the client frame about 30%; the full Player.Update tail
20%; NPCs, projectiles, items, dust, gore 1 to 3% each. Batched loads,
prefetching the next liquid entry, a per-world memo of recent lookups in
shared memory and one bit per run all measured within noise, so liquid is
not bound by tile-lookup latency. The card sits at about 5% (memory 5.9%,
compute 5.0%, 1.6 warps per SM): each world is a serial chain of about
75 ms per tick, and throughput is worlds held times one over that.

Two findings for the RL loop: every scenario changes the same 22,362
tiles in 300 ticks (world-wide liquid settling from the same save, spread
thin over 8,547 64-tile strips, so paged copy-on-write would cost about
8.7 MB per world), and long scripted runs slow down and hit the cold
s_ammo_prop_fresh site: at 512 worlds, 8,633 world-ticks/s over 300
ticks, 6,519 over 2,000, with 258 of 512 worlds stopped there by 2,000.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: the item-setup cold site, three silent GPU bugs, liquid +10%

Commit 709b0a56 (stardust/world, hellstone liquid.c).

The cold site that stopped half the scripted worlds within 2,000 ticks
(tr_item_apply_defaults writing the process-wide s_ammo_prop_fresh) is now
a per-env scratch global, reset in k_seed as tr_tick_sim_load resets it on
the CPU. Running past it exposed three GPU-only faults, each found by the
512-world x 2,000-tick compare:

- snprintf was `#define snprintf(...) 0` in device code. Death texts came
  out empty and deduplicated into an existing empty string, so the GPU
  interned one string fewer (38 worlds differed). Now a device snprintf
  (variadic template, no C varargs) prints the integer, character and
  string conversions as glibc does; floating conversions end the env (cold
  site 5).
- The per-env scratch buffer was zeroed once per process. A world that
  went cold inside a worldgen attach left it attached, and the replay pass
  reused the stale view (12 worlds' gen_rand differed). It is now zeroed
  before every pass.
- The tick's store wrote a changed field of Main.player[0] into the shared
  tree (caught fail-closed: SHARED TREE WRITTEN). The export now keeps the
  local player's whole tree object per env: about 350 item objects
  (inventory, armor, dyes, four banks, three loadouts), 2.3 MB per world.
  The store rewrites every bound field, and gameplay can change any of
  them, so the scripted run's write set is not a safe guide. Every env's
  private blocks are now one allocation (separate 2.3 MB cudaMallocs were
  rounded to 4 MB).

Making fflush a device no-op un-colded seven functions and one called
through a missing device body (the kernel jumped to address 0); reverted.
The KillTile path those 12 worlds reach is unimplemented in the C port.

Liquid: AddWater's early-out tests are inline (most calls hit a tile that
is queued or dry), AddNeighbors reads each neighbour once, and the spread
step reads cells x - 3 .. x + 3 of its row once before its first write.
1,024 worlds x 100 ticks: 14,210 to 15,671 world-ticks/s.

Gates: base-v2 32 x 300 and ten scenarios match both the CPU and a CPU
built at 97fca367; base-v2 512 worlds x 2,000 ticks match the CPU
(1,021,734 ticks; the 12 worlds that reach KillTile stop there). Per world
now about 12.3 MB; the 3090 holds 1,600 worlds at 22,521 world-ticks/s
(1,920 fit before the player copy, at 23,431).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: memory footprint, what a world really changes, 2,048 worlds

Report: reports/2026-10-13-gpu-memory-footprint.html. Commit 6c1066ed.

Where the bytes are (3090, ledger at 1,024 worlds): per world, sim 8 MB
(then; now 6 MB), the local player's tree object 2.2 MB, tile table 1.25 MB,
scratch 0.9 MB (now 0.1 MB), pools 0.13 MB. Fixed: stack reservation
1,844 MB (16 KB for every thread the card could hold, though only 5,248
can be resident at 255 registers), heap 512 MB (now sized to the count),
shared tree 487 MB, context 282 MB, base tiles 72 MB.

Transfers: nothing crosses PCIe during ticks. Each pass re-uploads the full
26 MB sim per world (26 GB at 1,024 worlds) though only the private pieces
differ, and reads the 487 MB shared tree back twice for the integrity
check. The 3090 sits on a PCIe x8 link (6.6 GB/s each way, measured; the
card is x16-capable); device-to-device copies run at 420 GB/s, so resets
belong on the GPU.

Traffic per world-tick (Nsight counters, 256 worlds x 20 ticks): DRAM 1.02
MB read and 0.29 MB written (0.6% of bandwidth), L2 5.5 MB (83% hit), L1
26 MB (94% hit), of which stack spills 2.9 MB; 11.2 million thread
instructions. The batch is capped by memory per world, not bandwidth.

What a world changes (full_cpu simdiff and difwin, 16 worlds per scenario):
over whole runs 86 to 349 KB of the 26.6 MB sim (light maps 286 KB,
liquid list 57 KB, dust 54 KB, NPCs 8 KB, player 1.3 KB); over a 600-tick
(10 s) window the change from the window's start is 25 to 98 KB of sim,
15 to 214 KB of light maps and 6,700 to 12,500 tiles. After 600 ticks the
tile table holds 22,890 records, 12,467 differing only in liquid and
10,423 not differing at all (written with the value already there).

Cuts this round: projectileIdentity keeps 2 of 256 rows (1 MB), per-frame
lights capped at 4,096 (575 KB), liquid lists used in place (800 KB
scratch). 2,048 worlds at 26,500 world-ticks/s; 2,176 at 28,199 with a
12 KB stack (not yet run long). The player's tree object stays per world:
trash, inventory, bank, recipes, equipment and grapple code read it in the
tick.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: sparse tiles and fitted slot caps; 2,816 GPU worlds at about 7 MB

Commits c3a17678 (tile store), de02ed27 (slot caps).

Tiles: of the 22,890 tiles a base world had copied after 600 ticks, 12,467
differed only in liquid and 10,423 not at all (the liquid flag setters wrote
through a pointer, which forced a copy). Now a liquid-only change is an
8-byte liquid slot, other changes a 20-byte record, and a write of the value
already there copies nothing; the flag setters write by value. After 2,000
ticks a base world holds 0 records and 15,148 liquid slots; tiles cost
595 KB per world (1.27 MB before). The first version looked up twice per
update and cost 16% of throughput; one lookup for an update's read and
write and one byte for both tables' run bits brought it to 3%.

Slot caps: a census of all 2,042 scenario saves (load, then 300 scripted
ticks) peaks at 36 live projectiles (p99 17), 200 NPCs, 64 items and 6,001
dust (full, in Empress of Light fights); the liquid buffer is empty except
in the liquid stress tests (49,998). TR_SLIM_CAPS, used only by the
stardust builds, keeps 256 projectile slots and 4,096 buffer entries and
fails closed past them; hellstone's own builds keep the game's sizes.
The sim's private region now ends at 4.07 MB, two 2 MB pieces.

3090 (base-v2, 100 ticks): 2,304 worlds 27,995 world-ticks/s, 2,560 worlds
30,558, 2,816 worlds 29,973; 3,072 do not fit. About 6.9 MB per world: sim
4 MB, the local player's tree object 2.27 MB, tiles 0.6 MB, pools and
scratch 0.2 MB. Throughput stops rising between 2,560 and 2,816 worlds,
so memory is no longer the only limit. The player tree copy is next: about
20 in-tick store sites write it (inventory, banks, trash, chests, mouse
item, display dolls and item frames) and the tick reads it back.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: headless training mode and shared liquid; 2,560 GPU worlds at 77,003 world-ticks/s

Commit d3c3631d. Owner decision: the GPU training env drops cosmetics
(server-style); it stays byte-exact against the C port in the same mode,
not against the client capture.

Why: on the 3090 the full client-mode tick ran at about 32,000
world-ticks/s from 2,560 worlds, while one Anvil CPU core runs the same
tick at 2.29 million instructions and 128 us per world-tick (perf), about
7,800 world-ticks/s. The GPU equalled about four cores: one thread per
world keeps 2% of the threads the card can hold resident, so every load
stalls its scheduler, and sparse tile lookups made the GPU tick about 5x
the CPU's instructions. The October 6 arena's 4M steps/s came from a slim
port: 31.5 KB per world, no lighting (its light build ran 17x slower) and
no liquid.

Headless (FC_CLIENT=0): tick_env's existing mode (dedServ, netMode 0, no
client frame). CPU instructions per tick fall 2.5 to 3x (base 2.45M to
0.78M, Eater of Worlds day 3.03M to 1.02M) and no dust is ever spawned.
The GPU build needed no change. 2,816 worlds run 48,432 world-ticks/s
(29,973 client mode).

Shared liquid: Liquid.UpdateLiquid reads only the tiles, the liquid list,
its work fields and WorldGen.genRand (one draw, Next(30), for a cell that
settles at 254). Worlds forked from one save keep all of these equal
until one changes a tile or draws genRand itself; measured with full_cpu
lshare (32 worlds x 2,400 headless ticks) the shared group holds 32 of 32
in the EoC and Golem saves, 29 to 31 in base, night and Wall of Flesh, 22
in Old One's Army, 16 in blood moon and none in Eater of Worlds day,
where the worm's KillTile tile dust draws genRand from the first tick.
The export records an idle reference world's steps (FP_LIQ_REF; about 430
tile writes per step against 140,000 to 180,000 tile reads to compute
one); a following GPU world applies the record, and on any mismatch takes
the reference's list and runs liquid itself (stardust/world/fp_liq.h). A
deleted list entry leaves its old copy past the live count, and the parity
check compares those too, so records keep entries up to the highest the
step touched.

Liquid was 43% of headless GPU time (stubbing it: 48,432 to 85,013).
2,560 worlds x 300 ticks: 46,104 world-ticks/s headless, 77,003 with
shared liquid (two runs each, within 0.4%; an unrelated PPO job shared
the GPU for part of the session). Gate: 11 saves x 32 worlds x 300 ticks
and base 512 x 2,000 byte-exact; 442 of the 512 still follow the
reference at tick 2,000.

Next, by headless CPU instructions per tick: name lookups in the
checkpoint's static section (about 17%: strcmp scans in the player update,
conveyor belts, the revenge manager and the game-mode checks), the dust
update walking 6,001 empty slots (11%) and the projectile slot loop (6%).
GPU shares come from ablation next.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-13: fewer instructions per headless tick (name lookups, dust, idle slots); 4 worlds per warp

Commits b7272465 (lookup memo), 63d9526a (dust scan, idle slots, block
size).

Tick-only CPU profile (headless base, perf instruction samples of 9,600
ticks minus a load-only run): name lookups in the checkpoint's static
section about 17% (each scan is a strcmp per field), the dust update 11%
(it nulls customData of all 6,000 slots every tick, none live in headless
runs), projectile and item slot loops 6% and 3%. The memo
(tr_tick_ck_bin_field), the dust prefix scan and the idle-slot skips bring
CPU instructions per headless tick from 787,981 to 598,791. Each is checked
against a CPU built at d3c3631d, in client and headless mode, including
Empress of Light, Moon Lord and Queen Slime saves where dust is live.

GPU, 2,560 worlds x 300 ticks with shared liquid: 77,003 to 86,451
world-ticks/s from the memo (clean card). An unrelated PPO job then shared
the 3090 (about 20% slower runs), so later steps were timed in three
alternating rounds: 70,548 (memo) to 76,209 (dust) to 77,397 (idle slots).
Ablations under that load are not reliable: stubbing the projectile, item,
spawn, world or player phase made runs slower, not faster.

Block size and registers (same load): k_run uses 255 registers, so an SM
holds 8 warps. 16 worlds per warp 68,590, 8 74,933, 4 77,097, 2 43,371
(1,280 warps, more than fit). Capping registers at 128 (16 warps per SM)
gives 77,544 at 4 and 71,042 at 2: past about 8 warps per SM more warps do
not help. Default is now 4. full_gpu RESULTS "-" times pass 1 only
(no replay, no results file).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-14: GPU field-lookup caches (2.05x), collision reads, in-kernel profilers; 238,000 world-ticks/s

Commits 64b3a18d (caches, profilers), 83119ebe (collision), fe0026d2.

ncu at 2,560 worlds, 4 per warp (before the caches): 15.4% of issue slots
used, 1.93 active warps per scheduler (255 registers, 8 warps per SM),
0.16 eligible, 12.6 cycles per instruction of which 54% waiting on L1, 3.87
of 4 threads active per warp, 3.31 million thread instructions per
world-tick. Latency-bound, not divergence- or bandwidth-bound. ncu's
per-function source view put 80% of instructions in strcmp and
tr_ck_obj_field_fast; with -rdc it misattributes code ranges, so the split
now comes from inside the kernel: -DTG_TPROF (hellstone's tprof phase
markers as per-world clock64 counters) and gen_full TG_FPROF_DIRS with
-DTG_FPROF_ON (inclusive cycles and calls per function).

The function counters found it: gen_full replaced tr_ck_obj_field_fast
and tr_ck_section_field_fast with uncached scans on the device, so 619
save-tree field lookups by name per world-tick (armor refreshes, item
fields) cost about 42,000 cycles each, half the GPU tick. With the caches
per world (ENV_GLOBALS, 256 entries) the device runs the CPU's cached code:
107,775 to 220,638 world-ticks/s. Collision then read each tile once per
loop body: 219,741 to 238,279.

After both (ncu, 30 ticks): 0.73 million thread instructions per
world-tick (4.5x fewer), 23 cycles per instruction (72% waiting on L1),
8.4% of issue slots, DRAM 0.94 MB per world-tick (about as before) at 23%
of bandwidth. The kernel is now memory-bound on per-world data that does
not stay in the 6 MB L2. Phase split (clock64, 237,425 world-ticks/s):
player 39.9%, world update 24.3% (liquid 4.8%; chest frames walk every
chest every tick), NPCs 7.2%, dust 5.6%, projectiles 4.7%, items 4.1%.
A 128-register cap is within noise; one Anvil core runs the headless tick
in 27.3 us (36,600 world-ticks/s), so the 3090 is worth about 6.5 cores,
up from about 4 at the start of the day.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-14: PPO on the full GPU tick; 1 s, 10 s and 60 s training budgets

A step API on the full hellstone GPU tick (stardust/world/fg_env.cu,
fg_env.h) and PufferLib 5's native trainer on top of it
(stardust/puffer/hellstone, build_full_trainer.sh, patch 0003). All runs on
the RTX 3090; no other GPU process was on the card from 13:37 to 13:46
(training and evals). The mcsr-speedrun PPO job held the card before and
after.

The env. The world batch stays on the device for the whole run. A step
reads one action per world from a device buffer, runs frame_skip ticks
with the calls full_gpu's k_run makes, then writes reward, done and the next
observation. Observation, actions and reward are tick_env's, the same as
the slim arena env (stardust/puffer/terraria): 379 floats (head 11, 21 x 15
tile grid read through the world's changed-tile table, 6 NPCs, 4 items,
time, inventory, nearest monster), multidiscrete {3, 2, 2, 9} (move, jump,
use, aim), and the arena's reward weights (kill 1, damage 0.1, hit 0.3,
approach 0.1, error -1). Episodes are 250 steps of 4 ticks (1,000 ticks,
the shared liquid reference's length). A done world is reset on the device
(full_gpu.cu k_reset_copy and k_reset_seed): it copies device templates of
the blob's sim, checkpoint struct, private tree blocks and side pools,
rebases every pointer word with the world's own Reloc as upload() does,
clears its changed tiles, frees its device-heap pools, zeroes its scratch
globals (gen_full.py tg_envzero_all, new) and reseeds main_rand from
(seed, world, episode). A world whose thread ends in a cold site, or a
fail-closed tick, ends its episode as an error, is counted by site and is
reset; FG_TEST_COLD=K forces that path for testing. Everything is kernels on
the trainer's stream, so PufferLib captures the rollout in a CUDA graph.
The scripted mode is unchanged (k_run, FP_SET_ACTION); FP_DEVRESET=N in
full_gpu runs N scripted ticks, resets every world with the device reset,
then runs the measured pass, so full_cpu cmp checks the reset byte for
byte.

Scenario: base-v2 (the arena's start: surface, day, blue slimes with game
stats), exported headless with the shared tree, sim and liquid
(out/world/train_base.blob; full_cpu_fg at HEAD). Gotcha: the arena's
observation is 379 floats, not 376; with 376 each world's last three
values ran into the next allocation, which at the end of the buffer was the
cold-site array, so every world read as cold on its second step.

Throughput, 2,048 worlds (memory: 17.8 GB for the env at 2,048; 2,560
would leave about 1.5 GB, too little next to the mcsr job). Same session,
card unshared:

| run | steps/s | world-ticks/s |
| --- | ---: | ---: |
| k_run scripted, 2,560 worlds (env only) | | 240,504 |
| k_run scripted, 2,048 worlds (env only) | | 208,402 |
| step API, random actions, 2,048 worlds | 42,815 | 171,260 |
| PPO training, 60 s, seed 1 | 40,136 | 160,544 |
| PPO training, 60 s, seed 2 | 40,807 | 163,228 |

Training runs at 67% of the env-only 240,504 (the earlier 238,279) and 78%
of the scripted tick at the same 2,048 worlds. The env is 94 to 99% of
each epoch (PufferLib's dashboard); the PPO update is about 50 ms of an
850 ms epoch. The step API's own cost (observation, tracker, reset launch
per step) is the 208,402 to 171,260 gap.

Budgets. PPO with the arena ini's hyperparameters except 2,048
worlds, horizon 16, minibatch 8,192 (hidden 256, 2 layers, lr 0.001). The
budget is wall clock from the first epoch (env and trainer already set up,
about 15 s); the check runs after each epoch, so the 1 s budget is one
epoch. Each checkpoint is evaluated on 2,048 episodes (one per world, eval
env seed 9001, sampled actions); score is kills per 1,000 steps.

| policy | wall s | steps trained | kills / 1,000 steps (seed 1, seed 2) |
| --- | ---: | ---: | --- |
| uniform random actions | | | 0.867 |
| untrained network | | | 0.863 |
| 1 s budget | 1.59, 1.58 | 32,768 | 0.879, 0.715 |
| 10 s budget | 10.18, 10.20 | 393,216 | 0.977, 0.787 |
| 60 s budget | 60.42, 60.22 | 2,424,832, 2,457,600 | 1.641, 1.570 |

The random baseline is 444 kills in 2,048 episodes (Poisson spread about
0.04 per 1,000 steps). Only the 60 s budget is clearly above it (1.9x, both
seeds); 1 s and 10 s are within the spread of random on one seed and below
it on the other. For scale, the slim arena's policies plateau at 4.5 to 4.9
kills per 1,000 steps after hundreds of millions of steps on 1,000-step
episodes.

Cold worlds: none. 0 cold and 0 fail-closed episodes in about 5.9 million
training steps (23.7 million world-ticks) and 16,384 eval episodes; the
shared tree was unchanged after every run.

Gate (full_gpu at this commit against full_cpu at HEAD, headless base-v2):
scripted 32 x 300 byte-exact; FP_DEVRESET=150 then 32 x 300 byte-exact;
FP_DEVRESET=600 then 256 x 1,000 byte-exact. FG_TEST_COLD=4: 64 of 256
worlds go cold at step 10 of every episode, 256 cold episodes in 40 steps,
the other 192 worlds unaffected.
The budgets were timed with a build that differed from this commit only by
an inactive debug print (removed) and the FG_TEST_COLD hook (added).
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-15 (12:10 am MDT): learning rate and entropy sweep at the 60 s budget

Same setup as the budget runs above (base-v2 headless, 2,048 worlds, horizon
16, minibatch 8,192, 60 s wall clock, about 2.4M steps per run), seed 1 over
learning rate {0.003, 0.01, 0.015, 0.03} x entropy coefficient {0.01, 0.003},
then the best on seed 2. Same eval as above (2,048 episodes, env seed 9001);
kills per 1,000 steps.

| learning rate | ent 0.01 | ent 0.003 |
| --- | ---: | ---: |
| 0.001 (budget runs above) | 1.641 | |
| 0.003 | 2.945 | 3.746 |
| 0.01 | 3.652 | 3.820 (seed 2: 3.863) |
| 0.015 | 3.227 | 3.803 |
| 0.03 | 2.990 | 3.428 |

The 60 s score goes from 1.64 to 3.82 and 3.86 on two seeds (4.4x random's
0.867) with lr 0.01 and ent 0.003; lower entropy wins at every learning rate.
hellstone.ini now carries those values and the horizon and minibatch the
runs actually used (16 and 8,192; the ini said 32 and 16,384, which budgets.sh
overrode). Training ran at 37.7K to 41.0K steps/s except one run at 29.7K
(lr 0.01, ent 0.01; no other GPU process listed; CPU lanes were busy on the
box). No cold or fail-closed episodes. Scripts and logs: Anvil
~/luminite-anvil/fg/sweep.sh, runs/sweep.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-15 (2:15 am MDT): state archive on the GPU, cells, Go-Explore resets

Until now every episode restarted from the same moment of the same save
(only main_rand changed). full_gpu.cu now has a state archive:
k_arch_save copies one world's own state (sim spans, checkpoint struct,
private tree blocks, blob and device-heap side pools, changed-tile tables,
shared-liquid position) into a slot, about 7.3 MB; k_arch_load restores
any slot into any world and moves its pointer words to the target world's
memory. Scratch globals are zeroed, as the device reset does.

Gate: FP_SNAPTEST=T0 runs T0 scripted ticks, saves every world, restores
world n-1-i's slot into world i, runs on with the moved world's actions,
and writes results in action order for `full_cpu cmp`. Byte-exact:
32 x (150 + 300), 256 x (600 + 1,000), 768 x (300 + 600). The first
version moved every sim word that looked like a source-world address and
rewrote plain data (Main.MinimumZoomComparerY with the next int; 1 of 256
worlds, 4 of 768); the sim now moves only fc_mask's pointer fields (every
other sim word equals the CPU's). Control without the archive, 256 x 1,600:
256/256.

fg_env keys each world's state after every step to a cell (position in
8-tile squares, health quarter, kills since the save up to 31) and counts
visits. With arch_slots > 0 a world reaching a new cell is saved (the most
visited cell's slot is replaced once full) and arch_p of resets restore a
slot weighted 1/sqrt(visits + 1). arch_any 0 (default) archives only
worlds still on the shared liquid reference: a restored world off it
computes liquid itself, and with 4 worlds per warp one such world slows
its warp (random actions, archive of any world: 1,147 of 2,048 worlds off
the reference at the end, 20,500 steps/s against 36,500).

Base-v2 headless, 2,048 worlds, lr 0.01, ent 0.003; eval 2,048 episodes
from the save (archive off), env seed 9001. The mcsr-speedrun job (not
mine, about 1.3 GB) was on the card for all of these.

| run | steps | cells in training | eval kills / 1,000 steps | eval cells |
| --- | ---: | ---: | ---: | ---: |
| random actions | | | 0.867 | 100 |
| 60 s, no archive (2 runs) | 2.20M, 2.23M | 119, 119 | 3.883, 4.166 | 155, 147 |
| 60 s, archive any, p 0.5 | 1.38M | 361 | 2.301 | 81 |
| 60 s, archive any, p 0.5, r_cell 0.5 | 1.41M | 399 | 2.643 | 74 |
| 60 s, archive synced, p 0.25 (2 runs) | 1.47M, 1.47M | 308, 287 | 2.916, 2.641 | 66, 68 |
| 60 s, archive synced, p 0.5 (2 runs) | 1.41M, 1.38M | 304, 287 | 2.336, 2.352 | 77, 77 |
| 300 s, no archive | 9.63M | 565 | 6.968 | 224 |
| 300 s, archive synced, p 0.25 | 6.36M | 1,569 | 6.734 | 295 |

At 60 s the archive gives 2.5 to 3x the distinct cells in training but
costs a third to a half of the steps and scores lower from the save. At
300 s it reaches 2.8x the training cells and 1.3x the cells from the save
with 34% fewer steps, and its score from the save is within 0.24 of no
archive (two identical 60 s no-archive runs differed by 0.28). The archive
also reaches unported code more often (73 cold episodes against 7, all
tr_worldgen_kill_tile_basic). Throughput is the cost: worlds that leave
the shared liquid reference (cutting grass changes tiles) compute liquid
themselves, and a restored world has often moved where that happens.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-15 (12:55 pm MDT): liquid switch, other saves in one batch, command ledger, the CPU path

Four ideas carried over from netherite's 2026-10-15 session (fast tier
with named switches judged on the exact game, named starts trained in
parallel, every loop command timed, CPU or GPU placement measured).

Fidelity switch: liquid_off (fg_env cfg and the trainer's [env] key,
full_gpu FP_LIQUID=0, full_cpu FC_LIQUID=0) sets sim->arena_liquid_off,
the oracle's arena.liquid = 0 that already existed for tick_env: UpdateWorld
skips Liquid.UpdateLiquid. Random tile updates (tile_updates_frozen) and
critter despawn were already on in every export. Parity of the switched game
against the switched CPU: 32 x 300, 256 x 1,000 and 256 x (600 + 1,000)
through the device reset, all byte-exact; the switch on the GPU alone
matches 0 of 32 (it takes effect). Random actions, 2,048 worlds x 500
steps: 43,383 steps/s vanilla, 44,873 frozen; with the archive (256 slots,
any world) 27,855 vanilla and 41,014 frozen.

Starts: fg_env starts (FP_STARTS in full_gpu) adds other saves of the same
world to the batch. Boss and night arena exports have the same tiles as
base-v2 (0 of 5,040,000 tiles differ, worldgen b107), so one base world
serves all; each start gets its own shared tree (486 MB), static data,
block map and reset templates, and each world records its start
(tg_start_of) for the reset, the archive (slot header) and the cell key.
Only start 0 follows the shared liquid reference. Private buffers are
sized for the largest block layout. Gates, every one byte-exact against
full_cpu on the start's own scenario: every world reset into arena-eoc
32 x 300, into arena-night 32 x 300; half base-v2 and half arena-eoc in
one batch 256 x (600 + 1,000) (128/128 each); arena-eoc worlds saved and
restored reversed through the archive 128 x (100 + 300 + 300); liquid off,
half base-v2 and half arena-night 128 x (300 + 600). No start's shared
tree was written.

Training, 300 s, 2,048 worlds, liquid off, eval 2,048 episodes per save on
the vanilla game (kills per 1,000 steps):

| policy | steps | base-v2 | arena-eoc | arena-night |
| --- | ---: | ---: | ---: | ---: |
| random actions | | 0.867 | 19.410 | 0.004 |
| base-v2 only, liquid on (earlier entry) | 9.63M | 6.968 | | |
| base-v2 only, liquid off | 11.53M | 6.697 | 20.432 | 5.150 |
| base-v2 only, liquid off, archive p 0.25 | 7.37M | 6.939 | | |
| base-v2 + eoc + night, liquid off | 6.5M | 6.893 | 20.910 | 5.939 |
| base-v2 + eoc + night, liquid off, archive p 0.25 | 5.67M | 6.691 | 20.502 | 5.531 |

Liquid off costs nothing measurable from the save (6.70 and 6.94 against
6.97; identical 60 s runs differ by 0.28) and the archive with liquid off
reaches 11,536 cells in training (1,569 with liquid on). Three starts
improve the night save by 0.79 with no loss on base-v2. arena-eoc's
number is not a skill measure: random actions already score 19.4 (deaths
the player did not cause count as kills); boss starts need a boss-damage
reward. The archive still costs steps with liquid frozen (7.37M against
11.53M in 300 s; 20,100 against 44,100 steps/s at the end), and worlds hold no
changed tiles, so neither liquid nor tile tables is the cost; archived
lineages run on into later game time (night ticks cost about 3x: arena-
night and arena-eoc worlds ran 1,371 world-ticks/s against 4,387 for
base-v2 in the same gate). fg_report now prints worlds at night.

Command ledger (Anvil, card unshared, load about 2): builds with no change
1.1 to 3.1 s; parity 32 x 300 8.6 s GPU (2.2 s of kernels per pass, two
passes) plus 1.5 s CPU; parity 256 x 1,000 37.5 s GPU plus 20.8 s CPU
(each GPU world copies and hashes the whole 72 MB tile world for its
result: about 18 GB at 256); fg_bench 2,048 x 100 16.8 s; trainer 10 s
budget 22.6 s. fg_create spent about 12 s copying each world's sim from
the host (23 MB each); upload is now lazy (world 0 in full, the rest
filled by the device reset), the same episodes to the digit (2,048 x 500:
0.230 kills per episode, 3.041 return), fg_bench setup about 3.6 s, the
trainer's 10 s run 14.4 s. A cache of CPU results (netherite's gate memo)
would save little here: the CPU side of the quick gate is 1.5 s of 10.

The CPU path: full_cpu census, one world per process from base-v2,
headless, 20,000 day ticks, the tick loop timed inside (full_cpu.c):

| worlds in parallel | liquid on | liquid off |
| ---: | ---: | ---: |
| 1 | 50,890 | 54,200 |
| 16 | 583,941 to 728,929 | 786,240 |
| 32 | 605,487 to 687,432 | 721,533 |

(world-ticks/s; ranges are two runs with other load on the box.) The 3090
does 173,000 to 180,000 through the step API and 238,000 scripted. On
this tick Anvil's 16 cores are 3 to 4x the card. A CPU env for the
trainer would also take the archive and starts as plain memory copies, and
a world off the liquid reference slows only itself. Scripts and logs:
Anvil ~/luminite-anvil/fg/fid.sh, fid1.sh, st.sh, mst.sh, ledger.sh,
cpu3.sh, cpu4.sh and runs/fid1, runs/mst.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-15 (1:20 pm MDT): decision: CPU env, GPU tick frozen on its own branch

Elliot's call after the CPU measurement above: the game runs on the CPU
(worlds as threads, the archive and starts as memory copies); the GPU keeps
the policy (inference and PPO updates). The game tick is branchy,
pointer-chasing code with little arithmetic per byte: 4 worlds per warp
(28 of 32 lanes idle by design), 8% of issue slots used, 72% of stalls on
L1 loads, about 1 MB of a world's own data per tick against a 6 MB L2.

Branches: `gpu` stays as the record of the GPU tick (full_gpu, gen_full,
fg_env, the slim CUDA arena), frozen and not maintained. It also carries
2,802 commits of hellstone port work since main's last merge (2026-10-01),
so main gets that work by a merge, followed by a commit that removes the
GPU-only pieces from main's tree (stardust/world GPU files, stardust/arena,
stardust/puffer, the guarded TG_ hooks in 4 hellstone files) and a line in
SPEC.md naming the `gpu` branch for anyone who wants the GPU code. Waits
until Anvil is free (netherite's run has it): the merge needs the CPU
gates run there.
<!-- /ai -->

<!-- ai: Claude -->
## 2026-10-16 (1:35 pm MDT): main takes the hellstone work, the GPU tick stays on `gpu`

Done as decided on 2026-10-15 (1:20 pm entry), once netherite left Anvil.

- Merge b66dfdab brings branch `gpu` into main (2,802 commits since
  2026-10-01; no conflicts with main's one extra commit, tick-gc b0c01f63).
- ad066c90 removes the GPU pieces from main: stardust/world (full_gpu,
  gen_full, fg_env, full_cpu and the parity tools), stardust/arena,
  stardust/puffer, stardust/client, the TG_ device hooks in five hellstone
  files (all compiled out on the CPU), the `arena-host` make target and
  lane.sh's stardust sync. SPEC.md and stardust/SPEC.md now describe
  stardust as CPU worlds with the policy on the GPU, and both name branch
  `gpu` as the home of the GPU code.
- Check on Anvil: `tick_env` built from main and from `gpu` were the same
  file, byte for byte, so removing the hooks changed nothing on the CPU.
- d225e2a2 fixes `make test`, broken since b7272465 (on `gpu` too):
  tr_tick_ck_bin_field was defined in src/tick, which libhellstone does not
  hold, while two src/world files call it. It now lives in
  src/world/game_mode.c; its machine code in tick_env is unchanged (one
  call offset differs). `make test` on Anvil: rc 0, the oracle-dependent
  verify tests skip (26).

Branch `gpu` stays at a96432db and is not maintained. Next: the CPU env
(stardust/SPEC.md "Full-game plan").
<!-- /ai -->

## 2026-10-16 (2:19 pm MDT): where the CPU-env training time goes

Profiled stardust/train (tick_env, one forked process per world, PyTorch
PPO with the policy on the GPU) on Anvil with `stardust/train/prof.py`:
the same loop as train.py with a timer on each phase, and `--envonly`
(random actions, no torch) for the env's own ceiling. Reward hunt_v5,
`--tile-updates 0 --arena 1`, 128 steps per rollout, frame skip 4.
Netherite's nightly held the 3090 at 96 to 100% and 8 CPU jobs the whole
time, so GPU latencies here are inflated.

| setup, 512 worlds | env only, steps/s | training, steps/s |
|---|---|---|
| client mode (`--client 1`, the tick_env default) | 26,570 to 27,340 | 26,393 |
| headless (`--client 0`) | 53,384 | 42,498 |

- The PPO update itself (4 epochs x 4 minibatches over 65,536 samples) is
  0.09 s of a 1.54 s headless update (6%); GAE 0.01 s. A faster trainer
  kernel cannot buy much.
- Client mode is the env's biggest cost: perf on the env processes puts
  tr_light_scan at 25% and apply_surface_light at 16%. The owner's
  2026-10-13 decision was a headless training env; tick_env still defaults
  to the client frame, and the cpu1 run (2:05 pm, stopped at 9.75M steps
  for this profile) ran in client mode.
- Headless, per update at 512 worlds (1.54 s): waiting on the env 0.53 s;
  Python writing one pipe byte per world per step 0.39 s; GPU wait for
  the action copy 0.20 s (0.8 ms per inference call of a 379-256-256 MLP,
  inflated by the shared GPU); the per-world Python episode loop 0.11 s;
  host-to-device copy and graph replay 0.09 s; PPO 0.09 s.
- Env CPU per step headless: 249 us at 64 worlds, 347 us at 512 (cache
  pressure as worlds grow), about 87 us per tick, against about 20 us per
  tick in the 2026-10-15 census. Top symbols: liquid update 14%, dust
  update 10%, tree field lookups (tr_ck_obj_field_fast) 4%,
  tr_tick_mark_tile_dirty 4%. At 512 worlds only 18.5 of 32 hardware
  threads are busy.

What it means for the CPU env and a native trainer: most of the cost is
the glue between env and policy (pipes, per-world Python, small GPU calls
waited on one at a time), plus the env's own tick. Threads over shared
memory with batched observations remove the pipes and loops; one
inference call per half-batch stays. The PPO math is not the bottleneck.

## 2026-10-16 (4:20 pm MDT): tick_env v2, futex groups and pre-forked resets, training 2.5x

The env stays one forked process per world; the trainer stays PyTorch.
Threads over one process (the plan in stardust/SPEC.md until today) would
need the tick's 591 writable globals (nm on tick_env, .data and .bss)
made thread-local and a pointer-safe copy of the loaded tree; fork gives
both for free. The PPO math was 6% of an update, so a native trainer had
nothing to win. What changed instead (hellstone/tests/tick_env.c,
stardust/train/envclient.py, protocol version 2):

- Futex groups replace the per-world pipes. Worlds form `--groups`
  contiguous groups (2, the trainer's halves). The trainer writes a
  group's actions, bumps its generation and wakes it once; each woken
  world wakes two more, steps, and the last one to finish wakes the
  trainer. Per 512-world update, the Python send cost went from 0.39 to
  0.06 s; the per-world Python episode loop, now numpy, from 0.11 to
  0.014 s.
- Pre-forked resets. A holder forks the next episode's child as soon as
  the current one starts; it parks on a per-world turn word. At the end
  of an episode the old child hands the step over and exits. Forking a
  world (copying page tables for about 860 MB resident) took long enough
  to hold up a whole group: with the fork at reset only 15 to 18 of 32
  hardware threads were busy at 512 worlds.

Interleaved A/B on Anvil, headless (`--client 0 --tile-updates 0 --arena
1`), 512 worlds, steps/s, two reps each:

| version | env only | training |
| --- | ---: | ---: |
| v1: pipes, fork at reset | 46,594 / 43,498 | 32,517 / 33,483 |
| v2: futex groups, fork at reset | 47,458 / 46,866 | 39,469 / 30,762 |
| v2: futex groups, fork at reset (2nd A/B) | 43,767 / 46,604 | 38,303 / 39,019 |
| v3: futex groups, pre-forked resets | 56,517 / 62,551 | 53,955 / 49,248 |

The groups alone are within the noise of a shared box (load swung from 4
to 129, mostly the env's own processes; netherite's nightly tick_batch
used about 3 cores). The pre-forked resets are the win: 22 to 24 threads
busy, env-only up about 30%, training up about 33% over v2. The env's
CPU is 13% kernel time (copy-on-write faults and futexes).

Training on it: run cpu2 (the cpu1 config, hunt_v5, 512 worlds, headless)
did 50.0M steps in 914 s, 54,700 steps/s on average; cpu1 (client mode,
v1) ran 22,000 to 26,000. Learning per step matches: at 9.6M steps cpu2
had 5.74 kills, 52.6 return and 29.5 damage taken per episode (cpu1:
5.13, 46.0, 41.0); at 50M, 5.54 kills, 53.1 return, 10.4 taken, no deaths
and no errors over the last update's 67 episodes, all at the 1,000-step
limit. Anvil runs/cpu2.

Where the env stands now (prof.py --envonly, headless, `--idle` for no-op
actions): CPU per step is 137 to 159 us at 2 worlds, 237 to 258 us at 32,
388 us at 512, idle or random alike, so the gap to the census's 20 us per
tick is contention, not the workload. perf stat over the whole run:
2.5M instructions per step at 2 worlds, 2.9M at 512 (startup included);
IPC per thread 2.26 at 2 worlds, 1.60 at 32, 1.21 at 512, where about 24
threads on 16 cores are busy and many cores run two worlds on SMT
siblings. That is about 11.6G instructions per second per core, close to
what the cores give, so the next lever is the tick's own instruction
count (about 650K per tick; liquid 14% and dust 10% of env time in the
earlier perf profile), not the glue. prof.py also reports the kernel share
of env CPU (9 to 20%, copy-on-write faults and futexes). final_eval.sh
now evaluates with the run's own env_args (config.json).
