# DEVLOG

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
  0 stale, 0 unimplemented, 1,246 s (old DEVLOG 2026-10-12). A full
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
`~/cold/luminite/lists/` on the 4-GPU box, with `SHA256SUMS` and
`IN_PLACE.txt`), since hashing the
contents of a 2 TB fixture tree is a job for the cold-storage copy itself;
record the archive's own sha256 when it is written. Restore paths are
relative to a checkout.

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
or in the archive tags. The tick bind mount stays at
`~/dev/luminite/out/cs/tick` (fstab), and `~/luminite-steam` (the game
install), `~/luminite-scratch` and `~/luminite-tick-copy` (cutover logs)
were left on the 4-GPU box.
