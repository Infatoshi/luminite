# Open divergences: oracle -> hellstone

Where hellstone differs from the decompiled C# oracle, or where a gate is
not yet closed. Resolved work is recorded in git history and `DEVLOG.md`.
Classes: A product divergence (actionable), B needs new oracle-side
evidence, C harness fix, D gate improvement.

Last verified: 2026-09-02 against canonical `17b563b` (pass 24 accepted,
exact prefix 0 through 28).

## Open

### 1. Worldgen passes 29 through 106 (class A, serial prefix)

71 pass bodies are unported. Pass 29 Underworld is the first prefix hole.
Every boundary fixture and RNG sidecar exists, so later passes can be
ported in isolation while the prefix lane advances. Accept per pass:
isolated `[N,N+1)`, prefix `[0,N+1)`, RNG transcript and draw count,
ASan and UBSan, allocator and schema gates.

### 2. Secret-seed modes fail closed (class A, deferred to P2)

Remix, drunk, dont_starve, tenth_anniversary, not_the_bees, for_the_worthy,
no_traps, and zenith return `TR_WG_ERR_UNIMPLEMENTED` before the Granite
count draw. The drunk-seed granite and marble type and wall swap (367/178)
is not implemented. Both wait for the world-mode matrix after pass 106.

### 3. Tick has no native phase (class A, T stream)

No `Main.DoUpdateInWorld` phase has oracle parity. The format-3 tick
schema, oracle scenario and step operations, native loader, and phase
driver are the T stream in `GOAL.md`. Every N, P, PL, I, WU, and E lane
waits on it.

### 4. Prefix acceptance configs carry no RNG sidecar (class D)

`prefix000-029-standard.conf` reports `oracle_rng_transcript_comparison=
UNAVAILABLE` because the sidecar is per pass. A prefix config should chain
every per-pass sidecar so a prefix run also proves transcript parity.

### 5. Luminite oracle C# is only preserved as patches (class C)

`cs/tModLoader/src/tModLoader/Terraria/Luminite*.cs` is gitignored and
preserved through the private `cs/strip/` patch series. New C# lanes
deliver a `.patch`; the promoter must refresh the series after each
integration or the oracle surface is unrecoverable from the repo.

## Resolved in this tree

- Dunes 7-tile sand delta (archive row): closed by the registered-pass
  driver and the 12-row bootstrap matrix (launch gate 8).
- Pass 20 Full Desert 749 frame-coordinate differences: closed by the four
  slope-coercion rules and PlaceTile reset behavior (2026-08-30).
- Pass 22 grass-special TileFrame merge rules: closed (2026-09-01).
- Pass 23 type-165 stalactite KillTile path and four mutable TileFrame
  merge globals: closed (2026-09-01).
