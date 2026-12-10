from pathlib import Path
import pytest
from compare.world_empty_parity import diff_one, HEADLESS_ORACLE, ORACLE, PORT

DIMS = [tuple(int(x) for x in line.split())
        for line in (Path(__file__).resolve().parents[1] / "fixtures" / "world_empty_dims.txt").read_text().splitlines()
        if line.strip()]


@pytest.fixture(scope="session", autouse=True)
def _check_binaries():
    missing = [p for p in (ORACLE, PORT, HEADLESS_ORACLE) if not p.exists()]
    if missing:
        pytest.skip(f"missing binaries: {missing}")


@pytest.mark.parametrize("width,height", DIMS)
def test_empty_world_hash(width: int, height: int) -> None:
    ok, msg = diff_one(width, height)
    assert ok, f"width={width} height={height}: {msg}"
