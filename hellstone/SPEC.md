# hellstone (SPEC)

Playable C engine tier. Parallels netherite/magma. Owns the world, world
generation, tick, checkpoint codec, and (later) input and raster path. The
CPU backend is the reference; CUDA and Metal backends arrive after tick
parity. Root `SPEC.md` holds the product contract. This file holds the
engine-tier facts an agent needs before editing `hellstone/`.

## Current coverage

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

## Contracts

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

## Build and gates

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
