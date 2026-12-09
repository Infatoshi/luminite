# luminite

Bit-exact C11 port of Terraria 1.4.4.9 paired with a self-contained native C/CUDA reinforcement learning stack, subsystem profiler, sprite renderer, and playable SDL2 client.

![Luminite 8v8 unseen blind control vs zero-cheat full-obs Eye of Cthulhu kills](docs/demo.gif)

Every world-generation pass (all 107 passes), entity AI, projectile, liquid, lighting, recipe, and RNG draw is verified bit-for-bit against the decompiled C# 1.4.4.9 game.

## Zero-Divergence Verification

| Gate | Result | Scope |
|---|---:|---|
| Oracle cache sweep | 2,145 / 2,145 | 0 fail, 0 unimpl, up to 2.59M ticks |
| Custom hand-coded | 43 / 43 | Live C# 1.4.4.9 adversarial suite |
| Terraria ID probe | 9,936 / 9,936 | 0 unimpl across items, NPCs, tiles |
| Native test suite | 482 / 482 | Unit, worldgen, 3x golden replays |

## Quickstart

You must own Terraria 1.4.4.9 on Steam. No game sprites, sounds, text, or decompiled C# files are committed to this repository; see [docs/SETUP.md](docs/SETUP.md) for asset extraction details.

```bash
# 1. Extract your Steam Terraria sprites/SFX + Town.json and build everything
make cli
out/bin/luminite setup --terraria "/path/to/Terraria"

# 2. Verify native tests and golden oracle replays
out/bin/luminite gate --quick

# 3. Profile single-thread and multi-thread tick breakdown
out/bin/luminite profile --client 1 --ticks 200 --threads 1,8

# 4. Play Terraria 1.4.4.9 live in pure C (Linux x86-64 and Apple Silicon macOS)
out/bin/luminite play
```

![Luminite live playable C client with F3 parity HUD](docs/play_hud.png)

## Training, Evaluation, and Rendering

All RL training, behavioral cloning, and full-fidelity evaluation live inside `train/` with YAML configs in `configs/` and zero external repository dependencies:

```bash
# Train t=0 progression RL + Go-Explore on GPU 0
out/bin/luminite train configs/prog_t0_anvil.yaml --gpu 0

# Strict full-fidelity eval (client=1, zero fast paths) + blind zero-obs control
out/bin/luminite eval configs/prog_t0_anvil.yaml WEIGHTS.bin --episodes 64 --client 1 --gpu 0
out/bin/luminite eval configs/prog_t0_anvil.yaml WEIGHTS.bin --episodes 32 --client 1 --zero-obs 1 --gpu 0

# Render a recorded trace at 960x540 (or 1080p60) with real Terraria WAV SFX
out/bin/luminite render TRACE.json --out out/demo.mp4 --sfx
```

### Run Configs

- `configs/prog_t0.yaml`: 159-world fresh-spawn (`t=0`) progression RL with Go-Explore warmstart.
- `configs/prog_t0_anvil.yaml`: high-Anvil progression RL from calibrated BC soup.
- `configs/boss_eoc.yaml`: Eye of Cthulhu zero-cheat combat RL on unseen holdout worlds.
- `configs/boss_gauntlet.yaml`: 4-boss combat gauntlet (King Slime, Eye of Cthulhu, Queen Bee, Wall of Flesh).

## Engine Throughput and Profiler

Measured on `tetra` (AMD Threadripper PRO 9985WX, `out/golden/golden/scen/base-v2/scenario`, `frame_skip=4`, zero fast paths):

| Mode | Throughput | Latency | Hot Subsystems |
|---|---:|---:|---|
| 128 envs headless | 324,454 step/s | 1.30M tick/s | world_tile, liquid, player |
| 128 envs client=1 | 138,043 step/s | 552k tick/s | liquid, client_frame, tile |
| 1T client=1 | 4,962 tick/s | 201.4 us/tick | liquid 34%, client 31% |
| Live SDL2 play | 4,536 FPS | 219.7 us/tick | real-time 60 Hz locked |

## Verified Unseen-Holdout RL Results

All results below are evaluated on strictly disjoint unseen procedural worlds (`eval_mode=1`, `client=1`, zero fast paths, zero step errors, paired against `--zero-obs 1` blind controls):

| Benchmark | Full-Obs | Blind Control | Notes |
|---|---:|---:|---|
| Eye of Cthulhu | 100.0% kill | 0.0% kill | 32/32 unseen kills, 1.59k ticks |
| Wall of Flesh | 11.7% kill | 0.0% kill | Triggers live 5M-tile Hardmode |
| t=0 Progression | 10.22 MS | 1.06 MS | 128 eps, 15.2% Bar, unseen Anvil |

## Repository Layout

- `hellstone/`: C11 Terraria 1.4.4.9 engine (worldgen, tick, collision, AI, liquids, lighting), `libhellstone_env.so`, `terraria_render`, `luminite_profile`, and `luminite_play`.
- `train/`: self-contained native C/CUDA RL trainer (`pufferlib.cu`, `bc.cu`, `MinGRU`, asymmetric critic, Go-Explore) and Python launch/eval scripts.
- `configs/`: YAML configs for progression and boss training/evaluation.
- `tools/`: unified `out/bin/luminite` CLI driver.
- `scripts/`: legal Steam asset unpacker (`setup_assets.py`), automated render checker (`check_render.py`), mosaic/SFX tools, and build scripts.
- `verify/`: golden oracle replay fixtures and parity verification harnesses.
- `docs/`: [SETUP.md](docs/SETUP.md) asset extraction guide and rendered demo media.
- `assets/`: gitignored user-extracted Terraria PNG sprites and WAV sound effects.

Project contracts and history live in [AGENTS.md](AGENTS.md), [SPEC.md](SPEC.md), [GOAL.md](GOAL.md), and [DEVLOG.md](DEVLOG.md).
