# Open divergences: oracle -> hellstone

First bridge: where hellstone's output differs from the decompiled C# oracle.
Resolved work is recorded in git history and `docs/DEVLOG.md`. Four classes:
A product divergence (actionable), B needs new oracle-side evidence,
C recorder/harness fix, D gate improvement.

Last verified: never in this tree (scaffold 2026-08-25). Carried from
archive terraria.c/DEVLOG.md 2026-05-04.

## Open

### 1. Dunes pass (worldgen pass 1) - 7-tile sand rasterization delta (class A)

`DunesAndPyramidLocations` + `DunesBiome` (`Terraria.GameContent.Biomes/
DunesBiome.cs`). For `seed=12345 pass=1 width=4200 height=1200`: headless
raw oracle prints `bb0147af115eb735`, hellstone C port prints
`1f27bbb61623fc14`.

Forensics from the archive (do not re-derive): dungeon setup RNG, dune
count/origin/dimensions, both precomputed `SurfaceMap`s, wind RNG ordering,
and pyramid x all match. The C port misses 7 sand tiles in the sample:
`(1392,279)`, `(1393,278)`, `(1395,275)`, `(1396,275)`, `(1397,275)`,
`(1398,275)`, `(1399,275)`. Likely remaining issue: exact
`ReLogic.Utilities.Vector2D.Lerp` double-to-int edge behavior in
`DunesBiome.PlaceCurvedLine`.

Accept: `verify/parity` worldgen pass-1 fixtures green three-way; gates:
raw `dotnet build` 0 errors, hellstone `make test`, parity 26/26+.
