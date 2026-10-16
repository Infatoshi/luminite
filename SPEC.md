# luminite

Luminite is a native Terraria decompile, replay, port, and training stack.
The decompiled C# game (tModLoader pipeline against a locally owned Steam
install) is the oracle. Hellstone is the playable C engine. Stardust is the
batched simulation and policy trainer. Verify compares native results with
the oracle. Structural sibling of netherite (Minecraft 1.11.2); same
contracts, different game.

This file defines the target product. Old code does not extend this contract.

## Completion goal

Luminite is complete when one native deterministic single-player Terraria
1.4.4.9 runtime can start from a seed or a canonical checkpoint, run all
gameplay state, replay oracle action tapes, load the same policy artifact as
the oracle, and run <!-- ai: Claude -->batched CPU environments<!-- /ai --> with exact state parity.

The completed simulation includes all 107 world-generation passes, the local
player, every vanilla NPC and boss, projectiles, dropped items, liquids, tile
changes, combat, inventories, equipment, buffs, clocks, weather, invasions,
events, chests, signs, tile entities, wiring, crafting, shops, housing,
fishing, quests, and Journey systems. These systems can enter in staged scope
versions. An unsupported active system fails closed until its parity gate is
complete.

The product also includes the exact checkpoint, replay tape, observation,
action, reward, termination, and policy ABI. <!-- ai: Claude -->Hellstone CPU, Stardust CPU,
and the oracle<!-- /ai --> must produce the same committed state. Asset
metadata required by simulation is part of this goal. A local renderer,
input shell, and audio shell can follow tick parity. They must not change the
verified simulation.

The completion goal excludes multiplayer, PvP, network packets, public
servers, matchmaking, platform services, tModLoader mods and hooks, retail
menus, account flows, native Terraria save compatibility, and redistribution
of game source or assets.

## Product layout

| Path | Owner |
|------|-------|
| `cs/` | C# oracle workspace: decompile pipeline output, runner oracle, headless hash flags |
| `hellstone/` | Playable C engine and CPU, CUDA, and Metal backends (parallels netherite/magma) |
| `stardust/` | <!-- ai: Claude -->Batched CPU simulation and the policy trainer (the policy runs on the GPU)<!-- /ai --> |
| `verify/` | Parity fixtures, hash gates, tape format, replay, and comparison |
| `out/` | Generated output. This tree is ignored and disposable |

Do not add a generic `scripts`, `tools`, `utils`, `helpers`, `common`,
`misc`, `data`, or `assets` directory. A file stays with the system that
owns it. `assets` means game input only.

## Language contract

| Work | Language |
|------|----------|
| Oracle and decompile pipeline | C# (.NET 8, FNA), tModLoader 1.4.4 setup-cli |
| Simulation, engine, replay, comparison, tests | C11 |
| NVIDIA compute | CUDA C with CUDA Runtime |
| Apple compute | C ABI, Objective-C host bridge, Metal shaders |
| Build | Make (native), dotnet (oracle only) |

The product has no Python runtime. The verify/parity harness is leftover
Python (UV only) during migration; a native replacement deletes its Python
owner in the same milestone. No LibTorch dependency anywhere.

## Commands

```text
make            hellstone dump tools
make test       hellstone pinned-hash selftests + verify parity (<180s)
make assets     extract an owned Terraria Content tree to out/cs/assets
make clean      owner clean targets
```

There is no root `make oracle`, `make verify`, or `make train` until those
binaries exist and are the only path. Make targets select an operation. They
do not select runtime behavior.

## Configuration

Every native program reads a flat `key = value` config. `--conf PATH`
selects a file. `--set key=value` provides a visible test override. Runtime
behavior never uses an environment variable. A selected backend never falls
back to another backend. An unavailable backend fails with a clear error.

## Simulation scope

The canonical product is a deterministic single-player training runtime. It
is not a full Terraria distribution. Batched simulations are independent
worlds. They are not multiplayer clients connected to one world.

A system is required when it can change a committed policy observation,
action result, reward, termination, or later simulation state. This includes
hidden state, random draws, slot reuse, queue order, and animation events. A
pure presentation system can stay outside the simulation. Unknown effects
fail closed. An agent must not replace an unknown feature with a no-op.

Each fixture records a scope version and the systems it enables. The oracle
and native runtime use the same scope. Fixture creation fails when it reaches
an unsupported system. A scope omission is valid only when the fixture proves
that the omitted system cannot run or affect later state.

### Required simulation core

| System | Required behavior |
|--------|-------------------|
| World generation | All 107 registered passes, all canonical boundaries, and final-world parity |
| Player | One local player, input timing, movement, collision, health, mana, buffs, inventory, equipment, item use, and death |
| NPCs | Every vanilla NPC and boss allowed by a fixture, including AI, targeting, collision, animation events, damage, drops, spawn, and despawn |
| Projectiles and items | Slot allocation, movement, collision, damage, pickup, lifetime, ownership, and random effects |
| World | Tiles, walls, liquids, slopes, actuators as state, clocks, weather, and every enabled event read by the fixture |
| Combat | Hit order, immunity, knockback, prefixes, buffs, critical hits, rewards, and death side effects |
| Determinism | All live random state, draw order, work queues, entity generations, and checkpoint bytes |
| Training | Observation, action, reward, done, frame skip, reset, and policy artifact ABI |

NPC AI is in scope. Workers port it by AI-style and type families. An
unsupported NPC type makes fixture creation fail. It does not fall back to a
generic AI.

### Excluded product systems

These systems are outside the canonical training runtime:

| Excluded system | Contract |
|-----------------|----------|
| Multiplayer | No remote players, PvP, packet protocol, client prediction, reconciliation, matchmaking, or network slot ownership |
| Public servers | No listen server, dedicated gameplay server, server browser, administration, bans, or remote persistence |
| Platform services | No Steam, EOS, cloud saves, workshop, social presence, invitations, achievements, or telemetry |
| Mods | No tModLoader mod execution, hooks, reflection surface, mod packets, or mod lifecycle in C |
| Front end | No title flow, character creator, world selector, server selector, chat, localization UI, bestiary UI, minimap UI, or settings menus in the simulation |
| Terraria save compatibility | Native code does not parse or write `.wld` or `.plr` files. The oracle can import them into a canonical checkpoint when needed. |
| Persistent service state | No account, shard, lobby, database, cloud, or autosave service |

The oracle can use dedicated-server initialization to remove presentation
side effects. That is a deterministic test identity. It does not make a
Terraria multiplayer server part of the product.

### Deferred fixture systems

The first training scope defers these systems. Add one only with an oracle
fixture, state schema, replay tape, and parity gate.

| Deferred system | First-scope rule |
|-----------------|------------------|
| Wiring | Keep all four wire bits, actuators, frames, and generated objects exact. Reject fixtures that can activate switches, pressure plates, timers, pumps, teleporters, logic gates, traps, or statues. |
| Crafting and recipes | A fixture supplies its starting inventory and loadout. Crafting is unsupported until a recipe-state gate exists. |
| Shops, housing, and town management | Town NPC combat AI can exist. Shopping, happiness, housing validation, and arrival scheduling stay disabled. |
| Fishing and quests | Reject related actions and fixtures until their RNG, liquid queries, rewards, and quest state have parity. |
| World event scheduling | Fixtures pin time, weather, and event state. A named event needs its own scheduler and spawn parity gate before use. |
| Journey powers | The first tick scope is classic mode. Journey duplication, research, difficulty sliders, and time or spawn controls stay disabled. |

Wiring is the Terraria analogue of the Minecraft redstone cut. World
generation still preserves it because its bits, frames, traps, and objects
can affect later state. The first tick scope does not execute the wiring
network. A later wiring scope must implement it exactly.

### Loading and reset

The native runtime starts directly from a versioned Luminite checkpoint. A
scenario config names the checkpoint digest, player fixture, spawn slot,
loadout, scope version, observation schema, action schema, reward, and frame
skip. There is no menu flow and no network handshake.

World generation can create the checkpoint from a seed. The oracle can also
convert an owned Terraria save into a checkpoint. Native startup only reads
the canonical checkpoint format. Episode reset restores canonical bytes and
does not call spawn, framing, settling, prefix, or other game logic.

Headless execution is the parity and training default. An optional renderer
or audio client can observe one simulation. Rendering, lighting, audio,
dust, and gore are not simulation systems unless a committed observation or
later state reads them. Required animation counters, asset dimensions, and
random sinks remain in the simulation even when no pixels or sounds exist.

## Oracle

The unmodified Terraria behavior (Steam install, tModLoader 1.4.4 decompile
generation) is the source of truth. Two oracle surfaces:

1. `cs/runner/` - small .NET console that mirrors oracle semantics inline
   (fast, no game boot).
2. `cs/tModLoader/` - the stripped tModLoader decompile running the canonical
   worldgen registry, checkpoint, restore, suffix, and diff commands.

The old hash flags are legacy probes. They do not define parity. The format-2
checkpoint codec in the oracle and Hellstone defines one tile layout, field
order, object-layout table, and digest for both runtimes. Decompiled trees,
generated checkpoints, and extracted assets stay ignored. They are never
committed.

Each oracle run has an identity block. It records the oracle binary and
source hashes, Terraria and tModLoader versions, content and worldgen config
hashes, final pass registry, locale, fixed calendar state, dedicated-server
mode, empty mod set, world size, game mode, evil choice, requested seed,
effective numeric seed, secret-seed flags, .NET version, host architecture,
and floating-point build mode. An identity mismatch stops comparison.

Anvil Linux x86-64 is the canonical oracle host. Other hosts can run smoke
tests. They do not replace an Anvil golden. This rule matters on .NET 8 for
casts from NaN or an out-of-range floating-point value to an integer.

The numeric gate covers float and double conversions, banker rounding,
vector operations, transcendental functions, and integer casts from NaN or
out-of-range values. Native builds use `-ffp-contract=off` and never use fast
math. A pass audit flags every unsafe floating-point to integer cast before a
worker can own that pass.

The native `tr_f32_to_i32` and `tr_f64_to_i32` helpers model the canonical
.NET 8 Linux x86-64 `conv.i4` result. Finite in-range values truncate toward
zero. NaN, infinity, and out-of-range values return `INT32_MIN`. The
`tr_i32_to_i16` helper keeps the low 16 bits and avoids an out-of-range C
cast. These helpers are the base conversion path. They do not close the full
107-pass numeric gate.

## Terraria architecture

The port targets vanilla Terraria behavior. tModLoader stays in the oracle.
Its mod classes, reflection, loaders, and hook chains do not enter the C
runtime.

One tick has a fixed order. `Main.DoUpdateInWorld` updates players, NPCs,
gore, projectiles, items, dust, time, the world, invasions, and network state.
The scoped oracle fixes single-player mode and inactive networking. The C
tick keeps the order of every included phase. A later system can read state
that an earlier system changed in the same tick.

The oracle uses one global world. `Main`, `WorldGen`, `NPC`, and other types
hold mutable static state. The C port must not copy that design. Every native
entry point takes an explicit `LuminiteSim *sim`. This permits replay, reset,
batched simulation, and more than one world in one process.

The oracle uses fixed slot arrays for its main entities:

| State | Oracle capacity | C form |
|-------|----------------:|--------|
| Players | 256 | Fixed pool plus active bitset |
| NPCs | 201 | Fixed pool plus active bitset |
| Projectiles | 1001 | Fixed pool plus active bitset |
| Items | 401 | Fixed pool plus active bitset |
| Dust | 6001 | Optional visual pool or exact random sink |
| Gore | 601 | Optional visual pool or exact random sink |
| Chests | 8000 | Fixed records plus occupied bitset |
| Signs | 1000 | Fixed records plus occupied bitset |

tModLoader stores tiles as five arrays. A `Tile` is an index into tile type,
wall type, liquid, visibility, and frame/wire state arrays. This already has
a C and CUDA friendly shape. Hellstone keeps explicit owned arrays with the
same field widths and bit rules.

World generation registers 107 named generation passes plus three helper
overloads. The final oracle registry assigns pass IDs. Pass 0 is `Reset`,
pass 1 is `Terrain`, and pass 2 is `Dunes`. Boundary 0 is the state after
world setup and before pass 0. Boundary N is the state after pass N-1.
There are 108 boundaries.

The oracle exposes prepare, pass-range, and finish phases. Prepare creates
the final registry and stops before pass 0. Pass-range runs `[start, end)` on
the same generator. Finish keeps the original post-generation order. The
`--luminite-worldgen registry --conf ABS --output ABS` operation uses this
surface and asserts that zero passes ran. It is the registry smoke command.
The 12-row Anvil bootstrap matrix is frozen. Its 48 manifests use one oracle,
registry, content, and schema identity.

The pass list is serial. `WorldGenerator` creates fresh `WorldGen._genRand`
and `Main.rand` streams from the effective seed before each pass. A native
pass must do the same. It must also preserve input state, call order, integer
casts, floating-point rules, random calls, and collection order. A boundary
checkpoint is the acceptance gate.

### C translation map

| Oracle system | C translation | Heap policy | Main risk |
|---------------|---------------|-------------|-----------|
| Tile data and tile lookup | Direct arrays and inline accessors | Allocate at world creation | Bit packing and index order |
| `UnifiedRandom` and seeded streams | Separate named C state machines | No heap | Each pass restarts both worldgen streams; every call site and early return must match |
| World generation passes | One C function per pass | World arena plus resettable scratch arena | Random order and float casts |
| Collision and tile queries | Plain functions over `LuminiteSim` | No heap per tick | Bounds and rounding |
| Entity base fields | Embed one common C struct | Fixed pools | C# reference aliases become slot handles |
| NPC and projectile AI | Functions grouped by vanilla type or AI style | No heap per tick | Large switches and shared global state |
| Player update | Split by the existing update phases | No heap per tick | More than 1,100 field declarations and broad coupling |
| Items, buffs, recipes, and prefixes | ID tables plus plain functions | Tables load once | tModLoader hook code must stay out |
| Chests, signs, and tile entities | Fixed records and typed payload unions | Pools and string arena | Save format and nullable references |
| Liquids and stored wiring state | Liquid queues plus exact tile fields | Preallocated queues | The first scope rejects wiring activation |
| Checkpoint load | Canonical Luminite reader and writer | Lifecycle allocates one fixed arena; pass execution does not allocate | Restore must not call game logic |
| Lighting | Optional presentation client | Frame scratch only | Keep only state or asset data read by simulation |
| Rendering | Optional presentation client | Frame arenas and persistent GPU resources | Not a headless parity gate unless the policy reads pixels |
| Audio | Optional presentation client | Persistent decoded buffers | Keep random sinks or animation events that affect later state |
| UI, menus, chat, localization | Excluded from simulation | None | Direct scenario start replaces menu flow |
| Networking | Excluded from canonical runtime | None | Batched worlds are isolated, not network peers |
| tModLoader hooks | Oracle only | None in C | Virtual dispatch, reflection, and mod lifetime |

### Memory contract

The simulation hot path does not call `malloc`, `calloc`, `realloc`, or
`free`. World creation allocates tile arrays, entity pools, ID tables, and
persistent strings. A resettable scratch arena owns temporary worldgen and
tick data. A frame arena owns render commands. Both arenas fail with a clear
capacity error. They never grow during a measured run.

C code uses integer slot handles instead of object pointers when an entity can
despawn or reuse a slot. A handle contains a slot index and a generation.
This prevents stale references after pool reuse. Optional references use an
invalid handle. They do not use nullable heap objects.

`List<T>`, `Dictionary<K,V>`, delegates, tuples, and LINQ do not cross into
the native runtime. Use bounded arrays, sorted ID tables, bitsets, or explicit
work queues. Use a function table only when vanilla behavior needs dynamic
dispatch. Do not reproduce tModLoader extension points.

Exceptions do not control native tick flow. A violated invariant returns a
typed error at a product boundary or stops a verification run. The port does
not allocate a replacement entity inside a catch path.

Visual calls are not always safe to delete. `Dust.NewDust` and gore creation
consume `Main.rand`. Dust spawn decisions also depend on camera bounds. A
headless parity path must reproduce the same early returns and random draws,
or it must use dedicated-server semantics on both sides. NPC frame progress
can trigger attacks. The C simulation therefore needs frame counts and frame
indices even when it does not render.

### Asset contract

The owned Steam `Content` tree is input. `make assets` extracts it to
`out/cs/assets`. The output keeps the relative asset path. Each supported
texture is one PNG. Each supported sound is one audio file. Each other XNB
payload is one binary file. `manifest.jsonl` maps each source XNB to its
output and records the reader type and format metadata.

The manifest is the only asset index. Runtime code asks for a stable relative
asset name and receives one file record. It does not parse XNB. Game assets
and the manifest stay ignored. The user must regenerate them from a purchased
install.

Asset dimensions are not only render data. NPC animation uses texture height
and frame counts. The native asset metadata table must keep dimensions and
frame data that simulation parity needs. Audio and shader payloads do not
enter simulation state.

## Tape and replay

Verify owns one versioned tape format: per-tick input plus required oracle
state. The archive carries the terra-rl headless schema (26-button + 2-axis
actions, 96x96 tile-window observation, shared-memory snapshot reset) as the
starting point. Committed fixtures stay in `verify/parity/fixtures/`; tapes
land in `verify/tapes/` when the recorder exists.

## World-generation oracle program

World generation comes before the tick port. Workers need a stable oracle
input for any pass. They must not depend on all earlier C passes being done.

### Canonical checkpoint

The checkpoint codec writes fields explicitly in a versioned little-endian
format. It never writes raw CLR structs. It never repairs state with defaults.
Restore does not call spawn finalization, framing, settling, prefix logic, or
other game work.

The semantic checkpoint contains all state that a later pass can read:

| Section | Required state |
|---------|----------------|
| Identity | Full oracle identity block and registry hash |
| Tiles | All five tile backing arrays, exact widths, exact bit rules, and x-major coordinate order |
| World globals | Every `Main`, `WorldGen`, `NPC`, ore-tier, event, style, and seed field written by one pass and read by that or a later pass |
| Generation globals | Every `GenVars` scalar, array, point, rectangle, vector, list, and counter |
| Structures | Both `StructureMap` lists in insertion order, with padding already applied |
| Collections | Chests, signs, tile entities, tile-entity next ID, NPCs, items, projectiles, and any observable insertion or slot order |
| Work state | Live liquid queues and buffers, post-generation actions, framing work, and any other queue that survives a boundary |
| Other random state | Any random object that survives a boundary and is read by a later pass |

The field list is generated from a static pass read/write census, oracle
reflection diffs across all boundaries, and suffix restore tests. A hand-made
allowlist is not sufficient. An unknown mutable field stops capture.

The two pass-local streams are diagnostic at a boundary because the next pass
restarts them. Native C records each stream's call count, draw count, final
state, site-aware transcript digest, site-free oracle digest, and fixed-size
block digests. The C# oracle emits the matching site-free values as opt-in
JSON sidecars. It buffers only block digests and writes once after each pass.
It does not write one text line per call. Trace state does not enter the
checkpoint census, checkpoint bytes, or semantic digest.

The config keys `rng_trace_directory` and `rng_trace_block_calls` enable the
sidecars. The directory must be absolute. The block size must be positive and
defaults to 4096 calls. A parity claim must match public call count, internal
draw count, cumulative digest, final state digest, and each block digest for
both pass-local streams. Exact checkpoint state and the first-field diff stay
the semantic gate. Timing, allocation, progress text, and profiling data are
diagnostic only.

### Capture, restore, and diff

The oracle command supports these operations:

| Operation | Result |
|-----------|--------|
| Registry | Emit the exact ordered pass list and its hash |
| Capture | Run through boundary N and emit its manifest and checkpoint chunks |
| Restore | Load boundary N without extra game work |
| Suffix | Restore boundary N, run one pass or the full remaining suffix, and emit new boundaries |
| Diff | Report the first section, field, collection entry, tile coordinate, and expected and actual bit patterns |

Every captured boundary passes two restore gates. First, capture, restore, and
capture again must produce identical canonical bytes. Second, a fresh oracle
process must restore boundary N and reproduce both boundary N+1 and the final
world from an uninterrupted oracle run. CI samples boundaries. The full gate
checks all 108 boundaries.

The C checkpoint loader must reproduce the manifest digest before it runs a
pass. This lets one worker port pass N from an oracle boundary even when C
pass N-1 is incomplete. After isolated pass work, the C engine must also run
all prefixes from boundary 0. Oracle-input parity does not replace native
prefix parity.

### Tile digest and storage

The canonical tile section covers every bit in the five arrays. A logical
field decoder names the first mismatch. The current legacy nine-field FNV
hash and `TerraRL_Snapshot` checksum remain local regression probes until the
new codec deletes them. Neither one is a parity result.

The tile ID is `y + x * height`. The wire format uses explicit little-endian
fields. It stores 15 bytes per tile across five arrays:

| Array | Bytes | Fields |
|-------|------:|--------|
| Tile type | 2 | unsigned type ID |
| Wall type | 2 | unsigned wall ID |
| Liquid | 2 | amount; 6-bit type; skip flag; checking flag |
| Visibility | 1 | tile and wall invisible; tile and wall fullbright; four reserved bits |
| Frame and wire state | 8 | signed frame X/Y; active; actuated; actuator; tile and wall color; tile and wall frame number; wall frame X/Y; half block; slope; four wire flags |

The frame and wire bit word uses these ranges: active 0, actuated 1,
actuator 2, tile color 3-7, wall color 8-12, tile frame number 13-14,
wall frame number 15-16, wall frame X 17-20, wall frame Y 21-23,
half block 24, slope 25-27, and red, blue, green, and yellow wire 28-31.
The liquid flag byte uses type 0-5, skip 6, and checking 7. The visibility
byte reserves bits 4-7. All reserved values remain exact.

Tile chunks are 64 by 64. Chunk order is x then y. Tile order inside one
chunk is x then y. Edge chunks have their real width and height. They have
no padding. A small 4200 by 1200 world has 66 by 19 chunks, or 1,254 chunks.

Each boundary manifest stores one semantic root digest, one digest per
section, and one digest per 64 by 64 tile chunk. A small world has 1,254 tile
chunks. Its chunk digest table is about 10 KB per boundary. The chunk store
uses content addresses. A boundary manifest references unchanged chunks and
stores only new chunks. Non-tile sections are small and can be stored in full.

A current small snapshot is about 76 MB. Full copies of all 108 boundaries
would use about 8.2 GB per seed. A large world would use about 32.8 GB per
seed. The oracle owner therefore creates one shared, read-only, private cache
under `out/`. Workers do not copy it. The cache generates missing boundaries
on demand. Only registry files, identities, digests, and small synthetic or
hand-scoped fixtures can enter Git.

### Fixture matrix

The bootstrap matrix has at least 12 fixed configurations. It covers all
three world sizes, both forced evil choices, automatic evil choice, positive
and negative numeric seeds, zero, integer edge seeds, and one secret-seed
mode. Reset, Terrain, and Dunes must pass this matrix before builder work.

After all standard passes match, the mode matrix adds one fixed case for each
secret-seed mode. A deterministic seed-fuzz job then runs small worlds on a
larger seed set. CI uses a fixed smoke subset. Nightly and release gates use
the full fixed matrix and fuzz corpus. The identity block records the effective
numeric seed after a secret-seed transform.

### Worker waves and merge barriers

Workers never edit the oracle. They read it. They write C in separate
worktrees. Each brief names the oracle symbols, pass IDs, input boundary IDs,
expected output digests, allowed files, shared helper owners, and one
acceptance command.

| Barrier | Work that can run in parallel | Exit gate |
|---------|-------------------------------|-----------|
| B0 Identity | Oracle build pin, registry capture, seed transform audit, host numeric audit | Two fresh oracle processes match on the bootstrap matrix |
| B1 Schema | Pass read/write census, reflection census, tile bit table, codec design | One frozen schema covers every known suffix-read field |
| B2 Oracle harness | Writer, reader, chunk store, digest, field diff, restore, suffix runner | Byte round trip and suffix closure pass |
| B3 Native base | Tile arrays, checkpoint loader, named RNG streams, C# cast and math rules, points, rectangles, vectors, `GenVars`, and `StructureMap` | C loads every bootstrap boundary and matches its digest |
| B4 Pilot passes | Reset, Terrain, Dunes, plus read-only call-graph work | All three pass from oracle inputs on the bootstrap matrix |
| B5 Ownership map | Read-only workers map each pass and its transitive helper closure | Every shared helper has one owner; task file sets do not overlap |
| B6 Pass clusters | Workers port disjoint clusters whose helper closure is ready | One pass command matches input, RNG transcript, output, and field diff |
| B7 Native prefixes | Integrator runs native pass prefixes from boundary 0 | Every boundary and final world match for standard worlds |
| B8 Modes and fuzz | Secret modes, sizes, evil modes, edge seeds, and fuzz | Full world-generation gate passes |
| B9 Tick and AI | Tick schema, collision, slots, focused NPC and projectile tapes | First tick, slot, and field stay exact |
| <!-- ai: Claude -->B10 Batched CPU | Batched independent sims on CPU threads over the verified tick | CPU and oracle gates pass<!-- /ai --> |

B0 and the read-only part of B5 can overlap. B1 starts after B0 freezes the
identity. B3 can start after the B1 wire format freezes. No implementation
worker receives a pass cluster before B2, B3, B4, and B5 are green.

One owner controls each shared tile mutation helper, numeric helper, RNG,
structure map, liquid queue, collision routine, registry, and shared header.
Pass workers own pass modules and fixture rows only. The integrator owns the
generated pass table and cross-cluster changes.

The read-only census assigns these shared owners. A pass task cannot edit a
shared owner file.

| Shared owner | Scope |
|--------------|-------|
| Registry and identity | Final pass list, seed transform, config, calendar, locale, and oracle identity |
| Tile core | Five arrays, tile access, framing, placement, kill, slope, paint, wire, and tile field diff |
| Numeric core | Casts, rounding, vectors, points, rectangles, interpolation, roots, trigonometry, and clamp rules |
| RNG core | Per-pass streams, draw counts, call transcript, and `FastRandom` |
| World state | `Main`, `WorldGen`, `GenVars`, ore tiers, mutable tile flags, and schema reflection |
| Structures and shapes | `StructureMap`, `WorldUtils`, shapes, actions, micro biomes, and biome construction |
| Terrain runners | `TileRunner`, `OreRunner`, tunnel, cave, and disk mutation primitives |
| Growth | Grass, plants, vines, moss, cactus, and trees |
| Liquid | Liquid arrays, queues, settle state, quick water, and water checks |
| Object placement | Chests, buried chests, tile objects, doors, pots, item defaults, and prefixes |
| Collision and queries | Bounds, solidity, ocean depth, line tests, and nearby tile queries |
| Entity spawn | NPC creation, guide and old man state, spawn slots, and spawn hooks |
| Integrator | Generated pass table, checkpoint ABI, cross-owner changes, and full prefix gates |

The census mapped all 107 registered pass bodies and resolved 220 helper
methods. A second classification assigned all 193 former unresolved names.
The finite dynamic sets cover 105 legacy pass delegates, Terrain, Jungle,
micro biomes, shapes, actions, and house builders. Framework math, hooks,
placement, NPC spawn, and post-generation actions now have one owner or one
fail-closed condition. The read-only B5 owner map is closed.

The canonical oracle requires an empty mod set, empty mod hook lists, an empty
post-generation action queue at finish, and no unexpected tile entities.
`PlaceWall` can call audio during generation. The dedicated-server oracle
suppresses that call before audio or random work. This is an identity rule,
not an unreachable call. All ten builder launch gates are green. A pass brief
can start only when its named shared-owner dependencies are also green.

The native tile core includes full `TileRunner`, `PlaceWall`, and wall
framing. TileRunner has 41 reviewed branch cases and 25 named native RNG
sites. Its fixed native pin does not replace an oracle sidecar comparison.

A pass acceptance command must finish from the shared cache in less than two
minutes. It checks warning-clean build, sanitizer tests, input digest, fresh
RNG streams, RNG transcript, output digest, first-field diff, and all earlier
native prefix gates that exist. It exits nonzero on missing evidence.

### Builder launch gate

Any open item in this table blocks a large builder wave:

| Gate | State | Current fact |
|-----:|-------|--------------|
| 1 | Closed | The 12-row Anvil matrix has one frozen oracle, registry, content, and schema identity. It includes all world sizes, evil choices, numeric edge seeds, text seeds, and one effective secret seed. |
| 2 | Closed | The registered native driver creates fresh generation and main RNG streams for each pass. Reset, Terrain, and Dunes match the oracle state. |
| 3 | Closed | The five-array tile layout and full 120-bit table are implemented. |
| 4 | Closed | Format-2 capture and byte round trip pass. The schema has 2,719 fields and 29 object layouts. |
| 5 | Closed | The strict restore path passes all positive and negative codec tests. |
| 6 | Closed | All 107 oracle suffix runs match their captured final boundary. |
| 7 | Closed | C loads boundaries 0, 1, 2, 3, and 107 with exact digests. |
| 8 | Closed | Native Reset, Terrain, and Dunes pass all 12 matrix rows in isolation and as one prefix. |
| 9 | Closed | Nine category maps assign all 107 pass IDs exactly once. They contain 86 shared-owner briefs and 98 pass briefs with staged dependencies. |
| 10 | Closed | `make -C hellstone accept ACCEPT_CONF=ABS` runs warning-clean tests, isolated range, earlier native prefix, exact match, native RNG evidence, and ASan plus UBSan. Opt-in oracle sidecars now provide site-free call and block digests. Each pass must wire that comparison into its acceptance evidence. |

The large builder wave starts only when all ten gates are Closed. A successful
pilot brief must also land without changes to shared ownership boundaries.

### Later lanes

The asset lane can run during the oracle work. It extracts owned content and
builds stable simulation metadata for texture dimensions, frame counts, and
other behavior inputs. Rendering work can use the same private manifest. It
does not define simulation parity. Pixel policy inputs would add a render
parity gate before policy transfer.

The AI census can run read-only during worldgen work. Implementation waits
for the tick schema, update order, collision, targeting, entity slot reuse,
spawn and despawn rules, and runtime RNG contract. Workers then take AI-style
and type families with focused oracle snapshots and tapes. Object orientation
is not a blocker. Hidden state and update order are the blockers.

The compiler-backed Roslyn census is read-only N0 input. It does not close N0.
Acceptance pins separate base and tModLoader projects, the checked-in policy,
fixtures, mutation suite, compiler and SDK roots, and all configured source
paths. Every configured root signature must resolve once. The base and
tModLoader unresolved outputs must both be empty. The serial integrator runs
the unchanged test suite without network or
package restore. A worker cannot own both scanner code and scanner policy or
tests.

### NPC parity program

The native runtime has a fixed 200-slot NPC pool and exact slot-allocation
structure. It has no NPC defaults, spawn path, or NPC tick. Terraria has 688
non-negative vanilla NPC IDs, 123 named AI-style IDs, and three later inline
AI-style branches through style 125. Type-specific branches mean that an
AI-style result does not prove every type that uses the style.

The first pilot is Blue Slime, NPC type 1 and AI style 1. Its fixture uses one
local player, three fixed slimes, classic difficulty, pinned world and event
state, and no natural spawn after fixture creation. This bounds the first
port. It does not weaken exact tick parity.

The existing terra-rl NPC snapshot is not a parity input. It stores activity,
type, life, position, velocity, target, directions, `ai`, and `localAI`. It
rebuilds defaults during restore. It omits state that the NPC update reads or
writes. The policy observation is also not a checkpoint. It keeps only the 20
nearest NPCs and only type, relative position, and normalized life.

| Stage | Work | Gate |
| --- | --- | --- |
| N0 State census | Record every NPC, player, world, tile, queue, slot, and RNG field read or written by one Blue Slime update and its transitive calls. Freeze update boundaries and byte encoding. | Two fresh oracle captures have the same bytes and digest. No restore calls `SetDefaults` or repairs omitted state. |
| N1 Oracle step | Restore one canonical tick boundary. Run the exact NPC phase once. Emit before and after state, RNG state, slot events, and a field diff. Also run the same case in the full game tick. | Repeated isolated steps and repeated full ticks are deterministic. The isolated phase has an explicit surrounding-state contract. |
| N2 Native state | Add the fixed 200-slot NPC pool, active set, slot generation, type metadata, AI arrays, buffs, immunity, collision flags, frame state, lifetime, and all N0 fields. | C loads and writes every pilot checkpoint with the same digest. |
| N3 Shared dependencies | Port target selection, tile queries, solid and platform rules, slope collision, wet collision, gravity, deterministic math, RNG, spawn allocation, and required player state. | Focused oracle fixtures pass for each helper before AI style 1 uses it. |
| N4 Blue Slime tick | Port the exact `UpdateNPC` shell and the type-1 path through AI style 1. Keep call order and random draws. Visual work may become a named random sink only when later state is unchanged. | One-step state matches at the first changed field for ground, jump, fall, wall, slope, platform, water, target-left, and target-right fixtures. |
| N5 Lifecycle and combat | Add hit order, immunity, knockback, life, death, drops, despawn, spawn, and exact slot reuse for the pilot. | Open-loop action tapes match every tick through damage, death, drop, despawn, respawn, and slot reuse. A 4,096-tick idle tape also matches. |
| N6 Full-tick pilot | Put the NPC phase into the real player, projectile, item, and world update order. | The three-slime fixture matches full state, observation, reward, and done after every tick. |
| N7 Family expansion | Assign disjoint AI-style and type families. Each task names supported types. Unknown types fail fixture creation. | Each family passes type-specific one-step, long-tape, combat, spawn, and despawn fixtures before its types enter training scope. |

| NPC launch item | Required state |
| --- | --- |
| Scanner trust | Roslyn scanner, pinned projects and configured source paths, policy, fixtures, and mutation suite pass independent acceptance. |
| N0 schema and codec | The pilot transitive state has one fixed-width byte schema. Capture, restore, recapture, and first-field diff pass. Restore does not call `SetDefaults`. |
| Phase order | The isolated NPC phase has exact before and after boundaries and matches the same phase inside one full tick. |
| Shared owners | RNG, slot events, tile queries, collision, target selection, player state, and queue owners have focused oracle gates. |
| Fixtures | The three-slime pilot, mutation cases, isolated phase, and full-tick cases exist and are deterministic. |
| Acceptance | One command runs fresh captures twice, byte and digest comparison, RNG and slot-event comparison, and mutation rejection. |

Scanner trust is an input to N0. Each N0 through N6 gate must pass before the
next stage starts. Work inside one stage can run in parallel only with
disjoint owners and file sets. N7 starts after N6. Scanner output alone does
not authorize N1 or native AI work.

<!-- ai: Claude -->
Stardust starts after N6. It runs the proven tick as batched CPU worlds,
which must match Hellstone by bit pattern before batched training uses them.
<!-- /ai -->

### Fixed simulation storage

Entity creation never allocates memory. Batch initialization binds one
caller-owned, 64-byte-aligned arena. All later spawn, update, death, reset,
and slot reuse operations stay inside that arena.

The first scope has one player, 200 NPC slots, 1,000 projectile slots, and
400 dropped-item slots per environment. NPC storage is field-separated and
slot-major across environments. For a field, its physical index is
`slot * environment_capacity + environment`. <!-- ai: Claude -->A CPU loop can therefore
process<!-- /ai --> one canonical slot across many environments while
each environment still visits NPC slots from 0 through 199.

NPC allocation reproduces `NPC.GetAvailableNPCSlot`. It scans inactive slots
first. It then scans replaceable slots. The type metadata chooses forward or
reverse scan order. Failure returns the canonical sentinel slot 200. A spawn
into a later slot can update in the same NPC phase. A spawn into an earlier
slot waits for the next phase.

Immutable type definitions and base worlds are shared. Entity state, clocks,
RNG streams, queues, player state, and tile overlays belong to one
environment. A base-world ID selects shared tile data. Mutable tile overlays
arrive with their own checkpoint gate.

Runtime padding is not checkpoint data. Checkpoint code encodes named fields
and fixed widths. It never serializes or hashes a C structure as raw bytes.
The complete NPC field list remains controlled by N0. The initial fixed pool
is storage infrastructure, not an AI or snapshot parity result.

## Sim-to-oracle gates

Training in the C simulation is useful only when one policy artifact can run
in the C simulation and the C# oracle without retraining. The oracle must load
the same weight bytes through a stable native inference ABI. The artifact
records its format version, weight hash, observation schema, normalization,
action schema, and frame skip. The C trainer and the oracle must reject a
mismatched contract.

Object-oriented NPC code does not block deterministic replay. The C runtime
stores NPC state in fixed slots. It uses tagged functions for vanilla AI
styles and types. The hard parts are update order, hidden static state, random
draw order, slot reuse, reference lifetime, and dynamic work queues. Slot
handles and the canonical state schema make those effects explicit.

The following gates are required. A mismatch reports the first tick, entity
slot, field, and expected and actual bit patterns.

| Gate | Required result |
|------|-----------------|
| World generation | The same identity and effective seed produce the same canonical checkpoint after every registered pass and for the final world. Restoring boundary N must reproduce boundary N+1 and the final world. |
| Snapshot coverage | A versioned state schema covers tiles, clocks, weather, events, generation globals, ordered structures, liquid work, players, NPCs, projectiles, items, chests, signs, tile entities, entity slot generations, and every live random state. |
| Open-loop replay | From one snapshot and action tape, both runtimes produce the same state digest after every tick. Spawn, update, combat, buffs, drops, despawn, slot reuse, and random draws must match. |
| Observation | Both runtimes produce byte-identical policy input tensors before every action. |
| Action timing | Both runtimes apply the same encoded action on the same tick and use the same frame skip. |
| Policy artifact | Both runtimes load the same weight hash. One input produces bit-identical logits and the same action. |
| Closed-loop transfer | From one snapshot, the same policy produces the same observation, action, and state digests after every tick for every committed transfer tape. |
| <!-- ai: Claude -->Batched CPU | Every Stardust world produces the same state, observation, action, reward, and done values as Hellstone run alone.<!-- /ai --> |

Integer state must match exactly. Floating-point state must match by bit
pattern unless `DEVLOG.md` records an approved field rule and its reason.
Visual work can remain headless, but animation state and visual random sinks
that affect later simulation must stay in the state contract. Performance
never permits a parity exception.

## Hellstone (engine tier)

Hellstone owns the playable tick, world, input, and raster path. The CPU
backend is the reference. CUDA and Metal backends consume the same scene and
return the same contract; they arrive after the CPU tick has parity coverage.
Seeded from the terraria.c archive port:

- `src/random/` - bit-exact `System.Random` (parity-proven).
- `src/unified_random/` - `Terraria.UnifiedRandom` (next/max/range/double/
  peek/bytes; parity-proven).
- `src/world/` - tile store + `clearWorld` + nine-field FNV-1a hash.
- `src/worldgen/` - registered driver, checkpoint binding, and exact native
  Reset, Terrain, and Dunes passes. The directory also retains the legacy
  combined prototype. Its continuous RNG and old hashes do not prove
  registered-pass parity.

## Stardust (simulation tier)

<!-- ai: Claude -->
Stardust owns batched world state, tick, observation, reward, policy, and
the training loop. The worlds run on CPU threads from hellstone's own tick,
and each world must match Hellstone run alone by bit pattern; the policy
(inference and PPO) runs on the GPU. Results do not depend on thread order
or scheduling.

The whole tick also ran on a GPU, byte-identical to the CPU, from
2026-10-12 to 2026-10-15. It was retired for training because 16 CPU cores
ran 3 to 4 times as many world-ticks per second as the RTX 3090 (DEVLOG,
2026-10-15). That code is frozen on the git branch `gpu`: stardust/world
(the CUDA build of the tick, the GPU env and its parity tools),
stardust/arena (the earlier slim CUDA arena), stardust/puffer (the
PufferLib trainer for both) and stardust/client (the arena's oracle
driver).
<!-- /ai -->

## Verification

Native tests are C executables or make-level pinned-hash checks. The
verify/parity pytest suite drives both oracle surfaces against the C port
from shared fixtures; it reports BLOCKED (skips with reason) while `cs/` is
unbootstrapped. A test with no evidence is an infrastructure failure. It is
not a pass.

Legacy regression goldens from the terraria.c archive, re-verified in this
tree 2026-08-25:

- `world_empty_dump 100 50` -> `5b7351ad0f814fe5`
- `worldgen_pass_dump 12345 0 4200 1200` -> `7fd4bed929ce8365`

These values test the legacy harness only. They are not registered-pass
oracle goldens. Reset, Terrain, and Dunes were re-derived through the real
`WorldGenerator` loop and pass the 12-row Anvil matrix.

Performance reports include host, device, driver, library versions, config,
fixture hash, warmup, sample count, and timing method. Do not report a
speedup without the baseline from the same harness.

## Host support

| Host | Required support |
|------|------------------|
| macOS Apple Silicon | oracle smoke tests, hellstone CPU, verify smoke tests, Metal later |
| Linux x86_64 (anvil) | canonical oracle, hellstone CPU, <!-- ai: Claude -->stardust sim (CPU) and policy training (GPU)<!-- /ai -->, full verify |
| Windows | Not supported |

## Port completion program

The terminal product is one native, deterministic, single-player Terraria
simulation. It starts from a seed or canonical checkpoint. It runs the scoped
game without the CLR. <!-- ai: Claude -->It trains many independent environments on CPU.<!-- /ai -->
The same policy artifact runs in the native simulation and the C# oracle.

Completion means that every required system in this file passes its oracle
gate. Source translation, unit tests, supported IDs, and visual similarity do
not prove completion.

### Current measured state

| Area | Current state | Next gate |
|------|---------------|-----------|
| World generation | 36 of 107 pass bodies are registered. The exact native prefix is passes 0 through 28, ending at boundary 29. | Accept pass 29 Underworld from oracle boundary 29 and from the native prefix. |
| World modes | Later-pass work uses one standard small-world fixture. Reset, Terrain, and Dunes have the 12-row bootstrap matrix. | Finish the standard prefix, then run size, evil, secret-seed, edge-seed, and fuzz gates. |
| Runtime storage | Fixed caller-owned storage exists for one player slot, 200 NPCs, 1,000 projectiles, and 400 items per environment. NPC fields use slot-major storage across environments. | Freeze the complete tick schema and load it without repair. |
| Entity spawning | Inactive-slot, replacement-slot, generation, sentinel, and same-phase slot-order mechanics have synthetic tests. | Match oracle type metadata, defaults, RNG, coordinates, target state, spawn events, and slot reuse. |
| NPC AI | No native NPC update or AI path has oracle parity. | Close Blue Slime N0 through N6 before family expansion. |
| Player, projectiles, items, combat | No complete native tick slice has oracle parity. | Freeze update boundaries and port the minimum full-tick slice used by the Blue Slime fixture. |
| Replay and policy transfer | No canonical tick tape or closed-loop transfer gate exists. | Match one open-loop tape, then one shared policy artifact. |
| <!-- ai: Claude -->Batched CPU | The storage layout exists. Stardust has no simulation core. | Start after Blue Slime full-tick parity. Prove Hellstone CPU equals Stardust CPU by bit pattern.<!-- /ai --> |

### Completion DAG

Each milestone consumes immutable evidence from its predecessors. A later
milestone cannot weaken an earlier gate.

| Milestone | Required work | Exit gate |
|-----------|---------------|-----------|
| P0 Oracle authority | Freeze binary, source, content, registry, numeric, calendar, locale, seed, mode, and schema identities. Complete capture, restore, suffix, chunk, diff, and RNG transcript tools. | Two fresh processes reproduce every committed oracle fixture. Restore changes no semantic byte. |
| P1 Standard world | Port all 107 registered passes and all transitive helpers for one standard fixture. | Every isolated pass and every native prefix boundary matches. The final checkpoint matches. |
| P2 World matrix | Add all sizes, evil choices, edge seeds, secret-seed modes, and deterministic seed fuzz. | Every fixture matches every boundary and final checkpoint. Unsupported modes fail before generation. |
| P3 Tick state | Freeze player, NPC, projectile, item, world, queue, event, collision, animation, RNG, observation, action, reward, and done state. Implement exact checkpoint load and reset. | Oracle and C round-trip every pilot tick checkpoint without defaults or repair. |
| P4 Blue Slime slice | Port target selection, collision, spawn, NPC shell, AI style 1, player inputs, projectiles, items, combat, death, drops, despawn, and slot reuse needed by the pilot. | N0 through N6 pass, including nine one-step fixtures, a 4,096-tick idle tape, lifecycle tape, and full-tick tape. |
| P5 NPC expansion | Port disjoint AI-style and type families. Include bosses, town combat behavior, animation events, spawn rules, and type-specific branches. | Every enabled vanilla type passes one-step, long-tape, combat, spawn, and despawn fixtures. Unknown types fail fixture creation. |
| P6 Game systems | Port every scoped player, projectile, item, buff, combat, liquid, clock, weather, event, chest, sign, and world rule that can affect policy state. | The fixed scenario corpus matches state after every tick. Each deferred system remains disabled by an explicit scope gate. |
| P7 Policy ABI | Freeze observation, normalization, action timing, frame skip, reward, done, inference format, and weight digest. Add oracle inference through the same native ABI. | One artifact produces bit-identical logits, actions, and closed-loop tapes in C and C#. |
| P8 Batched CPU | Lift the proven tick into explicit multi-environment Stardust state. Remove all measured-path allocation. Add checkpoint fan-out and reset. | One environment matches Hellstone. All environments stay isolated. Throughput and memory reports use one pinned harness. |
| <!-- ai: Claude -->P9 CUDA (retired) | The tick ran on the GPU byte-identical to the CPU, then was retired for training on 2026-10-15; the code is frozen on branch `gpu`. | None on main.<!-- /ai --> |
| P10 End-to-end training | Train in Stardust. Load the same policy bytes in Hellstone and the oracle. Run deterministic closed-loop evaluation. | The policy crosses all three runtimes without retraining. Transfer tapes match until a declared terminal state. |
| P11 Optional presentation | Extract owned asset metadata and add optional rendering or audio clients. | Presentation cannot change simulation state. Pixel observations add their own render parity gate. |

### World-generation work order

The serial native prefix controls priority. A supported later pass does not
advance the prefix. For each next pass:

1. Pin the input and output oracle boundaries, identity, schema, RNG
   transcript, and first-field diff.
2. Map the pass body and transitive helper closure to one owner per file.
3. Run disjoint shared-helper lanes before the pass-body lane.
4. Match the pass from its oracle input boundary.
5. Match the full native prefix from boundary 0.
6. Publish the terminal manifest. Use it as immutable input to the next pass.

After pass 106, rerun the whole standard fixture from a clean process. Then
run P2. Do not start broad mode fixes while the standard prefix has an open
first difference.

### Tick and entity work order

The NPC census is a static source map. It does not prove runtime coverage.
After the census, close N0. Then run N1 oracle-step work and N2 native-state
work in parallel. Split N3 into target and player state, tile collision,
math and RNG, and spawn and slot-event owners. N4 through N6 are serial
integration gates. N7 family workers start only after N6.

Player, projectile, item, combat, and world workers use the same pattern:
static census, state schema, oracle step, native load and write, focused
helper fixtures, one-step parity, long replay, then full-tick integration.
Every task names the supported IDs. Unknown IDs fail closed.

### Performance order

Correctness controls architecture. Performance work starts on a passing
fixture. First profile the native CPU tick. Then remove measured-path
allocation and improve memory layout without changing state order. Then lift
the same core to <!-- ai: Claude -->batched CPU worlds<!-- /ai -->. Every optimization keeps the old
passing result as a differential gate.

## Change rule

Do not translate an old tool because it exists. First decide if a permanent
gate or product command needs its behavior. Delete it if no owner needs it.
For required behavior, add the native replacement, compare it with the
current output, move its callers, and delete the old implementation in the
same milestone. Do not keep two command paths.

## Completion ladder

| Milestone | Exit gate |
|-----------|-----------|
| P1 Worldgen standard | All 107 isolated passes and every native prefix match all standard boundaries. |
| P2 Worldgen modes | Secret modes, sizes, evil choices, and the fixed seed-fuzz corpus match final worlds. |
| P3 Tick schema | The named Blue Slime scope version has complete tick state and exact phase-order capture and restore. Later scope versions repeat this gate before they expand state. |
| P4 Blue Slime pilot | Spawn, AI, combat, death, drops, despawn, slot reuse, and a 4,096-tick replay match. |
| P5 Player and entities | Player, projectile, item, collision, buff, and lifecycle tapes match. |
| P6 NPC expansion | Every vanilla NPC type passes type-specific spawn, AI, combat, and replay gates. |
| P7 World systems | Liquids, tile changes, clocks, weather, events, chests, signs, and tile entities match. |
| P8 Full gameplay | Wiring, crafting, shops, housing, fishing, quests, and Journey scope gates match. |
| P9 Policy transfer | Oracle and C load one artifact and produce identical observations, logits, actions, and closed-loop tapes. |
| P10 Batched runtime | <!-- ai: Claude -->Hellstone CPU and Stardust CPU match<!-- /ai --> for 1, 32, and large environment batches. |
| P11 Playable shell | Local input, rendering, and audio run the verified simulation without changing it. |
| P12 Release | The full matrix, long replay corpus, sanitizers, allocation gate, and performance report pass. |

Current critical path: native C has 36 exact pass bodies and an exact standard
prefix through boundary 29. Pass 24 Granite is accepted. Pass 29 Underworld is
the first prefix hole. Mob AI behavior coverage remains 0%. Per `GOAL.md`
decision D1, tick-state work starts now from oracle boundary 107 fixtures. It
does not wait for P1 and P2. Tick fixtures use oracle-generated worlds until
P1 closes.
