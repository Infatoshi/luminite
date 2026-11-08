#!/usr/bin/env python3
"""Generate hellstone prefix tables from the oracle dump. Do not hand-type values."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
from typing import Any
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tablegen as tg

SKIPPED: dict[str, str] = {}

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/prefix.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/manifest.json")
DEFAULT_C = Path("src/tables/prefix.c")
DEFAULT_H = Path("include/terraria/tables/prefix.h")

TOP_KEYS = ("can_apply_prefix", "diff", "item_id", "prefix_id", "prefix_sets")


def prefix_diff_suffix(key: str) -> str:
    return tg.snake(key)


def require_keys(obj: dict, keys: set[str] | tuple[str, ...], where: str) -> None:
    got = set(obj.keys())
    want = set(keys)
    extra = got - want
    missing = want - got
    if extra:
        tg.fail(f"{where}: unknown keys {sorted(extra)}")
    if missing:
        tg.fail(f"{where}: missing keys {sorted(missing)}")


def classify_diff_value(value: Any, path: str) -> str:
    if type(value) is bool:
        tg.fail(f"{path}: unexpected bool in prefix diff")
    if type(value) is int:
        return "i32"
    if tg.is_f32_obj(value):
        return "f32"
    if tg.is_f64_obj(value):
        return "f64"
    tg.fail(f"{path}: unsupported diff value type {type(value).__name__}")
    return ""


def generate(dump_path: Path, manifest_path: Path, out_c: Path, out_h: Path) -> None:
    if not dump_path.is_file():
        tg.fail(f"dump not found: {dump_path}")
    if not manifest_path.is_file():
        tg.fail(f"manifest not found: {manifest_path}")

    sha = tg.sha256_file(dump_path)
    meta = tg.load_manifest_table(manifest_path, "prefix")
    want_sha = meta.get("sha256")
    want_rows = meta.get("rows")
    if want_sha != sha:
        tg.fail(f"dump sha256 {sha} != manifest {want_sha}")

    rows = tg.load_jsonl(dump_path)
    if want_rows != len(rows):
        tg.fail(f"dump rows {len(rows)} != manifest {want_rows}")
    if not rows:
        tg.fail("prefix dump is empty")

    for skipped in SKIPPED:
        if skipped not in TOP_KEYS:
            tg.fail(f"SKIPPED field {skipped} is not a top-level dump key")

    unknown_top = set()
    diff_keys: set[str] = set()
    set_keys: set[str] = set()
    for i, row in enumerate(rows):
        extra = set(row.keys()) - set(TOP_KEYS) - set(SKIPPED)
        unknown_top |= extra
        missing = set(TOP_KEYS) - set(SKIPPED) - set(row.keys())
        if missing:
            tg.fail(f"prefix row {i}: missing keys {sorted(missing)}")
        diff = row.get("diff")
        if not isinstance(diff, dict):
            tg.fail(f"prefix row {i}: diff is not an object")
        diff_keys.update(diff.keys())
        psets = row.get("prefix_sets")
        if not isinstance(psets, dict):
            tg.fail(f"prefix row {i}: prefix_sets is not an object")
        set_keys.update(psets.keys())
    if unknown_top:
        tg.fail("unrepresentable dump keys not in SKIPPED: " + ", ".join(sorted(unknown_top)))

    diff_key_list = sorted(diff_keys)
    set_key_list = sorted(set_keys)
    if len(diff_key_list) > 16:
        tg.fail(f"diff has {len(diff_key_list)} keys; mask is uint16")

    diff_kind: dict[str, str] = {}
    for i, row in enumerate(rows):
        diff = row["diff"]
        for key, value in diff.items():
            kind = classify_diff_value(value, f"row {i} diff.{key}")
            if key in diff_kind and diff_kind[key] != kind:
                tg.fail(f"row {i} diff.{key}: mixed types {diff_kind[key]} and {kind}")
            diff_kind[key] = kind
        for key, value in row["prefix_sets"].items():
            if type(value) is not bool:
                tg.fail(f"row {i} prefix_sets.{key}: expected bool")

    n = len(rows)
    can_apply: list[bool] = []
    item_ids: list[int] = []
    prefix_ids: list[int] = []
    set_cols: dict[str, list[bool]] = {k: [] for k in set_key_list}
    masks: list[int] = []
    int_cols: dict[str, list[int]] = {k: [] for k, kind in diff_kind.items() if kind == "i32"}
    f32_cols: dict[str, list[int]] = {k: [] for k, kind in diff_kind.items() if kind == "f32"}
    f64_cols: dict[str, list[int]] = {k: [] for k, kind in diff_kind.items() if kind == "f64"}

    prev_item = -1
    prev_prefix = -1
    for i, row in enumerate(rows):
        cap = row["can_apply_prefix"]
        item_id = row["item_id"]
        prefix_id = row["prefix_id"]
        if type(cap) is not bool:
            tg.fail(f"row {i}: can_apply_prefix is not bool")
        if type(item_id) is not int:
            tg.fail(f"row {i}: item_id is not int")
        if type(prefix_id) is not int:
            tg.fail(f"row {i}: prefix_id is not int")
        if item_id < prev_item or (item_id == prev_item and prefix_id <= prev_prefix):
            tg.fail(f"row {i}: table is not sorted by (item_id, prefix_id)")
        prev_item = item_id
        prev_prefix = prefix_id
        can_apply.append(cap)
        item_ids.append(item_id)
        prefix_ids.append(prefix_id)
        psets = row["prefix_sets"]
        require_keys(psets, set_key_list, f"row {i} prefix_sets")
        for key in set_key_list:
            set_cols[key].append(psets[key])

        diff = row["diff"]
        mask = 0
        for bit, key in enumerate(diff_key_list):
            if key not in diff:
                if key in int_cols:
                    int_cols[key].append(0)
                elif key in f32_cols:
                    f32_cols[key].append(0)
                elif key in f64_cols:
                    f64_cols[key].append(0)
                continue
            mask |= 1 << bit
            value = diff[key]
            kind = diff_kind[key]
            if kind == "i32":
                int_cols[key].append(int(value))
            elif kind == "f32":
                f32_cols[key].append(tg.parse_f32_bits(value, f"row {i} diff.{key}"))
            else:
                f64_cols[key].append(tg.parse_f64_bits(value, f"row {i} diff.{key}"))
        masks.append(mask)

    h_lines = [
        "/* Generated by hellstone/tools/tables/gen_prefix.py. Do not edit. */",
        f"/* dump sha256 {sha} rows {n} */",
        "",
        "#ifndef TERRARIA_TABLES_PREFIX_H",
        "#define TERRARIA_TABLES_PREFIX_H",
        "",
        "#include <stdbool.h>",
        "#include <stdint.h>",
        "",
        f"#define TR_PREFIX_DUMP_SHA256 \"{sha}\"",
        f"#define TR_PREFIX_ROW_COUNT {n}",
        "",
        "int tr_prefix_row_count(void);",
        "const char *tr_prefix_dump_sha256(void);",
        "int tr_prefix_find(int32_t item_id, int32_t prefix_id);",
        "",
        "bool tr_prefix_can_apply_prefix(int row);",
        "int32_t tr_prefix_item_id(int row);",
        "int32_t tr_prefix_prefix_id(int row);",
    ]
    for key in set_key_list:
        h_lines.append(f"bool tr_prefix_sets_{tg.snake(key)}(int row);")
    for key in diff_key_list:
        suf = prefix_diff_suffix(key)
        h_lines.append(f"bool tr_prefix_diff_has_{suf}(int row);")
        kind = diff_kind[key]
        if kind == "i32":
            h_lines.append(f"int32_t tr_prefix_diff_{suf}(int row);")
        elif kind == "f32":
            h_lines.append(f"uint32_t tr_prefix_diff_{suf}_bits(int row);")
            h_lines.append(f"float tr_prefix_diff_{suf}(int row);")
        else:
            h_lines.append(f"uint64_t tr_prefix_diff_{suf}_bits(int row);")
            h_lines.append(f"double tr_prefix_diff_{suf}(int row);")
    h_lines += [
        "const char *tr_prefix_str(uint32_t off);",
        "",
        "#endif",
        "",
    ]

    item_t = tg.choose_int_ctype(item_ids)
    prefix_t = tg.choose_int_ctype(prefix_ids)

    c_parts: list[str] = [
        "/* Generated by hellstone/tools/tables/gen_prefix.py. Do not edit. */",
        f"/* dump sha256 {sha} rows {n} */",
        "",
        "#include \"terraria/tables/prefix.h\"",
        "",
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "#include <string.h>",
        "",
        "static void tr_prefix_fail(const char *what)",
        "{",
        "    fprintf(stderr, \"FAIL prefix table: %s\\n\", what);",
        "    abort();",
        "}",
        "",
        "static int tr_prefix_row(int row)",
        "{",
        "    if (row < 0 || row >= TR_PREFIX_ROW_COUNT)",
        "        tr_prefix_fail(\"row out of range\");",
        "    return row;",
        "}",
        "",
        "static int tr_prefix_bit(const uint8_t *bits, int row)",
        "{",
        "    unsigned u = (unsigned)tr_prefix_row(row);",
        "    return (int)((bits[u >> 3u] >> (u & 7u)) & 1u);",
        "}",
        "",
        "static const char tr_prefix_strings[1] = {0};",
        "",
        tg.emit_array(
            "k_tr_prefix_can_apply",
            "uint8_t",
            tg.pack_bits(can_apply),
            tg.fmt_u8,
            16,
            "(TR_PREFIX_ROW_COUNT + 7) / 8",
        ),
        "",
        tg.emit_array("k_tr_prefix_item_id", item_t, item_ids, tg.fmt_int, 16, "TR_PREFIX_ROW_COUNT"),
        "",
        tg.emit_array(
            "k_tr_prefix_prefix_id",
            prefix_t,
            prefix_ids,
            tg.fmt_int,
            16,
            "TR_PREFIX_ROW_COUNT",
        ),
        "",
    ]

    for key in set_key_list:
        ident = tg.snake(key)
        c_parts.append(
            tg.emit_array(
                f"k_tr_prefix_sets_{ident}",
                "uint8_t",
                tg.pack_bits(set_cols[key]),
                tg.fmt_u8,
                16,
                "(TR_PREFIX_ROW_COUNT + 7) / 8",
            )
        )
        c_parts.append("")

    c_parts.append(
        tg.emit_array(
            "k_tr_prefix_diff_mask",
            "uint16_t",
            masks,
            tg.fmt_int,
            16,
            "TR_PREFIX_ROW_COUNT",
        )
    )
    c_parts.append("")

    int_types: dict[str, str] = {}
    for key, vals in int_cols.items():
        int_types[key] = tg.choose_int_ctype(vals)
        suf = prefix_diff_suffix(key)
        c_parts.append(
            tg.emit_array(
                f"k_tr_prefix_diff_{suf}",
                int_types[key],
                vals,
                tg.fmt_int,
                16,
                "TR_PREFIX_ROW_COUNT",
            )
        )
        c_parts.append("")

    for key, vals in f32_cols.items():
        suf = prefix_diff_suffix(key)
        c_parts.append(
            tg.emit_array(
                f"k_tr_prefix_diff_{suf}_bits",
                "uint32_t",
                vals,
                tg.fmt_u32_hex,
                8,
                "TR_PREFIX_ROW_COUNT",
            )
        )
        c_parts.append("")

    for key, vals in f64_cols.items():
        suf = prefix_diff_suffix(key)
        c_parts.append(
            tg.emit_array(
                f"k_tr_prefix_diff_{suf}_bits",
                "uint64_t",
                vals,
                tg.fmt_u64_hex,
                4,
                "TR_PREFIX_ROW_COUNT",
            )
        )
        c_parts.append("")

    c_parts += [
        "int tr_prefix_row_count(void)",
        "{",
        "    return TR_PREFIX_ROW_COUNT;",
        "}",
        "",
        "const char *tr_prefix_dump_sha256(void)",
        "{",
        "    return TR_PREFIX_DUMP_SHA256;",
        "}",
        "",
        "int32_t tr_prefix_item_id(int row)",
        "{",
        "    return (int32_t)k_tr_prefix_item_id[tr_prefix_row(row)];",
        "}",
        "",
        "int32_t tr_prefix_prefix_id(int row)",
        "{",
        "    return (int32_t)k_tr_prefix_prefix_id[tr_prefix_row(row)];",
        "}",
        "",
        "bool tr_prefix_can_apply_prefix(int row)",
        "{",
        "    return tr_prefix_bit(k_tr_prefix_can_apply, row) != 0;",
        "}",
        "",
        "int tr_prefix_find(int32_t item_id, int32_t prefix_id)",
        "{",
        "    int lo = 0;",
        "    int hi = TR_PREFIX_ROW_COUNT;",
        "    while (lo < hi) {",
        "        int mid = lo + (hi - lo) / 2;",
        "        int32_t mid_item = (int32_t)k_tr_prefix_item_id[mid];",
        "        int32_t mid_prefix = (int32_t)k_tr_prefix_prefix_id[mid];",
        "        if (mid_item < item_id || (mid_item == item_id && mid_prefix < prefix_id))",
        "            lo = mid + 1;",
        "        else",
        "            hi = mid;",
        "    }",
        "    if (lo >= TR_PREFIX_ROW_COUNT)",
        "        return -1;",
        "    if ((int32_t)k_tr_prefix_item_id[lo] != item_id)",
        "        return -1;",
        "    if ((int32_t)k_tr_prefix_prefix_id[lo] != prefix_id)",
        "        return -1;",
        "    return lo;",
        "}",
        "",
    ]

    for key in set_key_list:
        ident = tg.snake(key)
        c_parts += [
            f"bool tr_prefix_sets_{ident}(int row)",
            "{",
            f"    return tr_prefix_bit(k_tr_prefix_sets_{ident}, row) != 0;",
            "}",
            "",
        ]

    for bit, key in enumerate(diff_key_list):
        suf = prefix_diff_suffix(key)
        kind = diff_kind[key]
        c_parts += [
            f"bool tr_prefix_diff_has_{suf}(int row)",
            "{",
            f"    return (k_tr_prefix_diff_mask[tr_prefix_row(row)] & (uint16_t)(1u << {bit})) != 0;",
            "}",
            "",
        ]
        if kind == "i32":
            c_parts += [
                f"int32_t tr_prefix_diff_{suf}(int row)",
                "{",
                f"    if (!tr_prefix_diff_has_{suf}(row))",
                f"        tr_prefix_fail(\"diff.{key} absent\");",
                f"    return (int32_t)k_tr_prefix_diff_{suf}[tr_prefix_row(row)];",
                "}",
                "",
            ]
        elif kind == "f32":
            c_parts += [
                f"uint32_t tr_prefix_diff_{suf}_bits(int row)",
                "{",
                f"    if (!tr_prefix_diff_has_{suf}(row))",
                f"        tr_prefix_fail(\"diff.{key} absent\");",
                f"    return k_tr_prefix_diff_{suf}_bits[tr_prefix_row(row)];",
                "}",
                "",
                f"float tr_prefix_diff_{suf}(int row)",
                "{",
                "    uint32_t bits = tr_prefix_diff_" + suf + "_bits(row);",
                "    float f;",
                "    memcpy(&f, &bits, sizeof(f));",
                "    return f;",
                "}",
                "",
            ]
        else:
            c_parts += [
                f"uint64_t tr_prefix_diff_{suf}_bits(int row)",
                "{",
                f"    if (!tr_prefix_diff_has_{suf}(row))",
                f"        tr_prefix_fail(\"diff.{key} absent\");",
                f"    return k_tr_prefix_diff_{suf}_bits[tr_prefix_row(row)];",
                "}",
                "",
                f"double tr_prefix_diff_{suf}(int row)",
                "{",
                "    uint64_t bits = tr_prefix_diff_" + suf + "_bits(row);",
                "    double d;",
                "    memcpy(&d, &bits, sizeof(d));",
                "    return d;",
                "}",
                "",
            ]

    c_parts += [
        "const char *tr_prefix_str(uint32_t off)",
        "{",
        "    if (off >= (uint32_t)sizeof(tr_prefix_strings))",
        "        return NULL;",
        "    return tr_prefix_strings + (size_t)off;",
        "}",
        "",
    ]

    tg.write_if_changed(out_h, "\n".join(h_lines))
    tg.write_if_changed(out_c, "\n".join(c_parts))


def main() -> None:
    p = argparse.ArgumentParser(description="Generate C prefix tables from the oracle dump.")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    p.add_argument("--out-c", type=Path, default=DEFAULT_C)
    p.add_argument("--out-h", type=Path, default=DEFAULT_H)
    args = p.parse_args()
    generate(args.dump, args.manifest, args.out_c, args.out_h)


if __name__ == "__main__":
    main()
