You work only in /home/infatoshi/dev/luminite-b4-terrain on Anvil.

Read AGENTS.md. Read the registered pass, RNG, B3, B4, fixture matrix, shared ownership, and acceptance sections in SPEC.md. Inspect the real oracle Terrain and Dunes pass bodies and their transitive helpers. The oracle is read-only.

Implement the native Terrain and Dunes pilot passes. This lane owns pass 1 Terrain and pass 2 Dunes only. It does not own the checkpoint loader, pass driver, RNG core, or Reset.

Required behavior:
- Port the actual registered Terrain and Dunes passes. Preserve call order, branch order, C# casts, float behavior, tile mutation order, collection order, and random draw order.
- Reuse proven legacy math or mutation code only after direct comparison with the current oracle. The old combined pass indices and hashes are not parity evidence.
- Keep shared calls behind explicit interfaces. Do not duplicate the B3 loader or B4 driver. Do not change the oracle.
- Put pass code and pass-specific helpers in new owned files where practical. Avoid changes to shared headers until needed for a small interface.
- Add focused unit fixtures for deterministic helper behavior while the B3 loader and driver run in other lanes.

Acceptance before a PASS verdict:
- With B3 and the driver integrated, load oracle boundary 1, run native Terrain, and exactly match boundary 2 across the bootstrap matrix.
- Load boundary 2, run native Dunes, and exactly match boundary 3 across the bootstrap matrix.
- Match both RNG transcripts and all checkpoint sections. Report the first field or tile mismatch on failure.
- Warning-clean native build, make -C hellstone test, ASan, and UBSan pass.
- Missing loader, driver, or matrix evidence means BLOCKED, not PASS. Still finish all independent mapping, code, and tests.

Do not commit. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md.

At the end, write /home/infatoshi/dev/luminite-b4-terrain/out/hellstone/b4-terrain/result.json. Include schema_version, milestone, verdict, changed_files, commands, gate_results, hashes, blockers, and notes. Then print a short final summary.
