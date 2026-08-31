# SCOPE (luminite)

What is in the game, cut, pinned, open, or unrecoverable.

## Pinned

- Oracle: Terraria as decompiled by tModLoader 1.4.4 setup-cli against a
  locally owned Steam install. No other Terraria version.
- Hash contract: nine-field FNV-1a tile hash, defined by
  `hellstone/src/world/world.c`, mirrored by the oracle flags.
- Determinism: `-ffp-contract=off` in C; counter/hash-based runtime RNG in
  stardust; CPU==CUDA bitwise.
- Legal: no decompiled source, game assets, or patch context lines committed.

## In (target)

- hellstone: worldgen passes, then tick systems in oracle order, CPU first.
- stardust: batched sim over a hellstone tick slice, then native PPO.
- verify: parity fixtures now; tapes + replay when the tick loop exists.

## Cut

- Multiplayer, servers, netcode.
- Mod loading. tModLoader is the decompile pipeline, never a runtime dep.
- Audio, menus, Steam/social integration (terra-rl strip list is the
  reference for what a headless build drops).
- Rendering until tick parity exists; then CPU raster first.

## Unrecoverable / known hazards

- The terra-rl instrumented headless fork (shm ring buffer, snapshot reset)
  exists only as strip patches + agent code in the private archive. Rebuild
  from there if the RL loop needs the C# game as a stand-in before stardust.
- A standalone decompiled build outside tML's content registry NPEs on
  missing assets. Assets come from the Steam install at run time.
