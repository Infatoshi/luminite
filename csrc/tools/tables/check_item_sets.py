#!/usr/bin/env python3
"""Compare item_sets dump JSONL with the native dump binary."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from check_sets_common import run_check
from gen_item_sets import SKIPPED
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DEFAULT_DUMP = LUMINITE_ROOT + "/out/cs/tables/dump_world/item_sets.jsonl"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check item_sets dump equality")
    parser.add_argument("--dump", type=Path, default=Path(DEFAULT_DUMP))
    parser.add_argument("--bin", type=Path, required=True)
    args = parser.parse_args(argv)
    run_check(args.dump, args.bin, SKIPPED, "item_sets")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BrokenPipeError:
        sys.exit(1)
