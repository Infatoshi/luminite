# Luminite Setup Guide

Build and run Luminite from a clean checkout using your own legal Steam copy of Terraria 1.4.4.9. Zero Terraria sprites, sounds, text, decompiled C# source, or precompiled binaries are committed to this repository.

## 1. Remote Linux Rig from a Steam Terraria Install

This is the standard end-to-end flow for a headless Linux GPU box (for example Ubuntu 22.04/24.04 with NVIDIA CUDA).

### Step A: Install system build dependencies

```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential clang make pkg-config git \
  libssl-dev libzstd-dev zlib1g-dev libgomp1 \
  ffmpeg dotnet-sdk-8.0
```

- `dotnet-sdk-8.0` is only needed to unpack `.xnb` sprites/SFX from Steam `Terraria/Content` (via `oracle/bootstrap/tools/XnbDump`) or to run the optional C# oracle.
- For GPU RL training (`make nn`), install the NVIDIA CUDA Toolkit (`nvcc`), `libcudnn9-dev` (cuDNN), and `libnccl-dev` (NCCL). No Python, `.venv`, `numpy`, or `pybind11` is required.
- For interactive desktop play (`WITH_SDL=1`), also install `libsdl2-dev` (on macOS: `brew install sdl2 zstd openssl`).

### Step B: Bring your Steam Terraria 1.4.4.9 files to the Linux rig

Pick either option:

**Option 1 (recommended): `rsync` from your desktop Steam install**

| Desktop OS | Steam Terraria install path |
|---|---|
| macOS | `~/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources/` |
| Linux | `~/.local/share/Steam/steamapps/common/Terraria/` |
| Windows | `C:\Program Files (x86)\Steam\steamapps\common\Terraria\` |

Copy `Content/` (and `Terraria.exe` if you also want to extract `Town.json` or build the C# oracle) to the remote Linux box:

```bash
# Run on your desktop machine:
rsync -avh --progress \
  "/path/to/Terraria/Content" \
  "/path/to/Terraria/Terraria.exe" \
  user@remote-linux:~/steam-terraria/
```

**Option 2: Install Terraria directly on the remote Linux box via `steamcmd`**

```bash
sudo apt-get install -y steamcmd
steamcmd +force_install_dir "$HOME/steam-terraria" \
  +login YOUR_STEAM_USERNAME \
  +app_update 105600 validate +quit
```

### Step C: Supply `out/Town.json`

The town NPC name generator reads Terraria 1.4.4.9's `en-US/Town.json` localization file (`TOWN_NAMES_JSON`, default `out/Town.json`). You can extract it from your Steam `Terraria.exe` using the tModLoader bootstrap pipeline (`make -C oracle/bootstrap bootstrap-oracle`) or copy `en-US/Town.json` directly into `out/Town.json`:

```bash
mkdir -p out
cp /path/to/en-US/Town.json out/Town.json
```

### Step D: Build the pure-C CLI, atlas packer, engine, and viewer (zero Python)

No Python is required to build the engine, unpack/pack assets, run tests, profile, or play.

```bash
# 1. Build the native C11 CLI and LATL sprite atlas packer
make -j$(nproc) cli pack-atlas

# 2. Unpack Steam .xnb sprites/SFX, pack out/sprites.atlas (~3.3s in C),
#    unpack golden fixtures, and build the C engine + viewer + CUDA trainer
out/bin/luminite setup \
  --terraria "$HOME/steam-terraria" \
  --town-json "$PWD/out/Town.json"
```

If you prefer to run the build steps explicitly instead of `out/bin/luminite setup`:

```bash
# Unpack .xnb files -> assets/ and pack out/sprites.atlas in pure C
out/csrc/pack_atlas setup \
  --terraria "$HOME/steam-terraria" \
  --town-json "$PWD/out/Town.json"

# Build the C11 engine (all targets) + headless renderer/viewer
make -j$(nproc) TOWN_NAMES_JSON="$PWD/out/Town.json"
make -j$(nproc) viewer TOWN_NAMES_JSON="$PWD/out/Town.json"
```

### Step E: Build the native C/CUDA RL trainer (Linux GPU, zero Python)

Training, evaluation, behavioral cloning, and DAgger all compile into one standalone native C/CUDA binary (`out/csrc/luminite_nn`) invoked directly by `out/bin/luminite`. No Python or `.venv` is needed.

```bash
# Build out/csrc/libluminite_env.so + out/csrc/luminite_nn + out/csrc/luminite_record + out/csrc/merge_lbc
make -j$(nproc) nn TOWN_NAMES_JSON="$PWD/out/Town.json"
```

If cuDNN or NCCL live in custom prefixes rather than `/usr/include` or `/usr/local/cuda`, pass `CUDNN_DIR=/path/to/cudnn NCCL_DIR=/path/to/nccl`.

### Step F: Verify the build

```bash
# Unit tests, worldgen checks, golden 1,024-tick oracle replays, and progression tests
out/bin/luminite gate --quick

# Benchmark 128 parallel environments (headless and client-faithful)
out/bin/luminite profile --envs 128 --client 0 --steps 200
out/bin/luminite profile --envs 128 --client 1 --steps 200
```

## 2. Interactive Play (Linux Desktop and Apple Silicon macOS)

Build the interactive SDL2 viewer with UI and F3 parity HUD enabled behind compile-time knobs:

```bash
# Linux
make -j$(nproc) viewer WITH_SDL=1 WITH_UI=1 WITH_F3=1 TOWN_NAMES_JSON="$PWD/out/Town.json"

# macOS
make -j$(sysctl -n hw.ncpu) viewer WITH_SDL=1 WITH_UI=1 WITH_F3=1 TOWN_NAMES_JSON="$PWD/out/Town.json"

# Launch live playable Terraria 1.4.4.9 in pure C
out/bin/luminite play --seed 42
```

## 3. Training, Evaluation, and Rendering

All RL/BC run configs are flat `key=value` files under `configs/`:

- `configs/prog_t0.cfg`: 159-world fresh-spawn (`t=0`) progression RL with Go-Explore warmstart.
- `configs/prog_t0_anvil.cfg`: High-Anvil progression RL from a calibrated BC soup.
- `configs/boss_eoc.cfg`: Eye of Cthulhu zero-cheat combat RL on unseen holdout worlds.
- `configs/boss_gauntlet.cfg`: 4-boss generalist combat gauntlet (King Slime, Eye of Cthulhu, Queen Bee, Wall of Flesh).

```bash
# Inspect all subcommands and flags
out/bin/luminite help

# Train t=0 progression RL + Go-Explore on GPU 0
out/bin/luminite train configs/prog_t0.cfg --gpu 0

# Train Eye of Cthulhu or the 4-boss gauntlet
out/bin/luminite train configs/boss_eoc.cfg --gpu 0
out/bin/luminite train configs/boss_gauntlet.cfg --gpu 0

# Native C/CUDA offline behavioral cloning (csrc/nn/src/bc.cu)
out/bin/luminite bc configs/prog_t0.cfg \
  --data path/to/demos.lbc --out out/bc/policy.bin \
  --epochs 40 --lr 0.0008 --gpu 0

# Strict full-fidelity unseen-holdout evaluation (client=1, eval_mode=1, zero fast paths)
out/bin/luminite eval configs/prog_t0_anvil.cfg path/to/weights.bin \
  --episodes 64 --client 1 --max-steps 4500 --gpu 0 \
  --record-best out/eval/best_trace.json

# Blind-policy sanity check (--zero-obs 1)
out/bin/luminite eval configs/prog_t0_anvil.cfg path/to/weights.bin \
  --episodes 32 --client 1 --zero-obs 1 --gpu 0

# Render a recorded episode trace to MP4 with real Terraria WAV SFX
out/bin/luminite render out/eval/best_trace.json \
  --out out/eval/best_episode.mp4 --width 960 --height 540 --sfx
```

## 4. Oracle Verification Gates

```bash
# Quick gate (committed golden replays + native tests)
out/bin/luminite gate --quick

# 43 custom adversarial live C# oracle scenarios (requires oracle cache)
out/bin/luminite gate --custom

# Full 2,145-run whole-cache sweep
SNAPBASE=/path/to/port-snap out/bin/luminite gate --all

# Pure-C table generator byte-equivalence and schema selftests (64 tables, 16 checks)
make -j$(nproc) -C csrc gen-equiv tables-check
```

## 5. Git Hygiene

Never commit Terraria assets (`assets/`, `*.png`, `*.wav`, `*.xnb`), `out/`, `Town.json`, `sprites.atlas`, decompiled C# trees (`oracle/bootstrap/tModLoader/`, `oracle/decompiled/`), compiled trainer objects (`csrc/nn/build/`), or checkpoints over 50 MB. All of these are ignored in `.gitignore`.
