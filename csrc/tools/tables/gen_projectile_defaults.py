#!/usr/bin/env python3
"""Generate hellstone projectile default tables from the oracle dump.

No value is typed by hand. Unknown dump shapes fail closed unless listed in
SKIPPED with a reason.
"""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DUMP_PATH = Path(
    LUMINITE_ROOT + "/out/cs/tables/dump_entities/projectile_defaults.jsonl"
)
MANIFEST_PATH = DUMP_PATH.parent / "manifest.json"
EXPECTED_ROWS = 1022
TABLE_NAME = "projectile_defaults"

HELLSTONE_ROOT = Path(__file__).resolve().parents[2]
HDR_PATH = HELLSTONE_ROOT / "include/terraria/tables/projectile_defaults.h"
SRC_PATH = HELLSTONE_ROOT / "src/tables/projectile_defaults.c"
DUMP_C_PATH = HELLSTONE_ROOT / "tests/tables_projectile_defaults_dump.c"

# Fields the generator cannot represent. A dump key missing from the C table
# must appear here or the check fails.
SKIPPED: list[tuple[str, str]] = []


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_projectile_defaults: " + msg)


def is_f32(v: object) -> bool:
    return (
        isinstance(v, dict)
        and set(v.keys()) == {"bits", "value"}
        and isinstance(v.get("bits"), str)
        and isinstance(v.get("value"), (int, float))
        and not isinstance(v.get("value"), bool)
    )


def f32_bits(v: dict) -> int:
    bits = v["bits"]
    if not isinstance(bits, str) or len(bits) != 8:
        fail("float bits must be 8 lowercase hex chars")
    try:
        return int(bits, 16)
    except ValueError:
        fail("float bits not hex: " + bits)
        return 0


def c_ident(key: str) -> str:
    s = re.sub(r"<([^>]+)>k__BackingField", r"\1", key)
    s = re.sub(r"[^A-Za-z0-9_]", "_", s)
    if not s or s[0].isdigit():
        s = "_" + s
    return s


def infer_kind(v: object) -> dict:
    if v is None:
        return {"kind": "null"}
    if isinstance(v, bool):
        return {"kind": "bool"}
    if isinstance(v, int):
        return {"kind": "i32"}
    if isinstance(v, str):
        return {"kind": "str"}
    if is_f32(v):
        return {"kind": "f32"}
    if isinstance(v, list):
        elem = None
        for item in v:
            ik = infer_kind(item)
            if elem is None:
                elem = ik
            else:
                elem = merge_kind(elem, ik)
        return {"kind": "list", "elem": elem}
    if isinstance(v, dict):
        fields = []
        for k in v.keys():
            fields.append({"key": k, "cname": c_ident(k), "type": infer_kind(v[k])})
        return {"kind": "obj", "fields": fields}
    fail("unsupported json type " + type(v).__name__)
    return {"kind": "null"}


def merge_kind(a: dict | None, b: dict | None) -> dict | None:
    if a is None:
        return b
    if b is None:
        return a
    if a == b:
        return a
    if a.get("kind") == "null" and b.get("kind") != "null":
        out = dict(b)
        out["nullable"] = True
        return out
    if b.get("kind") == "null" and a.get("kind") != "null":
        out = dict(a)
        out["nullable"] = True
        return out
    if a.get("kind") == "list" and b.get("kind") == "list":
        return {"kind": "list", "elem": merge_kind(a.get("elem"), b.get("elem"))}
    if a.get("kind") == "obj" and b.get("kind") == "obj":
        if [f["key"] for f in a["fields"]] != [f["key"] for f in b["fields"]]:
            fail("object key set changed across rows")
        fields = []
        for fa, fb in zip(a["fields"], b["fields"]):
            fields.append(
                {
                    "key": fa["key"],
                    "cname": fa["cname"],
                    "type": merge_kind(fa["type"], fb["type"]),
                }
            )
        out = {"kind": "obj", "fields": fields}
        if a.get("nullable") or b.get("nullable"):
            out["nullable"] = True
        return out
    if a.get("kind") == "str" and b.get("kind") == "str":
        out = {"kind": "str"}
        if a.get("nullable") or b.get("nullable"):
            out["nullable"] = True
        return out
    fail("cannot merge kinds " + a.get("kind", "?") + " and " + b.get("kind", "?"))
    return a


def schema_for_rows(rows: list[dict]) -> list[dict]:
    keys = list(rows[0].keys())
    skipped = {name for name, _reason in SKIPPED}
    fields = []
    for key in keys:
        if key in skipped:
            continue
        kind = None
        for row in rows:
            if key not in row:
                fail("row missing key " + key)
            kind = merge_kind(kind, infer_kind(row[key]))
        if kind is None:
            fail("no kind for " + key)
        fields.append({"key": key, "cname": c_ident(key), "type": kind})
    missing = [name for name, _reason in SKIPPED if name not in keys]
    if missing:
        fail("SKIPPED names not in dump: " + ",".join(missing))
    return fields


def collect_f32_json(raw_text: str) -> list[tuple[int, str]]:
    pairs = re.findall(r'\{"bits":"([0-9a-f]{8})","value":([^}]+)\}', raw_text)
    table: dict[int, str] = {}
    for bits_s, val_s in pairs:
        bits = int(bits_s, 16)
        if bits in table and table[bits] != val_s:
            fail("float bits " + bits_s + " has two json values")
        table[bits] = val_s
    return sorted(table.items())


class StringTable:
    def __init__(self) -> None:
        self.blob = bytearray(b"\0")
        self.off: dict[str, int] = {"": 0}

    def add(self, s: str) -> int:
        if s in self.off:
            return self.off[s]
        off = len(self.blob)
        encoded = s.encode("utf-8")
        if b"\0" in encoded:
            fail("string contains nul")
        self.blob.extend(encoded)
        self.blob.append(0)
        self.off[s] = off
        if off > 65534:
            fail("string table exceeds uint16")
        return off


class IntPool:
    def __init__(self) -> None:
        self.items: list[int] = []
        self.index: dict[tuple[int, ...], tuple[int, int]] = {}

    def add(self, seq: list[int]) -> tuple[int, int]:
        key = tuple(seq)
        hit = self.index.get(key)
        if hit is not None:
            return hit
        off = len(self.items)
        self.items.extend(seq)
        rec = (off, len(seq))
        self.index[key] = rec
        return rec


class PairPool:
    def __init__(self) -> None:
        self.xs: list[int] = []
        self.ys: list[int] = []
        self.index: dict[tuple[tuple[int, int], ...], tuple[int, int]] = {}

    def add(self, seq: list[tuple[int, int]]) -> tuple[int, int]:
        key = tuple(seq)
        hit = self.index.get(key)
        if hit is not None:
            return hit
        off = len(self.xs)
        for x, y in seq:
            self.xs.append(x)
            self.ys.append(y)
        rec = (off, len(seq))
        self.index[key] = rec
        return rec


def load_dump(path: Path) -> tuple[list[dict], str, str]:
    raw = path.read_bytes()
    sha = hashlib.sha256(raw).hexdigest()
    text = raw.decode("utf-8")
    rows = []
    for line_no, line in enumerate(text.splitlines(), 1):
        if not line:
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            fail("json line " + str(line_no) + ": " + str(exc))
            return [], "", ""
        if not isinstance(row, dict):
            fail("row " + str(line_no) + " is not an object")
        keys = list(row.keys())
        if keys != sorted(keys):
            fail("row " + str(line_no) + " keys are not sorted")
        rows.append(row)
    if len(rows) != EXPECTED_ROWS:
        fail("row count " + str(len(rows)) + " want " + str(EXPECTED_ROWS))
    for i, row in enumerate(rows):
        if row.get("id") != i:
            fail("row " + str(i) + " id is " + str(row.get("id")))
    return rows, sha, text


def check_manifest(sha: str, rows: int) -> None:
    man = json.loads(MANIFEST_PATH.read_text())
    found = None
    for table in man.get("tables", []):
        if table.get("name") == TABLE_NAME:
            found = table
            break
    if found is None:
        fail("manifest missing table " + TABLE_NAME)
    if found.get("sha256") != sha:
        fail("dump sha256 does not match manifest")
    if found.get("rows") != rows:
        fail("dump row count does not match manifest")
    if man.get("projectile_id_count") != EXPECTED_ROWS:
        fail("manifest projectile_id_count is not " + str(EXPECTED_ROWS))


def fmt_i32_list(values: list[int], per_line: int = 16) -> str:
    if not values:
        return "0"
    if all(v == 0 for v in values):
        return "0"
    parts = []
    for i in range(0, len(values), per_line):
        chunk = values[i : i + per_line]
        parts.append(",".join(str(int(v)) for v in chunk))
    return ",\n    ".join(parts)


def fmt_u32_hex(values: list[int], per_line: int = 8) -> str:
    if not values:
        return "0"
    if all(v == 0 for v in values):
        return "0"
    parts = []
    for i in range(0, len(values), per_line):
        chunk = values[i : i + per_line]
        parts.append(",".join("0x%08xu" % (v & 0xFFFFFFFF) for v in chunk))
    return ",\n    ".join(parts)


def emit_array(lines: list[str], ctype: str, name: str, values: list[int], hex_u32: bool = False) -> None:
    n = len(values)
    body = fmt_u32_hex(values) if hex_u32 else fmt_i32_list(values)
    lines.append("static const %s %s[%d] = {" % (ctype, name, n if n else 1))
    lines.append("    %s" % body)
    lines.append("};")
    lines.append("")


def list_seq(elem_kind: str, value: list) -> object:
    if elem_kind == "i32":
        return [int(x) for x in value]
    if elem_kind == "f32":
        return [f32_bits(x) for x in value]
    if elem_kind == "obj":
        out = []
        for item in value:
            if not isinstance(item, dict) or set(item.keys()) != {"x", "y"}:
                fail("list object is not vec2")
            if not is_f32(item["x"]) or not is_f32(item["y"]):
                fail("list vec2 components are not f32")
            out.append((f32_bits(item["x"]), f32_bits(item["y"])))
        return out
    fail("list elem kind " + elem_kind)
    return []


def elem_kind_of(typ: dict) -> str | None:
    elem = typ.get("elem")
    if elem is None:
        return None
    return elem["kind"]


def write_header(sha: str, n: int, fields: list[dict], f32_json: list[tuple[int, str]]) -> None:
    del f32_json
    lines = []
    lines.append("/* Generated by tools/tables/gen_projectile_defaults.py. Do not hand-edit. */")
    lines.append("")
    lines.append("#ifndef TERRARIA_TABLES_PROJECTILE_DEFAULTS_H")
    lines.append("#define TERRARIA_TABLES_PROJECTILE_DEFAULTS_H")
    lines.append("")
    lines.append("#include <stdbool.h>")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("enum {")
    lines.append("    TR_PROJECTILE_DEFAULTS_COUNT = %d" % n)
    lines.append("};")
    lines.append("")
    lines.append('#define TR_PROJECTILE_DEFAULTS_DUMP_SHA256 \\')
    lines.append('    "%s"' % sha)
    lines.append("")
    lines.append("int32_t tr_projectile_defaults_count(void);")
    lines.append("const char *tr_projectile_defaults_dump_sha256(void);")
    lines.append("int tr_projectile_defaults_contains(int32_t id);")
    lines.append("float tr_projectile_defaults_f32_from_bits(uint32_t bits);")
    lines.append("const char *tr_projectile_defaults_f32_json_value(uint32_t bits);")
    lines.append("")
    lines.append("/* Unknown ids and out-of-range list indexes abort. */")
    decls: list[str] = []

    def add_decls(prefix: str, json_key: str, typ: dict) -> None:
        del json_key
        kind = typ["kind"]
        if kind == "bool":
            decls.append("bool tr_projectile_defaults_%s(int32_t id);" % prefix)
        elif kind == "i32":
            decls.append("int32_t tr_projectile_defaults_%s(int32_t id);" % prefix)
        elif kind == "f32":
            decls.append("uint32_t tr_projectile_defaults_%s_bits(int32_t id);" % prefix)
            decls.append("float tr_projectile_defaults_%s(int32_t id);" % prefix)
        elif kind == "str":
            decls.append("const char *tr_projectile_defaults_%s(int32_t id);" % prefix)
        elif kind == "null":
            decls.append("const char *tr_projectile_defaults_%s(int32_t id);" % prefix)
        elif kind == "list":
            decls.append("int32_t tr_projectile_defaults_%s_count(int32_t id);" % prefix)
            ek = elem_kind_of(typ)
            if ek == "i32":
                decls.append(
                    "int32_t tr_projectile_defaults_%s_at(int32_t id, int32_t index);" % prefix
                )
            elif ek == "f32":
                decls.append(
                    "uint32_t tr_projectile_defaults_%s_bits(int32_t id, int32_t index);"
                    % prefix
                )
                decls.append(
                    "float tr_projectile_defaults_%s_at(int32_t id, int32_t index);" % prefix
                )
            elif ek == "obj":
                decls.append(
                    "uint32_t tr_projectile_defaults_%s_x_bits(int32_t id, int32_t index);"
                    % prefix
                )
                decls.append(
                    "uint32_t tr_projectile_defaults_%s_y_bits(int32_t id, int32_t index);"
                    % prefix
                )
                decls.append(
                    "float tr_projectile_defaults_%s_x(int32_t id, int32_t index);" % prefix
                )
                decls.append(
                    "float tr_projectile_defaults_%s_y(int32_t id, int32_t index);" % prefix
                )
        elif kind == "obj":
            if typ.get("nullable"):
                decls.append(
                    "bool tr_projectile_defaults_%s_is_null(int32_t id);" % prefix
                )
            for child in typ["fields"]:
                add_decls(prefix + "_" + child["cname"], child["key"], child["type"])
        else:
            fail("no accessor for kind " + kind)

    for field in fields:
        add_decls(field["cname"], field["key"], field["type"])
    lines.extend(decls)
    lines.append("")
    lines.append("#endif")
    lines.append("")
    HDR_PATH.parent.mkdir(parents=True, exist_ok=True)
    HDR_PATH.write_text("\n".join(lines), encoding="utf-8")


def build_columns(rows: list[dict], fields: list[dict], strings: StringTable) -> dict:
    n = len(rows)
    cols: dict[str, object] = {}

    def store_leaf(name: str, typ: dict, getter) -> None:
        kind = typ["kind"]
        if kind == "bool":
            cols[name] = [1 if getter(row) else 0 for row in rows]
        elif kind == "i32":
            cols[name] = [int(getter(row)) for row in rows]
        elif kind == "f32":
            cols[name] = [f32_bits(getter(row)) for row in rows]
        elif kind == "str":
            offs = []
            for row in rows:
                v = getter(row)
                if v is None:
                    offs.append(65535)
                else:
                    offs.append(strings.add(v))
            cols[name] = offs
        elif kind == "null":
            cols[name] = "null"
        elif kind == "list":
            ek = elem_kind_of(typ)
            counts = []
            offs = []
            if ek is None:
                for row in rows:
                    v = getter(row)
                    if v:
                        fail(name + " empty-list schema saw items")
                    counts.append(0)
                    offs.append(0)
                cols[name + "_count"] = counts
                cols[name + "_off"] = offs
                cols[name + "_elem"] = None
                return
            if ek == "i32":
                pool = IntPool()
                for row in rows:
                    seq = list_seq("i32", getter(row))
                    off, cnt = pool.add(seq)
                    offs.append(off)
                    counts.append(cnt)
                cols[name + "_count"] = counts
                cols[name + "_off"] = offs
                cols[name + "_pool"] = pool.items
                cols[name + "_elem"] = "i32"
            elif ek == "f32":
                pool = IntPool()
                for row in rows:
                    seq = list_seq("f32", getter(row))
                    off, cnt = pool.add(seq)
                    offs.append(off)
                    counts.append(cnt)
                cols[name + "_count"] = counts
                cols[name + "_off"] = offs
                cols[name + "_pool"] = pool.items
                cols[name + "_elem"] = "f32"
            elif ek == "obj":
                pool = PairPool()
                for row in rows:
                    seq = list_seq("obj", getter(row))
                    off, cnt = pool.add(seq)
                    offs.append(off)
                    counts.append(cnt)
                cols[name + "_count"] = counts
                cols[name + "_off"] = offs
                cols[name + "_x"] = pool.xs
                cols[name + "_y"] = pool.ys
                cols[name + "_elem"] = "vec2"
            else:
                fail("list elem " + ek)
        else:
            fail("store kind " + kind)

    def walk(prefix: str, typ: dict, getter) -> None:
        kind = typ["kind"]
        if kind in ("bool", "i32", "f32", "str", "null", "list"):
            store_leaf(prefix, typ, getter)
            return
        if kind == "obj":
            if typ.get("nullable"):
                cols[prefix + "_is_null"] = [1 if getter(row) is None else 0 for row in rows]
            for child in typ["fields"]:
                ck = child["key"]

                def child_get(row, g=getter, k=ck):
                    parent = g(row)
                    if parent is None:
                        if child["type"]["kind"] == "str":
                            return None
                        if child["type"]["kind"] == "i32":
                            return 0
                        if child["type"]["kind"] == "bool":
                            return False
                        if child["type"]["kind"] == "f32":
                            return {"bits": "00000000", "value": 0}
                        fail("null parent for child " + k)
                        return None
                    return parent[k]

                walk(prefix + "_" + child["cname"], child["type"], child_get)
            return
        fail("walk kind " + kind)

    for field in fields:
        key = field["key"]

        def top_get(row, k=key):
            return row[k]

        walk(field["cname"], field["type"], top_get)
    cols["_n"] = n
    return cols


def write_source(
    sha: str,
    n: int,
    fields: list[dict],
    cols: dict,
    strings: StringTable,
    f32_json: list[tuple[int, str]],
) -> None:
    lines = []
    lines.append("/* Generated by tools/tables/gen_projectile_defaults.py. Do not hand-edit. */")
    lines.append("")
    lines.append('#include "terraria/tables/projectile_defaults.h"')
    lines.append("")
    lines.append("#include <stddef.h>")
    lines.append("#include <stdio.h>")
    lines.append("#include <stdlib.h>")
    lines.append("#include <string.h>")
    lines.append("")
    lines.append("static const char k_dump_sha256[] =")
    lines.append('    "%s";' % sha)
    lines.append("")
    blob = bytes(strings.blob)
    lines.append("static const char k_strings[%d] = {" % len(blob))
    hex_parts = []
    for i in range(0, len(blob), 16):
        chunk = blob[i : i + 16]
        hex_parts.append(",".join("%d" % b for b in chunk))
    lines.append("    " + ",\n    ".join(hex_parts))
    lines.append("};")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    uint32_t bits;")
    lines.append("    const char *json;")
    lines.append("} tr_pd_f32_json_t;")
    lines.append("")
    lines.append("static const tr_pd_f32_json_t k_f32_json[%d] = {" % len(f32_json))
    for bits, val in f32_json:
        lines.append('    {0x%08xu, "%s"},' % (bits, val.replace("\\", "\\\\").replace('"', '\\"')))
    lines.append("};")
    lines.append("")

    emitted = set()

    def emit_named(name: str, ctype: str, values: list[int], hex_u32: bool = False) -> None:
        if name in emitted:
            return
        emitted.add(name)
        emit_array(lines, ctype, name, values, hex_u32=hex_u32)

    def emit_storage(prefix: str, typ: dict) -> None:
        kind = typ["kind"]
        if kind == "bool":
            emit_named("k_%s" % prefix, "uint8_t", cols[prefix])
        elif kind == "i32":
            emit_named("k_%s" % prefix, "int32_t", cols[prefix])
        elif kind == "f32":
            emit_named("k_%s" % prefix, "uint32_t", cols[prefix], hex_u32=True)
        elif kind == "str":
            emit_named("k_%s_off" % prefix, "uint16_t", cols[prefix])
        elif kind == "null":
            return
        elif kind == "list":
            emit_named("k_%s_count" % prefix, "uint16_t", cols[prefix + "_count"])
            ek = cols[prefix + "_elem"]
            if ek is None:
                return
            emit_named("k_%s_off" % prefix, "uint32_t", cols[prefix + "_off"])
            if ek == "i32":
                pool = cols[prefix + "_pool"]
                emit_named("k_%s_pool" % prefix, "int32_t", pool if pool else [0])
            elif ek == "f32":
                pool = cols[prefix + "_pool"]
                emit_named("k_%s_pool" % prefix, "uint32_t", pool if pool else [0], hex_u32=True)
            elif ek == "vec2":
                xs = cols[prefix + "_x"]
                ys = cols[prefix + "_y"]
                emit_named("k_%s_x" % prefix, "uint32_t", xs if xs else [0], hex_u32=True)
                emit_named("k_%s_y" % prefix, "uint32_t", ys if ys else [0], hex_u32=True)
        elif kind == "obj":
            if typ.get("nullable"):
                emit_named("k_%s_is_null" % prefix, "uint8_t", cols[prefix + "_is_null"])
            for child in typ["fields"]:
                emit_storage(prefix + "_" + child["cname"], child["type"])
        else:
            fail("emit storage " + kind)

    for field in fields:
        emit_storage(field["cname"], field["type"])

    lines.append("static size_t row_index(int32_t id)")
    lines.append("{")
    lines.append("    if (id < 0 || id >= TR_PROJECTILE_DEFAULTS_COUNT) {")
    lines.append('        fprintf(stderr, "FAIL projectile_defaults unknown id %d\\n", (int)id);')
    lines.append("        abort();")
    lines.append("    }")
    lines.append("    return (size_t)id;")
    lines.append("}")
    lines.append("")
    lines.append("static size_t elem_index(uint32_t count, int32_t index)")
    lines.append("{")
    lines.append("    if (index < 0 || (uint32_t)index >= count) {")
    lines.append(
        '        fprintf(stderr, "FAIL projectile_defaults index %d count %u\\n",'
    )
    lines.append("                (int)index, count);")
    lines.append("        abort();")
    lines.append("    }")
    lines.append("    return (size_t)index;")
    lines.append("}")
    lines.append("")
    lines.append("int32_t tr_projectile_defaults_count(void)")
    lines.append("{")
    lines.append("    return TR_PROJECTILE_DEFAULTS_COUNT;")
    lines.append("}")
    lines.append("")
    lines.append("const char *tr_projectile_defaults_dump_sha256(void)")
    lines.append("{")
    lines.append("    return k_dump_sha256;")
    lines.append("}")
    lines.append("")
    lines.append("int tr_projectile_defaults_contains(int32_t id)")
    lines.append("{")
    lines.append("    return id >= 0 && id < TR_PROJECTILE_DEFAULTS_COUNT;")
    lines.append("}")
    lines.append("")
    lines.append("float tr_projectile_defaults_f32_from_bits(uint32_t bits)")
    lines.append("{")
    lines.append("    float v;")
    lines.append("    memcpy(&v, &bits, sizeof(v));")
    lines.append("    return v;")
    lines.append("}")
    lines.append("")
    lines.append("const char *tr_projectile_defaults_f32_json_value(uint32_t bits)")
    lines.append("{")
    lines.append("    size_t lo;")
    lines.append("    size_t hi;")
    lines.append("    lo = 0;")
    lines.append("    hi = sizeof(k_f32_json) / sizeof(k_f32_json[0]);")
    lines.append("    while (lo < hi) {")
    lines.append("        size_t mid;")
    lines.append("        uint32_t found;")
    lines.append("        mid = lo + (hi - lo) / 2u;")
    lines.append("        found = k_f32_json[mid].bits;")
    lines.append("        if (found == bits)")
    lines.append("            return k_f32_json[mid].json;")
    lines.append("        if (found < bits)")
    lines.append("            lo = mid + 1u;")
    lines.append("        else")
    lines.append("            hi = mid;")
    lines.append("    }")
    lines.append('    fprintf(stderr, "FAIL projectile_defaults unknown f32 bits 0x%08x\\n", bits);')
    lines.append("    abort();")
    lines.append("    return NULL;")
    lines.append("}")
    lines.append("")

    def emit_accessors(prefix: str, typ: dict) -> None:
        kind = typ["kind"]
        if kind == "bool":
            lines.append("bool tr_projectile_defaults_%s(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    return k_%s[row_index(id)] != 0;" % prefix)
            lines.append("}")
            lines.append("")
        elif kind == "i32":
            lines.append("int32_t tr_projectile_defaults_%s(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    return k_%s[row_index(id)];" % prefix)
            lines.append("}")
            lines.append("")
        elif kind == "f32":
            lines.append("uint32_t tr_projectile_defaults_%s_bits(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    return k_%s[row_index(id)];" % prefix)
            lines.append("}")
            lines.append("")
            lines.append("float tr_projectile_defaults_%s(int32_t id)" % prefix)
            lines.append("{")
            lines.append(
                "    return tr_projectile_defaults_f32_from_bits("
                "tr_projectile_defaults_%s_bits(id));" % prefix
            )
            lines.append("}")
            lines.append("")
        elif kind == "str":
            lines.append("const char *tr_projectile_defaults_%s(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    uint16_t off;")
            lines.append("    off = k_%s_off[row_index(id)];" % prefix)
            lines.append("    if (off == UINT16_MAX)")
            lines.append("        return NULL;")
            lines.append("    return k_strings + (size_t)off;")
            lines.append("}")
            lines.append("")
        elif kind == "null":
            lines.append("const char *tr_projectile_defaults_%s(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    (void)row_index(id);")
            lines.append("    return NULL;")
            lines.append("}")
            lines.append("")
        elif kind == "list":
            lines.append("int32_t tr_projectile_defaults_%s_count(int32_t id)" % prefix)
            lines.append("{")
            lines.append("    return (int32_t)k_%s_count[row_index(id)];" % prefix)
            lines.append("}")
            lines.append("")
            ek = cols[prefix + "_elem"]
            if ek == "i32":
                lines.append(
                    "int32_t tr_projectile_defaults_%s_at(int32_t id, int32_t index)" % prefix
                )
                lines.append("{")
                lines.append("    size_t row;")
                lines.append("    size_t idx;")
                lines.append("    row = row_index(id);")
                lines.append("    idx = elem_index(k_%s_count[row], index);" % prefix)
                lines.append(
                    "    return k_%s_pool[(size_t)k_%s_off[row] + idx];" % (prefix, prefix)
                )
                lines.append("}")
                lines.append("")
            elif ek == "f32":
                lines.append(
                    "uint32_t tr_projectile_defaults_%s_bits(int32_t id, int32_t index)"
                    % prefix
                )
                lines.append("{")
                lines.append("    size_t row;")
                lines.append("    size_t idx;")
                lines.append("    row = row_index(id);")
                lines.append("    idx = elem_index(k_%s_count[row], index);" % prefix)
                lines.append(
                    "    return k_%s_pool[(size_t)k_%s_off[row] + idx];" % (prefix, prefix)
                )
                lines.append("}")
                lines.append("")
                lines.append(
                    "float tr_projectile_defaults_%s_at(int32_t id, int32_t index)" % prefix
                )
                lines.append("{")
                lines.append(
                    "    return tr_projectile_defaults_f32_from_bits("
                    "tr_projectile_defaults_%s_bits(id, index));" % prefix
                )
                lines.append("}")
                lines.append("")
            elif ek == "vec2":
                for axis in ("x", "y"):
                    lines.append(
                        "uint32_t tr_projectile_defaults_%s_%s_bits(int32_t id, int32_t index)"
                        % (prefix, axis)
                    )
                    lines.append("{")
                    lines.append("    size_t row;")
                    lines.append("    size_t idx;")
                    lines.append("    row = row_index(id);")
                    lines.append("    idx = elem_index(k_%s_count[row], index);" % prefix)
                    lines.append(
                        "    return k_%s_%s[(size_t)k_%s_off[row] + idx];"
                        % (prefix, axis, prefix)
                    )
                    lines.append("}")
                    lines.append("")
                    lines.append(
                        "float tr_projectile_defaults_%s_%s(int32_t id, int32_t index)"
                        % (prefix, axis)
                    )
                    lines.append("{")
                    lines.append(
                        "    return tr_projectile_defaults_f32_from_bits("
                        "tr_projectile_defaults_%s_%s_bits(id, index));" % (prefix, axis)
                    )
                    lines.append("}")
                    lines.append("")
        elif kind == "obj":
            if typ.get("nullable"):
                lines.append("bool tr_projectile_defaults_%s_is_null(int32_t id)" % prefix)
                lines.append("{")
                lines.append("    return k_%s_is_null[row_index(id)] != 0;" % prefix)
                lines.append("}")
                lines.append("")
            for child in typ["fields"]:
                emit_accessors(prefix + "_" + child["cname"], child["type"])
        else:
            fail("accessor kind " + kind)

    for field in fields:
        emit_accessors(field["cname"], field["type"])

    SRC_PATH.parent.mkdir(parents=True, exist_ok=True)
    SRC_PATH.write_text("\n".join(lines), encoding="utf-8")


def c_escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def write_dump_c(fields: list[dict]) -> None:
    lines = []
    lines.append("/* Prints projectile default rows in the oracle dump json encoding.")
    lines.append(" * Uses only public accessors from projectile_defaults.h. */")
    lines.append("")
    lines.append("#include <stdio.h>")
    lines.append("#include <stdint.h>")
    lines.append("#include <stdlib.h>")
    lines.append('#include "terraria/tables/projectile_defaults.h"')
    lines.append("")
    lines.append("static void emit_str(const char *s)")
    lines.append("{")
    lines.append("    const unsigned char *p;")
    lines.append("    if (s == NULL) {")
    lines.append('        fputs("null", stdout);')
    lines.append("        return;")
    lines.append("    }")
    lines.append("    fputc('\"', stdout);")
    lines.append("    p = (const unsigned char *)s;")
    lines.append("    for (; *p != 0; p++) {")
    lines.append("        unsigned char c;")
    lines.append("        c = *p;")
    lines.append("        if (c == '\"' || c == '\\\\') {")
    lines.append("            fputc('\\\\', stdout);")
    lines.append("            fputc((int)c, stdout);")
    lines.append("        } else if (c == '\\n') {")
    lines.append('            fputs("\\\\n", stdout);')
    lines.append("        } else if (c < 0x20u) {")
    lines.append('            fprintf(stdout, "\\\\u%04x", (unsigned)c);')
    lines.append("        } else {")
    lines.append("            fputc((int)c, stdout);")
    lines.append("        }")
    lines.append("    }")
    lines.append("    fputc('\"', stdout);")
    lines.append("}")
    lines.append("")
    lines.append("static void emit_f32(uint32_t bits)")
    lines.append("{")
    lines.append("    const char *val;")
    lines.append("    val = tr_projectile_defaults_f32_json_value(bits);")
    lines.append('    fprintf(stdout, "{\\"bits\\":\\"%08x\\",\\"value\\":%s}", bits, val);')
    lines.append("}")
    lines.append("")
    lines.append("static void emit_row(int32_t id)")
    lines.append("{")
    lines.append("    int32_t i;")
    lines.append("    int32_t n;")
    lines.append("    fputc('{', stdout);")

    first = True

    def comma() -> None:
        nonlocal first
        if first:
            first = False
            return
        lines.append("    fputc(',', stdout);")

    def emit_key(key: str) -> None:
        comma()
        lines.append('    fputs("\\"%s\\":", stdout);' % c_escape(key))

    def emit_value(prefix: str, typ: dict) -> None:
        kind = typ["kind"]
        if kind == "bool":
            lines.append(
                "    fputs(tr_projectile_defaults_%s(id) ? \"true\" : \"false\", stdout);"
                % prefix
            )
        elif kind == "i32":
            lines.append(
                '    fprintf(stdout, "%%d", (int)tr_projectile_defaults_%s(id));' % prefix
            )
        elif kind == "f32":
            lines.append(
                "    emit_f32(tr_projectile_defaults_%s_bits(id));" % prefix
            )
        elif kind == "str":
            lines.append("    emit_str(tr_projectile_defaults_%s(id));" % prefix)
        elif kind == "null":
            lines.append("    (void)tr_projectile_defaults_%s(id);" % prefix)
            lines.append('    fputs("null", stdout);')
        elif kind == "list":
            ek = elem_kind_of(typ)
            lines.append("    n = tr_projectile_defaults_%s_count(id);" % prefix)
            lines.append("    fputc('[', stdout);")
            lines.append("    for (i = 0; i < n; i++) {")
            lines.append("        if (i != 0)")
            lines.append("            fputc(',', stdout);")
            if ek == "i32":
                lines.append(
                    '        fprintf(stdout, "%%d", (int)tr_projectile_defaults_%s_at(id, i));'
                    % prefix
                )
            elif ek == "f32":
                lines.append(
                    "        emit_f32(tr_projectile_defaults_%s_bits(id, i));" % prefix
                )
            elif ek == "obj":
                lines.append('        fputs("{\\"x\\":", stdout);')
                lines.append(
                    "        emit_f32(tr_projectile_defaults_%s_x_bits(id, i));" % prefix
                )
                lines.append('        fputs(",\\"y\\":", stdout);')
                lines.append(
                    "        emit_f32(tr_projectile_defaults_%s_y_bits(id, i));" % prefix
                )
                lines.append("        fputc('}', stdout);")
            elif ek is None:
                lines.append(
                    '        fprintf(stderr, "FAIL projectile_defaults nonempty empty-list\\n");'
                )
                lines.append("        abort();")
            else:
                fail("dump list elem " + str(ek))
            lines.append("    }")
            lines.append("    fputc(']', stdout);")
        elif kind == "obj":
            if typ.get("nullable"):
                lines.append("    if (tr_projectile_defaults_%s_is_null(id)) {" % prefix)
                lines.append('        fputs("null", stdout);')
                lines.append("    } else {")
                lines.append("        fputc('{', stdout);")
                inner_first = True
                for child in typ["fields"]:
                    if not inner_first:
                        lines.append("        fputc(',', stdout);")
                    inner_first = False
                    lines.append(
                        '        fputs("\\"%s\\":", stdout);' % c_escape(child["key"])
                    )
                    # indent body of child emit by using same helpers; child
                    # emit_value writes at 4-space indent which is fine.
                    emit_value(prefix + "_" + child["cname"], child["type"])
                lines.append("        fputc('}', stdout);")
                lines.append("    }")
            else:
                lines.append("    fputc('{', stdout);")
                inner_first = True
                for child in typ["fields"]:
                    if not inner_first:
                        lines.append("    fputc(',', stdout);")
                    inner_first = False
                    lines.append(
                        '    fputs("\\"%s\\":", stdout);' % c_escape(child["key"])
                    )
                    emit_value(prefix + "_" + child["cname"], child["type"])
                lines.append("    fputc('}', stdout);")
        else:
            fail("dump kind " + kind)

    for field in fields:
        emit_key(field["key"])
        emit_value(field["cname"], field["type"])

    lines.append("    fputc('}', stdout);")
    lines.append("}")
    lines.append("")
    lines.append("int main(void)")
    lines.append("{")
    lines.append("    int32_t id;")
    lines.append("    int32_t count;")
    lines.append("    count = tr_projectile_defaults_count();")
    lines.append("    for (id = 0; id < count; id++) {")
    lines.append("        emit_row(id);")
    lines.append("        fputc('\\n', stdout);")
    lines.append("    }")
    lines.append("    return 0;")
    lines.append("}")
    lines.append("")
    DUMP_C_PATH.parent.mkdir(parents=True, exist_ok=True)
    DUMP_C_PATH.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    rows, sha, text = load_dump(DUMP_PATH)
    check_manifest(sha, len(rows))
    fields = schema_for_rows(rows)
    f32_json = collect_f32_json(text)
    if not f32_json:
        fail("no f32 values in dump")
    strings = StringTable()
    cols = build_columns(rows, fields, strings)
    write_header(sha, len(rows), fields, f32_json)
    write_source(sha, len(rows), fields, cols, strings, f32_json)
    write_dump_c(fields)
    hdr_bytes = HDR_PATH.stat().st_size
    src_bytes = SRC_PATH.stat().st_size
    sys.stdout.write(
        "PASS gen_projectile_defaults rows=%d sha256=%s hdr=%d src=%d fields=%d skipped=%d\n"
        % (len(rows), sha, hdr_bytes, src_bytes, len(fields), len(SKIPPED))
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
