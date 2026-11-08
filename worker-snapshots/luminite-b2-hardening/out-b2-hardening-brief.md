You work only in /home/infatoshi/dev/luminite-b2-hardening on Anvil.

Read AGENTS.md. Read all canonical checkpoint, capture, fixture matrix, barrier, and builder launch requirements in SPEC.md. Review the current B2 implementation in LuminiteCheckpointIO.cs, LuminiteWorldGenCheckpoint.cs, LuminiteWorldGenOracle.cs, and strip patch 0035.

This is a hardening task. The current pilot passes byte round trips at boundaries 0, 1, 2, 3, and 107 and suffix closure 0 to 1. Do not treat that as the full B2 gate.

Fix these known contract gaps:
- The checkpoint field set must come from a generated static pass read/write census plus reflection diffs. A hand-written MainKeepFields or broad skip policy is not sufficient.
- Every mutable field that a registered pass can read after a boundary must be included or rejected with one explicit, reviewed fail-closed reason.
- An unknown mutable field must stop capture. It must never become KindNull or disappear because its type or namespace is inconvenient.
- Skipped presentation, framework, tModLoader hook, and diagnostic fields need explicit evidence that no later vanilla worldgen pass reads them under the frozen dedicated-server identity.
- Freeze a deterministic schema artifact and schema hash that the native B3 reader can consume. Keep decompiled context and private schema artifacts under ignored cs/ or out/cs paths as required by AGENTS.md.
- Preserve explicit little-endian encoding. No raw CLR structs. Restore must not call SetDefaults, finalization, framing, settling, prefixes, or game repair work.
- Expand the harness so it can run byte round trip and fresh-process suffix closure for any of all 108 boundaries. Add a bounded smoke command and a full command. Both must fail closed and emit first-field or tile evidence.

Use the nine category maps under /home/infatoshi/dev/luminite/out/cs/grok-worldgen-categories/20260826 as mapping input. Inspect the real oracle source. Do not rely on category prose as proof.

Acceptance:
- Release build has zero errors.
- Registry identity and pass order remain frozen.
- Generated schema is deterministic in two fresh processes.
- Byte round trip passes for all 108 boundaries on the standard small seed 12345 fixture.
- Fresh-process suffix closure passes for the bounded smoke set 0, 1, 2, 3, 50, 79, 98, 106. If the full all-boundary run fits the task, run it. Otherwise provide the exact full command and report it as an open gate.
- Add negative tests that prove an unknown mutable field, unsupported read field, unknown tag, and malformed section fail.
- make -C hellstone test and make -C verify test pass.

Keep scope inside the oracle checkpoint harness and its tests or generated private artifacts. Do not implement native C. Do not commit. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md.

At the end, write /home/infatoshi/dev/luminite-b2-hardening/out/cs/b2-hardening/result.json. Include schema_version, milestone, verdict, changed_files, commands, gate_results, hashes, blockers, and notes. PASS requires every acceptance item, including the full 108 byte round trip and smoke suffix set. Then print a short final summary.
