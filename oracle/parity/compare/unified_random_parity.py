"""Per-seed parity diff between the C# oracle and the C port for UnifiedRandom.

Both binaries emit a 6-line tick: next, next_max, next_range, next_double, peek,
next_bytes. We diff line-by-line; first mismatch wins.
"""
from __future__ import annotations
import subprocess
from pathlib import Path

REPO   = Path(__file__).resolve().parents[3]  # luminite root (verify/parity/compare/ up 3)
ORACLE = REPO / "cs" / "runner" / "bin" / "Release" / "net8.0" / "tr_oracle"
PORT   = REPO / "out" / "hellstone" / "unified_random_dump"


def _run(cmd: list[str]) -> list[str]:
    out = subprocess.run(cmd, check=True, capture_output=True, text=True)
    return out.stdout.splitlines()


def diff_one(seed: int, ticks: int) -> tuple[int, str | None]:
    """Return (matched_lines, first_mismatch_msg or None)."""
    a = _run([str(ORACLE), "unified", str(seed), str(ticks)])
    b = _run([str(PORT),   str(seed), str(ticks)])
    if len(a) != len(b):
        return 0, f"line count differs: oracle={len(a)} port={len(b)}"
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return i, f"seed={seed} idx={i} oracle={x!r} port={y!r}"
    return len(a), None
