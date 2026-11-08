#!/usr/bin/env python3
"""Generate hellstone recipes C table from the oracle dump.

Source of truth: out/cs/tables/dump_world/recipes.jsonl
Producer: LuminiteDumpWorld.DumpRecipes. Do not hand-edit the emitted C.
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
SKIPPED = {
}

# 0098 dump (decraft fields); out/cs/tables/dump0098.conf, cand-0098 binary.
DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world_0098/recipes.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world_0098/manifest.json")
DEFAULT_HEADER = Path("include/terraria/tables/recipes.h")
DEFAULT_SOURCE = Path("src/tables/recipes.c")

FIELD_ORIGIN = {
    "accepted_groups": "recipe.acceptedGroups (List<int>)",
    "alchemy": "requiredTile contains Bottles, or ConsumeIngredientHooks is Alchemy",
    "any_fragment": "acceptedGroups contains RecipeGroupID.Fragment",
    "any_iron_bar": "acceptedGroups contains RecipeGroupID.IronBar",
    "any_pressure_plate": "acceptedGroups contains RecipeGroupID.PressurePlate",
    "any_sand": "acceptedGroups contains RecipeGroupID.Sand",
    "any_wood": "acceptedGroups contains RecipeGroupID.Wood",
    "condition_names": "recipe.Conditions Description.Key strings, verbatim",
    "create_item_stack": "recipe.createItem.stack",
    "create_item_type": "recipe.createItem.type",
    "custom_shimmer_results": "recipe.customShimmerResults (type, stack), empty when null",
    "decraft_condition_names": "recipe.DecraftConditions Description.Key strings",
    "disabled": "recipe.Disabled",
    "not_decraftable": "recipe.notDecraftable (Recipe.cs internal field)",
    "index": "loop index into Main.recipe[0, Recipe.numRecipes)",
    "need_graveyard_biome": "Conditions contains Condition.InGraveyard",
    "need_honey": "Conditions contains Condition.NearHoney",
    "need_lava": "Conditions contains Condition.NearLava",
    "need_snow_biome": "Conditions contains Condition.InSnow",
    "need_water": "Conditions contains Condition.NearWater",
    "required_item": "recipe.requiredItem[i] {stack, type} for non-null items",
    "required_tile": "recipe.requiredTile (List<int>)",
}


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_recipes: " + msg)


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


def classify(name: str, rows: list[dict]) -> dict:
    values = [row[name] for row in rows]
    if name in SKIPPED:
        return {"kind": "skipped", "reason": SKIPPED[name]}

    types = set()
    for v in values:
        if v is None:
            types.add("null")
        elif isinstance(v, bool):
            types.add("bool")
        elif isinstance(v, int):
            types.add("int")
        elif isinstance(v, str):
            types.add("str")
        elif isinstance(v, list):
            types.add("list")
        elif is_float_token(v):
            types.add("float")
        else:
            types.add(type(v).__name__)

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
    if types == {"float"}:
        widths = {bits_width(v["bits"]) for v in values}
        if len(widths) != 1:
            fail("field %s mixes float widths" % name)
        width = next(iter(widths))
        return {
            "kind": "float%d" % width,
            "values": [parse_bits(v["bits"]) for v in values],
        }
    if types != {"list"}:
        fail(
            "field %s has unrepresentable types %s; add to SKIPPED with a reason"
            % (name, sorted(types))
        )

    elem_types = set()
    obj_keys = None
    for lst in values:
        for item in lst:
            if isinstance(item, bool):
                elem_types.add("bool")
            elif isinstance(item, int):
                elem_types.add("int")
            elif isinstance(item, str):
                elem_types.add("str")
            elif is_float_token(item):
                elem_types.add("float")
            elif isinstance(item, dict):
                elem_types.add("obj")
                keys = tuple(sorted(item.keys()))
                if obj_keys is None:
                    obj_keys = keys
                elif keys != obj_keys:
                    fail("field %s object keys differ: %s vs %s" % (name, obj_keys, keys))
            elif item is None:
                elem_types.add("null")
            else:
                elem_types.add(type(item).__name__)

    if not elem_types:
        return {"kind": "list_int", "lists": [list(lst) for lst in values]}
    if elem_types == {"int"}:
        return {"kind": "list_int", "lists": [[int(x) for x in lst] for lst in values]}
    if elem_types == {"str"}:
        return {"kind": "list_str", "lists": [[str(x) for x in lst] for lst in values]}
    if elem_types == {"obj"}:
        assert obj_keys is not None
        sub: dict[str, str] = {}
        for lst in values:
            for item in lst:
                for k, v in item.items():
                    if isinstance(v, bool):
                        t = "bool"
                    elif isinstance(v, int):
                        t = "int"
                    elif isinstance(v, str):
                        t = "str"
                    elif is_float_token(v):
                        t = "float%d" % bits_width(v["bits"])
                    elif v is None:
                        fail("field %s.%s is null; add to SKIPPED with a reason" % (name, k))
                    else:
                        fail(
                            "field %s.%s has unrepresentable type %s; add to SKIPPED with a reason"
                            % (name, k, type(v).__name__)
                        )
                    if k in sub and sub[k] != t:
                        fail("field %s.%s mixes %s and %s" % (name, k, sub[k], t))
                    sub[k] = t
        pools: dict[str, list] = {k: [] for k in obj_keys}
        offsets: list[int] = []
        counts: list[int] = []
        for lst in values:
            offsets.append(len(next(iter(pools.values()))) if pools else 0)
            counts.append(len(lst))
            for item in lst:
                for k in obj_keys:
                    v = item[k]
                    if sub[k] == "bool":
                        pools[k].append(1 if v else 0)
                    elif sub[k] == "int":
                        pools[k].append(int(v))
                    elif sub[k] == "str":
                        pools[k].append(str(v))
                    elif sub[k].startswith("float"):
                        pools[k].append(parse_bits(v["bits"]))
                    else:
                        fail("internal type " + sub[k])
        return {
            "kind": "list_obj",
            "keys": list(obj_keys),
            "sub": sub,
            "offsets": offsets,
            "counts": counts,
            "pools": pools,
        }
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
        if col["kind"] == "str":
            for s in col["values"]:
                add(s)
        elif col["kind"] == "list_str":
            for lst in col["lists"]:
                for s in lst:
                    add(s)
        elif col["kind"] == "list_obj":
            for k, t in col["sub"].items():
                if t == "str":
                    for s in col["pools"][k]:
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
        blob.extend(encoded)
        blob.append(0)
    return bytes(blob), offs


def flatten_int_lists(lists: list[list[int]]) -> tuple[list[int], list[int], list[int]]:
    pool: list[int] = []
    offsets: list[int] = []
    counts: list[int] = []
    for lst in lists:
        offsets.append(len(pool))
        counts.append(len(lst))
        pool.extend(int(x) for x in lst)
    return pool, offsets, counts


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


def c_escape_bytes(data: bytes) -> list[str]:
    lines: list[str] = []
    i = 0
    n = len(data)
    while i < n:
        chunk = bytearray()
        # Walk one C string (up to and including NUL).
        while i < n:
            b = data[i]
            i += 1
            if b == 0:
                break
            if b in (0x22, 0x5C):  # " or \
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


def emit_header(n: int, digest: str, cols: dict, key_order: list[str]) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_recipes.py. Do not hand-edit.\n")
    lines.append(" * dump sha256 %s\n" % digest)
    lines.append(" * rows %d\n" % n)
    lines.append(" *\n")
    lines.append(" * Field origins (LuminiteDumpWorld.DumpRecipes):\n")
    for k in key_order:
        origin = FIELD_ORIGIN.get(k, "dump key")
        if k in SKIPPED:
            lines.append(" *   %s SKIPPED: %s\n" % (k, SKIPPED[k]))
        else:
            lines.append(" *   %s <- %s\n" % (k, origin))
    lines.append(" */\n")
    lines.append("#ifndef TERRARIA_TABLES_RECIPES_H\n")
    lines.append("#define TERRARIA_TABLES_RECIPES_H\n\n")
    lines.append("#include <stdint.h>\n\n")
    lines.append("enum { TR_RECIPES_COUNT = %d };\n\n" % n)
    lines.append('#define TR_RECIPES_DUMP_SHA256 "%s"\n\n' % digest)
    lines.append("int tr_recipes_count(void);\n")
    lines.append("const char *tr_recipes_dump_sha256(void);\n")
    lines.append("int tr_recipes_row_ok(int row);\n\n")

    for k in key_order:
        if k in SKIPPED:
            continue
        col = cols[k]
        fn = ident(k)
        kind = col["kind"]
        if kind == "bool":
            lines.append("int tr_recipes_%s(int row);\n" % fn)
        elif kind == "int":
            lines.append("int32_t tr_recipes_%s(int row);\n" % fn)
        elif kind == "str":
            lines.append("const char *tr_recipes_%s(int row);\n" % fn)
        elif kind == "float32":
            lines.append("uint32_t tr_recipes_%s_bits(int row);\n" % fn)
        elif kind == "float64":
            lines.append("uint64_t tr_recipes_%s_bits(int row);\n" % fn)
        elif kind in ("list_int", "list_str"):
            lines.append("int tr_recipes_%s_count(int row);\n" % fn)
            if kind == "list_int":
                lines.append("int32_t tr_recipes_%s_at(int row, int i);\n" % fn)
            else:
                lines.append("const char *tr_recipes_%s_at(int row, int i);\n" % fn)
        elif kind == "list_obj":
            lines.append("int tr_recipes_%s_count(int row);\n" % fn)
            for sub in col["keys"]:
                st = col["sub"][sub]
                sf = ident(sub)
                if st == "bool":
                    lines.append("int tr_recipes_%s_%s(int row, int i);\n" % (fn, sf))
                elif st == "int":
                    lines.append("int32_t tr_recipes_%s_%s(int row, int i);\n" % (fn, sf))
                elif st == "str":
                    lines.append("const char *tr_recipes_%s_%s(int row, int i);\n" % (fn, sf))
                elif st == "float32":
                    lines.append("uint32_t tr_recipes_%s_%s_bits(int row, int i);\n" % (fn, sf))
                elif st == "float64":
                    lines.append("uint64_t tr_recipes_%s_%s_bits(int row, int i);\n" % (fn, sf))
                else:
                    fail("header sub type " + st)
        else:
            fail("header kind " + kind)
        lines.append("\n")

    lines.append("#endif\n")
    return "".join(lines)


def emit_ok_guard() -> str:
    return (
        "int tr_recipes_count(void)\n"
        "{\n"
        "    return TR_RECIPES_COUNT;\n"
        "}\n\n"
        "const char *tr_recipes_dump_sha256(void)\n"
        "{\n"
        "    return TR_RECIPES_DUMP_SHA256;\n"
        "}\n\n"
        "int tr_recipes_row_ok(int row)\n"
        "{\n"
        "    return row >= 0 && row < TR_RECIPES_COUNT;\n"
        "}\n\n"
        "static int recipes_slot_ok(int row, int i, const uint32_t *counts)\n"
        "{\n"
        "    if (!tr_recipes_row_ok(row) || i < 0)\n"
        "        return 0;\n"
        "    return (uint32_t)i < counts[row];\n"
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
    lines.append("/* Generated by hellstone/tools/tables/gen_recipes.py. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/recipes.h"\n\n')

    lines.append("static const char k_str[] =\n")
    lines.append("\n".join(c_escape_bytes(str_blob)))
    lines.append(";\n\n")
    lines.append(emit_array("uint32_t", "k_str_off", str_off, 16))
    lines.append("\n")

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
        elif kind == "float32":
            lines.append(emit_array("uint32_t", "k_%s_bits" % fn, col["values"], 8))
            lines.append("\n")
        elif kind == "float64":
            lines.append(emit_array("uint64_t", "k_%s_bits" % fn, col["values"], 4))
            lines.append("\n")
        elif kind == "list_int":
            pool, offsets, counts = flatten_int_lists(col["lists"])
            if any(c > 0x7FFFFFFF for c in counts):
                fail("field %s list count exceeds int" % k)
            lines.append(emit_array("int32_t", "k_%s_pool" % fn, pool, 16))
            lines.append(emit_array("uint32_t", "k_%s_off" % fn, offsets, 16))
            lines.append(emit_array("uint32_t", "k_%s_count" % fn, counts, 16))
            lines.append("\n")
        elif kind == "list_str":
            pool, offsets, counts = flatten_str_lists(col["lists"], str_idx)
            if any(c > 0x7FFFFFFF for c in counts):
                fail("field %s list count exceeds int" % k)
            lines.append(emit_array("uint32_t", "k_%s_pool" % fn, pool, 16))
            lines.append(emit_array("uint32_t", "k_%s_off" % fn, offsets, 16))
            lines.append(emit_array("uint32_t", "k_%s_count" % fn, counts, 16))
            lines.append("\n")
        elif kind == "list_obj":
            for sub in col["keys"]:
                st = col["sub"][sub]
                sf = ident(sub)
                pool = col["pools"][sub]
                if st == "str":
                    ids = [str_idx[s] for s in pool]
                    lines.append(emit_array("uint32_t", "k_%s_%s_pool" % (fn, sf), ids, 16))
                elif st == "bool":
                    lines.append(emit_array("uint8_t", "k_%s_%s_pool" % (fn, sf), pool, 32))
                elif st == "float32":
                    lines.append(emit_array("uint32_t", "k_%s_%s_pool" % (fn, sf), pool, 8))
                elif st == "float64":
                    lines.append(emit_array("uint64_t", "k_%s_%s_pool" % (fn, sf), pool, 4))
                else:
                    lines.append(emit_array("int32_t", "k_%s_%s_pool" % (fn, sf), pool, 16))
            if any(c > 0x7FFFFFFF for c in col["counts"]):
                fail("field %s list count exceeds int" % k)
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
            lines.append("int tr_recipes_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "int":
            lines.append("int32_t tr_recipes_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return k_%s[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "str":
            lines.append("const char *tr_recipes_%s(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return k_str + k_str_off[k_%s_id[row]];\n" % fn)
            lines.append("}\n\n")
        elif kind == "float32":
            lines.append("uint32_t tr_recipes_%s_bits(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return k_%s_bits[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "float64":
            lines.append("uint64_t tr_recipes_%s_bits(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return k_%s_bits[row];\n" % fn)
            lines.append("}\n\n")
        elif kind == "list_int":
            lines.append("int tr_recipes_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            lines.append("int32_t tr_recipes_%s_at(int row, int i)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!recipes_slot_ok(row, i, k_%s_count))\n" % fn)
            lines.append("        return 0;\n")
            lines.append("    return k_%s_pool[k_%s_off[row] + (uint32_t)i];\n" % (fn, fn))
            lines.append("}\n\n")
        elif kind == "list_str":
            lines.append("int tr_recipes_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            lines.append("const char *tr_recipes_%s_at(int row, int i)\n" % fn)
            lines.append("{\n")
            lines.append("    uint32_t sid;\n")
            lines.append("    if (!recipes_slot_ok(row, i, k_%s_count))\n" % fn)
            lines.append("        return 0;\n")
            lines.append("    sid = k_%s_pool[k_%s_off[row] + (uint32_t)i];\n" % (fn, fn))
            lines.append("    return k_str + k_str_off[sid];\n")
            lines.append("}\n\n")
        elif kind == "list_obj":
            lines.append("int tr_recipes_%s_count(int row)\n" % fn)
            lines.append("{\n")
            lines.append("    if (!tr_recipes_row_ok(row))\n")
            lines.append("        return 0;\n")
            lines.append("    return (int)k_%s_count[row];\n" % fn)
            lines.append("}\n\n")
            for sub in col["keys"]:
                st = col["sub"][sub]
                sf = ident(sub)
                if st == "bool":
                    ret = "int"
                    body = "return (int)k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];" % (fn, sf, fn)
                    zero = "return 0;"
                    name = "tr_recipes_%s_%s" % (fn, sf)
                elif st == "int":
                    ret = "int32_t"
                    body = "return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];" % (fn, sf, fn)
                    zero = "return 0;"
                    name = "tr_recipes_%s_%s" % (fn, sf)
                elif st == "str":
                    ret = "const char *"
                    body = (
                        "return k_str + k_str_off[k_%s_%s_pool[k_%s_off[row] + (uint32_t)i]];"
                        % (fn, sf, fn)
                    )
                    zero = "return 0;"
                    name = "tr_recipes_%s_%s" % (fn, sf)
                elif st == "float32":
                    ret = "uint32_t"
                    body = "return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];" % (fn, sf, fn)
                    zero = "return 0;"
                    name = "tr_recipes_%s_%s_bits" % (fn, sf)
                elif st == "float64":
                    ret = "uint64_t"
                    body = "return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];" % (fn, sf, fn)
                    zero = "return 0;"
                    name = "tr_recipes_%s_%s_bits" % (fn, sf)
                else:
                    fail("source sub type " + st)
                lines.append("%s %s(int row, int i)\n" % (ret, name))
                lines.append("{\n")
                lines.append("    if (!recipes_slot_ok(row, i, k_%s_count))\n" % fn)
                lines.append("        %s\n" % zero)
                lines.append("    %s\n" % body)
                lines.append("}\n\n")
        else:
            fail("source fn kind " + kind)

    lines.append("_Static_assert(TR_RECIPES_COUNT == %d, \"TR_RECIPES_COUNT\");\n" % n)
    return "".join(lines)


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description="Generate C recipes table from oracle dump")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    p.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    p.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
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
        info = man["tables"]["recipes"]
    except (KeyError, TypeError):
        fail("manifest has no tables.recipes")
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
        if cols[k]["kind"] == "skipped":
            continue

    strings, str_idx = intern_strings(cols)
    str_blob, str_off = build_string_blob(strings)

    header = emit_header(n, digest, cols, key_order)
    source = emit_source(n, cols, key_order, str_idx, str_blob, str_off)
    write_if_changed(args.header, header)
    write_if_changed(args.source, source)
    print(
        "PASS gen_recipes rows=%d sha256=%s header=%s source=%s"
        % (n, digest, args.header, args.source)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
