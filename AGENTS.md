# luminite (AGENTS.md)

Home: **Tetra-primary** - canonical at `tetra:~/dev/luminite` (the former
Anvil data disk, moved 2026-09-16; Anvil is a bare reinstall, gamer's copy
was folded in and removed 2026-09-17).

Run all correctness work on Tetra. This includes world generation, mob AI,
oracle capture, C and CUDA simulation parity, worker edits, builds, tests,
profiles, and acceptance runs. CPU load is not a reason to move correctness
work to the Mac. Use `nice` when unrelated CPU jobs need priority.

The MacBook is the control plane. Use it to issue SSH commands and review
small evidence files. It can keep the Steam decompile/bootstrap source and
run platform-specific Mac rendering work. A Mac result is never a
correctness golden.

Git remote: private `github.com/Infatoshi/luminite`. Tetra owns the canonical
project source. Do not sync the Mac project tree over Tetra. After an accepted milestone, measure and pull
only the changed source, docs, and small evidence files that the Mac needs.
The `cs/tModLoader/` tree is machine-local on both boxes and stays ignored.
Tetra builds and validates its own tree. Note: Tetra's
`src/WorkspaceInfo.targets` carries host-local Steam paths. Tetra has no
GitHub SSH key; pull with
`git -c credential.helper='!gh auth git-credential' pull --ff-only https://github.com/Infatoshi/luminite.git main`.

This file is the **only agent entry**. Do not hunt other root markdown for
instructions. How-tos live under `docs/`. Product history lives in
`DEVLOG.md`. Living contracts stay next to the code they govern.

## Platform support

| OS | Role |
|----|------|
| **Linux x86_64 (tetra)** | Canonical host. Full stack: oracle builds, hellstone CPU, verify, later CUDA + stardust training (sm_120). |
| **macOS Apple Silicon** | Control plane, decompile/bootstrap host (Steam install lives here), windowed/rendering work, Metal later. |
| **Windows** | Not a supported build/run host. |

First clone: read `docs/BOOTSTRAP.md`, then `make test`. The pinned-hash
selftests in hellstone pass without the oracle; the parity suite skips
(BLOCKED) until `cs/` is bootstrapped. Do not use a whole-tree rsync for
normal work. Transfer named files only after a dry run and size check.

## What this repo is

From-scratch C/CUDA port of Terraria, hash-verified against the decompiled
C# game, with a batched simulation and RL tier. Same shape as netherite
(Minecraft): oracle tree, playable engine tree, batched sim tree, cross-stack
verify tree. Product name: **luminite**. Trees:

- `cs/` - the oracle workspace: tModLoader decompile pipeline output
  (`src/`), raw ilspycmd decompile (`src.raw/`), vendored FNA/ReLogic,
  `runner/` console oracle. All decompiled trees are gitignored.
- `hellstone/` - the playable engine tier (parallels netherite/magma): CPU
  tick plus, later, CUDA and Metal raster. Seeded with the terraria.c port:
  bit-exact System.Random / UnifiedRandom and a legacy worldgen prototype.
  The prototype uses noncanonical pass IDs and one continuous pass RNG. It is
  not registered-pass parity.
- `stardust/` - the batched simulation and RL trainer (parallels
  netherite/blaze): one shared `__host__ __device__` core, CPU==CUDA
  bitwise. Empty until hellstone covers a tick slice worth batching.
- `verify/` - cross-stack harness: `parity/` (C# oracle vs C port, three-way
  hash fixtures), later tapes and replay gates.
- `out/` - all generated output, `out/<owner>/`. Ignored and disposable.

## Where to read (stop when you have enough)

| Need | Open |
|------|------|
| Product architecture and target | `SPEC.md` (`Current critical path`) |
| First clone / oracle bootstrap | `docs/BOOTSTRAP.md` |
| Ship criteria / gate status | `docs/GATES.md` |
| What is in and out of scope | `docs/SCOPE.md` |
| Open oracle-vs-port divergences | `hellstone/OPEN_DIVERGENCES.md` |
| Engine tier detail | `hellstone/SPEC.md` |
| Sim/RL tier design | `stardust/SPEC.md` |
| History / lessons | `DEVLOG.md` |

## Commands

Make (C, later CUDA / Metal):

```bash
make                 # hellstone dump tools
make test            # hellstone pinned-hash selftests + verify parity (<180s)
make -C hellstone accept-fast ACCEPT_CONF=/absolute/pass.conf
make -C hellstone accept-inspect ACCEPT_CONF=/absolute/pass.conf DIFF_X=1200 DIFF_Y=804
make -C hellstone accept-exact ACCEPT_CONF=/absolute/pass.conf
make -C hellstone accept ACCEPT_CONF=/absolute/pass.conf
make assets TERRARIA_CONTENT=/absolute/Content
make clean
```

Tick test binaries (every `tick/*.mk` lane test, `tick_accept`, `tick_tape`
and the ASan tools) link the driver objects in `$(OUT)/obj-tick` and
`$(OUT)/obj-tick-asan`, compiled once per source with ccache (since
2026-09-24). A new lane rule depends on `$(TICK_DRIVER_STAMP)` (ASan:
`$(TICK_DRIVER_SAN_STAMP)`) and links `$(TICK_DRIVER_OBJS)` (ASan:
`$(TICK_DRIVER_SAN_OBJS)`); new sources are still appended to
`TICK_DRIVER_LINK`. Never pass `$(TICK_DRIVER_LINK)` to a compile line: that
recompiles ~400 sources per binary. Table and include generators must write
only when their output changes (`gen_common.write_if_changed`); a rewrite of
identical bytes makes every tick binary stale.

Tick speed is measured with `tick_tape` (since 2026-09-30):
`--set bench=1` checks RNG draws and state every tick and the full digest
on the last tick, and prints sim-only `sim_ticks_per_second`;
`--set workers=K` loads once and forks K copy-on-write replays (aggregate
throughput, every worker still checks the digest); `--set bench=2` skips
the digest and prints `insn_per_tick` and `cycles_per_tick` from perf
counters, the load-independent A/B metric (not a parity check);
`TICK_TAPE_PERF_CTL=<fifo>` with `perf record -D -1 --control=fifo:<fifo>`
profiles only the tick loop; `--set render=<abs dir>` writes PPM tile maps
of the window around player 0 (tick 0, final native, final oracle
checkpoint) and prints whether the final pair is byte-identical, and
`render_tick=N` adds frames. Workers wait on a start pipe; `workers=K`
reports ticks over the shared window (first loop start to last tick). The SceneMetrics scan cache (player/biomes.c) is on in
`tick_tape` and off in lane tests (`scene_scan_cache`); it relies on
every tile write calling `tr_tick_mark_tile_dirty`, which the tile
digests already require.

RL prototype (since 2026-10-01): `make -C hellstone tick-env` builds
`out/hellstone/tick_env`, a batched environment over the verified tick
(fork per env and per episode, shared memory plus FIFOs);
`stardust/train/run.sh NAME --binary ../../out/hellstone/tick_env
--env-args "--tile-updates 0 --arena 1" --envs 512 --gpu N --reward
hunt_v5` trains PPO with the policy on the GPU, `final_eval.sh NAME GPU`
evaluates and renders a GIF, `make_report.py` builds the HTML report.
Run it on Tetra from a clone (`~/dev/luminite-rl`); runs/ is ignored.
Its locomotion, frozen tile updates and arena are outside the verified
tick (stardust/SPEC.md).

<!-- ai: Claude -->
GPU arena (since 2026-10-06, branch rl-gpu): `stardust/arena/` is a slim
copy of the arena tick that runs one CUDA thread per env and on the host.
`gen_slim.py` builds `tg_sim_t` from `tick_sim_layout.inc` using the field
names in `slim_fields.py` (never hand-edit `arena_state.h`,
`arena_import.inc` or `arena_dev_gen.inc`; `gen_device.py` lifts hellstone
functions unchanged into `__host__ __device__` code). Phase code lives in
`arena_npc.h`, `arena_phase_world.h` and `arena_combat.h`; unported
branches call `TG_UNPORTED`. On Tetra, `stardust/arena/build.sh` builds
`out/arena/parity` against the canonical tick objects: `parity --episodes
N --policy hunt|mix|random` compares every slim field after every tick,
and `--phases 1` compares after each phase and resyncs. Push edits with
`stardust/arena/sync.sh` (it skips generated files). Training is PufferLib
5's native trainer in `~/dev/pufferlib-lum` with the env linked in:
`stardust/puffer/build.sh` builds `puffer_terraria`; run
`stardust/puffer/train.sh RUN GPU [--section.key=value ...]` or
`queue.sh GPU FILE` in tmux. Each run is evaluated on the real tick by
`out/arena/real_eval` (CPU forward of the PufferLib net), and
`eval_ckpts.sh` scores intermediate checkpoints. `build_bench.sh` builds
`bench_env` (env-only throughput) and `gpu_parity` (GPU against host,
byte for byte). Any change to arena code must pass full parity and
`gpu_parity` before it trains. Arena options (tick_env, parity,
real_eval and the GPU env alike): `--fence N` clamps the player within N
tiles of the world spawn; `--battle 1` holds Player.enemySpawns on
(`arena_init_battle.bin` for the GPU env). `parity --weights CKPT`
drives the real side with a trained policy.
Tiles in the slim go through `sim->tiles` (shared world plus a per-env
overlay of edited tiles, `tg_rd_*` / `tg_wr_*`); a lifted write that is not
rewritten does not compile. Projectile.Update / Kill / NewProjectile and
WorldGen.PlaceTile are lifted (`arena_proj.h`, `arena_wg.h`); unlisted
projectile AI styles are generated fail-closed stubs. `-DTG_LIGHT_OBS`
builds keep the light map's inputs and compute the 64x36x7 pixel
observation on demand (`arena_light.h`, `arena_obs_px.h`); on Tetra
`out/arena/qbl.sh` builds `parity_light`, which checks the map and the
observation every tick. `bench_env --px-every N` times the observation;
`-DTG_PX_OBS` trainer builds feed it to the policy (keep total_agents near
2,000). GPU builds: `stardust/arena/build_rdc.sh MAIN.cu OUT FLAGS` on Tetra
(after qb.sh regenerates) compiles one -rdc unit per lift plus the kernel
unit with make and ccache: `-O3` for benches and training binaries, `-O3
-DTG_FN=__noinline__ -DTG_LIFT_ATTR=__noinline__` for a dev build (about
40 s after a header edit, 15 s after a lifted-file edit).
Arena v2 (since 2026-10-06 night, lane/arena): tick_env, parity and
real_eval default to the base-v2 scenario (`TE_DEFAULT_SCENARIO`, NPCs with
real stats; `--input` overrides) and to `--player-full 1`, the composed
oracle-verified Player.Update (`--player-full 0` is the old e0 abort tick
plus RL locomotion). With full mode `--battle 1` gives the player a Battle
Potion buff (BuffID 13, 25200 ticks), and `--arena 1` also sets
`sim->arena_despawn_critters` (critters removed right after SpawnNPC). An
episode ends on the tick the player dies. The slim's Player.Update is
lifted, not hand-ported: gen_device.py `SIM_LIFT` copies the listed
hellstone functions and every static helper they reach into one C++
namespace per source file (`arena_player_gen.inc`, generated, ignored),
with the tick types mapped to the slim ones, so a missing slim field is a
compile error; `arena_player_full.h` provides what the lift skips
(checkpoint-tree code against an empty tree, presentation, Battle-only
UpdateBuffs, DrownCollision without the `s_cq` static, a terminal KillMe,
fail-closed stubs). Item drops use SetDefaults rows built from the verified
tables (`parity.c` tg_build_item_defs), carried in blob version 2. Parity
on a death tick compares the player's life and death flag only;
`--slim 0` runs the real tick alone, `--rngtrace 1` prints both draw-site
lists on an RNG divergence. Build against a lane with
`HELLSTONE_OBJS=<lane>`; the v2 trainer lives in `~/dev/pufferlib-lum-v2`
(`ocean/terraria` links the lane), built as `puffer_terraria_v2`.
Arena v3 (since 2026-10-07, lane/arena): tick_env, parity and real_eval
run the tick as the 0083 full tapes record it, a single-player client
(`--client 1`, the default with `--player-full 1`; `--client 0` is the
dedicated-server identity): `tr_client_frame_start` after the setup, then
each tick the client frame (camera, LightingEngine counter with the
SceneMetrics scan every fourth draw, weather and wind, input releases),
the tape line, the screen-relative mouse, the world update. The slim lifts
`client_frame.c`, `client_frame_world.c`, `phase_weather.c` and
`use_style.c` (tile and wall animation is presentation and not kept); its
scan reads summed-area tables and keeps only the exported values the tick
reads (parity compares those, `world.scene_metrics` is otherwise
NOCOMPARE). Main.dust is a slim pool (`arena_dust.h`, first 384 slots in
the real order, types 4 and 5 ported, any other on-screen dust fails
closed); parity compares it slot by slot against the real pool, and the
live Main.gore count. The arena buffs are Battle plus the SceneMetrics
environment buffs (`tg_buff_arena`; parity checks their table flags).
NPC combat covers the green slime, the vulture (61) and the umbrella
slime (225); the flying fish (224) moves but hitting it fails closed on
both sides (the CPU port does not cover it). `parity --dust-stats 1`
prints the most live dust and gore per episode and the types seen.
State log (since 2026-10-06, branch statelog): any tape can log the whole
state every tick and be diffed field by field against the port. Oracle
tape keys (strip patch 0078): `statelog = <abs dir>` writes `state.zst`
(tick 0 in full, then only what changed each tick, as byte ranges; one
entry per schema field and per pool slot, tiles per 64x64 chunk) and
`events.zst` (input changes, combat text, harness repairs, exceptions);
`rng_trace = 1` adds `rng.zst` (every Main.rand call with its File.cs:line).
Inactive slots and fields over `statelog_hot_limit` (65536 bytes) are cold:
re-encoded every `statelog_cold_period` (256) ticks. `player_update = full`
runs Player.Update to the end (ItemCheck and GrabItems in the game's order)
instead of the e0 abort at Player.cs:21230; it turns Main.ignoreErrors off
so any exception stops the tape, and logs each harness repair (null tML
fields, achievements, showItemText off). Port:
`tick_tape --conf C --set statelog=<dir> [--set rng_trace=1]
[--set keep_going=1] [--set player_update=full]` writes the same format,
every change every tick; keep_going logs RNG and digest mismatches and
continues. Reader: `uv run --no-project --with zstandard python
scripts/statelog.py summary|show|events|diff|rng`. `diff ORACLE PORT`
prints the first ticks that disagree, by field, and compares a cold oracle
key only on ticks the oracle re-encoded it. Cost: the oracle runs about 18
ticks/s with the log on (encoding is 95% of that); about 2.4 KB of zstd per
tick after a 5 MB tick 0. Dev runs: `out/cs/statelog-dev/` on Tetra
(`run.sh`, `pair.sh`, `make_patch.sh`).

C# reference for port work: the live oracle source,
`cs/tModLoader/src/tModLoader/Terraria/` (tModLoader 1.4.4.9 plus strip
0001-0078; the Mac copy was synced to Tetra's on 2026-10-06). C port RNG
site numbers and oracle `rng.zst` sites are lines in this tree.
`docs/subsystems.tsv` maps 427 subsystems to their C# methods (current
line ranges), C files, port status, transfer risk and the tests each needs.
`scripts/csharp_index.py` writes `out/csharp/methods.tsv`, every method
with its first and last line (regenerate after any strip patch; never
commit it). Look a method up with `rg -w NAME out/csharp/methods.tsv`.

Divergence lanes (since 2026-10-06): `scripts/lane.sh new NAME` makes a
Mac worktree `~/dev/luminite-lanes/NAME` and a Tetra twin (branch
`lane/NAME` off `statelog`); `lane.sh check NAME RUN` syncs, builds
tick_tape and replays the cached oracle run `out/cs/statelog-dev/runs/RUN`
(4 to 9 s for 64 to 1,024 ticks), printing the first divergent fields and
RNG call; `lane.sh test NAME` runs make test; `lane.sh runs` lists runs.
Oracle runs are made on Tetra with `out/cs/statelog-dev/oracle.sh NAME
TICKS TAPE|- abort|full` (`INPUT=<scenario>` for a custom start; scenarios
via `LUMINITE_OUT=<private dir> cs/luminite-tick.sh scenario`). A lane
merges into `statelog` only after its runs are clean, `v2-play-full-1024`,
`v2-play-abort-1024` and `full-walk-256` show no divergence, and make test
passes. Runs recorded before strip 0081 (2026-10-06 about 20:10) gave NPCs
zeroed game-mode stats; any of them with an NPC spawn is obsolete (the
`v2-*` runs use `scen/base-v2/scenario`, rebuilt on 0081). Since strip 0083
(2026-10-07) full mode is client-faithful: dedServ false, the client frame
replayed before each tick, with camera, lighting cycle and SceneMetrics
scans on ticks 1, 5, 9 and so on, weather, quality-1 liquid settings, and
separate cosmetic and animation RNG streams. The oracle then agrees with
the real tModLoader client on world RNG, tiles and game state (the client
harness is `out/client-mod` on Tetra). Full-mode gates are the `v3-*` runs;
full-mode fixtures recorded before 0083 stay valid only until the port
mirrors 0083. Abort mode is unchanged. tick_tape
`statelog_threads` (default 16) sets capture threads; `statelog.py diff
--follow` reads a log while it is written; `statelog.py rng` fails only on
op, args or result (oracle site labels inside UpdateWorld are off by JIT
inlining and are counted, not failed).
<!-- /ai -->

<!-- ai: Claude -->
Whole-cache gate (since 2026-10-08): `scripts/run-sweep.sh [--changed]
WORKTREE` on Tetra replays every cached oracle run and prints one row per
run (clean, FAIL, stale, unimpl, incomplete); it exits 1 on any FAIL and is
the gate before a statelog push. `--changed` reuses a run's cached result
while none of the port files it executed, the build files or the recording
changed (seconds to minutes). Run `check.sh` one at a time per worktree;
parallel replays in one tree race. A new strip patch must say whether it
changes simulation: one that does not goes in `scripts/sim-neutral-patches.txt`,
after `ORACLE_BIN=<candidate> scripts/oracle-determinism.sh` re-records
identical; any other patch means re-recording every full-mode run.
`scripts/coverage-map.py` measures the port against the C# methods.
Install a strip patch only with `scripts/oracle-install.sh`: it takes
`oracle-bin.lock` exclusively (the recording scripts hold it shared while
dotnet runs) and waits until nothing runs from the live bin, so a recording
never straddles two builds. Swapping the bin by hand under a running
recording leaves that recording with a digest neither build reproduces.
<!-- /ai -->

`accept-fast` runs the isolated pass and RNG sidecar gate. `accept-exact` also
runs the proven prefix. `accept` is the promotion gate with all tests and
sanitizers. `accept-inspect` emits bounded JSONL tile records around one
coordinate after a mismatch. The Makefile uses `ccache` when it is installed.
Set `TEST_JOBS` to control independent test processes. The Linux default is 6.

Disk garbage collection (tick lanes capture 5 to 25 GB each; the fixture
cache reaches the disk limit in days):

```bash
python3 scripts/tick-gc.py status                 # usage, biggest lanes, archive counts
python3 scripts/tick-gc.py build-dirs scenario unref dedupe   # dry run, prints the plan
python3 scripts/tick-gc.py auto --apply            # when free < 40G, free until 70G
python3 scripts/tick-gc.py restore --apply --archive out/cs/tick/<lane>-v1/<fixture>.tar.zst
```

Rules it enforces: dry run unless `--apply`; a fixture named by any conf,
`.mk`, test or verify source (`out/cs/tick/...` paths, including in-flight
`promotions/*/hellstone/tick/confs`) is never archived; `store`, `save`,
`tmp`, `schema-v3`, the base fixtures and `*.tape` are never touched; a lane
or tree with a tmux session, a line in `out/cs/tick/gc-keep.txt`, or a
write in the last `--idle-hours` (6) is skipped; every removal of data is a
verified `.tar.zst` in place, build dirs are the only plain deletes. `auto`
runs build-dirs, scenario, unref, dedupe, retire in that order and logs to
`out/cs/tick/gc.log`; dedupe remembers finished lanes in
`out/cs/tick/gc-state.json`. Put the pending integrator and any lane whose
gate run is not finished in `gc-keep.txt`. `retire` moves promotion trees
into `promotions/archive/` (commits as `refs/trees/<tree>/*` in one bare
`trees.git`, untracked and ignored files minus build dirs as
`<tree>.extras.tar.zst`, a line in `trees.tsv`) and removes them; on its own
it takes only trees with no tracked edits, no commit whose subject is
missing from canonical main, and no write for three days; `--tree NAME`
forces one. Restore a tree:
`git clone -q ~/dev/luminite T && git -C T fetch -q <archive>/trees.git refs/trees/NAME/HEAD && git -C T checkout -q --detach FETCH_HEAD`,
then `zstd -dc <archive>/NAME.extras.tar.zst | tar -C T -x`. Tetra's
crontab runs `auto --apply` hourly (owner-approved 2026-09-22; it exits at
once while 40G is free). Only one `--apply` run holds
`out/cs/tick/.gc.lock` at a time; never delete that file.

On Tetra `out/cs/tick` is its own filesystem (since 2026-09-25): a bind
mount of `~/luminite-tick-mnt`, a loop-mounted btrfs image
`~/luminite-tick.btrfs` (200G sparse file on /home, `compress-force=zstd:3`,
about 23:1 on fixtures). Both mounts are in /etc/fstab with `nofail`; if the
bind is missing after a boot, `out/cs/tick` is an empty directory on /home
and every gate fails closed, so check `findmnt out/cs/tick` before a gate run
and never capture into an unmounted path. Hard links cannot cross into it
(checkpoint `copy_or_link()` falls back to a copy). `df` on the path shows the
image's space; tick-gc watches the smaller of the image and /home. To grow
it: `truncate -s <new size> ~/luminite-tick.btrfs`, then
`sudo btrfs filesystem resize max ~/luminite-tick-mnt`.

Oracle (C#, only after `docs/BOOTSTRAP.md`): dotnet 8, built inside `cs/`.
There is no root `make oracle`; the decompile pipeline is bootstrap tooling,
not a product command.

Parity harness (leftover Python during migration, UV only):

```bash
cd verify/parity && uv run pytest -q   # skips with reason while cs/ is absent
```

## Repository storage

- `AGENTS.md` is the only agent entry. Do not add `CLAUDE.md` or another
  agent instruction file.
- **Decompiled Terraria source is never committed.** `cs/src/`,
  `cs/src.raw/`, `cs/decomp/`, `cs/tModLoader/`, and any extracted game
  assets stay gitignored. GitHub, if a remote is added, is this tree
  without those files. Strip patches carry decompiled context lines; keep
  them in the private archive, not here.
- Committed inputs use a specific name and stay with their owner:
  `verify/parity/fixtures/`. Do not create a generic `data/` directory.
- All persistent generated output goes under `out/<owner>/`, where owner is
  `cs`, `hellstone`, `stardust`, or `verify`. The root `out/` tree is
  ignored and disposable.
- Human evidence is not a fixture. Keep the conclusion in `DEVLOG.md`,
  then delete screenshots, videos, and traces that no gate reads.
- `assets` means build or runtime game input. Do not use it for reports or
  generated media.

## Runtime knobs: config, never env vars

Behavior toggles NEVER ride on environment variables. Native programs read a
flat `key = value` config with `--conf PATH` / `--set key=value`. Build-time
make variables (`LUMINITE_SM=...`) are build config, not runtime knobs.

Known debt: the oracle fork (terra-rl strip patch series) reads `TERRARL_*`
env vars. The committed config surface is `cs/autoplay.yaml`; `cs/play.sh`
is the only place that maps config to those vars. Do not read `TERRARL_*`
from new code, and do not propagate the pattern into hellstone/stardust.
Exempt: system env (`HOME`, `PATH`, `DOTNET_ROOT`, `CUDA_VISIBLE_DEVICES`,
`TMPDIR`, `UV_*`).

## Unattended worker supervisor

Use one persistent supervisor for unattended worker waves. The supervisor can
run at most three disjoint workers. It runs one serial integrator after their
focused gates pass. It stores its plan, PID identity, heartbeat, job state,
logs, validation evidence, backups, and final result under
`out/agents/autopilot/`.

This repository has a tracked `main` branch. Give unattended workers a physical
source snapshot. Keep the canonical Tetra tree read-only inside the worker sandbox.
Hash the base and result file sets. Reject any write outside the task
allowlist. Back up every canonical target before integration.

One worker cannot change both a production scanner and its policy, fixtures,
or mutation suite. The serial integrator runs the unchanged suite. Missing
SDK, compiler, source root, or policy input stops the wave. Roslyn scanner
work cannot use `PackageReference`, package restore, or network access.

Run every read-only Python inspection with `python -B` or
`PYTHONDONTWRITEBYTECODE=1`. A review must not create `__pycache__` or `.pyc`
files in the canonical tree. Treat any such file as a canonical mutation and
stop the wave before reuse.

Each task names exact oracle symbols, dependencies, fixture paths, allowed
files, forbidden shared owners, one focused acceptance command, and one
machine-readable result. Worker prompts forbid edits to `SPEC.md`,
`AGENTS.md`, `DEVLOG.md`, generated schema tables, the registry, the driver,
and the Makefile unless the task is the serial integrator.

A worker reports a missing fixture, symbol, state field, or shared owner as a
blocker. It does not add a guessed value, generic fallback, or silent no-op.
The supervisor retries one deterministic failure from a clean snapshot with
the exact failure context. It stops new work after the second failure.

The supervisor stops immediately on an identity mismatch, fixture mismatch,
write-set overlap, unexpected deletion, sandbox failure, PID identity
mismatch, stale generated schema, sanitizer failure, canonical hash change,
integration conflict, or unknown state. It never overwrites an external edit.

A worker is live only when its PID and process start time match, the
supervisor heartbeat advances, and its log size or modification time
advances. Poll every five minutes for the durable report. A 30-second local
heartbeat can detect a dead supervisor sooner.

Track progress by exact parity gates. Source lines and agent completion do not
count. The current baseline is 35 exact world-generation bodies, an exact
standard prefix through boundary 24, 72 open bodies, and 0% NPC AI behavior
coverage. Pass 24 Granite is the next serial prefix gate. Passes 25 through 28
still need remix and drunk oracle fixtures.

## Gotchas

- Decompile with tModLoader 1.4.4 `setup-cli.sh decompile`, never raw
  ilspycmd for product code. The raw path needed 158 -> 0 error hand-fixes
  across sessions (archive terraria.c/DEVLOG.md) and exists only as the
  pristine oracle workspace `cs/src.raw/`.
- Headless C# oracle: never `new Main()` before FNA initializes; use
  `RuntimeHelpers.GetUninitializedObject` and hand-fill the static state the
  worldgen path reads.
- Registered worldgen pass 0 is Reset, pass 1 is Terrain, and pass 2 is
  Dunes. `WorldGenerator` creates fresh `WorldGen._genRand` and `Main.rand`
  streams from the effective seed before every pass. Do not carry either
  stream across passes. `Cloud.addCloud()` draws from its own static random;
  skip it only under `Main.dedServ = true`.
- Do not assign C worldgen pass builders until the `SPEC.md` builder launch
  gate is green. All ten launch gates are green. Start only briefs whose named
  shared-owner dependencies are green. Keep worker file sets disjoint.
- Run a pass brief with `make -C hellstone accept ACCEPT_CONF=/absolute/path`.
  The config names the pass range and absolute boundary fixtures. The command
  checks the isolated range, earlier native prefix, exact matcher, native RNG
  state, warning build, and sanitizers. It fail-closes on missing evidence.
- A sparse late pass can use only the proven contiguous prefix as its prefix
  gate. Never run a prefix through an unimplemented pass. Record the isolated
  boundary match and the proven prefix as separate evidence.
- Generate `hellstone/src/checkpoint/section_fields.inc` and the four
  `hellstone/src/worldgen/schema_*.inc` tables from the canonical format-2
  schema. Never hand-edit them. The schema hash can change when census
  evidence changes. Do not hard-code an older hash.
- `make -C hellstone schema-wg-check` must pass. `all` and `test` run this
  check. Use `uv run --no-project python` for the generator.
- The fixed simulation and pass objects have no allocator imports. Worldgen
  load allocates one caller-owned 512 MiB arena. Load and teardown can call
  allocators. Pass execution cannot.
- Run `python3 -B verify/npc_census_scanner_tests/run_tests.py` for the NPC
  census scaffold. Until all 14 tests pass with the three production scanner
  files present, the census is fail-closed. A passing source census does not
  prove N0 checkpoint capture, restore, phase order, or replay parity.
- A standalone decompiled build outside tML's content registry NPEs on
  missing assets (`WaterShaderData` cascade). The game install's `Content/`
  is the asset source at run time; assets are extracted, never committed.
- C bit-match needs `-ffp-contract=off` (already in hellstone/Makefile).
- The terra-rl strip series is all-or-nothing: 0011-autoplay references
  `TerraRL_Headless` (defined in 0017). Apply the full series via
  `make -C cs strip-oracle`; 0027 needs the `patch -p1 --fuzz=3` fallback
  (bootstrap.sh handles it). Killing the game prints a cosmetic AppKit
  NSException; the .wld is already on disk by then.
- Autoplay world determinism: .wld bytes are identical across same-seed
  launches except the 16-byte world GUID (offset 186) and creation
  timestamp (offset 242). Do not chase those two fields.
- No emojis, no em dashes. Minimal diffs. Verify before claiming done.

## Autonomous port loop

The standing goal is the full simulation target in `SPEC.md`. Continue work
without a new prompt while a safe, checkable next gate exists. Do not treat a
worker completion, source port, build, unit test, or supported ID as product
completion.

Tetra runs one canonical supervisor at a time. A wave can use at most two
real implementation workers in parallel. Their writable files must not
overlap. A third lane can perform read-only audit work. One integrator owns
the canonical mutation and terminal manifest.

Use this loop:

1. Read the last accepted terminal manifest and the first open gate.
2. Pin all oracle inputs, source hashes, configs, predecessor evidence, and
   acceptance commands before launch.
3. Assign disjoint helper or pass-body work. Give each worker exact files,
   symbols, fixtures, and one nonzero-on-failure command.
4. Keep canonical source read-only for workers. Integrate only a validated
   declared file set under the integration lock.
5. Run the immutable external acceptance command after integration.
6. Publish status, result, heartbeat, evidence, written-file manifest, and
   monitor-exit records. Pin them into the next wave.
7. Start the next gate. If the gate fails, preserve the failed run, identify
   the first difference, and launch a bounded recovery wave.

A persistent watcher checks every five minutes. Running means all three facts
are true: the exact PID identity is live, the heartbeat advances, and worker
output grows. A stale heartbeat, dead PID, silent worker, changed control
hash, changed base, missing evidence, or validator failure stops the chain.
Do not restart without a root cause.

Do not edit `SPEC.md`, `AGENTS.md`, or `DEVLOG.md` while a canonical
supervisor is active. Update them between waves. An active supervisor is not
an idle state. Monitor it and prepare only read-only audits or controls whose
inputs do not depend on unknown terminal hashes.

World generation advances by exact serial prefix. After one pass closes,
start the next registered pass. Later isolated pass support does not skip an
open prefix pass. Run the mode matrix only after the standard 107-pass prefix
closes.

Entity work advances by the N0 through N7 gates in `SPEC.md`. The static NPC
census authorizes N0 schema work only. Do not launch AI-family ports before
the Blue Slime full-tick N6 gate passes.

When no implementation gate is launchable, use read-only workers to map the
next oracle closure, enumerate missing state, or design disjoint file
ownership. Do not let speculative work mutate canonical source.

Keep machine state under `out/agents/autopilot/`. It must identify the active
milestone, predecessor terminal hashes, current jobs, attempt counts, first
failure, and next gate. Generated state is evidence. It does not replace the
three project markdown files.
