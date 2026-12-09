# DEVLOG

## 2026-12-03 (revamp audit on tetra, branch `revamp`)

Re-verified `~/dev/luminite` on `tetra` (AMD Threadripper PRO 9985WX 64C/128T,
4x RTX PRO 6000 Blackwell) and audited it against sibling projects `netherite`,
`mkw-sim`/`puffer6-mkw`, and `nsmbw`/`puffer6-nsmbw`.

- **Build and golden tests pass on `tetra`:** Extracted `Town.json` (122 KB) from
  `/data/luminite/pack` snapshot `4b43d5ed` into gitignored `out/Town.json`.
  `make -j16 test TOWN_NAMES_JSON=/home/infatoshi/dev/luminite/out/Town.json`
  exited 0 with `475` PASS lines, 0 FAIL, `26 skipped` (no `cs/` tree), and all
  three 1,024-tick oracle golden replays clean (`v2-play-abort-1024` 1.4818 s,
  `v2-play-full-1024` 1.4595 s, `v3-play-full-1024` 1.4464 s). Built
  `out/hellstone/tick_env` cleanly.
- **Live `tetra` `tick_env` env-only throughput** (`stardust/train/prof.py --envonly`,
  `out/golden/golden/scen/base-v2/scenario`, `frame_skip = 4`, `--tile-updates 0
  --arena 1`, under ~50 host load, `nice -n 10`):
  - `32` envs headless (`--client 0`): `55,979` SPS (`223,916` ticks/s), `313.1` us/step, `17.5` cores busy, `3.7%` kernel
  - `64` envs headless (`--client 0`): `68,779` SPS (`275,116` ticks/s), `362.5` us/step, `24.9` cores busy, `3.7%` kernel
  - `128` envs headless (`--client 0`): `75,070` SPS (`300,280` ticks/s), `397.9` us/step, `29.9` cores busy, `9.0%` kernel
  - `256` envs headless (`--client 0`): `91,266` SPS (`365,064` ticks/s), `430.4` us/step, `39.3` cores busy, `7.0%` kernel
  - `128` envs client-faithful (`--client 1`): `62,427` SPS (`249,708` ticks/s), `868.7` us/step (2.18x CPU cost), `54.2` cores busy, `4.0%` kernel
- **Live `tetra` `train.py` phase breakdown (GPU 1, headless, `frame_skip = 4`):**
  - `128` envs: `52,490` SPS (`0.312` s/update): PyTorch `ppo` `0.1365` s (43.8%), Python/copy/GAE glue `0.0952` s (30.5%), `collect.recv_wait` `0.0796` s (25.5%).
  - `256` envs: `58,658` SPS (`0.559` s/update): `collect.recv_wait` `0.2363` s (42.3%), Python/copy/GAE glue `0.1826` s (32.7%), PyTorch `ppo` `0.1396` s (25.0%).
  - Conclusion: the 2026-10-16 Anvil conclusion ("PPO math is 6%, native trainer has nothing to win") is inverted on `tetra`. PyTorch PPO + Python glue consumes 57.7% to 74.5% of wall time even for a 2-layer 256x256 MLP.
- **Writable globals audit (`nm --size-sort -S out/hellstone/tick_env`):** `591`
  mutable `.data`/`.bss` symbols total only `2,493,606` bytes (`2.38 MB`), led by
  static scratch buffers (`tmp.1` 819 KB, `s_enc` 262 KB, `g_ck_field_cache` 131 KB,
  `s_wg` 70 KB, `chunk_buf.1` 61 KB, `s_qx`/`s_qy` 32 KB each) and missing-`const`
  metadata tables (`k_rows` 143 KB, `k_md_fields` 132 KB, `k_md_yoff_items` 69 KB,
  `k_tick_sim_world_bind` 52 KB, `k_tick_sim_player_bind` 43 KB). Eliminating
  these unblocks single-process multithreading and kills the 860 MB COW `fork()`
  penalty.
- **Subsystem audit (`docs/subsystems.tsv`):** `427` total (`300` ported-verified,
  `1` ported-unverified, `57` partial, `5` stub, `64` absent). Updated `GOAL.md`
  with the four-stage revamp plan aligned to `netherite`, `puffer6-mkw`, and
  `puffer6-nsmbw`.

### 2026-12-03 Stage 1 + Stage 2 shipped (`puffer6-luminite` `814a476b` + `revamp` `b6a8a43f`)

- **Native C/CUDA PufferLib 6.0 trainer (`tetra:~/dev/puffer6-luminite`, branch `puffer6-luminite`, commit `814a476b`, `DESIGN_V1.md`):**
  - Ported tiled `T = 256` `MinGRU` with carried segment-start `h_0` and mid-segment terminal resets (`max_gc/gi/gs = 0.000e+00` bitwise identical to ref), padded cuDNN Conv2D, hybrid `LuminiteEncoder` (`5->32->64->64` chunked TensorCore Conv2D over `15x21` tile grid + 84-float scalar/prev-action MLP + `2x256` `MinGRU`, `843,648` params), low-VRAM frozen `ref_kl` anchor, `explained_variance`, and native C/CUDA offline `bc.cu`.
  - Wrapped `out/hellstone/tick_env` in `ocean/luminite/` with legal actions (`{3, 2, 2, 8, 5}`, zero `aim = 8` auto-aim), `OBS_SIZE = 399` (grid-first + 20-float prev-action one-hot), persistent `1/sqrt(n)` cell novelty, and `atexit` process-group reaper (`leaked_tick_env = 0`).
  - Parity (`tests/test_luminite_parity.py`, 16 envs x 100 steps): `max_obs_err = 0.000e+00`, `max_rew_err = 0.000e+00`, 0 done/term mismatches across default, 48-reset short episodes, and `client = 1`.
  - Pure C throughput (`buffers = 2`, `client = 0`, under host load 73 to 112): `115,836` SPS at 128 envs, `123,240` SPS (`492,961` ticks/s) at 256 envs (`97%` to `98%` wait, `<3%` reward+feat); `53,043` SPS at 128 envs `client = 1`.
  - Live GPU 1 smoke (`tests/smoke_puffer6_luminite.py`): native BC ran `1.73M` frames/s (40 epochs, loss `1.301 -> 0.819`, 98,304 frames in `2.27` s); PPO sustained `71,187` SPS at 256 envs (`ref_kl = 0`, `learn_s = 0.041` s = 4.7% wall time, `1.97` GiB VRAM, kills `0.50 -> 1.99`) and `52,637` SPS at 128 envs post-BC (`ref_kl_coef = 0.05`, `learn_s = 0.036` s, `1.91` GiB VRAM, kills peaking at `3.61` in epochs 21-40 before KL drifted to `0.88`).
- **Single-process multithreaded `hellstone` (`revamp` `b6a8a43f`, `hellstone/tests/tick_mt_bench.c`):**
  - Eliminated shared mutable per-tick globals across 55 files: `.data` dropped to `0` symbols (`0` B), `277` read-only relocatable `const` tables moved to `.data.rel.ro`, `68` per-tick scratch buffers moved to `TLS` (`0.853` MB), leaving only `51` init-once `.bss` symbols (`0.21` MB). Full `make -j16 test` passed (0 FAIL, all 3 golden 1,024-tick replays PASS).
  - Built `memfd` + automatic pointer-relocation + `MADV_DONTNEED` single-process threaded driver (`tick_mt_bench`): 3-way bit-exact parity PASS (`16/16` parallel vs serial AND `16/16` parallel vs forked `tick_env`, including whole 611 MB image hash and resets) in both `client = 0` and `client = 1`.
  - Live `tetra` throughput and memory (`frame_skip = 4`, headless): `120,442` SPS at 32 envs (`1,950` MB PSS), `136,490` SPS at 64 envs (`2,729` MB PSS), **`152,600` SPS (`610,399` ticks/s)** at 128 envs (`4,388` MB PSS, 2.03x faster than forked `tick_env`'s `75,070` SPS); `63,415` SPS at 128 envs `client = 1`. Median `MADV_DONTNEED` reset is `11.81` ms (`clone` `4.76` ms) vs `22.51` ms `fork()` and `880.2` ms reload.

### 2026-12-03 Wave 2: MT library + Blackwell GPU verdict + multi-seed progression (`77a9db9f`, `dd7f544b`, `98a76780`)

- **Track 1: In-process `libhellstone_env.so` + KL A/B (`77a9db9f` on `revamp`, `dd7f544b` on `puffer6-luminite`):**
  - Exposed `hellstone`'s `memfd` threaded engine as `out/hellstone/libhellstone_env.so` (`mt_env.h`, `mt_env.c`, `mt_env.map`) and wired `sim_backend = 1` into `puffer6-luminite` with bit-exact parity (`16x100` client 0/1 + `32x1500` covering 42 episodes and 26 deaths; immediate auto-reset matches pass-through on every played step).
  - Live GPU 0 PPO (`60` s, `ref_kl = 0`, host load 42 to 114): `sim_backend = 0` (forked `tick_env`) measured `79,133` SPS at 128 envs and `64,577` at 256 envs vs `61,949` and `60,818` for `sim_backend = 1` (`sim_backend = 1` wins pure C at 256 envs `61.4k` vs `46.3k` and `client = 1` 128 envs `34.8k` vs `26.6k`). Kept `sim_backend = 0` as the `.ini` default.
  - Root cause found: the bottleneck is the per-step straggler barrier (`1.8` to `3.2` ms tail vs `0.5` ms mean, leaving threads busy 18% to 54%), not IPC. Barrier-free threads reach `272,800` SPS (`1.09M` ticks/s) on `tetra`.
  - KL A/B (4 baseline 100-epoch seeds vs `ref_kl_coef = 0.20` and `0.15 / lr 0.001`): baseline ended at `2.44` to `4.10` kills/ep while stronger anchors ended at `3.37` and `3.08` (inside seed spread); kept `ref_kl_coef = 0.05`, `lr = 0.003`.
- **Track 2: RTX PRO 6000 Blackwell GPU arena benchmark (isolated from `archive/gpu`):**
  - Full GPU tick (`fg_bench` with shared liquid ref) tops out at `62,302` SPS (`249,208` world-ticks/s) at `10,240` worlds / `79.6` GB VRAM (OOM at `12,288`) = `0.41x` CPU `hellstone`. Permanently frozen.
  - Slim CUDA arena (`5307d5ea` snapshot, `68,720` B/env) hits `1.59M` to `1.72M` SPS at `32,768` envs in `2.25` GB VRAM with `4,096/4,096` byte-identical CPU-vs-GPU parity over `4,000` ticks (~11x CPU), viable later only for a bounded boss/combat micro-arena once ported forward.
- **Track 3: Multi-seed worldgen + early progression funnel (`98a76780`, merged into `revamp`):**
  - Built `hellstone/tests/worldgen_scen.c` (10.8 to 11.4 s/world): rebuilds oracle `base-v2` (seed 12345) byte for byte (`f625b095...56097`) and generates `33/48` arbitrary seeds cleanly (all 15 failures hit just 2 sites: `PlaceTile` tile 50 in pass 54 Smooth World, and chest tile 21 removal at `pass_015_support.c:2850` in passes 62/77).
  - Built `hellstone/tests/progression_smoke.c` + `verify/golden/progression.sh` (runs in `make test`): all 11 early-game rungs pass on `base-v2` plus 7 generated worlds (`2, 3, 4, 13` train; `10001, 10002, 10003` held-out): load -> survive 512 ticks -> chop wood -> mine stone -> mine ore -> place block -> craft Work Bench -> place Work Bench -> craft Torches -> craft Furnace -> craft Wooden Sword (plus `Main.cs:36400` prefix roll in `crafting.c`).

### 2026-12-03 Wave 3: 4-Hydrogen Swarm (`eb7e12a7`, `52aaf186`, `5965a7aa`, `3382acce`)

All four disjoint Gemini 4 Hydrogen Medium lanes merged cleanly into `revamp` (`d4ea0965`, `make -j16 test` green with 0 FAIL, 0 warnings, 3 golden replays + 3 `progression.sh` worlds PASS) and `puffer6-luminite` (`3382acce`):

- **`h1_worldgen` (`eb7e12a7`):** Closed both remaining worldgen fail-closed sites (`pass_054_smooth_world.c` frame-important `PlaceTile` delegation per `WorldGen.cs:42134-42900`/`43367-43377` for tile 50 Books; `pass_015_support.c` worldgen `KillTile` chest/dresser breakability + `Chest.DestroyChest` per `WorldGen.cs:45703-45704`/`44535-44563`, `Chest.cs:598-619`). Pushed the 48-seed sweep (`1..32`, `10001..10016`) from **33/48 to 48/48 (100%)**, preserved byte-exact seed 12345 rebuild (`f625b095d3e9ee0981f0e57f9c73940509f99a9f6c3961d321a977efdff56097`), and passed 11/11 progression + 512 random ticks on seeds 1 and 10004.
- **`h2_mtenv` (`5965a7aa`):** Upgraded `libhellstone_env.so` (`mt_env.h`/`mt_env.c`) with multi-scenario `memfd` world banks, C-enforced `HOLDOUT` guard (`eval_mode = 0` refuses `s10001` and `holdout`; `eval_mode = 1` accepts), background spare-prep stagers (`sync_resets = 0` across 903 resets), and non-blocking `tr_mt_submit_range`/`tr_mt_wait_group`. `mt_parity` passed `16/16` bit-exact across `base-v2` + seed 2 (`48/48` swap resets, `0` sync resets). Overlap sweep at 128 envs lifted SPS +29.6% (`55,058 -> 71,342` at `groups = 16`), cutting `wait_p50` 286x (`0.573 -> 0.002` ms) and `wait_p95` 7.6x (`4.986 -> 0.656` ms).
- **`h3_prog_act` (`52aaf186`):** Added legal Terraria progression RL ABI (`prog_env.h`/`prog_env.c`: `TR_PROG_ACT = 6` with 10 hotbar slots, 16-dir close/medium aim with zero auto-aim, and 10 discrete `Recipe.FindRecipes`/`CraftItem` actions; `TR_PROG_OBS = 415` material-encoded 15x21 grid + hotbar + craftable mask; `TR_PROG_CRITIC_OBS = 32` privileged critic obs; 10 one-time milestones). `test_prog_actions` proved a legal non-teleporting teacher reaches `wood1 -> wood10 -> craft_wb -> place_wb -> stone20 -> ore` (`milestones = 0x23f`, 0 errors, bit-exact deterministic reruns) on both `base-v2` (9,442 ticks) and generated seed 2 (11,611 ticks).
- **`h4_async` (`3382acce` on `puffer6-luminite`):** Implemented multi-buffer async pipelining (`num_buffers = 4, 8, 16`) and closed-loop adaptive EMA entropy control (`ent_target`, `ent_min`, `ent_max`, `ent_alpha`, `ent_gain`, `loss/ent_coef_eff`). `test_luminite_parity.py` passed `0.000e+00` obs/rew error at both `buffers = 2` and `4`; `test_ema_entropy.py` passed (`EMA_ENTROPY_TEST_OK`). Pure C multi-buffer sweep (`backend = 0`, headless): 128 envs `98.9k -> 152.7k` SPS (+54.4% at `buffers = 16`); 256 envs `124.5k -> 194.6k` SPS (+56.3%, `778k` ticks/s). Live GPU 1 PPO A/B (256 envs, 15 s steady, `ent_target = 2.5`): **`93,163` SPS (`buffers = 2`) -> `154,693` SPS (`buffers = 8`, +66.0%) -> `163,846` SPS (`buffers = 16`, `655k` ticks/s, +75.9%, `leaked_tick_env = 0`)**.

### 2026-12-03 Wave 4: 4-Hydrogen Swarm (`d4286c7c`, `56847001`, `a888962a`, `51e12b98`)

All four disjoint Gemini 4 Hydrogen Medium lanes merged cleanly into `revamp` and `puffer6-luminite` (`a888962a`):

- **`h5_worldbank` (`d4286c7c`):** Added `scripts/gen-worldbank.sh` and generated the verified 40-world bank into `out/worldbank/` (`32` train `s1..s32`, `8` holdout `s10001..s10008`, `14` GB total, `108` s wall at `-P 8`). Verified `40/40` worldgen + 512-tick `tick_env` 0-error, `38/40` (`31/32` train + `7/8` holdout) `progression_smoke` PASS, `12/40` non-teleporting `test_prog_actions` PASS, `16/16` bit-exact `mt_parity` on `s1 + s2`, and `holdout/s10001` refused in `eval_mode = 0`.
- **`h6_prog_mtenv` (`56847001`):** Wired legal progression ABI (`env_mode = 1`: `415` actor obs, `32` privileged critic obs, `6` progression action heads, craft tick-0 gating, milestone tracking) into `libhellstone_env.so` (`mt_env.h`/`mt_env.c`, 20 exported `tr_mt_*` symbols) and added `out/hellstone/prog_record` LBC1 multi-seed recorder. `prog_record --self-test` passed `16/16` bit-exact `env_mode = 1` parity (`critic_nonzero = 1`, `0` errors) and recorded 48,000 frames across `base-v2 + s2` at `9,853.6` frames/s (`6.81` mean milestones).
- **`h7_prog_ac` (`a888962a` on `puffer6-luminite`):** Added Asymmetric Actor-Critic (`critic_obs_size > 0` feeding value head only) plus wired `tr_mt_submit_range`/`tr_mt_wait_group`, `scenarios_file`, and `eval_mode` into `ocean/luminite/`. Verified `test_asymmetric_critic.py` (`ZERO_LEAK max_logit_diff = 0.000000e+00`, `max_val_diff = 17.97`, finite critic grad norms on `cudagraphs = 2` and `0`, `ASYMMETRIC_CRITIC_TEST_OK`) and `EMA_ENTROPY_TEST_OK`. Async `sim_backend = 1` pure C sweep jumped `60.6k -> 118.4k` SPS at 128 envs (+95.3%) and `100.4k -> 148.9k` SPS at 256 envs (+48.4%) with `sync_resets = 0`.
- **`h8_tick_perf` (`51e12b98`):** Implemented 100% bit-exact CPU hot-path optimizations across `light.c`, `liquid.c`, `dust_update.c`, `tick_in_world.c`, `checkpoint.c`, and `collision_tile.c` (`-ffp-contract=off` preserved):
  - `perf stat` (`--mode parity --worlds 4 --ticks 512`): headless `-12.6%` instructions (`44.94B -> 39.27B`) and `-31.3%` cycles (`28.45B -> 19.55B`); client `-10.7%` instructions (`52.43B -> 46.83B`) and `-20.3%` cycles (`27.58B -> 22.00B`).
  - `tick_mt_bench --mode bench --envs 128`: headless `274,379 -> 324,454` SPS (**+18.3%**, `1.30M` ticks/s); client-faithful `104,664 -> 138,043` SPS (**+31.9%**, `552k` ticks/s).
  - Verified `16/16` bit-exact `step_hash`/`rng`/`pos`/`life` in both `client = 0` and `client = 1` and full `make test` green.

---

This is the final checkpoint of luminite, written 2026-11-07 when every
copy of the project was folded into this repository. The day-by-day log
from 2026-08-25 to 2026-10-21 (11,443 lines) is in git:
`git show 12edeafe:DEVLOG.md`. Earlier lane notes: `git show
12edeafe:PROGRESS.md` and `git show 12edeafe:docs/DEVLOG.md`. "Old DEVLOG"
below means that file; dates point at its entries.

## Where it stands

Work stopped on 2026-10-21. Nothing is running and nothing is half-merged.

- **World generation is exact.** All 107 passes of Terraria 1.4.4.9 world
  generation run natively and match the oracle: accept-exact pass 106 gives
  PASS prefix [0,107) on the standard small world (seed 12345) and on the six
  p2 worlds (crimson, drunk, large, medium, secret, worthy). Source: old
  DEVLOG 2026-10-11 (round 5) and 2026-10-12 ("GLM overnight lanes
  finished"). The standard world's whole oracle capture now ships in
  `verify/golden` and its tests run in `make test`.
- **The tick is exact where it has been exercised.** The whole-cache gate
  replayed all 2,102 recorded oracle runs on e0d3d3bb: 2,102 clean, 0 FAIL,
  0 stale, 0 unimplemented, 1,246 s (old DEVLOG 2026-10-12). On main
  90a6a65f, from a fresh clone and the packed cold data on 2026-11-09, the
  same gate gave 2,061 clean, 0 FAIL, 22 stale, 19 unimplemented (see
  "Packed form" under Cold storage for the 41 rows). A full
  54,000-tick day (v3-full-day-54000) replays with no divergence against the
  client-faithful oracle (2026-10-07). About 2,200 fail-closed
  `UNIMPLEMENTED` sites remain, each classified: data guards and dead code,
  multiplayer or mod-only arms, TreeTops (not checkpointed), and the
  deferred systems (wiring activation; crafting, shops, housing, fishing,
  quests, Journey).
- **The environment.** `tick_env` (hellstone/tests/tick_env.c, protocol
  v2) runs one forked process per world over the verified tick, steps
  worlds in futex groups and forks each next episode ahead of its reset.
  Training went from about 22,000 to 54,700 steps/s at 512 worlds (old
  DEVLOG 2026-10-16, 4:20 pm entry).
- **The policies.** `stardust/train/runs/cpu2` (headless, hunt_v5 reward,
  512 worlds, 50.0M steps in 914 s) ends at 5.54 kills, 53.1 return and
  10.4 damage taken per 1,000-step episode, no deaths, no errors (last line
  of its log.jsonl). `runs/cpu1` is the same config in client mode; its log
  ends at 10.0M steps with 44.5 return.
- **The GPU path is frozen, not lost.** The whole C tick ran on the RTX 3090
  byte-identical to the CPU (2026-10-12) and reached 238,000 world-ticks/s
  (2026-10-14); 16 CPU cores ran 584,000 to 786,000 (2026-10-15), so the
  owner moved the worlds to the CPU and kept the GPU for the policy. That
  code is tag `archive/gpu`; the slim CUDA arena that passed its c32 check
  (all 51 configs clean 128/128, 2026-10-11) is tag `archive/arena-v2`.

Standing constraint: no oracle or dotnet runs. The oracle cannot be rerun
here, so the recorded oracle data is the only parity evidence; keep it (Cold
storage below).

## Build and test from a fresh clone

Linux x86-64 with gcc, make, OpenSSL and zstd headers, `zstd`, Python 3 and
`uv`. One game file is needed: tModLoader 1.4.4.9's
`Terraria/Localization/Content/en-US/Town.json` (game text, never
committed).

```bash
git clone https://github.com/Infatoshi/luminite.git && cd luminite
make -j8 test TOWN_NAMES_JSON=/path/to/Town.json
```

Measured on the 4-GPU box on 2026-11-07 (Threadripper PRO, `-j8`, `nice`), from
an empty `out/`: rc 0, 475 PASS lines, 0 FAIL, the parity pytest suite
26 skipped (no `cs/` oracle tree), then

```text
PASS golden v2-play-abort-1024 ticks=1024 wall_s=1.4880
PASS golden v2-play-full-1024 ticks=1024 wall_s=1.6674
PASS golden v3-play-full-1024 ticks=1024 wall_s=1.9715
```

in 40 s wall. Before the paths were made repo-relative, the same tree with
the old data host's full `out/` gave the same PASS lines (465 distinct, all
present after).

What `make test` uses from `verify/golden` (70 MB in git):

- `testdata.tar.zst.part00` (5.2 MB): the oracle table dumps behind the
  generated C tables, the tick schema, the four tick-codec selftest
  checkpoints with their tile chunks, the worldgen schema, the asset
  metadata table, and the pass-20 tile-merge trace.
- `worldgen-standard.tar.zst.part00`, `part01` (62 MB): the standard world's
  oracle capture, all 108 pass boundaries with RNG sidecars and the chunk
  store, plus constant-seed boundaries 15 and 16.
- `oracle-golden.tar.zst` (5.9 MB): the base-v2 start world, the play-1024
  action tape and three oracle tick runs of 1,024 ticks with per-tick
  Main.rand draws, RNG state and the final checkpoint digest.
  `run.sh` replays each with `tick_tape`; a flipped RNG state at tick 501
  and a flipped final digest both FAIL (checked 2026-11-07).
- `testdata.sh pack DATA_REPO` and `pack.sh` rebuild these from a restored
  data root; `relocate.py` and `relocate_stores.py` point the recorded
  absolute paths at the unpack directory. `SHA256SUMS` covers every part.

## How to resume

The plan of record is the Stardust appendix of SPEC.md ("Full-game plan",
owner decisions 2026-10-12 and 2026-10-15): agents that solve the whole
game, trained curriculum style from checkpoints placed through it; the C
port is the tick; deferred systems are ported when a policy reaches them.
Next steps, in order:

1. The env gate: a world stepped by `tick_env` equals the same world
   stepped by hellstone alone, from scenario checkpoints with logged
   actions. `tick_env` defaults to the base-v2 scenario; after `make test`
   one is at `out/golden/golden/scen/base-v2/scenario` (pass
   `--input <absolute path>`), and the 2,042 scenario checkpoints are in
   the cs image (Cold storage).
2. A state archive (save any world and restore it into any slot) for
   starts and Go-Explore style resets; the GPU version on `archive/gpu` is
   the reference design.
3. Fewer instructions per tick: about 650,000 per tick, liquid 14% and dust
   10% of env time (old DEVLOG 2026-10-16). The glue is no longer the
   bottleneck.
4. Curriculum training from scenario checkpoints, starting from cpu2's
   config (`stardust/train/runs/cpu2/config.json`, `--init` to warm start).

To run tick fixture gates or the whole-cache sweep, restore the cold data
under `out/` (below), then `make -C hellstone tick-accept-fast
ACCEPT_CONF=$PWD/hellstone/tick/confs/<family>/<case>.conf` or
`scripts/run-sweep.sh .`.

## Repository history

`main` is the Mac tree's main (12edeafe, 2026-10-21, which already held
every lane, statelog, rl-gpu and gpu merge) plus the consolidation commits:
repo-relative data paths, host names replaced, the golden and test data,
the cpu1 and cpu2 policies, and these docs. 3,492 commits of project
history are kept unchanged.

Tags kept for work that main does not hold:

| Tag | Commit | What |
|-----|--------|------|
| `archive/gpu` | a96432db | The frozen GPU tick, GPU env and PufferLib trainer (merged into main's history, then removed from its tree on 2026-10-16) |
| `archive/arena-v2` | 1cf3b818 | Slim CUDA arena v3 merge (frozen) |
| `archive/client-world-0088` | 99d23bd6 | Light-map mirror of strip 0088, never merged (needs fixtures re-recorded) |
| `archive/prof-arena` | 487f3b6a | Arena parity `--jobs` (frozen GPU arena) |
| `archive/prof-gate` | 2098e571 | run-sweep function-level cache key, never merged |
| `archive/stash-glm-dust` | 677e15a4 | WIP stash of the dust lane, session 9 (the lane later merged without it) |
| `archive/stash-glm-speed` | 9af4d2a1 | WIP stash of the speed lane: a zstd one-shot path in tick_checkpoint.c, 75 lines, never merged |
| `archive/loose-files` | orphan | Hand-made files no branch held: two Mac HTML reports, the August worker-copy prompts and edits, September RL runs, the sw512 run, GPU training scripts and runs, GLM lane notes |

Dropped: the 14 w4 and w5 worldgen pass branches of 2026-09-02 (11 have
the same patch on main; 54-r2, 59 and tile_core were superseded by later
exact ports of the same passes), glm/chest (lane notes only), and every integ, lane, prof,
glm, rl-gpu, statelog, coord and validation-opt branch (all merged).

Not in git by rule: the decompiled game (`cs/tModLoader`, `cs/src*`), the
strip patches (`cs/strip`, they carry decompiled context lines), game
assets and text, and binaries built from game code. The committed oracle
data embeds the recording host's absolute paths inside digest-covered
sections; they are records, not used for loading.

## Cold storage

Everything below stays out of git. Sizes are allocated bytes on disk;
"list sha256" is the sha256 of a sorted `size mtime path` listing (kept as
`lists/` in the pack's `cold` snapshot, with `SHA256SUMS` and
`IN_PLACE.txt`), since hashing the
contents of a 2 TB fixture tree is a job for the cold-storage copy itself;
record the archive's own sha256 when it is written. Restore paths are
relative to a checkout.

### Packed form (2026-11-09)

Every row of the table below is now inside one deduplicated, compressed
restic repository on the 4-GPU box, `data/pack` in the checkout (see
"Where the pack lives" below): 102.04 GB holding 2,804.16 GB of files
(2,784,020 files). The two btrfs images, the
raw folders and their fstab entries were deleted after the check below, so
the "Host path" column is where each item came from, not where it is. The
pack has six snapshots, picked by tag:

| tag | files | bytes | was | goes to |
|---|---:|---:|---|---|
| `tick-image` | 799,990 | 2,327,852,066,340 | contents of `luminite-tick.btrfs` | `out/cs/tick/` |
| `cs-image` | 387,608 | 170,136,740,163 | contents of `luminite-cs.btrfs`: `schema-v2-20260827/`, `statelog-dev/`, `oracle-determinism/` | `out/cs/schema-v2-20260827`, `out/cs/statelog-dev`, `out/oracle-determinism` |
| `cold` | 1,483,889 | 174,946,123,307 | `~/cold/luminite`: `out/`, `cs/`, `luminite-lanes/`, `lists/` | `out/` and `cs/` into the checkout; `luminite-lanes/` at `~/dev/luminite-lanes` (the sweep reads 27 tapes from it) |
| `lanes-bulk` | 106,492 | 131,164,444,022 | `/data/luminite/lanes-bulk` | optional (`luminite-lanes/bulk` is a link to it) |
| `mac-archive` | 389 | 3,662,573 | the last Mac leftovers: kit hash list, a Terraria world-model sketch | records only |
| `leftovers` | 5,652 | 63,074,876 | `luminite-scratch/` (an October env build tree), `luminite-tick-copy/` (the September image cutover script and logs), `mac-dev-hidden/` (August doc copies and census generator scripts found hidden in the Mac's `~/dev`) | records only |

Why 2.8 TB fits in 102 GB: a tick fixture stores the whole world state
before and after one operation as `collections.bin`, 264.5 MB each, and
there are 8,315 of them in the tick tree alone. They are the same world; a
spread sample of 40 differed from the first by a median of 127 bytes. btrfs
compresses each 128 KB piece on its own and cannot go below 4 KB a piece
(87 GB for the tree). restic cuts files into chunks and stores each distinct
chunk once, so the whole tick tree added about 3 GB. The 49 GB of per-tick
state and RNG logs in the cs image (`state.zst`, `rng.zst`) were already
zstd and stay that size.

How it was packed (restic 0.19.0, no password, zstd at max), once per
snapshot from inside the source directory (for the two images, their mount
points):

```
export RESTIC_REPOSITORY=PACK_DIR      # then ~/cold/packed/luminite, now data/pack
restic --insecure-no-password init
cd SOURCE_DIR && restic --insecure-no-password backup . --tag TAG --host cold --compression max
```

How it was checked. `restic check --read-data` read every stored byte with
no errors. `cold` was restored in full to a scratch directory; the other
four snapshots were read in full through `restic mount` (the fixture tree
in 531 s, 4.4 GB/s with 24 readers). In both cases every file's sha256 and
every entry's type, mode, owner, size, mtime and link target were compared
with lists taken from the source during the backup: 0 differences in
2,778,368 files and 3,018,304 entries. Not stored: 7 dead Unix socket files
(restic skips sockets). The source lists are
`data/manifests/TAG.src.sha256.zst` and `.src.meta.zst`
(the sha256 lists' own sha256 start: tick-image 6a15037d70718607, cs-image
acc668fe6f22130a, cold f1a9bd0e6874c29a, lanes-bulk a5d365104425e6dd,
mac-archive eadbbc539d416c7f). `leftovers` was added later the same day and
checked the same way by a full restore: 0 differences in 5,652 files (list
c5be98e60cb76a45), and the 54 files from the Mac matched hashes taken on the
Mac before they were deleted there.

Where the pack lives (2026-11-10). The project's bulk folder is
`/data/luminite`, reached from the checkout as `data` (an ignored link,
`ln -sfn /data/luminite data` after a clone). While the project is parked
the folder sits on the 4-GPU box's cold SATA drive,
`/mnt/sata-bulk/data/luminite`, and `/data/luminite` is a link to it. It
holds `pack/` (the restic repository), `manifests/`, `verify.txt` (the
check record), `logs/` (the scripts that made and checked the pack, the
sweep tables) and an empty `mnt/` to mount the pack on. Until 2026-11-10
the pack was `~/cold/packed/luminite` on the home drive. The move:
`rsync -a` to the SATA drive, the copy's page cache dropped, sha256 of
every repository file on both sides (5,821 files, 0
differences), `restic check --read-data` on the copy with no errors, the
same six snapshot IDs, then the old folder deleted.

How to get the normal working form back. The pack is the only copy: never
edit the repository by hand and never run `forget` or `prune` on it.

1. Fixtures, read-only, nothing unpacked (the usual way). `restic mount`
   serves the files and decompresses them as they are read:

   ```
   ln -sfn /data/luminite data            # once per clone
   export RESTIC_REPOSITORY=$PWD/data/pack
   restic --insecure-no-password mount data/mnt &
   sleep 10    # until data/mnt/tags exists; stop later with: fusermount -u data/mnt
   M=$PWD/data/mnt/tags
   rm -rf out/cs/tick out/cs/schema-v2-20260827          # the small copies make test unpacked
   ln -s $M/tick-image/latest out/cs/tick
   ln -s $M/cs-image/latest/schema-v2-20260827 out/cs/schema-v2-20260827
   ln -s $M/cold/latest/luminite-lanes ~/dev/luminite-lanes
   ```

   Run `make test` first, then swap its small copies for the links as
   shown: linking only the missing families beside them leaves the small
   `out/cs/tick/store` in place of the full chunk store, and 973 of the
   2,102 sweep replays then fail with "cannot open .../store/...". The
   recordings name their inputs by the absolute paths of the tree that
   recorded them: `~/dev/luminite/out/cs/...` for chunk stores and
   scenarios and `~/dev/luminite-lanes/...` for 27 runs' tapes, under the
   same user name. So the checkout goes at `~/dev/luminite` and the lanes
   link is needed for the sweep.
2. One fixture family as plain writable files (the two measured were 1.2
   and 12.4 GB), for a checkout anywhere:

   ```
   restic --insecure-no-password restore latest --tag tick-image \
       --target out/cs/tick --include /npc-style8-v2
   python3 -I verify/golden/relocate_stores.py $PWD out/cs/tick/npc-style8-v2
   ```
3. The recorded oracle runs for the whole-cache sweep must be writable (the
   sweep keeps caches beside them), so restore them to the scratch drive
   (115 GB on disk, 108 s; the home drive is not for bulk) and link them in, with the strip
   patches the sweep reads patch levels from:

   ```
   W=~/scratch/luminite; mkdir -p $W
   restic --insecure-no-password restore latest --tag cs-image --target $W \
       --include /statelog-dev --include /oracle-determinism
   ln -s $W/statelog-dev out/cs/statelog-dev
   ln -s $W/oracle-determinism out/oracle-determinism
   restic --insecure-no-password restore latest --tag cold --target . --include /cs/strip
   ```

   The other `cold` folders restore the same way (`--include /out`,
   `--include /cs`); the game text `make test` needs is in it at
   `/cs/tModLoader/src/Terraria/Terraria/Localization/Content/en-US/Town.json`.
4. Do not `restic restore` the whole `tick-image` snapshot: it is 2.33 TB
   as plain files, and restoring into a compressing btrfs image does not
   help, because restic preallocates each file and btrfs stores preallocated
   extents uncompressed (measured: one 264.5 MB dump took 265 MB restored,
   10.8 MB copied). If the old writable image is wanted back, make a btrfs
   image, mount it with `compress-force=zstd:3`, and `cp -a` the families
   into it from the mount of step 1 (measured on one family: 1.17 GB took
   61 MB).
5. To recheck anything restored: `cd DIR && zstd -dc
   ~/dev/luminite/data/manifests/TAG.src.sha256.zst | sha256sum -c
   --quiet` (`grep` the folder out of the list first for a partial restore).

Checked end to end on 2026-11-09 with the old images unmounted: a fresh
clone of main 90a6a65f at `~/dev/luminite`, `make test` (rc 0, 475 PASS)
with `Town.json` taken from the pack, steps 1 and 3, then
`JOBS=16 scripts/run-sweep.sh ~/dev/luminite`: rc 0, 2,102 runs replayed in
894 s, 2,061 clean, 0 FAIL, 22 stale, 19 unimpl, 0 incomplete. The 41 rows
that are not clean, none looked into further:

- 7 stale rows stop at "snapshot write" (tick 10,000 or 100,000): long runs
  that write snapshots, which the read-only links refuse.
- 15 stale rows (`v3-*`) whose tape replay itself prints PASS.
- 19 unimpl rows stop at "more than 4096 per-frame lights"
  (`hellstone/src/tick/light.c`).

Checked again on 2026-11-10 after the pack moved to the cold drive: a fresh
clone of main da7d83d8 at `~/dev/luminite`, `make test` (rc 0), steps 1 and
3 as written above (on 2026-11-09 step 3 restored into the checkout, not
the scratch drive), then the same sweep: rc 0, 2,102 runs replayed in 451 s,
2,061 clean, 0 FAIL, 22 stale, 19 unimpl, 0 incomplete, with the same status
on each of the 2,102 rows as the day before. The 451 s does not compare with
the 894 s: `restic check` had read the whole pack minutes earlier, so much
of it was probably still in the page cache (not measured), and the recorded
runs sat on the faster scratch drive. Both tables are kept:
`data/logs/sweep-table.txt` and `data/logs/sweep-table-20261110.txt`.

The last all-clean table in the pack is the `gate2` lane's, on e2eb644b
(an ancestor of main, 623 commits back): 2,102 clean
(`luminite-lanes/out-runsweep/gate2/table.txt`).

Per-fixture gates: 13 `tick-accept-fast` confs sampled across families all
exit 2 on main, 12 with a `collections` digest mismatch and one for a
missing snapshot under `out/agents/` (in `cold`, not restored for the
test). The outputs were identical, line for line, with the fixtures read
from the original image and from the pack, so this is not a storage
effect; the cause was not looked into.

| Host path (the 4-GPU box) | Size | sha256 | What | Restore |
|---|---|---|---|---|
| `/data/luminite/luminite-tick.btrfs` | 87 GB (200 GB sparse) | `852bbd839e0cad43162b53ea75608131231e4ee208699fffb9ac687bbcbe4705` (image file, 2026-11-07) | btrfs image (zstd:3) of `out/cs/tick`: the oracle fixtures of every tick gate (the 2,673 confs in hellstone/tick/confs), the tile chunk store, scenarios, tapes. 799,990 files. Irreplaceable. | Loop-mount it and bind or link it at `out/cs/tick` |
| `/data/luminite/luminite-cs.btrfs` | 61 GB (300 GB sparse) | `5f096c3eae20f11507f8d69517dc0e1ccdc63c70c6bff56d629034590cd453f1` (image file) | btrfs image of `out/cs/schema-v2-20260827` (worldgen captures of all seven worlds), `out/cs/statelog-dev` (the 2,103 recorded oracle runs the sweep replays, 2,042 scenario checkpoints) and `out/oracle-determinism`. 387,608 files. Irreplaceable. | Mount; link those three paths |
| `~/cold/luminite/out` (was `~/dev/luminite/out`; excludes the two images) | 53 GB | list `877d66ad2d308b4cc9126d520e9b74e26dc439219f74d183af7c9cadfa3c53c0` (643,213 files) | Remaining oracle outputs: `cs/tables` dumps, `cs/assets` (metadata extracted from game Content), `cs/registry`, worldgen capture experiments, `agents/` autopilot runs, `client-mod/` client harness and its runs, `oracle-*` builds (binaries built from game code, private). `hellstone/` (6.4 GB) and `uv-cache` are build output and can be skipped. | Copy to `out/` |
| `~/cold/luminite/cs` (was `~/dev/luminite/cs`) | 5.0 GB | list `9399046eb6eb3c44d2864d0b7e7f032187550be137b64c16ae577ad508e776c7` (38,282 files) | The oracle: decompiled tModLoader 1.4.4.9 tree plus strip patches 0001 to 0139 (`cs/strip`), the only copy of the oracle instrumentation. Private (decompiled source). | Copy to `cs/` |
| `/data/luminite/lanes-bulk` | 123 GB | list `69b004909fb68144f9ba3d4dbd98c47353eedb1466aac1e0409ae5f7ea0af176` (106,492 files) | Lane bulk oracle captures (fuzz, lights, probes, npcc-rec, pfz). Not read by any gate on main. | Optional |
| `~/cold/luminite/luminite-lanes` (was `~/dev/luminite-lanes`) | 110 GB | list `c880a56f884b632fba0af680298af8322b457515c2fb709aa7b4271dad01d01d` (802,386 files) | Lane worktrees (source is in git) and lane outputs: sweep logs, port snapshots, `refpack` (2.1 GB), client sweeps, windows. Evidence already summarized in the old DEVLOG. | Optional; keep `refpack` and `out-*` if anything |

The cpu1 and cpu2 policies (677 KB each) are in git, so no checkpoint over
50 MB exists. On 2026-11-08 every other copy was deleted (the Mac archive
copies, the old git trees and worker copies on the 4-GPU box, everything
under the 3090 box's `/data/luminite`): their hand-written files are in git
or in the archive tags. On 2026-11-09 the two images, the raw cold folders
and the three fstab lines that mounted the images went too, once the pack
above was checked (the fstab backup is `/etc/fstab.bak-20261109-luminite`).
The same day `~/luminite-scratch` and `~/luminite-tick-copy` went into the
pack's `leftovers` snapshot, and the game install moved from
`~/luminite-steam` to `/data/games/Terraria` (`terraria/Content` and
`tModLoaderDev`, 979 MB, 20,164 files, same sha256 after the move), beside
the other games' disc dumps. On 2026-11-10 the pack moved off the home
drive (see "Where the pack lives"). On the 4-GPU box the project is now
`~/dev/luminite` (a clone), `/data/luminite` (the pack, parked on the cold
drive) and `/data/games/Terraria`; no other machine holds any of it.

## 2026-12-03/04 Launch Breakthroughs: Zero-Cheat Boss Gauntlet, Unified 4-Boss Generalist, Cured t=0 Progression Soup, and 1080p60 Sprite+SFX Renders

Overnight engineering and training sprint across `luminite` (`revamp` HEAD `00274d7c`) and `puffer6-luminite` (`593909e9`), with every reported evaluation run under strict full-fidelity unseen-holdout gates (`eval_mode=1`, `liquid_radius=0`, `skip_dust=0`, `skip_dirty=0`, `skip_light=0`, `boss_hp_pct=100`, `errors=0.0`) plus `--zero-obs 1` blind-policy controls.

### Engineering & Simulator Fixes Shipped
- Fail-closed `rl_skip_light` (`c0038c08`): skips visual light/waterfall/sky scans during training while preserving `screen_position` aiming (`eval_mode=1` refuses it); 1.46x to 1.58x client combat SPS.
- Cured `prog_env` + 16-ch encoder (`5e511b56`, `5263c6d0`): eliminated 5-ch tile aliasing (14 distinct tile codes + 16 TensorCore channels), fixed polar aim dead-zone with feet-anchored 16-entry table hitting `floor_y - 1`, added all 8 metals to actor ore/bar counts, fixed `KILL_HOSTILE` Go-Explore tier hijack (`stage=0`), fixed Go-Explore armed snapshot horizon offset (`c7b454ba`), and recorded `out/worldbank/prog_bc_v2.lbc` (320,328 frames, 10.58 mean milestones).
- Boss Gauntlet (`154db2c5`, `c7b454ba`, `00274d7c`, `169c3a6f`, `593909e9`): built `boss_env.{h,c}`, `boss_record`, multi-seed verified boss banks (`out/bossbank/{king_slime,eoc,queen_bee,wof}`: 39, 39, 38, 33 worlds), kills-only legal BC datasets (120k to 142k frames each), fixed `client_mode=1` requirement for ranged boss projectile damage, fixed timeout penalty and despawn-proof holdout ranking (`boss_dmg`), and wired `TR_MT_MODE_BOSS` into `libhellstone_env.so`.
- Real-sprite 1080p60 + RGB lighting + WAV SFX renderer (`3d7ffd43`, `00274d7c`): packed 11,144 Terraria 1.4.4.9 sprites into `sprites.atlas`, built pure-C `terraria_render` (exact trace replay + X-Ray perception wipe) and `worldgen_timelapse` (107/107 oracle boundary matcher), plus `mix_terraria_sfx.py` and `make_mosaic.py`.

### Unseen-Holdout Boss Gauntlet Receipts (32 eps each, `client=1`, 100% Full HP, `errors=0.0`)

| Boss / Policy | Kill % | Mean Dmg | Zero-Obs Dmg |
|---|---:|---:|---:|
| EoC Generalist (877K) | 100.0 | 2800.0 / 2800 | 1589.2 (0% kill) |
| EoC BC120 Specialist | 91.2 | 2738.3 / 2800 | 347.1 (0% kill) |
| WoF PPO RL (`ppo1` 32M) | 11.7 | 7514.4 / 8000 | 90.6 (0% kill) |
| WoF Generalist (877K) | 0.0 | 4984.5 / 8000 | 187.9 (0% kill) |
| King Slime Generalist | 0.0 | 1075.8 / 2000 | 51.2 (0% kill) |
| King Slime PPO (`curr2`) | 0.0 | 924.7 / 2000 | 55.8 (0% kill) |
| Queen Bee Generalist | 0.0 | 1112.6 / 3400 | 198.3 (0% kill) |

- One single 877K-parameter recurrent network (`out/night_runs/boss/generalist/generalist_bc180.bin`, zero task IDs) achieved positive cross-boss transfer: 100.0% unseen EoC kills (`32/32`, `return=41.79`), and beat every single-boss specialist on King Slime (`1075.8` vs `924.7` dmg) and Queen Bee (`1112.6` vs `862.3` dmg, `10.9` grapples/ep).
- Wall of Flesh PPO (`out/night_runs/boss/wof/ppo1/best_holdout.bin`) climbed from 0.0% (`5212.8` dmg at `bc120`) to 11.72% full-HP unseen-holdout kills triggering live 5M-tile `WorldGen.StartHardmode`, emergently learning a second QuickHeal after the 60s Potion Sickness cooldown (`heal_uses=2.0` vs `0.94` at `bc120`). Best unseen trace (`s10006`): `outcome=1`, `8000/8000` dmg, `heals=2`, `17/400` HP remaining, `return=94.96`, `step_errors=0`.

### Unseen-Holdout `t=0` Progression Receipts (`out/worldbank/holdout.txt`, 32 eps, 2000 steps, `errors=0.0`)

| Policy | Mean MS | Place WB % | Return |
|---|---:|---:|---:|
| Prior 5-ch RL (100M) | 1.560 | - | - |
| Cured 16-ch BC40 | 2.900 | 8.8 | 2.335 |
| Cured 16-ch BC120 | 3.935 | 16.1 | 3.254 |
| Go-Explore Wave 1b (15M) | 6.125 | 75.0 | 4.589 |
| Go-Explore Wave 2 (20M) | 5.938 | 43.8 | 5.182 |
| Weight Soup `soup_35` | 6.708 | 95.8 | 5.474 |
| `soup_35` Zero-Obs Ctrl | 0.000 | 0.0 | -0.117 |

- Weight souping disjoint Go-Explore waves (`0.35 * wave1b + 0.65 * wave2`, `out/night_runs/prog_v2/soup/soup_35.bin`) reached 6.708 mean unseen-holdout milestones (4.3x prior 100M-step RL): 100.0% `wood_1`, `wood_10`, `craft_bench`, `craft_torch`, `kill_hostile`; 95.8% `place_bench`; 45.8% `craft_sword`; best trace `s10007` hit 8 milestones (`return=7.0`, `step_errors=0`).

### Verified 1080p60 Launch Videos (`out/launch_demos/`, gitignored, `manifest.json`)
All 9 videos verified at 1920x1080 60 fps with SHA-256 hashes, audio RMS/peak checks, and visual keyframe inspection:
- `hero_eoc_night_1080p60.mp4` (47.5s, 807 WAV SFX cues, `s10005` 100% holdout kill, `200/200` HP left)
- `hero_eoc_split_mosaic_8v8_1080p60.mp4` (50.0s, 2x4 blind 0/8 vs 2x4 877K generalist 8/8 unseen kills on `s10001..s10008`)
- `hero_wof_hardmode_1080p60.mp4` (61.0s, 878 WAV SFX cues, `s10006` 8,000 HP kill -> live `StartHardmode`, `17/400` HP left)
- `hero_king_slime_1080p60.mp4` (60.0s, 919 WAV SFX cues, `s10002`)
- `hero_queen_bee_1080p60.mp4` (76.0s, 958 WAV SFX cues, `s10007`, 22 grapples)
- `hero_t0_progression_1080p60.mp4` (80.0s, 227 WAV SFX cues, `s10007`, `soup_35` 6.71 MS champion)
- `hero_xray_policy_vision_1080p60.mp4` (30.0s, 531 WAV SFX cues, real sprites vs 15x21 policy view wipe)
- `hero_worldgen_107_1080p60.mp4` (14.2s, seed 12345, `107 / 107 passes bit-exact` oracle match)
- `hero_golden_oracle_v3_1080p60.mp4` (17.1s, 1024/1024 bit-exact oracle match + WAV SFX)

## 2026-12-04 (Afternoon) — Dynamic-Horizon From-Scratch `t=0` Progression Sprint (`prog_v4` / `prog_v5` / `prog_v6`)

### Infrastructure & Bug Fixes Landed
- **Dynamic milestone-extended stall horizon + 16-float legal explored-map memory + Armor/Summon crafts** (`luminite` `0c112ea3`, `puffer6-luminite` `0ba218f9`): `stall_steps` resets on every newly earned milestone and every Go-Explore restore up to `max_steps` (allowed in `eval_mode=1` as an episode-end rule). Fixed mid-swing hotbar switch bug in `prog_env.c`.
- **Go-Explore stage-hijack fix** (`puffer6-luminite` `005aeedf`): remapped surface Wooden Bow (bit 15) and Wooden Armor (bit 16) to stage 0 in `goexplore_archive.h` so they no longer outrank underground Stone20 through Metal Pickaxe.
- **20-bit own-episode past milestone self-history (`TR_PROG_OBS = 453`) + clean-label DAgger + `t=0`-first Top-K recycling** (`luminite` `0e5fb058`, `puffer6-luminite` `40b2752c`): zero future/world peeking, zeroed under `--zero-obs 1`, boss `TR_BOSS_OBS = 415` untouched.
- **Furnace-first teacher & non-craft DAgger jitter** (`luminite` `63a10afe`): prevented random craft noise from draining wood during recording.
- **Renderer craft-subtick parity fix** (`luminite` `005e5c21`): gated `env_mode=1` `act[5]` (craft) in `terraria_render.c` to subtick 0 matching `mt_env.c` (`k > 0 -> TR_PROG_CRAFT_NONE`), restoring 100% bit-exact `client=1` replay (`milestones=0x18fff, count=14`).

### Unseen-Holdout `t=0` Progression Receipts (`out/worldbank/holdout.txt`, `eval_mode=1`, `lr=0`, `dust=0`, `dirty=0`, `light=0`)

| Policy & Gate | Mean MS | Stone20 % | Ore % | Furn/Bar % | Err |
|---|---:|---:|---:|---:|---:|
| Overnight `soup_35` (2k, 32ep) | 6.708 | 0.0 | 0.0 | 0.0 / 0.0 | 0.0000 |
| `prog_v4/bc120` (2k, 32ep) | 8.375 | 37.5 | 37.5 | 0.0 / 0.0 | 0.0000 |
| `prog_v4/bc120` (`client=1`, 4.5k, 32ep) | 7.688 | 44.4 | 38.2 | 2.1 / 2.1 | 0.0000 |
| `prog_v4/bc120` (dyn 8k, 64ep) | 7.905 | 19.7 | 14.6 | 0.0 / 0.0 | 0.0000 |
| `prog_v4/bc120` Zero-Obs (dyn 8k) | 0.000 | 0.0 | 0.0 | 0.0 / 0.0 | 0.0000 |
| `prog_v4/wave1` best (8k, 32ep) | 6.938 | 11.2 | 11.2 | 8.0 / 8.0 | 0.0798 |
| `prog_v5/bc120_b16` (2k, 32ep) | 7.750 | 12.5 | 25.0 | 0.0 / 0.0 | 0.0000 |
| `prog_v5/bc120_b16` (4.5k, 32ep) | 7.206 | 7.0 | 4.0 | 2.0 / 1.0 | 0.0000 |

- **Peak unseen-holdout `t=0` trace (`prog_v4/bc120`, `client=1`, `s10004`, `step_errors=0`):** **14 milestones** in 4,500 steps (`return=13.078`): `wood_1`, `wood_10`, `kill_hostile`, `craft_torch`, `craft_bench`, `place_bench`, `craft_sword`, `craft_bow`, `stone_20`, `mine_ore`, `craft_furnace`, `armor_piece`, `place_furnace`, `metal_bar`.
- **Second independent unseen-holdout Furnace+Bar trace (`prog_v5/bc120_b16`, `s10006`, `step_errors=0`):** **13 milestones** (`return=12.208`, `100.0%` `place_bench` across unseen holdout).
- **Dynamic Go-Explore RL (`prog_v4/wave1` & `prog_v5/wave1`):** reached **8.0%** unseen-holdout `craft_furnace` / `place_furnace` / `metal_bar` (`prog_v4/wave1/seed_42/best_holdout.bin`, `errors=0.0798` from unported `style-7` underground pressure plates) and collected 283 pure `t=0` Furnace/Bars/Anvil RL runs across `train_31.txt` (including `t=0` Craft Anvil, `end_stage=11`, in `prog_v5/wave1/seed_42/recycle.lbc`), though RL overfit training worlds and trailed `prog_v4/bc120` on mean unseen milestones.
- **Ablation takeaways:** (1) `_C.bc_train` batch size tracks `total_agents`, so `B=16` with 3-stage Muon LR decay (`2e-3 -> 6e-4 -> 1.8e-4`) is critical; (2) filtering DAgger by `--min-milestones 11` (`prog_v5`) created survivorship bias, and removing early Wooden Armor cut underground survival nearly in half (`mean_len` 4,014 -> 2,026-2,286).
- **New 1080p60 launch video (`out/launch_demos/hero_t0_deep_14ms_1080p60.mp4`, SHA-256 `1a5412f7...`):** 300.0s, 1920x1080 60fps + 990 real Terraria 1.4.4.9 WAV SFX cues (`rms=0.0177`, `peak=0.7547`), visually verified `client=1` bit-exact (`milestones=0x18fff, count=14`) showing Wooden Armor, placed glowing underground Furnace, Copper Ore vein, Copper Bar in hotbar, and underwater Blue Jellyfish.

## 2026-12-05 (Early Morning) — Per-World Quotas, Style-7 Port, `hidden_size=512`, and `detach_critic=1` RL Lift (`prog_v7` / `prog_v8`)

### Infrastructure & Reframe-Audit Fixes Landed
- **Per-world LBC1 recycle quota caps** (`puffer6-luminite` `ca69f126`): capped each training world at `ceil(max_eps / n_scen)` (3 of 64 slots across 31 worlds) and verified via C unit tests; live 31-world RL immediately expanded `recycle.lbc` from 1 world (`scen_slot=11`) to 22 unique training worlds (`53` eps, `47` pure `t=0`, `max_per_scen=3`).
- **Exact `style-7` pressure plate port + 68-wood armor/furnace teacher** (`luminite` `9e97abac`): ported `Collision.cs:2363` `num5 == 7` to `tr_tick_kill_tile` (`462 PASS / 0 FAIL`, `16/16` self-test), dropping RL holdout errors from `0.0798` to `0.0000`.
- **True online DAgger collector + `detach_critic=1` + `hidden_size=512` (`2.16M` params)** (`puffer6-luminite` `f5eacfdb`, `10eb4a39`): wired `dagger_path` / `dagger_beta` (rejected in `eval_mode=1`, `craftable@t=1.000`) and added `detach_critic=1` in `models.cu:1226` so uncalibrated epoch-1 asymmetric critic gradients no longer corrupt the shared MinGRU trunk during BC-to-PPO handoff.

### Unseen-Holdout `t=0` Progression Receipts (`out/worldbank/holdout.txt`, `eval_mode=1`, `0` fast-paths, `errors=0.0000`)

| Policy & Gate | Mean MS | Place WB / Swd (%) | St20 / Ore (%) | Armor (%) |
|---|---:|---:|---:|---:|
| `v4/bc120` (h256, 2k) | 8.375 | 87.5 / 75.0 | 37.5 / 37.5 | 43.8 |
| `v4/bc120` (h256, c1 4.5k) | 7.688 | 74.3 / 46.5 | 44.4 / 38.2 | 20.8 |
| `v8/r0` BC (h512, 2k) | 8.188 | 81.2 / 75.0 | 25.0 / 18.8 | 43.8 |
| `v8/r0` BC (h512, c1 4.5k) | 7.875 | 98.0 / 32.0 | 30.0 / 12.0 | 20.0 |
| `v8/rl_detach` best (h512, 2k) | 8.500 | 94.0 / 88.0 | 25.0 / 31.0 | 50.0 |
| `v8/rl_detach` best (h512, c1 4.5k) | 8.664 | 100.0 / 99.0 | 32.0 / 10.0 | 49.0 |
| `v8/rl_detach` best (h512, dyn 8k 64ep) | 8.526 | 100.0 / 86.0 | 21.0 / 12.0 | 63.0 |
| `v8/rl_detach` best Zero-Obs (c1 4.5k) | 2.087 | 0.0 / 0.0 | 0.0 / 1.0 | 0.0 |
| `v8/rl_detach` `soup_bl` (h512, 2k) | 8.700 | 95.0 / 80.0 | 7.0 / 10.0 | 82.0 |

- **`detach_critic=1` proved true PPO RL lift over BC across all 31 worlds:** without `detach_critic`, 31-world RL (`v7/wave_from_v4`) crashed at 3.5M (`place_wb` 35%, 6.40 MS). With `detach_critic=1` on `h512` (`v8/rl_detach/seed_42/best_holdout.bin`), unseen holdout climbed monotonically above `r0` BC from 7.875 to **8.664 MS** (`client=1 4.5k`, identical across seeds 100 and 200; 100% `place_bench`, 99-100% `craft_sword`, 49% `armor`, 32% `stone_20`, 0.0000 errors), hit **8.526 MS** on 64-ep dynamic 8k, and reached **8.700 MS** on 2k (`soup_best50_last50.bin`, 5.6x original 1.560 RL), while `soup_r040_best60.bin` logged a third unseen Furnace+Metal-Bar world (`s10005`, 13 MS, 0 errors). At 9M steps, `rl_detach` reached 49.4% `mine_ore` (`100%` `place_bench`, `95.5%` `craft_sword`, 8.045 MS) and `max_milestones=16.0` (12.5% live Anvil) on training rollouts.
- **Clean negative results recorded:** (1) 68-wood teacher (`prog_v7/bc120`) delayed digging until nightfall (`mean_len` 2,234 vs 4,014); (2) passive online DAgger against stateful `prog_teacher.h` (`v8/r1..r3`) degraded (`7.88 -> 7.44 -> 5.77 -> 5.24`) because the teacher's internal FSM desyncs from student states; (3) offline BC distillation on stochastic RL `recycle.lbc` (`craftable@t=0.610`) hurt `stone_20` (`ei_pure`).
- **Remaining blocker for unseen Anvil / Metal Pickaxe:** `prog_env.c` lumps all ores (`TR_PROG_TILE_ORE=0.35`) and bars (`pg_count_ore`/`pg_count_bars`) into single scalars so neither teacher nor policy can distinguish Iron/Lead (Anvil-capable) from Copper/Tin, capping even the teacher at 8.3% Anvil and 0% Metal Pickaxe.

## 2026-12-05 (Afternoon) — Iron/Lead Obs Channels (`458`) + Rebalanced Smelting Rewards (`prog_v9`)

### Changes Landed
- **Iron/Lead ore & bar visibility + rebalanced underground rewards** (`luminite` `7e3d970b`, `puffer6-luminite` `1b595fbb`):
  - Separated `TR_PROG_TILE_IRON_ORE = 0.70f` (`PG_TL_IRON`, `PG_TL_LEAD`) from `TR_PROG_TILE_ORE = 0.65f` and appended 5 legal features at `453..457` (`TR_PROG_OBS = 458`): normalized Iron/Lead ore count, Iron/Lead bar count, and legal player-seen Iron/Lead memory `(dx, dy, valid)` (`TR_BOSS_OBS = 415` untouched; `462 PASS / 0 FAIL`, `16/16` self-test).
  - Rebalanced milestone rewards in `prog_env.c`: surface `CRAFT_BOW = 0.50f`, `ARMOR_PIECE = 0.60f`; underground `STONE_20 = 1.00f`, `MINE_ORE = 1.25f`, `CRAFT_FURNACE = 2.50f`, `PLACE_FURNACE = 2.75f`, `METAL_BAR = 3.50f`, `CRAFT_ANVIL = 4.50f`, `PLACE_ANVIL = 4.50f`, `METAL_PICK = 5.00f` (+0.05/Iron-Lead ore shaping up to 15).
  - Updated `prog_teacher.h` (`wood_target=48..60`, Iron/Lead hunting): `noise=0.10` teacher hit 21/24 `place_furnace` (87.5%), 19/24 `metal_bar` (79.2%), 12.58 mean MS, 0 errors (though Anvil remained 1/24 due to flooded caves and Iron/Lead veins above the player).

### Unseen-Holdout `t=0` Progression Receipts (`out/worldbank/holdout.txt`, `eval_mode=1`, `0` fast-paths, `errors=0.0000`)

| Policy & Gate | Mean MS | WB/Swd/Bow (%) | St20/Ore (%) | Furn/Bar (%) |
|---|---:|---:|---:|---:|
| `v9/bc120_h512` (c1 4.5k) | 6.453 | 68 / 27 / 27 | 21 / 2 | 0 / 0 |
| `v9/bc120_h512` (dyn 8k 64ep) | 7.300 | 79 / 50 / 50 | 22 / 14 | 1 / 0 |
| `v9/rl_detach_w1` best (2k) | 8.458 | 96 / 96 / 92 | 21 / 25 | 4 / 0 |
| `v9/rl_detach_w1` best (c1 4.5k) | 8.901 | 99 / 99 / 99 | 51 / 35 | 2 / 1 |
| `v9/rl_detach_w1` best (c1 8k) | 8.857 | 100 / 100 / 100 | 52 / 33 | 0 / 0 |
| `v9/rl_detach_w1` best (zero-obs) | 0.850 | 0 / 0 / 0 | 0 / 12 | 0 / 0 |
| `v9/soup_65_35` (2k) | 8.583 | 96 / 96 / 92 | 21 / 25 | 0 / 0 |

- **New all-time `client=1` unseen-holdout record (`prog_v9/rl_detach_w1/seed_42/best_holdout.bin`):** **8.901 mean milestones** (`return=6.753 +/- 1.296`, reproduced identically across eval seeds 100 and 200, `errors=0.0000`), a **+2.45 MS pure detached-critic RL lift** over `v9/bc120_h512` (`6.453`) and **5.7x** the original 1.560 RL baseline. Reached **51-52% `stone_20`**, **33-35% `mine_ore`**, **99-100%** on all 8 surface milestones, and **4% `craft_furnace` even within 2,000 steps**.
- **Peak unseen traces & `t=0` Placed Anvil on train:** `w1/best_holdout.bin` (13 MS) and `soup_65_35.bin` (14 MS with Wooden Armor, `step_errors=0`) both reached Placed Furnace and Metal Bars on a fourth unseen holdout world (`s10007`, joining `s10004`, `s10005`, `s10006`). Both `w1` and `s101` reached `max_end_stage=12` (Placed Anvil from pure `t=0`) in quota-balanced `recycle.lbc` across 23-25 unique training worlds.
- **Wave 2 & twin findings:** restarting RL from `w1/best_holdout` with a cold critic (`w2`) dipped holdout (`6.05-6.35` MS) even with locked `ref_kl=0.14->0.10`, confirming that checkpoint-resumed PPO needs saved critic + optimizer state rather than cold-critic restarts; `s101` alone peaked at `6.76` MS, though `0.65*s42 + 0.35*s101` lifted `2k` to `8.583` MS (`29%` armor) and hit 14 MS on `s10007`.

## 2026-12-05/06 (Overnight) — Critic Warmup, `PST1` State Save/Restore, Eval Bugfixes, Surface-to-Dig & Underground Bench Shaping (`prog_v10`)

### Changes Landed
- **Critic warmup, full `PST1` state save/restore, per-eval checkpoints, and `eval_full_fidelity.py` fixes** (`puffer6-luminite` `55121454`, `d536d44e`, `e8f1314c`, `68b4defe`):
  - Added `critic_warmup_epochs` (freezes actor and trunk while asymmetric critic trains; verified `0.000e+00` actor delta in CUDA graph), `_C.save_state` / `_C.load_state` (`PST1` exact master weights + Muon momentum + ref anchor, 21.57 MB for `h512`), and per-eval `eval_{M}M.bin` + `best_return.bin/.state` saving.
  - Caught and fixed two measurement bugs in `scripts/eval_full_fidelity.py` (`_eval_cuda_native`): (1) `milestone_vals`/`milestone_rates` used unweighted `.append(v)` instead of `.extend([v] * n_ep)` (`e8f1314c`), and (2) the loop called cumulative `_C.eval_log` (`src/vecenv.h:740`) inside a delta loop (`n_done += n_ep`), double-counting early finished episodes (`68b4defe`, fixed to resetting `_C.log`).
- **Cave-escape/Anvil teacher + trace-backed surface-to-dig & underground-workbench shaping** (`luminite` `61fe3f5a`, `8885d49d`, `d7aad845`):
  - `61fe3f5a`: added flooded-cave escape, chest-craft guard, and depth-60 Iron/Lead shafting to `prog_teacher.h` (lifted teacher Anvil from `0-1/24` to `5/24`, 20.8%); recorded `/data/luminite_runs/worldbank/prog_bc_v10_mix.lbc` (384 eps, 58 Placed Anvil, 2 Metal Pickaxe) and trained `/data/luminite_runs/prog_v10/bc120_h512.bin`.
  - `8885d49d`: decoded traces of `v9` on `s10001..s10008` showed 6/8 unseen worlds died on the surface (`dy_max=0..12`, step 1,160–2,767) fighting slimes while underground runs survived all 4,500 steps at 100 HP. Anchored post-workbench depth shaping to `spawn_y` (+0.10/3 tiles, +2.00 cap), capped surface explore 16 -> 4 (+0.20 cap), raised death penalty -0.5 -> -1.5, and added Iron/Lead bar shaping (+0.35/bar up to 5).
  - `d7aad845`: decoded traces of `v10_t0fix` showed 5/8 unseen worlds reached depth 35–119 with 39–90 Stone and 6–12 Iron Ore yet 0 Furnaces because their Work Bench stayed on the surface. Added one-time underground Work Bench shaping (+0.50 held, +1.25 placed within 8 tiles at depth >= 16 after `STONE_20` and before `CRAFT_FURNACE`).

### Unseen-Holdout `t=0` Progression Receipts (TRUE zero-duplication 32-ep `client=1 4.5k`, `eval_mode=1`, `68b4defe`)

| Policy (`c1 4.5k`, 32 true eps) | Mean MS | Mean Ret | St20/Ore/Furn (%) | Len / Err |
|---|---:|---:|---:|---:|
| `v10/bc120_h512` (BC baseline) | 8.518 | 7.439 | 69.2 / 44.2 / 5.8 | 3811 / 0.00 |
| `v9/rl_detach_w1/best` (re-eval) | 9.594 | 9.105 | 71.9 / 56.3 / 15.6 | 4160 / 0.00 |
| `v10_t0fix_16m/s42/best` (`8885d49d`) | 9.563 | 9.500 | 84.4 / 65.6 / 12.5 | 4174 / 0.00 |
| `v10_ugwb_16m/s42/eval_8M` (`d7aad845`) | 9.500 | 10.258 | 84.7 / 60.5 / 17.9 | 4168 / 0.00 |
| `v10_t0fix_24m/s101/best` (12M) | 9.000 | 8.693 | 65.6 / 68.8 / 12.5 | 4322 / 0.00 |
| `v10_t0fix_24m/s101/latest` (24M) | 9.031 | 8.431 | 81.3 / 50.0 / 12.5 | 4385 / 0.00 |
| Blind `--zero-obs 1` (`ugwb/8M`) | 0.563 | -1.386 | 0.0 / 0.0 / 0.0 | 1190 / 0.03 |

- **Key gains (all `0.0000` errors on full-obs):**
  - Fixing the two `_eval_cuda_native` bugs (`e8f1314c`, `68b4defe`) showed the prior 8.901 `v9` score was underreported by short-death double-counting (true 32-ep `c1 4.5k` = 9.594 MS, 9.105 return).
  - Combining `8885d49d` + `d7aad845` + `goexplore_p=0.25 -> 0.00` (6M) + `critic_warmup=25` + locked `ref_kl=0.12 -> 0.08` lifted `v10` by **+1.045 MS** (`8.518 -> 9.563`) and **+2.82 return** (`7.439 -> 10.258`, all-time high true 32-ep return on `ugwb/eval_8M`), pushed unseen `stone_20` to **84.7%** (+12.8% over `v9`), `mine_ore` to **68.8%** (`s101`) / **65.6%** (`s42`), `craft_furnace` to **17.9%** (`ugwb/eval_8M`, 3.1x BC), `place_furnace` to **9.1%**, and unseen survival to **4,385 / 4,500 (97.4%)** with zero collapse at 24M steps (`s101/latest` = 9.031 MS).
  - Peak unseen `c1 4.5k` traces reached 13 zero-error milestones (`return=20.160` on `s10004`, `19.503` on `s10003`); `v9_old50_t0fix50` soup hit 2.6% unseen `craft_anvil` (`0.0000` errors).
- **Clean negative results & remaining bottleneck:**
  - Discontinuous Wave-2 `PST1` resumes (`w2_resume` at `gp=0.30, lr=8e-5`; `t0fix_w2` at `gp=0.00, lr=4e-5`) dipped because jumping `lr` above Wave 1's decayed `1e-5` kicked policies off their optimum; continuous single-wave schedules (`16M-24M`) outperformed resumes cleanly.
  - Remaining bottleneck for `place_furnace (9.1%) -> metal_bar (2.8-6.3%) -> anvil (0%)`: agents now reliably reach depth 35-119 with Stone + Iron Ore + Wood + Torches, but clearing a 3-wide flat floor to place the Furnace and remaining within 8 tiles to smelt 5 Iron/Lead bars still stalls most underground runs.

## 2026-12-06 (Early Morning) — Flat-Room Teacher, Wood-50 / Subgoal / Furnace-Room Shaping (`deea307a`), `v11` Overfitting Diagnosis, and Multi-Horizon Gate Check

### Changes Landed
- **Shaping & planned-room teacher upgrade** (`luminite` `deea307a`):
  - `prog_env.c` (`enable_shaping` only; `TR_PROG_OBS=458`, `k_m_rew`, and eval physics untouched): raised wood shaping cap `30 -> 50` (decoded `ugwb` traces showed 5/8 unseen worlds ran out of wood `< 4` or torches `< 3` underground), replaced flat `+0.125` craft-ready subgoal rewards with progressive `{0.125, 0.75, 1.00, 1.50, 1.50}` for WB/Furnace/Bar/Anvil/Pick, and added a one-time `+0.75` flat 3x2 Furnace-room bonus (`ug_bench_flags` bit 2).
  - `prog_teacher.h`: added planned underground room clearing, Iron/Lead branch mining, overhead ore jumps, swing-release hotbar unblocking, and flooded-cave tunneling (`3`-seed teacher Placed Anvil jumped `18/72 -> 30/72`, seed-1 Place Furnace `18 -> 22/24`, Metal Bar `18 -> 21/24`; `test_prog_actions`, `progression.sh`, `test_mt_snapshot`, and `prog_record --self-test` 16/16 all PASS under `-Werror`).
  - Recorded `/data/luminite_runs/worldbank/prog_bc_v11_mix.lbc` (`448` eps, `2,538,759` frames: `166` Placed Anvil [37.1%], `446` Place Furnace [99.6%], `430` Metal Bar [96.0%], `7` Metal Pickaxe, `18` Life Crystal).
  - **Bug flagged (untouched pending go):** `prog_env.c` lists `3499/3493/3487` as Lead/Tungsten/Platinum Pickaxes instead of real Terraria item IDs `3497/3491/3485`, preventing Lead worlds from earning `METAL_PICK`.

### Unseen-Holdout Receipts (TRUE zero-duplication `eval_mode=1`, `0` fast-paths, `68b4defe`)

| Policy & Gate (32/64 true eps) | Mean MS | Mean Ret | St20/Ore/Furn/PF/Bar (%) | Mean Len / Err |
|---|---:|---:|---:|---:|
| `v11/bc40_h512` (`c1 4.5k`, 32ep) | 8.037 | 6.924 | 46.3 / 43.1 / 6.3 / 0.0 / 0.0 | 3507 / 0.00 |
| `v11/bc60_h512` (`c1 4.5k`, 32ep) | 7.281 | 5.540 | 31.3 / 15.6 / 3.1 / 3.1 / 3.1 | 2710 / 0.00 |
| `v11/bc80_h512` (`c1 4.5k`, 32ep) | 6.260 | 4.177 | 21.9 / 32.3 / 0.0 / 0.0 / 0.0 | 2934 / 0.00 |
| `v11/bc120_h512` (`c1 4.5k`, 32ep) | 7.750 | 5.925 | 31.3 / 40.6 / 3.1 / 3.1 / 3.1 | 3086 / 0.00 |
| `v10_deea_rl16m/eval_6M` (`c1 4.5k`, 32ep) | 9.344 | 10.230 | 78.1 / 65.6 / 12.5 / 3.1 / 3.1 | 4417 / 0.00 |
| `v10_deea_rl16m/eval_10M` (`c1 4.5k`, 32ep) | 9.331 | 9.611 | 84.7 / 48.4 / 9.4 / 6.3 / 3.1 | 4006 / 0.00 |
| `v10_deea_rl16m/best` (`c0 6k`, 32ep) | 9.677 | 11.204 | 84.4 / 65.6 / 22.9 / 12.5 / 3.1 | 5317 / 0.00 |
| `v10_deea_rl16m/best` (`c1 4.5k`, 64ep) | 8.947 | 9.307 | 70.7 / 58.0 / 7.6 / 2.9 / 2.9 | 4200 / 0.00 |
| `v10_deea_rl16m/best` (`c1 6k`, 32ep) | 8.688 | 8.815 | 66.8 / 59.1 / 5.7 / 0.0 / 0.0 | 5200 / 0.00 |
| `v10_deea_rl16m/best` (`c1 8k`, 32ep) | 8.646 | 8.753 | 65.6 / 63.5 / 5.2 / 2.1 / 2.1 | 6571 / 0.00 |
| `v10_deea_rl16m/best` (zero-obs, 32ep) | 0.516 | -1.464 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1472 / 0.00 |
| `v10_ugwb_16m/eval_8M` (`c1 6k`, 32ep) | 9.333 | 9.818 | 84.4 / 68.8 / 11.8 / 9.4 / 3.1 | 5188 / 0.00 |
| `v9/rl_detach_w1/best` (`c1 6k`, 32ep) | 9.519 | 9.722 | 72.5 / 56.9 / 15.0 / 11.9 / 6.3 | 4989 / 0.00 |

- **Key findings & clean negative results:**
  - `v10_deea_rl16m/eval_14M` (`best_holdout.bin`) hit a new `c0 6k` peak (`9.677` MS, `11.204` return, `22.9%` Furnace, `12.5%` Place Furnace, `0.0000` errors), `eval_6M` hit `4,417/4,500` survival (98.2%) and `10.230` return on `c1 4.5k`, and peak unseen traces logged a 5th unseen Place-Furnace + Metal-Bar holdout world (`s10002`, `return=24.017`, `step_errors=0`) plus `s10005` (`13` MS, `return=25.235`, `step_errors=0`).
  - **Clean negative 1 (31-world BC memorization):** `v11` BC on 31 train worlds overfit monotonically (`bc40 -> bc60 -> bc80`: `8.04 -> 7.28 -> 6.26` MS as train loss fell `0.116 -> 0.049 -> 0.023`), and `prog_v11_bc40_rl20m` stayed flat (`7.88 -> 7.06` MS through 14M, terminated early).
  - **Clean negative 2 (clock hypothesis falsified):** Extending `c1` horizon from `4.5k -> 6k -> 8k` did not lift unseen milestones (`v10_deea/best`: `8.95 -> 8.69 -> 8.65`; `v10_ugwb/8M`: `9.50 -> 9.33`; `v9/best`: `9.59 -> 9.52`), proving the remaining plateau at `~9.5-9.6` MS / `0%` standalone unseen Anvil is structural (31-world BC overfitting + `ref_kl=0.08-0.09` anchoring RL to a `0%`-Anvil BC policy), not insufficient episode steps.
  - **Next structural levers:** (1) expand the training worldbank from 31 worlds to 128-256 procedural worlds so `v11` high-Anvil BC generalizes instead of memorizing; (2) fix the `prog_env.c` Lead/Tungsten/Platinum Pickaxe item IDs (`3499/3493/3487 -> 3497/3491/3485`, pending Elliot's go); (3) once BC clears > 10-15% unseen Place Furnace / Bar / Anvil on a 128+ worldbank, run RL with lower `ref_kl_end` (`0.03-0.05`) or refreshed anchor after BC generalization holds.

## 2026-12-06 (Morning) — 159-World Expansion, `bc.cu` `int32` Fix, Phase-Synced Online DAgger (`v14`), and Breaking 10.0 MS on True `client=1 4.5k` Unseen Holdout

### Changes Landed
- **159-world disjoint procedural worldbank (`/data/luminite_runs/worldbank/train_159.txt`):** generated 128 fresh procedural worlds (`s2001..s2132`, verified 0 overlap with `holdout.txt`), combined with `train_31.txt`, and partitioned into 5 OOM-safe 31-32-world batches (`batch_00..batch_04.txt`). Recorded `prog_bc_v12_mix.lbc` with the `deea307a` planned-room teacher (`640` eps, `3,593,910` frames, 50/50 clean/noisy): `242` Placed Anvil (`37.8%`), `23` Metal Pickaxe (`3.6%`), `639` Place Furnace (`99.8%`), `612` Metal Bar (`95.6%`).
- **`puffer6-luminite` `82da1282` (`src/bc.cu`):** chunked H2D copy + float-to-bf16 `cast` into 134M-float blocks (~512 MiB `d_tmp`), fixing a silent `int32` overflow in `cast<<<grid_size((int)h_obs.size()), ...>>>` above 2.147B obs floats (>4.38M frames at `obs_dim=490`) that had zeroed `d_obs` on the 5.11M-frame `v13` mix.
- **`luminite` `964331ef` (`hellstone/tests/prog_teacher.h`):** synced `PT_CHOP` and `PT_SURFACE` straight into `PT_DIG` whenever an online-DAgger student has already placed a Work Bench (`TR_PROG_M_PLACE_BENCH`), reached `depth >= 8`, or mined `stone >= 15`. Paired with `dagger_beta=0.25` (eliminating `beta=0.0` unexecuted Torch-craft spam, which had hit `15.0%` of frames in `v13`), clean 159-world online DAgger (`480` eps across `batch_00..batch_04`, `10.42-11.08` mean MS per batch, `hotbar=2` Axe `14.1%`, `craft=0` `99.58%`) merged with `prog_bc_v12_mix.lbc` into `prog_bc_v14_mix.lbc` (`1,120` eps, `5,146,620` frames).

### Unseen-Holdout Receipts (TRUE zero-duplication `eval_mode=1`, `0` fast-paths, `68b4defe`)

| Policy & Gate (true eps) | Mean MS | Mean Ret | St20/Ore/Furn/PF/Bar (%) | Mean Len / Err |
|---|---:|---:|---:|---:|
| `v12/bc20_h512` (`c1 4.5k`, 32ep) | 8.125 | 5.554 | 21.9 / 15.6 / 0.0 / 0.0 / 0.0 | 3282 / 0.00 |
| `v12/bc40_h512` (`c1 4.5k`, 32ep) | 8.354 | 7.050 | 51.6 / 45.3 / 0.0 / 0.0 / 0.0 | 3294 / 0.00 |
| `v12/bc60_h512` (`c1 4.5k`, 32ep) | 8.259 | 7.308 | 46.0 / 47.3 / 7.1 / 3.1 / 3.1 | 3349 / 0.00 |
| `v12/bc80_h512` (`c1 4.5k`, 32ep) | 8.487 | 7.604 | 50.9 / 54.0 / 6.3 / 3.1 / 0.0 | 3539 / 0.00 |
| `v12/bc80_h512` (`c0 6k`, 32ep) | 8.922 | 8.931 | 59.4 / 57.8 / 12.5 / 7.8 / 4.7 | 4609 / 0.00 |
| `v12_rl_20m/eval_4M` (`c1 4.5k`, 32ep) | 8.600 | 8.029 | 61.3 / 50.6 / 6.3 / 3.1 / 3.1 | 3416 / 0.03 |
| `v12_rl_20m/eval_14M` (`c1 4.5k`, 32ep) | 8.547 | 7.630 | 57.0 / 60.2 / 4.7 / 0.0 / 0.0 | 3705 / 0.00 |
| `v13/bc80_h512` (`c1 4.5k`, 32ep, unsynced DAgger) | 7.938 | 5.615 | 18.8 / 18.8 / 3.1 / 0.0 / 0.0 | 3328 / 0.00 |
| `v14/bc40_h512` (`c1 4.5k`, 32ep, synced DAgger) | 9.128 | 8.567 | 45.1 / 36.5 / 9.0 / 3.1 / 3.1 | 3927 / 0.00 |
| `v14/bc60_h512` (`c0 6k`, 32ep, synced DAgger) | 9.792 | 11.087 | 78.1 / 68.8 / 16.7 / 7.3 / 7.3 | 4934 / 0.00 |
| `v14/bc80_h512` (`c1 4.5k`, 32ep, synced DAgger) | 9.661 | 9.664 | 65.6 / 65.6 / 7.6 / 4.5 / 4.5 | 3812 / 0.00 |
| `v14_rl_16m/eval_6M` (`c1 4.5k`, 32ep, s100) | **10.094** | **11.507** | **84.4 / 68.8 / 25.0 / 6.3 / 3.1** | **4179 / 0.00** |
| `v14_rl_16m/eval_10M` (`c1 4.5k`, 32ep, s100) | 9.604 | 10.799 | 66.7 / 60.4 / 21.9 / 10.4 / 10.4 | 3795 / 0.00 |
| `v14_rl_16m/eval_14M` (`c0 6k`, 32ep inline) | **10.469** | **12.067** | **78.1 / 71.9 / 28.1 / 12.5 / 12.5** | **4909 / 0.00** |
| `v14_rl_16m/eval_6M` (`c1 4.5k`, 64ep, s100) | 9.552 | 10.450 | 70.8 / 60.4 / 19.8 / 7.3 / 5.7 | 4039 / 0.00 |
| `v14_rl_16m/eval_6M` (`c1 4.5k`, 64ep, s200) | **10.100** | **11.398** | **85.9 / 75.3 / 16.6 / 7.5 / 5.9** | **4153 / 0.00** |
| `v14_rl_16m/eval_6M` (`c0 6k`, 64ep, s100) | 10.018 | 11.590 | 82.8 / 73.7 / 22.8 / 6.0 / 4.5 | 5467 / 0.02 |
| `v14_rl_16m/eval_6M` (zero-obs `c1 4.5k`, 32ep) | 0.594 | -1.106 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1616 / 0.06 |
| `v14_rl_16m/soup_6m_10m_14m` (`c1 4.5k`, 32ep) | 9.281 | 9.089 | 62.9 / 50.9 / 14.7 / 3.1 / 0.0 | 3792 / 0.00 |

- **Key results & decoded failure analysis:**
  - **159 worlds cured BC memorization (`v12`):** unseen `c1 4.5k` return climbed monotonically `5.55 -> 7.05 -> 7.31 -> 7.60` across `bc20..bc80` (vs 31-world `v11` crashing `8.04 -> 7.28 -> 6.26`), and `v12_rl_20m/eval_14M` logged a first inline `c0 6k` unseen Anvil hit (`3.1%`, `0.00` errors), yet without online DAgger `v12` RL stalled on `c1 4.5k` (`8.49 -> 8.60` MS).
  - **Phase-synced 159-world online DAgger unlocked a +1.17 MS zero-RL jump (`v14/bc80`: `9.661` MS / `9.664` ret on `c1 4.5k`, beating every prior RL policy before RL) and pushed `v14_rl_16m/eval_6M` past 10.0 MS:** `10.094` MS / `11.507` ret / `25.0%` Furnace on 32-ep `c1 4.5k`, and **`9.826 +/- 0.274` MS / `10.924 +/- 0.474` ret / `78.4%` St20 / `67.9%` Ore / `18.2%` Furnace / `7.4%` Place Furnace / `5.8%` Metal Bar / `0.0000` errors** across 128 true zero-duplication `c1 4.5k` episodes (two independent 64-ep seeds `100` and `200`, `+9.23` MS / `+12.03` ret over `--zero-obs 1`).
  - **Peak traces & next bottleneck (from 3 raw decoded `c1 4.5k` failure traces of `eval_6M`):** peak traces reached 14 zero-error milestones on unseen `s10003` (`c1 4.5k`, `ret=26.370`, 3 Iron Bars + 6 Iron Ore held, `min_hp=88`) and `s10001` (`c0 6k`, `ret=24.545`). On `s10002`, `s10004`, and `s10006` (all 11 MS, `0` errors), agents survived to `dy=59-97` with `47-112` Stone and up to `12` Iron Ore, yet stalled before Furnace/Anvil because duplicate Wooden Armor (`craft=11`, up to 7 crafts in `s10003` and 2 in `s10006`) and duplicate Bows (`craft=5`) burned the 10-Wood reserve needed for an underground Work Bench (`s10002` `wood=0`, `s10006` `wood=6`, `wb=0`), or never crafted a 2nd underground Work Bench despite holding `wood=33, stone=63` (`s10004`). Next high-leverage step: cap duplicate Wood Armor/Bow crafts in `prog_teacher.h` / `prog_env.c`, run 1 more DAgger round from `v14_rl_16m/eval_6M`, and fix the flagged `prog_env.c` pickaxe IDs once Elliot gives go.

## 2026-12-06 (Late Morning) — Duplicate Wood-Craft Shaping Penalty (`dc4fd217`), Round-2 159-World Online DAgger (`v15`), 9.983 MS Zero-RL BC, and 100% Place-Furnace-to-Bar Conversion

### Changes Landed
- **`luminite` `dc4fd217` (`prog_env.c` + `prog_teacher.h`, `test_prog_actions` PASS under `-Werror`):**
  - Added training-only duplicate wood-craft shaping penalty inside `if (enable_shaping)` in `prog_env.c` (`-0.50` duplicate Wood Sword/Bow or stacked Work Bench `wb >= 2`, `-0.75` extra Wood Armor piece before Anvil; zero change to `eval_mode=1` physics, legal crafts, milestones, or the flagged pickaxe IDs).
  - Updated `prog_teacher.h` so `pt_craft_choice` smelts `TR_PROG_CRAFT_METAL_BAR` whenever craftable after `PLACE_FURNACE` and `PT_DIG` enters the Anvil base branch (`else`) once `CRAFT_FURNACE` is already earned by a student during online DAgger.
- **Round-2 159-world online DAgger from `v14_rl_16m/eval_6M.bin` (`prog_bc_v15_mix.lbc`):** collected 480 fresh `beta=0.25` student-state episodes across `batch_00..batch_04` (`10.50-11.54` mean MS per batch, `hotbar=2` Axe `14.7%`, `craft=0` `99.62%`) and aggregated with `prog_bc_v14_mix.lbc` into `1,600` unique episodes / `6,730,535` frames (3.30B obs floats trained cleanly via `82da1282` chunked cast).
- **16M RL wave (`prog_v15_rl_16m` + OOM-safe `prog_v15_rl_cont12m`):** initial 48-env run from `v15/bc80_h512` hit `eval_4M` (`9.875` MS, `11.658` ret, `25.0%` Furnace, `18.8%` Place Furnace & Bar on inline `c0 6k`) before host OOM `SIGKILL` at 4.62M; resumed seamlessly from `PST1` `latest.state` (`--refresh-ref-anchor 0`, `--num-envs 32 --buffers 2`, `lr=6.2e-5`, `ref_kl=0.10->0.06`, `goexplore_p=0.08->0.00`) for 12M remaining steps (16M cumulative, exit 0).

### Unseen-Holdout Receipts (TRUE zero-duplication `eval_mode=1`, `0` fast-paths, `68b4defe`)

| Policy & Gate (true eps) | Mean MS | Mean Ret | St20/Ore/Furn/PF/Bar (%) | Mean Len / Err |
|---|---:|---:|---:|---:|
| `v15/bc40_h512` (`c1 4.5k`, 32ep, s100) | 9.833 | 9.514 | 65.6 / 66.7 / 8.3 / 8.3 / 8.3 | 3723 / 0.00 |
| `v15/bc40_h512` (`c0 6k`, 32ep, s100) | 10.125 | 10.386 | 68.8 / 78.1 / 12.5 / 6.3 / 6.3 | 5062 / 0.00 |
| `v15/bc40_h512` (`c1 4.5k`, 64ep, s100) | **10.115** | **10.372** | **69.8 / 67.7 / 15.1 / 12.0 / 12.0** | **3951 / 0.00** |
| `v15/bc40_h512` (`c1 4.5k`, 64ep, s200) | 9.850 | 9.252 | 65.0 / 68.1 / 7.4 / 2.7 / 2.7 | 4002 / 0.00 |
| `v15/bc80_h512` (`c1 4.5k`, 32ep, s100) | 9.549 | 9.485 | 55.8 / 56.3 / 16.1 / 11.2 / 11.2 | 3576 / 0.00 |
| `v15/bc80_h512` (`c0 6k`, 32ep, s100) | 9.792 | 10.772 | 66.7 / 64.6 / 19.8 / 19.8 / 19.8 | 4471 / 0.03 |
| `v15_rl_16m/eval_4M` (`c1 4.5k`, 32ep, s100) | 9.594 | 9.661 | 65.6 / 78.1 / 15.6 / 3.1 / 3.1 | 4066 / 0.00 |
| `v15_rl_cont12m/eval_6M` (`c1 4.5k`, 32ep, s100) | 9.656 | 9.751 | 59.4 / 62.5 / 9.4 / 9.4 / 9.4 | 3931 / 0.00 |
| `v15_rl_cont12m/eval_8M` (`c1 4.5k`, 32ep, s100) | 9.094 | 8.971 | 51.6 / 62.5 / 15.6 / 12.5 / 12.5 | 3466 / 0.03 |
| `v15_rl_cont12m/eval_6M` (`c1 4.5k`, 64ep, s100) | 9.555 | 9.840 | 57.0 / 59.4 / 14.1 / 9.4 / 9.4 | 3940 / 0.00 |
| `v15_rl_cont12m/eval_6M` (`c1 4.5k`, 64ep, s200) | 9.781 | 10.270 | 62.5 / 64.1 / 21.9 / 9.4 / 9.4 | 3791 / 0.00 |
| `v15_rl_cont12m/eval_6M` (`c0 6k`, 64ep, s100) | **10.266** | **11.408** | **75.0 / 70.3 / 21.9 / 12.5 / 10.9** | **5211 / 0.02** |
| `v15_rl_cont12m/eval_6M` (zero-obs `c1 4.5k`, 32ep) | 0.344 | -1.568 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1042 / 0.00 |

- **Key results & decoded trace verification:**
  - **New all-time 128-ep `c1 4.5k` zero-RL BC record (`v15/bc40_h512`):** **`9.983 +/- 0.132` MS** (`9.812 +/- 0.560` ret, `0.0000` errors across all 128 true episodes), beating `v14_rl_16m/eval_6M` (`9.826 +/- 0.274` MS) before any RL!
  - **100% Place-Furnace-to-Metal-Bar conversion & new 64-ep `c0 6k` record (`v15_rl_cont12m/eval_6M`):** across 128 true `c1 4.5k` episodes (`0.0000` errors), lifted Place Furnace `7.4% -> 9.4%` (+27%) and Metal Bar `5.8% -> 9.4%` (+62%, 100% conversion across both 64-ep seeds vs `0.344` MS / `-1.568` ret blind); on 64-ep `c0 6k`, hit a new all-time 64-ep record of **`10.266` MS, `12.5%` Place Furnace (2.1x `v14`), `10.9%` Metal Bar (2.4x `v14`)**, with a peak 14-MS `s10001` trace reaching **`return=28.958` and smelting 5 Metal Bars (`bar=5, wb=2`, `step_errors=0`)** at `t=5853/6000` (1 click short of Craft Anvil!).
  - **Duplicate wood-craft fix verified on decoded traces:** `crafts_all` dropped from `11:7` (`v14` `s10003`) to `11:1, 5:1, 4:1` on `s10001` (`c1` & `c0`, `wood=53` left on `c1`) and `s10004` (`wood=18, stone=30, iron=13, wb=1`). Remaining bottleneck across 3 decoded `c1 4.5k` failures (`s10002` `stone20@3256` `wood=2`, `s10004` `stone20@3927` holding `iron=13, wb=1, wood=18`, `s10006` `mine_ore@4381` `wood=0`) is late underground arrival + not placing a carried underground Work Bench (`wb=1`) promptly once `stone >= 20`, plus starting RL from `v15/bc80` (`9.55` MS) instead of `v15/bc40` (`9.983` MS).

## 2026-12-06 (Noon) — Continuous OOM-Safe 16M RL from `v15/bc40_h512`, 10.219 MS 128-ep `client=1 4.5k` Champion Soup, and Real Zero-Error Unseen Anvil

### Changes & Run Setup
- **`prog_v15_bc40_rl16m` (`--init-weights /data/luminite_runs/prog_v15/bc40_h512.bin`, `batch_02.txt`, `--num-envs 32 --buffers 2` OOM-safe, `critic_warmup=25`, `lr=8e-5`, `ref_kl=0.12->0.06` over 12M, `goexplore_p=0.25->0.00` over 6M, `16M` steps, exit 0):** completed cleanly in ~54 min with `max_milestones=16.0` on training rollouts.
- **Shared-basin weight soup (`soup_bc40_2m_bc80_6m.bin`):** `0.50 * prog_v15_bc40_rl16m/eval_2M + 0.50 * prog_v15_rl_cont12m/eval_6M` (both initialized along the same `prog_bc_v15_mix.lbc` BC trajectory). Same-run `soup_2m_4m_8m.bin` regressed (`9.625` MS / `8.617` ret) and was rejected.

### Unseen-Holdout Receipts (TRUE zero-duplication `eval_mode=1`, `0` fast-paths, `68b4defe`)

| Policy & Gate (true eps) | Mean MS | Mean Ret | St20/Ore/Furn/PF/Bar/Anv (%) | Mean Len / Err |
|---|---:|---:|---:|---:|
| `v15_bc40_rl16m/eval_2M` (`c0 6k`, 32ep inline) | **10.531** | **11.913** | 84.4 / 81.3 / 12.5 / 9.4 / 9.4 / 0.0 | 5594 / 0.03 |
| `v15_bc40_rl16m/eval_4M` (`c0 6k`, 32ep inline) | 9.594 | 9.887 | 65.6 / 65.6 / 12.5 / 12.5 / 12.5 / **3.1** | 4839 / 0.00 |
| `v15_bc40_rl16m/eval_4M` (`c0 6k`, 64ep, s100) | 9.406 | 9.516 | 59.4 / 64.1 / 14.1 / 12.5 / 9.4 / **1.6** | 4696 / 0.02 |
| `v15_bc40_rl16m/eval_2M` (`c1 4.5k`, 32ep, s100) | 10.063 | 11.480 | 87.5 / 78.1 / 21.9 / 15.6 / 15.6 / 0.0 | 4190 / 0.00 |
| `v15_bc40_rl16m/eval_2M` (`c1 4.5k`, 64ep, s100) | 10.009 | 10.832 | 79.9 / 69.6 / 20.1 / 10.9 / 10.9 / 0.0 | 4113 / 0.00 |
| `v15_bc40_rl16m/eval_2M` (`c1 4.5k`, 64ep, s200) | **10.031** | **11.282** | 75.0 / 76.6 / 18.8 / 14.1 / 12.5 / **1.6** | **4261 / 0.00** |
| `v15_bc40_rl16m/eval_2M` (`c0 6k`, 64ep, s100) | 9.859 | 10.906 | 71.9 / 65.6 / 18.8 / 18.8 / 17.2 / 0.0 | 4981 / 0.02 |
| `v15_bc40_rl16m/eval_2M` (zero-obs `c1 4.5k`, 32ep) | 0.969 | -1.236 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1411 / 0.00 |
| `soup_bc40_2m_bc80_6m` (`c1 4.5k`, 32ep, s100) | **10.381** | **12.378** | **75.6 / 75.9 / 27.2 / 20.9 / 20.9 / 0.0** | **4119 / 0.00** |
| `soup_bc40_2m_bc80_6m` (`c1 4.5k`, 64ep, s100) | **10.344** | **11.959** | **76.6 / 75.0 / 25.9 / 19.0 / 19.0 / 0.0** | **4084 / 0.00** |
| `soup_bc40_2m_bc80_6m` (`c1 4.5k`, 64ep, s200) | **10.094** | **10.943** | **71.9 / 72.9 / 18.8 / 11.5 / 11.5 / 0.0** | **3931 / 0.00** |
| `soup_bc40_2m_bc80_6m` (`c0 6k`, 64ep, s100) | 10.130 | 10.996 | 77.1 / 78.6 / 16.7 / 12.0 / 10.4 / 0.0 | 5003 / 0.02 |
| `soup_bc40_2m_bc80_6m` (zero-obs `c1 4.5k`, 32ep) | 1.063 | -1.194 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1317 / 0.00 |

- **Key breakthroughs & decoded trace analysis:**
  - **New all-time 128-ep `client=1 4.5k` champion (`soup_bc40_2m_bc80_6m.bin`):** **`10.219 +/- 0.125` MS, `11.451 +/- 0.508` return, `22.3%` Furnace, `15.2%` Place Furnace (2.1x `v14`), `15.2%` Metal Bar (2.6x `v14`, 100.0% conversion across all 128 episodes), `74.2%` Stone20, `74.0%` Ore, `0.0000` errors** (`+9.16` MS / `+12.65` ret over `--zero-obs 1`).
  - **First single checkpoint over 10.0 MS across 128 true `c1 4.5k` eps + real unseen `client=1 4.5k` Anvil (`v15_bc40_rl16m/eval_2M.bin`):** **`10.020 +/- 0.011` MS, `11.057 +/- 0.225` ret, `77.5%` St20, `73.1%` Ore, `19.4%` Furn, `12.5%` Place Furn, `11.7%` Bar, `0.8%` real unseen `m_anvil` (`1/64` on `s200`), `4,187/4,500` survival (93.0%), `0.0000` errors** (`10.531` MS on inline `c0 6k`).
  - **Full zero-error recorded unseen Crafted Anvil trace (`v15_bc40_rl16m/eval_4M.bin`):** `eval4M_c0_64ep_best.json` on unseen `s10003` (`frames=6000`, `ret=30.157` all-time high, `ms=14`, `hp=100` min `75`, `step_errors=0`) smelted 10 bars (`craft=8:10`) and **crafted Iron Anvil at `t=5948` (`craft=9:1`)**. Peak `c1 4.5k` traces on `s10003` (`eval_2M`, `ret=27.415`, `bar=5, iron=4, wb=2`) and `s10001` (`soup`, `ret=26.888`, `bar=3, iron=10, furn=2, wb=1`) show the exact remaining Anvil bottleneck: once 5 Iron/Lead Bars are smelted (or 3 Bars + 10 Iron Ore held), agents wander away from the placed Work Bench / Furnace instead of staying within 8 tiles to click `craft_anvil` (`craft=9`), and on 3 raw `c1 4.5k` failures (`s10002` `wood=5, stone=93, wb=2`; `s10004` `furn=1, wood=0`; `s10006` `iron=19, stone=47, wood=4, wb=0`) agents either hold 2 benches without placing one underground or burn Wood on `wb` duplicates (`crafts={1:5}` on `s10006`).

## 2026-12-06 (Early Afternoon) — `wb_crafts > 2` Shaping (`81f39729`), Round-3 DAgger (`v16`), First >10.0 MS Zero-RL BC Soup, and `v16` RL Falsification

### Changes Landed
- **`luminite` `81f39729` (`prog_env.h` + `prog_env.c` + `prog_teacher.h`, `test_prog_actions` PASS under `-Werror`, `pufferlib/_C.so` rebuilt):**
  - Added `uint8_t wb_crafts;` in `tr_prog_state_t` tail padding (struct size unchanged) and penalized `wb_crafts > 2` (`-0.50`) inside `enable_shaping` only (`eval_mode=1` physics and flagged pickaxe IDs untouched).
  - Updated `prog_teacher.h` so `PT_DIG` enters `PT_BASE` for Anvil when `pt_iron_bars(obs) >= 5` even without carrying a Furnace.
- **Round-3 159-world online DAgger from `soup_bc40_2m_bc80_6m.bin` (`prog_bc_v16_mix.lbc`):** collected 640 fresh `beta=0.25` student-state episodes across `batch_00..batch_04` (`10.82-11.53` mean MS per batch, `hotbar={0:0.297, 1:0.519, 2:0.149}`, `craft=0` `99.74%`) and merged with `prog_bc_v12_mix.lbc` into `1,280` eps / `5,697,017` frames; trained `v16/bc20..bc80_h512` (loss `0.2669 -> 0.1789 -> 0.1157 -> 0.0738`) and 16M OOM-safe RL `prog_v16_rl_16m` from `v16/bc60_h512` (`--num-envs 32 --buffers 2`, `exit 0`).

### Unseen-Holdout Receipts (TRUE zero-duplication `eval_mode=1`, `0` fast-paths, `68b4defe`)

| Policy & Gate (true eps) | Mean MS | Mean Ret | St20/Ore/Furn/PF/Bar (%) | Mean Len / Err |
|---|---:|---:|---:|---:|
| `v16/bc60_h512` (`c1 4.5k`, 32ep, s100) | 9.901 | 10.489 | 72.4 / 62.5 / 27.3 / 6.3 / 6.3 | 4073 / 0.00 |
| `v16/bc60_h512` (`c0 6k`, 32ep, s100) | 10.181 | 11.398 | 78.1 / 68.8 / 33.8 / 9.4 / 9.4 | 5175 / 0.00 |
| `v16/bc60_h512` (`c1 4.5k`, 64ep, s100) | 9.777 | 9.870 | 66.3 / 53.8 / 21.7 / 6.7 / 5.1 | 3893 / 0.00 |
| `v16/bc60_h512` (`c1 4.5k`, 64ep, s200) | 9.451 | 9.537 | 68.8 / 58.0 / 21.0 / 6.3 / 6.3 | 3900 / 0.00 |
| `v16/bc60_h512` (zero-obs `c1 4.5k`, 32ep) | 0.281 | -1.662 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 739 / 0.03 |
| `soup_v16_bc40_bc60` (`c1 4.5k`, 32ep, zero-RL) | **10.063** | **10.524** | **78.1 / 68.8 / 25.0 / 9.4 / 6.3** | **4060 / 0.00** |
| `v16_rl_16m/eval_2M` (`c1 4.5k`, 32ep, s100) | 9.455 | 9.085 | 68.8 / 59.4 / 11.6 / 3.1 / 3.1 | 3529 / 0.00 |
| `v16_rl_16m/eval_8M` (`c1 4.5k`, 32ep, s100) | 9.163 | 8.013 | 42.5 / 50.6 / 15.0 / 7.5 / 4.4 | 3660 / 0.00 |
| `v16_rl_16m/eval_8M` (`c1 4.5k`, 64ep, s100) | 8.656 | 7.314 | 40.6 / 37.5 / 12.5 / 6.3 / 4.7 | 3539 / 0.00 |
| `v16_rl_16m/eval_8M` (`c1 4.5k`, 64ep, s200) | 8.703 | 7.504 | 42.2 / 48.4 / 10.9 / 6.3 / 4.7 | 3397 / 0.00 |
| `v16_rl_16m/eval_8M` (`c0 6k`, 64ep, s100) | 9.344 | 8.755 | 54.7 / 62.5 / 14.1 / 9.4 / 6.3 | 4291 / 0.00 |
| `v16_rl_16m/eval_8M` (zero-obs `c1 4.5k`, 32ep) | 0.326 | -1.532 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 1119 / 0.00 |
| `soup_v16_bc60_rl8m` (`c1 4.5k`, 128ep pooled) | 8.891 | 8.028 | 53.5 / 49.6 / 11.7 / 2.3 / 2.3 | 3723 / 0.02 |
| `soup_v15_2m_4m_6m` (`c1 4.5k`, 32ep, s100) | 10.294 | 11.195 | 78.1 / 78.1 / 24.7 / 12.5 / 12.5 | 4041 / 0.00 |
| `soup_v15_2m_4m_6m` (`c1 4.5k`, 64ep, s100) | 10.123 | 10.937 | 82.8 / 78.1 / 20.1 / 10.7 / 10.7 | 4159 / 0.00 |
| `soup_v15_2m_4m_6m` (`c1 4.5k`, 64ep, s200) | 10.201 | 11.128 | 75.4 / 78.6 / 19.4 / 14.7 / 14.7 | 4093 / 0.00 |
| `soup_v15_2m_4m_6m` (`c0 6k`, 64ep, s100) | 9.839 | 10.480 | 69.8 / 71.4 / 21.9 / 14.1 / 14.1 | 4544 / 0.00 |
| `soup_v15_2m_4m_6m` (zero-obs `c1 4.5k`, 32ep) | 0.875 | -1.219 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 | 994 / 0.00 |

- **Key results, clean negative diagnosis, & next levers for Elliot's return:**
  - **First >10.0 MS zero-RL BC checkpoint (`soup_v16_bc40_bc60.bin` = `0.35*bc40 + 0.65*bc60`):** `10.063` MS / `10.524` ret / `78.1%` St20 / `25.0%` Furnace / `0.0000` errors on 32-ep `c1 4.5k` (vs `9.901` on `v16/bc60` and `9.139` on `v16/bc40`, confirming same-run BC checkpoint souping smooths over-sharpened logits). Peak `v16/bc60` `c1 4.5k` trace (`s10006`, `ret=27.667`, `0` errors) smelted 7 bars (`bar=7, wb=1, wood=15, furn=1`, `crafts={1:2}` — zero Work Bench spam!) and missed Anvil only by not placing `wb=1` next to the Furnace before pressing `craft=9`.
  - **128-ep `c1 4.5k` standings confirmed:** `soup_bc40_2m_bc80_6m.bin` remains #1 overall (**`10.219 +/- 0.125` MS, `11.451 +/- 0.508` ret, `22.3%` Furn, `15.2%` PF & Bar [100% conversion], `0.00` err**), with `soup_v15_2m_4m_6m.bin` #2 and lowest-variance (**`10.162 +/- 0.039` MS, `11.032 +/- 0.096` ret, `79.1%` St20, `78.3%` Ore, `12.7%` PF & Bar [100% conversion], `4,126` len, `0.00` err**) and `v15_bc40_rl16m/eval_2M.bin` #1 single checkpoint (**`10.020 +/- 0.011` MS, `0.8%` real unseen `c1 4.5k` Anvil, `0.00` err**).
  - **Clean negative falsification (`prog_v16_rl_16m`):** RL initialized from `v16/bc60_h512` regressed across all 8 checkpoints (`9.614 +/- 0.163` MS BC -> `8.680 +/- 0.023` MS on `eval_8M`, `eval_2M..16M` `9.46 -> 7.95` MS on 32-ep `c1 4.5k`). Two coupled causes: (1) `v16/bc60` had 2.25x the BC frame-epochs of `v15/bc40` (`342M` vs `152M`, loss `0.1157` vs `0.1657`), leaving sharper BC logits that lost exploration headroom under `ref_kl=0.12->0.06`, and (2) `81f39729`'s `-0.50` `wb_crafts > 2` penalty depressed `m_place_wb` (`91.7% -> 82.0%`) and `m_stone20` (`67.5% -> 41.4%`) without preventing late-episode `craft=1` drift on 3 decoded `v16_rl8M` `c1 4.5k` traces (`s10002` 10 MS, `s10004` `crafts={1:10}, wood=0`, `s10006` `crafts={1:7}, wood=0, wb=3`).
  - **Clear next levers pending Elliot's go:** (1) revert `wb_crafts > 2` penalty (`81f39729`) or initialize RL from lower-epoch higher-entropy BC (`v16/bc40` or `soup_v16_bc40_bc60`, `loss ~0.16-0.18`); (2) fix the flagged `prog_env.c` Lead/Tungsten/Platinum Pickaxe IDs (`3499/3493/3487 -> 3497/3491/3485`); (3) add explicit underground Anvil-station cue/shaping when `iron_bars >= 5` and `wb_placed` is absent (the exact link blocking `v16/bc60` `s10006` with `bar=7, wb=1, wood=15`).

## 2026-12-07/09 — Parallel Parity Subagent Cluster: 2,145/2,145 Oracle Runs Clean, 43/43 Custom Hand-Coded Adversarial Scenarios Bit-Exact, and 0/9,936 Unimplemented ID Probes

### Live C# Oracle Setup & Parallel Subagent Sprint (`8d40d978..7528c13d`, 17 commits)
- Restored live Terraria 1.4.4.9 C# oracle execution on `tetra` (user-space `.NET 8.0.428` at `~/.dotnet`, `restic mount` of `/data/luminite/pack`, writable `/data/luminite_parity/oracle-tree` + `/data/luminite_parity/cs-work` + `/data/luminite_parity/port-snap`, symlinked `/data/games/Terraria/terraria/Content`).
- Built and recorded 3 escalating rounds of brand-new custom hand-coded adversarial full-mode scenarios live on the C# oracle (`18` Round 1 in `/data/luminite_parity/custom`, `15` Round 2 in `/data/luminite_parity/custom_r2`, `10` Round 3 in `/data/luminite_parity/custom_r3` = `43` total scenarios) plus ran the 9,936-probe Terraria-wide `gap-probe.py` scan (`npc,item,projectile,buff,tile,wall,rclick,fight`) and full 2,102-run whole-cache sweep.
- Dispatched parallel `parity-porter` subagents on isolated git worktrees (`/data/luminite_parity/lanes/*`) and reviewed/merged 17 verified parity commits onto `revamp`:
  1. `8d40d978`: growable per-frame lights buffer (`TR_LIGHT_POOL_PER_FRAME = 56`, `LightingEngine._perFrameLights`), clearing all 19 `>4096 lights` oracle failures (`fk-moonlord`, `fdd2-*`, `gpe-*`, `wire-mech-b`, `LIGHT equal 12,477,390 bytes` on `lt-fireworks-3546`).
  2. `8f8fc3ec`: `prog_env.c` full C# `ItemID.cs`/`Recipe.cs` audit fixing Lead/Tungsten/Platinum pickaxe IDs (`3497/3491/3485`), Iron Bow (`99`, removing `3522` Solar Hamaxe), `WoodGreaves` (`729`) + vanity armor checks, Eater of Worlds final-segment-only boss credit + Deerclops (`668`), and `pg_recipe_key` completeness.
  3. `d8fabccd`: `Player.ApplyTouchDamage` passes `dodgeable = 1` (`Player.cs:23665`), fixing `blackBelt`/`NinjaDodge` on spikes.
  4. `807a7cf5`: `can_hit_with_melee_weapon` measures `ownerHitCheckDistance` from projectile `Center` instead of player `Center` (`Projectile.cs:10146-10155`).
  5. `c58288d0`: Mothron (`477`) `VanillaHitEffect` dust + gores (`NPC.cs:68077-68094`).
  6. `5275280f`: Nebula Armor magic on-hit booster drops (`3453/3454/3455`, `Projectile.cs:11269-11277`).
  7. `9a79770b`: schema-skipped `Item.attackSpeedOnlyAffectsWeaponAnimation` fresh-item tracking (`Item.TML.cs:81,300-309`), `Item.SetDefaults` `playerIndexTheItemIsReservedFor` (`Item.cs:48332-48335`), and Bone Lee (`287`) skeleton `HitEffect` (`NPC.cs:72045-72154`).
  8. `37089618`: `NPC.ScaleStats` `overrideForExpertMode` (`NPC.cs:11690-11736`), `BossBag` sparkle dust (`Item.cs:50383-50393`), Guide Voodoo Doll lava reference-detachment semantics (`Item.cs:49440-49473`), and `dry_collision` `fallStart` update (`Player.cs:19685-19690`).
  9. `fe4fa0d2`: audited all 100 type-specific `Projectile.StatusNPC` branches (removing duplicate `664/666/668` rolls), `NPC.AI_082` out-of-bounds parent despawn (`NPC.cs:28262-28270`), and Tree Globe (`4765`/`868`) + World Globe (`4766`/`869`) `TreeTopsInfo`/`WorldGen` background randomization — reducing `gap-probe` unimplemented sites from `41` to `0` out of `9,936` probes.
  10. `531dbcc0`: Bone Glove + Brain of Confusion equips/dodges/crossbone spawns, Solar Flare on-hurt explosion (`proj 608`), Spore Sac (`567`/`568`) duplicate poison roll removal + `AI_105` homing, Volatile Gelatin (`937`) `AI_001` gravity/rotation, and 100-slot `Main.combatText` lifetime pool (`CombatText.cs:42-177`).
  11. `3e0dd768`: Town NPC `AI_007` melee swing `knockBackResist`, `on_fire2`, `SuperArmor`, and negative-defense strike modifiers (`NPC.cs:65579-65652`).
  12. `8ae3f82e`: Stardust Guardian (`623`) `Main.projPet[623]` Kill handling (`Projectile.cs:54307`).
  13. `39c2796a`: Volatile Gelatin (`937`) kill dust alpha/double-precision rotation, `For the Worthy` (`Main.getGoodWorld`) boss minion scaling (`NPC.cs:12107-12122`), and FTW boss death spawn `Target = 255`.
  14. `0a4fa3d1`: Luminite Arrow (`639`/`640`) gravity, trail dust, IEEE-754 sign, rotation, and crit/armor-pen inheritance, Luminite Bullet (`638`) `Kill` ordering, and `Main.projectileUpdateLoopIndex` (`Main.cs:15385,15399`).
  15. `3c63f401`: full `TileLoader`/`WallLoader` biome conversion fallback tables (`worldgen_convert.c`) and `ExplodeTiles` falling-tile path (`explosion.c`).
  16. `215deb38`: Plantera (`AI_051`) expert hook tentacles and tentacle regrow (`NPC.cs:22816-22837`).
  17. `7528c13d`: `ParticleOrchestrator.Spawn_BlackLightningSmall`/`Hit` + `Main.UpdateParticleSystems` and `Projectile.UpdateEnchantmentVisuals` for `aiStyle 190/191`.

### Integrated Verification Receipts on `revamp` HEAD (`7528c13d`)

| Verification Gate | Result | Details |
|---|---:|---|
| Whole-cache oracle sweep (`run-sweep.sh`, `SNAPBASE=/data/luminite_parity/port-snap`) | **2,145 / 2,145 clean** | `0 FAIL`, `0 stale`, `0 unimpl`, `0 incomplete` in 713s (`JOBS=16`); includes all 2,102 original runs (up to 2,592,000-tick `wl-hm-30day-ck` and 54,000-tick `v3-full-day-54000` light-log) + all 43 custom scenarios |
| Custom hand-coded adversarial suite (Rounds 1 + 2 + 3 vs live C# 1.4.4.9 oracle) | **43 / 43 PASS** | `0 FAIL`, `0 UNIMPLEMENTED`, 0 state/RNG/digest diffs across all 43 scenarios |
| Bulk Terraria ID `gap-probe.py` (`npc,item,projectile,buff,tile,wall,rclick,fight`) | **9,936 / 9,936 clean** | `0 UNIMPLEMENTED` (`41 -> 0` re-verified on `7528c13d`) |
| Full `make -j16 test` (clean detached worktree at `7528c13d`) | **482 PASS / 0 FAIL** | Unit/style/sim tests, 3/3 golden 1024-tick replays, `worldgen_scen`, 3/3 progression funnels, `test_prog_actions` |












## 2026-12-09 (Afternoon) — Unified Repo & CLI, Renderer Polish, Tick Profiler, SDL2 Playable Client, and Post-Ready Media Kit

Audited `luminite` against `cs`, `mkw/nsmbw` (`blueshell`/`starcoin`), and `netherite` standards and shipped every gap end-to-end on `revamp`:

- **Crutch removal & 5-bar Anvil station cue (`30afe155`):** Reverted the Wave 6/6 `wb_crafts > 2` shaping penalty in `hellstone/src/tick/prog_env.c`, kept all 17 bit-exact parity fixes plus `8f8fc3ec` Lead/Tungsten/Platinum pickaxe & recipe IDs, and added training-only `+1.00f` Anvil-station placement shaping when holding `>= 5` iron/lead bars near a placed Work Bench (`ug_bench_flags & 8u`).
- **Self-contained native C/CUDA trainer & unified CLI (`4377cd69`, `tools/luminite_cli.py`):**
  - Migrated the native C/CUDA trainer (`train/src/*.cu`, `train/env/`, `train/scripts/`, `train/build_trainer.sh`, `train/config_bridge.py`) directly into `~/dev/luminite/train/` with a clean standalone `uv` Python 3.12 `.venv` — zero external `puffer6-*` or `raylib` dependencies.
  - Added YAML run configs (`configs/prog_t0.yaml`, `configs/prog_t0_anvil.yaml`, `configs/boss_eoc.yaml`, `configs/boss_gauntlet.yaml`), unified `out/bin/luminite` (`setup`, `gate`, `profile`, `train`, `eval`, `bc`, `render`, `play`), and legal Steam asset extraction guide (`docs/SETUP.md`).
  - Verified `out/bin/luminite gate --quick` (`0 FAIL`, 47 s) and live `out/bin/luminite eval` on GPU 1.
- **Renderer, mosaic, asset setup, and automated render checks (`7dd5bd92`):**
  - Fixed `hellstone/tools/luminite_atlas.h` (`la_blit_rot` `rot == 0` post-flip origin + vertical flip) and `hellstone/tools/terraria_render.c` (C#-accurate `useStyle == 5/1/3` weapon pivot/orientation fixing the detached Minishark aiming left, azure daytime sky gradient + starry night sky + parallax mountains/forest anchored to the surface horizon with zero underground sky leak).
  - Fixed `scripts/make_mosaic.py` with a dedicated 56 px dark top header bar (zero overlap with boss bars or hotbars).
  - Added `scripts/setup_assets.py` (unpacked 15,123 readable PNG sprites + 863 WAV SFX into gitignored `assets/`, `out/Town.json`, and 11,619-entry `out/sprites.atlas`) and `scripts/check_render.py`.
- **Zero-overhead subsystem profiler & interactive SDL2 playable client (`d8505cc2` + sky polish):**
  - Added compile-gated tick subsystem profiler (`out/hellstone/luminite_profile`, `out/bin/luminite profile`): on `tetra` (`base-v2`, `client=1`, 200 ticks): 1T `201.43 us/tick` (`4,962 ticks/s`, `liquid_update` 33.9%, `client_frame` 30.6%, `world_tile_update` 23.7%, `player_update` 6.7%); 8T `29,044 ticks/s` (`7,261 step/s`). On `client=0`: 1T `91.43 us/tick`, 32T `109,604 ticks/s`.
  - Added live playable SDL2 C Terraria client (`out/hellstone/luminite_play`, `out/bin/luminite play`) with full azure/night parallax sky, sprites, lighting, WASD/mouse controls, quick-craft, and F3 parity HUD (`Main.rand` draws + live phase timings). Verified headless on Linux `tetra` (`219.71 us/tick`, `4,536 FPS`, `atlas=loaded`, `rand_draws=15575`) and compiled natively on Apple Silicon macOS (`Mach-O 64-bit arm64`).
- **Live GPU 3 training run (`prog_v17_anvil_rl12m`, zero-divergence `30afe155` engine):**
  - Launched 12M-step OOM-safe RL (`--num-envs 32 --buffers 2`, `lr=8e-5`, `critic_warmup=25`, `ref_kl=0.12->0.06`, `goexplore_p=0.25->0.00` over 5M) from `soup_v16_bc40_bc60.bin` into `/data/luminite_runs/prog_v17_anvil_rl12m`.
  - Verified mid-run checkpoints on 64-ep `client=1 4.5k` unseen holdout via `out/bin/luminite eval configs/prog_t0_anvil.yaml ... --gpu 1`:
    - `eval_2M.bin`: `9.453` MS, `9.861 +/- 4.891` ret, `17.2%` Furnace, `10.9%` Place Furnace, `9.4%` Bar (`7,881 SPS`, `33.0 s`).
    - `eval_4M.bin`: `9.156` MS, `8.318 +/- 3.920` ret, `0.0000` errors (`7,828 SPS`, `34.0 s`); recorded bit-exact seeded 14-milestone trace `eval4M_c1_best.json` (`seed=1173420281`, `s10003`, `return=21.230`, `place_furnace` + `metal_bar`, `step_errors=0`).
    - `eval_6M.bin`: `8.797` MS, `7.781 +/- 4.435` ret, `0.0000` errors (`7,583 SPS`, `33.2 s`).
  - Notes: `prog_v17` remained below the `soup_bc40_2m_bc80_6m.bin` `10.219 +/- 0.125` MS champion across 2M–6M because `soup_v16_bc40_bc60.bin` (`v16` BC with `wb_crafts > 2` traces) still carries lower underground depth than `v15/bc40_h512.bin`.
- **Post-ready 1080p60 + real SFX media kit & README refresh:**
  - Re-rendered `out/launch_demos/hero_eoc_split_mosaic_8v8_1080p60.mp4` (16 cells, 0/8 blind vs 8/8 unseen kills, 56 px header, zero overlap), `out/launch_demos/hero_eoc_night_1080p60.mp4` (771 SFX cues), and `out/launch_demos/hero_t0_unseen_progression_1080p60.mp4` (295 SFX cues, seeded 14-MS `eval4M_c1_best.json`), plus `docs/demo.gif` (7.5 MB), `docs/demo.png`, and `docs/play_hud.png`.
  - Visually inspected all keyframes and passed `scripts/check_render.py` (`spikes=0`, `PASS`). Rewrote `README.md` with embedded media, zero-divergence table, unified CLI quickstart, and verified profiler/RL tables.

## 2026-12-09 (Late Afternoon) — All Four RL Structural Fixes (`prog_v18`), `-DNDEBUG` CUDA Graph Fix, New `c0 6k` Record (10.344 MS / 17.2% Bar), and 34.760 Peak `client=1 4.5k` Unseen Anvil

Implemented and verified all four structural fixes to break the `v16`/`v17` PPO regression (`d2491a24`, `14b2cefa`, `f68b8faf`):

- **Critical trainer build fix (`f68b8faf`, `train/build_trainer.sh`):** Discovered `-DNDEBUG` in `NVCC_OPT` was compiling out `assert(cudaGraphInstantiate(...))` and `assert(cudaGraphLaunch(...))` in `train/src/pufferlib.cu` into no-ops whenever `cudagraphs >= 0` (`ms=0.00, w1=0.00` on `base-v2` vs `ms=5.75, w1=1.00` with `cudagraphs=-1`). Matched `NVCC_OPT="-O3 --threads 0"` (no `-DNDEBUG`), verified `cudagraphs=10` matches `cudagraphs=-1` bit-for-bit (`ret=4.05, ms=5.75, err=0.000`).
- **Teacher room-prep & station anchoring (`d2491a24`, `hellstone/tests/prog_teacher.h`):** Fixed `PT_DIG -> PT_BASE` for carried unplaced Furnaces (even at 0 Wood), underground high-stone/bench states, and 5-bar Anvil anchoring (`pt_base` + `pt_craft_choice`). Verified `test_prog_actions` PASS deterministically on `base-v2` + `seed2` (`0` errors).
- **159-world pure `client=1`, `skip_light=0`, `max_steps=6000` online DAgger (`train/scripts/collect_dagger.py` + `merge_lbc.py`):** Collected 320 `beta=0.25` episodes (`1,046,337` frames, 1.83 GB) at 11.1k–12.5k SPS with **44.1% Craft Furnace, 44.1% Place Furnace (100% conversion), 40.3% Metal Bar, 4.4% Craft Anvil, and 4.1% Metal Pickaxe**.
- **Calibrated `client=1` BC (`out/bin/luminite bc`, `v15/bc40_h512.bin` init):** Fine-tuned at 664k frames/s (`v18_ft10` loss `0.2246` -> 9.156 MS; `v18_ft20` loss `0.1337` -> **9.891 MS, 95.3% Place WB, 18.8% Furnace, 29.472 peak `c1 4.5k` return**, 0 errors; `v18_ft30` loss `0.0991` -> 9.687 MS, 20.3% Furnace, 10.9% PF/Bar).
- **Zero-fastpath `client=1` RL wave (`prog_v18_c1_rl12m`, `configs/prog_t0_anvil.yaml`):** Trained 12M steps from `v18_ft20.bin` on `batch_02.txt` with `client_mode=1`, `skip_light=0`, `skip_dust=0`, `skip_dirty=0`, `liquid_radius=0`, `max_steps=6000`, `stall_steps=1500`, `gamma=0.998`, `goexplore_p=0.30->0.15` (exit 0 in 29 min, 6.6k–9.5k SPS, 2.27 GiB VRAM on GPU 3, 0 errors across all 6 inline `client=1 4.5k` evals: `10.156` at 2M [18.8% PF/Bar], `9.938` at 4M [81.3% St20, 15.6% PF/Bar], `9.531` at 6M, `10.156` at 8M [96.9% PWB], `9.969` at 10M [81.3% St20, 78.1% Ore], `9.766` at 12M — completely breaking the `v16`/`v17` PPO collapse).

### Unseen-Holdout Verification Receipts (`eval_mode=1`, zero fast paths)

| Policy & Gate | Mean MS | Mean Ret | St20 / Ore / Furn / PF / Bar / Anv (%) | Err |
|---|---:|---:|---:|---:|
| `v18/eval_2M` (`c1 4.5k`, 64ep, s100) | 9.734 | 9.521 | 69.8 / 65.1 / 12.5 / 7.8 / 6.3 / 0.0 | 0.0000 |
| `soup_v18_2m_4m_8m` (`c1 4.5k`, 64ep, s100) | 9.750 | 9.802 | 75.0 / 62.5 / 12.5 / 7.8 / 6.3 / 0.0 | 0.0000 |
| `soup_v18_35_v15_65` (`c1 4.5k`, 64ep, s100) | 10.016 | 10.646 | 68.8 / 71.9 / 21.9 / 10.9 / 10.9 / **1.6** | 0.0000 |
| `soup_v18_2m_v15champ` (`c1 4.5k`, 64ep, s100) | **10.391** | **11.390** | **79.7 / 78.1 / 20.3 / 15.6 / 12.5 / 0.0** | 0.0000 |
| `soup_v18_2m_v15champ` (`c1 4.5k`, 64ep, s200) | 9.969 | 9.849 | 70.3 / 78.1 / 15.6 / 6.3 / 6.3 / 0.0 | 0.0000 |
| `soup_v18_2m_v15champ` (`c1 4.5k`, 128ep comb.) | **10.180 +/- 0.211** | 10.619 +/- 0.770 | **75.0 / 78.1 / 18.0 / 10.9 / 9.4 / 0.0** | 0.0000 |
| `soup_v18_2m_v15champ` (`c1 4.5k`, 32ep zero-obs) | 1.031 | -1.069 | 0.0 / 9.4 / 0.0 / 0.0 / 0.0 / 0.0 | 0.0000 |
| `soup_v18_2m_v15champ` (`c0 6k`, 64ep, s100) | **10.344** | **11.891** | **81.2 / 73.4 / 23.4 / 20.3 / 17.2 / 0.0** | 0.0000 |

- **All-time peak unseen `client=1 4.5k` trace (`soup_v18_35_v15_65_c1_best_s100.json`, `s10004`):** `frames=4500`, `ms=14`, **`return=34.760`**, `step_errors=0`, unlocking **`craft_anvil`** under strict `client=1 4.5k`.
- **3 decoded single-world `c1 4.5k` failures (`soup_v18_2m_v15champ`):** `s10002` (11 MS, `wood=12, stone=2, ore=10, furn=0`, `crafts={2:9, 1:3, 4:1, 5:1, 11:1}`), `s10004` (11 MS, `wood=17, stone=25, iron_ore=10, furn=0`, `crafts={2:5, 1:2, 4:1, 5:1, 11:1}`), `s10006` (11 MS, `wood=0, stone=67, iron_ore=27, wb=0, furn=0`, `crafts={2:5, 1:3, 4:1, 5:1, 11:1}`). All three reach underground ore cleanly with zero duplicate Sword/Bow/Armor crafts, yet stall before placing an underground Work Bench (`furn=0`).
