#!/usr/bin/env python3
"""Generate hellstone proj_sets C tables from the oracle dump."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from gen_common import add_common_args, generate
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DEFAULT_DUMP = LUMINITE_ROOT + "/out/cs/tables/dump_world/proj_sets.jsonl"

# Nested SettingsForCharacterPreview (not_selected, selected, offset) is
# deeper than the shared generator's one-level object columns.
SKIPPED: dict[str, str] = {
    "CharacterPreviewAnimations": (
        "nested object: not_selected, selected, and offset are objects, "
        "not bool/int/str/float fields"
    ),
}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate proj_sets C tables")
    add_common_args(parser, "proj_sets", DEFAULT_DUMP)
    args = parser.parse_args(argv)
    dump = Path(args.dump)
    if not dump.is_file():
        print("FAIL gen_proj_sets: dump not found: " + str(dump), file=sys.stderr)
        return 1
    gen = generate(
        table="proj_sets",
        dump=dump,
        skipped=SKIPPED,
        out_c=args.out_c,
        out_h=args.out_h,
        out_dump=args.out_dump,
    )
    print(
        "generated proj_sets rows=%d sha256=%s c=%s h=%s dump=%s"
        % (gen.n, gen.sha, args.out_c, args.out_h, args.out_dump)
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
