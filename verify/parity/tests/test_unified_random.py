from pathlib import Path
import pytest
from compare.unified_random_parity import diff_one, ORACLE, PORT

SEEDS = [int(s) for s in (Path(__file__).resolve().parents[1] / "fixtures" / "unified_random_seeds.txt").read_text().split() if s.strip()]


@pytest.fixture(scope="session", autouse=True)
def _check_binaries():
    missing = [p for p in (ORACLE, PORT) if not p.exists()]
    if missing:
        pytest.skip(f"missing binaries: {missing}. Bootstrap cs/ (docs/BOOTSTRAP.md) and run `make -C hellstone` first.")


@pytest.mark.parametrize("seed", SEEDS)
def test_seed_parity(seed: int) -> None:
    matched, mismatch = diff_one(seed, 200)
    assert mismatch is None, f"diverged after {matched} lines: {mismatch}"
