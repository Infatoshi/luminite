# stardust (SPEC)

Batched simulation and RL trainer tier. Parallels netherite/blaze. Empty
until hellstone covers a tick slice worth batching; this file is the design
contract so early hellstone decisions do not paint it into a corner.

## Contract

<!-- ai: Claude -->
- The worlds run on CPU threads from hellstone's own tick source; every
  world must match hellstone run alone, byte for byte. The GPU runs only
  the policy (inference and PPO).
<!-- /ai -->
- Owns batched world state, tick, observation, reward, policy, and the
  training loop. Policy behind one C ABI (create/forward/sample/update/
  load/save/destroy); checkpoint format versioned with a model hash.
- Runtime random values use a counter-based or hash-based protocol. Results
  do not depend on thread order or backend scheduling.
- Float discipline: <!-- ai: Claude -->`-ffp-contract=off`<!-- /ai -->.
- Config: flat `key = value` with `--conf/--set/--dump-config`. Never env
  vars.
- No PyTorch/LibTorch/ATen anywhere in the trainer path.

## Sequencing

1. Wait for hellstone: worldgen parity green through full world creation,
   plus one tickable slice (player physics + one enemy AI is the candidate,
   mirroring terra-rl's slime cohort).
<!-- ai: Claude -->
2. Run the slice as batched CPU worlds, with a bitwise gate against
   hellstone.
3. (Retired 2026-10-15: a CUDA batched tick. It was built and matched the
   CPU byte for byte, and it lives on branch `gpu`.)
<!-- /ai -->
4. Native PPO. Archive baseline to beat: terra-rl M3, 3.0 kills/episode on
   the 4-slime cohort, but in the native sim at netherite-class throughput.

## Interim prototype (2026-10-01)

Before the shared core exists, `hellstone/tests/tick_env.c` (make
`tick-env`) runs the verified CPU tick as a batched environment: one load,
one forked process per env, a fork per episode reset, shared memory to
the trainer, with envs stepped in groups (one futex wake and one wait per
group step). `stardust/train/` is a PyTorch PPO prototype that
drives it with the policy on the GPU. Both deviate from the contract above
on purpose and are not its implementation: the trainer uses PyTorch, the
env runs one CPU process per world, and its RL-mode options are outside
the verified tick (player locomotion, which the headless oracle never
runs; Journey tile-update rate 0; an arena with cuttable plants cleared
and critters despawned). The native PPO in steps 2 to 4 stays the target;
the prototype's numbers are the baseline it has to beat.

<!-- ai: Claude -->
## Full-game plan (owner decisions 2026-10-12 and 2026-10-15)

The goal is agents that solve the whole game, trained curriculum style. An
episode starts from a checkpoint placed somewhere in the game; the 2,042
scenario checkpoints under out/cs/statelog-dev/scen are the first set. The
scope is "exact where agents go, fail closed everywhere else": a deferred
system gets ported when a policy reaches it. The C port (hellstone) is the
tick, and no separate slim copy of it is kept.

Training uses a CPU env:

1. Each world is a process forked from one loaded save (tick_env). Threads
   in one process would need the tick's 591 writable globals made
   thread-local and a pointer-safe copy of the loaded tree; fork gives
   both, and a reset is a copy-on-write fork, handed over from a child
   forked ahead of time. Starts (other saves, such as a boss arena or
   night) are holders forked from that start's load; a state archive (any
   world saved and restored into any slot) is still to be designed.
2. Observation, action and reward follow the GPU env's ABI on branch
   `gpu` (379 observation floats, actions {3,2,2,9}), so its trained
   policies and evaluation numbers carry over.
3. Training may use RL-mode options outside exact parity: Journey
   tile-update rate 0, frozen liquid (`arena_liquid_off`, the oracle's
   arena.liquid = 0), the arena with critters despawned. Evaluation and
   transfer to the real client run exact.
4. Gate: a world stepped by the env equals the same world stepped by
   hellstone alone, from scenario checkpoints with logged actions.

Why the CPU: on 2026-10-15, 16 Anvil cores ran 584K to 786K world-ticks/s,
against 173K to 238K on the RTX 3090 for the whole-tick GPU env. The tick
is branchy, sequential code over about 1 MB of one world's own data. On the
GPU it ran about 4 worlds per warp, used 8% of issue slots and spent 72% of
stalls on L1 loads. Branch `gpu` keeps that work frozen: the CUDA build of
the whole tick (stardust/world, byte-identical to the CPU from 2026-10-12),
the GPU env with starts, the archive and the shared liquid reference, its
PufferLib trainer (stardust/puffer), and the earlier slim CUDA arena
(stardust/arena, stardust/client). DEVLOG has every measurement.
<!-- /ai -->
