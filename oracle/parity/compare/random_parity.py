"""Per-seed parity diff between the C# oracle and the C port for System.Random.

Both binaries take "<seed> <count>" and emit one int32 per line. We diff the
two streams. First mismatch wins.
"""
from __future__ import annotations
import subprocess
from pathlib import Path

REPO   = Path(__file__).resolve().parents[3]  # luminite root (verify/parity/compare/ up 3)
ORACLE = REPO / "cs" / "runner" / "bin" / "Release" / "net8.0" / "tr_oracle"
PORT   = REPO / "out" / "hellstone" / "random_dump"


def _run(cmd: list[str]) -> list[str]:
    out = subprocess.run(cmd, check=True, capture_output=True, text=True)
    return out.stdout.splitlines()


def diff_one(seed: int, count: int) -> tuple[int, str | None]:
    """Return (matched_count, first_mismatch_msg or None)."""
    a = _run([str(ORACLE), "random", str(seed), str(count)])
    b = _run([str(PORT),   str(seed), str(count)])
    if len(a) != len(b):
        return 0, f"line count differs: oracle={len(a)} port={len(b)}"
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return i, f"seed={seed} idx={i} oracle={x} port={y}"
    return len(a), None
