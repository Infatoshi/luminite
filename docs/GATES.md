# Product gates (luminite)

**luminite** is the product name: a from-scratch C/CUDA port of Terraria
(hellstone + stardust), hash-verified against the decompiled C# oracle,
plus a batched CUDA RL env (stardust). Structural sibling of netherite.

Agent entry: root `AGENTS.md`. Bootstrap: `docs/BOOTSTRAP.md`.

## The four ship gates

### Gate 1 - oracle
Accept: `cs/` bootstrapped from the local Steam install; tML-patched tree
builds 0 errors and launches; raw headless oracle answers
`--worldgen-clear-hash` / `--worldgen-passes-hash`; `cs/runner` console
answers its CLI; verify/parity runs 26/26 green (no skips).
Status: PARTIAL (2026-08-25). tML decompile + Release build + window launch
re-proven in this tree (`cs/bootstrap.sh`, 0 errors; menu up, Terraria
v1.4.4.9). Full strip series applied and the offline autoplay build drops
straight into a world pinned by `cs/autoplay.yaml`; two same-seed launches
produce .wld files identical except the 16-byte world GUID and creation
timestamp. Still missing: `cs/src` stable copy, `cs/src.raw` raw decompile
with headless hash flags, `cs/runner` console; parity stays skip-BLOCKED
until those land.

### Gate 2 - worldgen parity
Accept: every registered worldgen pass through full world creation hash-matches
the headless oracle per pass, across the committed fixture seeds and sizes.
Status: OPEN. Pass 0 (TerrainPass) at exact parity
(`7fd4bed929ce8365` for seed 12345, 4200x1200, three-way). Pass 1 (Dunes)
ported with a 7-tile divergence (`hellstone/OPEN_DIVERGENCES.md` row 1).
Passes 2+ unported.

### Gate 3 - sim and RL
Accept: stardust batched CUDA tick is bitwise == CPU; PPO trains a real
objective in the batched env and the policy drives the hellstone engine.
Status: OPEN, machinery unbuilt. Archive baseline: terra-rl M3 (PPO over the
headless C# fork, BC-seeded scout policy at 3.0 kills/episode on a 4-slime
cohort) proves the objective shape; stardust replaces the C# sim with the
native port once gate 2 covers a tick slice. Measured C# ceiling this tree
(2026-08-25, M4 Max): 8.8k ticks/s headless single instance, ~3s headless
boot, 51ms in-process snapshot reset, 15.5s rendered boot. See DEVLOG.

### Gate 4 - ops
Accept: one native command runs the short unit pyramid green.
Status: `make test` (root Makefile): hellstone pinned-hash selftests plus
verify/parity. Parity skips (BLOCKED) until gate 1 lands.

```bash
make test
```

## Remaining to stop asking

| # | Remaining | Gate | Class | Host |
|---|-----------|------|-------|------|
| 1 | Oracle bootstrap (`docs/BOOTSTRAP.md`), parity suite green | 1 | grindable | mac |
| 2 | Dunes 7-tile divergence (Vector2D.Lerp edge behavior) | 2 | needs-design | mac |
| 3 | Worldgen passes 2+ into hellstone with per-pass hash gates | 2 | grindable DAG | mac |
| 4 | hellstone tick loop (update, not just worldgen) with tape capture | 2 | needs-design | mac |
| 5 | stardust skeleton: shared `__host__ __device__` core over one tick slice | 3 | needs-design | anvil |
| 6 | Native (C) replacement for verify/parity pytest harness | 4 | grindable | mac |

Do not grind: multiplayer, mod loading, any Terraria version other than the
tML 1.4.4 decompile generation, rendering before tick parity exists.

## Out of scope

- Multiplayer / servers
- tModLoader mod loading (tML is the decompile pipeline, not a runtime)
- Redistribution of decompiled source or game assets (never committed)
- Multi-GPU training (single-GPU pins only, when stardust lands)
