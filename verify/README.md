# verify/

Cross-stack verification harness. Not a game component.

- `parity/` - C# oracle vs hellstone C port, driven from shared fixtures
  (leftover Python during migration, UV only: `cd parity && uv run pytest -q`).
  Skips with reason (BLOCKED) while the oracle is unbootstrapped; a skip is
  not a pass.
- Tapes and replay land here when hellstone has a tick loop
  (`verify/tapes/`, `verify/fixtures/` per the root storage rules).

Tri-state gate convention: rc=0 pass, rc=1 fail, rc=3 BLOCKED on a missing
prerequisite. A test with no evidence is an infrastructure failure.

```bash
make -C verify test   # parity suite
```
