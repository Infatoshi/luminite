You work only in /home/infatoshi/dev/luminite-b0-matrix on Anvil.

Read AGENTS.md. Read the worldgen identity, registry, fixture matrix, B0 barrier, and builder launch requirements in SPEC.md. Inspect the current oracle config parser and registry command. Do not change oracle or native source unless a small durable test harness is strictly required.

Complete the remaining B0 Anvil bootstrap identity matrix.

Required matrix:
- At least 12 fixed configurations.
- Cover small, medium, and large worlds.
- Cover both forced evil choices and automatic evil choice.
- Cover positive numeric seed, negative numeric seed, zero, signed integer edge seeds, a normal text seed, and one supported secret-seed mode.
- Keep game mode, locale, calendar date, content path, mod set, dedicated-server mode, and all other identity inputs explicit.
- Use the exact config syntax accepted by the current oracle. Do not assume a seed or evil spelling without checking the parser.

For each configuration, run `--luminite-worldgen registry` in two fresh processes from the Release binary directory. Use the same config bytes for the pair and two different output paths. Require byte-identical JSON. Require pass_apply_count 0, 107 passes in exact order, and frozen registry SHA-256 2a706948ba7b263939dd4aa712d2e1e5a12092affc09b3307411def282b91bf1. Record requested, world-file, current, and effective seeds plus all secret flags.

Fail closed on one mismatch or unsupported matrix row. Keep generated configs and small JSON evidence under out/cs/b0-matrix. Do not create or copy world checkpoints. Do not commit. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md.

At the end, write /home/infatoshi/dev/luminite-b0-matrix/out/cs/b0-matrix/result.json. Include schema_version, milestone, verdict, matrix rows, commands, gate_results, hashes, blockers, and notes. PASS requires every row and both processes. Then print a short final summary.
