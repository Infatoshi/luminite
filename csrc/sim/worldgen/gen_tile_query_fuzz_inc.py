#!/usr/bin/env python3
"""Generate TileID.Sets.Platforms for the tile_query type-D lane.

Reads the oracle dump at dump_world/tile_sets.jsonl. Never hand-type the table.
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/tile_sets.jsonl")
OUT = Path(__file__).with_name("tile_query_fuzz_platforms.inc")
TILE_COUNT = 693
PER_LINE = 24


def fail(msg: str) -> None:
    print(f"gen_tile_query_fuzz_inc: {msg}", file=sys.stderr)
    raise SystemExit(1)


def main() -> None:
    if len(sys.argv) > 1:
        fail("usage: gen_tile_query_fuzz_inc.py")
    if not DUMP.is_file():
        fail(f"missing dump {DUMP}")
    raw = DUMP.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    rows = []
    for line_no, line in enumerate(raw.splitlines(), start=1):
        if not line.strip():
            continue
        try:
            obj = json.loads(line)
        except json.JSONDecodeError as exc:
            fail(f"line {line_no}: {exc}")
        if "Platforms" not in obj:
            fail(f"line {line_no}: missing Platforms")
        val = obj["Platforms"]
        if val is not True and val is not False:
            fail(f"line {line_no}: Platforms is not bool")
        rows.append(1 if val else 0)
    if len(rows) != TILE_COUNT:
        fail(f"row count {len(rows)} want {TILE_COUNT}")
    true_ids = [i for i, v in enumerate(rows) if v]
    if not true_ids:
        fail("Platforms table is empty")
    lines = [
        "/* Generated from dump_world/tile_sets.jsonl Platforms.",
        " * Do not hand-edit.",
        f" * dump_sha256 {digest}",
        f" * platforms_ids {','.join(str(i) for i in true_ids)}",
        " */",
        f"enum {{ TR_TILE_QUERY_FUZZ_PLATFORM_COUNT = {TILE_COUNT} }};",
        "",
        f"static const uint8_t k_tile_platforms[{TILE_COUNT}] = {{",
    ]
    for off in range(0, TILE_COUNT, PER_LINE):
        chunk = rows[off : off + PER_LINE]
        body = ", ".join(str(v) for v in chunk)
        comma = "," if off + PER_LINE < TILE_COUNT else ""
        lines.append(f"\t{body}{comma}")
    lines.append("};")
    lines.append("")
    text = "\n".join(lines) + "\n"
    OUT.write_text(text, encoding="utf-8")
    print(f"wrote {OUT} platforms={len(true_ids)} dump_sha256={digest}")


if __name__ == "__main__":
    main()
