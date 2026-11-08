#!/usr/bin/env python3
"""Emit npc_helper_sets.inc from dump_world/npc_sets.jsonl.

Reads NPCID.Sets.UsesNewTargetting. Never hand-type the table.
Unknown dump shape fails closed.
"""

from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

NPC_ID_COUNT = 688
DUMP_DEFAULT = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/npc_sets.jsonl")


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_npc_helper_sets: " + msg)


def load_uses_new_targetting(path: Path) -> tuple[list[int], str, str]:
    if not path.is_file():
        fail("dump not found: " + str(path))
    raw = path.read_bytes()
    dump_sha = hashlib.sha256(raw).hexdigest()
    values = [None] * NPC_ID_COUNT
    for line_no, line in enumerate(raw.splitlines(), 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            fail("json line %d: %s" % (line_no, exc))
        if "id" not in row or "UsesNewTargetting" not in row:
            fail("line %d missing id or UsesNewTargetting" % line_no)
        npc_id = row["id"]
        flag = row["UsesNewTargetting"]
        if type(npc_id) is not int:
            fail("line %d id is not int" % line_no)
        if type(flag) is not bool:
            fail("line %d UsesNewTargetting is not bool" % line_no)
        if npc_id < 0 or npc_id >= NPC_ID_COUNT:
            fail("line %d id %d out of range" % (line_no, npc_id))
        if values[npc_id] is not None:
            fail("duplicate id %d" % npc_id)
        values[npc_id] = 1 if flag else 0
    missing = [i for i, v in enumerate(values) if v is None]
    if missing:
        fail("missing ids, first=%d count=%d" % (missing[0], len(missing)))
    col = bytes(values)
    col_sha = hashlib.sha256(col).hexdigest()
    return values, dump_sha, col_sha


def emit(values: list[int], dump_sha: str, col_sha: str, dump_path: Path) -> str:
    lines = []
    lines.append("/* Generated from dump_world/npc_sets.jsonl UsesNewTargetting.")
    lines.append(" * Do not hand-edit. Regenerator: gen_npc_helper_sets.py")
    lines.append(" * dump=%s" % str(dump_path).replace(LUMINITE_ROOT, "<repo>", 1))
    lines.append(" * dump_sha256 %s" % dump_sha)
    lines.append(" * uses_new_targetting_sha256 %s" % col_sha)
    lines.append(" */")
    lines.append("enum { TR_NPC_HELPER_SET_COUNT = %d };" % NPC_ID_COUNT)
    lines.append("")
    lines.append("static const uint8_t k_npc_uses_new_targetting[TR_NPC_HELPER_SET_COUNT] = {")
    row = []
    for i, v in enumerate(values):
        row.append(str(v))
        if len(row) == 24 or i == len(values) - 1:
            comma = "," if i != len(values) - 1 else ""
            lines.append("    " + ", ".join(row) + comma)
            row = []
    lines.append("};")
    lines.append("")
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> None:
    dump = DUMP_DEFAULT
    out = Path("npc_helper_sets.inc")
    i = 1
    while i < len(argv):
        if argv[i] == "--dump" and i + 1 < len(argv):
            dump = Path(argv[i + 1])
            i += 2
            continue
        if argv[i] == "--out" and i + 1 < len(argv):
            out = Path(argv[i + 1])
            i += 2
            continue
        fail("usage: gen_npc_helper_sets.py [--dump PATH] [--out PATH]")
    values, dump_sha, col_sha = load_uses_new_targetting(dump)
    text = emit(values, dump_sha, col_sha, dump)
    out.write_text(text)
    sys.stdout.write("PASS gen_npc_helper_sets rows=%d out=%s\n" % (len(values), out))


if __name__ == "__main__":
    main(sys.argv)
