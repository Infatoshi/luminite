#!/usr/bin/env python3
"""Generate hellstone main_static C table from the oracle dump.

Source of truth: out/cs/tables/dump_world/main_static.jsonl
Producer: LuminiteDumpWorld.DumpMainStatic. Do not hand-edit the emitted C.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

SKIPPED: dict[str, str] = {}

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/main_static.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/manifest.json")
DEFAULT_HEADER = Path("include/terraria/tables/main_static.h")
DEFAULT_SOURCE = Path("src/tables/main_static.c")
DEFAULT_DUMP_C = Path("tests/tables_main_static_dump.c")

KIND_BOOL = 1
KIND_F32 = 2
KIND_ANIM = 3

FIELD_ORIGIN = {
    "count": "Main.<name>.Length for public static rank-1 arrays whose length matches an ID count",
    "name": "FieldInfo.Name on typeof(Main) public static fields",
    "values": "TokenFromValue of the Main array contents (bool, f32 bits, or DrawAnimationVertical)",
}

ANIM_KEYS = (
    "class",
    "frame",
    "frame_count",
    "frame_counter",
    "not_actually_animating",
    "ping_pong",
    "ticks_per_frame",
)


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_main_static: " + msg)


def is_float_token(value: object) -> bool:
    if not isinstance(value, dict):
        return False
    keys = set(value.keys())
    return keys <= {"bits", "value"} and "bits" in keys and "value" in keys


def bits_width(bits: str) -> int:
    s = bits.strip().lower()
    if s.startswith("0x"):
        s = s[2:]
    if len(s) == 8:
        return 32
    if len(s) == 16:
        return 64
    fail("float bits must be 8 or 16 hex digits, got " + bits)


def parse_bits(bits: str) -> int:
    s = bits.strip().lower()
    if s.startswith("0x"):
        s = s[2:]
    try:
        return int(s, 16)
    except ValueError:
        fail("invalid float bits " + bits)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def load_rows(path: Path) -> list[dict]:
    rows: list[dict] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, 1):
            if line.strip() == "":
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError as e:
                fail("dump line %d: %s" % (line_no, e))
            if not isinstance(row, dict):
                fail("dump line %d is not an object" % line_no)
            rows.append(row)
    if not rows:
        fail("dump is empty")
    return rows


def python_kind(v: object) -> str:
    if v is None:
        return "null"
    if isinstance(v, bool):
        return "bool"
    if isinstance(v, int):
        return "int"
    if isinstance(v, str):
        return "str"
    if isinstance(v, list):
        return "list"
    if is_float_token(v):
        return "float"
    if isinstance(v, dict):
        return "obj"
    return type(v).__name__


def classify_values(name: str, values: list, expected_count: int) -> dict:
    if len(values) != expected_count:
        fail("row %s values length %d != count %d" % (name, len(values), expected_count))
    types = {python_kind(v) for v in values}
    if types == {"bool"}:
        return {"kind": KIND_BOOL, "kind_name": "bool", "bools": [1 if v else 0 for v in values]}
    if types == {"float"}:
        widths = {bits_width(v["bits"]) for v in values}
        if widths != {32}:
            fail("row %s float width %s is not f32; add to SKIPPED with a reason" % (name, widths))
        return {
            "kind": KIND_F32,
            "kind_name": "f32",
            "bits": [parse_bits(v["bits"]) for v in values],
            "orig": values,
        }
    if types <= {"null", "obj"} and "obj" in types:
        objs = []
        idx = []
        intern: dict[str, int] = {}
        for v in values:
            if v is None:
                idx.append(-1)
                continue
            if not isinstance(v, dict):
                fail("row %s mixed non-object with null" % name)
            keys = tuple(sorted(v.keys()))
            if keys != ANIM_KEYS:
                fail(
                    "row %s object keys %s are not DrawAnimationVertical; add to SKIPPED with a reason"
                    % (name, keys)
                )
            if not isinstance(v["class"], str):
                fail("row %s.class is not a string" % name)
            for ik in ("frame", "frame_count", "frame_counter", "ticks_per_frame"):
                if type(v[ik]) is not int:
                    fail("row %s.%s is not int" % (name, ik))
            for bk in ("not_actually_animating", "ping_pong"):
                if type(v[bk]) is not bool:
                    fail("row %s.%s is not bool" % (name, bk))
            sig = json.dumps(v, sort_keys=True, separators=(",", ":"))
            if sig not in intern:
                intern[sig] = len(objs)
                objs.append(v)
            idx.append(intern[sig])
        return {
            "kind": KIND_ANIM,
            "kind_name": "anim",
            "idx": idx,
            "uniq": objs,
        }
    fail(
        "row %s values have unrepresentable types %s; add to SKIPPED with a reason"
        % (name, sorted(types))
    )


def intern_strings(names: list[str], anims: list[dict]) -> tuple[list[str], dict[str, int]]:
    order: list[str] = []
    idx: dict[str, int] = {}

    def add(s: str) -> None:
        if s not in idx:
            idx[s] = len(order)
            order.append(s)

    for s in names:
        add(s)
    for obj in anims:
        add(obj["class"])
    return order, idx


def build_string_blob(strings: list[str]) -> tuple[bytes, list[int]]:
    blob = bytearray()
    offs: list[int] = []
    if not strings:
        blob.append(0)
        return bytes(blob), [0]
    for s in strings:
        offs.append(len(blob))
        encoded = s.encode("utf-8")
        if b"\x00" in encoded:
            fail("string contains NUL")
        blob.extend(encoded)
        blob.append(0)
    return bytes(blob), offs


def c_escape_bytes(data: bytes) -> list[str]:
    lines: list[str] = []
    i = 0
    n = len(data)
    while i < n:
        chunk = bytearray()
        while i < n:
            b = data[i]
            i += 1
            if b == 0:
                break
            if b in (0x22, 0x5C):
                chunk.extend(b"\\" + bytes([b]))
            elif 32 <= b <= 126 and b != 0x3F:
                chunk.append(b)
            else:
                chunk.extend(("\\x%02x" % b).encode("ascii"))
        lines.append('    "%s\\0"' % chunk.decode("ascii"))
    if not lines:
        lines.append('    "\\0"')
    return lines


def emit_array(ctype: str, name: str, values: list[int], per_line: int) -> str:
    if not values:
        return "static const %s %s[1] = {0};\n" % (ctype, name)
    parts = ["static const %s %s[%d] = {\n" % (ctype, name, len(values))]
    i = 0
    n = len(values)
    while i < n:
        chunk = values[i : i + per_line]
        parts.append("    " + ",".join(str(int(v)) for v in chunk) + ",\n")
        i += per_line
    parts.append("};\n")
    return "".join(parts)


def write_if_changed(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_text(encoding="utf-8") == text:
        return
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


def values_equal(expected: object, actual: object) -> bool:
    if is_float_token(expected) or is_float_token(actual):
        if not is_float_token(expected) or not is_float_token(actual):
            return False
        return str(expected["bits"]).lower() == str(actual["bits"]).lower()
    if expected is None or actual is None:
        return expected is actual
    if type(expected) is not type(actual):
        return False
    if isinstance(expected, bool):
        return expected is actual
    if isinstance(expected, (int, str)):
        return expected == actual
    if isinstance(expected, list):
        if len(expected) != len(actual):
            return False
        return all(values_equal(a, b) for a, b in zip(expected, actual))
    if isinstance(expected, dict):
        if sorted(expected.keys()) != sorted(actual.keys()):
            return False
        return all(values_equal(expected[k], actual[k]) for k in expected)
    return False


def reconstruct_values(spec: dict) -> list:
    if spec["kind"] == KIND_BOOL:
        return [bool(x) for x in spec["bools"]]
    if spec["kind"] == KIND_F32:
        return list(spec["orig"])
    if spec["kind"] == KIND_ANIM:
        out = []
        for ix in spec["idx"]:
            if ix < 0:
                out.append(None)
            else:
                out.append(spec["uniq"][ix])
        return out
    fail("reconstruct kind")


def emit_header(n: int, digest: str) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit.\n")
    lines.append(" * dump sha256 %s\n" % digest)
    lines.append(" * rows %d\n" % n)
    lines.append(" *\n")
    lines.append(" * Field origins (LuminiteDumpWorld.DumpMainStatic):\n")
    for k in ("count", "name", "values"):
        if k in SKIPPED:
            lines.append(" *   %s SKIPPED: %s\n" % (k, SKIPPED[k]))
        else:
            lines.append(" *   %s <- %s\n" % (k, FIELD_ORIGIN[k]))
    lines.append(" */\n")
    lines.append("#ifndef TERRARIA_TABLES_MAIN_STATIC_H\n")
    lines.append("#define TERRARIA_TABLES_MAIN_STATIC_H\n\n")
    lines.append("#include <stdint.h>\n\n")
    lines.append("enum { TR_MAIN_STATIC_COUNT = %d };\n\n" % n)
    lines.append('#define TR_MAIN_STATIC_DUMP_SHA256 "%s"\n\n' % digest)
    lines.append("enum {\n")
    lines.append("    TR_MAIN_STATIC_KIND_BOOL = %d,\n" % KIND_BOOL)
    lines.append("    TR_MAIN_STATIC_KIND_F32 = %d,\n" % KIND_F32)
    lines.append("    TR_MAIN_STATIC_KIND_ANIM = %d\n" % KIND_ANIM)
    lines.append("};\n\n")
    lines.append("int tr_main_static_count(void);\n")
    lines.append("const char *tr_main_static_dump_sha256(void);\n")
    lines.append("int tr_main_static_row_ok(int row);\n")
    lines.append("int32_t tr_main_static_values_count(int row);\n")
    lines.append("const char *tr_main_static_name(int row);\n")
    lines.append("int tr_main_static_kind(int row);\n")
    lines.append("int tr_main_static_find(const char *name);\n")
    lines.append("int tr_main_static_bool_at(int row, int i);\n")
    lines.append("uint32_t tr_main_static_f32_bits_at(int row, int i);\n")
    lines.append("int tr_main_static_anim_is_null(int row, int i);\n")
    lines.append("const char *tr_main_static_anim_class(int row, int i);\n")
    lines.append("int32_t tr_main_static_anim_frame(int row, int i);\n")
    lines.append("int32_t tr_main_static_anim_frame_count(int row, int i);\n")
    lines.append("int32_t tr_main_static_anim_frame_counter(int row, int i);\n")
    lines.append("int tr_main_static_anim_not_actually_animating(int row, int i);\n")
    lines.append("int tr_main_static_anim_ping_pong(int row, int i);\n")
    lines.append("int32_t tr_main_static_anim_ticks_per_frame(int row, int i);\n")
    lines.append("\n#endif\n")
    return "".join(lines)


def emit_source(
    n: int,
    rows: list[dict],
    specs: list[dict],
    str_idx: dict[str, int],
    str_blob: bytes,
    str_off: list[int],
    all_anims: list[dict],
) -> str:
    name_ids = [str_idx[r["name"]] for r in rows]
    counts = [int(r["count"]) for r in rows]
    kinds = [s["kind"] for s in specs]
    offs = []
    bool_pool: list[int] = []
    f32_pool: list[int] = []
    anim_idx_pool: list[int] = []
    for spec in specs:
        if spec["kind"] == KIND_BOOL:
            offs.append(len(bool_pool))
            bool_pool.extend(spec["bools"])
        elif spec["kind"] == KIND_F32:
            offs.append(len(f32_pool))
            f32_pool.extend(spec["bits"])
        elif spec["kind"] == KIND_ANIM:
            offs.append(len(anim_idx_pool))
            anim_idx_pool.extend(spec["idx"])
        else:
            fail("source kind")

    anim_class = [str_idx[o["class"]] for o in all_anims]
    anim_frame = [int(o["frame"]) for o in all_anims]
    anim_frame_count = [int(o["frame_count"]) for o in all_anims]
    anim_frame_counter = [int(o["frame_counter"]) for o in all_anims]
    anim_not_anim = [1 if o["not_actually_animating"] else 0 for o in all_anims]
    anim_ping = [1 if o["ping_pong"] else 0 for o in all_anims]
    anim_ticks = [int(o["ticks_per_frame"]) for o in all_anims]

    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/main_static.h"\n\n')
    lines.append("#include <stddef.h>\n")
    lines.append("#include <stdint.h>\n")
    lines.append("#include <string.h>\n\n")
    lines.append(emit_array("uint8_t", "k_str", list(str_blob), 16))
    lines.append("\n")
    lines.append(emit_array("uint32_t", "k_str_off", str_off, 16))
    lines.append("\n")
    lines.append(emit_array("uint32_t", "k_name_id", name_ids, 16))
    lines.append(emit_array("int32_t", "k_count", counts, 16))
    lines.append(emit_array("uint8_t", "k_kind", kinds, 16))
    lines.append(emit_array("uint32_t", "k_off", offs, 16))
    lines.append("\n")
    lines.append(emit_array("uint8_t", "k_bool", bool_pool, 32))
    lines.append(emit_array("uint32_t", "k_f32_bits", f32_pool, 8))
    lines.append(emit_array("int16_t", "k_anim_idx", anim_idx_pool, 16))
    lines.append("\n")
    lines.append(emit_array("uint32_t", "k_anim_class_id", anim_class, 16))
    lines.append(emit_array("int32_t", "k_anim_frame", anim_frame, 16))
    lines.append(emit_array("int32_t", "k_anim_frame_count", anim_frame_count, 16))
    lines.append(emit_array("int32_t", "k_anim_frame_counter", anim_frame_counter, 16))
    lines.append(emit_array("uint8_t", "k_anim_not_animating", anim_not_anim, 32))
    lines.append(emit_array("uint8_t", "k_anim_ping_pong", anim_ping, 32))
    lines.append(emit_array("int32_t", "k_anim_ticks", anim_ticks, 8))
    lines.append("\n")
    lines.append("int tr_main_static_count(void)\n")
    lines.append("{\n")
    lines.append("    return TR_MAIN_STATIC_COUNT;\n")
    lines.append("}\n\n")
    lines.append("const char *tr_main_static_dump_sha256(void)\n")
    lines.append("{\n")
    lines.append("    return TR_MAIN_STATIC_DUMP_SHA256;\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_row_ok(int row)\n")
    lines.append("{\n")
    lines.append("    return row >= 0 && row < TR_MAIN_STATIC_COUNT;\n")
    lines.append("}\n\n")
    lines.append("int32_t tr_main_static_values_count(int row)\n")
    lines.append("{\n")
    lines.append("    if (!tr_main_static_row_ok(row))\n")
    lines.append("        return 0;\n")
    lines.append("    return k_count[row];\n")
    lines.append("}\n\n")
    lines.append("const char *tr_main_static_name(int row)\n")
    lines.append("{\n")
    lines.append("    if (!tr_main_static_row_ok(row))\n")
    lines.append("        return NULL;\n")
    lines.append("    return (const char *)k_str + k_str_off[k_name_id[row]];\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_kind(int row)\n")
    lines.append("{\n")
    lines.append("    if (!tr_main_static_row_ok(row))\n")
    lines.append("        return 0;\n")
    lines.append("    return (int)k_kind[row];\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_find(const char *name)\n")
    lines.append("{\n")
    lines.append("    int i;\n\n")
    lines.append("    if (name == NULL)\n")
    lines.append("        return -1;\n")
    lines.append("    for (i = 0; i < TR_MAIN_STATIC_COUNT; i++) {\n")
    lines.append("        if (strcmp((const char *)k_str + k_str_off[k_name_id[i]], name) == 0)\n")
    lines.append("            return i;\n")
    lines.append("    }\n")
    lines.append("    return -1;\n")
    lines.append("}\n\n")
    lines.append("static int slot_ok(int row, int i)\n")
    lines.append("{\n")
    lines.append("    if (!tr_main_static_row_ok(row) || i < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return i < k_count[row];\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_bool_at(int row, int i)\n")
    lines.append("{\n")
    lines.append("    if (!slot_ok(row, i))\n")
    lines.append("        return 0;\n")
    lines.append("    if (k_kind[row] != TR_MAIN_STATIC_KIND_BOOL)\n")
    lines.append("        return 0;\n")
    lines.append("    return (int)k_bool[k_off[row] + (uint32_t)i];\n")
    lines.append("}\n\n")
    lines.append("uint32_t tr_main_static_f32_bits_at(int row, int i)\n")
    lines.append("{\n")
    lines.append("    if (!slot_ok(row, i))\n")
    lines.append("        return 0;\n")
    lines.append("    if (k_kind[row] != TR_MAIN_STATIC_KIND_F32)\n")
    lines.append("        return 0;\n")
    lines.append("    return k_f32_bits[k_off[row] + (uint32_t)i];\n")
    lines.append("}\n\n")
    lines.append("static int anim_index(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int16_t ix;\n\n")
    lines.append("    if (!slot_ok(row, i))\n")
    lines.append("        return -1;\n")
    lines.append("    if (k_kind[row] != TR_MAIN_STATIC_KIND_ANIM)\n")
    lines.append("        return -1;\n")
    lines.append("    ix = k_anim_idx[k_off[row] + (uint32_t)i];\n")
    lines.append("    return (int)ix;\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_anim_is_null(int row, int i)\n")
    lines.append("{\n")
    lines.append("    if (!slot_ok(row, i))\n")
    lines.append("        return 1;\n")
    lines.append("    if (k_kind[row] != TR_MAIN_STATIC_KIND_ANIM)\n")
    lines.append("        return 1;\n")
    lines.append("    return anim_index(row, i) < 0 ? 1 : 0;\n")
    lines.append("}\n\n")
    lines.append("const char *tr_main_static_anim_class(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return NULL;\n")
    lines.append("    return (const char *)k_str + k_str_off[k_anim_class_id[ix]];\n")
    lines.append("}\n\n")
    lines.append("int32_t tr_main_static_anim_frame(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return k_anim_frame[ix];\n")
    lines.append("}\n\n")
    lines.append("int32_t tr_main_static_anim_frame_count(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return k_anim_frame_count[ix];\n")
    lines.append("}\n\n")
    lines.append("int32_t tr_main_static_anim_frame_counter(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return k_anim_frame_counter[ix];\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_anim_not_actually_animating(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return (int)k_anim_not_animating[ix];\n")
    lines.append("}\n\n")
    lines.append("int tr_main_static_anim_ping_pong(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return (int)k_anim_ping_pong[ix];\n")
    lines.append("}\n\n")
    lines.append("int32_t tr_main_static_anim_ticks_per_frame(int row, int i)\n")
    lines.append("{\n")
    lines.append("    int ix = anim_index(row, i);\n\n")
    lines.append("    if (ix < 0)\n")
    lines.append("        return 0;\n")
    lines.append("    return k_anim_ticks[ix];\n")
    lines.append("}\n\n")
    lines.append(
        '_Static_assert(TR_MAIN_STATIC_COUNT == %d, "TR_MAIN_STATIC_COUNT");\n' % n
    )
    return "".join(lines)


def emit_dump_c() -> str:
    return r'''/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit. */
#include "terraria/tables/main_static.h"

#include <inttypes.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void json_string(const char *s)
{
    const unsigned char *p;

    putchar('"');
    if (s == NULL) {
        putchar('"');
        return;
    }
    for (p = (const unsigned char *)s; *p != 0; p++) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') {
            putchar('\\');
            putchar((char)c);
        } else if (c == '\n') {
            fputs("\\n", stdout);
        } else if (c == '\r') {
            fputs("\\r", stdout);
        } else if (c == '\t') {
            fputs("\\t", stdout);
        } else if (c < 0x20) {
            printf("\\u%04x", (unsigned)c);
        } else {
            putchar((char)c);
        }
    }
    putchar('"');
}

static void json_bool(int v)
{
    fputs(v ? "true" : "false", stdout);
}

static void json_i32(int32_t v)
{
    printf("%" PRId32, v);
}

static void print_f32_obj(uint32_t bits)
{
    float f;
    char buf[32];
    int prec;

    memcpy(&f, &bits, sizeof(f));
    printf("{\"bits\":\"%08x\",\"value\":", (unsigned)bits);
    for (prec = 1; prec <= 9; prec++) {
        float g;
        uint32_t gb;
        int n = snprintf(buf, sizeof(buf), "%.*g", prec, (double)f);
        if (n < 0 || n >= (int)sizeof(buf))
            continue;
        g = strtof(buf, NULL);
        memcpy(&gb, &g, sizeof(gb));
        if (gb == bits) {
            fputs(buf, stdout);
            putchar('}');
            return;
        }
    }
    snprintf(buf, sizeof(buf), "%.9g", (double)f);
    fputs(buf, stdout);
    putchar('}');
}

static void print_anim(int row, int i)
{
    fputs("{\"class\":", stdout);
    json_string(tr_main_static_anim_class(row, i));
    fputs(",\"frame\":", stdout);
    json_i32(tr_main_static_anim_frame(row, i));
    fputs(",\"frame_count\":", stdout);
    json_i32(tr_main_static_anim_frame_count(row, i));
    fputs(",\"frame_counter\":", stdout);
    json_i32(tr_main_static_anim_frame_counter(row, i));
    fputs(",\"not_actually_animating\":", stdout);
    json_bool(tr_main_static_anim_not_actually_animating(row, i));
    fputs(",\"ping_pong\":", stdout);
    json_bool(tr_main_static_anim_ping_pong(row, i));
    fputs(",\"ticks_per_frame\":", stdout);
    json_i32(tr_main_static_anim_ticks_per_frame(row, i));
    putchar('}');
}

static void print_row(int row)
{
    int i;
    int n;
    int kind;

    putchar('{');
    fputs("\"count\":", stdout);
    json_i32(tr_main_static_values_count(row));
    fputs(",\"name\":", stdout);
    json_string(tr_main_static_name(row));
    fputs(",\"values\":[", stdout);
    n = tr_main_static_values_count(row);
    kind = tr_main_static_kind(row);
    for (i = 0; i < n; i++) {
        if (i > 0)
            putchar(',');
        if (kind == TR_MAIN_STATIC_KIND_BOOL) {
            json_bool(tr_main_static_bool_at(row, i));
        } else if (kind == TR_MAIN_STATIC_KIND_F32) {
            print_f32_obj(tr_main_static_f32_bits_at(row, i));
        } else if (kind == TR_MAIN_STATIC_KIND_ANIM) {
            if (tr_main_static_anim_is_null(row, i))
                fputs("null", stdout);
            else
                print_anim(row, i);
        } else {
            fprintf(stderr, "FAIL tables_main_static_dump unknown kind %d row %d\n", kind, row);
            exit(1);
        }
    }
    fputs("]}", stdout);
}

int main(void)
{
    int n;
    int i;

    setlocale(LC_NUMERIC, "C");
    n = tr_main_static_count();
    if (n != TR_MAIN_STATIC_COUNT || n < 0) {
        fprintf(stderr, "FAIL tables_main_static_dump count=%d\n", n);
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (!tr_main_static_row_ok(i)) {
            fprintf(stderr, "FAIL tables_main_static_dump row_ok %d\n", i);
            return 1;
        }
        print_row(i);
        putchar('\n');
    }
    if (fflush(stdout) != 0)
        return 1;
    return 0;
}
'''


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description="Generate C main_static table from oracle dump")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    p.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    p.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    p.add_argument("--dump-c", type=Path, default=DEFAULT_DUMP_C)
    args = p.parse_args(argv)

    if not args.dump.is_file():
        fail("dump missing: " + str(args.dump))
    if not args.manifest.is_file():
        fail("manifest missing: " + str(args.manifest))

    digest = sha256_file(args.dump)
    rows = load_rows(args.dump)
    n = len(rows)

    man = json.loads(args.manifest.read_text(encoding="utf-8"))
    try:
        info = man["tables"]["main_static"]
    except (KeyError, TypeError):
        fail("manifest has no tables.main_static")
    if int(info["rows"]) != n:
        fail("row count dump=%d manifest=%s" % (n, info["rows"]))
    if str(info["sha256"]) != digest:
        fail("sha256 dump=%s manifest=%s" % (digest, info["sha256"]))

    key_order = list(rows[0].keys())
    if key_order != sorted(key_order):
        fail("dump keys are not sorted: " + ",".join(key_order))
    if key_order != ["count", "name", "values"]:
        missing = [k for k in key_order if k not in ("count", "name", "values")]
        for k in missing:
            if k not in SKIPPED:
                fail(
                    "field %s is unrepresented; add to SKIPPED with a reason" % k
                )
        for k in SKIPPED:
            if k not in key_order:
                fail("SKIPPED field %s is not in the dump" % k)
    for i, row in enumerate(rows):
        if list(row.keys()) != key_order:
            fail("row %d key order differs" % i)
        if not isinstance(row["name"], str):
            fail("row %d name is not a string" % i)
        if type(row["count"]) is not int:
            fail("row %d count is not int" % i)
        if not isinstance(row["values"], list):
            fail("row %d values is not a list" % i)

    specs = []
    all_anims: list[dict] = []
    anim_intern: dict[str, int] = {}
    for row in rows:
        spec = classify_values(row["name"], row["values"], int(row["count"]))
        if spec["kind"] == KIND_ANIM:
            remapped = []
            for local_ix in spec["idx"]:
                if local_ix < 0:
                    remapped.append(-1)
                    continue
                obj = spec["uniq"][local_ix]
                sig = json.dumps(obj, sort_keys=True, separators=(",", ":"))
                if sig not in anim_intern:
                    anim_intern[sig] = len(all_anims)
                    all_anims.append(obj)
                remapped.append(anim_intern[sig])
            spec = dict(spec)
            spec["idx"] = remapped
        specs.append(spec)
        got_vals = reconstruct_values(spec if spec["kind"] != KIND_ANIM else {
            "kind": KIND_ANIM,
            "idx": spec["idx"],
            "uniq": all_anims,
        } if spec["kind"] == KIND_ANIM else spec)
        # reconstruct_values for ANIM uses spec uniq; after remap use all_anims
        if spec["kind"] == KIND_ANIM:
            got_vals = []
            for ix in spec["idx"]:
                got_vals.append(None if ix < 0 else all_anims[ix])
        if not values_equal(row["values"], got_vals):
            fail("generator reconstruct mismatch row=%s key=values" % row["name"])
        got_row = {
            "count": int(row["count"]),
            "name": row["name"],
            "values": got_vals,
        }
        for k in key_order:
            if k in SKIPPED:
                continue
            if not values_equal(row[k], got_row[k]):
                fail(
                    "generator reconstruct mismatch row=%s key=%s"
                    % (row["name"], k)
                )

    names = [r["name"] for r in rows]
    strings, str_idx = intern_strings(names, all_anims)
    str_blob, str_off = build_string_blob(strings)

    header = emit_header(n, digest)
    source = emit_source(n, rows, specs, str_idx, str_blob, str_off, all_anims)
    dump_c = emit_dump_c()
    write_if_changed(args.header, header)
    write_if_changed(args.source, source)
    write_if_changed(args.dump_c, dump_c)
    print(
        "PASS gen_main_static rows=%d sha256=%s header=%s source=%s dump_c=%s"
        % (n, digest, args.header, args.source, args.dump_c)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
