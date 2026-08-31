# parity/

Cross-language validation harness. Drives the C# oracle surfaces (`cs/runner/`,
`cs/src.raw/` headless) and the hellstone C port (`out/hellstone/`) from the
same fixtures and diffs their outputs.

Layout:
- fixtures/   seeds, world configs, named scenarios
- tapes/      per-tick input tapes (player input, RNG advances); empty until the tick loop exists
- compare/    per-subsystem diff scripts and tolerance tables
- tests/      pytest entry points; skip (BLOCKED) while cs/ is unbootstrapped

Run: `uv run pytest -q` from this directory (UV only, no pip).
