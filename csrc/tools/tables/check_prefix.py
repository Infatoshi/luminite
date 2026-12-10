#!/usr/bin/env python3
"""Compare the native prefix dump binary to the oracle JSONL dump."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_common as cc

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/prefix.jsonl")
DEFAULT_GEN = Path("tools/tables/gen_prefix.py")


def main() -> None:
    p = argparse.ArgumentParser(description="Check generated prefix table against the dump.")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--bin", type=Path, required=True)
    p.add_argument("--gen", type=Path, default=DEFAULT_GEN)
    args = p.parse_args()
    cc.check_table(args.dump, args.bin, args.gen, "prefix")


if __name__ == "__main__":
    main()
