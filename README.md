# luminite

Bit-exact C11 port of Terraria 1.4.4.9 paired with a self-contained native C/CUDA reinforcement learning stack, subsystem profiler, sprite renderer, and playable SDL2 client.

![Luminite 8v8 unseen blind control vs zero-cheat full-obs Eye of Cthulhu kills](docs/demo.gif)

Every world-generation pass (all 107 passes), entity AI, projectile, liquid, lighting, recipe, and RNG draw is verified bit-for-bit against the decompiled C# 1.4.4.9 game. Zero Python in the build, engine, or RL/BC trainer; zero Terraria assets bundled.

## Zero-Divergence Verification

| Gate | Result | Scope |
|---|---:|---|
| Oracle cache sweep | 2,145 / 2,145 | 0 fail, 0 unimpl, up to 2.59M ticks |
| Custom hand-coded | 43 / 43 | Live C# 1.4.4.9 adversarial suite |
| Terraria ID probe | 9,936 / 9,936 | 0 unimpl across items, NPCs, tiles |
| Native test suite | 482 / 482 | Unit, worldgen, 3x golden replays |

## Quickstart (Remote Linux Rig from Steam Terraria)

You must own Terraria 1.4.4.9 on Steam. Copy your Steam `Terraria/Content` folder to your Linux box (or install via `steamcmd +app_update 105600`) and supply `out/Town.json`; see [docs/SETUP.md](docs/SETUP.md) for full step-by-step instructions.

```bash
# 1. Build the pure-C CLI and LATL sprite atlas packer (zero Python)
make -j$(nproc) cli pack-atlas

# 2. Unpack Steam .xnb sprites/SFX, pack out/sprites.atlas, and build engine + trainer
out/bin/luminite setup --terraria "$HOME/steam-terraria" --town-json "$PWD/out/Town.json"

# 3. Verify native tests and golden oracle replays
out/bin/luminite gate --quick

# 4. Benchmark 128-env headless and client-faithful throughput
out/bin/luminite profile --envs 128 --client 0 --steps 200
out/bin/luminite profile --envs 128 --client 1 --steps 200

# 5. Optional: interactive playable C client (Linux x86_64 and Apple Silicon macOS)
make -j$(nproc) viewer WITH_SDL=1 WITH_UI=1 WITH_F3=1
out/bin/luminite play --seed 42
```

![Luminite live playable C client with F3 parity HUD](docs/play_hud.png)

## Training, Evaluation, and Rendering

All native C/CUDA RL training, behavioral cloning, and full-fidelity evaluation live in `csrc/nn/` with flat `key=value` configs in `configs/`:

```bash
# Build the standalone C/CUDA trainer/eval/BC binary (out/csrc/nn, zero Python)
make -j$(nproc) nn

# Train t=0 progression RL + Go-Explore on GPU 0
out/bin/luminite train configs/prog_t0.cfg --gpu 0

# Strict full-fidelity eval (client=1, zero fast paths) + blind zero-obs control
out/bin/luminite eval configs/prog_t0_anvil.cfg WEIGHTS.bin --episodes 64 --client 1 --gpu 0
out/bin/luminite eval configs/prog_t0_anvil.cfg WEIGHTS.bin --episodes 32 --client 1 --zero-obs 1 --gpu 0

# Render a recorded trace at 960x540 (or 1080p60) with real Terraria WAV SFX
out/bin/luminite render TRACE.json --out out/demo.mp4 --sfx

# Fused batched CUDA sprite renderer across 128 live worlds ([B, H, W, 4] + [B, 3, H, W] GPU output)
make -j$(nproc) batch-render
out/bin/luminite batch-render --envs 128 --width 160 --height 120 --steps 200 --gpu 0 --out out/batch_grid.png

# Symbolic Puffer mode (integer tile IDs 0..14, zero pixel rendering, PufferLib-compatible)
out/bin/luminite puffer bench --envs 128 --steps 200
out/bin/luminite puffer train --steps 5000000 --gpu 0
```

### Run Configs

- `configs/puffer.cfg`: Symbolic Puffer mode (`puffer_obs=1`, integer tile IDs `0..14`, zero rendering).
- `configs/prog_t0.cfg`: 159-world fresh-spawn (`t=0`) progression RL with Go-Explore warmstart.
- `configs/prog_t0_anvil.cfg`: High-Anvil progression RL from calibrated BC soup.
- `configs/boss_eoc.cfg`: Eye of Cthulhu zero-cheat combat RL on unseen holdout worlds.
- `configs/boss_gauntlet.cfg`: 4-boss combat gauntlet (King Slime, Eye of Cthulhu, Queen Bee, Wall of Flesh).

## Engine Throughput and Profiler

Measured on `tetra` (AMD Threadripper PRO 9985WX, `out/golden/golden/scen/base-v2/scenario`, `frame_skip=4`, zero fast paths):

| Mode | Throughput | Latency | Hot Subsystems |
|---|---:|---:|---|
| 128 envs headless | 324,454 step/s | 1.30M tick/s | world_tile, liquid, player |
| 128 envs client=1 | 138,043 step/s | 552k tick/s | liquid, client_frame, tile |
| 1T client=1 | 4,962 tick/s | 201.4 us/tick | liquid 34%, client 31% |
| Live SDL2 play | 4,536 FPS | 219.7 us/tick | real-time 60 Hz locked |
| Batch CUDA 160x120 | 1.26M env-fps | 0.101 ms GPU | 36.9k end-to-end step/s |
| Batch CUDA 320x180 | 568k env-fps | 0.225 ms GPU | 32.4k end-to-end step/s |
| Puffer symbolic | 70,881 step/s | 1.81 ms/step | 128 envs, zero render |

## Verified Unseen-Holdout RL Results

All results below are evaluated on strictly disjoint unseen procedural worlds (`eval_mode=1`, `client=1`, zero fast paths, zero step errors, paired against `--zero-obs 1` blind controls):

| Benchmark | Full-Obs | Blind Control | Notes |
|---|---:|---:|---|
| Eye of Cthulhu | 100.0% kill | 0.0% kill | 32/32 unseen kills, 1.59k ticks |
| Wall of Flesh | 11.7% kill | 0.0% kill | Triggers live 5M-tile Hardmode |
| t=0 Progression | 10.22 MS | 1.06 MS | 128 eps, 15.2% Bar, unseen Anvil |

## Repository Layout

Four tracked top-level directories:

- `csrc/`: pure-C11 Terraria 1.4.4.9 engine (`sim/`, `wg/`, `tables/`), native CLI (`cli/luminite.c`), C sprite renderer/atlas packer (`render/`), pure-C table & schema generators (`tools/`), native C/CUDA RL/BC trainer (`nn/`), and unit tests (`tests/`).
- `oracle/`: C# 1.4.4.9 parity harness, golden replay fixtures (`golden/`), and Steam XNB/tModLoader bootstrap tooling (`bootstrap/`).
- `configs/`: flat `key=value` `.cfg` run configs for progression and boss training/evaluation.
- `docs/`: [SETUP.md](docs/SETUP.md) remote-Linux Steam setup guide and demo media.

Gitignored runtime outputs live under `out/` and user-extracted sprites/SFX under `assets/`. Project contracts and history live in [AGENTS.md](AGENTS.md), [SPEC.md](SPEC.md), and [DEVLOG.md](DEVLOG.md).
