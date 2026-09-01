# SCOPE (luminite)

What is in the game, cut, pinned, deferred, or unrecoverable. `SPEC.md`
holds the full contract; this page is the short answer to "is X in?".

## Pinned

- Oracle: Terraria 1.4.4.9 as decompiled by tModLoader 1.4.4 setup-cli
  against a locally owned Steam install. No other version. Anvil Linux
  x86-64 is the canonical oracle host.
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

## In (target)

- hellstone: all 107 worldgen passes, then every scoped tick system in
  oracle phase order, CPU first.
- Data tables (item, NPC, projectile, buff, prefix, tile and wall sets,
  recipes, drops, shops): extracted from the oracle by ID dump, generated
  into C, gated by digest. Never hand typed (`GOAL.md` D3).
- stardust: batched sim over the accepted tick slice, then native PPO.
- verify: parity fixtures, fuzz corpora, tapes, replay.
- Asset metadata that simulation reads (texture dimensions, frame counts).

## Deferred (state kept exact, behavior fails closed)

- Wiring activation. All wire bits, actuators, and generated traps stay
  exact in state. Switch, plate, timer, pump, teleporter, and logic-gate
  execution is a later scope version.
- Crafting behavior, shops behavior, housing, town happiness, fishing,
  angler quests, Journey powers. Tables for these are still extracted.
- World-mode matrix (sizes, evil choices, secret seeds, fuzz) until the
  standard 107-pass prefix closes.

## Cut

- Multiplayer, servers, netcode, PvP, platform services.
- Mod loading. tModLoader is the decompile pipeline, never a runtime dep.
- Menus, character and world selectors, chat, bestiary and map UI.
- Native `.wld` and `.plr` compatibility (the oracle can import a save
  into a canonical checkpoint).
- Rendering, audio, and input shell until tick parity exists; then CPU
  raster first. They can never change simulation state.

## Unrecoverable / known hazards

- The Luminite oracle C# files under `cs/tModLoader/src/tModLoader/Terraria/
  Luminite*.cs` live in a gitignored tree. They are preserved as the
  `cs/strip/` patch series in the private archive. Every C# lane must
  deliver a patch, and the promoter must refresh the series.
- The terra-rl instrumented headless fork exists only as strip patches plus
  agent code in the private archive.
- A standalone decompiled build outside tML's content registry NPEs on
  missing assets. Assets come from the Steam install at run time.
