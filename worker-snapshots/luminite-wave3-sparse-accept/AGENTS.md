# luminite (AGENTS.md)

Home: **Anvil-primary** - canonical at `anvil:~/dev/luminite`.

Run all correctness work on Anvil. This includes world generation, mob AI,
oracle capture, C and CUDA simulation parity, worker edits, builds, tests,
profiles, and acceptance runs. CPU load is not a reason to move correctness
work to the Mac. Use `nice` when unrelated CPU jobs need priority.

The MacBook is the control plane. Use it to issue SSH commands and review
small evidence files. It can keep the Steam decompile/bootstrap source and
run platform-specific Mac rendering work. A Mac result is never a
correctness golden.

Git remote: none yet. Anvil owns the current project source. Do not sync the
Mac project tree over Anvil. After an accepted milestone, measure and pull
only the changed source, docs, and small evidence files that the Mac needs.
The `cs/tModLoader/` tree is machine-local on both boxes and stays ignored.
Anvil builds and validates its own tree. Note: Anvil's
`src/WorkspaceInfo.targets` carries Anvil-local Steam paths.

This file is the **only agent entry**. Do not hunt other root markdown for
instructions. How-tos live under `docs/`. Product history lives in
`DEVLOG.md`. Living contracts stay next to the code they govern.

## Platform support

| OS | Role |
|----|------|
| **Linux x86_64 (anvil)** | Canonical host. Full stack: oracle builds, hellstone CPU, verify, later CUDA + stardust training (sm_120). |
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
| Product architecture and target | `SPEC.md` (has `>>> NEXT`) |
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
make assets TERRARIA_CONTENT=/absolute/Content
make clean
```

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
- Generate `hellstone/src/checkpoint/section_fields.inc` and the four
  `hellstone/src/worldgen/schema_*.inc` tables from the canonical format-2
  schema. Never hand-edit them. The schema hash can change when census
  evidence changes. Do not hard-code an older hash.
- `make -C hellstone schema-wg-check` must pass. `all` and `test` run this
  check. Use `uv run --no-project python` for the generator.
- The fixed simulation and pass objects have no allocator imports. Worldgen
  load allocates one caller-owned 512 MiB arena. Load and teardown can call
  allocators. Pass execution cannot.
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
