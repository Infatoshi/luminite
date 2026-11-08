# luminite

Native C port of Terraria 1.4.4.9 (single player, dedicated-server and
client-faithful tick), verified bit for bit against the decompiled C# game,
plus a batched CPU environment and a PPO trainer for agents that play it.
Hellstone is the C port; stardust is the environment and trainer.

- `hellstone/` - the C port: world generation (all 107 passes), the tick, tools and tests
- `stardust/` - tick_env batching and the PyTorch PPO trainer (`train/`), with the
  latest policies in `stardust/train/runs/cpu1` and `cpu2`
- `verify/` - parity harnesses, census scanners, and `golden/`, three recorded
  oracle runs that `make test` replays
- `cs/` - oracle workspace scripts and the client harness (the decompiled game
  itself is never committed)
- `scripts/` - sweep, lane and coverage tooling that needs the oracle data

Build and test on Linux x86-64 (gcc or clang, make, OpenSSL and zstd headers,
`uv`, `zstd`):

```bash
make test TOWN_NAMES_JSON=/path/to/Town.json
```

`Town.json` is game text, so it is not in git: take
`Terraria/Localization/Content/en-US/Town.json` from your own tModLoader
1.4.4.9 install or decompile. `make test` unpacks the small oracle data in
`verify/golden` (70 MB: table dumps, the standard world's worldgen capture,
three recorded tick runs) into `out/`, runs about 475 native tests and
replays the tick runs against the oracle's records (about 40 s at -j8).
The rest of the oracle data (tick fixtures, all recorded runs) is listed in
DEVLOG.md under "Cold storage". You must own Terraria to rebuild the oracle.

Agent entry: `AGENTS.md`. Product contract: `SPEC.md`. State and history:
`DEVLOG.md`. Goal: `GOAL.md`.
