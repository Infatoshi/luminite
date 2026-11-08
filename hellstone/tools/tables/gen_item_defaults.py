#!/usr/bin/env python3
"""Generate hellstone item default tables from the oracle JSONL dump.

No hand-typed values. Unknown dump fields fail closed unless listed in SKIPPED.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
from collections import OrderedDict
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

# Fields present in the dump that this generator cannot represent.
# key is the dump JSON key (verbatim). value is the reason.
# The check script fails if a dump key is missing from C output and is not here.
SKIPPED = {
    # Every dump field is represented.
}

DUMP_DEFAULT = (
    LUMINITE_ROOT + "/out/cs/tables/dump_entities/item_defaults.jsonl"
)
MANIFEST_DEFAULT = (
    LUMINITE_ROOT + "/out/cs/tables/dump_entities/manifest.json"
)

BACKING_RE = re.compile(r"^<(.*)>k__BackingField$")
FN_PREFIX = "tr_item_defaults_"
NULL_U8 = 255
NULL_U16 = 65535


def c_ident(key: str) -> str:
    m = BACKING_RE.fullmatch(key)
    if m:
        key = m.group(1)
    key = key.lstrip("_")
    key = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", key)
    key = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", key)
    ident = key.lower()
    if not ident:
        raise SystemExit("empty C identifier for key")
    if ident[0].isdigit():
        ident = "n_" + ident
    return ident


def is_f32(v) -> bool:
    return (
        isinstance(v, dict)
        and "bits" in v
        and "value" in v
        and set(v.keys()) == {"bits", "value"}
    )


def parse_bits32(v) -> int:
    bits = v["bits"]
    if not isinstance(bits, str) or len(bits) != 8:
        raise SystemExit(f"bad f32 bits {bits!r}")
    return int(bits, 16)


def classify_leaf(values):
    """Return a type tag covering every value in values."""
    has_null = False
    kinds = set()
    obj_keys = None
    for v in values:
        if v is None:
            has_null = True
            continue
        if isinstance(v, bool):
            kinds.add("bool")
        elif isinstance(v, int):
            kinds.add("int")
        elif isinstance(v, str):
            kinds.add("str")
        elif isinstance(v, list):
            kinds.add("list")
        elif is_f32(v):
            kinds.add("f32")
        elif isinstance(v, dict):
            kinds.add("obj")
            ks = tuple(v.keys())
            if obj_keys is None:
                obj_keys = ks
            elif ks != obj_keys:
                raise SystemExit(f"object key mismatch {obj_keys} vs {ks}")
        else:
            raise SystemExit(f"unsupported dump value type {type(v).__name__}")
    if not kinds:
        return "null", has_null, obj_keys
    if len(kinds) > 1:
        # nullable mixes null with one kind; two non-null kinds fail.
        raise SystemExit(f"mixed dump types {kinds}")
    return kinds.pop(), has_null, obj_keys


def json_canon(v) -> str:
    return json.dumps(v, sort_keys=True, separators=(",", ":"), ensure_ascii=False)


def int_ctype(mn: int, mx: int) -> str:
    if mn >= 0 and mx <= 255:
        return "uint8_t"
    if mn >= -128 and mx <= 127:
        return "int8_t"
    if mn >= 0 and mx <= 65535:
        return "uint16_t"
    if mn >= -32768 and mx <= 32767:
        return "int16_t"
    if mn >= 0 and mx <= 0xFFFFFFFF:
        return "uint32_t"
    if mn >= -2147483648 and mx <= 2147483647:
        return "int32_t"
    raise SystemExit(f"int range {mn}..{mx} does not fit C32")


def ret_ctype(storage: str) -> str:
    if storage in ("uint8_t", "int8_t", "uint16_t", "int16_t", "int32_t"):
        return "int32_t"
    if storage == "uint32_t":
        return "uint32_t"
    raise SystemExit(f"bad storage {storage}")


def intern_worth(n: int, nunique: int, value_bytes: int) -> bool:
    if nunique <= 1:
        return False
    index_bytes = 1 if nunique <= 255 else 2
    intern_cost = nunique * value_bytes + n * index_bytes
    raw_cost = n * value_bytes
    return intern_cost < raw_cost


class Strings:
    def __init__(self):
        self._s2i = {}
        self._items = []

    def add(self, s: str) -> int:
        i = self._s2i.get(s)
        if i is not None:
            return i
        i = len(self._items)
        self._s2i[s] = i
        self._items.append(s)
        return i

    def __len__(self):
        return len(self._items)

    def items(self):
        return self._items


class Col:
    """One generated column with accessors."""

    def __init__(self, key, ident):
        self.key = key
        self.ident = ident
        self.kind = None
        self.nullable = False
        self.constant = False
        self.const_py = None
        self.storage = None
        self.ret = None
        self.values = None  # per-row payload
        self.unique = None
        self.index = None
        self.children = None  # list[Col] for interned/flattened objects
        self.list_null = None
        self.list_off = None
        self.list_cnt = None
        self.list_pool = None
        self.unsigned_ret = False
        self.null_sent = None
        self._idx_t = None


def analyze_field(key: str, ident: str, values: list, strings: Strings, n: int) -> Col:
    col = Col(key, ident)
    kind, has_null, obj_keys = classify_leaf(values)
    col.kind = kind
    col.nullable = has_null
    present = [v for v in values if v is not None]

    if kind == "null":
        col.constant = True
        col.nullable = True
        col.const_py = None
        return col

    if kind == "bool":
        if has_null:
            raise SystemExit(f"{key}: nullable bool not supported")
        u = set(values)
        if len(u) == 1:
            col.constant = True
            col.const_py = True if next(iter(u)) else False
        else:
            col.values = [1 if v else 0 for v in values]
            col.storage = "bit"
        col.ret = "bool"
        return col

    if kind == "int":
        if has_null:
            # intern null as sentinel via nullable int index, or store present+value
            uniq = []
            u2i = {}
            index = []
            for v in values:
                token = None if v is None else int(v)
                if token not in u2i:
                    u2i[token] = len(uniq)
                    uniq.append(token)
                index.append(u2i[token])
            col.unique = uniq
            col.index = index
            col.storage = "uint8_t" if len(uniq) <= 255 else "uint16_t"
            col.ret = "int32_t"
            col.nullable = True
            nums = [int(v) for v in present]
            # value accessor returns int32
            return col
        ints = [int(v) for v in values]
        mn, mx = min(ints), max(ints)
        storage = int_ctype(mn, mx)
        col.storage = storage
        col.ret = ret_ctype(storage)
        col.unsigned_ret = col.ret == "uint32_t"
        u = set(ints)
        if len(u) == 1:
            col.constant = True
            col.const_py = ints[0]
            return col
        value_bytes = {"uint8_t": 1, "int8_t": 1, "uint16_t": 2, "int16_t": 2, "uint32_t": 4, "int32_t": 4}[storage]
        if intern_worth(n, len(u), value_bytes):
            uniq = []
            u2i = {}
            index = []
            for v in ints:
                if v not in u2i:
                    u2i[v] = len(uniq)
                    uniq.append(v)
                index.append(u2i[v])
            col.unique = uniq
            col.index = index
        else:
            col.values = ints
        return col

    if kind == "f32":
        if has_null:
            raise SystemExit(f"{key}: nullable f32 not supported")
        bits = [parse_bits32(v) for v in values]
        u = set(bits)
        col.storage = "uint32_t"
        col.ret = "uint32_t"
        if len(u) == 1:
            col.constant = True
            col.const_py = bits[0]
            return col
        if intern_worth(n, len(u), 4):
            uniq = []
            u2i = {}
            index = []
            for v in bits:
                if v not in u2i:
                    u2i[v] = len(uniq)
                    uniq.append(v)
                index.append(u2i[v])
            col.unique = uniq
            col.index = index
        else:
            col.values = bits
        return col

    if kind == "str":
        idxs = []
        for v in values:
            if v is None:
                idxs.append(NULL_U16)
            else:
                if not isinstance(v, str):
                    raise SystemExit(f"{key}: non-string")
                idxs.append(strings.add(v))
        col.index = idxs
        col.storage = "uint16_t"
        col.ret = "const char *"
        col.nullable = has_null or True  # pointer may be used as nullable
        # if never null, still return const char *
        col.nullable = has_null
        if not has_null:
            uset = set(values)
            if len(uset) == 1:
                col.constant = True
                col.const_py = next(iter(uset))
                col.index = None
        return col

    if kind == "list":
        # only int lists (or empty) appear
        pool = []
        offs = []
        cnts = []
        is_null = []
        any_null = False
        elem_kind = None
        for v in values:
            if v is None:
                any_null = True
                is_null.append(1)
                offs.append(0)
                cnts.append(0)
                continue
            is_null.append(0)
            if not isinstance(v, list):
                raise SystemExit(f"{key}: expected list")
            if v:
                ek = classify_leaf(v)[0]
                if ek != "int":
                    raise SystemExit(f"{key}: list elem {ek} not supported")
                if elem_kind is None:
                    elem_kind = ek
            offs.append(len(pool))
            cnts.append(len(v))
            for x in v:
                if isinstance(x, bool) or not isinstance(x, int):
                    raise SystemExit(f"{key}: list elem not int")
                pool.append(int(x))
        col.kind = "list"
        col.nullable = any_null
        col.list_null = is_null if any_null else None
        col.list_off = offs
        col.list_cnt = cnts
        col.list_pool = pool
        col.ret = "list"
        # constant empty?
        if not any_null and all(c == 0 for c in cnts):
            col.constant = True
            col.const_py = []
        return col

    if kind == "obj":
        # Intern non-null objects. Null uses a sentinel so children never
        # see a None parent row.
        uniq_json = OrderedDict()
        uniq_objs = []
        index = []
        for v in values:
            if v is None:
                index.append(-1)
                continue
            token = json_canon(v)
            if token not in uniq_json:
                uniq_json[token] = len(uniq_objs)
                uniq_objs.append(v)
            index.append(uniq_json[token])
        nunique = len(uniq_objs)
        if nunique == 0:
            raise SystemExit(f"{key}: object field has no non-null value")
        if has_null:
            storage = "uint8_t" if nunique <= 255 else "uint16_t"
            null_sent = NULL_U8 if storage == "uint8_t" else NULL_U16
        else:
            storage = "uint8_t" if nunique <= 256 else "uint16_t"
            null_sent = None
        index_out = []
        for i in index:
            if i < 0:
                index_out.append(null_sent)
            else:
                index_out.append(i)
        col.unique = uniq_objs
        col.index = index_out
        col.nullable = has_null
        col.storage = storage
        col.null_sent = null_sent
        sample = uniq_objs[0]
        children = []
        for ck in sample.keys():
            child_vals = []
            for obj in uniq_objs:
                if ck not in obj:
                    raise SystemExit(f"{key}: missing child {ck}")
                child_vals.append(obj[ck])
            child = analyze_field(
                ck, ident + "_" + c_ident(ck), child_vals, strings, nunique
            )
            children.append(child)
        col.children = children
        if nunique == 1 and not has_null:
            col.constant = True
            col.const_py = uniq_objs[0]
        return col

    raise SystemExit(f"{key}: unhandled kind {kind}")


def emit_array(lines, ctype, name, values, fmt):
    n = len(values)
    if n == 0:
        lines.append(f"static const {ctype} {name}[1] = {{0}};\n")
        return
    lines.append(f"static const {ctype} {name}[{n}] = {{\n")
    width = 32
    for i in range(0, n, width):
        chunk = values[i : i + width]
        lines.append("\t" + ",".join(fmt(v) for v in chunk) + ",\n")
    lines.append("};\n")


def emit_bits(lines, name, bools):
    n = len(bools)
    nbytes = (n + 7) // 8
    blob = bytearray(nbytes)
    for i, v in enumerate(bools):
        if v:
            blob[i >> 3] |= 1 << (i & 7)
    emit_array(lines, "uint8_t", name, blob, lambda x: str(int(x)))


def fmt_int(v):
    return str(int(v))


def fmt_u32(v):
    return f"{int(v)}u"


def require_fn(ident):
    return f"{FN_PREFIX}require"


def write_string_table(lines, strings: Strings):
    items = strings.items()
    raw = bytearray()
    offs = []
    for s in items:
        offs.append(len(raw))
        enc = s.encode("utf-8")
        raw.extend(enc)
        raw.append(0)
    if not raw:
        raw.append(0)
        offs = [0] if not items else offs
    lines.append(f"static const uint32_t {FN_PREFIX}str_count = {len(items)}u;\n")
    emit_array(lines, "uint32_t", f"{FN_PREFIX}str_off", offs if offs else [0], fmt_u32)
    emit_array(lines, "uint8_t", f"{FN_PREFIX}str_bytes", raw, lambda x: str(int(x)))
    lines.append(
        "static const char *"
        f"{FN_PREFIX}str_at(uint32_t idx)\n"
        "{\n"
        f"\tif (idx == {NULL_U16}u)\n"
        "\t\treturn NULL;\n"
        f"\tif (idx >= {FN_PREFIX}str_count)\n"
        "\t\tabort();\n"
        f"\treturn (const char *)({FN_PREFIX}str_bytes + {FN_PREFIX}str_off[idx]);\n"
        "}\n"
    )


def emit_index_lookup(storage, name, idx_expr):
    if storage == "uint8_t":
        return f"{name}[{idx_expr}]"
    return f"{name}[{idx_expr}]"


def write_col_data(lines, col: Col, n: int, prefix_values_are_unique: bool):
    """Emit static arrays for a column. If prefix_values_are_unique, col.values
    length is unique-count not row-count (used for interned object children)."""
    nm = col.ident
    if col.kind == "null" or (col.constant and col.kind != "obj" and col.kind != "list"):
        return
    if col.kind == "bool" and not col.constant:
        emit_bits(lines, kname(nm, "_bits"), col.values)
        return
    if col.kind == "int" and col.nullable:
        emit_array(
            lines,
            "int32_t",
            kname(nm, "_uniq"),
            [0 if v is None else v for v in col.unique],
            fmt_int,
        )
        emit_array(
            lines,
            "uint8_t",
            kname(nm, "_null"),
            [1 if v is None else 0 for v in col.unique],
            fmt_int,
        )
        emit_array(lines, col.storage, kname(nm, "_idx"), col.index, fmt_int)
        return
    if col.kind == "int" and not col.constant:
        if col.unique is not None:
            uniq_ctype = "uint32_t" if col.unsigned_ret else "int32_t"
            emit_array(
                lines,
                uniq_ctype,
                kname(nm, "_uniq"),
                col.unique,
                fmt_u32 if col.unsigned_ret else fmt_int,
            )
            idx_t = "uint8_t" if len(col.unique) <= 255 else "uint16_t"
            emit_array(lines, idx_t, kname(nm, "_idx"), col.index, fmt_int)
            col._idx_t = idx_t
        else:
            ctype = col.storage
            fmt = fmt_u32 if ctype == "uint32_t" else fmt_int
            emit_array(lines, ctype, kname(nm), col.values, fmt)
        return
    if col.kind == "f32" and not col.constant:
        if col.unique is not None:
            emit_array(lines, "uint32_t", kname(nm, "_uniq"), col.unique, fmt_u32)
            idx_t = "uint8_t" if len(col.unique) <= 255 else "uint16_t"
            emit_array(lines, idx_t, kname(nm, "_idx"), col.index, fmt_int)
            col._idx_t = idx_t
        else:
            emit_array(lines, "uint32_t", kname(nm), col.values, fmt_u32)
        return
    if col.kind == "str" and not col.constant:
        emit_array(lines, "uint16_t", kname(nm, "_idx"), col.index, fmt_int)
        return
    if col.kind == "list":
        if col.list_null is not None:
            emit_bits(lines, kname(nm, "_isnull"), col.list_null)
        if not col.constant:
            emit_array(lines, "uint32_t", kname(nm, "_off"), col.list_off, fmt_u32)
            emit_array(lines, "uint16_t", kname(nm, "_cnt"), col.list_cnt, fmt_int)
        pool = col.list_pool if col.list_pool else [0]
        emit_array(lines, "int32_t", kname(nm, "_pool"), pool, fmt_int)
        return
    if col.kind == "obj":
        idx_t = col.storage
        if not col.constant:
            emit_array(lines, idx_t, kname(nm, "_idx"), col.index, fmt_int)
        for ch in col.children:
            write_col_data(lines, ch, len(col.unique), True)
        return


def emit_require(lines):
    lines.append(
        "static void "
        f"{FN_PREFIX}require(uint32_t id)\n"
        "{\n"
        "\tif (id >= (uint32_t)TR_ITEM_DEFAULTS_COUNT)\n"
        "\t\tabort();\n"
        "}\n\n"
    )


def accessor_is_null_name(col: Col) -> str:
    return f"{FN_PREFIX}{col.ident}_is_null"


def accessor_name(col: Col) -> str:
    if col.kind == "f32":
        return f"{FN_PREFIX}{col.ident}_bits"
    if col.kind == "list":
        return f"{FN_PREFIX}{col.ident}"
    return f"{FN_PREFIX}{col.ident}"


def kname(ident: str, suffix: str = "") -> str:
    return f"k_{ident}{suffix}"


def resolve_row_index(unique_parent):
    """C statements that set uint32_t u to the column index for this row."""
    parts = [f"\t{FN_PREFIX}require(id);\n"]
    if unique_parent is None:
        parts.append("\tuint32_t u = id;\n")
        return "".join(parts)
    p = unique_parent
    if p.constant:
        parts.append("\tuint32_t u = 0u;\n")
        return "".join(parts)
    parts.append(f"\tuint32_t u = {kname(p.ident, '_idx')}[id];\n")
    if p.nullable and p.null_sent is not None:
        parts.append(f"\tif (u == {p.null_sent}u)\n\t\tabort();\n")
    return "".join(parts)


def write_col_accessors(lines, decls, col: Col, unique_parent=None):
    """Emit accessor functions. unique_parent is the interned object column
    when this column is stored per unique parent object."""
    ident = col.ident
    idx = resolve_row_index(unique_parent)

    if col.kind == "null":
        decls.append(f"bool {accessor_is_null_name(col)}(uint32_t id);")
        lines.append(
            f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
            "{\n"
            f"\t{FN_PREFIX}require(id);\n"
            "\treturn true;\n"
            "}\n\n"
        )
        return

    if col.kind == "bool":
        decls.append(f"bool {accessor_name(col)}(uint32_t id);")
        if col.constant:
            val = "true" if col.const_py else "false"
            lines.append(
                f"bool {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                "\t(void)u;\n"
                f"\treturn {val};\n"
                "}\n\n"
            )
            return
        lines.append(
            f"bool {accessor_name(col)}(uint32_t id)\n"
            "{\n"
            f"{idx}"
            f"\treturn ({kname(ident, '_bits')}[u >> 3] >> (u & 7u)) & 1u;\n"
            "}\n\n"
        )
        return

    if col.kind == "int" and col.nullable:
        decls.append(f"bool {accessor_is_null_name(col)}(uint32_t id);")
        decls.append(f"int32_t {accessor_name(col)}(uint32_t id);")
        lines.append(
            f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
            "{\n"
            f"{idx}"
            f"\tuint32_t i = {kname(ident, '_idx')}[u];\n"
            f"\treturn {kname(ident, '_null')}[i] != 0;\n"
            "}\n\n"
        )
        lines.append(
            f"int32_t {accessor_name(col)}(uint32_t id)\n"
            "{\n"
            f"{idx}"
            f"\tuint32_t i = {kname(ident, '_idx')}[u];\n"
            f"\tif ({kname(ident, '_null')}[i] != 0)\n"
            "\t\tabort();\n"
            f"\treturn {kname(ident, '_uniq')}[i];\n"
            "}\n\n"
        )
        return

    if col.kind == "int":
        ret = col.ret
        decls.append(f"{ret} {accessor_name(col)}(uint32_t id);")
        if col.constant:
            if col.unsigned_ret:
                lit = f"{int(col.const_py)}u"
            else:
                lit = str(int(col.const_py))
            lines.append(
                f"{ret} {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                "\t(void)u;\n"
                f"\treturn ({ret})({lit});\n"
                "}\n\n"
            )
            return
        if col.unique is not None:
            lines.append(
                f"{ret} {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\tuint32_t i = {kname(ident, '_idx')}[u];\n"
                f"\treturn {kname(ident, '_uniq')}[i];\n"
                "}\n\n"
            )
        else:
            cast = f"({ret})" if ret != col.storage else ""
            lines.append(
                f"{ret} {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\treturn {cast}({kname(ident)}[u]);\n"
                "}\n\n"
            )
        return

    if col.kind == "f32":
        decls.append(f"uint32_t {accessor_name(col)}(uint32_t id);")
        if col.constant:
            lines.append(
                f"uint32_t {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                "\t(void)u;\n"
                f"\treturn {int(col.const_py)}u;\n"
                "}\n\n"
            )
            return
        if col.unique is not None:
            lines.append(
                f"uint32_t {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\tuint32_t i = {kname(ident, '_idx')}[u];\n"
                f"\treturn {kname(ident, '_uniq')}[i];\n"
                "}\n\n"
            )
        else:
            lines.append(
                f"uint32_t {accessor_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\treturn {kname(ident)}[u];\n"
                "}\n\n"
            )
        return

    if col.kind == "str":
        decls.append(f"const char *{accessor_name(col)}(uint32_t id);")
        if col.constant:
            raise SystemExit("constant str should have been lowered to index table")
        lines.append(
            f"const char *{accessor_name(col)}(uint32_t id)\n"
            "{\n"
            f"{idx}"
            f"\treturn {FN_PREFIX}str_at({kname(ident, '_idx')}[u]);\n"
            "}\n\n"
        )
        if col.nullable:
            decls.append(f"bool {accessor_is_null_name(col)}(uint32_t id);")
            lines.append(
                f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\treturn {kname(ident, '_idx')}[u] == {NULL_U16}u;\n"
                "}\n\n"
            )
        return

    if col.kind == "list":
        decls.append(
            f"void {accessor_name(col)}(uint32_t id, uint32_t *offset, uint32_t *count);"
        )
        decls.append(f"const int32_t *{accessor_name(col)}_pool(void);")
        if col.nullable:
            decls.append(f"bool {accessor_is_null_name(col)}(uint32_t id);")
            lines.append(
                f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
                "{\n"
                f"{idx}"
                f"\treturn ({kname(ident, '_isnull')}[u >> 3] >> (u & 7u)) & 1u;\n"
                "}\n\n"
            )
        if col.constant:
            lines.append(
                f"void {accessor_name(col)}(uint32_t id, uint32_t *offset, uint32_t *count)\n"
                "{\n"
                f"{idx}"
                "\t(void)u;\n"
                "\tif (offset)\n"
                "\t\t*offset = 0u;\n"
                "\tif (count)\n"
                "\t\t*count = 0u;\n"
                "}\n\n"
            )
        else:
            lines.append(
                f"void {accessor_name(col)}(uint32_t id, uint32_t *offset, uint32_t *count)\n"
                "{\n"
                f"{idx}"
                "\tif (offset)\n"
                f"\t\t*offset = {kname(ident, '_off')}[u];\n"
                "\tif (count)\n"
                f"\t\t*count = {kname(ident, '_cnt')}[u];\n"
                "}\n\n"
            )
        lines.append(
            f"const int32_t *{accessor_name(col)}_pool(void)\n"
            "{\n"
            f"\treturn {kname(ident, '_pool')};\n"
            "}\n\n"
        )
        return

    if col.kind == "obj":
        if col.nullable:
            decls.append(f"bool {accessor_is_null_name(col)}(uint32_t id);")
            if col.constant:
                val = "true" if col.const_py is None else "false"
                lines.append(
                    f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
                    "{\n"
                    f"\t{FN_PREFIX}require(id);\n"
                    f"\treturn {val};\n"
                    "}\n\n"
                )
            else:
                sent = col.null_sent
                lines.append(
                    f"bool {accessor_is_null_name(col)}(uint32_t id)\n"
                    "{\n"
                    f"\t{FN_PREFIX}require(id);\n"
                    f"\treturn {kname(ident, '_idx')}[id] == {sent}u;\n"
                    "}\n\n"
                )
        for ch in col.children:
            write_col_accessors(lines, decls, ch, unique_parent=col)
        return
    raise SystemExit(f"no accessor for {col.key} kind={col.kind}")


def fix_constant_strings(col: Col, strings: Strings):
    """Lower constant strings to the string table so accessors stay uniform."""
    if col.kind == "str" and col.constant:
        idx = strings.add(col.const_py)
        col.constant = False
        col.index = None
        col._const_str_idx = idx
    if col.kind == "obj" and col.children:
        for ch in col.children:
            fix_constant_strings(ch, strings)


def lower_const_str_accessors():
    pass


def rewrite_str_constants(col: Col, n_parent: int):
    """Turn constant strings into a single-index lookup via a replicated index
    or a dedicated constant accessor. We emit a one-element index used for all
    rows by storing const idx in accessor."""
    if col.kind == "str" and hasattr(col, "_const_str_idx"):
        pass
    if col.children:
        for ch in col.children:
            rewrite_str_constants(ch, n_parent)


def write_str_accessors_fixed(lines, decls, col, strings):
    pass


# Rebuild accessor emission for constant strings after lowering.
def patch_str_constant_emit(lines, decls, col: Col, need_require=True, unique_parent=None):
    pass


def emit_header(path, sha, count, decls, keys):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    body = []
    body.append("/* Generated from item_defaults.jsonl. Do not hand-edit. */\n")
    body.append("#ifndef TERRARIA_TABLES_ITEM_DEFAULTS_H\n")
    body.append("#define TERRARIA_TABLES_ITEM_DEFAULTS_H\n\n")
    body.append("#include <stdbool.h>\n")
    body.append("#include <stdint.h>\n\n")
    body.append(f"enum {{\n\tTR_ITEM_DEFAULTS_COUNT = {count}\n}};\n\n")
    body.append(f'#define TR_ITEM_DEFAULTS_DUMP_SHA256 "{sha}"\n\n')
    body.append("uint32_t tr_item_defaults_count(void);\n")
    body.append("const char *tr_item_defaults_dump_sha256(void);\n")
    body.append("/* Fail closed: id >= TR_ITEM_DEFAULTS_COUNT aborts. */\n\n")
    for d in decls:
        body.append(d + "\n")
    body.append("\n#endif\n")
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(body))


def emit_c(path, sha, count, cols, strings: Strings, decls_holder):
    lines = []
    lines.append("/* Generated from item_defaults.jsonl. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/item_defaults.h"\n\n')
    lines.append("#include <stdlib.h>\n\n")
    emit_require(lines)
    lines.append(
        "uint32_t tr_item_defaults_count(void)\n"
        "{\n"
        "\treturn (uint32_t)TR_ITEM_DEFAULTS_COUNT;\n"
        "}\n\n"
        "const char *tr_item_defaults_dump_sha256(void)\n"
        "{\n"
        "\treturn TR_ITEM_DEFAULTS_DUMP_SHA256;\n"
        "}\n\n"
    )
    write_string_table(lines, strings)
    lines.append("\n")
    for col in cols:
        write_col_data(lines, col, count, False)
        lines.append("\n")
    decls = []
    decls.append("uint32_t tr_item_defaults_count(void);")
    decls.append("const char *tr_item_defaults_dump_sha256(void);")
    # drop those two from field decls; header already has them
    field_decls = []
    acc = []
    for col in cols:
        write_col_accessors(acc, field_decls, col)
    lines.extend(acc)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(lines))
    decls_holder.extend(field_decls)


def c_escape_key(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def emit_dump_write_col(lines, col: Col, indent: str, first_var: str):
    key = c_escape_key(col.key)
    fn = accessor_name(col)
    isn = accessor_is_null_name(col)
    ck = f'comma_key(&{first_var}, "{key}");'
    if col.kind == "null":
        lines.append(f"{indent}{ck}\n")
        lines.append(f"{indent}fputs(\"null\", out);\n")
        return
    if col.kind == "bool":
        lines.append(f"{indent}{ck}\n")
        lines.append(f"{indent}write_bool(out, {fn}(id));\n")
        return
    if col.kind == "int" and col.nullable:
        lines.append(f"{indent}{ck}\n")
        lines.append(f"{indent}if ({isn}(id))\n")
        lines.append(f"{indent}\tfputs(\"null\", out);\n")
        lines.append(f"{indent}else\n")
        lines.append(f"{indent}\twrite_i32(out, {fn}(id));\n")
        return
    if col.kind == "int":
        lines.append(f"{indent}{ck}\n")
        if col.unsigned_ret:
            lines.append(f"{indent}write_u32(out, {fn}(id));\n")
        else:
            lines.append(f"{indent}write_i32(out, {fn}(id));\n")
        return
    if col.kind == "f32":
        lines.append(f"{indent}{ck}\n")
        lines.append(f"{indent}write_f32(out, {fn}(id));\n")
        return
    if col.kind == "str":
        lines.append(f"{indent}{ck}\n")
        if col.nullable:
            lines.append(f"{indent}if ({isn}(id))\n")
            lines.append(f"{indent}\tfputs(\"null\", out);\n")
            lines.append(f"{indent}else\n")
            lines.append(f"{indent}\twrite_str(out, {fn}(id));\n")
        else:
            lines.append(f"{indent}write_str(out, {fn}(id));\n")
        return
    if col.kind == "list":
        off = f"off_{col.ident}"
        cnt = f"cnt_{col.ident}"
        li = f"li_{col.ident}"
        pool = f"pool_{col.ident}"
        lines.append(f"{indent}{ck}\n")
        block = []
        block.append(f"{indent}{{\n")
        block.append(f"{indent}\tuint32_t {off} = 0u;\n")
        block.append(f"{indent}\tuint32_t {cnt} = 0u;\n")
        block.append(f"{indent}\tuint32_t {li};\n")
        block.append(f"{indent}\tconst int32_t *{pool} = {fn}_pool();\n")
        block.append(f"{indent}\t{fn}(id, &{off}, &{cnt});\n")
        block.append(f"{indent}\tfputc('[', out);\n")
        block.append(f"{indent}\tfor ({li} = 0u; {li} < {cnt}; {li}++) {{\n")
        block.append(f"{indent}\t\tif ({li})\n")
        block.append(f"{indent}\t\t\tfputc(',', out);\n")
        block.append(f"{indent}\t\twrite_i32(out, {pool}[{off} + {li}]);\n")
        block.append(f"{indent}\t}}\n")
        block.append(f"{indent}\tfputc(']', out);\n")
        block.append(f"{indent}}}\n")
        if col.nullable:
            lines.append(f"{indent}if ({isn}(id))\n")
            lines.append(f"{indent}\tfputs(\"null\", out);\n")
            lines.append(f"{indent}else\n")
            lines.extend(block)
        else:
            lines.extend(block)
        return
    if col.kind == "obj":
        inner_first = f"first_{col.ident}"
        lines.append(f"{indent}{ck}\n")
        body = []
        body.append(f"{indent}{{\n")
        body.append(f"{indent}\tint {inner_first} = 1;\n")
        body.append(f"{indent}\tfputc('{{', out);\n")
        for ch in col.children:
            emit_dump_write_col(body, ch, indent + "\t", inner_first)
        body.append(f"{indent}\tfputc('}}', out);\n")
        body.append(f"{indent}}}\n")
        if col.nullable:
            lines.append(f"{indent}if ({isn}(id))\n")
            lines.append(f"{indent}\tfputs(\"null\", out);\n")
            lines.append(f"{indent}else\n")
            lines.extend(body)
        else:
            lines.extend(body)
        return
    raise SystemExit(f"dump emit missing kind {col.kind} for {col.key}")


DUMP_HELPERS = r'''
static void comma_key(int *first, const char *key)
{
	if (!*first)
		fputc(',', stdout);
	*first = 0;
	fputc('"', stdout);
	fputs(key, stdout);
	fputs("\":", stdout);
}

static void write_bool(FILE *out, bool v)
{
	fputs(v ? "true" : "false", out);
}

static void write_i32(FILE *out, int32_t v)
{
	fprintf(out, "%" PRId32, v);
}

static void write_u32(FILE *out, uint32_t v)
{
	fprintf(out, "%" PRIu32, v);
}

static void write_str(FILE *out, const char *s)
{
	const unsigned char *p;
	if (!s) {
		fputs("null", out);
		return;
	}
	fputc('"', out);
	for (p = (const unsigned char *)s; *p; p++) {
		unsigned char c = *p;
		switch (c) {
		case '"':
			fputs("\\\"", out);
			break;
		case '\\':
			fputs("\\\\", out);
			break;
		case '\n':
			fputs("\\n", out);
			break;
		case '\r':
			fputs("\\r", out);
			break;
		case '\t':
			fputs("\\t", out);
			break;
		default:
			if (c < 0x20u)
				fprintf(out, "\\u%04x", c);
			else
				fputc((int)c, out);
			break;
		}
	}
	fputc('"', out);
}

static void write_f32(FILE *out, uint32_t bits)
{
	float f;
	char buf[64];
	memcpy(&f, &bits, sizeof(f));
	fprintf(out, "{\"bits\":\"%08x\",\"value\":", bits);
	if (f == 0.0f) {
		fputc('0', out);
	} else {
		snprintf(buf, sizeof(buf), "%.9g", (double)f);
		fputs(buf, out);
	}
	fputc('}', out);
}
'''


def emit_dump_c(path, cols):
    lines = []
    lines.append("/* Prints item default rows as JSONL using public accessors. */\n")
    lines.append('#include "terraria/tables/item_defaults.h"\n\n')
    lines.append("#include <inttypes.h>\n")
    lines.append("#include <stdbool.h>\n")
    lines.append("#include <stdint.h>\n")
    lines.append("#include <stdio.h>\n")
    lines.append("#include <string.h>\n")
    lines.append(DUMP_HELPERS)
    lines.append("\nstatic void write_row(uint32_t id)\n{\n")
    lines.append("\tFILE *out = stdout;\n")
    lines.append("\tint first = 1;\n")
    lines.append("\tfputc('{', out);\n")
    for col in cols:
        emit_dump_write_col(lines, col, "\t", "first")
    lines.append("\tfputc('}', out);\n")
    lines.append("}\n\n")
    lines.append("int main(void)\n{\n")
    lines.append("\tuint32_t id;\n")
    lines.append("\tsetvbuf(stdout, NULL, _IOFBF, 1 << 20);\n")
    lines.append("\tfor (id = 0u; id < (uint32_t)TR_ITEM_DEFAULTS_COUNT; id++) {\n")
    lines.append("\t\twrite_row(id);\n")
    lines.append("\t\tfputc('\\n', stdout);\n")
    lines.append("\t}\n")
    lines.append("\treturn 0;\n")
    lines.append("}\n")
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(lines))


def load_dump(path):
    h = hashlib.sha256()
    rows = []
    keys = None
    with open(path, "rb") as f:
        for raw in f:
            h.update(raw)
            line = raw.decode("utf-8")
            if not line.strip():
                continue
            row = json.loads(line)
            if keys is None:
                keys = list(row.keys())
                if keys != sorted(keys):
                    raise SystemExit("dump keys are not sorted")
            elif list(row.keys()) != keys:
                raise SystemExit(f"dump key mismatch at row {len(rows)}")
            rows.append(row)
    return rows, keys, h.hexdigest()


def fix_str_constants_to_index(col: Col, strings: Strings, n: int):
    if col.kind == "str" and col.constant:
        idx = strings.add(col.const_py)
        col.constant = False
        col.index = [idx] * n
        col.nullable = False
    if col.kind == "obj":
        nu = len(col.unique)
        for ch in col.children:
            fix_str_constants_to_index(ch, strings, nu)


def validate_idents(cols):
    seen = set()

    def walk(col, prefix):
        if col.ident in seen:
            raise SystemExit(f"duplicate C ident {col.ident}")
        seen.add(col.ident)
        if col.children:
            for ch in col.children:
                walk(ch, col.ident)

    for c in cols:
        walk(c, "")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump", default=DUMP_DEFAULT)
    ap.add_argument("--src", required=True)
    ap.add_argument("--hdr", required=True)
    ap.add_argument("--dump-src", default="")
    ap.add_argument("--manifest", default=MANIFEST_DEFAULT)
    args = ap.parse_args()

    rows, keys, sha = load_dump(args.dump)
    n = len(rows)
    if os.path.isfile(args.manifest):
        with open(args.manifest, encoding="utf-8") as f:
            man = json.load(f)
        found = None
        for t in man.get("tables", []):
            if t.get("name") == "item_defaults":
                found = t
                break
        if found:
            if int(found["rows"]) != n:
                raise SystemExit(f"manifest rows {found['rows']} != dump {n}")
            if found.get("sha256") and found["sha256"] != sha:
                raise SystemExit("dump sha256 does not match manifest")

    skipped_unknown = []
    for k in keys:
        if k in SKIPPED:
            continue
    extra_skip = [k for k in SKIPPED if k not in keys]
    if extra_skip:
        raise SystemExit(f"SKIPPED keys not in dump: {extra_skip}")

    strings = Strings()
    cols = []
    idents = set()
    for k in keys:
        if k in SKIPPED:
            continue
        ident = c_ident(k)
        if ident in idents:
            raise SystemExit(f"ident collision {ident} from {k}")
        idents.add(ident)
        vals = [row[k] for row in rows]
        try:
            col = analyze_field(k, ident, vals, strings, n)
        except SystemExit as e:
            raise SystemExit(f"field {k}: {e}") from e
        cols.append(col)

    for col in cols:
        fix_str_constants_to_index(col, strings, n)

    validate_idents(cols)

    decls_holder = []
    emit_c(args.src, sha, n, cols, strings, decls_holder)
    emit_header(args.hdr, sha, n, decls_holder, keys)
    if args.dump_src:
        emit_dump_c(args.dump_src, cols)
    print(
        f"wrote {args.src} {args.hdr} rows={n} sha256={sha} strings={len(strings)} fields={len(cols)} skipped={len(SKIPPED)}",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
