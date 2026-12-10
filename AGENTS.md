# luminite (AGENTS.md)

This file is the only agent entry. `SPEC.md` is the product contract (its
appendix holds the gate, format and bootstrap references), `DEVLOG.md` is
the final checkpoint plus the cold-storage list, `GOAL.md` is the goal.

## What this repo is

A from-scratch C port of Terraria 1.4.4.9, hash-verified against the
decompiled C# game (the oracle), with a batched CPU environment and a PPO
trainer. Four tracked trees:

- `csrc/` - everything native: `sim/` (tick, worldgen, light),
  `render/` (shared renderer and atlas packer), `nn/` (C/CUDA forward,
  backward and RL env), `cli/`, `tests/`, `tables/`, `include/`.
- `oracle/` - the C# reference and its checks: `bootstrap/` (decompile
  and strip-patch scripts, client harness under `bootstrap/client-mod`),
  `decompiled/` (ignored link to the cold decompiled tree),
  `golden/`, `parity/`, `visual_flywheel/` and `census/`.
- `configs/` - YAML run, shape and training configs.
- `docs/` - setup and demo media.
- `out/` - all generated output and restored oracle data. Ignored.

Decompiled C# source, strip patches and game assets are never committed.
The strip patches carry decompiled context lines and live in
`oracle/bootstrap/strip/` (gitignored), restored from cold storage.

## Build and test

Linux x86-64 with gcc or clang, make, OpenSSL and zstd development headers,
`zstd`, Python 3 and `uv`.

```bash
make -j$(nproc)                # csrc CLI
make -j$(nproc) viewer         # out/csrc/luminite_viewer
make -j$(nproc) nn             # csrc/nn/_C*.so trainer binding
make test TOWN_NAMES_JSON=/path/to/Town.json   # C tests plus golden replay
make golden                    # only the oracle golden replay
```

`Town.json` (tModLoader's `Terraria/Localization/Content/en-US/Town.json`)
is game text and never committed; the build fails closed without it.
`oracle/golden/testdata.sh` (run by `make test`) unpacks the committed
oracle data into `out/` without overwriting anything already there, and
`oracle/golden/run.sh` replays three oracle tick runs. The parity pytest
suite under `oracle/parity` runs with `uv run pytest` and skips until the
oracle is bootstrapped. Data paths start at the repo root:
`csrc/Makefile` passes `LUMINITE_ROOT` (default: the checkout) to C,
Python finds it from `__file__` or `LUMINITE_ROOT`, shell scripts default
to `${LUMINITE_ROOT:-$HOME/dev/luminite}`, and tick gate confs name
fixtures as `out/cs/tick/...`.

## Cold data

The oracle fixtures, recorded oracle runs, decompiled oracle tree and lane
outputs are not in git. They are packed in one restic repository on the
4-GPU box (restic 0.19 or newer, no password; 102 GB for 2.8 TB of files),
and that pack is the only copy. It lives at `/data/luminite` (a link to
`/mnt/sata-bulk/data/luminite` on the cold SATA drive) and nothing in the
build reads it. Address it by absolute path; there is no `data` link in
the checkout.

```
/data/luminite/pack/        the restic repository
/data/luminite/manifests/   sha256 and metadata lists of every packed file
/data/luminite/verify.txt   the check record
/data/luminite/logs/        the scripts that made and checked the pack
/data/luminite/mnt/         where the pack is mounted
```

The recordings name their inputs by absolute path, so the checkout goes at
`~/dev/luminite`. Mounting the cold tree and linking the oracle:

```bash
export RESTIC_REPOSITORY=/data/luminite/pack
restic --insecure-no-password mount /data/luminite/mnt &   # read-only
sleep 10
M=/data/luminite/mnt/tags
ln -sfn $M/cold/latest/cs/tModLoader oracle/decompiled
ln -sfn $M/cold/latest/luminite-lanes ~/dev/luminite-lanes
# after one make test, replace the small unpacked copies with the full ones:
rm -rf out/cs/tick out/cs/schema-v2-20260827
ln -s $M/tick-image/latest out/cs/tick
ln -s $M/cs-image/latest/schema-v2-20260827 out/cs/schema-v2-20260827
```

`oracle/bootstrap/tModLoader` is a relative link to `../decompiled`, so
the bootstrap scripts need no extra setup. Strip patches restore into
`oracle/bootstrap/strip/`:

```bash
restic --insecure-no-password restore latest --tag cold --target . --include /cs/strip
```

Then move the restored tree to `oracle/bootstrap/strip/` if the snapshot
still uses the old path. Unmount with `fusermount -u /data/luminite/mnt`.
The old whole-cache sweep lived in `scripts/` and was removed in the
2026-12-10 restructure; DEVLOG.md "Cold storage" keeps its measured record
and lists every snapshot. Never `restic restore` the whole `tick-image`
snapshot (2.33 TB as plain files), never write into the repository by hand,
and never run `forget` or `prune` on the pack.

## Gates

Worldgen (per pass, confs name the pass range and boundary fixtures):

```bash
make -C hellstone accept-fast ACCEPT_CONF=/absolute/pass.conf
make -C hellstone accept-inspect ACCEPT_CONF=/absolute/pass.conf DIFF_X=1200 DIFF_Y=804
make -C hellstone accept-exact ACCEPT_CONF=/absolute/pass.conf
make -C hellstone accept ACCEPT_CONF=/absolute/pass.conf   # promotion: all tests and sanitizers
```

Tick (one conf per fixture under `hellstone/tick/confs/<family>/`):

```bash
make -C hellstone tick-accept-fast ACCEPT_CONF=$PWD/hellstone/tick/confs/npc-style8/dark-cast.conf
make -C hellstone tick-accept-inspect ACCEPT_CONF=...
```

`tick_tape --conf C` replays an oracle tape: it checks RNG draws and state
every tick and the full checkpoint digest on the tape's digest ticks.
`--set bench=1` prints `sim_ticks_per_second`; `--set workers=K` forks K
copy-on-write replays; `--set bench=2` prints `insn_per_tick` and
`cycles_per_tick` (the load-independent A/B metric, not a parity check);
`--set render=<abs dir>` writes PPM tile maps around player 0;
`--set statelog=<dir> [--set rng_trace=1] [--set keep_going=1]
[--set player_update=full]` logs the whole state every tick in the
oracle's statelog format.

State logs: `uv run --no-project --with zstandard python scripts/statelog.py
summary|show|events|diff|rng`. `diff ORACLE PORT` prints the first ticks
that disagree, by field.

Whole-cache gate: `scripts/run-sweep.sh [--changed] WORKTREE` replays every
recorded oracle run under `out/cs/statelog-dev/runs` and prints one row per
run (clean, FAIL, stale, unimpl, incomplete); it exits 1 on any FAIL.
`--changed` reuses a run's cached result while none of the port files it
executed, the build files or the recording changed. Run one at a time per
worktree; parallel replays in one tree race.

Oracle modes: abort mode stops Player.Update at the e0 abort
(Player.cs:21230); full mode (`player_update = full`, strip 0083 and
later) is client-faithful: dedServ false, the client frame replayed before
each tick, separate cosmetic and animation RNG streams. Full-mode gates are
the `v3-*` runs.

## Rules

- Never commit decompiled source, strip patches, game assets or anything
  extracted from a Terraria install, binaries built from game code, or a
  file over 50 MB. Large oracle data goes to cold storage (DEVLOG.md).
- Parity is evidence from the oracle. A focused unit test never proves
  parity; only the stream gate does. Matchers and fixtures are never
  weakened. Integer state matches exactly, float state by bit pattern.
- Unknown or unported effects fail closed (`UNIMPLEMENTED` with the C#
  file and line). Never replace one with a no-op.
- Cite the C# source for ported code (`NPC.cs 74022-74108`); the coverage
  map (`scripts/coverage-map.py`) reads those citations.
- Generated tables and schema includes are never hand-edited; their
  generators write only when the output changes (`gen_common.write_if_changed`).
- Float discipline: `-ffp-contract=off` (already in the Makefile).
- No allocation inside a measured unit; load allocates one arena.
- Runtime behavior uses `key = value` configs (`--conf`, `--set`), never
  environment variables. Exempt: system env (`HOME`, `PATH`, `DOTNET_ROOT`,
  `CUDA_VISIBLE_DEVICES`, `TMPDIR`, `UV_*`) and the build-time
  `LUMINITE_ROOT`. The oracle fork's `TERRARL_*` env vars are known debt;
  only `cs/play.sh` maps config to them.
- A new strip patch says whether it changes simulation: one that does not
  goes in `scripts/sim-neutral-patches.txt` after
  `scripts/oracle-determinism.sh` re-records identical; any other patch
  means re-recording every full-mode run. Install strip patches only with
  `scripts/oracle-install.sh`.
- Tick test binaries link the shared driver objects in `$(OUT)/obj-tick`
  (ASan: `obj-tick-asan`); a new lane rule depends on `$(TICK_DRIVER_STAMP)`
  and links `$(TICK_DRIVER_OBJS)`. Never pass `$(TICK_DRIVER_LINK)` to a
  compile line.
- No emojis, no em dashes. Minimal diffs. Verify before claiming done.

## Training

```bash
make -C hellstone tick-env
cd stardust/train && ./run.sh NAME --binary ../../out/hellstone/tick_env \
  --env-args "--tile-updates 0 --arena 1 --client 0" --envs 512 --gpu 0 --reward hunt_v5
./final_eval.sh NAME 0          # evaluate with the run's own env_args, render a GIF
```

`tick_env` forks one process per world from one loaded save, steps worlds
in futex groups and forks the next episode's child ahead of each reset
(protocol v2). It needs the base scenario under `out/cs/statelog-dev/scen`
(cold storage). `stardust/train/prof.py` times each phase of an update;
`--envonly` measures the env alone. Its locomotion, frozen tile updates and
arena options are outside the verified tick; evaluation and transfer to the
real client run exact.

## Gotchas

- Decompile with tModLoader 1.4.4 `setup-cli.sh decompile`, never raw
  ilspycmd for product code; the strip series is all-or-nothing (apply it
  with `make -C cs strip-oracle`).
- Headless C# oracle: never `new Main()` before FNA initializes; use
  `RuntimeHelpers.GetUninitializedObject`.
- Worldgen pass 0 is Reset, 1 Terrain, 2 Dunes. `WorldGenerator` creates
  fresh `WorldGen._genRand` and `Main.rand` streams from the effective seed
  before every pass; never carry a stream across passes.
- A tick fixture gate or sweep needs the restored data: check that
  `out/cs/tick` and `out/cs/statelog-dev` hold it before trusting a run.
- The checkpoint loader requires the manifest's `chunk_store` and the
  tape's `input` and `tape` paths to be absolute; `verify/golden/relocate.py`
  shows how to point a moved data set at its new home. `identity.json`
  is inside the checkpoint digest, so never rewrite it.
- `.wld` bytes from autoplay differ across same-seed launches only in the
  world GUID (offset 186) and creation timestamp (offset 242).
