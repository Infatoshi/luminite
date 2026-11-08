You work only in /home/infatoshi/dev/luminite-b4-driver on Anvil.

Read AGENTS.md. Read the registered pass, RNG, B3, B4, fixture matrix, and acceptance sections in SPEC.md. Inspect the real oracle WorldGenerator pass loop, Reset pass, UnifiedRandom, and Main.rand code. The oracle is read-only.

Implement the native registered-pass driver, Reset pass, and two named per-pass RNG streams. This lane owns the driver and RNG integration only. It does not own the checkpoint loader, Terrain, or Dunes.

Required behavior:
- Use canonical pass IDs: Reset 0, Terrain 1, Dunes 2.
- Before every pass, construct fresh WorldGen._genRand and Main.rand equivalents from the effective seed in the same order as the C# WorldGenerator loop.
- Keep the streams separate. Record draw counts and deterministic call transcripts in verification mode.
- Port the exact Reset pass and all of its owned state changes. Preserve C# casts, integer overflow, and branch order.
- Add a registered pass table and a command or test interface that can run [start,end) from a loaded boundary.
- Put code in new driver/RNG-owned files where practical. Do not edit the oracle. Do not implement Terrain or Dunes. Do not duplicate a checkpoint parser.
- The existing worldgen.c is a legacy prototype with a continuous RNG stream. Its hashes are not parity evidence. Keep legacy tests working, but do not use them as this gate.

The B3 loader runs in another isolated lane. Work now on the exact oracle mapping, implementation, and focused tests. Keep the loader boundary behind a small explicit interface so the integrator can add B3 later.

Acceptance before a PASS verdict:
- With the B3 loader integrated, load oracle boundary 0, run native Reset through the registered driver, and exactly match oracle boundary 1 for the full bootstrap matrix.
- Match both RNG stream states, draw counts, and transcripts.
- Warning-clean native build, make -C hellstone test, ASan, and UBSan pass.
- Missing loader or missing matrix evidence means BLOCKED, not PASS. Still finish all independent implementation and tests.

Do not commit. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md.

At the end, write /home/infatoshi/dev/luminite-b4-driver/out/hellstone/b4-driver/result.json. Include schema_version, milestone, verdict, changed_files, commands, gate_results, hashes, blockers, and notes. Then print a short final summary.
