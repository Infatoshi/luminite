from pathlib import Path
import pytest
from compare.worldgen_pass_parity import diff_one, HEADLESS_ORACLE, ORACLE, PORT

CASES = [tuple(int(x) for x in line.split())
         for line in (Path(__file__).resolve().parents[1] / "fixtures" / "worldgen_pass_cases.txt").read_text().splitlines()
         if line.strip()]


@pytest.fixture(scope="session", autouse=True)
def _check_binaries():
    missing = [p for p in (ORACLE, PORT, HEADLESS_ORACLE) if not p.exists()]
    if missing:
        pytest.skip(f"missing binaries: {missing}")


@pytest.mark.parametrize("seed,last_pass_index,width,height", CASES)
def test_worldgen_pass_hash(seed: int, last_pass_index: int, width: int, height: int) -> None:
    ok, msg = diff_one(seed, last_pass_index, width, height)
    assert ok, f"seed={seed} pass={last_pass_index} width={width} height={height}: {msg}"
