You work only in /home/infatoshi/dev/luminite-b4-integration on Anvil.

Read AGENTS.md and the B3/B4 checkpoint, RNG, pilot, fixture, and acceptance sections in SPEC.md. This is the integration owner lane. Do not edit the C# oracle, SPEC.md, DEVLOG.md, or AGENTS.md. Do not commit.

Use these completed isolated lanes as source input:
- B3 loader: /home/infatoshi/dev/luminite-b3
- B4 driver and Reset: /home/infatoshi/dev/luminite-b4-driver
- B4 Terrain and Dunes: /home/infatoshi/dev/luminite-b4-terrain

Review and copy only their declared changed C/header/test/Makefile files. Merge Makefile changes carefully. Keep the legacy worldgen path and hashes working.

Then implement the missing integration:
- Attach the B3 checkpoint loader to `tr_worldgen_register_loader` with no second parser.
- Load checkpoint identity, five tile arrays, named world globals, generation globals, collections, work state, structures, and random state into the registered worldgen simulation state.
- Preserve the loaded checkpoint as the baseline for fields that a pilot pass does not change.
- Implement a fail-closed boundary matcher. It must compare every state field the pilot pass can change, every tile bit, collection and structure order, both RNG streams, and report the first named field or tile mismatch.
- Register Reset as pass 0, Terrain as pass 1, and Dunes as pass 2.
- Adapt Terrain and Dunes to the driver state. Do not create another state owner.
- Route every Terrain and Dunes random call through the named RNG wrapper with stable call-site IDs. Direct calls to the raw UnifiedRandom object are not valid transcript evidence.
- Reseed both pass streams from the effective seed before each pass in the exact WorldGenerator order.
- Keep all allocation at load or sim initialization. No pass-time malloc, calloc, realloc, or free.

The current B3 field table matches the B2 pilot schema. B2 hardening runs in another lane and may add fields. Keep schema binding generated or isolated so it can be refreshed without rewriting the loader or passes.

Acceptance in this lane:
- Normal, warning-as-error, ASan, and UBSan builds pass.
- `make -C hellstone test` passes.
- Load the current oracle boundary 0, run native Reset, and exactly match oracle boundary 1.
- Load boundary 1, run native Terrain, and exactly match boundary 2.
- Load boundary 2, run native Dunes, and exactly match boundary 3.
- Match both stream draw counts, final states, and transcripts when oracle transcript evidence exists. If the oracle lacks transcript evidence, mark only that sub-gate BLOCKED. Do not invent a match.
- Use the current boundary paths recorded in /home/infatoshi/dev/luminite-b3/out/hellstone/b3/result.json.
- Missing final hardened schema or bootstrap-matrix boundary fixtures means BLOCKED, not PASS. Still close the seed-12345 boundary 0 to 3 chain if possible.

At the end, write /home/infatoshi/dev/luminite-b4-integration/out/hellstone/b4-integration/result.json. Include schema_version, milestone, verdict, changed_files, commands, gate_results, hashes, first mismatches, blockers, and notes. Print a short final summary.
