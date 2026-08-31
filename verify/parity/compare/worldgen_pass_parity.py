"""Three-way parity for the first seeded worldgen checkpoint.

Compares:
- cs/runner inline TerrainPass mirror
- cs/src.raw headless actual Terraria binary
- c/src/worldgen TerrainPass port
"""
from __future__ import annotations
import os
import subprocess
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]  # luminite root (verify/parity/compare/ up 3)
ORACLE = REPO / "cs" / "runner" / "bin" / "Release" / "net8.0" / "tr_oracle"
PORT = REPO / "out" / "hellstone" / "worldgen_pass_dump"
HEADLESS_ORACLE = REPO / "cs" / "src.raw" / "bin" / "Release" / "net8.0" / "Terraria"


def _run(cmd: list[str], *, dotnet: bool = False) -> str:
    env = os.environ.copy()
    if dotnet:
        dotnet_root = str(Path.home() / ".dotnet")
        env.setdefault("DOTNET_ROOT", dotnet_root)
        env["PATH"] = dotnet_root + os.pathsep + env.get("PATH", "")
    return subprocess.run(cmd, check=True, capture_output=True, text=True, env=env).stdout.strip()


def diff_one(seed: int, last_pass_index: int, width: int, height: int) -> tuple[bool, str]:
    if last_pass_index == 0:
        runner = _run([str(ORACLE), "worldgen-pass-hash", str(seed), str(width), str(height)])
    else:
        runner = "skipped"
    port = _run([str(PORT), str(seed), str(last_pass_index), str(width), str(height)])
    headless = _run([str(HEADLESS_ORACLE), "--worldgen-passes-hash", str(seed), str(last_pass_index), str(width), str(height)], dotnet=True)
    if runner == "skipped":
        if port == headless:
            return True, port
        return False, f"port={port!r} headless={headless!r}"
    if runner == port == headless:
        return True, runner
    return False, f"runner={runner!r} port={port!r} headless={headless!r}"
