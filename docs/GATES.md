# Product gates (luminite)

**luminite** is the product name: a from-scratch C/CUDA port of Terraria
1.4.4.9 (hellstone + stardust), verified by exact checkpoint parity against
the decompiled C# oracle, plus a batched CUDA RL env (stardust). Structural
sibling of netherite.

Agent entry: root `AGENTS.md`. Bootstrap: `docs/BOOTSTRAP.md`. Overnight
program and stream definitions: `GOAL.md`. Completion DAG: `SPEC.md`.

## The four ship gates

### Gate 1 - oracle authority
Accept: one frozen oracle identity (binary, source, content, registry,
schema, numeric mode, calendar, locale) reproduces every committed fixture
from two fresh processes; restore changes no semantic byte.
Status: CLOSED for world generation (2026-08-27). The format-2 checkpoint
covers 2,719 fields and 29 object layouts. All 108 standard boundaries are
captured under `out/cs/schema-v2-20260827/standard/`, every suffix run
matches, and opt-in RNG sidecars exist for every pass. OPEN for the tick:
the format-3 tick schema, scenario builder, phase stepper, tape runner, fuzz
echo server, and table dumper are the T stream in `GOAL.md`.

### Gate 2 - world generation parity
Accept: all 107 registered passes match the oracle in isolation and as one
native prefix from boundary 0, for the standard fixture; then the world
matrix (sizes, evil choices, secret seeds, edge seeds, fuzz corpus).
Status: OPEN. 36 of 107 exact pass bodies. The exact native prefix is
passes 0 through 28 (boundary 29). Pass 29 Underworld is the first hole.
Promotion gate: `make -C hellstone accept ACCEPT_CONF=ABS` (68 to 90 s).

### Gate 3 - tick, sim, and RL
Accept: every scoped tick system matches the oracle per phase and per tape;
stardust CPU equals hellstone by bit pattern; CUDA equals CPU; one policy
artifact runs in stardust, hellstone, and the oracle.
Status: OPEN, machinery under construction. Fixed entity pools exist. No
native tick phase has oracle parity. Oracle C# ceiling: 8.8k ticks/s
headless, 3 s boot, 51 ms snapshot reset.

### Gate 4 - ops
Accept: one native command runs the short pyramid green, and every stream
has the five harness commands from `GOAL.md` section 3 inside budget.
Status: `make test` is green. Worldgen has `accept-fast` (1.0 s),
`accept-exact` (6.6 s), `accept-inspect`, and `accept`. Other streams: open.

## Remaining, by stream

| Stream | Remaining | Host |
|--------|-----------|------|
| W | Passes 29 through 106 into the exact prefix, then P2 modes | anvil |
| T | Format-3 tick schema, tick oracle ops, native tick loader and phase driver | anvil |
| C | 12 generated ID tables with digest gates | anvil |
| F | 6 pure-function fuzz groups | anvil |
| N, P, PL, I, WU | Phase parity per AI style, projectile style, player phase, item, world subsystem | anvil |
| E | Full-tick tapes | anvil |
| A | Asset metadata table | anvil |
| S | Stardust lift, CPU then CUDA | anvil |

Do not grind: multiplayer, mod loading, any Terraria version other than the
tML 1.4.4 decompile generation, rendering before tick parity exists.

## Out of scope

- Multiplayer / servers
- tModLoader mod loading (tML is the decompile pipeline, not a runtime)
- Redistribution of decompiled source or game assets (never committed)
- Multi-GPU training (single-GPU pins only, when stardust lands)
