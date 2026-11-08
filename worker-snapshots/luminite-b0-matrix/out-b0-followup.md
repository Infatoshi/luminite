Continue the B0 task in the same tree. The first run correctly proved 12 standard rows and found the secret-seed blocker.

Now implement the smallest deterministic secret fixture contract and close B0.

Add an explicit config key named `world.effective_seed`.
- Require it for every secret seed text or numeric secret seed accepted by the oracle.
- Reject it for a normal seed.
- Parse it as a signed 32-bit integer.
- Keep `world.seed` as the requested seed and preserve all secret flags.
- In the oracle prepare path, preserve the vanilla secret-mode flag and side-effect setup, but replace every unseeded secret reroll with the pinned effective seed for this oracle operation.
- Do not change normal world generation behavior.
- The identity must still record requested_seed, worldfile_seed, current_world_seed, and the actual pinned effective_seed.
- Update the persistent strip patch series so a clean oracle rebuild reproduces the change. Add a new patch after 0035 instead of rewriting unrelated history.

Use `celebrationmk10` for the B0 secret row with one fixed effective seed. Run it in two fresh processes and require byte-identical registry JSON. Then rerun all 13 rows. All prior B0 checks must remain green.

Run the Release build with zero errors. Run make -C hellstone test and make -C verify test. Add negative checks for a secret seed without world.effective_seed and a normal seed with world.effective_seed. Both must fail closed with clear errors.

Update /home/infatoshi/dev/luminite-b0-matrix/out/cs/b0-matrix/result.json. PASS requires all 13 row pairs and both negative checks. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md. Do not commit.
