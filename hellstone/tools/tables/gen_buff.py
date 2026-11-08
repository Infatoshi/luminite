#!/usr/bin/env python3
"""Generate hellstone buff tables from the oracle dump. Do not hand-type values."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tablegen as tg

SKIPPED: dict[str, str] = {}

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/buff.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/manifest.json")
DEFAULT_C = Path("src/tables/buff.c")
DEFAULT_H = Path("include/terraria/tables/buff.h")

BOOL_KEYS = (
    "BuffID.Sets.CanBeRemovedByNetMessage",
    "BuffID.Sets.IsAFlaskBuff",
    "BuffID.Sets.IsATagBuff",
    "BuffID.Sets.IsFedState",
    "BuffID.Sets.IsWellFed",
    "BuffID.Sets.LongerExpertDebuff",
    "BuffID.Sets.NurseCannotRemoveDebuff",
    "BuffID.Sets.TimeLeftDoesNotDecrease",
    "Main.buffDoubleApply",
    "Main.buffNoSave",
    "Main.buffNoTimeDisplay",
    "Main.debuff",
    "Main.lightPet",
    "Main.meleeBuff",
    "Main.persistentBuff",
    "Main.pvpBuff",
    "Main.vanityPet",
)

MOUNT_KEY = "BuffID.Sets.BasicMountData"
GRANT_KEY = "BuffID.Sets.GrantImmunityWith"
ALPHA_KEY = "Main.buffAlpha"
ID_KEY = "id"


def buff_suffix(key: str) -> str:
    if key.startswith("BuffID.Sets."):
        return "sets_" + tg.snake(key[len("BuffID.Sets."):])
    if key.startswith("Main."):
        return "main_" + tg.snake(key[len("Main."):])
    return tg.snake(key)


def require_keys(row: dict, keys: set[str], where: str) -> None:
    got = set(row.keys())
    extra = got - keys
    missing = keys - got
    if extra:
        tg.fail(f"{where}: unknown keys {sorted(extra)}")
    if missing:
        tg.fail(f"{where}: missing keys {sorted(missing)}")


def generate(dump_path: Path, manifest_path: Path, out_c: Path, out_h: Path) -> None:
    if not dump_path.is_file():
        tg.fail(f"dump not found: {dump_path}")
    if not manifest_path.is_file():
        tg.fail(f"manifest not found: {manifest_path}")

    sha = tg.sha256_file(dump_path)
    meta = tg.load_manifest_table(manifest_path, "buff")
    want_sha = meta.get("sha256")
    want_rows = meta.get("rows")
    if want_sha != sha:
        tg.fail(f"dump sha256 {sha} != manifest {want_sha}")

    rows = tg.load_jsonl(dump_path)
    if want_rows != len(rows):
        tg.fail(f"dump rows {len(rows)} != manifest {want_rows}")
    if not rows:
        tg.fail("buff dump is empty")

    expected_keys = set(rows[0].keys())
    for skipped in SKIPPED:
        if skipped not in expected_keys and "." not in skipped:
            tg.fail(f"SKIPPED field {skipped} is not in the dump")
    for i, row in enumerate(rows):
        require_keys(row, expected_keys, f"buff row {i}")

    unknown = expected_keys - set(BOOL_KEYS) - {MOUNT_KEY, GRANT_KEY, ALPHA_KEY, ID_KEY}
    unknown -= set(SKIPPED)
    if unknown:
        tg.fail("unrepresentable dump keys not in SKIPPED: " + ", ".join(sorted(unknown)))

    n = len(rows)
    ids: list[int] = []
    bool_cols: dict[str, list[bool]] = {k: [] for k in BOOL_KEYS}
    mount_present: list[bool] = []
    mount_face: list[bool] = []
    mount_id: list[int] = []
    grant_off: list[int] = []
    grant_count: list[int] = []
    grant_pool: list[int] = []
    alpha_bits: list[int] = []

    for i, row in enumerate(rows):
        ident = row[ID_KEY]
        if type(ident) is not int:
            tg.fail(f"row {i}: id is not int")
        ids.append(ident)
        if ident != i:
            tg.fail(f"row {i}: id {ident} is not the row index")

        for key in BOOL_KEYS:
            val = row[key]
            if type(val) is not bool:
                tg.fail(f"row {i} {key}: expected bool")
            bool_cols[key].append(val)

        mount = row[MOUNT_KEY]
        if mount is None:
            mount_present.append(False)
            mount_face.append(False)
            mount_id.append(0)
        elif isinstance(mount, dict):
            require_keys(mount, {"faceLeft", "mountID"}, f"row {i} {MOUNT_KEY}")
            if type(mount["faceLeft"]) is not bool:
                tg.fail(f"row {i} {MOUNT_KEY}.faceLeft: expected bool")
            if type(mount["mountID"]) is not int:
                tg.fail(f"row {i} {MOUNT_KEY}.mountID: expected int")
            mount_present.append(True)
            mount_face.append(mount["faceLeft"])
            mount_id.append(mount["mountID"])
        else:
            tg.fail(f"row {i} {MOUNT_KEY}: expected object or null")

        grant = row[GRANT_KEY]
        if not isinstance(grant, list):
            tg.fail(f"row {i} {GRANT_KEY}: expected list")
        grant_off.append(len(grant_pool))
        grant_count.append(len(grant))
        for j, item in enumerate(grant):
            if type(item) is not int:
                tg.fail(f"row {i} {GRANT_KEY}[{j}]: expected int")
            grant_pool.append(item)

        alpha_bits.append(tg.parse_f32_bits(row[ALPHA_KEY], f"row {i} {ALPHA_KEY}"))

    h_lines = [
        "/* Generated by hellstone/tools/tables/gen_buff.py. Do not edit. */",
        f"/* dump sha256 {sha} rows {n} */",
        "",
        "#ifndef TERRARIA_TABLES_BUFF_H",
        "#define TERRARIA_TABLES_BUFF_H",
        "",
        "#include <stdbool.h>",
        "#include <stdint.h>",
        "",
        f"#define TR_BUFF_DUMP_SHA256 \"{sha}\"",
        f"#define TR_BUFF_ROW_COUNT {n}",
        "",
        "int tr_buff_row_count(void);",
        "const char *tr_buff_dump_sha256(void);",
        "int tr_buff_find(int32_t id);",
        "",
        "int32_t tr_buff_id(int row);",
        "bool tr_buff_sets_basic_mount_data_is_null(int row);",
        "bool tr_buff_sets_basic_mount_data_face_left(int row);",
        "int32_t tr_buff_sets_basic_mount_data_mount_id(int row);",
    ]
    for key in BOOL_KEYS:
        h_lines.append(f"bool tr_buff_{buff_suffix(key)}(int row);")
    h_lines += [
        "int tr_buff_sets_grant_immunity_with_count(int row);",
        "int32_t tr_buff_sets_grant_immunity_with_at(int row, int i);",
        "uint32_t tr_buff_main_buff_alpha_bits(int row);",
        "float tr_buff_main_buff_alpha(int row);",
        "const char *tr_buff_str(uint32_t off);",
        "",
        "#endif",
        "",
    ]

    c_parts: list[str] = [
        "/* Generated by hellstone/tools/tables/gen_buff.py. Do not edit. */",
        f"/* dump sha256 {sha} rows {n} */",
        "",
        "#include \"terraria/tables/buff.h\"",
        "",
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "#include <string.h>",
        "",
        "static void tr_buff_fail(const char *what)",
        "{",
        "    fprintf(stderr, \"FAIL buff table: %s\\n\", what);",
        "    abort();",
        "}",
        "",
        "static int tr_buff_row(int row)",
        "{",
        "    if (row < 0 || row >= TR_BUFF_ROW_COUNT)",
        "        tr_buff_fail(\"row out of range\");",
        "    return row;",
        "}",
        "",
        "static int tr_buff_bit(const uint8_t *bits, int row)",
        "{",
        "    unsigned u = (unsigned)tr_buff_row(row);",
        "    return (int)((bits[u >> 3u] >> (u & 7u)) & 1u);",
        "}",
        "",
        "static const char tr_buff_strings[1] = {0};",
        "",
        tg.emit_array("k_tr_buff_id", "int32_t", ids, tg.fmt_int, 16, "TR_BUFF_ROW_COUNT"),
        "",
        tg.emit_array(
            "k_tr_buff_mount_present",
            "uint8_t",
            tg.pack_bits(mount_present),
            tg.fmt_u8,
            16,
            "(TR_BUFF_ROW_COUNT + 7) / 8",
        ),
        "",
        tg.emit_array(
            "k_tr_buff_mount_face_left",
            "uint8_t",
            tg.pack_bits(mount_face),
            tg.fmt_u8,
            16,
            "(TR_BUFF_ROW_COUNT + 7) / 8",
        ),
        "",
        tg.emit_array(
            "k_tr_buff_mount_id",
            choose_ctype_name(mount_id),
            mount_id,
            tg.fmt_int,
            16,
            "TR_BUFF_ROW_COUNT",
        ),
        "",
    ]

    for key in BOOL_KEYS:
        ident = buff_suffix(key)
        c_parts.append(
            tg.emit_array(
                f"k_tr_buff_{ident}",
                "uint8_t",
                tg.pack_bits(bool_cols[key]),
                tg.fmt_u8,
                16,
                "(TR_BUFF_ROW_COUNT + 7) / 8",
            )
        )
        c_parts.append("")

    grant_off_t = tg.choose_int_ctype(grant_off)
    grant_count_t = tg.choose_int_ctype(grant_count)
    c_parts += [
        tg.emit_array(
            "k_tr_buff_grant_pool",
            "int32_t",
            grant_pool if grant_pool else [0],
            tg.fmt_int,
            16,
            None,
        ),
        "",
        tg.emit_array(
            "k_tr_buff_grant_off",
            grant_off_t,
            grant_off,
            tg.fmt_int,
            16,
            "TR_BUFF_ROW_COUNT",
        ),
        "",
        tg.emit_array(
            "k_tr_buff_grant_count",
            grant_count_t,
            grant_count,
            tg.fmt_int,
            16,
            "TR_BUFF_ROW_COUNT",
        ),
        "",
        tg.emit_array(
            "k_tr_buff_alpha_bits",
            "uint32_t",
            alpha_bits,
            tg.fmt_u32_hex,
            8,
            "TR_BUFF_ROW_COUNT",
        ),
        "",
        "int tr_buff_row_count(void)",
        "{",
        "    return TR_BUFF_ROW_COUNT;",
        "}",
        "",
        "const char *tr_buff_dump_sha256(void)",
        "{",
        "    return TR_BUFF_DUMP_SHA256;",
        "}",
        "",
        "int32_t tr_buff_id(int row)",
        "{",
        "    return k_tr_buff_id[tr_buff_row(row)];",
        "}",
        "",
        "int tr_buff_find(int32_t id)",
        "{",
        "    if (id < 0 || id >= TR_BUFF_ROW_COUNT)",
        "        return -1;",
        "    if (k_tr_buff_id[id] != id)",
        "        return -1;",
        "    return (int)id;",
        "}",
        "",
        "bool tr_buff_sets_basic_mount_data_is_null(int row)",
        "{",
        "    return tr_buff_bit(k_tr_buff_mount_present, row) == 0;",
        "}",
        "",
        "bool tr_buff_sets_basic_mount_data_face_left(int row)",
        "{",
        "    if (tr_buff_sets_basic_mount_data_is_null(row))",
        "        tr_buff_fail(\"BasicMountData is null\");",
        "    return tr_buff_bit(k_tr_buff_mount_face_left, row) != 0;",
        "}",
        "",
        "int32_t tr_buff_sets_basic_mount_data_mount_id(int row)",
        "{",
        "    if (tr_buff_sets_basic_mount_data_is_null(row))",
        "        tr_buff_fail(\"BasicMountData is null\");",
        "    return (int32_t)k_tr_buff_mount_id[tr_buff_row(row)];",
        "}",
        "",
    ]

    for key in BOOL_KEYS:
        ident = buff_suffix(key)
        c_parts += [
            f"bool tr_buff_{ident}(int row)",
            "{",
            f"    return tr_buff_bit(k_tr_buff_{ident}, row) != 0;",
            "}",
            "",
        ]

    c_parts += [
        "int tr_buff_sets_grant_immunity_with_count(int row)",
        "{",
        "    return (int)k_tr_buff_grant_count[tr_buff_row(row)];",
        "}",
        "",
        "int32_t tr_buff_sets_grant_immunity_with_at(int row, int i)",
        "{",
        "    int count = tr_buff_sets_grant_immunity_with_count(row);",
        "    unsigned off;",
        "    if (i < 0 || i >= count)",
        "        tr_buff_fail(\"GrantImmunityWith index\");",
        "    off = (unsigned)k_tr_buff_grant_off[tr_buff_row(row)] + (unsigned)i;",
        "    return k_tr_buff_grant_pool[off];",
        "}",
        "",
        "uint32_t tr_buff_main_buff_alpha_bits(int row)",
        "{",
        "    return k_tr_buff_alpha_bits[tr_buff_row(row)];",
        "}",
        "",
        "float tr_buff_main_buff_alpha(int row)",
        "{",
        "    uint32_t bits = tr_buff_main_buff_alpha_bits(row);",
        "    float f;",
        "    memcpy(&f, &bits, sizeof(f));",
        "    return f;",
        "}",
        "",
        "const char *tr_buff_str(uint32_t off)",
        "{",
        "    if (off >= (uint32_t)sizeof(tr_buff_strings))",
        "        return NULL;",
        "    return tr_buff_strings + (size_t)off;",
        "}",
        "",
    ]

    tg.write_if_changed(out_h, "\n".join(h_lines))
    tg.write_if_changed(out_c, "\n".join(c_parts))


def choose_ctype_name(vals: list[int]) -> str:
    return tg.choose_int_ctype(vals)


def main() -> None:
    p = argparse.ArgumentParser(description="Generate C buff tables from the oracle dump.")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    p.add_argument("--out-c", type=Path, default=DEFAULT_C)
    p.add_argument("--out-h", type=Path, default=DEFAULT_H)
    args = p.parse_args()
    generate(args.dump, args.manifest, args.out_c, args.out_h)


if __name__ == "__main__":
    main()
