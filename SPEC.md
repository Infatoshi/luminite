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
make test       hellstone pinned-hash selftests + verify parity + oracle golden replay (<180s)
make golden     replay the oracle runs in verify/golden only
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

Linux x86-64 is the canonical oracle host. Other hosts can run smoke
tests. They do not replace a golden from that host. This rule matters on .NET 8 for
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
The 12-row bootstrap matrix is frozen. Its 48 manifests use one oracle,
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
| 1 | Closed | The 12-row oracle matrix has one frozen oracle, registry, content, and schema identity. It includes all world sizes, evil choices, numeric edge seeds, text seeds, and one effective secret seed. |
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
`WorldGenerator` loop and pass the 12-row oracle matrix.

Performance reports include host, device, driver, library versions, config,
fixture hash, warmup, sample count, and timing method. Do not report a
speedup without the baseline from the same harness.

## Host support

| Host | Required support |
|------|------------------|
| macOS Apple Silicon | oracle smoke tests, hellstone CPU, verify smoke tests, Metal later |
| Linux x86_64 | canonical oracle, hellstone CPU, stardust sim (CPU) and policy training (GPU), full verify |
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

As of the final checkpoint (2026-10-21; DEVLOG.md has the evidence):

| Area | Current state | Next gate |
|------|---------------|-----------|
| World generation | All 107 passes exact: accept-exact prefix [0,107) on the standard small world and the six p2 worlds (crimson, drunk, large, medium, secret, worthy). | Edge-seed and fuzz gates; port the guard paths no captured world takes when a seed reaches them. |
| Tick | The whole-cache gate replays 2,102 oracle runs with 0 FAIL, 0 unimplemented; a 54,000-tick full day is clean against the client-faithful oracle. About 2,200 fail-closed sites remain, classified as data guards, dead code, multiplayer or mod arms, and deferred systems. | Port a deferred system when a policy reaches it (wiring activation, crafting, shops, housing, fishing, quests, Journey). |
| Replay | tick_tape replays oracle action tapes and checks RNG draws and state every tick; three oracle runs ship in verify/golden and run in `make test`. | Keep the golden set passing; widen it when new oracle data is restored. |
| Batched CPU | tick_env: one forked process per world over the verified tick, futex groups, pre-forked resets; 54,700 training steps/s at 512 worlds on 16 cores. | The env gate in the Stardust appendix: env-stepped worlds equal hellstone-stepped worlds. |
| Policy | PPO with the policy on the GPU; run cpu2 (stardust/train/runs/cpu2) ends at 5.54 kills per 1,000-step episode, no deaths. | Curriculum from scenario checkpoints toward the whole game. |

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

## Appendix: reference contracts and formats

These sections were separate files until 2026-11-07 (old path in each
heading). They are reference material; status lines inside them carry
their own dates, and the current state is in DEVLOG.md.

### Bootstrap the oracle (was `docs/BOOTSTRAP.md`)

Brings up the `cs/` oracle from a legally owned Steam Terraria install.
Everything under `cs/` that this produces is gitignored (decompiled source
is never committed). Requires: Terraria owned and launched once on Steam,
.NET 8 SDK (`brew install dotnet@8`), git, a few GB of disk.

#### 1. Decompile (tModLoader pipeline -> cs/src/)

Proven on macOS Apple Silicon in terra-rl M1a. The buildable tree is the
tModLoader-augmented source (FNA-wired); the plain `src/Terraria` csproj is
Windows-only.

```bash
cd cs/
git clone --branch 1.4.4 --depth 1 https://github.com/tModLoader/tModLoader.git tModLoader
(cd tModLoader && git submodule update --init --recursive)

STEAM_DIR="$HOME/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources"
(cd tModLoader && ./setup-cli.sh decompile --no-prompts --plain-progress --terraria-steam-dir "$STEAM_DIR")
(cd tModLoader && ./setup-cli.sh regen-source --no-prompts --plain-progress)

dotnet build tModLoader/src/tModLoader/Terraria/Terraria.csproj -c Release --nologo -v minimal /p:BuildTasksTaskFactory=
```

Runtime needs the game assets next to the binary (symlink, do not copy):

```bash
BIN=cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0
ln -sfn "$STEAM_DIR/Content" "$BIN/Content"
```

On macOS, bake `@loader_path` rpaths into the FNA native dylibs
(`libFNA3D.0.dylib`, `libFAudio.0.dylib`, `libtheorafile.dylib` under
`$BIN/Libraries/Native/OSX`); the hardened runtime ignores
`DYLD_LIBRARY_PATH`. `cs/build.sh` shows the full idempotent fix.

Then copy the patched tree into its stable home: `cs/src/` (the archive
copied `tModLoader/src/TerrariaNetCore/Terraria/`; either layout works, but
`verify/parity` expects oracles under `cs/`, not inside the tModLoader clone).

#### 2. Raw decompile (ilspycmd -> cs/src.raw/, cs/decomp/)

The pristine oracle workspace. NOT for product code: the raw output needed
158 -> 0 error hand-fixes in the archive (ctor `_002Ector` rewrites,
`op_Implicit`/`op_Explicit` cast rewrites, deleted WeGame/Steam social files
plus `Stubs.cs`). Regenerate and re-apply those fixes; the headless hash
flags (`--worldgen-clear-hash`, `--worldgen-passes-hash`) live here.

```bash
dotnet tool install -g ilspycmd   # archive used ilspycmd 9.1
ilspycmd "$STEAM_DIR/Terraria.exe" -o cs/decomp    # 1499 .cs files expected
```

`cs/build-raw.sh` builds `cs/src.raw` and launches with the macOS dylib
fixes and the Steam `Content/` symlink already wired.

#### 3. Runner oracle (cs/runner/)

Small .NET console mirroring oracle semantics inline (the fast surface
`verify/parity` diffs against). Not in the archive; re-derive from
the early DEVLOG entries (git history) and the parity compare scripts' CLI contract:
`random <seed> <count>`, `unified <seed> <ticks>`, `world-empty-hash <w> <h>`,
`worldgen-pass-hash <seed> <w> <h>`.

#### 4. Gate

```bash
make test                        # hellstone pinned hashes (already green)
cd verify/parity && uv run pytest -q   # 26/26 once cs/ is up; skips until then
```

#### Strip patches (optional, private)

The terra-rl strip patch series lives in the private archive at
`research/terraria-worldmodel-archive/terra-rl/strip/`. Patch context lines
are decompiled source, so the series is never committed here. Copy patches
0001-0011 into the gitignored `cs/strip/`, then:

```bash
make -C cs strip-oracle     # apply series + rebuild (offline, splash-free)
bash cs/play.sh             # launch straight into a world per cs/autoplay.yaml
```

`cs/autoplay.yaml` pins the world seed/name/size/evil/difficulty, player,
and window size so repeated launches start from an identical world (NPC
spawn ranges derive from the view rect, so window size is pinned too).
Run dirs land in `out/cs/runs/<ts>/`; with `exit.delete_world: false` the
`.wld` survives for hash comparison across runs.
`TERRARL_REPLAY_PATH=actions.csv bash cs/play.sh` replays a recorded action
trace at 60fps (strip patch 0011 M10 block).

#### Linux oracle note

A Linux oracle copy uses a user-local dotnet 8.0.424 in `~/dotnet` and the
Content tree of a Linux Steam install, with the Mac Steam paths in
`src/WorkspaceInfo.targets` replaced by local ones. The bootstrap is
macOS-proven; a fresh Linux oracle run needs a Linux Steam install's
`Terraria.exe` and `Content/` (`TERRARIA_GAME_DIR` override).

### Ship gates (was `docs/GATES.md`)

**luminite** is the product name: a from-scratch C/CUDA port of Terraria
1.4.4.9 (hellstone + stardust), verified by exact checkpoint parity against
the decompiled C# oracle, plus a batched CUDA RL env (stardust). Structural
sibling of netherite.

Agent entry: root `AGENTS.md`. Bootstrap: appendix "Bootstrap the oracle". Overnight
program and stream definitions: `GOAL.md`. Completion DAG: `SPEC.md`.

#### The four ship gates

##### Gate 1 - oracle authority
Accept: one frozen oracle identity (binary, source, content, registry,
schema, numeric mode, calendar, locale) reproduces every committed fixture
from two fresh processes; restore changes no semantic byte.
Status: CLOSED for world generation (2026-08-27). The format-2 checkpoint
covers 2,719 fields and 29 object layouts. All 108 standard boundaries are
captured under `out/cs/schema-v2-20260827/standard/`, every suffix run
matches, and opt-in RNG sidecars exist for every pass. OPEN for the tick:
the format-3 tick schema, scenario builder, phase stepper, tape runner, fuzz
echo server, and table dumper are the T stream in `GOAL.md`.

##### Gate 2 - world generation parity
Accept: all 107 registered passes match the oracle in isolation and as one
native prefix from boundary 0, for the standard fixture; then the world
matrix (sizes, evil choices, secret seeds, edge seeds, fuzz corpus).
Status: OPEN. 36 of 107 exact pass bodies. The exact native prefix is
passes 0 through 28 (boundary 29). Pass 29 Underworld is the first hole.
Promotion gate: `make -C hellstone accept ACCEPT_CONF=ABS` (68 to 90 s).

##### Gate 3 - tick, sim, and RL
Accept: every scoped tick system matches the oracle per phase and per tape;
stardust CPU equals hellstone by bit pattern; CUDA equals CPU; one policy
artifact runs in stardust, hellstone, and the oracle.
Status: OPEN, machinery under construction. Fixed entity pools exist. No
native tick phase has oracle parity. Oracle C# ceiling: 8.8k ticks/s
headless, 3 s boot, 51 ms snapshot reset.

##### Gate 4 - ops
Accept: one native command runs the short pyramid green, and every stream
has the five harness commands from `GOAL.md` section 3 inside budget.
Status: `make test` is green. Worldgen has `accept-fast` (1.0 s),
`accept-exact` (6.6 s), `accept-inspect`, and `accept`. Other streams: open.

#### Remaining, by stream

| Stream | Remaining | Host |
|--------|-----------|------|
| W | Passes 29 through 106 into the exact prefix, then P2 modes | the 3090 box |
| T | Format-3 tick schema, tick oracle ops, native tick loader and phase driver | the 3090 box |
| C | 12 generated ID tables with digest gates | the 3090 box |
| F | 6 pure-function fuzz groups | the 3090 box |
| N, P, PL, I, WU | Phase parity per AI style, projectile style, player phase, item, world subsystem | the 3090 box |
| E | Full-tick tapes | the 3090 box |
| A | Asset metadata table | the 3090 box |
| S | Stardust lift, CPU then CUDA | the 3090 box |

Do not grind: multiplayer, mod loading, any Terraria version other than the
tML 1.4.4 decompile generation, rendering before tick parity exists.

#### Out of scope

- Multiplayer / servers
- tModLoader mod loading (tML is the decompile pipeline, not a runtime)
- Redistribution of decompiled source or game assets (never committed)
- Multi-GPU training (single-GPU pins only, when stardust lands)

### Scope (was `docs/SCOPE.md`)

What is in the game, cut, pinned, deferred, or unrecoverable. `SPEC.md`
holds the full contract; this page is the short answer to "is X in?".

#### Pinned

- Oracle: Terraria 1.4.4.9 as decompiled by tModLoader 1.4.4 setup-cli
  against a locally owned Steam install. No other version. Linux x86-64 is
  the canonical oracle host.
- Parity contract: the format-2 worldgen checkpoint (five tile arrays, 120
  bit table, world and generation globals, structures, collections, work
  state, RNG state) and, once the T stream lands, the format-3 tick
  checkpoint. Legacy nine-field FNV hashes are regression probes only.
- Identity for tick parity: dedicated-server semantics (`Main.dedServ`),
  single player, inactive networking (`GOAL.md` D2). Dust, gore, and sound
  are suppressed before any random draw on both sides.
- Determinism: `-ffp-contract=off` in C; `--fmad=false` on CUDA;
  counter/hash-based runtime RNG in stardust; CPU==CUDA bitwise.
- Legal: no decompiled source, game assets, or patch context lines committed.

#### In (target)

- hellstone: all 107 worldgen passes, then every scoped tick system in
  oracle phase order, CPU first.
- Data tables (item, NPC, projectile, buff, prefix, tile and wall sets,
  recipes, drops, shops): extracted from the oracle by ID dump, generated
  into C, gated by digest. Never hand typed (`GOAL.md` D3).
- stardust: batched sim over the accepted tick slice, then native PPO.
- verify: parity fixtures, fuzz corpora, tapes, replay.
- Asset metadata that simulation reads (texture dimensions, frame counts).

#### Deferred (state kept exact, behavior fails closed)

- Wiring activation. All wire bits, actuators, and generated traps stay
  exact in state. Switch, plate, timer, pump, teleporter, and logic-gate
  execution is a later scope version.
- Crafting behavior, shops behavior, housing, town happiness, fishing,
  angler quests, Journey powers. Tables for these are still extracted.
- World-mode matrix (sizes, evil choices, secret seeds, fuzz) until the
  standard 107-pass prefix closes.

#### Cut

- Multiplayer, servers, netcode, PvP, platform services.
- Mod loading. tModLoader is the decompile pipeline, never a runtime dep.
- Menus, character and world selectors, chat, bestiary and map UI.
- Native `.wld` and `.plr` compatibility (the oracle can import a save
  into a canonical checkpoint).
- Rendering, audio, and input shell until tick parity exists; then CPU
  raster first. They can never change simulation state.

#### Unrecoverable / known hazards

- The Luminite oracle C# files under `cs/tModLoader/src/tModLoader/Terraria/
  Luminite*.cs` live in a gitignored tree. They are preserved as the
  `cs/strip/` patch series in the private archive. Every C# lane must
  deliver a patch, and the promoter must refresh the series.
- The terra-rl instrumented headless fork exists only as strip patches plus
  agent code in the private archive.
- A standalone decompiled build outside tML's content registry NPEs on
  missing assets. Assets come from the Steam install at run time.

### Hellstone tier (was `hellstone/SPEC.md`)

Playable C engine tier. Parallels netherite/magma. Owns the world, world
generation, tick, checkpoint codec, and (later) input and raster path. The
CPU backend is the reference; CUDA and Metal backends arrive after tick
parity. Root `SPEC.md` holds the product contract. This file holds the
engine-tier facts an agent needs before editing `hellstone/`.

#### Current coverage

| Module | Source of truth | Status |
|--------|-----------------|--------|
| `src/random/`, `src/unified_random/` | `System.Random`, `Terraria.UnifiedRandom` | Bit-exact |
| `src/rng/` | `WorldGen._genRand`, `Main.rand` per-pass streams, `FastRandom`, transcript digests | Exact, sidecar-verified per pass |
| `src/numeric/` | .NET 8 Linux x86-64 casts and rounding | `tr_f32_to_i32`, `tr_f64_to_i32`, `tr_i32_to_i16` exact |
| `src/world/` | Five tile arrays, 120-bit tile table | Exact |
| `src/checkpoint/` | Format-2 worldgen checkpoint (generated `section_fields.inc`) | Loads and rewrites every standard boundary with the same digest |
| `src/sim/` | Fixed per-environment pools: 1 player, 200 NPC, 1,000 projectile, 400 item; slot-major | Storage only; no tick |
| `src/worldgen/` | `WorldGen` pass lambdas, biomes, tile core, runners, shapes, actions | 36 of 107 exact pass bodies; exact prefix 0 through 28 |
| `src/tick/` | `Main.DoUpdateInWorld` phase order | Not started (T stream in `GOAL.md`) |
| `src/tables/` | Generated ID tables from oracle dumps | Not started (C stream) |
| `src/assets/` | Asset metadata table | Not started (A stream) |

#### Contracts

- Every entry point takes an explicit sim pointer. No mutable globals. All
  workspace memory is caller owned and allocated in `tr_worldgen_sim_init`
  (or the tick equivalent). Pass and phase execution never allocate. The
  closed allocation callgraph gate enforces this.
- `-ffp-contract=off` always. No fast math. Preserve C# casts, integer
  division, loop order, short-circuit order, RNG call order, and state
  write order.
- Generated includes (`src/checkpoint/section_fields.inc`,
  `src/worldgen/schema_*.inc`) come from the canonical schema through
  `src/worldgen/gen_schema_inc.py`. Never hand-edit them.
  `make -C hellstone schema-wg-check` must pass.
- One owner per shared helper (tile core, numeric core, RNG core, world
  state, structures and shapes, terrain runners, growth, liquid, object
  placement, collision and queries, entity spawn). Pass and phase lanes own
  their own files only.
- Tests are C executables under `tests/`. `run_tests_parallel.sh` runs the
  independent ones with six jobs.

#### Build and gates

```bash
make -C hellstone                 # object library, tools, tests (ccache)
make -C hellstone test            # parallel unit suite + schema + allocator gates
make -C hellstone accept-fast  ACCEPT_CONF=ABS   # isolated pass, ~1 s
make -C hellstone accept-exact ACCEPT_CONF=ABS   # isolated + prefixes + RNG sidecar, ~7 s
make -C hellstone accept       ACCEPT_CONF=ABS   # promotion: tests, exact, ASan, UBSan, ~70-90 s
make -C hellstone accept-inspect ACCEPT_CONF=ABS DIFF_X=.. DIFF_Y=.. DIFF_RADIUS=16
make -C hellstone test-san        # broad sanitizer suite, ~450 s, milestone audits only
```

Accept configs are untracked flat files under `out/hellstone/accept/` (see
`pass024-standard.conf` for the shape: pass range, fixture boundaries,
oracle identity hashes, RNG sidecar). Fixtures live in the shared read-only
cache `out/cs/schema-v2-20260827/standard/`.

Legacy goldens (`world_empty_dump 100 50` -> `5b7351ad0f814fe5`,
`worldgen_pass_dump 12345 0 4200 1200` -> `7fd4bed929ce8365`) test the
legacy harness only and are not parity results.

### Open divergences (was `hellstone/OPEN_DIVERGENCES.md`)

Where hellstone differs from the decompiled C# oracle, or where a gate is
not yet closed. Resolved work is recorded in git history and `DEVLOG.md`.
Classes: A product divergence (actionable), B needs new oracle-side
evidence, C harness fix, D gate improvement.

Last verified: 2026-09-02 against canonical `17b563b` (pass 24 accepted,
exact prefix 0 through 28).

#### Open

##### 1. Worldgen passes 29 through 106 (class A, serial prefix)

71 pass bodies are unported. Pass 29 Underworld is the first prefix hole.
Every boundary fixture and RNG sidecar exists, so later passes can be
ported in isolation while the prefix lane advances. Accept per pass:
isolated `[N,N+1)`, prefix `[0,N+1)`, RNG transcript and draw count,
ASan and UBSan, allocator and schema gates.

##### 2. Secret-seed modes fail closed (class A, deferred to P2)

Remix, drunk, dont_starve, tenth_anniversary, not_the_bees, for_the_worthy,
no_traps, and zenith return `TR_WG_ERR_UNIMPLEMENTED` before the Granite
count draw. The drunk-seed granite and marble type and wall swap (367/178)
is not implemented. Both wait for the world-mode matrix after pass 106.

##### 3. Tick has no native phase (class A, T stream)

No `Main.DoUpdateInWorld` phase has oracle parity. The format-3 tick
schema, oracle scenario and step operations, native loader, and phase
driver are the T stream in `GOAL.md`. Every N, P, PL, I, WU, and E lane
waits on it.

##### 4. Prefix acceptance configs carry no RNG sidecar (class D)

`prefix000-029-standard.conf` reports `oracle_rng_transcript_comparison=
UNAVAILABLE` because the sidecar is per pass. A prefix config should chain
every per-pass sidecar so a prefix run also proves transcript parity.

##### 5. Luminite oracle C# is only preserved as patches (class C)

`cs/tModLoader/src/tModLoader/Terraria/Luminite*.cs` is gitignored and
preserved through the private `cs/strip/` patch series. New C# lanes
deliver a `.patch`; the promoter must refresh the series after each
integration or the oracle surface is unrecoverable from the repo.

#### Resolved in this tree

- Dunes 7-tile sand delta (archive row): closed by the registered-pass
  driver and the 12-row bootstrap matrix (launch gate 8).
- Pass 20 Full Desert 749 frame-coordinate differences: closed by the four
  slope-coercion rules and PlaceTile reset behavior (2026-08-30).
- Pass 22 grass-special TileFrame merge rules: closed (2026-09-01).
- Pass 23 type-165 stalactite KillTile path and four mutable TileFrame
  merge globals: closed (2026-09-01).

### Stardust tier (was `stardust/SPEC.md`)

Batched simulation and RL trainer tier. Parallels netherite/blaze. Empty
until hellstone covers a tick slice worth batching; this file is the design
contract so early hellstone decisions do not paint it into a corner.

#### Contract

<!-- ai: Claude -->
- The worlds run on CPU threads from hellstone's own tick source; every
  world must match hellstone run alone, byte for byte. The GPU runs only
  the policy (inference and PPO).
<!-- /ai -->
- Owns batched world state, tick, observation, reward, policy, and the
  training loop. Policy behind one C ABI (create/forward/sample/update/
  load/save/destroy); checkpoint format versioned with a model hash.
- Runtime random values use a counter-based or hash-based protocol. Results
  do not depend on thread order or backend scheduling.
- Float discipline: <!-- ai: Claude -->`-ffp-contract=off`<!-- /ai -->.
- Config: flat `key = value` with `--conf/--set/--dump-config`. Never env
  vars.
- No PyTorch/LibTorch/ATen anywhere in the trainer path.

#### Sequencing

1. Wait for hellstone: worldgen parity green through full world creation,
   plus one tickable slice (player physics + one enemy AI is the candidate,
   mirroring terra-rl's slime cohort).
<!-- ai: Claude -->
2. Run the slice as batched CPU worlds, with a bitwise gate against
   hellstone.
3. (Retired 2026-10-15: a CUDA batched tick. It was built and matched the
   CPU byte for byte, and it lives on branch `gpu`.)
<!-- /ai -->
4. Native PPO. Archive baseline to beat: terra-rl M3, 3.0 kills/episode on
   the 4-slime cohort, but in the native sim at netherite-class throughput.

#### Interim prototype (2026-10-01)

Before the shared core exists, `hellstone/tests/tick_env.c` (make
`tick-env`) runs the verified CPU tick as a batched environment: one load,
one forked process per env, a fork per episode reset, shared memory to
the trainer, with envs stepped in groups (one futex wake and one wait per
group step). `stardust/train/` is a PyTorch PPO prototype that
drives it with the policy on the GPU. Both deviate from the contract above
on purpose and are not its implementation: the trainer uses PyTorch, the
env runs one CPU process per world, and its RL-mode options are outside
the verified tick (player locomotion, which the headless oracle never
runs; Journey tile-update rate 0; an arena with cuttable plants cleared
and critters despawned). The native PPO in steps 2 to 4 stays the target;
the prototype's numbers are the baseline it has to beat.

<!-- ai: Claude -->
#### Full-game plan (owner decisions 2026-10-12 and 2026-10-15)

The goal is agents that solve the whole game, trained curriculum style. An
episode starts from a checkpoint placed somewhere in the game; the 2,042
scenario checkpoints under out/cs/statelog-dev/scen are the first set. The
scope is "exact where agents go, fail closed everywhere else": a deferred
system gets ported when a policy reaches it. The C port (hellstone) is the
tick, and no separate slim copy of it is kept.

Training uses a CPU env:

1. Each world is a process forked from one loaded save (tick_env). Threads
   in one process would need the tick's 591 writable globals made
   thread-local and a pointer-safe copy of the loaded tree; fork gives
   both, and a reset is a copy-on-write fork, handed over from a child
   forked ahead of time. Starts (other saves, such as a boss arena or
   night) are holders forked from that start's load; a state archive (any
   world saved and restored into any slot) is still to be designed.
2. Observation, action and reward follow the GPU env's ABI on branch
   `gpu` (379 observation floats, actions {3,2,2,9}), so its trained
   policies and evaluation numbers carry over.
3. Training may use RL-mode options outside exact parity: Journey
   tile-update rate 0, frozen liquid (`arena_liquid_off`, the oracle's
   arena.liquid = 0), the arena with critters despawned. Evaluation and
   transfer to the real client run exact.
4. Gate: a world stepped by the env equals the same world stepped by
   hellstone alone, from scenario checkpoints with logged actions.

Why the CPU: on 2026-10-15, 16 cores of the 3090 box ran 584K to 786K world-ticks/s,
against 173K to 238K on the RTX 3090 for the whole-tick GPU env. The tick
is branchy, sequential code over about 1 MB of one world's own data. On the
GPU it ran about 4 worlds per warp, used 8% of issue slots and spent 72% of
stalls on L1 loads. Branch `gpu` keeps that work frozen: the CUDA build of
the whole tick (stardust/world, byte-identical to the CPU from 2026-10-12),
the GPU env with starts, the archive and the shared liquid reference, its
PufferLib trainer (stardust/puffer), and the earlier slim CUDA arena
(stardust/arena, stardust/client). DEVLOG has every measurement.
<!-- /ai -->

### Oracle workspace (cs/) (was `cs/README.md`)

The decompiled Terraria game is the behavioral source of truth for the port.
Everything decompiled is gitignored and regenerated from your own Steam
install; see appendix "Bootstrap the oracle". Never commit decompiled source or assets.

#### Layout

```
cs/
├── tModLoader/    # decompile pipeline clone (gitignored, tag 1.4.4)
├── src/           # tML-patched decompile, builds + launches (gitignored)
├── src.raw/       # raw ilspycmd decompile, hand-fixed, headless hash flags (gitignored)
├── decomp/        # raw ilspycmd output staging (gitignored)
├── fna/           # vendored FNA (gitignored, from tML submodules)
├── relogic/       # vendored ReLogic (gitignored)
├── buildtasks/    # vendored tModLoader.BuildTasks (committed, MIT)
├── runner/        # small .NET console oracle (source committed, bin/obj ignored)
├── build.sh       # build cs/src + macOS dylib fixes + launch
├── build-raw.sh   # build cs/src.raw + dylib fixes + launch (forwards CLI args)
└── WorkspaceInfo.targets
```

#### Oracle surfaces consumed by verify/parity

- `runner/bin/Release/net8.0/tr_oracle`: `random <seed> <count>`,
  `unified <seed> <ticks>`, `world-empty-hash <w> <h>`,
  `worldgen-pass-hash <seed> <w> <h>`.
- `src.raw/bin/Release/net8.0/Terraria`: `--worldgen-clear-hash <w> <h>`,
  `--worldgen-passes-hash <seed> <last-pass-index> <w> <h>`.

Headless oracle rules (from the archive DEVLOGs): never `new Main()` before
FNA initializes; use `RuntimeHelpers.GetUninitializedObject`. Skip
`Cloud.addCloud()` only under `Main.dedServ = true` (it has its own static
random). Reproduce `WorldGen.Reset()`'s full RNG prelude before any pass
under test.

`TERRARIA_GAME_DIR` overrides the game install path in the build scripts;
default is the macOS Steam install Resources dir.

### Verify tree (was `verify/README.md`)

Cross-stack verification harness. Not a game component.

- `parity/` - C# oracle vs hellstone C port, driven from shared fixtures
  (leftover Python during migration, UV only: `cd parity && uv run pytest -q`).
  Skips with reason (BLOCKED) while the oracle is unbootstrapped; a skip is
  not a pass.
- Tapes and replay land here when hellstone has a tick loop
  (`verify/tapes/`, `verify/fixtures/` per the root storage rules).

Tri-state gate convention: rc=0 pass, rc=1 fail, rc=3 BLOCKED on a missing
prerequisite. A test with no evidence is an infrastructure failure.

```bash
make -C verify test   # parity suite
```

### Parity suite (was `verify/parity/README.md`)

Cross-language validation harness. Drives the C# oracle surfaces (`cs/runner/`,
`cs/src.raw/` headless) and the hellstone C port (`out/hellstone/`) from the
same fixtures and diffs their outputs.

Layout:
- fixtures/   seeds, world configs, named scenarios
- tapes/      per-tick input tapes (player input, RNG advances); empty until the tick loop exists
- compare/    per-subsystem diff scripts and tolerance tables
- tests/      pytest entry points; skip (BLOCKED) while cs/ is unbootstrapped

Run: `uv run pytest -q` from this directory (UV only, no pip).

### Tick tape format (was `verify/tick/TAPE.md`)

One line per tick. ASCII. No header row. Comments start with `#`. Blank lines are ignored.

```
tick, keys, mouse_x, mouse_y, mouse_left, mouse_right, selected_item
```

`tick` is a 0-based integer. Lines may skip ticks. A missing tick repeats the previous applied line. If the file is empty or the `tape` config key is omitted, every tick is idle.

`keys` is a `+`-joined set. Empty means no keys. Unknown names fail closed. Allowed names:

| Name | Player / Main field |
|------|---------------------|
| left | `Player.controlLeft` |
| right | `Player.controlRight` |
| up | `Player.controlUp` |
| down | `Player.controlDown` |
| jump | `Player.controlJump` |
| use | `Player.controlUseItem` |
| interact | `Player.controlUseTile` |
| grapple | `Player.controlHook` |
| hotbar1 | `Player.selectedItem = 0` |
| hotbar2 | `Player.selectedItem = 1` |
| hotbar3 | `Player.selectedItem = 2` |
| hotbar4 | `Player.selectedItem = 3` |
| hotbar5 | `Player.selectedItem = 4` |
| hotbar6 | `Player.selectedItem = 5` |
| hotbar7 | `Player.selectedItem = 6` |
| hotbar8 | `Player.selectedItem = 7` |
| hotbar9 | `Player.selectedItem = 8` |
| hotbar10 | `Player.selectedItem = 9` |

Numeric columns:

| Column | Field |
|--------|-------|
| mouse_x | `Main.mouseX` (int) |
| mouse_y | `Main.mouseY` (int) |
| mouse_left | `Main.mouseLeft`; also `Player.controlUseItem` when 1 |
| mouse_right | `Main.mouseRight`; also `Player.controlUseTile` when 1 |
| selected_item | `Player.selectedItem` (inventory slot). `hotbarN` overrides this slot when present |

`mouse_left` and `mouse_right` are `0` or `1`.

The oracle writes these fields on `Main.player[Main.myPlayer]` and the matching `PlayerInput.Triggers.Current` flags (`Left`, `Right`, `Up`, `Down`, `Jump`, `Grapple`, `MouseLeft`, `MouseRight`, `Hotbar1`..`Hotbar10`). It does not call UI, menus, or `PlayerInput.UpdateInput`. `Player.Update` resets local controls, so the tape also sets `Player.isControlledByFilm` for the duration of `Main.DoUpdateInWorld` so those fields are not wiped. The flag is cleared before capture.

Example: hold right for two ticks, then jump.

```
0, right, 0, 0, 0, 0, 0
1, right, 0, 0, 0, 0, 0
2, jump, 0, 0, 0, 0, 0
```

<!-- ai: Claude -->
#### NPC aim and harness directives (oracle strip 0093)

`npcN` in both mouse columns (N 0..199) aims at `Main.npc[N].Center` each
tick: before the tick's input is applied, the mouse is set to
`(int)Center.X, (int)Center.Y` as the NPC stands then (full mode then
subtracts `Main.screenPosition` as for numeric mouse values). If the NPC is
inactive, the last aim is kept; the first fallback is the player's center.
The input event reads `mouse npcN`.

A line `@T npc[N].life = V` is a one-shot harness set, not input: before tape
tick T (the same 0-based index as action lines) `Main.npc[N].life = V`. The
NPC must be active then, or the run fails. It logs a `harness` event. It is
for kills whose parts spawn during the tape and so cannot be set by the
scenario (Golem's head, slot 3, spawns on tick 1).

```
# Golem: head to 100 life, shoot it, then the body
@2 npc[3].life = 100
0, hotbar4, npc3, npc3, 0, 0, 3
4, use, npc3, npc3, 0, 0, 3
200, use, npc0, npc0, 0, 0, 3
```
<!-- /ai -->

### Tick scenario format (was `verify/tick/SCENARIO.md`)

`scenario` builds a tick checkpoint from oracle worldgen boundary 107. It boots dedicated-server (`Main.dedServ`), restores b107, constructs player slot 0 the way `new Player()` joins (loader arrays allocated), clears NPC, projectile, item, gore, dust, and popup pools, then applies time, weather, player position, and entity spawns from config.

Unknown spawn IDs fail closed. Restore of the resulting checkpoint does not call `SetDefaults`.

#### Command

```
bash cs/luminite-tick.sh scenario [dest] [key=value ...]
```

`dest` defaults to `out/cs/tick/scenario`. Extra arguments after dest are `key=value` overrides written into the flat config. Repeatable spawn keys may appear more than once.

Spawn values are `<type>@<x>,<y>` with integer pixel coordinates. `NPC.NewNPC` / `Item.NewItem` / `Projectile.NewProjectile` treat `x,y` as bottom-center. `player.x` is the player center pixel; `player.y` is the feet pixel. Both player keys must be set together.

| Key | Meaning |
|-----|---------|
| `spawn.npc` | NPC type at pixel `x,y` (repeatable) |
| `spawn.item` | item type at pixel `x,y` (repeatable) |
| `spawn.projectile` | projectile type at pixel `x,y` (repeatable) |
| `player.x` | player center X in pixels |
| `player.y` | player feet Y in pixels |
| `time` | `Main.time` |
| `day_time` | `Main.dayTime` |
| `moon_phase` | `Main.moonPhase` |
| `raining` | `Main.raining` |
| `wind` | `Main.windSpeedCurrent` |
| `scan_report` | absolute JSON path; scan b107 for the nine Blue Slime neighborhoods |

`cs/tick-scenario-check.sh <checkpoint>` reads `sections/collections.bin` and requires zero active `Main.projectile`, `Main.item`, `Main.gore`, and `Main.dust`.

#### Scan rules

Scan walks tiles after the b107 restore. Surface band first (`worldSurface-60` .. `worldSurface+100`), then the full interior if a case is missing. Origin `(tile_x, tile_y)` is the air cell the slime stands in. Floor is `y+1` unless noted. Coordinates below are from seed 12345 small world, `worldSurface = 307`.

| Case | Rule |
|------|------|
| ground | 9-tile flat solid floor (`x-4..x+4`), 3 air tiles above, no liquid, no slope, no half-brick |
| jump | solid floor at `(x-1,y+1)` and `(x,y+1)`; one-tile step up at `(x+1,y)` and `(x+2,y)`; air above both |
| fall | solid under `(x-1,x)`; at least 8 air tiles of drop immediately to the right; solid landing 12 tiles down |
| wall | solid floor at `x-2..x`; 5-tile-tall solid wall at `x+1` |
| slope | sloped solid at `(x,y+1)` under air, no liquid |
| platform | 7 platform tiles at `y+1` with air above and air below |
| water | water pool at least 5x2 (`liquid >= 128`, liquid type water) over a solid floor |
| target-left | same ground neighborhood; player 4 tiles left of the slime |
| target-right | same ground neighborhood; player 4 tiles right of the slime |

Actor placement: slime bottom-center at `(tile_x*16+8, (tile_y+1)*16)` except water, which stands on the pool floor (`(tile_y+2)*16`). Jump puts the player on the step. Fall and wall put the player 3 tiles to the right of the slime so AI walks into the drop or the wall.

#### Blue Slime fixture set

NPC type 1, aiStyle 1. Each case under `out/cs/tick/npc-style1-v1/<case>/` has `scenario/`, `step/` (`npc[0]` type B), and `tape-120/` (120 idle ticks, `digest_every = 1`). Two independent runs agreed on `records_sha256` and on every byte of `tape-120/final/` except `identity.json` and `manifest.json`. Two clean `scenario` runs agreed the same way (root `df2b23d5ef84f781ca2c4928a0479d62fbff11b49c94a47e276e5d1f810f997c`). Schema sha `c95613712fdc0c2e94b178ce67f5c46c8175274072629062d052483a68a243e0`.

| Case | tile | npc px | player px | records_sha256 |
|------|------|--------|-----------|----------------|
| ground | 1656,284 | 26504,4560 | 26600,4560 | `71212b289e8cfcaf1383d3bd3d4a50cf08d76870b0f0cbd3c9edfb1a10f46ebc` |
| jump | 1852,389 | 29640,6240 | 29656,6224 | `08a3730afc34b468abd0c29e84bb5a7705a5071a6ab3d566fa47d19195c2577a` |
| fall | 90,359 | 1448,5760 | 1496,5760 | `7dc8e8d099b03bab761a8912cd8c81da68dcf9fe803b8dd474203e1b64a1d580` |
| wall | 137,306 | 2200,4912 | 2248,4912 | `00c68724abaa14c71f068b8573e3648b37fc25ac972a7b4fdc885b8b93ba0a75` |
| slope | 80,361 | 1288,5792 | 888,5792 | `0504c142a5a68d5c930c799c6a32ddce7deefd8e2fb7da606b04f091387ce292` |
| platform | 3434,210 | 54952,3376 | 54808,3376 | `a82cffc37197c9441a528c873711e97f5b4af5091d46353f02530e06e290dc7e` |
| water | 298,298 | 4776,4800 | 4984,4800 | `a7d582a70796a05416d8171031eef1790c3b3e28ce97533d2e6042fc498cb169` |
| target-left | 1656,284 | 26504,4560 | 26440,4560 | `3281246181883ee708b3454292cde9cec3467a80df8474451f12ef0d0ec02cdb` |
| target-right | 1656,284 | 26504,4560 | 26568,4560 | `0bb2876ea0330c33c505a25a40344095bfd14c2aad383e5a48dbf235990d4f75` |

`step player` on the clean scenario exits 0. After restore, `Player.Update` still hits a null `damageData` (`tmodloader_hook`, skipped by schema-v3) inside `ResetEffects`; `Main.ignoreErrors` swallows it. NPC `step`/`tape` fixtures are still deterministic. Schema must persist those loader arrays, or step/tape must reallocate them after restore, before a full player tick is a parity unit.

### Fuzz harness (was `verify/fuzz/README.md`)

Oracle echo server plus native generator, echo, and compare. The F stream
proves a pure-function group equal element-wise over a seeded corpus.

#### Commands

From `hellstone/` after the integrator adds `include fuzz.mk` to
`hellstone/Makefile`:

```
make -C hellstone fuzz GROUP=numeric
make -C hellstone fuzz-gen GROUP=collision_tile
make -C hellstone fuzz-oracle GROUP=collision_tile
```

Until that include lands, build the C tools with the Makefile flags:

```
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
  -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror \
  -o ../out/hellstone/fuzz_gen tests/fuzz_gen.c -lm
```

Oracle (from the snapshot root):

```
~/dotnet/dotnet build \
  cs/tModLoader/src/tModLoader/Terraria/Terraria.csproj \
  -c Release --nologo -v minimal /p:BuildTasksTaskFactory=
```

Run, from `cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0`:

```
TMPDIR=<abs tmp> MONOMOD_HelperDropPath=<abs tmp> \
  ~/dotnet/dotnet tModLoader.dll --luminite-fuzz \
  --conf ABS --output ABS
```

Config keys: `group`, `input`, `output`, optional `world` (checkpoint
directory). Unknown keys fail closed. `numeric` needs no world. Every other
group requires `world` and restores it with `Main.dedServ = true`. Restore
does not call `SetDefaults` and does not repair state.

#### Native status

`fuzz_echo` implements `numeric` only. Any other group exits nonzero with
`fuzz_echo: group '<name>' is unimplemented`.

`fuzz_compare` walks the output records. On the first mismatch it prints
record index, function, field, expected bits, actual bits, and the input
record, then exits nonzero.

#### Layout

Record layouts live in `FORMAT.md`. Shared C constants live in
`hellstone/tests/fuzz_format.h`.

### Fuzz format (was `verify/fuzz/FORMAT.md`)

Little-endian. Version 1. One file per group. The input file and the output
file share one header. Records are fixed size. Floats are IEEE-754 raw bits.

#### Header (128 bytes)

| Offset | Type | Field |
|-------:|------|-------|
| 0 | u32 | magic `0x5A464D4C` (`LMFZ`) |
| 4 | u32 | version `1` |
| 8 | u8[32] | group name, UTF-8, NUL padded |
| 40 | u32 | record_count |
| 44 | u32 | input_record_bytes |
| 48 | u32 | output_record_bytes |
| 52 | u32 | flags; bit 0 set on output files |
| 56 | u64 | corpus_seed |
| 64 | u8[64] | reserved, zero |

Input length is `128 + record_count * input_record_bytes`.
Output length is `128 + record_count * output_record_bytes`.
Unknown group names fail closed.

Groups: `numeric`, `collision_tile`, `collision_query`, `tile_query`,
`npc_helper`, `player_helper`.

Tile-based groups restore checkpoint
`<repo>/out/cs/schema-v2-20260827/standard/capture-a/b107`
with `Main.dedServ = true`. `numeric` does not restore a world.

The native generator (`hellstone/tests/fuzz_gen.c`) writes the input file from
`group`, `count`, `seed`, and `output`. Both echo binaries read those bytes.

#### numeric

World-free. Input 64 bytes. Output 96 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | a |
| 4 | f32 | b |
| 8 | f32 | c |
| 12 | f32 | d |
| 16 | f32 | e |
| 20 | f32 | f |
| 24 | f64 | x |
| 32 | f64 | y |
| 40 | i32 | n |
| 44 | u32 | record index |
| 48 | u8[16] | reserved |

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | i32 | f32_to_i32 | `(int)a` |
| 4 | i32 | f64_to_i32 | `(int)x` |
| 8 | i16 | i32_to_i16 | `(short)n` |
| 10 | i16 | f32_to_i16 | `(short)a` |
| 12 | i16 | f64_to_i16 | `(short)x` |
| 14 | i16 | pad | zero |
| 16 | f64 | math_round | `Math.Round(x)` ToEven |
| 24 | f64 | math_floor | `Math.Floor(x)` |
| 32 | f32 | mathhelper_lerp | `MathHelper.Lerp(a,b,c)` |
| 36 | f32 | mathhelper_clamp | `MathHelper.Clamp(a,b,c)` |
| 40 | f32 | vector2_distance | `Vector2.Distance((a,b),(c,d))` |
| 44 | f32 | vector2_normalize | x of `Vector2.Normalize((a,b))` |
| 48 | f32 | vector2_normalize | y |
| 52 | f32 | utils_to_rotation | `Utils.ToRotation((a,b))` |
| 56 | f32 | utils_rotated_by | x of `((a,b)).RotatedBy(y, (c,d))` |
| 60 | f32 | utils_rotated_by | y |
| 64 | f32 | utils_angle_lerp | `a.AngleLerp(b,c)` |
| 68 | f32 | utils_round | x of `Utils.Round((a,b))` |
| 72 | f32 | utils_round | y |
| 76 | f32 | utils_floor | x of `((a,b)).Floor()` (`(int)` cast) |
| 80 | f32 | utils_floor | y |
| 84 | u8[12] | pad | zero |

Native `numeric` uses `tr_f32_to_i32`, `tr_f64_to_i32`, `tr_i32_to_i16`.

#### collision_tile

Needs world restore. Input 64 bytes. Output 64 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | pos.x |
| 4 | f32 | pos.y |
| 8 | f32 | vel.x |
| 12 | f32 | vel.y |
| 16 | i16 | width |
| 18 | i16 | height |
| 20 | i16 | grav_dir |
| 24 | f32 | gravity |
| 28 | u8 | fall_through |
| 29 | u8 | fall2 |
| 30 | u8 | slope fall |
| 31 | u8 | even_actuated |
| 32 | u8 | check_cardinals |
| 33 | u8 | check_slopes |
| 36 | f32 | old_pos.x |
| 40 | f32 | old_pos.y |
| 44 | i32 | obj_type |
| 48 | f32 | test_magnitude |
| 52 | u8[12] | reserved |

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | f32 | tile_collision | x |
| 4 | f32 | tile_collision | y |
| 8 | u8 | tile_collision | Collision.up |
| 9 | u8 | tile_collision | Collision.down |
| 10 | u8 | solid_collision | value |
| 11 | u8 | wet_collision | value |
| 12 | f32 | slope_collision | x |
| 16 | f32 | slope_collision | y |
| 20 | f32 | slope_collision | z |
| 24 | f32 | slope_collision | w |
| 28 | u8 | stair_collision | Collision.stair |
| 29 | u8 | stair_collision | Collision.stairFall |
| 30 | u8 | slope_collision | Collision.sloping |
| 31 | u8 | lava_collision | value |
| 32 | u8 | wet_collision | Collision.honey |
| 33 | u8 | wet_collision | Collision.shimmer |
| 34 | u8 | switch_tiles | return |
| 35 | u8 | switch_tiles | side_effect (tile AABB changed) |
| 36 | f32 | any_collision | x |
| 40 | f32 | any_collision | y |
| 44 | u8 | is_clear_spot | value |
| 45 | u8[19] | pad | zero |

`StairCollision` is not a C# method. The stair fields are `Collision.stair`
and `Collision.stairFall` after `SlopeCollision`. `SwitchTiles` snapshots the
scanned tiles, reports mutation, then restores those tiles. Restore does not
call `SetDefaults`.

#### collision_query

Needs world restore. Input 64 bytes. Output 64 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | a.x |
| 4 | f32 | a.y |
| 8 | f32 | b.x |
| 12 | f32 | b.y |
| 16 | i16 | w1 |
| 18 | i16 | h1 |
| 20 | i16 | w2 |
| 22 | i16 | h2 |
| 24 | i32 | tile_i |
| 28 | i32 | tile_j |
| 32 | u8 | ignore_tiles |
| 33 | u8 | include_slopes |
| 34 | i16 | drown_w |
| 36 | i16 | drown_h |
| 40 | f32 | drown_grav |
| 44 | f32 | laser_width |
| 48 | f32 | laser_max |
| 52 | f32 | laser_dir.x |
| 56 | f32 | laser_dir.y |
| 60 | u8[4] | reserved |

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | u8 | can_hit | value |
| 1 | u8 | can_hit_line | value |
| 2 | u8 | empty_tile | value |
| 3 | u8 | solid_tiles | value |
| 4 | u8 | drown_collision | value |
| 5 | u8 | collision_up | Collision.up after TileCollision(a,b,w1,h1) |
| 6 | u8 | collision_down | Collision.down |
| 7 | u8 | threw | 1 on IndexOutOfRange or NullReference |
| 8 | f32 | laser_scan | sample 0 |
| 12 | f32 | laser_scan | sample 1 |
| 16 | f32 | laser_scan | sample 2 |
| 20 | u8[44] | pad | zero |

`LaserScan` always writes 3 samples.

#### tile_query

Needs world restore. Input 16 bytes. Output 32 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | i32 | x |
| 4 | i32 | y |
| 8 | i32 | fluff (`WorldGen.InWorld`) |
| 12 | u8 | no_doors (`WorldGen.SolidTile`) |
| 13 | u8[3] | reserved |

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | u8 | solid_tile | value |
| 1 | u8 | solid_tile2 | value |
| 2 | u8 | in_world | value |
| 3 | u8 | tile_empty | value |
| 4 | u8 | player_los | value |
| 5 | u8 | threw | 1 on bounds throw |
| 8 | u16 | tile_type | `TileTypeData` |
| 10 | u16 | wall_type | `WallTypeData` |
| 12 | u8 | liquid_amount | `LiquidData.Amount` |
| 13 | u8 | liquid_flags | `LiquidData` flags |
| 14 | u8 | visibility | `TileWallBrightnessInvisibilityData` |
| 15 | u8 | get_tile_safely | HasTile |
| 16 | i16 | state_frame_x | `TileWallWireStateData.TileFrameX` |
| 18 | i16 | state_frame_y | `TileWallWireStateData.TileFrameY` |
| 20 | i32 | state_bits | `TileWallWireStateData` bitpack |
| 24 | u16 | get_tile_safely | type |
| 26 | u16 | get_tile_safely | wall |
| 28 | u8[4] | pad | zero |

Five-array field reads run only when `WorldGen.InWorld(x,y)` is true.

#### npc_helper

Needs world restore (engine boot plus checkpoint). Input 64 bytes. Output 48 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | f32 | npc.x |
| 4 | f32 | npc.y |
| 8 | i16 | npc.width |
| 10 | i16 | npc.height |
| 12 | i16 | npc.type |
| 14 | i16 | count_type |
| 16 | f32 | dest.x |
| 20 | f32 | dest.y |
| 24 | f32 | player0.x |
| 28 | f32 | player0.y |
| 32 | f32 | player1.x |
| 36 | f32 | player1.y |
| 40 | u8 | player0.active |
| 41 | u8 | player1.active |
| 42 | u8 | face_target |
| 43 | u8 | npc.active |
| 44 | i32 | extra npc type (slot 1) |

`DistanceFrom` is `Entity.Distance`. Slot fields are written then restored.
`SetDefaults` is not called.

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | f32 | direction_to | x |
| 4 | f32 | direction_to | y |
| 8 | f32 | distance_from | value |
| 12 | i32 | count_npcs | value |
| 16 | u8 | any_npcs | value |
| 18 | i16 | target_closest | NPC.target |
| 20 | i32 | get_target_data | Type |
| 24 | f32 | get_target_data | Position.x |
| 28 | f32 | get_target_data | Position.y |
| 32 | i32 | get_target_data | Width |
| 36 | i32 | get_target_data | Height |
| 40 | i32 | target_closest | NPC.direction |
| 44 | u8[4] | pad | zero |

#### player_helper

Needs world restore. Input 48 bytes. Output 32 bytes.

##### Input

| Offset | Type | Field |
|-------:|------|-------|
| 0 | i32 | grab item type |
| 4 | u8 | goldRing |
| 5 | u8 | manaMagnet |
| 6 | u8 | lifeMagnet |
| 7 | u8 | treasureMagnet |
| 8 | u8 | difficulty (0..2) |
| 12 | i32 | mana amount |
| 16 | u8 | pay |
| 20 | f32 | manaCost |
| 24 | i32 | statMana |
| 28 | f32 | vel.Y |
| 32 | f32 | gravity |
| 36 | f32 | maxFallSpeed |
| 40 | f32 | gravDir |
| 44 | i32 | weapon item type |

Gravity helpers isolate `Player.Update` fall math:

```
velY += gravity;
if (velY > maxFallSpeed) velY = maxFallSpeed;
```

and the `gravDir` form `velY += gravity * gravDir` with a signed clamp.
`CheckMana` arithmetic is `cost = (int)((float)amount * manaCost)` without
`QuickMana`. `GetItemGrabRange` and `GetWeaponDamage` call the real methods
on a constructed `Player` and `Item.SetDefaults` for the fixture item only.

##### Output

| Offset | Type | Function | Field |
|-------:|------|----------|-------|
| 0 | i32 | get_item_grab_range | value |
| 4 | i32 | check_mana | cost |
| 8 | u8 | check_mana | ok |
| 12 | i32 | check_mana | mana_after |
| 16 | f32 | apply_gravity | value |
| 20 | f32 | apply_gravity_dir | value |
| 24 | i32 | get_weapon_damage | value |
| 28 | u8[4] | pad | zero |

### World update gate (was `verify/world/UPDATE.md`)

Phase `world` is `WorldGen.UpdateWorld` / `UpdateWorld_Inner` (census
`phases.json`, Main.cs:15467, WorldGen.cs:52974-53127). Dedicated-server
semantics. Integer state exact. Float state by bit pattern. Unknown tile
types and unported bodies fail closed with `TR_TICK_ERR_UNIMPLEMENTED`
naming the oracle line.

`step-v1/world` draw_count is 741. Random-tick tile types that fixture
actually visited: 0, 1, 25, 40, 41, 53, 57, 58, 59, 60, 61, 112, 123,
147, 161, 162, 166, 167, 168, 169, 189, 226, 323, 373, 396, 397, 539,
636.

#### Ported

- `UpdateWorld` / `UpdateWorld_Inner` outer method (WorldGen.cs:52974-53127):
  infection flag, Wiring.UpdateMech no-op when `numMechs==0`,
  TELogicSensor.UpdateStart FillPlayerHitboxes, skipCount cadence,
  `GetWorldUpdateRate`, spawnDelay, overground/underground loops,
  daytime early return.
- `Liquid.skipCount`: 0->1 skips `UpdateLiquid`; 1->2 runs it and resets.
- `Liquid.UpdateLiquid` / `Update` / `AddWater` / `DelWater` / `LiquidCheck`
  (Liquid.cs:324-1277) including lava/water mix and below-mix.
- `UpdateWorld_OvergroundTile` / `UndergroundTile` dispatch.
- `UpdateWorld_GrassGrowth` underground type 60 (jungle): PlaceTile 61
  fail-closed, SpreadGrass 59->60, Next(25) jungle plant fail-closed.
- Overground type 2 grass: SpreadGrass onto dirt (0).
- Overground type 60 jungle: Next(7)/Next(500)/Next(25) else-if, then
  SpreadGrass 59->60.
- Moss (type 539 and `Main.tileMoss` / moss brick): MossConversion,
  SpreadGrass onto stone/brick, Next(6)+Next(4) plant; PlaceTile 184
  fail-closed when it would place.
- Type 61 bloom (both nactive blocks).
- Type 3 bloom to 73, type 110 bloom to 113.
- GrowWeb: Next(10), maybe Next(2,4); PlaceTile 51 fail-closed.
- Second underground nactive tail: jungle/ash/mushroom vine Next, place
  fail-closed.
- TELogicSensor.playerBox fill from `Main.player` getRect.

#### Fail-closed (oracle line)

See `WU_UNIMP` / `WU_UNIMP_LIQ` sites in
`hellstone/src/world/{update_world,liquid,tile_growth}.c`. Named bodies
include: PlantAlch 53056, CountTiles 53010, hardUpdateWorld 51439,
GrowCactus 53274, PlaceTile lily/cattail 53255/53260, GrowTree sapling
53421, vine place 53589/54142/54587, jungle PlaceTile 61 55218,
PlaceJunglePlant 55229, GrowTree 55225, moss PlaceTile 184 54466,
GrowWeb PlaceTile 51 54706, TileEntity.ByID 53000, falling star 53090,
LiquidBuffer.AddBuffer 915, StartPanic 784, SettleWaterAt 111.

#### Cases

| case | fixture | notes |
|------|---------|-------|
| step-v1/world | `<repo>/out/cs/tick/step-v1/world` | tick 1, skipCount cadence, 741 draws |
| tick-1 (day) | `out/cs/tick/world-update-v1/tick-1` | scenario-clean-a, day_time, 741 draws |
| tick-2 | `out/cs/tick/world-update-v1/tick-2` | chained after tick-1; UpdateLiquid runs |
| night | `out/cs/tick/world-update-v1/night` | day_time=false time=0, then step world |
| tick-3..5 | captured under world-update-v1/tick-{3,4,5} | not in the gate; TileFrame merge frames after SpreadGrass (WorldGen.cs:61533 Next(0,3) then merge lookup, not SelfFrame8Way) |

Liquid motion is tick-2: skipCount was 1, so UpdateLiquid walks the
settled b107 queue (11212 slots), including lava/water LiquidCheck mix.
A separate native-edit hole fixture is listed under remaining gaps.

#### Gate

`make -C hellstone tick-accept-world-update`

### Item update gate (was `verify/item/UPDATE.md`)

Phase `item[slot]` runs `Item.UpdateItem` on one world item slot. Census:
`out/cs/tick/census-v1/phases.json` name `item`, Main.cs 15402-15417.

Oracle body: Item.cs 49300-49473. Callees this unit ports:

- `MoveInWorld` Item.cs 49616-49868 (gravity, wet/lava, `Collision.TileCollision`,
  `Collision.SlopeCollision` through `src/collision/`)
- `TryCombiningIntoNearbyItems` / `CombineWithNearbyItems` Item.cs 49524-50035
- `CheckLavaDeath` Item.cs 49552-49614 (type 267 fails closed)
- `DespawnIfMeetingConditions` Item.cs 49475-49522 (types 75, 4143, 3822 fail closed)
- `noGrabDelay`, `keepTime`, `ownTime`, `timeSinceItemSpawned`

Pickup (`Player.GrabItems` Player.cs 28725, `PickupItem` 28833, `GetItem` 28873,
`ItemSpace` 32298) is not called from `UpdateItem`. Helpers live in
`item_pickup.c` and fail closed if invoked. Grab-range fixtures prove the
item phase does not pull items.

`Collision.StepConveyorBelt` (Collision.cs 2823) fails closed when a conveyor
tile is in the inflated hitbox. Wet enter/leave splash dust consumes
`Main.rand` (Item.cs 49698 / 49769) and fails closed; fixtures spawn already
wet when testing water or lava.

Unknown item types fail closed. Visual branches that draw `Main.rand`
(Item.cs 50049) fail closed.

#### Gate

```
make -C hellstone tick-accept-item-update
```

Conf files under `hellstone/tick/confs/item-update/` name `fixture`, `phase`,
`slot`. Each fixture is an oracle `step item[0]` capture.

#### Fixtures

Under the snapshot `out/cs/tick/item-update-v1/<case>/` (and the inherited
empty-slot capture `out/cs/tick/step-v1/item[0]`):

| Case | Type | Setup |
|------|------|-------|
| empty-slot | none | inherited no-op on inactive slot 0 |
| air-fall | Dirt 2 | fall shaft, item in air |
| ground | Gel 23 | ground neighborhood |
| water | Dirt 2 | water pool, already wet |
| lava | Dirt 2 | hell layer 33608,17928 (tile 2100,1120), non-fireproof |
| merge | Dirt 2 x2 | two stacks within 30 px, step `item[0]` |
| grab-in | Wooden Sword 24 | inside default grab range 42 |
| grab-out | Wooden Sword 24 | outside grab range |
| coin-ground | Copper Coin 71 | ground neighborhood |

Types: Dirt Block 2, Gel 23, Copper Coin 71, Wooden Sword 24 (maxStack 1).

### Player movement gate (was `verify/player/MOVEMENT.md`)

Type B lane `pl_movement`. Registered sub-phases from `LuminiteTickPhases.cs`:

| Phase | Oracle | Census |
|-------|--------|--------|
| `player.UpdateSitting` | `PlayerSittingHelper.UpdateSitting` `PlayerSittingHelper.cs:45` | `Player.cs:21791` |
| `player.UpdateState` | `PlayerSleepingHelper.UpdateState` `PlayerSleepingHelper.cs:66` | `Player.cs:21792` |
| `player.UpdateHorizontalSpeeds` | `ExtraJumpLoader.UpdateHorizontalSpeeds` `ExtraJumpLoader.cs:125` | `Player.cs:22196` |
| `player.UpdatePlayerPosition` | `PressurePlateHelper.UpdatePlayerPosition` `PressurePlateHelper.cs:45` | `Player.cs:23463` |

`player.UpdateEffects` and `player.UpdateDrill` are out of scope. Every other `player.*` name stays `TR_TICK_ERR_UNIMPLEMENTED`.

#### Fixtures

Captured with `cs/luminite-tick.sh scenario` from b107, dedicated-server, loadout copper shortsword/pickaxe/axe. Then `step <checkpoint> <phase> 0`. Layout:

`out/cs/tick/player-movement-v1/<case>/<phase>/{before,after,sidecar.json}`

| Case | How it was built |
|------|------------------|
| idle | scenario `player.x=26600` `player.y=4560` (flat ground, Blue Slime ground neighborhood) |
| move-right | idle checkpoint, native codec set `controlRight=1`, re-encoded |
| move-left | idle checkpoint, native codec set `controlLeft=1`, re-encoded |
| jump | idle checkpoint, native codec set `velocity.Y=-5.01` and raised `position.Y` by 48 px |
| slope | scenario `player.x=888` `player.y=5792` |
| platform | scenario `player.x=54808` `player.y=3376` |
| water | scenario `player.x=4984` `player.y=4800`, native codec set `wet=1` |

Scenario cannot set `controlLeft`, `controlRight`, `controlJump`, `velocity`, or `wet`. Those keys are missing from `LuminiteTickScenario`. Idle/slope/platform/water positions use `player.x` / `player.y`. Control, jump, and wet cases are native mutations of the idle or water checkpoint.

#### Bound behavior

A clean dedicated-server player is not sitting and not sleeping. `UpdateSitting` returns. `UpdateState` writes `timeSleeping=0`. `extraJumps` is unbound, so no extra jump can be `Active` in bound state; `UpdateHorizontalSpeeds` does not change `runAcceleration` / `maxRunSpeed`. `PressurePlateHelper.PlayerLastPosition` is unbound and starts at Zero after restore; `UpdatePlayerPosition` scans tiles and fails closed if it would `MoveInto` / `MoveAwayFrom` a weighted pressure plate (tile 428, wiring deferred).

Occupied sitting or sleeping fails closed with the oracle line. Wiring poke fails closed with the oracle line.

#### Gate

```
make -C hellstone tick-accept-player-movement
```

runs every `tick/confs/player-movement/*.conf` through `tick-accept-fast` and the ASan/UBSan `tick_accept` binary. A focused unit test never proves parity.

### NPC aiStyle 1 gate (was `verify/npc/STYLE1.md`)

Lane `npc_style1`. Type B. Oracle `NPC.UpdateNPC` / `UpdateNPC_Inner` / `VanillaAI_Inner` / `AI_001_Slimes` plus `UpdateCollision` as far as type 1 reaches. Frame height is 1 under `Main.dedServ`.

Supported types (census `ai_styles.json` style 1): 1, 16, 59, 71, 81, 138, 141, 147, 183, 184, 204, 225, 244, 302, 304, 333, 334, 335, 336, 377, 446, 535, 537, 658, 659, 667, 676, 685. Any other type or aiStyle returns `TR_TICK_ERR_UNIMPLEMENTED`.

Gate: `make -C hellstone tick-accept-npc-style1`

Fixtures are the existing read-only set under `<repo>/out/cs/tick/npc-style1-v1/<case>/step`. Draw counts are from `sidecar.json`.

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

`<repo>/out/cs/tick/step-v1/npc[0]` is type 37 (Old Man), aiStyle 7. This lane fail-closes on that slot. It is not a style-1 fixture.

Tape `<repo>/out/cs/tick/npc-style1-v1/ground/tape-120/tape.json` records, per full `DoUpdateInWorld` tick: `tick`, `digest` (whole checkpoint sha256), `rand_draws`, `rand_state`. There is no `npc` phase digest. A native replay of the `npc[0]` phase only cannot be matched to those records without faking a match.

Blue Slime spawn in these fixtures has `value = 0`, so `AI_001` does not draw `Main.rand.Next(20)` for the bonus-item roll. `canDisplayBuffs` is true with no buff flags, so buff VFX draws are not taken.

### Worldgen RNG detail traces (was `verify/worldgen/RNG-DETAIL.md`)

Per-draw JSONL for one worldgen pass. Off unless the keys below are set.
Block sidecar digests are unchanged: detail writes after the existing
trace wrapper records the call.

#### Oracle (C#)

Config keys, read next to `rng_trace_directory` in `LuminiteWorldGenOracle.cs`:

```
rng_trace_directory = /absolute/dir
rng_trace_block_calls = 4096
rng_trace_detail_pass = 29
rng_trace_detail_lo = 12509100
rng_trace_detail_hi = 12560000
```

All three `rng_trace_detail_*` keys must be set together. Output is
`<rng_trace_directory>/detail-p<id>.jsonl`, one line per gen draw in
`[lo, hi]`.

Capture used for pass 29 Underworld, seed 12345 standard, boundaries
`[29, 30)`:

```
cd cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0
TMPDIR=<abs tmp> MONOMOD_HelperDropPath=<abs tmp> \
  ~/dotnet/dotnet tModLoader.dll \
  --luminite-worldgen suffix \
  --conf <abs>/out/cs/rng-detail/suffix-p029.conf \
  --output <abs>/out/cs/rng-detail/suffix-p029
```

`suffix-p029.conf` sets `input` to capture-a `b029`, `start = 29`,
`end = 30`, `rng_trace_directory` to this snapshot's `out/cs/rng-detail`,
and the detail window `[12509100, 12560000]`. Do not write into
`out/cs/schema-v2-20260827/standard/capture-a` or `sidecars-a`.

#### Native

At process start, set `TR_WG_RNG_DETAIL=lo,hi,path`. No cost when unset.
The gen-stream wrapper in `hellstone/src/rng/rng_stream.c` writes one JSON
object per draw. `tr_wg_rng_scope("Name")` at the entry of Underworld,
HellFort, AddHellHouses, GrowTreeWithSettings, RangeFrame, TileFrame, and
SquareTileFrame fills `scope`.

```
TR_WG_RNG_DETAIL=12509100,12560000,<abs>/out/hellstone/rng-detail/native-detail-p029.jsonl \
  make -C hellstone accept-fast ACCEPT_CONF=<abs>/out/hellstone/accept/pass029-standard.conf
```

Or the focused unit:

```
TR_WG_RNG_DETAIL=12509100,12560000,<abs>/out/hellstone/rng-detail/native-detail-p029.jsonl \
  /tmp/p029_underworld_test
```

#### First divergent line

Window `[12509100, 12560000]`. Sidecar blocks matched through block 3053
(draw 12509183). First call mismatch was draw 12510440 inside HellFort:

Oracle (`out/cs/rng-detail/detail-p029.jsonl`):

```
{"draw":12510440,"draw_lo":12510440,"draws":1,"method":"Next(min,max)","arg0":1023,"arg1":1031,"result":1030,"result_bits":"0000000000000406","frames":["Terraria.LuminiteRngTrace.WriteGenDetail","Terraria.Utilities.UnifiedRandom.Next","Terraria.WorldGen.HellFort","Terraria.WorldGen.AddHellHouses","Terraria.WorldGen+<>c.<AddGenPasses>b__294_27","Terraria.GameContent.Generation.PassLegacy.ApplyPass"]}
```

Native, before the HellFort `Next(3)` fix: extra `Next(max)` with
`arg0=3` at the same draw, `scope=HellFort`. C# `WorldGen.cs` 20732
only draws `Next(3)` when `num27 < 4 && array5[num27+1,num28]`. Native
had drawn it on every room cell.

After moving that `Next(3)` behind the neighbor check, gen_draws and
gen_state match sidecar `p029.json`: 12694925 / `27bb1542899e36de`.
The remaining isolated matcher miss is `Main.chest` (schema invariant
vs b029 empty / b030 9 objects), not the draw stream.

