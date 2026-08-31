# cs/ - C# oracle workspace

The decompiled Terraria game is the behavioral source of truth for the port.
Everything decompiled is gitignored and regenerated from your own Steam
install; see `docs/BOOTSTRAP.md`. Never commit decompiled source or assets.

## Layout

```
cs/
├── tModLoader/    # decompile pipeline clone (gitignored, tag 1.4.4)
├── src/           # tML-patched decompile, builds + launches (gitignored)
├── src.raw/       # raw ilspycmd decompile, hand-fixed, headless hash flags (gitignored)
├── decomp/        # raw ilspycmd output staging (gitignored)
├── fna/           # vendored FNA (gitignored, from tML submodules)
├── relogic/       # vendored ReLogic (gitignored)
├── buildtasks/    # vendored tModLoader.BuildTasks (committed, MIT)
├── runner/        # small .NET console oracle (source committed, bin/obj ignored)
├── build.sh       # build cs/src + macOS dylib fixes + launch
├── build-raw.sh   # build cs/src.raw + dylib fixes + launch (forwards CLI args)
└── WorkspaceInfo.targets
```

## Oracle surfaces consumed by verify/parity

- `runner/bin/Release/net8.0/tr_oracle`: `random <seed> <count>`,
  `unified <seed> <ticks>`, `world-empty-hash <w> <h>`,
  `worldgen-pass-hash <seed> <w> <h>`.
- `src.raw/bin/Release/net8.0/Terraria`: `--worldgen-clear-hash <w> <h>`,
  `--worldgen-passes-hash <seed> <last-pass-index> <w> <h>`.

Headless oracle rules (from the archive DEVLOGs): never `new Main()` before
FNA initializes; use `RuntimeHelpers.GetUninitializedObject`. Skip
`Cloud.addCloud()` only under `Main.dedServ = true` (it has its own static
random). Reproduce `WorldGen.Reset()`'s full RNG prelude before any pass
under test.

`TERRARIA_GAME_DIR` overrides the game install path in the build scripts;
default is the macOS Steam install Resources dir.
