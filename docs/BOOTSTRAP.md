# docs/BOOTSTRAP.md - zero to oracle

Brings up the `cs/` oracle from a legally owned Steam Terraria install.
Everything under `cs/` that this produces is gitignored (decompiled source
is never committed). Requires: Terraria owned and launched once on Steam,
.NET 8 SDK (`brew install dotnet@8`), git, a few GB of disk.

## 1. Decompile (tModLoader pipeline -> cs/src/)

Proven on macOS Apple Silicon in terra-rl M1a. The buildable tree is the
tModLoader-augmented source (FNA-wired); the plain `src/Terraria` csproj is
Windows-only.

```bash
cd cs/
git clone --branch 1.4.4 --depth 1 https://github.com/tModLoader/tModLoader.git tModLoader
(cd tModLoader && git submodule update --init --recursive)

STEAM_DIR="$HOME/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources"
(cd tModLoader && ./setup-cli.sh decompile --no-prompts --plain-progress --terraria-steam-dir "$STEAM_DIR")
(cd tModLoader && ./setup-cli.sh regen-source --no-prompts --plain-progress)

dotnet build tModLoader/src/tModLoader/Terraria/Terraria.csproj -c Release --nologo -v minimal /p:BuildTasksTaskFactory=
```

Runtime needs the game assets next to the binary (symlink, do not copy):

```bash
BIN=cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0
ln -sfn "$STEAM_DIR/Content" "$BIN/Content"
```

On macOS, bake `@loader_path` rpaths into the FNA native dylibs
(`libFNA3D.0.dylib`, `libFAudio.0.dylib`, `libtheorafile.dylib` under
`$BIN/Libraries/Native/OSX`); the hardened runtime ignores
`DYLD_LIBRARY_PATH`. `cs/build.sh` shows the full idempotent fix.

Then copy the patched tree into its stable home: `cs/src/` (the archive
copied `tModLoader/src/TerrariaNetCore/Terraria/`; either layout works, but
`verify/parity` expects oracles under `cs/`, not inside the tModLoader clone).

## 2. Raw decompile (ilspycmd -> cs/src.raw/, cs/decomp/)

The pristine oracle workspace. NOT for product code: the raw output needed
158 -> 0 error hand-fixes in the archive (ctor `_002Ector` rewrites,
`op_Implicit`/`op_Explicit` cast rewrites, deleted WeGame/Steam social files
plus `Stubs.cs`). Regenerate and re-apply those fixes; the headless hash
flags (`--worldgen-clear-hash`, `--worldgen-passes-hash`) live here.

```bash
dotnet tool install -g ilspycmd   # archive used ilspycmd 9.1
ilspycmd "$STEAM_DIR/Terraria.exe" -o cs/decomp    # 1499 .cs files expected
```

`cs/build-raw.sh` builds `cs/src.raw` and launches with the macOS dylib
fixes and the Steam `Content/` symlink already wired.

## 3. Runner oracle (cs/runner/)

Small .NET console mirroring oracle semantics inline (the fast surface
`verify/parity` diffs against). Not in the archive; re-derive from
`docs/DEVLOG.md` entries and the parity compare scripts' CLI contract:
`random <seed> <count>`, `unified <seed> <ticks>`, `world-empty-hash <w> <h>`,
`worldgen-pass-hash <seed> <w> <h>`.

## 4. Gate

```bash
make test                        # hellstone pinned hashes (already green)
cd verify/parity && uv run pytest -q   # 26/26 once cs/ is up; skips until then
```

## Strip patches (optional, private)

The terra-rl strip patch series lives in the private archive at
`research/terraria-worldmodel-archive/terra-rl/strip/`. Patch context lines
are decompiled source, so the series is never committed here. Copy patches
0001-0011 into the gitignored `cs/strip/`, then:

```bash
make -C cs strip-oracle     # apply series + rebuild (offline, splash-free)
bash cs/play.sh             # launch straight into a world per cs/autoplay.yaml
```

`cs/autoplay.yaml` pins the world seed/name/size/evil/difficulty, player,
and window size so repeated launches start from an identical world (NPC
spawn ranges derive from the view rect, so window size is pinned too).
Run dirs land in `out/cs/runs/<ts>/`; with `exit.delete_world: false` the
`.wld` survives for hash comparison across runs.
`TERRARL_REPLAY_PATH=actions.csv bash cs/play.sh` replays a recorded action
trace at 60fps (strip patch 0011 M10 block).

## anvil note

CUDA tiers target anvil later. A working anvil oracle copy now exists at
`anvil:~/dev/luminite/cs` (user-local dotnet 8.0.424 in `~/dotnet`, Content
at `~/luminite-steam/terraria/Content`, Mac Steam paths fixed in
`src/WorkspaceInfo.targets`). The oracle bootstrap is macOS-proven; a fresh
Linux oracle run needs a Linux Steam install's `Terraria.exe` and
`Content/` (`TERRARIA_GAME_DIR` override). GPU etiquette: preflight
`nvidia-smi`, one GPU had a co-tenant at 100% util on 2026-08-25.
