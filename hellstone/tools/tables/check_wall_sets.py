#!/usr/bin/env python3
"""Compare wall_sets dump JSONL with the native dump binary."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from check_sets_common import run_check
from gen_wall_sets import SKIPPED

DEFAULT_DUMP = "/home/infatoshi/dev/luminite/out/cs/tables/dump_world/wall_sets.jsonl"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check wall_sets dump equality")
    parser.add_argument("--dump", type=Path, default=Path(DEFAULT_DUMP))
    parser.add_argument("--bin", type=Path, required=True)
    args = parser.parse_args(argv)
    run_check(args.dump, args.bin, SKIPPED, "wall_sets")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BrokenPipeError:
        sys.exit(1)
