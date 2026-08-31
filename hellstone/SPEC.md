# hellstone (SPEC)

Playable C engine tier. Parallels netherite/magma. Owns the tick, world,
input, and (later) raster path. The CPU backend is the reference; CUDA and
Metal backends consume the same scene and arrive only after tick parity.

## Current coverage

| Module | Source of truth | Status |
|--------|-----------------|--------|
| `src/random/` | `System.Random` | Bit-exact, parity-proven (archive) |
| `src/unified_random/` | `Terraria.UnifiedRandom` | next/max/range/double/peek/bytes, parity-proven (archive) |
| `src/world/` | `Terraria.Main.tile` + `WorldGen.clearWorld` | Tile store + nine-field FNV-1a hash, parity-proven (archive) |
| `src/worldgen/` | `Terraria.GameContent.Biomes` + `WorldGen` | Pass 0 (TerrainPass) exact; pass 1 (Dunes) 7-tile divergence open; passes 2+ unported |

## Contracts

- The nine-field FNV-1a tile hash in `src/world/world.c` is THE hash both
  oracle surfaces mirror. Change it only with a verify/parity re-derivation
  in the same milestone.
- Worldgen parity requires reproducing `WorldGen.Reset()`'s RNG prelude
  (weather, tree/cave/background rolls, beach and dungeon draws) before the
  pass under test. See root `AGENTS.md` gotchas.
- `-ffp-contract=off` always (Makefile owns this).
- Dump tools in `tests/` are the parity surface: one CLI, stdout hash or
  sample stream, no other output. `verify/parity/compare/` diffs them
  against the oracle.

## Build and test

```bash
make -C hellstone        # dump tools -> ../out/hellstone/
make -C hellstone test   # pinned oracle-verified hash selftests
```

Pinned goldens live in the Makefile test target and in root `SPEC.md`.
