# GOAL

Train agents that solve Terraria, on a native simulation that is exactly
the game.

1. **Exact port (hellstone).** A native C runtime of single-player Terraria
   1.4.4.9 that matches the decompiled C# game (the oracle) bit for bit:
   world generation, the tick, RNG draws, and every committed state field.
   Parity is proven by oracle evidence (checkpoint digests, per-tick RNG
   records, state logs), never by unit tests or visual similarity. Systems
   the agents cannot reach yet fail closed instead of guessing.
2. **Batched environment (stardust).** Many independent worlds of that same
   tick, stepped on CPU cores, with an observation, action and reward ABI,
   resets from scenario checkpoints, and options for training speed
   (headless frame, frozen tile updates) that never touch the evaluation
   path.
3. **Agents.** Policies trained with PPO (policy on the GPU), curriculum
   style from checkpoints placed through the game, until an agent can play
   the whole game. A policy trained on the port must behave the same in the
   real game client.

Out of scope: multiplayer, mods, menus, save-file compatibility, and
redistributing game source or assets. The full contract is SPEC.md; the
state at the final checkpoint is DEVLOG.md.
