You work only in /home/infatoshi/dev/luminite-b3 on Anvil.

Read AGENTS.md. Read the B3, checkpoint, tile digest, and acceptance sections in SPEC.md. Read the B2 oracle codec in cs/tModLoader/src/tModLoader/Terraria/LuminiteCheckpointIO.cs and LuminiteWorldGenCheckpoint.cs. Treat that code as the format authority.

Implement the native C checkpoint loader and digest gate. This is B3 checkpoint scope only.

Required behavior:
- Read the B2 manifest and content-addressed chunk store.
- Parse every explicit little-endian section without raw C struct IO.
- Validate schema, dimensions, section names and order, lengths, chunk coordinates, chunk sizes, every SHA-256, and the semantic root. Fail closed on unknown or malformed data.
- Reconstruct the five tile arrays with tile ID y + x * height and exact 15-byte tile encoding.
- Represent all decoded non-tile state needed by the current B2 format. Do not silently discard a section or field.
- Use caller-owned load memory or an explicit load arena. Do not allocate in a pass or tick. Do not add a Python product runtime.
- Keep the format API in new checkpoint-owned C and header files. Do not edit the oracle. Do not rewrite the legacy worldgen implementation.
- Add a native command and focused tests. Update hellstone/Makefile only as needed.

Acceptance:
- Load B2 boundaries 0, 1, 2, 3, and 107 from /home/infatoshi/dev/luminite-b2/out/cs/b2 and reproduce each manifest root plus every section and tile-chunk digest.
- Add negative tests for truncation, a bad hash, bad section order or name, a bad chunk extent, and an unknown field or tag.
- make -C hellstone test passes.
- ASan and UBSan runs pass for the new loader tests.
- Run the exact loader command for all five boundaries and save small logs under out/hellstone/b3. Do not copy the shared chunk store.

Do not claim B3 complete if any B2 section is not decoded or validated. Do not commit. Do not edit SPEC.md, DEVLOG.md, or AGENTS.md.

At the end, write /home/infatoshi/dev/luminite-b3/out/hellstone/b3/result.json. Include schema_version, milestone, verdict, changed_files, commands, gate_results, hashes, blockers, and notes. Use PASS only if every gate above passes. Then print a short final summary.
