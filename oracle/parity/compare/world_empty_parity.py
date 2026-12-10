"""Per-dimension parity diff between the C# runner oracle, raw headless
clearWorld oracle, and the C port for an empty world's tile-array hash.
Validates that tr_tile_t in C, the runner's inline Tile mirror, and the
actual Terraria.Tile clearWorld path have identical logical layouts.
"""
from __future__ import annotations
import os
import subprocess
from pathlib import Path

REPO   = Path(__file__).resolve().parents[3]  # luminite root (verify/parity/compare/ up 3)
ORACLE = REPO / "cs" / "runner" / "bin" / "Release" / "net8.0" / "tr_oracle"
PORT   = REPO / "out" / "hellstone" / "world_empty_dump"
HEADLESS_ORACLE = REPO / "cs" / "src.raw" / "bin" / "Release" / "net8.0" / "Terraria"


def _run(cmd: list[str], *, dotnet: bool = False) -> str:
    env = os.environ.copy()
    if dotnet:
        dotnet_root = str(Path.home() / ".dotnet")
        env.setdefault("DOTNET_ROOT", dotnet_root)
        env["PATH"] = dotnet_root + os.pathsep + env.get("PATH", "")
    return subprocess.run(cmd, check=True, capture_output=True, text=True, env=env).stdout.strip()


def diff_one(width: int, height: int) -> tuple[bool, str]:
    runner = _run([str(ORACLE), "world-empty-hash", str(width), str(height)])
    port = _run([str(PORT), str(width), str(height)])
    headless = _run([str(HEADLESS_ORACLE), "--worldgen-clear-hash", str(width), str(height)], dotnet=True)
    if runner == port == headless:
        return True, runner
    return False, f"runner={runner!r} port={port!r} headless={headless!r}"
