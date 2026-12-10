#!/usr/bin/env python3
"""Generate compact C tables from the NPC SetDefaults dump.

Reads the oracle JSONL dump and writes:
  hellstone/include/terraria/tables/npc_defaults.h
  hellstone/src/tables/npc_defaults.c
  hellstone/tests/tables_npc_defaults_dump.c

No dump value is typed by hand. Unknown dump shapes fail closed.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

# Dump keys the generator cannot represent. The check fails if the dump has a
# field that is neither emitted nor listed here. SoundStyle asset caches are
# omitted by the C# dumper and never appear as dump keys.
SKIPPED = []

ID_MIN = -65
ID_MAX = 687
ROW_COUNT = ID_MAX - ID_MIN + 1  # 753
INDEX_BIAS = -ID_MIN  # 65
NPC_TABLE_NAME = "npc_defaults"

SOUND_KEYS = (
    "identifier",
    "is_looped",
    "limits_are_per_variant",
    "max_instances",
    "pause_behavior",
    "pitch",
    "pitch_variance",
    "play_only_if_focused",
    "reroll_attempts",
    "sound_limit_behavior",
    "sound_path",
    "type",
    "variants",
    "variants_weights",
    "volume",
)
COLOR_KEYS = ("a", "b", "g", "packed", "r")
RECT_KEYS = ("height", "width", "x", "y")
VEC2_KEYS = ("x", "y")
F32_KEYS = {"bits", "value"}


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_npc_defaults: " + msg)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def is_f32(v: object) -> bool:
    return isinstance(v, dict) and set(v.keys()) == F32_KEYS and isinstance(v.get("bits"), str) and len(v["bits"]) == 8


def is_f64(v: object) -> bool:
    return isinstance(v, dict) and set(v.keys()) == F32_KEYS and isinstance(v.get("bits"), str) and len(v["bits"]) == 16


def bits_u32(v: dict) -> int:
    return int(v["bits"], 16)


def bits_u64(v: dict) -> int:
    return int(v["bits"], 16)


def c_ident(key: str) -> str:
    m = re.fullmatch(r"<(.+)>k__BackingField", key)
    if m:
        key = m.group(1)
    ident = re.sub(r"[^A-Za-z0-9_]", "_", key)
    if not ident or ident[0].isdigit():
        ident = "f_" + ident
    return ident


def c_escape(s: str) -> str:
    out = []
    for ch in s:
        o = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "?":
            out.append("\\?")
        elif o < 32 or o > 126:
            out.append("\\x%02x" % o)
        else:
            out.append(ch)
    return "".join(out)


class StringTab:
    def __init__(self) -> None:
        self.buf = bytearray(b"\0")
        self.off = {"": 0}

    def add(self, s: str | None) -> int | None:
        if s is None:
            return None
        if s in self.off:
            return self.off[s]
        off = len(self.buf)
        self.buf += s.encode("utf-8") + b"\0"
        self.off[s] = off
        return off

    def emit(self, lines: list[str], name: str) -> None:
        buf = bytes(self.buf)
        lines.append("static const char %s[%d] = {" % (name, len(buf)))
        row = "    "
        for i, b in enumerate(buf):
            tok = "%d" % b
            if i + 1 != len(buf):
                tok += ","
            if len(row) + len(tok) + 1 > 100:
                lines.append(row)
                row = "    " + tok
            else:
                if row != "    ":
                    row += " "
                row += tok
        if row.strip():
            lines.append(row)
        lines.append("};")
        lines.append("")


def intern_list(seqs: list[tuple]) -> tuple[list, list[int], list[int]]:
    """Return (pool, offset_per_row, count_per_row) for hashable sequences."""
    pool: list = []
    seen: dict[tuple, tuple[int, int]] = {}
    offs: list[int] = []
    counts: list[int] = []
    for seq in seqs:
        if seq not in seen:
            seen[seq] = (len(pool), len(seq))
            pool.extend(seq)
        off, cnt = seen[seq]
        offs.append(off)
        counts.append(cnt)
    return pool, offs, counts


def intern_unique(values: list) -> tuple[list, list[int]]:
    uniq: list = []
    idx_of: dict = {}
    idxs: list[int] = []
    for v in values:
        if v not in idx_of:
            idx_of[v] = len(uniq)
            uniq.append(v)
        idxs.append(idx_of[v])
    return uniq, idxs


def int_store_type(vals: list[int]) -> str:
    mn = min(vals)
    mx = max(vals)
    if 0 <= mn and mx <= 255:
        return "uint8_t"
    if -128 <= mn and mx <= 127:
        return "int8_t"
    if 0 <= mn and mx <= 65535:
        return "uint16_t"
    if -32768 <= mn and mx <= 32767:
        return "int16_t"
    if 0 <= mn and mx <= 4294967295:
        return "uint32_t"
    if -2147483648 <= mn and mx <= 2147483647:
        return "int32_t"
    return "int64_t"


def index_ctype(nuniq: int) -> str:
    if nuniq <= 256:
        return "uint8_t"
    if nuniq <= 65536:
        return "uint16_t"
    fail("too many unique values: %d" % nuniq)
    return "uint32_t"


def fmt_c_int(ctype: str, x: int) -> str:
    v = int(x)
    if ctype.startswith("uint"):
        return "%du" % v
    return str(v)


def emit_numbers(lines: list[str], ctype: str, name: str, items: list, fmt) -> None:
    n = len(items)
    lines.append("static const %s %s[%d] = {" % (ctype, name, n))
    buf = "    "
    for i, item in enumerate(items):
        tok = fmt(item)
        if i + 1 != n:
            tok += ","
        if len(buf) + len(tok) + 1 > 100:
            lines.append(buf)
            buf = "    " + tok
        else:
            if buf != "    ":
                buf += " "
            buf += tok
    if buf.strip():
        lines.append(buf)
    lines.append("};")
    lines.append("")


def load_dump(path: Path) -> tuple[list[dict], dict[str, str], dict[str, str]]:
    raw = path.read_text(encoding="utf-8")
    f32_tok: dict[str, str] = {}
    f64_tok: dict[str, str] = {}
    pat = re.compile(r'\{"bits":"([0-9a-f]+)","value":([^}]+)\}')
    for m in pat.finditer(raw):
        bits, tok = m.group(1), m.group(2)
        table = f32_tok if len(bits) == 8 else f64_tok
        if bits in table and table[bits] != tok:
            fail("conflicting dump value for bits %s: %s vs %s" % (bits, table[bits], tok))
        table[bits] = tok
    rows = []
    for line_no, line in enumerate(raw.splitlines(), 1):
        if not line:
            fail("empty dump line %d" % line_no)
        rows.append(json.loads(line))
    return rows, f32_tok, f64_tok


def load_manifest(path: Path, dump_path: Path, dump_sha: str, nrows: int) -> None:
    man = json.loads(path.read_text(encoding="utf-8"))
    tables = man.get("tables")
    if not isinstance(tables, list):
        fail("manifest missing tables")
    found = None
    for t in tables:
        if t.get("name") == NPC_TABLE_NAME:
            found = t
            break
    if found is None:
        fail("manifest missing npc_defaults")
    if int(found["rows"]) != nrows:
        fail("manifest rows %s != %d" % (found["rows"], nrows))
    if found["sha256"] != dump_sha:
        fail("manifest sha256 mismatch")
    # Path in manifest is absolute and may differ; hash is the identity.


def classify_top(v: object) -> str:
    if v is None:
        return "null"
    if isinstance(v, bool):
        return "bool"
    if isinstance(v, int):
        return "int"
    if isinstance(v, str):
        return "str"
    if is_f32(v):
        return "f32"
    if is_f64(v):
        return "f64"
    if isinstance(v, list):
        return "list"
    if isinstance(v, dict):
        keys = tuple(v.keys())
        if keys == SOUND_KEYS:
            return "sound"
        if keys == COLOR_KEYS:
            return "color"
        if keys == RECT_KEYS:
            return "rect"
        if keys == VEC2_KEYS and is_f32(v["x"]) and is_f32(v["y"]):
            return "vec2"
        if keys == ("value",) and is_f32(v["value"]):
            return "multf32"
        if keys == ("clr_type",):
            return "globals"
        if keys == ("clr_type", "context"):
            return "entity_source"
        fail("unsupported object keys %s" % (keys,))
    fail("unsupported value type %s" % type(v).__name__)
    return "?"


def merge_kind(a: str, b: str) -> str:
    if a == b:
        return a
    if a == "null":
        return b + "?"
    if b == "null":
        return a if a.endswith("?") else a + "?"
    if a.endswith("?") and a[:-1] == b:
        return a
    if b.endswith("?") and b[:-1] == a:
        return b
    fail("kind conflict %s vs %s" % (a, b))
    return a


def freeze_f32(v: dict) -> int:
    return bits_u32(v)


def freeze_sound(v: dict | None) -> object:
    if v is None:
        return None
    var = v["variants"]
    wts = v["variants_weights"]
    return (
        v["identifier"],
        bool(v["is_looped"]),
        bool(v["limits_are_per_variant"]),
        int(v["max_instances"]),
        int(v["pause_behavior"]),
        freeze_f32(v["pitch"]),
        freeze_f32(v["pitch_variance"]),
        bool(v["play_only_if_focused"]),
        int(v["reroll_attempts"]),
        int(v["sound_limit_behavior"]),
        v["sound_path"],
        int(v["type"]),
        None if var is None else tuple(int(x) for x in var),
        None if wts is None else tuple(freeze_f32(x) for x in wts),
        freeze_f32(v["volume"]),
    )


def freeze_color(v: dict) -> tuple:
    return (int(v["a"]), int(v["b"]), int(v["g"]), int(v["packed"]), int(v["r"]))


def freeze_rect(v: dict) -> tuple:
    return (int(v["height"]), int(v["width"]), int(v["x"]), int(v["y"]))


def freeze_vec2(v: dict) -> tuple:
    return (freeze_f32(v["x"]), freeze_f32(v["y"]))


class Gen:
    def __init__(self, rows: list[dict], f32_tok: dict[str, str], f64_tok: dict[str, str], dump_sha: str) -> None:
        self.rows = rows
        self.f32_tok = f32_tok
        self.f64_tok = f64_tok
        self.dump_sha = dump_sha
        self.n = len(rows)
        self.ids = [int(r["id"]) for r in rows]
        self.keys = list(rows[0].keys())
        self.kinds: dict[str, str] = {}
        self.strtab = StringTab()
        self.hdr: list[str] = []
        self.src: list[str] = []
        self.dumpc: list[str] = []
        self.accessor_decls: list[str] = []
        self.accessor_defs: list[str] = []
        self.print_stmts: list[str] = []
        self.f32_bits_used: set[int] = set()
        self.f64_bits_used: set[int] = set()

    def note_f32(self, bits: int) -> None:
        self.f32_bits_used.add(bits)
        hx = "%08x" % bits
        if hx not in self.f32_tok:
            fail("missing dump value token for f32 bits %s" % hx)
        self.strtab.add(self.f32_tok[hx])

    def note_f64(self, bits: int) -> None:
        self.f64_bits_used.add(bits)
        hx = "%016x" % bits
        if hx not in self.f64_tok:
            fail("missing dump value token for f64 bits %s" % hx)
        self.strtab.add(self.f64_tok[hx])

    def infer(self) -> None:
        if self.n != ROW_COUNT:
            fail("row count %d != %d" % (self.n, ROW_COUNT))
        if self.ids != list(range(ID_MIN, ID_MAX + 1)):
            fail("ids are not contiguous %d..%d" % (ID_MIN, ID_MAX))
        keyset = set(self.keys)
        for r in self.rows:
            if set(r.keys()) != keyset:
                fail("row id %s has different keys" % r.get("id"))
        for k in self.keys:
            kind = None
            for r in self.rows:
                kind = classify_top(r[k]) if kind is None else merge_kind(kind, classify_top(r[k]))
            if kind is None:
                fail("empty kind for %s" % k)
            self.kinds[k] = kind

    def emit_preamble(self) -> None:
        self.hdr.extend(
            [
                "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */",
                "",
                "#ifndef TERRARIA_TABLES_NPC_DEFAULTS_H",
                "#define TERRARIA_TABLES_NPC_DEFAULTS_H",
                "",
                "#include <stddef.h>",
                "#include <stdint.h>",
                "",
                "enum {",
                "    TR_NPC_DEFAULTS_ID_MIN = (%d)," % ID_MIN,
                "    TR_NPC_DEFAULTS_ID_MAX = (%d)," % ID_MAX,
                "    TR_NPC_DEFAULTS_ROW_COUNT = %d," % ROW_COUNT,
                "    TR_NPC_DEFAULTS_INDEX_BIAS = %d" % INDEX_BIAS,
                "};",
                "",
                '#define TR_NPC_DEFAULTS_DUMP_SHA256 \\',
                '    "%s"' % self.dump_sha,
                "",
                "typedef struct {",
                "    uint32_t bits;",
                "    const char *value;",
                "} tr_npc_f32_t;",
                "",
                "typedef struct {",
                "    uint64_t bits;",
                "    const char *value;",
                "} tr_npc_f64_t;",
                "",
                "typedef struct {",
                "    tr_npc_f32_t x;",
                "    tr_npc_f32_t y;",
                "} tr_npc_vec2_t;",
                "",
                "typedef struct {",
                "    int64_t a;",
                "    int64_t b;",
                "    int64_t g;",
                "    int64_t packed;",
                "    int64_t r;",
                "} tr_npc_color_t;",
                "",
                "typedef struct {",
                "    int64_t height;",
                "    int64_t width;",
                "    int64_t x;",
                "    int64_t y;",
                "} tr_npc_rect_t;",
                "",
                "typedef struct {",
                "    tr_npc_f32_t value;",
                "} tr_npc_multf32_t;",
                "",
                "typedef struct {",
                "    int is_null;",
                "    const char *clr_type;",
                "} tr_npc_globals_t;",
                "",
                "typedef struct {",
                "    const char *clr_type;",
                "    const char *context;",
                "} tr_npc_entity_source_t;",
                "",
                "typedef struct {",
                "    int is_null;",
                "    const char *identifier;",
                "    int is_looped;",
                "    int limits_are_per_variant;",
                "    int64_t max_instances;",
                "    int64_t pause_behavior;",
                "    tr_npc_f32_t pitch;",
                "    tr_npc_f32_t pitch_variance;",
                "    int play_only_if_focused;",
                "    int64_t reroll_attempts;",
                "    int64_t sound_limit_behavior;",
                "    const char *sound_path;",
                "    int64_t type;",
                "    int variants_is_null;",
                "    uint32_t variants_count;",
                "    const int32_t *variants;",
                "    int variants_weights_is_null;",
                "    uint32_t variants_weights_count;",
                "    const uint32_t *variants_weights_bits;",
                "    tr_npc_f32_t volume;",
                "} tr_npc_sound_style_t;",
                "",
                "uint32_t tr_npc_defaults_row_count(void);",
                "int32_t tr_npc_defaults_id_min(void);",
                "int32_t tr_npc_defaults_id_max(void);",
                "const char *tr_npc_defaults_dump_sha256(void);",
                "int tr_npc_defaults_index(int32_t id);",
                "int32_t tr_npc_defaults_id_at(uint32_t index);",
                "float tr_npc_f32_from_bits(uint32_t bits);",
                "double tr_npc_f64_from_bits(uint64_t bits);",
                "const char *tr_npc_f32_dump_value(uint32_t bits);",
                "const char *tr_npc_f64_dump_value(uint64_t bits);",
                "tr_npc_f32_t tr_npc_f32_pack(uint32_t bits);",
                "",
            ]
        )
        self.src.extend(
            [
                "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */",
                "",
                '#include "terraria/tables/npc_defaults.h"',
                "",
                "#include <stdlib.h>",
                "#include <string.h>",
                "",
            ]
        )

    def emit_index_helpers(self) -> None:
        self.src.extend(
            [
                "static uint32_t row_index(int32_t id)",
                "{",
                "    int idx = tr_npc_defaults_index(id);",
                "    if (idx < 0)",
                "        abort();",
                "    return (uint32_t)idx;",
                "}",
                "",
                "uint32_t tr_npc_defaults_row_count(void)",
                "{",
                "    return (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT;",
                "}",
                "",
                "int32_t tr_npc_defaults_id_min(void)",
                "{",
                "    return TR_NPC_DEFAULTS_ID_MIN;",
                "}",
                "",
                "int32_t tr_npc_defaults_id_max(void)",
                "{",
                "    return TR_NPC_DEFAULTS_ID_MAX;",
                "}",
                "",
                "const char *tr_npc_defaults_dump_sha256(void)",
                "{",
                "    return TR_NPC_DEFAULTS_DUMP_SHA256;",
                "}",
                "",
                "int tr_npc_defaults_index(int32_t id)",
                "{",
                "    int32_t idx = id - (int32_t)TR_NPC_DEFAULTS_ID_MIN;",
                "    if (idx < 0 || idx >= (int32_t)TR_NPC_DEFAULTS_ROW_COUNT)",
                "        return -1;",
                "    return (int)idx;",
                "}",
                "",
                "int32_t tr_npc_defaults_id_at(uint32_t index)",
                "{",
                "    if (index >= (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT)",
                "        abort();",
                "    return (int32_t)index + (int32_t)TR_NPC_DEFAULTS_ID_MIN;",
                "}",
                "",
                "float tr_npc_f32_from_bits(uint32_t bits)",
                "{",
                "    float f;",
                "    memcpy(&f, &bits, sizeof(f));",
                "    return f;",
                "}",
                "",
                "double tr_npc_f64_from_bits(uint64_t bits)",
                "{",
                "    double d;",
                "    memcpy(&d, &bits, sizeof(d));",
                "    return d;",
                "}",
                "",
            ]
        )

    def emit_f32_lookup(self) -> None:
        bits_list = sorted(self.f32_bits_used)
        offs = []
        for b in bits_list:
            tok = self.f32_tok["%08x" % b]
            off = self.strtab.add(tok)
            offs.append(off)
        emit_numbers(self.src, "uint32_t", "k_f32_bits", bits_list, lambda x: "0x%08xu" % x)
        emit_numbers(self.src, "uint32_t", "k_f32_value_off", offs, lambda x: "%du" % x)
        self.src.extend(
            [
                "const char *tr_npc_f32_dump_value(uint32_t bits)",
                "{",
                "    uint32_t lo = 0;",
                "    uint32_t hi = (uint32_t)(sizeof(k_f32_bits) / sizeof(k_f32_bits[0]));",
                "    while (lo < hi) {",
                "        uint32_t mid = lo + (hi - lo) / 2u;",
                "        if (k_f32_bits[mid] < bits)",
                "            lo = mid + 1u;",
                "        else",
                "            hi = mid;",
                "    }",
                "    if (lo >= (uint32_t)(sizeof(k_f32_bits) / sizeof(k_f32_bits[0])) || k_f32_bits[lo] != bits)",
                "        abort();",
                "    return k_str + k_f32_value_off[lo];",
                "}",
                "",
                "tr_npc_f32_t tr_npc_f32_pack(uint32_t bits)",
                "{",
                "    tr_npc_f32_t v;",
                "    v.bits = bits;",
                "    v.value = tr_npc_f32_dump_value(bits);",
                "    return v;",
                "}",
                "",
            ]
        )
        bits64 = sorted(self.f64_bits_used)
        offs64 = []
        for b in bits64:
            tok = self.f64_tok["%016x" % b]
            offs64.append(self.strtab.add(tok))
        emit_numbers(self.src, "uint64_t", "k_f64_bits", bits64, lambda x: "0x%016xull" % x)
        emit_numbers(self.src, "uint32_t", "k_f64_value_off", offs64, lambda x: "%du" % x)
        self.src.extend(
            [
                "const char *tr_npc_f64_dump_value(uint64_t bits)",
                "{",
                "    uint32_t lo = 0;",
                "    uint32_t hi = (uint32_t)(sizeof(k_f64_bits) / sizeof(k_f64_bits[0]));",
                "    while (lo < hi) {",
                "        uint32_t mid = lo + (hi - lo) / 2u;",
                "        if (k_f64_bits[mid] < bits)",
                "            lo = mid + 1u;",
                "        else",
                "            hi = mid;",
                "    }",
                "    if (lo >= (uint32_t)(sizeof(k_f64_bits) / sizeof(k_f64_bits[0])) || k_f64_bits[lo] != bits)",
                "        abort();",
                "    return k_str + k_f64_value_off[lo];",
                "}",
                "",
            ]
        )

    def emit_scalar_bool(self, key: str, name: str) -> None:
        vals = [bool(r[key]) for r in self.rows]
        uniq, idxs = intern_unique(vals)
        self.accessor_decls.append("int tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "int tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    (void)row_index(id);",
                    "    return %d;" % (1 if uniq[0] else 0),
                    "}",
                    "",
                ]
            )
        else:
            emit_numbers(self.src, "uint8_t", "k_%s" % name, [1 if v else 0 for v in vals], lambda x: str(x))
            self.accessor_defs.extend(
                [
                    "int tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    return (int)k_%s[row_index(id)];" % name,
                    "}",
                    "",
                ]
            )
        self.print_stmts.append(
            '    write_key("%s"); fputs(tr_npc_defaults_%s(id) ? "true" : "false", stdout);' % (key, name)
        )

    def emit_scalar_int(self, key: str, name: str) -> None:
        vals = [int(r[key]) for r in self.rows]
        uniq, idxs = intern_unique(vals)
        self.accessor_decls.append("int64_t tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "int64_t tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    (void)row_index(id);",
                    "    return %d;" % uniq[0],
                    "}",
                    "",
                ]
            )
        elif len(uniq) <= 256 and len(uniq) * 8 + self.n < self.n * 8:
            st = int_store_type(uniq)
            emit_numbers(self.src, st, "k_%s_uniq" % name, uniq, lambda x, st=st: fmt_c_int(st, x))
            emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, lambda x: fmt_c_int(index_ctype(len(uniq)), x))
            self.accessor_defs.extend(
                [
                    "int64_t tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    return (int64_t)k_%s_uniq[k_%s_idx[row_index(id)]];" % (name, name),
                    "}",
                    "",
                ]
            )
        else:
            st = int_store_type(vals)
            emit_numbers(self.src, st, "k_%s" % name, vals, lambda x, st=st: fmt_c_int(st, x))
            self.accessor_defs.extend(
                [
                    "int64_t tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    return (int64_t)k_%s[row_index(id)];" % name,
                    "}",
                    "",
                ]
            )
        self.print_stmts.append(
            '    write_key("%s"); fprintf(stdout, "%%lld", (long long)tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_scalar_f32(self, key: str, name: str) -> None:
        bits = [freeze_f32(self.rows[i][key]) for i in range(self.n)]
        for b in bits:
            self.note_f32(b)
        uniq, idxs = intern_unique(bits)
        self.accessor_decls.append("uint32_t tr_npc_defaults_%s_bits(int32_t id);" % name)
        self.accessor_decls.append("float tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_bits(int32_t id)" % name,
                    "{",
                    "    (void)row_index(id);",
                    "    return 0x%08xu;" % uniq[0],
                    "}",
                    "",
                ]
            )
        else:
            emit_numbers(self.src, "uint32_t", "k_%s_uniq" % name, uniq, lambda x: "0x%08xu" % x)
            emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_bits(int32_t id)" % name,
                    "{",
                    "    return k_%s_uniq[k_%s_idx[row_index(id)]];" % (name, name),
                    "}",
                    "",
                ]
            )
        self.accessor_defs.extend(
            [
                "float tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    return tr_npc_f32_from_bits(tr_npc_defaults_%s_bits(id));" % name,
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_f32_bits(tr_npc_defaults_%s_bits(id));' % (key, name)
        )

    def emit_scalar_f64(self, key: str, name: str) -> None:
        bits = [bits_u64(self.rows[i][key]) for i in range(self.n)]
        for b in bits:
            self.note_f64(b)
        uniq, idxs = intern_unique(bits)
        self.accessor_decls.append("uint64_t tr_npc_defaults_%s_bits(int32_t id);" % name)
        self.accessor_decls.append("double tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "uint64_t tr_npc_defaults_%s_bits(int32_t id)" % name,
                    "{",
                    "    (void)row_index(id);",
                    "    return 0x%016xull;" % uniq[0],
                    "}",
                    "",
                ]
            )
        else:
            emit_numbers(self.src, "uint64_t", "k_%s_uniq" % name, uniq, lambda x: "0x%016xull" % x)
            emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
            self.accessor_defs.extend(
                [
                    "uint64_t tr_npc_defaults_%s_bits(int32_t id)" % name,
                    "{",
                    "    return k_%s_uniq[k_%s_idx[row_index(id)]];" % (name, name),
                    "}",
                    "",
                ]
            )
        self.accessor_defs.extend(
            [
                "double tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    return tr_npc_f64_from_bits(tr_npc_defaults_%s_bits(id));" % name,
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_f64_bits(tr_npc_defaults_%s_bits(id));' % (key, name)
        )

    def emit_scalar_str(self, key: str, name: str) -> None:
        vals = [self.rows[i][key] for i in range(self.n)]
        for v in vals:
            if v is not None and not isinstance(v, str):
                fail("%s is not a string" % key)
        offs = []
        for v in vals:
            if v is None:
                fail("%s unexpected null string; use nullable path" % key)
            offs.append(self.strtab.add(v))
        uniq, idxs = intern_unique(offs)
        self.accessor_decls.append("const char *tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "const char *tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    (void)row_index(id);",
                    "    return k_str + %du;" % uniq[0],
                    "}",
                    "",
                ]
            )
        else:
            emit_numbers(self.src, "uint32_t", "k_%s_off_uniq" % name, uniq, lambda x: "%du" % x)
            emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
            self.accessor_defs.extend(
                [
                    "const char *tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    return k_str + k_%s_off_uniq[k_%s_idx[row_index(id)]];" % (name, name),
                    "}",
                    "",
                ]
            )
        self.print_stmts.append(
            '    write_key("%s"); write_json_string(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_null_only(self, key: str, name: str) -> None:
        for r in self.rows:
            if r[key] is not None:
                fail("%s is not always null" % key)
        self.accessor_decls.append("int tr_npc_defaults_%s_is_null(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "int tr_npc_defaults_%s_is_null(int32_t id)" % name,
                "{",
                "    (void)row_index(id);",
                "    return 1;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); fputs("null", stdout);' % key
        )

    def emit_sound(self, key: str, name: str) -> None:
        frozen = [freeze_sound(self.rows[i][key]) for i in range(self.n)]
        # unique present sounds; index 0 = null
        present_uniq: list = []
        present_map: dict = {}
        row_idx: list[int] = []
        var_pool: list[int] = []
        var_meta: list[tuple[int, int] | None] = []  # per unique sound
        wt_pool: list[int] = []
        wt_meta: list[tuple[int, int] | None] = []
        for fr in frozen:
            if fr is None:
                row_idx.append(0)
                continue
            if fr not in present_map:
                present_map[fr] = len(present_uniq) + 1
                present_uniq.append(fr)
                var = fr[12]
                if var is None:
                    var_meta.append(None)
                else:
                    var_meta.append((len(var_pool), len(var)))
                    var_pool.extend(var)
                wts = fr[13]
                if wts is None:
                    wt_meta.append(None)
                else:
                    wt_meta.append((len(wt_pool), len(wts)))
                    wt_pool.extend(wts)
            row_idx.append(present_map[fr])
        for fr in present_uniq:
            self.note_f32(fr[5])
            self.note_f32(fr[6])
            self.note_f32(fr[14])
            if fr[10] is not None:
                self.strtab.add(fr[10])
            if fr[0] is not None:
                self.strtab.add(fr[0])
        for b in wt_pool:
            self.note_f32(b)
        emit_numbers(self.src, index_ctype(len(present_uniq) + 1), "k_%s_idx" % name, row_idx, str)
        n_u = len(present_uniq)
        # per-unique columns
        ident_off = []
        ident_null = []
        looped = []
        lim = []
        maxinst = []
        pause = []
        pitch = []
        pvar = []
        focus = []
        reroll = []
        slb = []
        path_off = []
        typ = []
        vol = []
        var_off = []
        var_cnt = []
        var_null = []
        wt_off = []
        wt_cnt = []
        wt_null = []
        for i, fr in enumerate(present_uniq):
            if fr[0] is None:
                ident_off.append(0)
                ident_null.append(1)
            else:
                ident_off.append(self.strtab.add(fr[0]))
                ident_null.append(0)
            looped.append(1 if fr[1] else 0)
            lim.append(1 if fr[2] else 0)
            maxinst.append(fr[3])
            pause.append(fr[4])
            pitch.append(fr[5])
            pvar.append(fr[6])
            focus.append(1 if fr[7] else 0)
            reroll.append(fr[8])
            slb.append(fr[9])
            path_off.append(0 if fr[10] is None else self.strtab.add(fr[10]))
            typ.append(fr[11])
            vol.append(fr[14])
            vm = var_meta[i]
            if vm is None:
                var_off.append(0)
                var_cnt.append(0)
                var_null.append(1)
            else:
                var_off.append(vm[0])
                var_cnt.append(vm[1])
                var_null.append(0)
            wm = wt_meta[i]
            if wm is None:
                wt_off.append(0)
                wt_cnt.append(0)
                wt_null.append(1)
            else:
                wt_off.append(wm[0])
                wt_cnt.append(wm[1])
                wt_null.append(0)
        if n_u == 0:
            fail("sound field %s has no present values and is not null-only" % key)
        emit_numbers(self.src, "uint8_t", "k_%s_ident_null" % name, ident_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_ident_off" % name, ident_off, lambda x: "%du" % x)
        emit_numbers(self.src, "uint8_t", "k_%s_looped" % name, looped, str)
        emit_numbers(self.src, "uint8_t", "k_%s_lim" % name, lim, str)
        emit_numbers(self.src, int_store_type(maxinst), "k_%s_maxinst" % name, maxinst, str)
        emit_numbers(self.src, int_store_type(pause), "k_%s_pause" % name, pause, str)
        emit_numbers(self.src, "uint32_t", "k_%s_pitch" % name, pitch, lambda x: "0x%08xu" % x)
        emit_numbers(self.src, "uint32_t", "k_%s_pvar" % name, pvar, lambda x: "0x%08xu" % x)
        emit_numbers(self.src, "uint8_t", "k_%s_focus" % name, focus, str)
        emit_numbers(self.src, int_store_type(reroll), "k_%s_reroll" % name, reroll, str)
        emit_numbers(self.src, int_store_type(slb), "k_%s_slb" % name, slb, str)
        emit_numbers(self.src, "uint32_t", "k_%s_path_off" % name, path_off, lambda x: "%du" % x)
        emit_numbers(self.src, int_store_type(typ), "k_%s_type" % name, typ, str)
        emit_numbers(self.src, "uint32_t", "k_%s_vol" % name, vol, lambda x: "0x%08xu" % x)
        emit_numbers(self.src, "uint8_t", "k_%s_var_null" % name, var_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_var_off" % name, var_off, lambda x: "%du" % x)
        emit_numbers(self.src, "uint32_t", "k_%s_var_cnt" % name, var_cnt, lambda x: "%du" % x)
        if var_pool:
            emit_numbers(self.src, "int32_t", "k_%s_var_pool" % name, var_pool, str)
        else:
            self.src.append("static const int32_t k_%s_var_pool[1] = { 0 };" % name)
            self.src.append("")
        emit_numbers(self.src, "uint8_t", "k_%s_wt_null" % name, wt_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_wt_off" % name, wt_off, lambda x: "%du" % x)
        emit_numbers(self.src, "uint32_t", "k_%s_wt_cnt" % name, wt_cnt, lambda x: "%du" % x)
        if wt_pool:
            emit_numbers(self.src, "uint32_t", "k_%s_wt_pool" % name, wt_pool, lambda x: "0x%08xu" % x)
        else:
            self.src.append("static const uint32_t k_%s_wt_pool[1] = { 0u };" % name)
            self.src.append("")
        self.accessor_decls.append("tr_npc_sound_style_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_sound_style_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    tr_npc_sound_style_t s;",
                "    uint32_t u;",
                "    uint32_t ui;",
                "    memset(&s, 0, sizeof(s));",
                "    u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    if (u == 0u) {",
                "        s.is_null = 1;",
                "        s.variants_is_null = 1;",
                "        s.variants_weights_is_null = 1;",
                "        return s;",
                "    }",
                "    ui = u - 1u;",
                "    s.is_null = 0;",
                "    s.identifier = k_%s_ident_null[ui] ? NULL : (k_str + k_%s_ident_off[ui]);" % (name, name),
                "    s.is_looped = (int)k_%s_looped[ui];" % name,
                "    s.limits_are_per_variant = (int)k_%s_lim[ui];" % name,
                "    s.max_instances = (int64_t)k_%s_maxinst[ui];" % name,
                "    s.pause_behavior = (int64_t)k_%s_pause[ui];" % name,
                "    s.pitch = tr_npc_f32_pack(k_%s_pitch[ui]);" % name,
                "    s.pitch_variance = tr_npc_f32_pack(k_%s_pvar[ui]);" % name,
                "    s.play_only_if_focused = (int)k_%s_focus[ui];" % name,
                "    s.reroll_attempts = (int64_t)k_%s_reroll[ui];" % name,
                "    s.sound_limit_behavior = (int64_t)k_%s_slb[ui];" % name,
                "    s.sound_path = k_str + k_%s_path_off[ui];" % name,
                "    s.type = (int64_t)k_%s_type[ui];" % name,
                "    s.variants_is_null = (int)k_%s_var_null[ui];" % name,
                "    s.variants_count = k_%s_var_cnt[ui];" % name,
                "    s.variants = s.variants_is_null ? NULL : (k_%s_var_pool + k_%s_var_off[ui]);" % (name, name),
                "    s.variants_weights_is_null = (int)k_%s_wt_null[ui];" % name,
                "    s.variants_weights_count = k_%s_wt_cnt[ui];" % name,
                "    s.variants_weights_bits = s.variants_weights_is_null ? NULL : (k_%s_wt_pool + k_%s_wt_off[ui]);"
                % (name, name),
                "    s.volume = tr_npc_f32_pack(k_%s_vol[ui]);" % name,
                "    return s;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_sound(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_color(self, key: str, name: str) -> None:
        frozen = [freeze_color(self.rows[i][key]) for i in range(self.n)]
        uniq, idxs = intern_unique(frozen)
        a = [u[0] for u in uniq]
        b = [u[1] for u in uniq]
        g = [u[2] for u in uniq]
        packed = [u[3] for u in uniq]
        r = [u[4] for u in uniq]
        ta, tb, tg, tp, tr_ = (int_store_type(a), int_store_type(b), int_store_type(g), int_store_type(packed), int_store_type(r))
        ti = index_ctype(len(uniq))
        emit_numbers(self.src, ta, "k_%s_a" % name, a, lambda x, t=ta: fmt_c_int(t, x))
        emit_numbers(self.src, tb, "k_%s_b" % name, b, lambda x, t=tb: fmt_c_int(t, x))
        emit_numbers(self.src, tg, "k_%s_g" % name, g, lambda x, t=tg: fmt_c_int(t, x))
        emit_numbers(self.src, tp, "k_%s_packed" % name, packed, lambda x, t=tp: fmt_c_int(t, x))
        emit_numbers(self.src, tr_, "k_%s_r" % name, r, lambda x, t=tr_: fmt_c_int(t, x))
        emit_numbers(self.src, ti, "k_%s_idx" % name, idxs, lambda x, t=ti: fmt_c_int(t, x))
        self.accessor_decls.append("tr_npc_color_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_color_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    tr_npc_color_t c;",
                "    c.a = (int64_t)k_%s_a[u];" % name,
                "    c.b = (int64_t)k_%s_b[u];" % name,
                "    c.g = (int64_t)k_%s_g[u];" % name,
                "    c.packed = (int64_t)k_%s_packed[u];" % name,
                "    c.r = (int64_t)k_%s_r[u];" % name,
                "    return c;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_color(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_rect(self, key: str, name: str) -> None:
        frozen = [freeze_rect(self.rows[i][key]) for i in range(self.n)]
        uniq, idxs = intern_unique(frozen)
        h = [u[0] for u in uniq]
        w = [u[1] for u in uniq]
        x = [u[2] for u in uniq]
        y = [u[3] for u in uniq]
        emit_numbers(self.src, int_store_type(h), "k_%s_h" % name, h, str)
        emit_numbers(self.src, int_store_type(w), "k_%s_w" % name, w, str)
        emit_numbers(self.src, int_store_type(x), "k_%s_x" % name, x, str)
        emit_numbers(self.src, int_store_type(y), "k_%s_y" % name, y, str)
        emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
        self.accessor_decls.append("tr_npc_rect_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_rect_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    tr_npc_rect_t r;",
                "    r.height = (int64_t)k_%s_h[u];" % name,
                "    r.width = (int64_t)k_%s_w[u];" % name,
                "    r.x = (int64_t)k_%s_x[u];" % name,
                "    r.y = (int64_t)k_%s_y[u];" % name,
                "    return r;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_rect(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_vec2(self, key: str, name: str) -> None:
        frozen = [freeze_vec2(self.rows[i][key]) for i in range(self.n)]
        for x, y in frozen:
            self.note_f32(x)
            self.note_f32(y)
        uniq, idxs = intern_unique(frozen)
        xs = [u[0] for u in uniq]
        ys = [u[1] for u in uniq]
        emit_numbers(self.src, "uint32_t", "k_%s_x" % name, xs, lambda v: "0x%08xu" % v)
        emit_numbers(self.src, "uint32_t", "k_%s_y" % name, ys, lambda v: "0x%08xu" % v)
        emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
        self.accessor_decls.append("tr_npc_vec2_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_vec2_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    tr_npc_vec2_t v;",
                "    v.x = tr_npc_f32_pack(k_%s_x[u]);" % name,
                "    v.y = tr_npc_f32_pack(k_%s_y[u]);" % name,
                "    return v;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_vec2(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_multf32(self, key: str, name: str) -> None:
        bits = [freeze_f32(self.rows[i][key]["value"]) for i in range(self.n)]
        for b in bits:
            self.note_f32(b)
        uniq, idxs = intern_unique(bits)
        self.accessor_decls.append("tr_npc_multf32_t tr_npc_defaults_%s(int32_t id);" % name)
        if len(uniq) == 1:
            self.accessor_defs.extend(
                [
                    "tr_npc_multf32_t tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    tr_npc_multf32_t m;",
                    "    (void)row_index(id);",
                    "    m.value = tr_npc_f32_pack(0x%08xu);" % uniq[0],
                    "    return m;",
                    "}",
                    "",
                ]
            )
        else:
            emit_numbers(self.src, "uint32_t", "k_%s_uniq" % name, uniq, lambda x: "0x%08xu" % x)
            emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
            self.accessor_defs.extend(
                [
                    "tr_npc_multf32_t tr_npc_defaults_%s(int32_t id)" % name,
                    "{",
                    "    tr_npc_multf32_t m;",
                    "    m.value = tr_npc_f32_pack(k_%s_uniq[k_%s_idx[row_index(id)]]);" % (name, name),
                    "    return m;",
                    "}",
                    "",
                ]
            )
        self.print_stmts.append(
            '    write_key("%s"); write_multf32(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_globals(self, key: str, name: str) -> None:
        vals = []
        for r in self.rows:
            v = r[key]
            if v is None:
                vals.append(None)
            else:
                if set(v.keys()) != {"clr_type"}:
                    fail("%s unexpected keys" % key)
                vals.append(v["clr_type"])
                if v["clr_type"] is not None:
                    self.strtab.add(v["clr_type"])
        uniq, idxs = intern_unique(vals)
        # store as is_null + offset, interned
        is_null = [1 if u is None else 0 for u in uniq]
        offs = [0 if u is None else self.strtab.add(u) for u in uniq]
        emit_numbers(self.src, "uint8_t", "k_%s_null" % name, is_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_off" % name, offs, lambda x: "%du" % x)
        emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
        self.accessor_decls.append("tr_npc_globals_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_globals_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    tr_npc_globals_t g;",
                "    g.is_null = (int)k_%s_null[u];" % name,
                "    g.clr_type = g.is_null ? NULL : (k_str + k_%s_off[u]);" % name,
                "    return g;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_globals(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_entity_source(self, key: str, name: str) -> None:
        vals = []
        for r in self.rows:
            v = r[key]
            if v is None:
                fail("%s unexpected null" % key)
            if set(v.keys()) != {"clr_type", "context"}:
                fail("%s unexpected keys" % key)
            ct = v["clr_type"]
            ctx = v["context"]
            if ct is not None:
                self.strtab.add(ct)
            if ctx is not None:
                self.strtab.add(ctx)
            vals.append((ct, ctx))
        uniq, idxs = intern_unique(vals)
        ct_off = []
        ct_null = []
        ctx_off = []
        ctx_null = []
        for ct, ctx in uniq:
            if ct is None:
                ct_off.append(0)
                ct_null.append(1)
            else:
                ct_off.append(self.strtab.add(ct))
                ct_null.append(0)
            if ctx is None:
                ctx_off.append(0)
                ctx_null.append(1)
            else:
                ctx_off.append(self.strtab.add(ctx))
                ctx_null.append(0)
        emit_numbers(self.src, "uint8_t", "k_%s_ct_null" % name, ct_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_ct_off" % name, ct_off, lambda x: "%du" % x)
        emit_numbers(self.src, "uint8_t", "k_%s_ctx_null" % name, ctx_null, str)
        emit_numbers(self.src, "uint32_t", "k_%s_ctx_off" % name, ctx_off, lambda x: "%du" % x)
        emit_numbers(self.src, index_ctype(len(uniq)), "k_%s_idx" % name, idxs, str)
        self.accessor_decls.append("tr_npc_entity_source_t tr_npc_defaults_%s(int32_t id);" % name)
        self.accessor_defs.extend(
            [
                "tr_npc_entity_source_t tr_npc_defaults_%s(int32_t id)" % name,
                "{",
                "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];" % name,
                "    tr_npc_entity_source_t e;",
                "    e.clr_type = k_%s_ct_null[u] ? NULL : (k_str + k_%s_ct_off[u]);" % (name, name),
                "    e.context = k_%s_ctx_null[u] ? NULL : (k_str + k_%s_ctx_off[u]);" % (name, name),
                "    return e;",
                "}",
                "",
            ]
        )
        self.print_stmts.append(
            '    write_key("%s"); write_entity_source(tr_npc_defaults_%s(id));' % (key, name)
        )

    def emit_list(self, key: str, name: str) -> None:
        lists = [self.rows[i][key] for i in range(self.n)]
        if any(x is None for x in lists):
            fail("%s list is nullable at top level" % key)
        elem_kind = None
        for lst in lists:
            if not isinstance(lst, list):
                fail("%s is not a list" % key)
            for e in lst:
                k = classify_top(e)
                elem_kind = k if elem_kind is None else merge_kind(elem_kind, k)
        if elem_kind is None:
            fail("%s has empty lists only" % key)
        if elem_kind.endswith("?"):
            fail("%s list has mixed null elements" % key)
        if elem_kind == "bool":
            seqs = [tuple(1 if e else 0 for e in lst) for lst in lists]
            pool, offs, counts = intern_list(seqs)
            emit_numbers(self.src, "uint8_t", "k_%s_pool" % name, pool, str)
            emit_numbers(self.src, "uint32_t", "k_%s_off" % name, offs, lambda x: "%du" % x)
            emit_numbers(self.src, "uint32_t", "k_%s_cnt" % name, counts, lambda x: "%du" % x)
            self.accessor_decls.append("uint32_t tr_npc_defaults_%s_count(int32_t id);" % name)
            self.accessor_decls.append("int tr_npc_defaults_%s_at(int32_t id, uint32_t i);" % name)
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_count(int32_t id)" % name,
                    "{",
                    "    return k_%s_cnt[row_index(id)];" % name,
                    "}",
                    "",
                    "int tr_npc_defaults_%s_at(int32_t id, uint32_t i)" % name,
                    "{",
                    "    uint32_t r = row_index(id);",
                    "    if (i >= k_%s_cnt[r])" % name,
                    "        abort();",
                    "    return (int)k_%s_pool[k_%s_off[r] + i];" % (name, name),
                    "}",
                    "",
                ]
            )
            self.print_stmts.append(
                '    write_key("%s"); write_bool_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);'
                % (key, name, name)
            )
        elif elem_kind == "int":
            seqs = [tuple(int(e) for e in lst) for lst in lists]
            pool, offs, counts = intern_list(seqs)
            st = int_store_type(pool) if pool else "int32_t"
            if not pool:
                self.src.append("static const %s k_%s_pool[1] = { 0 };" % (st, name))
                self.src.append("")
            else:
                emit_numbers(self.src, st, "k_%s_pool" % name, pool, str)
            emit_numbers(self.src, "uint32_t", "k_%s_off" % name, offs, lambda x: "%du" % x)
            emit_numbers(self.src, "uint32_t", "k_%s_cnt" % name, counts, lambda x: "%du" % x)
            self.accessor_decls.append("uint32_t tr_npc_defaults_%s_count(int32_t id);" % name)
            self.accessor_decls.append("int64_t tr_npc_defaults_%s_at(int32_t id, uint32_t i);" % name)
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_count(int32_t id)" % name,
                    "{",
                    "    return k_%s_cnt[row_index(id)];" % name,
                    "}",
                    "",
                    "int64_t tr_npc_defaults_%s_at(int32_t id, uint32_t i)" % name,
                    "{",
                    "    uint32_t r = row_index(id);",
                    "    if (i >= k_%s_cnt[r])" % name,
                    "        abort();",
                    "    return (int64_t)k_%s_pool[k_%s_off[r] + i];" % (name, name),
                    "}",
                    "",
                ]
            )
            self.print_stmts.append(
                '    write_key("%s"); write_int_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);'
                % (key, name, name)
            )
        elif elem_kind == "f32":
            seqs = [tuple(freeze_f32(e) for e in lst) for lst in lists]
            for seq in seqs:
                for b in seq:
                    self.note_f32(b)
            pool, offs, counts = intern_list(seqs)
            if not pool:
                self.src.append("static const uint32_t k_%s_pool[1] = { 0u };" % name)
                self.src.append("")
            else:
                emit_numbers(self.src, "uint32_t", "k_%s_pool" % name, pool, lambda x: "0x%08xu" % x)
            emit_numbers(self.src, "uint32_t", "k_%s_off" % name, offs, lambda x: "%du" % x)
            emit_numbers(self.src, "uint32_t", "k_%s_cnt" % name, counts, lambda x: "%du" % x)
            self.accessor_decls.append("uint32_t tr_npc_defaults_%s_count(int32_t id);" % name)
            self.accessor_decls.append("uint32_t tr_npc_defaults_%s_bits_at(int32_t id, uint32_t i);" % name)
            self.accessor_decls.append("float tr_npc_defaults_%s_at(int32_t id, uint32_t i);" % name)
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_count(int32_t id)" % name,
                    "{",
                    "    return k_%s_cnt[row_index(id)];" % name,
                    "}",
                    "",
                    "uint32_t tr_npc_defaults_%s_bits_at(int32_t id, uint32_t i)" % name,
                    "{",
                    "    uint32_t r = row_index(id);",
                    "    if (i >= k_%s_cnt[r])" % name,
                    "        abort();",
                    "    return k_%s_pool[k_%s_off[r] + i];" % (name, name),
                    "}",
                    "",
                    "float tr_npc_defaults_%s_at(int32_t id, uint32_t i)" % name,
                    "{",
                    "    return tr_npc_f32_from_bits(tr_npc_defaults_%s_bits_at(id, i));" % name,
                    "}",
                    "",
                ]
            )
            self.print_stmts.append(
                '    write_key("%s"); write_f32_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_bits_at);'
                % (key, name, name)
            )
        elif elem_kind == "vec2":
            seqs = [tuple(freeze_vec2(e) for e in lst) for lst in lists]
            for seq in seqs:
                for x, y in seq:
                    self.note_f32(x)
                    self.note_f32(y)
            # flatten to parallel x/y pools via interned sequences of (x,y)
            pool, offs, counts = intern_list(seqs)
            xs = [p[0] for p in pool] if pool else [0]
            ys = [p[1] for p in pool] if pool else [0]
            emit_numbers(self.src, "uint32_t", "k_%s_x" % name, xs, lambda v: "0x%08xu" % v)
            emit_numbers(self.src, "uint32_t", "k_%s_y" % name, ys, lambda v: "0x%08xu" % v)
            emit_numbers(self.src, "uint32_t", "k_%s_off" % name, offs, lambda x: "%du" % x)
            emit_numbers(self.src, "uint32_t", "k_%s_cnt" % name, counts, lambda x: "%du" % x)
            self.accessor_decls.append("uint32_t tr_npc_defaults_%s_count(int32_t id);" % name)
            self.accessor_decls.append("tr_npc_vec2_t tr_npc_defaults_%s_at(int32_t id, uint32_t i);" % name)
            self.accessor_defs.extend(
                [
                    "uint32_t tr_npc_defaults_%s_count(int32_t id)" % name,
                    "{",
                    "    return k_%s_cnt[row_index(id)];" % name,
                    "}",
                    "",
                    "tr_npc_vec2_t tr_npc_defaults_%s_at(int32_t id, uint32_t i)" % name,
                    "{",
                    "    uint32_t r = row_index(id);",
                    "    uint32_t p;",
                    "    tr_npc_vec2_t v;",
                    "    if (i >= k_%s_cnt[r])" % name,
                    "        abort();",
                    "    p = k_%s_off[r] + i;" % name,
                    "    v.x = tr_npc_f32_pack(k_%s_x[p]);" % name,
                    "    v.y = tr_npc_f32_pack(k_%s_y[p]);" % name,
                    "    return v;",
                    "}",
                    "",
                ]
            )
            self.print_stmts.append(
                '    write_key("%s"); write_vec2_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);'
                % (key, name, name)
            )
        else:
            fail("unsupported list element kind %s for %s" % (elem_kind, key))

    def emit_fields(self) -> None:
        skipped_keys = set()
        for item in SKIPPED:
            if isinstance(item, dict):
                skipped_keys.add(item["path"])
            else:
                skipped_keys.add(str(item))
        for key in self.keys:
            if key in skipped_keys:
                continue
            kind = self.kinds[key]
            name = c_ident(key)
            if kind == "null":
                self.emit_null_only(key, name)
            elif kind == "bool":
                self.emit_scalar_bool(key, name)
            elif kind == "int":
                self.emit_scalar_int(key, name)
            elif kind == "f32":
                self.emit_scalar_f32(key, name)
            elif kind == "f64":
                self.emit_scalar_f64(key, name)
            elif kind == "str":
                self.emit_scalar_str(key, name)
            elif kind in ("sound", "sound?"):
                self.emit_sound(key, name)
            elif kind == "color":
                self.emit_color(key, name)
            elif kind == "rect":
                self.emit_rect(key, name)
            elif kind == "vec2":
                self.emit_vec2(key, name)
            elif kind == "multf32":
                self.emit_multf32(key, name)
            elif kind in ("globals", "globals?"):
                self.emit_globals(key, name)
            elif kind == "entity_source":
                self.emit_entity_source(key, name)
            elif kind == "list":
                self.emit_list(key, name)
            else:
                fail("unhandled kind %s for %s; add to SKIPPED with a reason" % (kind, key))

    def emit_dump_c(self) -> None:
        self.dumpc.extend(
            [
                "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */",
                "/* Prints one JSON object per NPC defaults row using public accessors. */",
                "",
                '#include "terraria/tables/npc_defaults.h"',
                "",
                "#include <stdio.h>",
                "#include <stdint.h>",
                "",
                "static int g_first;",
                "",
                "static void write_key(const char *key)",
                "{",
                "    if (!g_first)",
                "        fputc(',', stdout);",
                "    g_first = 0;",
                "    fputc('\"', stdout);",
                "    fputs(key, stdout);",
                "    fputs(\"\\\":\", stdout);",
                "}",
                "",
                "static void write_json_string(const char *s)",
                "{",
                "    const unsigned char *p;",
                "    if (s == NULL) {",
                "        fputs(\"null\", stdout);",
                "        return;",
                "    }",
                "    fputc('\"', stdout);",
                "    p = (const unsigned char *)s;",
                "    for (; *p != 0; p++) {",
                "        unsigned char c = *p;",
                "        if (c == '\"' || c == '\\\\') {",
                "            fputc('\\\\', stdout);",
                "            fputc((int)c, stdout);",
                "        } else if (c == '\\n') {",
                "            fputs(\"\\\\n\", stdout);",
                "        } else if (c == '\\r') {",
                "            fputs(\"\\\\r\", stdout);",
                "        } else if (c == '\\t') {",
                "            fputs(\"\\\\t\", stdout);",
                "        } else if (c < 0x20u) {",
                "            fprintf(stdout, \"\\\\u%04x\", (unsigned)c);",
                "        } else {",
                "            fputc((int)c, stdout);",
                "        }",
                "    }",
                "    fputc('\"', stdout);",
                "}",
                "",
                "static void write_f32_bits(uint32_t bits)",
                "{",
                "    fprintf(stdout, \"{\\\"bits\\\":\\\"%08x\\\",\\\"value\\\":%s}\", (unsigned)bits,",
                "            tr_npc_f32_dump_value(bits));",
                "}",
                "",
                "static void write_f64_bits(uint64_t bits)",
                "{",
                "    fprintf(stdout, \"{\\\"bits\\\":\\\"%016llx\\\",\\\"value\\\":%s}\",",
                "            (unsigned long long)bits, tr_npc_f64_dump_value(bits));",
                "}",
                "",
                "static void write_f32(tr_npc_f32_t v)",
                "{",
                "    write_f32_bits(v.bits);",
                "}",
                "",
                "static void write_vec2(tr_npc_vec2_t v)",
                "{",
                "    fputs(\"{\\\"x\\\":\", stdout);",
                "    write_f32(v.x);",
                "    fputs(\",\\\"y\\\":\", stdout);",
                "    write_f32(v.y);",
                "    fputc('}', stdout);",
                "}",
                "",
                "static void write_color(tr_npc_color_t c)",
                "{",
                "    fprintf(stdout,",
                '            "{\\"a\\":%lld,\\"b\\":%lld,\\"g\\":%lld,\\"packed\\":%lld,\\"r\\":%lld}",',
                "            (long long)c.a, (long long)c.b, (long long)c.g, (long long)c.packed,",
                "            (long long)c.r);",
                "}",
                "",
                "static void write_rect(tr_npc_rect_t r)",
                "{",
                "    fprintf(stdout,",
                '            "{\\"height\\":%lld,\\"width\\":%lld,\\"x\\":%lld,\\"y\\":%lld}",',
                "            (long long)r.height, (long long)r.width, (long long)r.x, (long long)r.y);",
                "}",
                "",
                "static void write_multf32(tr_npc_multf32_t m)",
                "{",
                "    fputs(\"{\\\"value\\\":\", stdout);",
                "    write_f32(m.value);",
                "    fputc('}', stdout);",
                "}",
                "",
                "static void write_globals(tr_npc_globals_t g)",
                "{",
                "    if (g.is_null) {",
                "        fputs(\"null\", stdout);",
                "        return;",
                "    }",
                "    fputs(\"{\\\"clr_type\\\":\", stdout);",
                "    write_json_string(g.clr_type);",
                "    fputc('}', stdout);",
                "}",
                "",
                "static void write_entity_source(tr_npc_entity_source_t e)",
                "{",
                "    fputs(\"{\\\"clr_type\\\":\", stdout);",
                "    write_json_string(e.clr_type);",
                "    fputs(\",\\\"context\\\":\", stdout);",
                "    write_json_string(e.context);",
                "    fputc('}', stdout);",
                "}",
                "",
                "static void write_sound(tr_npc_sound_style_t s)",
                "{",
                "    uint32_t i;",
                "    if (s.is_null) {",
                "        fputs(\"null\", stdout);",
                "        return;",
                "    }",
                "    fputs(\"{\\\"identifier\\\":\", stdout);",
                "    write_json_string(s.identifier);",
                '    fprintf(stdout, ",\\"is_looped\\":%s", s.is_looped ? "true" : "false");',
                '    fprintf(stdout, ",\\"limits_are_per_variant\\":%s",',
                '            s.limits_are_per_variant ? "true" : "false");',
                '    fprintf(stdout, ",\\"max_instances\\":%lld", (long long)s.max_instances);',
                '    fprintf(stdout, ",\\"pause_behavior\\":%lld", (long long)s.pause_behavior);',
                "    fputs(\",\\\"pitch\\\":\", stdout);",
                "    write_f32(s.pitch);",
                "    fputs(\",\\\"pitch_variance\\\":\", stdout);",
                "    write_f32(s.pitch_variance);",
                '    fprintf(stdout, ",\\"play_only_if_focused\\":%s",',
                '            s.play_only_if_focused ? "true" : "false");',
                '    fprintf(stdout, ",\\"reroll_attempts\\":%lld", (long long)s.reroll_attempts);',
                '    fprintf(stdout, ",\\"sound_limit_behavior\\":%lld", (long long)s.sound_limit_behavior);',
                "    fputs(\",\\\"sound_path\\\":\", stdout);",
                "    write_json_string(s.sound_path);",
                '    fprintf(stdout, ",\\"type\\":%lld", (long long)s.type);',
                "    fputs(\",\\\"variants\\\":\", stdout);",
                "    if (s.variants_is_null)",
                "        fputs(\"null\", stdout);",
                "    else {",
                "        fputc('[', stdout);",
                "        for (i = 0; i < s.variants_count; i++) {",
                "            if (i)",
                "                fputc(',', stdout);",
                '            fprintf(stdout, "%lld", (long long)s.variants[i]);',
                "        }",
                "        fputc(']', stdout);",
                "    }",
                "    fputs(\",\\\"variants_weights\\\":\", stdout);",
                "    if (s.variants_weights_is_null)",
                "        fputs(\"null\", stdout);",
                "    else {",
                "        fputc('[', stdout);",
                "        for (i = 0; i < s.variants_weights_count; i++) {",
                "            if (i)",
                "                fputc(',', stdout);",
                "            write_f32_bits(s.variants_weights_bits[i]);",
                "        }",
                "        fputc(']', stdout);",
                "    }",
                "    fputs(\",\\\"volume\\\":\", stdout);",
                "    write_f32(s.volume);",
                "    fputc('}', stdout);",
                "}",
                "",
                "typedef uint32_t (*tr_npc_count_fn)(int32_t id);",
                "typedef int (*tr_npc_bool_at_fn)(int32_t id, uint32_t i);",
                "typedef int64_t (*tr_npc_int_at_fn)(int32_t id, uint32_t i);",
                "typedef uint32_t (*tr_npc_f32_at_fn)(int32_t id, uint32_t i);",
                "typedef tr_npc_vec2_t (*tr_npc_vec2_at_fn)(int32_t id, uint32_t i);",
                "",
                "static void write_bool_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_bool_at_fn at_fn)",
                "{",
                "    uint32_t n = count_fn(id);",
                "    uint32_t i;",
                "    fputc('[', stdout);",
                "    for (i = 0; i < n; i++) {",
                "        if (i)",
                "            fputc(',', stdout);",
                '        fputs(at_fn(id, i) ? "true" : "false", stdout);',
                "    }",
                "    fputc(']', stdout);",
                "}",
                "",
                "static void write_int_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_int_at_fn at_fn)",
                "{",
                "    uint32_t n = count_fn(id);",
                "    uint32_t i;",
                "    fputc('[', stdout);",
                "    for (i = 0; i < n; i++) {",
                "        if (i)",
                "            fputc(',', stdout);",
                '        fprintf(stdout, "%lld", (long long)at_fn(id, i));',
                "    }",
                "    fputc(']', stdout);",
                "}",
                "",
                "static void write_f32_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_f32_at_fn at_fn)",
                "{",
                "    uint32_t n = count_fn(id);",
                "    uint32_t i;",
                "    fputc('[', stdout);",
                "    for (i = 0; i < n; i++) {",
                "        if (i)",
                "            fputc(',', stdout);",
                "        write_f32_bits(at_fn(id, i));",
                "    }",
                "    fputc(']', stdout);",
                "}",
                "",
                "static void write_vec2_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_vec2_at_fn at_fn)",
                "{",
                "    uint32_t n = count_fn(id);",
                "    uint32_t i;",
                "    fputc('[', stdout);",
                "    for (i = 0; i < n; i++) {",
                "        if (i)",
                "            fputc(',', stdout);",
                "        write_vec2(at_fn(id, i));",
                "    }",
                "    fputc(']', stdout);",
                "}",
                "",
                "static void print_row(int32_t id)",
                "{",
                "    g_first = 1;",
                "    fputc('{', stdout);",
            ]
        )
        self.dumpc.extend(self.print_stmts)
        self.dumpc.extend(
            [
                "    fputc('}', stdout);",
                "}",
                "",
                "int main(void)",
                "{",
                "    uint32_t i;",
                "    uint32_t n = tr_npc_defaults_row_count();",
                "    if (n != (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT)",
                "        return 1;",
                "    for (i = 0; i < n; i++) {",
                "        print_row(tr_npc_defaults_id_at(i));",
                "        fputc('\\n', stdout);",
                "    }",
                "    return 0;",
                "}",
                "",
            ]
        )

    def finish_header(self) -> None:
        self.hdr.extend(self.accessor_decls)
        self.hdr.extend(["", "#endif", ""])

    def assemble_src(self) -> None:
        # String table must be emitted before accessor defs that reference k_str,
        # but after we know all strings. f32 lookup also needs k_str.
        body = self.src[:]
        self.src = [
            "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */",
            "",
            '#include "terraria/tables/npc_defaults.h"',
            "",
            "#include <stdlib.h>",
            "#include <string.h>",
            "",
        ]
        self.strtab.emit(self.src, "k_str")
        # drop the old preamble from body (first include block)
        # body starts with the same preamble we already re-emitted.
        # Find first non-preamble line: static helpers after includes.
        start = 0
        for i, line in enumerate(body):
            if line.startswith("static uint32_t row_index") or line.startswith("static const"):
                start = i
                break
        self.src.extend(body[start:])
        self.src.extend(self.accessor_defs)

    def write(self, hdr: Path, src: Path, dump_c: Path) -> None:
        hdr.parent.mkdir(parents=True, exist_ok=True)
        src.parent.mkdir(parents=True, exist_ok=True)
        dump_c.parent.mkdir(parents=True, exist_ok=True)
        hdr.write_text("\n".join(self.hdr), encoding="utf-8")
        src.write_text("\n".join(self.src), encoding="utf-8")
        dump_c.write_text("\n".join(self.dumpc), encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump", required=True)
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--src", required=True)
    ap.add_argument("--hdr", required=True)
    ap.add_argument("--dump-c", required=True)
    args = ap.parse_args()
    dump_path = Path(args.dump)
    man_path = Path(args.manifest)
    if not dump_path.is_file():
        fail("dump not found: %s" % dump_path)
    if not man_path.is_file():
        fail("manifest not found: %s" % man_path)
    dump_sha = sha256_file(dump_path)
    rows, f32_tok, f64_tok = load_dump(dump_path)
    load_manifest(man_path, dump_path, dump_sha, len(rows))
    gen = Gen(rows, f32_tok, f64_tok, dump_sha)
    gen.infer()
    gen.emit_preamble()
    gen.emit_index_helpers()
    gen.emit_fields()
    # f32 lookup after fields so used bits are known; string table after that.
    gen.emit_f32_lookup()
    gen.assemble_src()
    gen.finish_header()
    gen.emit_dump_c()
    gen.write(Path(args.hdr), Path(args.src), Path(args.dump_c))
    sys.stderr.write(
        "PASS gen_npc_defaults rows=%d sha256=%s src=%d hdr=%d dump_c=%d skipped=%d\n"
        % (
            len(rows),
            dump_sha,
            Path(args.src).stat().st_size,
            Path(args.hdr).stat().st_size,
            Path(args.dump_c).stat().st_size,
            len(SKIPPED),
        )
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
