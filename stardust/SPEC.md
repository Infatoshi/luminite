# stardust (SPEC)

Batched simulation and RL trainer tier. Parallels netherite/blaze. Empty
until hellstone covers a tick slice worth batching; this file is the design
contract so early hellstone decisions do not paint it into a corner.

## Contract

- One shared `__host__ __device__` C core (`core/`) is the whole sim. CPU is
  the readable reference; CUDA runs the batched tick. CPU==CUDA bitwise
  equality is the gate for every ported system.
- Owns batched world state, tick, observation, reward, policy, and the
  training loop. Policy behind one C ABI (create/forward/sample/update/
  load/save/destroy); checkpoint format versioned with a model hash.
- Runtime random values use a counter-based or hash-based protocol. Results
  do not depend on thread order or backend scheduling.
- Float discipline: `--fmad=false` on CUDA, `-ffp-contract=off` on CPU.
- Config: flat `key = value` with `--conf/--set/--dump-config`. Never env
  vars.
- No PyTorch/LibTorch/ATen anywhere in the trainer path.

## Sequencing

1. Wait for hellstone: worldgen parity green through full world creation,
   plus one tickable slice (player physics + one enemy AI is the candidate,
   mirroring terra-rl's slime cohort).
2. Lift the slice into `core/` as shared host/device code; CPU bitwise gate
   vs hellstone first.
3. CUDA batched tick on anvil (sm_120), bitwise gate vs CPU.
4. Native PPO. Archive baseline to beat: terra-rl M3, 3.0 kills/episode on
   the 4-slime cohort, but in the native sim at netherite-class throughput.

## Interim prototype (2026-10-01)

Before the shared core exists, `hellstone/tests/tick_env.c` (make
`tick-env`) runs the verified CPU tick as a batched environment: one load,
one forked process per env, a fork per episode reset, shared memory plus
FIFOs to the trainer. `stardust/train/` is a PyTorch PPO prototype that
drives it with the policy on the GPU. Both deviate from the contract above
on purpose and are not its implementation: the trainer uses PyTorch, the
env runs one CPU process per world, and its RL-mode options are outside
the verified tick (player locomotion, which the headless oracle never
runs; Journey tile-update rate 0; an arena with cuttable plants cleared
and critters despawned). The native PPO in steps 2 to 4 stays the target;
the prototype's numbers are the baseline it has to beat.

<!-- ai: Claude -->
## Full-game GPU plan (owner decision 2026-10-12)

Goal: agents that solve the whole game. Training is curriculum style: an
episode starts from a checkpoint placed at some point of the game (the
2,042 scenario checkpoints under out/cs/statelog-dev/scen are the first
set: bosses, hardmode, events, mounts, invasions). Scope changes from "all
of Terraria exact" to "exact where agents go, fail closed everywhere else";
a deferred system is ported when a policy reaches it. The CUDA env is now
the priority; the C port (hellstone) is the reference it is checked
against.

Design:

1. One GPU thread per world. Inside one world the tick is sequential:
   NPCs, projectiles and random tile updates all draw from the one
   Main.rand stream in slot order, and a slot sees the slots before it
   already updated. Parallelism is across worlds; observation and policy
   kernels are the only per-world parallel work.
2. The device state is the CPU state. The env keeps the typed
   tr_tick_sim_t of one player (measured 2026-10-12 at full slot caps:
   world 1.33 MB, NPCs 201 x 3.5 KB, projectiles 1,001 x 2.3 KB, items
   401 x 520 B, one player 70 KB; about 4.5 MB without tiles), not a hand
   picked slim list. A scenario bucket may lower slot caps; overflow
   migrates (item 4). Prerequisite: tick-path state that still lives in
   the checkpoint tree (4,087 references in 307 files of hellstone/src on
   2026-10-12: dust, chests, tile objects, mounts, buffs and more) moves to
   typed fields, which also removes the name lookups from the CPU tick.
3. Tiles are paged copy on write. Each checkpoint's world is uploaded once
   as read-only pages; an env holds a page table and copies a page into a
   shared pool on its first write. Reset points the table back at the base
   and frees the pages, so it costs nothing per tile. This replaces the
   arena's capped per-tile overlay and lets liquid run on the GPU.
4. Hot code on the GPU, cold code on the CPU. gen_device.py lifts only the
   roots that rollouts reach (per-site coverage counters decide). A cold
   site stops the env and hands it to a CPU worker, which rebuilds the
   state by replaying the episode from its checkpoint with the logged
   actions (the tick is deterministic) and runs that env on the CPU to the
   end of its episode. An unported site becomes a slow env, not a lost
   episode.
5. Envs are grouped by scenario bucket (one kernel launch per bucket, so a
   warp runs similar code) and slots are refilled as episodes end, with the
   reset on the device (continuous batching).
6. World generation stays on the CPU and runs once per world.
7. Gates: GPU state equals CPU state byte for byte, from scenario
   checkpoints with logged actions. The CPU port keeps its 2,102-run sweep.
8. Flywheel: every step of the edit loop takes seconds. The GPU build is
   split per lifted file (-rdc, ccache), so a one-file change rebuilds
   only that unit.

Training may use RL-mode options outside exact parity (for example the
Journey tile-update rate 0, which skips most of the idle tick); evaluation
and transfer to the real client run exact.
<!-- /ai -->

<!-- ai: Claude -->
Status 2026-10-12 (stardust/world): the whole tick already runs on the GPU
from hellstone's own source, byte-identical to the CPU, with the checkpoint
tree relocated per env as a scaffold instead of typed (item 2). The scaffold
costs about 620 MB per env (tree arena 486 MB, tiles 75 MB, sim 26 MB), so
it reaches 24 envs on a 3090. The tick touches about 10 MB of the arena, so
the order of work is: typed state for the touched tree state (each subsystem
gated by the CPU sweep and full_cpu cmp), paged tiles (item 3), then the
sim's player slots (255 of 256 are empty in single player).
<!-- /ai -->

<!-- ai: Claude -->
Status 2026-10-13: per-world memory is down from about 620 MB to about
18 MB, and the 3090 runs 1,024 worlds at 8,775 world-ticks/s, all
byte-identical to the CPU. Each piece is shared once per GPU and checked:
tiles are one base world plus a table of each world's changed tiles
(tg_tiles.h, item 3 by tile instead of by page); the tree is one relocated
copy plus each world's own copy of the 71 to 75 blocks the tick changes;
the sim's 2 MB granules whose bytes never change (the empty player slots)
map one physical copy. A run fails closed if a shared copy changes.
Throughput grows linearly with worlds (110 ms per world-tick on one
thread), so the next levers are fewer bytes per world and a faster tick.
<!-- /ai -->

<!-- ai: Claude -->
Status 2026-10-13, later: 1,920 worlds fit on the 3090 at about 10.3 MB
each (sim 8 MB, tile table 1.3 MB, scratch 0.9 MB, heap 126 KB) and run at
23,431 world-ticks/s, byte-identical to the CPU. Shared sim pieces are now
only those a policy cannot write (empty player slots, draw logs). The
tick's cost is half world-wide liquid; the next levers are the cold
s_ammo_prop_fresh site (half the scripted worlds reach it within 2,000
ticks) and fewer instructions per liquid entry.
<!-- /ai -->

<!-- ai: Claude -->
Status 2026-10-13, evening: scripted worlds now run 2,000 ticks on the GPU
byte-identical to the CPU (512 worlds); the local player's tree object is
per world, so a policy's deaths and item moves cannot void a batch. 1,600
worlds on the 3090 at 22,521 world-ticks/s.
<!-- /ai -->

<!-- ai: Claude -->
Status 2026-10-13, night (owner decision): the GPU training env runs
headless, server-style (dedServ, netMode 0, no client frame: no light,
dust or draw-time cosmetics), byte-exact against the C port in the same
mode. This replaces "evaluation runs exact" above for the client capture:
the client-mode tick stays the reference for the oracle gates. Shared
liquid (stardust/world/fp_liq.h): worlds forked from one save apply an
idle reference world's liquid steps until a world changes a tile or draws
genRand itself. 2,560 worlds on the 3090 at 77,003 world-ticks/s (32,147
in client mode the same morning).
<!-- /ai -->
