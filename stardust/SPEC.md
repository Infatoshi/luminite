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
