#!/usr/bin/env python3
"""Generate hellstone tile_sets C tables from the oracle dump."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from gen_common import add_common_args, generate
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DEFAULT_DUMP = LUMINITE_ROOT + "/out/cs/tables/dump_world/tile_sets.jsonl"

# Fields the generator cannot represent. Empty: every dump row key is stored.
SKIPPED: dict[str, str] = {}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate tile_sets C tables")
    add_common_args(parser, "tile_sets", DEFAULT_DUMP)
    args = parser.parse_args(argv)
    dump = Path(args.dump)
    if not dump.is_file():
        print("FAIL gen_tile_sets: dump not found: " + str(dump), file=sys.stderr)
        return 1
    gen = generate(
        table="tile_sets",
        dump=dump,
        skipped=SKIPPED,
        out_c=args.out_c,
        out_h=args.out_h,
        out_dump=args.out_dump,
    )
    print(
        "generated tile_sets rows=%d sha256=%s c=%s h=%s dump=%s"
        % (gen.n, gen.sha, args.out_c, args.out_h, args.out_dump)
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
