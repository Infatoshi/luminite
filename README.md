# luminite

Native C/CUDA port of Terraria, hash-verified against the decompiled C# game,
plus a batched simulation and RL tier. Structural sibling of
[netherite](https://github.com/Infatoshi/netherite) (Minecraft 1.11.2).

- `cs/` - decompiled-game oracle workspace (gitignored, regenerated locally)
- `hellstone/` - playable C engine tier (CPU reference, CUDA/Metal later)
- `stardust/` - batched sim + RL trainer tier <!-- ai: Claude -->(CPU worlds, GPU policy; the retired GPU tick is on branch `gpu`)<!-- /ai -->
- `verify/` - parity harness and gates
- `docs/` - bootstrap, gates, scope, history

You must own Terraria on Steam. No decompiled game source, game assets, or
extracted content is committed to this repo; the oracle is regenerated from
your own install. See `docs/BOOTSTRAP.md`.

Quickstart: `make test` (native selftests pass without the oracle), then
`docs/BOOTSTRAP.md` to bring the oracle up.

Agent entry: `AGENTS.md`. Product contract: `SPEC.md`.
