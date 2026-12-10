#!/usr/bin/env python3
"""Generate hellstone shops C table from the oracle dump.

Source of truth: out/cs/tables/dump_world/shops.jsonl
Producer: LuminiteDumpWorld.DumpShops. Do not hand-edit the emitted C.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

# Fields present in the dump that this generator cannot store. The check
# fails if a dump field is omitted without an entry here.
SKIPPED: dict[str, str] = {}

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/shops.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/manifest.json")
DEFAULT_HEADER = Path("include/terraria/tables/shops.h")
DEFAULT_SOURCE = Path("src/tables/shops.c")
DEFAULT_DUMP_C = Path("tests/tables_shops_dump.c")

FIELD_ORIGIN = {
    "condition_fields": (
        "union of ConditionFieldName(entry.Conditions) over ActiveEntries; "
        "TravellingMerchantShop also adds Main.travelShop"
    ),
    "condition_names": "union of ConditionLabel(entry.Conditions) over ActiveEntries",
    "entries": (
        "AbstractNPCShop.ActiveEntries: type from entry.Item.type, "
        "condition_names from Conditions; NPCShop.Entry also dumps "
        "disabled, slot_reserved, conditions_met"
    ),
    "full_name": "AbstractNPCShop.FullName",
    "items": (
        "Chest.SetupShop(FullName, npc) then chest.item[slot] "
        "{shopCustomPrice, shopSpecialCurrency, slot, stack, type}"
    ),
    "npc_type": "AbstractNPCShop.NpcType",
    "shop_name": "AbstractNPCShop.Name",
}

MISSING = object()


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_shops: " + msg)


def is_float_token(value: object) -> bool:
    if not isinstance(value, dict):
        return False
    keys = set(value.keys())
    return keys <= {"bits", "value"} and "bits" in keys and "value" in keys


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
    if v is MISSING:
        return "missing"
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


def classify_list_of_str(path: str, lists: list) -> dict:
    for lst in lists:
        for item in lst:
            if not isinstance(item, str):
                fail(
                    "%s list has unrepresentable element type %s; add to SKIPPED with a reason"
                    % (path, python_kind(item))
                )
    return {"kind": "list_str", "lists": [[str(x) for x in lst] for lst in lists]}


def classify_obj_field(path: str, series: list) -> dict:
    has_missing = any(v is MISSING for v in series)
    present = [v for v in series if v is not MISSING]
    has_null = any(v is None for v in present)
    nonnull = [v for v in present if v is not None]
    types = {python_kind(v) for v in nonnull}

    if not types:
        fail("field %s is always null or missing; add to SKIPPED with a reason" % path)
    if types == {"bool"} and not has_null:
        flags = []
        present_flags = []
        for v in series:
            if v is MISSING:
                present_flags.append(0)
                flags.append(0)
            else:
                present_flags.append(1)
                flags.append(1 if v else 0)
        return {
            "kind": "obool" if has_missing else "bool",
            "optional": has_missing,
            "nullable": False,
            "present": present_flags,
            "values": flags,
        }
    if types == {"int"}:
        ints = []
        present_flags = []
        null_flags = []
        for v in series:
            if v is MISSING:
                present_flags.append(0)
                null_flags.append(1)
                ints.append(0)
            elif v is None:
                present_flags.append(1)
                null_flags.append(1)
                ints.append(0)
            else:
                present_flags.append(1)
                null_flags.append(0)
                ints.append(int(v))
        if has_missing and has_null:
            fail("field %s mixes missing keys and JSON null" % path)
        if has_missing:
            kind = "oint"
        elif has_null:
            kind = "nint"
        else:
            kind = "int"
        return {
            "kind": kind,
            "optional": has_missing,
            "nullable": has_null,
            "present": present_flags,
            "is_null": null_flags,
            "values": ints,
        }
    if types == {"str"} and not has_null and not has_missing:
        return {
            "kind": "str",
            "optional": False,
            "nullable": False,
            "values": [str(v) for v in series],
        }
    if types == {"list"} and not has_null and not has_missing:
        inner = set()
        for lst in nonnull:
            if not isinstance(lst, list):
                fail("field %s expected list" % path)
            for item in lst:
                inner.add(python_kind(item))
        if inner and inner != {"str"}:
            fail(
                "field %s list has unrepresentable element types %s; add to SKIPPED with a reason"
                % (path, sorted(inner))
            )
        return {
            "kind": "list_str",
            "optional": False,
            "nullable": False,
            "lists": [list(v) for v in series],
        }
    fail(
        "field %s has unrepresentable types %s missing=%s null=%s; add to SKIPPED with a reason"
        % (path, sorted(types), has_missing, has_null)
    )


def classify_list_of_obj(path: str, lists: list) -> dict:
    key_union: set[str] = set()
    keysets: set[tuple[str, ...]] = set()
    for lst in lists:
        for item in lst:
            if not isinstance(item, dict):
                fail("%s list element is not an object" % path)
            if is_float_token(item):
                fail("%s list element is a float token; add to SKIPPED with a reason" % path)
            keys = tuple(sorted(item.keys()))
            keysets.add(keys)
            key_union.update(item.keys())
    keys = sorted(key_union)
    sub: dict[str, dict] = {}
    n_items = sum(len(lst) for lst in lists)
    for k in keys:
        series = []
        for lst in lists:
            for item in lst:
                series.append(item[k] if k in item else MISSING)
        if len(series) != n_items:
            fail("internal length error for %s.%s" % (path, k))
        sub[k] = classify_obj_field("%s.%s" % (path, k), series)
    offsets: list[int] = []
    counts: list[int] = []
    n = 0
    for lst in lists:
        offsets.append(n)
        counts.append(len(lst))
        n += len(lst)
    return {
        "kind": "list_obj",
        "keys": keys,
        "keysets": [list(s) for s in sorted(keysets)],
        "sub": sub,
        "offsets": offsets,
        "counts": counts,
        "n_items": n_items,
    }


def classify(name: str, rows: list[dict]) -> dict:
    values = [row[name] for row in rows]
    if name in SKIPPED:
        return {"kind": "skipped", "reason": SKIPPED[name]}

    types = {python_kind(v) for v in values}
    if types == {"null"}:
        fail("field %s is always null; add to SKIPPED with a reason" % name)
    if "null" in types:
        fail("field %s mixes null with %s; add to SKIPPED with a reason" % (name, sorted(types)))
    if types == {"bool"}:
        return {"kind": "bool", "values": [1 if v else 0 for v in values]}
    if types == {"int"}:
        return {"kind": "int", "values": [int(v) for v in values]}
    if types == {"str"}:
        return {"kind": "str", "values": [str(v) for v in values]}
    if types != {"list"}:
        fail(
            "field %s has unrepresentable types %s; add to SKIPPED with a reason"
            % (name, sorted(types))
        )

    elem_types = set()
    for lst in values:
        for item in lst:
            elem_types.add(python_kind(item))
    if not elem_types:
        return {"kind": "list_str", "lists": [list(lst) for lst in values]}
    if elem_types == {"str"}:
        return classify_list_of_str(name, values)
    if elem_types == {"int"}:
        return {"kind": "list_int", "lists": [[int(x) for x in lst] for lst in values]}
    if elem_types == {"obj"}:
        return classify_list_of_obj(name, values)
    fail(
        "field %s list has unrepresentable element types %s; add to SKIPPED with a reason"
        % (name, sorted(elem_types))
    )


def intern_strings(cols: dict) -> tuple[list[str], dict[str, int]]:
    order: list[str] = []
    idx: dict[str, int] = {}

    def add(s: str) -> None:
        if s not in idx:
            idx[s] = len(order)
            order.append(s)

    for col in cols.values():
        kind = col["kind"]
        if kind == "str":
            for s in col["values"]:
                add(s)
        elif kind == "list_str":
            for lst in col["lists"]:
                for s in lst:
                    add(s)
        elif kind == "list_obj":
            for spec in col["sub"].values():
                if spec["kind"] == "str":
                    for s in spec["values"]:
                        add(s)
                elif spec["kind"] == "list_str":
                    for lst in spec["lists"]:
                        for s in lst:
                            add(s)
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


def flatten_str_lists(
    lists: list[list[str]], str_idx: dict[str, int]
) -> tuple[list[int], list[int], list[int]]:
    pool: list[int] = []
    offsets: list[int] = []
    counts: list[int] = []
    for lst in lists:
        offsets.append(len(pool))
        counts.append(len(lst))
        pool.extend(str_idx[s] for s in lst)
    return pool, offsets, counts


def flatten_int_lists(lists: list[list[int]]) -> tuple[list[int], list[int], list[int]]:
    pool: list[int] = []
    offsets: list[int] = []
    counts: list[int] = []
    for lst in lists:
        offsets.append(len(pool))
        counts.append(len(lst))
        pool.extend(int(x) for x in lst)
    return pool, offsets, counts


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


def ident(name: str) -> str:
    out = []
    for ch in name:
        if ch.isalnum() or ch == "_":
            out.append(ch)
        else:
            out.append("_")
    s = "".join(out)
    if not s or s[0].isdigit():
        s = "f_" + s
    return s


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


def reconstruct_obj_item(col: dict, item_i: int, strings: list[str]) -> dict:
    out: dict = {}
    for k in col["keys"]:
        spec = col["sub"][k]
        kind = spec["kind"]
        if spec.get("optional") and spec["present"][item_i] == 0:
            continue
        if kind in ("nint",) and spec["is_null"][item_i]:
            out[k] = None
            continue
        if kind in ("bool", "obool"):
            out[k] = bool(spec["values"][item_i])
        elif kind in ("int", "oint", "nint"):
            out[k] = int(spec["values"][item_i])
        elif kind == "str":
            out[k] = spec["values"][item_i]
        elif kind == "list_str":
            out[k] = list(spec["lists"][item_i])
        else:
            fail("reconstruct sub kind " + kind)
    return out


def reconstruct_row(cols: dict, key_order: list[str], i: int, strings: list[str]) -> dict:
    out: dict = {}
    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        kind = col["kind"]
        if kind == "bool":
            out[k] = bool(col["values"][i])
        elif kind == "int":
            out[k] = int(col["values"][i])
        elif kind == "str":
            out[k] = col["values"][i]
        elif kind == "list_str":
            out[k] = list(col["lists"][i])
        elif kind == "list_int":
            out[k] = list(col["lists"][i])
        elif kind == "list_obj":
            off = col["offsets"][i]
            n = col["counts"][i]
            items = []
            for j in range(n):
                items.append(reconstruct_obj_item(col, off + j, strings))
            out[k] = items
        else:
            fail("reconstruct kind " + kind)
    return out


def self_check(rows: list[dict], cols: dict, key_order: list[str], strings: list[str]) -> None:
    for i, row in enumerate(rows):
        got = reconstruct_row(cols, key_order, i, strings)
        for k in key_order:
            if k in SKIPPED:
                continue
            if not values_equal(row[k], got[k]):
                fail(
                    "generator reconstruct mismatch row=%d key=%s expected=%s actual=%s"
                    % (
                        i,
                        k,
                        json.dumps(row[k], separators=(",", ":"), ensure_ascii=False),
                        json.dumps(got[k], separators=(",", ":"), ensure_ascii=False),
                    )
                )


def emit_header(n: int, digest: str, cols: dict, key_order: list[str]) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit.\n")
    lines.append(" * dump sha256 %s\n" % digest)
    lines.append(" * rows %d\n" % n)
    lines.append(" *\n")
    lines.append(" * Field origins (LuminiteDumpWorld.DumpShops):\n")
    for k in key_order:
        origin = FIELD_ORIGIN.get(k, "dump key")
        if k in SKIPPED:
            lines.append(" *   %s SKIPPED: %s\n" % (k, SKIPPED[k]))
        else:
            lines.append(" *   %s <- %s\n" % (k, origin))
    lines.append(" */\n")
    lines.append("#ifndef TERRARIA_TABLES_SHOPS_H\n")
    lines.append("#define TERRARIA_TABLES_SHOPS_H\n\n")
    lines.append("#include <stdint.h>\n\n")
    lines.append("enum { TR_SHOPS_COUNT = %d };\n\n" % n)
    lines.append('#define TR_SHOPS_DUMP_SHA256 "%s"\n\n' % digest)
    lines.append("int tr_shops_count(void);\n")
    lines.append("const char *tr_shops_dump_sha256(void);\n")
    lines.append("int tr_shops_row_ok(int row);\n\n")

    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        fn = ident(k)
        kind = col["kind"]
        if kind == "bool":
            lines.append("int tr_shops_%s(int row);\n" % fn)
        elif kind == "int":
            lines.append("int32_t tr_shops_%s(int row);\n" % fn)
        elif kind == "str":
            lines.append("const char *tr_shops_%s(int row);\n" % fn)
        elif kind in ("list_int", "list_str"):
            lines.append("int tr_shops_%s_count(int row);\n" % fn)
            if kind == "list_int":
                lines.append("int32_t tr_shops_%s_at(int row, int i);\n" % fn)
            else:
                lines.append("const char *tr_shops_%s_at(int row, int i);\n" % fn)
        elif kind == "list_obj":
            lines.append("int tr_shops_%s_count(int row);\n" % fn)
            for sub in col["keys"]:
                spec = col["sub"][sub]
                sf = ident(sub)
                st = spec["kind"]
                if spec.get("optional"):
                    lines.append(
                        "int tr_shops_%s_%s_is_present(int row, int i);\n" % (fn, sf)
                    )
                if st in ("nint",):
                    lines.append(
                        "int tr_shops_%s_%s_is_null(int row, int i);\n" % (fn, sf)
                    )
                    lines.append(
                        "int32_t tr_shops_%s_%s(int row, int i);\n" % (fn, sf)
                    )
                elif st in ("bool", "obool"):
                    lines.append("int tr_shops_%s_%s(int row, int i);\n" % (fn, sf))
                elif st in ("int", "oint"):
                    lines.append("int32_t tr_shops_%s_%s(int row, int i);\n" % (fn, sf))
                elif st == "str":
                    lines.append(
                        "const char *tr_shops_%s_%s(int row, int i);\n" % (fn, sf)
                    )
                elif st == "list_str":
                    lines.append(
                        "int tr_shops_%s_%s_count(int row, int i);\n" % (fn, sf)
                    )
                    lines.append(
                        "const char *tr_shops_%s_%s_at(int row, int i, int j);\n"
                        % (fn, sf)
                    )
                else:
                    fail("header sub kind " + st)
        else:
            fail("header kind " + kind)
        lines.append("\n")

    lines.append("#endif\n")
    return "".join(lines)


def emit_ok_guard() -> str:
    return (
        "int tr_shops_count(void)\n"
        "{\n"
        "    return TR_SHOPS_COUNT;\n"
        "}\n\n"
        "const char *tr_shops_dump_sha256(void)\n"
        "{\n"
        "    return TR_SHOPS_DUMP_SHA256;\n"
        "}\n\n"
        "int tr_shops_row_ok(int row)\n"
        "{\n"
        "    return row >= 0 && row < TR_SHOPS_COUNT;\n"
        "}\n\n"
        "static int shops_slot_ok(int row, int i, const uint32_t *counts)\n"
        "{\n"
        "    if (!tr_shops_row_ok(row) || i < 0)\n"
        "        return 0;\n"
        "    return (uint32_t)i < counts[row];\n"
        "}\n\n"
        "static uint32_t shops_pool_index(int row, int i, const uint32_t *offs)\n"
        "{\n"
        "    return offs[row] + (uint32_t)i;\n"
        "}\n\n"
    )


def emit_source(
    n: int,
    cols: dict,
    key_order: list[str],
    str_idx: dict[str, int],
    str_blob: bytes,
    str_off: list[int],
) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/shops.h"\n\n')
    lines.append("#include <stddef.h>\n")
    lines.append("#include <stdint.h>\n\n")

    lines.append(emit_array("uint8_t", "k_str", list(str_blob), 16))
    lines.append("\n")
    lines.append(emit_array("uint32_t", "k_str_off", str_off, 16))
    lines.append("\n")

    nested_str_pools: dict[str, tuple[list[int], list[int], list[int]]] = {}

    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        fn = ident(k)
        kind = col["kind"]
        if kind == "bool":
            lines.append(emit_array("uint8_t", "k_%s" % fn, col["values"], 32))
            lines.append("\n")
        elif kind == "int":
            lines.append(emit_array("int32_t", "k_%s" % fn, col["values"], 16))
            lines.append("\n")
        elif kind == "str":
            ids = [str_idx[s] for s in col["values"]]
            lines.append(emit_array("uint32_t", "k_%s_id" % fn, ids, 16))
            lines.append("\n")
        elif kind == "list_int":
            pool, offsets, counts = flatten_int_lists(col["lists"])
            lines.append(emit_array("int32_t", "k_%s_pool" % fn, pool, 16))
            lines.append(emit_array("uint32_t", "k_%s_off" % fn, offsets, 16))
            lines.append(emit_array("uint32_t", "k_%s_count" % fn, counts, 16))
            lines.append("\n")
        elif kind == "list_str":
            pool, offsets, counts = flatten_str_lists(col["lists"], str_idx)
            lines.append(emit_array("uint32_t", "k_%s_pool" % fn, pool, 16))
            lines.append(emit_array("uint32_t", "k_%s_off" % fn, offsets, 16))
            lines.append(emit_array("uint32_t", "k_%s_count" % fn, counts, 16))
            lines.append("\n")
        elif kind == "list_obj":
            for sub in col["keys"]:
                spec = col["sub"][sub]
                sf = ident(sub)
                st = spec["kind"]
                if spec.get("optional"):
                    lines.append(
                        emit_array(
                            "uint8_t",
                            "k_%s_%s_present" % (fn, sf),
                            spec["present"],
                            32,
                        )
                    )
                if st == "nint":
                    lines.append(
                        emit_array(
                            "uint8_t",
                            "k_%s_%s_null" % (fn, sf),
                            spec["is_null"],
                            32,
                        )
                    )
                    lines.append(
                        emit_array("int32_t", "k_%s_%s" % (fn, sf), spec["values"], 16)
                    )
                elif st in ("bool", "obool"):
                    lines.append(
                        emit_array("uint8_t", "k_%s_%s" % (fn, sf), spec["values"], 32)
                    )
                elif st in ("int", "oint"):
                    lines.append(
                        emit_array("int32_t", "k_%s_%s" % (fn, sf), spec["values"], 16)
                    )
                elif st == "str":
                    ids = [str_idx[s] for s in spec["values"]]
                    lines.append(
                        emit_array("uint32_t", "k_%s_%s_id" % (fn, sf), ids, 16)
                    )
                elif st == "list_str":
                    pool, offsets, counts = flatten_str_lists(spec["lists"], str_idx)
                    nested_str_pools["%s_%s" % (fn, sf)] = (pool, offsets, counts)
                    lines.append(
                        emit_array(
                            "uint32_t", "k_%s_%s_pool" % (fn, sf), pool, 16
                        )
                    )
                    lines.append(
                        emit_array(
                            "uint32_t", "k_%s_%s_off" % (fn, sf), offsets, 16
                        )
                    )
                    lines.append(
                        emit_array(
                            "uint32_t", "k_%s_%s_count" % (fn, sf), counts, 16
                        )
                    )
                else:
                    fail("source sub kind " + st)
            lines.append(emit_array("uint32_t", "k_%s_off" % fn, col["offsets"], 16))
            lines.append(emit_array("uint32_t", "k_%s_count" % fn, col["counts"], 16))
            lines.append("\n")
        else:
            fail("source kind " + kind)

    lines.append(emit_ok_guard())

    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        fn = ident(k)
        kind = col["kind"]
        if kind == "bool":
            lines.append("int tr_shops_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "int":
            lines.append("int32_t tr_shops_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return k_%s[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "str":
            lines.append("const char *tr_shops_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return NULL;\n")
            lines.append("    return (const char *)k_str + k_str_off[k_%s_id[row]];\n" % fn)
            lines.append("}\n\n")
        elif kind == "list_int":
            lines.append("int tr_shops_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            lines.append("int32_t tr_shops_%s_at(int row, int i)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
            lines.append("        return 0;\n")
            lines.append(
                "    return k_%s_pool[k_%s_off[row] + (uint32_t)i];\n" % (fn, fn)
            )
            lines.append("}\n\n")
        elif kind == "list_str":
            lines.append("int tr_shops_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            lines.append("const char *tr_shops_%s_at(int row, int i)\n" % fn)
            lines.append("{\n")
            lines.append("    uint32_t sid;\n")
            lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
            lines.append("        return NULL;\n")
            lines.append(
                "    sid = k_%s_pool[k_%s_off[row] + (uint32_t)i];\n" % (fn, fn)
            )
            lines.append("    return (const char *)k_str + k_str_off[sid];\n")
            lines.append("}\n\n")
        elif kind == "list_obj":
            lines.append("int tr_shops_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_shops_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            for sub in col["keys"]:
                spec = col["sub"][sub]
                sf = ident(sub)
                st = spec["kind"]
                idx_expr = "shops_pool_index(row, i, k_%s_off)" % fn
                if spec.get("optional"):
                    lines.append(
                        "int tr_shops_%s_%s_is_present(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 0;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append("    return (int)k_%s_%s_present[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                if st == "nint":
                    lines.append(
                        "int tr_shops_%s_%s_is_null(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 1;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append("    return (int)k_%s_%s_null[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                    lines.append(
                        "int32_t tr_shops_%s_%s(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 0;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append("    if (k_%s_%s_null[p])\n" % (fn, sf))
                    lines.append("        return 0;\n")
                    lines.append("    return k_%s_%s[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                elif st in ("bool", "obool"):
                    lines.append("int tr_shops_%s_%s(int row, int i)\n" % (fn, sf))
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 0;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    if spec.get("optional"):
                        lines.append("    if (!k_%s_%s_present[p])\n" % (fn, sf))
                        lines.append("        return 0;\n")
                    lines.append("    return (int)k_%s_%s[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                elif st in ("int", "oint"):
                    lines.append(
                        "int32_t tr_shops_%s_%s(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 0;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    if spec.get("optional"):
                        lines.append("    if (!k_%s_%s_present[p])\n" % (fn, sf))
                        lines.append("        return 0;\n")
                    lines.append("    return k_%s_%s[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                elif st == "str":
                    lines.append(
                        "const char *tr_shops_%s_%s(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return NULL;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append(
                        "    return (const char *)k_str + k_str_off[k_%s_%s_id[p]];\n"
                        % (fn, sf)
                    )
                    lines.append("}\n\n")
                elif st == "list_str":
                    lines.append(
                        "int tr_shops_%s_%s_count(int row, int i)\n" % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return 0;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append("    return (int)k_%s_%s_count[p];\n" % (fn, sf))
                    lines.append("}\n\n")
                    lines.append(
                        "const char *tr_shops_%s_%s_at(int row, int i, int j)\n"
                        % (fn, sf)
                    )
                    lines.append("{\n")
                    lines.append("    uint32_t p;\n")
                    lines.append("    uint32_t sid;\n")
                    lines.append("    if (!shops_slot_ok(row, i, k_%s_count))\n" % fn)
                    lines.append("        return NULL;\n")
                    lines.append("    if (j < 0)\n")
                    lines.append("        return NULL;\n")
                    lines.append("    p = %s;\n" % idx_expr)
                    lines.append("    if ((uint32_t)j >= k_%s_%s_count[p])\n" % (fn, sf))
                    lines.append("        return NULL;\n")
                    lines.append(
                        "    sid = k_%s_%s_pool[k_%s_%s_off[p] + (uint32_t)j];\n"
                        % (fn, sf, fn, sf)
                    )
                    lines.append("    return (const char *)k_str + k_str_off[sid];\n")
                    lines.append("}\n\n")
                else:
                    fail("source fn sub kind " + st)
        else:
            fail("source fn kind " + kind)

    lines.append("_Static_assert(TR_SHOPS_COUNT == %d, \"TR_SHOPS_COUNT\");\n" % n)
    return "".join(lines)


def emit_dump_c(cols: dict, key_order: list[str]) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/shops.h"\n\n')
    lines.append("#include <inttypes.h>\n")
    lines.append("#include <stdio.h>\n\n")
    lines.append("static void json_string(const char *s)\n")
    lines.append("{\n")
    lines.append("    const unsigned char *p;\n\n")
    lines.append("    putchar('\"');\n")
    lines.append("    if (s == NULL) {\n")
    lines.append("        putchar('\"');\n")
    lines.append("        return;\n")
    lines.append("    }\n")
    lines.append("    for (p = (const unsigned char *)s; *p != 0; p++) {\n")
    lines.append("        unsigned char c = *p;\n")
    lines.append("        if (c == '\"' || c == '\\\\') {\n")
    lines.append("            putchar('\\\\');\n")
    lines.append("            putchar((char)c);\n")
    lines.append("        } else if (c == '\\n') {\n")
    lines.append("            fputs(\"\\\\n\", stdout);\n")
    lines.append("        } else if (c == '\\r') {\n")
    lines.append("            fputs(\"\\\\r\", stdout);\n")
    lines.append("        } else if (c == '\\t') {\n")
    lines.append("            fputs(\"\\\\t\", stdout);\n")
    lines.append("        } else if (c < 0x20) {\n")
    lines.append("            printf(\"\\\\u%04x\", (unsigned)c);\n")
    lines.append("        } else {\n")
    lines.append("            putchar((char)c);\n")
    lines.append("        }\n")
    lines.append("    }\n")
    lines.append("    putchar('\"');\n")
    lines.append("}\n\n")
    lines.append("static void json_bool(int v)\n")
    lines.append("{\n")
    lines.append("    fputs(v ? \"true\" : \"false\", stdout);\n")
    lines.append("}\n\n")
    lines.append("static void json_i32(int32_t v)\n")
    lines.append("{\n")
    lines.append("    printf(\"%\" PRId32, v);\n")
    lines.append("}\n\n")
    lines.append("static void json_str_list(int n, const char *(*at)(int row, int i), int row)\n")
    lines.append("{\n")
    lines.append("    int i;\n\n")
    lines.append("    putchar('[');\n")
    lines.append("    for (i = 0; i < n; i++) {\n")
    lines.append("        if (i > 0)\n")
    lines.append("            putchar(',');\n")
    lines.append("        json_string(at(row, i));\n")
    lines.append("    }\n")
    lines.append("    putchar(']');\n")
    lines.append("}\n\n")

    # entries printer
    if "entries" in cols and cols["entries"]["kind"] == "list_obj":
        ecol = cols["entries"]
        lines.append("static void print_entry(int row, int i)\n")
        lines.append("{\n")
        lines.append("    int first = 1;\n")
        lines.append("    int j;\n")
        lines.append("    int n;\n\n")
        lines.append("    putchar('{');\n")
        for sub in ecol["keys"]:
            spec = ecol["sub"][sub]
            sf = ident(sub)
            st = spec["kind"]
            if spec.get("optional"):
                lines.append(
                    "    if (tr_shops_entries_%s_is_present(row, i)) {\n" % sf
                )
                indent = "        "
            else:
                indent = "    "
            lines.append(indent + "if (!first)\n")
            lines.append(indent + "    putchar(',');\n")
            lines.append(indent + "first = 0;\n")
            lines.append(indent + 'fputs("\\"%s\\":", stdout);\n' % sub)
            if st == "list_str":
                lines.append(indent + "putchar('[');\n")
                lines.append(
                    indent + "n = tr_shops_entries_%s_count(row, i);\n" % sf
                )
                lines.append(indent + "for (j = 0; j < n; j++) {\n")
                lines.append(indent + "    if (j > 0)\n")
                lines.append(indent + "        putchar(',');\n")
                lines.append(
                    indent
                    + "    json_string(tr_shops_entries_%s_at(row, i, j));\n" % sf
                )
                lines.append(indent + "}\n")
                lines.append(indent + "putchar(']');\n")
            elif st in ("bool", "obool"):
                lines.append(
                    indent + "json_bool(tr_shops_entries_%s(row, i));\n" % sf
                )
            elif st == "nint":
                lines.append(
                    indent + "if (tr_shops_entries_%s_is_null(row, i))\n" % sf
                )
                lines.append(indent + "    fputs(\"null\", stdout);\n")
                lines.append(indent + "else\n")
                lines.append(
                    indent + "    json_i32(tr_shops_entries_%s(row, i));\n" % sf
                )
            elif st in ("int", "oint"):
                lines.append(
                    indent + "json_i32(tr_shops_entries_%s(row, i));\n" % sf
                )
            elif st == "str":
                lines.append(
                    indent + "json_string(tr_shops_entries_%s(row, i));\n" % sf
                )
            else:
                fail("dump entry sub " + st)
            if spec.get("optional"):
                lines.append("    }\n")
        lines.append("    putchar('}');\n")
        lines.append("}\n\n")

    if "items" in cols and cols["items"]["kind"] == "list_obj":
        icol = cols["items"]
        lines.append("static void print_item(int row, int i)\n")
        lines.append("{\n")
        lines.append("    int first = 1;\n\n")
        lines.append("    putchar('{');\n")
        for sub in icol["keys"]:
            spec = icol["sub"][sub]
            sf = ident(sub)
            st = spec["kind"]
            if spec.get("optional"):
                lines.append(
                    "    if (tr_shops_items_%s_is_present(row, i)) {\n" % sf
                )
                indent = "        "
            else:
                indent = "    "
            lines.append(indent + "if (!first)\n")
            lines.append(indent + "    putchar(',');\n")
            lines.append(indent + "first = 0;\n")
            lines.append(indent + 'fputs("\\"%s\\":", stdout);\n' % sub)
            if st == "nint":
                lines.append(
                    indent + "if (tr_shops_items_%s_is_null(row, i))\n" % sf
                )
                lines.append(indent + "    fputs(\"null\", stdout);\n")
                lines.append(indent + "else\n")
                lines.append(
                    indent + "    json_i32(tr_shops_items_%s(row, i));\n" % sf
                )
            elif st in ("int", "oint"):
                lines.append(indent + "json_i32(tr_shops_items_%s(row, i));\n" % sf)
            elif st in ("bool", "obool"):
                lines.append(indent + "json_bool(tr_shops_items_%s(row, i));\n" % sf)
            elif st == "str":
                lines.append(
                    indent + "json_string(tr_shops_items_%s(row, i));\n" % sf
                )
            else:
                fail("dump item sub " + st)
            if spec.get("optional"):
                lines.append("    }\n")
        lines.append("    putchar('}');\n")
        lines.append("}\n\n")

    lines.append("static void print_row(int row)\n")
    lines.append("{\n")
    lines.append("    int i;\n")
    lines.append("    int n;\n")
    lines.append("    int first = 1;\n\n")
    lines.append("    putchar('{');\n")
    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        fn = ident(k)
        kind = col["kind"]
        lines.append("    if (!first)\n")
        lines.append("        putchar(',');\n")
        lines.append("    first = 0;\n")
        lines.append('    fputs("\\"%s\\":", stdout);\n' % k)
        if kind == "bool":
            lines.append("    json_bool(tr_shops_%s(row));\n" % fn)
        elif kind == "int":
            lines.append("    json_i32(tr_shops_%s(row));\n" % fn)
        elif kind == "str":
            lines.append("    json_string(tr_shops_%s(row));\n" % fn)
        elif kind == "list_str":
            lines.append("    n = tr_shops_%s_count(row);\n" % fn)
            lines.append("    json_str_list(n, tr_shops_%s_at, row);\n" % fn)
        elif kind == "list_int":
            lines.append("    n = tr_shops_%s_count(row);\n" % fn)
            lines.append("    putchar('[');\n")
            lines.append("    for (i = 0; i < n; i++) {\n")
            lines.append("        if (i > 0)\n")
            lines.append("            putchar(',');\n")
            lines.append("        json_i32(tr_shops_%s_at(row, i));\n" % fn)
            lines.append("    }\n")
            lines.append("    putchar(']');\n")
        elif kind == "list_obj":
            printer = "print_entry" if k == "entries" else "print_item"
            if k not in ("entries", "items"):
                fail("dump list_obj printer for " + k)
            lines.append("    n = tr_shops_%s_count(row);\n" % fn)
            lines.append("    putchar('[');\n")
            lines.append("    for (i = 0; i < n; i++) {\n")
            lines.append("        if (i > 0)\n")
            lines.append("            putchar(',');\n")
            lines.append("        %s(row, i);\n" % printer)
            lines.append("    }\n")
            lines.append("    putchar(']');\n")
        else:
            fail("dump kind " + kind)
    lines.append("    putchar('}');\n")
    lines.append("}\n\n")
    lines.append("int main(void)\n")
    lines.append("{\n")
    lines.append("    int n;\n")
    lines.append("    int i;\n\n")
    lines.append("    n = tr_shops_count();\n")
    lines.append("    if (n != TR_SHOPS_COUNT || n < 0) {\n")
    lines.append('        fprintf(stderr, "FAIL tables_shops_dump count=%d\\n", n);\n')
    lines.append("        return 1;\n")
    lines.append("    }\n")
    lines.append("    for (i = 0; i < n; i++) {\n")
    lines.append("        if (!tr_shops_row_ok(i)) {\n")
    lines.append(
        '            fprintf(stderr, "FAIL tables_shops_dump row_ok %d\\n", i);\n'
    )
    lines.append("            return 1;\n")
    lines.append("        }\n")
    lines.append("        print_row(i);\n")
    lines.append("        putchar('\\n');\n")
    lines.append("    }\n")
    lines.append("    if (fflush(stdout) != 0)\n")
    lines.append("        return 1;\n")
    lines.append("    return 0;\n")
    lines.append("}\n")
    return "".join(lines)


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description="Generate C shops table from oracle dump")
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
        info = man["tables"]["shops"]
    except (KeyError, TypeError):
        fail("manifest has no tables.shops")
    if int(info["rows"]) != n:
        fail("row count dump=%d manifest=%s" % (n, info["rows"]))
    if str(info["sha256"]) != digest:
        fail("sha256 dump=%s manifest=%s" % (digest, info["sha256"]))

    key_order = list(rows[0].keys())
    if key_order != sorted(key_order):
        fail("dump keys are not sorted: " + ",".join(key_order))
    for i, row in enumerate(rows):
        if list(row.keys()) != key_order:
            fail("row %d key order differs" % i)

    for k in SKIPPED:
        if k not in key_order:
            fail("SKIPPED field %s is not in the dump" % k)

    cols: dict = {}
    for k in key_order:
        cols[k] = classify(k, rows)

    strings, str_idx = intern_strings(cols)
    str_blob, str_off = build_string_blob(strings)
    self_check(rows, cols, key_order, strings)

    header = emit_header(n, digest, cols, key_order)
    source = emit_source(n, cols, key_order, str_idx, str_blob, str_off)
    dump_c = emit_dump_c(cols, key_order)
    write_if_changed(args.header, header)
    write_if_changed(args.source, source)
    write_if_changed(args.dump_c, dump_c)
    print(
        "PASS gen_shops rows=%d sha256=%s header=%s source=%s dump_c=%s"
        % (n, digest, args.header, args.source, args.dump_c)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
