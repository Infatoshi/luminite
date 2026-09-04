#!/usr/bin/env python3
"""Emit hellstone/src/worldgen/schema_*.inc from schema_map.json.

Classification is explicit in the mapping. Census written=false is never
used to infer invariant. Do not hand-edit the emitted .inc files.
"""

from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

SECTION_FILES = (
    "world_globals.bin",
    "generation_globals.bin",
    "structures.bin",
    "collections.bin",
    "work.bin",
    "random.bin",
)

SECTION_INDEX = {
    "world_globals": 0,
    "generation_globals": 1,
    "structures": 2,
    "collections": 3,
    "work": 4,
    "random": 5,
}

REQUIRED_ARRAY_STORES = ("GenVars.tunnelX", "GenVars.mCaveX", "GenVars.mCaveY")
PACKED_ONLY_NAMES = {"WorldGen._postGenActions.Count"}
RNG_OBJECT_NAMES = {"Main._rand", "WorldGen._genRand"}
# Schema Skip + other_section; native bind lives in packed work.bin.
SKIPPED_PACKED_WRITABLE = {
    "Main.liquid": {
        "bind_section": 4,
        "schema_section_name": "world_globals",
        "kind": "SB_LIQUID_ARR",
        "clr": "Terraria.Liquid[]",
    },
    "Main.liquidBuffer": {
        "bind_section": 4,
        "schema_section_name": "world_globals",
        "kind": "SB_LIQUID_BUFFER_ARR",
        "clr": "Terraria.LiquidBuffer[]",
    },
}
BIND_KINDS = {
    "SB_BOOL",
    "SB_I32",
    "SB_U16",
    "SB_F32",
    "SB_F64",
    "SB_I32_ARR",
    "SB_I32_PTR_ARR",
    "SB_LIQUID_ARR",
    "SB_LIQUID_BUFFER_ARR",
    "SB_CHEST_ARR",
    "SB_NPC_ARR",
    "SB_I32_2D",
    "SB_DICT_POINT_BOOL",
    "SB_POINT_ARR",
    "SB_I32_LIST",
}

COUNTED_TILES_CLR = (
    "System.Collections.Generic.Dictionary`2[[Microsoft.Xna.Framework.Point, FNA, "
    "Version=23.10.0.0, Culture=neutral, PublicKeyToken=null],[System.Boolean, "
    "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, "
    "PublicKeyToken=7cec85d7bea7798e]]"
)
CELEBRATING_NPCS_CLR = (
    "System.Collections.Generic.List`1[[System.Int32, "
    "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, "
    "PublicKeyToken=7cec85d7bea7798e]]"
)

BIND_SCHEMA_TYPES = {
    "SB_BOOL": (1, "System.Boolean"),
    "SB_U16": (5, "System.UInt16"),
    "SB_I32": (6, "System.Int32"),
    "SB_F32": (10, "System.Single"),
    "SB_F64": (11, "System.Double"),
    "SB_I32_ARR": (14, "System.Int32[]"),
    "SB_I32_PTR_ARR": (14, "System.Int32[]"),
    "SB_LIQUID_ARR": (14, "Terraria.Liquid[]"),
    "SB_LIQUID_BUFFER_ARR": (14, "Terraria.LiquidBuffer[]"),
    "SB_CHEST_ARR": (14, "Terraria.Chest[]"),
    "SB_NPC_ARR": (14, "Terraria.NPC[]"),
    "SB_I32_2D": (14, "System.Int32[,]"),
    "SB_DICT_POINT_BOOL": (18, COUNTED_TILES_CLR),
    "SB_POINT_ARR": (14, "Microsoft.Xna.Framework.Point[]"),
    "SB_I32_LIST": (15, CELEBRATING_NPCS_CLR),
}


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_schema_inc: " + msg)


def load_json(path: Path) -> dict:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def rd_i32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated i32")
    (v,) = struct.unpack_from("<i", data, o)
    return v, o + 4


def rd_u32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated u32")
    (v,) = struct.unpack_from("<I", data, o)
    return v, o + 4


def rd_u8(data: bytes, o: int) -> tuple[int, int]:
    if o >= len(data):
        fail("truncated u8")
    return data[o], o + 1


def rd_str(data: bytes, o: int) -> tuple[str, int]:
    n, o = rd_i32(data, o)
    if n < 0 or o + n > len(data):
        fail("truncated string")
    s = data[o : o + n].decode("utf-8")
    return s, o + n


def schema_fields_and_header(schema_bin: Path) -> tuple[dict[str, dict], str, int, int]:
    data = schema_bin.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    o = 0
    magic, o = rd_u32(data, o)
    fmt, o = rd_u32(data, o)
    schema_ver, o = rd_u32(data, o)
    field_count, o = rd_u32(data, o)
    include_count, o = rd_u32(data, o)
    skip_count, o = rd_u32(data, o)
    census_read, o = rd_u32(data, o)
    census_method, o = rd_u32(data, o)
    if magic != 0x53434D4C or fmt != 2 or schema_ver != 1:
        fail("bad schema header")
    fields: dict[str, dict] = {}
    for _ in range(field_count):
        path, o = rd_str(data, o)
        section, o = rd_str(data, o)
        decl, o = rd_str(data, o)
        name, o = rd_str(data, o)
        clr, o = rd_str(data, o)
        kind, o = rd_u8(data, o)
        action, o = rd_u8(data, o)
        is_static, o = rd_u8(data, o)
        reason, o = rd_str(data, o)
        evidence, o = rd_str(data, o)
        if path in fields:
            fail("duplicate schema.bin path " + path)
        fields[path] = {
            "section": SECTION_INDEX.get(section),
            "section_name": section,
            "decl": decl,
            "field_name": name,
            "clr": clr,
            "kind": kind,
            "action": action,
            "static": is_static,
            "reason": reason,
            "evidence": evidence,
        }
        if action not in (0, 1):
            fail("bad schema action %d for %s" % (action, path))
    if include_count + skip_count != field_count:
        fail("schema include/skip counts do not cover all fields")
    return fields, digest, include_count, skip_count


def packed_names(packed_dir: Path) -> list[list[str]]:
    out: list[list[str]] = []
    for fname in SECTION_FILES:
        data = (packed_dir / fname).read_bytes()
        mag, o = rd_u32(data, 0)
        ver, o = rd_u32(data, o)
        cnt, o = rd_i32(data, o)
        if mag != 0x31474D4C or ver != 1 or cnt < 0:
            fail("bad packed section " + fname)
        names: list[str] = []
        seen: set[str] = set()
        for _ in range(cnt):
            name, o = rd_str(data, o)
            plen, o = rd_i32(data, o)
            if plen < 0 or o + plen > len(data):
                fail("bad packed payload " + fname)
            o += plen
            if name in seen:
                fail("duplicate packed name %s in %s" % (name, fname))
            seen.add(name)
            names.append(name)
        if o != len(data):
            fail("trailing packed bytes " + fname)
        out.append(names)
    return out


def key(row: dict) -> tuple[str, int]:
    return (row["name"], int(row["section"]))


def require_list(mapping: dict, name: str) -> list:
    rows = mapping.get(name)
    if not isinstance(rows, list) or not rows:
        fail("mapping.%s must be a non-empty list" % name)
    return rows


def check_unique(rows: list, table: str) -> set[tuple[str, int]]:
    seen: set[tuple[str, int]] = set()
    for i, row in enumerate(rows):
        if not isinstance(row, dict):
            fail("%s[%d] is not an object" % (table, i))
        if "name" not in row or "section" not in row:
            fail("%s[%d] missing name/section" % (table, i))
        if row.get("infer_from_census") or row.get("infer_invariant_from_census_written"):
            fail("%s %s infers class from census" % (table, row["name"]))
        if "class" in row:
            fail("%s %s has a nested class; table membership is the class" % (table, row["name"]))
        k = key(row)
        if k in seen:
            fail("duplicate %s name %s section %d" % (table, k[0], k[1]))
        seen.add(k)
        if not isinstance(row["name"], str) or not row["name"]:
            fail("%s[%d] empty name" % (table, i))
        if int(row["section"]) < 0 or int(row["section"]) > 5:
            fail("%s %s bad section" % (table, row["name"]))
    return seen


def c_escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def emit_named_rows(rows: list) -> str:
    lines = []
    for row in rows:
        lines.append('    {"%s", %d},' % (c_escape(row["name"]), int(row["section"])))
    return "\n".join(lines)


def emit_bind_rows(rows: list) -> str:
    lines = []
    for row in rows:
        kind = row["kind"]
        if kind not in BIND_KINDS:
            fail("unknown bind kind %s for %s" % (kind, row["name"]))
        count = str(row["count"])
        field = str(row["field"])
        if not field or any(c in field for c in " \t;{}"):
            fail("bad bind field " + field)
        lines.append(
            '    {"%s", %d, %s, %s, SB_OFF(%s)},'
            % (c_escape(row["name"]), int(row["section"]), kind, count, field)
        )
    return "\n".join(lines)


def validate(mapping: dict, schema_fields: dict[str, dict], digest: str, packed: list[list[str]] | None) -> None:
    if mapping.get("infer_invariant_from_census_written", False):
        fail("refusing to infer invariant from census written=false")
    want_hash = mapping.get("schema_sha256")
    if want_hash != digest:
        fail("schema_sha256 mismatch mapping=%s schema.bin=%s" % (want_hash, digest))

    bind = require_list(mapping, "bind")
    writable = require_list(mapping, "writable")
    unobserved = require_list(mapping, "unobserved_writable")
    invariant = require_list(mapping, "invariant")
    bind_keys = check_unique(bind, "bind")
    wr_keys = check_unique(writable, "writable")
    un_keys = check_unique(unobserved, "unobserved_writable")
    inv_keys = check_unique(invariant, "invariant")
    packed_keys = (
        {(name, section) for section, names in enumerate(packed) for name in names}
        if packed is not None
        else set()
    )

    overlap = wr_keys & un_keys
    if overlap:
        fail("writable/unobserved overlap %s" % sorted(overlap)[0][0])
    overlap = wr_keys & inv_keys
    if overlap:
        fail("writable/invariant overlap %s" % sorted(overlap)[0][0])
    overlap = un_keys & inv_keys
    if overlap:
        fail("unobserved/invariant overlap %s" % sorted(overlap)[0][0])
    overlap = bind_keys & inv_keys
    if overlap:
        fail("bind/invariant overlap %s" % sorted(overlap)[0][0])

    names_used = {n for n, _s in bind_keys | wr_keys | un_keys | inv_keys}
    for name in names_used:
        if name not in schema_fields and name not in PACKED_ONLY_NAMES:
            fail("unknown schema name " + name)

    for table, rows in (
        ("bind", bind),
        ("writable", writable),
        ("unobserved_writable", unobserved),
        ("invariant", invariant),
    ):
        for row in rows:
            meta = schema_fields.get(row["name"])
            if meta is None:
                continue
            if meta["section"] is None:
                fail("%s %s uses unsupported schema section %s" % (table, row["name"], meta["section_name"]))
            row_key = key(row)
            schema_section_match = int(row["section"]) == meta["section"]
            skipped_native_match = row_key in un_keys and row_key in bind_keys
            if not schema_section_match and row_key not in packed_keys and not skipped_native_match:
                fail(
                    "%s %s section %d matches neither schema, packed data, nor an explicit skipped native binding"
                    % (table, row["name"], int(row["section"]))
                )
            rng_object = row["name"] in RNG_OBJECT_NAMES and int(row["section"]) == 5
            if schema_section_match and table == "writable" and meta["action"] != 0 and not rng_object:
                fail("%s %s schema action is not Include" % (table, row["name"]))
            if rng_object and (meta["action"] != 1 or table != "writable"):
                fail("%s must be a skipped writable RNG object" % row["name"])
            if schema_section_match and table == "unobserved_writable" and meta["action"] != 1:
                fail("unobserved_writable %s schema action is not Skip" % row["name"])

    for row in bind:
        if key(row) not in wr_keys and key(row) not in un_keys:
            fail("bind %s section %d is not writable or unobserved" % (row["name"], row["section"]))
        if row.get("kind") not in BIND_KINDS:
            fail("bind %s missing kind" % row["name"])
        if "count" not in row or "field" not in row:
            fail("bind %s missing count/field" % row["name"])
        meta = schema_fields.get(row["name"])
        if meta is None:
            fail("bind %s lacks schema metadata" % row["name"])
        expected_action = 0 if key(row) in wr_keys else 1
        if int(row["section"]) == meta["section"] and meta["action"] != expected_action:
            fail(
                "bind %s schema action %d does not match mapped class"
                % (row["name"], meta["action"])
            )
        expected_kind, expected_clr = BIND_SCHEMA_TYPES[row["kind"]]
        if meta["kind"] != expected_kind or meta["clr"] != expected_clr:
            fail(
                "bind %s type %s does not match schema kind=%d clr=%s"
                % (row["name"], row["kind"], meta["kind"], meta["clr"])
            )

    for k in un_keys:
        if k not in bind_keys:
            fail("unobserved %s section %d lacks a bind row" % (k[0], k[1]))

    audit = mapping.get("source_audit")
    if not isinstance(audit, dict):
        fail("source_audit missing")
    for name in REQUIRED_ARRAY_STORES:
        ev = audit.get(name)
        if not isinstance(ev, dict):
            fail("source_audit missing for " + name)
        if ev.get("store_kind") != "array_element_store":
            fail("source_audit %s must record array_element_store" % name)
        if ev.get("census_written") is not False:
            fail("source_audit %s must record census_written=false" % name)
        if not ev.get("stores"):
            fail("source_audit %s missing stores" % name)
        bind_hits = [r for r in bind if r["name"] == name]
        wr_hits = [r for r in writable if r["name"] == name]
        inv_hits = [r for r in invariant if r["name"] == name]
        if not bind_hits or not wr_hits:
            fail("%s must be writable and bound" % name)
        if inv_hits:
            fail("%s must not be invariant; census written=false is stale" % name)
        for row in bind_hits:
            if row.get("kind") != "SB_I32_PTR_ARR":
                fail("%s bind kind must be SB_I32_PTR_ARR" % name)

    for name, spec in SKIPPED_PACKED_WRITABLE.items():
        meta = schema_fields.get(name)
        if meta is None:
            fail("skipped packed writable missing schema metadata " + name)
        if meta["action"] != 1:
            fail("%s must be schema-skipped (other_section)" % name)
        if meta["section_name"] != spec["schema_section_name"]:
            fail("%s schema section %s is not %s" % (name, meta["section_name"], spec["schema_section_name"]))
        if meta["kind"] != 14 or meta["clr"] != spec["clr"]:
            fail("%s schema type kind=%s clr=%s" % (name, meta["kind"], meta["clr"]))
        bind_hits = [r for r in bind if r["name"] == name]
        wr_hits = [r for r in writable if r["name"] == name]
        un_hits = [r for r in unobserved if r["name"] == name]
        inv_hits = [r for r in invariant if r["name"] == name]
        if wr_hits or inv_hits:
            fail("%s must not be a normal writable or invariant field" % name)
        if not bind_hits or not un_hits:
            fail("%s must be an explicit skipped writable binding" % name)
        if len(bind_hits) != 1 or len(un_hits) != 1:
            fail("%s skipped writable rows must be unique" % name)
        if int(bind_hits[0]["section"]) != spec["bind_section"]:
            fail("%s bind section must be packed work (%d)" % (name, spec["bind_section"]))
        if int(un_hits[0]["section"]) != spec["bind_section"]:
            fail("%s skipped writable section must be packed work (%d)" % (name, spec["bind_section"]))
        if bind_hits[0].get("kind") != spec["kind"]:
            fail("%s bind kind must be %s" % (name, spec["kind"]))
        if packed is not None and (name, spec["bind_section"]) not in packed_keys:
            fail("%s must be packed in section %d" % (name, spec["bind_section"]))

    required_object_binds = (
        ("Main.chest", 3, "SB_CHEST_ARR"),
        ("Main.npc", 3, "SB_NPC_ARR"),
        ("WorldGen.trapDiag", 0, "SB_I32_2D"),
        ("WorldGen.CountedTiles", 0, "SB_DICT_POINT_BOOL"),
    )
    for name, section, kind in required_object_binds:
        bind_hits = [r for r in bind if r["name"] == name]
        wr_hits = [r for r in writable if r["name"] == name]
        inv_hits = [r for r in invariant if r["name"] == name]
        if not bind_hits or not wr_hits:
            fail("%s must be writable and bound" % name)
        if inv_hits:
            fail("%s must not be invariant" % name)
        if int(bind_hits[0]["section"]) != section:
            fail("%s bind section must be %d" % (name, section))
        if bind_hits[0].get("kind") != kind:
            fail("%s bind kind must be %s" % (name, kind))
        if packed is not None and (name, section) not in packed_keys:
            fail("%s must be packed in section %d" % (name, section))

    if packed is not None:
        classified = wr_keys | inv_keys | un_keys
        for section, names in enumerate(packed):
            for name in names:
                if (name, section) not in classified:
                    fail("packed field %s section %d has no mapping class" % (name, section))


def write_atomic(path: Path, text: str) -> None:
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


def emit_files(mapping: dict, outdir: Path, digest: str) -> None:
    bind = mapping["bind"]
    writable = mapping["writable"]
    unobserved = mapping["unobserved_writable"]
    invariant = mapping["invariant"]

    bind_txt = """/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 %s
 * section is tr_checkpoint.bin_section index:
 *   0 world_globals, 1 generation_globals, 2 structures,
 *   3 collections, 4 work, 5 random.
 */
enum {
    SB_BOOL = 1,
    SB_I32 = 2,
    SB_U16 = 3,
    SB_F32 = 4,
    SB_F64 = 5,
    SB_I32_ARR = 6,
    SB_I32_PTR_ARR = 7,
    SB_LIQUID_ARR = 8,
    SB_LIQUID_BUFFER_ARR = 9,
    SB_CHEST_ARR = 10,
    SB_I32_2D = 11,
    SB_DICT_POINT_BOOL = 12,
    SB_NPC_ARR = 13,
    SB_POINT_ARR = 14,
    SB_I32_LIST = 15
};

typedef struct {
    const char *name;
    uint8_t section;
    uint8_t kind;
    uint16_t count;
    size_t offset;
} sb_row_t;

#define SB_OFF(field) ((size_t)offsetof(tr_worldgen_sim_t, field))

static const sb_row_t k_schema_bind[] = {
%s
};

#undef SB_OFF

enum { k_schema_bind_count = (int)(sizeof(k_schema_bind) / sizeof(k_schema_bind[0])) };
""" % (digest, emit_bind_rows(bind))

    writable_txt = """/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 %s
 * A listed field without a native binding fails closed before oracle
 * baseline comparison.
 */
typedef struct {
    const char *name;
    uint8_t section;
} sb_writable_t;

static const sb_writable_t k_schema_writable[] = {
%s
};

enum { k_schema_writable_count =
    (int)(sizeof(k_schema_writable) / sizeof(k_schema_writable[0])) };
""" % (digest, emit_named_rows(writable))

    unobserved_txt = """/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 %s
 * The schema excludes these pass-writable fields because the registered
 * pass closure never reads them. Native state and mutation tests remain
 * required. Oracle comparison is unavailable for these fields.
 */
static const sb_writable_t k_schema_unobserved_writable[] = {
%s
};

enum { k_schema_unobserved_writable_count =
    (int)(sizeof(k_schema_unobserved_writable)
          / sizeof(k_schema_unobserved_writable[0])) };
""" % (digest, emit_named_rows(unobserved))

    invariant_txt = """/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 %s
 * A new field is unsupported until it receives an explicit classification.
 * Census written=false is not a classification.
 */
typedef struct {
    const char *name;
    uint8_t section;
} sb_invariant_t;

static const sb_invariant_t k_schema_invariant[] = {
%s
};

enum { k_schema_invariant_count =
    (int)(sizeof(k_schema_invariant) / sizeof(k_schema_invariant[0])) };
""" % (digest, emit_named_rows(invariant))

    write_atomic(outdir / "schema_bind.inc", bind_txt)
    write_atomic(outdir / "schema_writable.inc", writable_txt)
    write_atomic(outdir / "schema_unobserved_writable.inc", unobserved_txt)
    write_atomic(outdir / "schema_invariant.inc", invariant_txt)


def generate(map_path: Path, schema_bin: Path, outdir: Path, packed_dir: Path | None) -> None:
    mapping = load_json(map_path)
    fields, digest, _inc, _skip = schema_fields_and_header(schema_bin)
    packed = packed_names(packed_dir) if packed_dir is not None else None
    validate(mapping, fields, digest, packed)
    outdir.mkdir(parents=True, exist_ok=True)
    emit_files(mapping, outdir, digest)
    print(
        "wrote schema_*.inc schema_sha256 %s bind=%d writable=%d unobserved=%d invariant=%d"
        % (
            digest,
            len(mapping["bind"]),
            len(mapping["writable"]),
            len(mapping["unobserved_writable"]),
            len(mapping["invariant"]),
        )
    )


def selftest(map_path: Path, schema_bin: Path, packed_dir: Path) -> None:
    mapping = load_json(map_path)
    fields, digest, _inc, _skip = schema_fields_and_header(schema_bin)
    packed = packed_names(packed_dir)
    validate(mapping, fields, digest, packed)

    bad = json.loads(json.dumps(mapping))
    bad["bind"].append(dict(bad["bind"][0]))
    try:
        validate(bad, fields, digest, packed)
        fail("duplicate bind did not fail closed")
    except SystemExit as e:
        if "duplicate bind" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["bind"][0]["name"] = "DoesNot.Exist"
    try:
        validate(bad, fields, digest, packed)
        fail("unknown bind name did not fail closed")
    except SystemExit as e:
        if "unknown schema name" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["infer_invariant_from_census_written"] = True
    try:
        validate(bad, fields, digest, packed)
        fail("census inference did not fail closed")
    except SystemExit as e:
        if "infer invariant" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    name = "GenVars.tunnelX"
    bad["writable"] = [r for r in bad["writable"] if r["name"] != name]
    bad["invariant"].append({"name": name, "section": 1})
    bad["bind"] = [r for r in bad["bind"] if r["name"] != name]
    try:
        validate(bad, fields, digest, packed)
        fail("stale written=false invariant did not fail closed")
    except SystemExit as e:
        if "must not be invariant" not in str(e) and "must be writable and bound" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["bind"][0]["section"] = (int(bad["bind"][0]["section"]) + 1) % 6
    try:
        validate(bad, fields, digest, packed)
        fail("wrong schema section did not fail closed")
    except SystemExit as e:
        if "matches neither schema" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["bind"][0]["kind"] = "SB_F64"
    try:
        validate(bad, fields, digest, packed)
        fail("wrong bind type did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e):
            raise

    liquid_bind = [r for r in mapping["bind"] if r["name"] == "Main.liquid"]
    buffer_bind = [r for r in mapping["bind"] if r["name"] == "Main.liquidBuffer"]
    if not liquid_bind or not buffer_bind:
        fail("Main.liquid and Main.liquidBuffer must be bound")
    if liquid_bind[0]["kind"] == buffer_bind[0]["kind"]:
        fail("liquid array bind kinds must stay distinct")
    if BIND_SCHEMA_TYPES[liquid_bind[0]["kind"]][1] != "Terraria.Liquid[]":
        fail("Main.liquid bind kind must validate Terraria.Liquid[]")
    if BIND_SCHEMA_TYPES[buffer_bind[0]["kind"]][1] != "Terraria.LiquidBuffer[]":
        fail("Main.liquidBuffer bind kind must validate Terraria.LiquidBuffer[]")

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "Main.liquid":
            row["kind"] = "SB_LIQUID_BUFFER_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("Main.liquid LiquidBuffer[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_LIQUID_ARR" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "Main.liquidBuffer":
            row["kind"] = "SB_LIQUID_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("Main.liquidBuffer Liquid[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_LIQUID_BUFFER_ARR" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["unobserved_writable"] = [r for r in bad["unobserved_writable"] if r["name"] != "Main.liquid"]
    bad["invariant"].append({"name": "Main.liquid", "section": 4})
    bad["bind"] = [r for r in bad["bind"] if r["name"] != "Main.liquid"]
    try:
        validate(bad, fields, digest, packed)
        fail("Main.liquid invariant fallback did not fail closed")
    except SystemExit as e:
        if "explicit skipped writable" not in str(e) and "must not be a normal writable or invariant" not in str(e):
            raise

    chest_bind = [r for r in mapping["bind"] if r["name"] == "Main.chest"]
    npc_bind = [r for r in mapping["bind"] if r["name"] == "Main.npc"]
    trap_bind = [r for r in mapping["bind"] if r["name"] == "WorldGen.trapDiag"]
    counted_bind = [r for r in mapping["bind"] if r["name"] == "WorldGen.CountedTiles"]
    if not chest_bind:
        fail("Main.chest must be bound")
    if chest_bind[0]["kind"] != "SB_CHEST_ARR":
        fail("Main.chest bind kind must be SB_CHEST_ARR")
    if BIND_SCHEMA_TYPES[chest_bind[0]["kind"]][1] != "Terraria.Chest[]":
        fail("Main.chest bind kind must validate Terraria.Chest[]")
    if not npc_bind:
        fail("Main.npc must be bound")
    if npc_bind[0]["kind"] != "SB_NPC_ARR":
        fail("Main.npc bind kind must be SB_NPC_ARR")
    if BIND_SCHEMA_TYPES[npc_bind[0]["kind"]][1] != "Terraria.NPC[]":
        fail("Main.npc bind kind must validate Terraria.NPC[]")
    if not trap_bind:
        fail("WorldGen.trapDiag must be bound")
    if trap_bind[0]["kind"] != "SB_I32_2D":
        fail("WorldGen.trapDiag bind kind must be SB_I32_2D")
    if BIND_SCHEMA_TYPES[trap_bind[0]["kind"]][1] != "System.Int32[,]":
        fail("WorldGen.trapDiag bind kind must validate System.Int32[,]")
    if not counted_bind:
        fail("WorldGen.CountedTiles must be bound")
    if counted_bind[0]["kind"] != "SB_DICT_POINT_BOOL":
        fail("WorldGen.CountedTiles bind kind must be SB_DICT_POINT_BOOL")
    if BIND_SCHEMA_TYPES[counted_bind[0]["kind"]][1] != COUNTED_TILES_CLR:
        fail("WorldGen.CountedTiles bind kind must validate Dictionary<Point,bool>")
    heart_bind = [r for r in mapping["bind"] if r["name"] == "WorldGen.heartPos"]
    if not heart_bind:
        fail("WorldGen.heartPos must be bound")
    if heart_bind[0]["kind"] != "SB_POINT_ARR":
        fail("WorldGen.heartPos bind kind must be SB_POINT_ARR")
    if BIND_SCHEMA_TYPES[heart_bind[0]["kind"]][1] != "Microsoft.Xna.Framework.Point[]":
        fail("WorldGen.heartPos bind kind must validate Microsoft.Xna.Framework.Point[]")

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "Main.chest":
            row["kind"] = "SB_LIQUID_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("Main.chest Liquid[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_CHEST_ARR" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "WorldGen.trapDiag":
            row["kind"] = "SB_I32_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("WorldGen.trapDiag Int32[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_I32_2D" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["writable"] = [r for r in bad["writable"] if r["name"] != "Main.chest"]
    bad["invariant"].append({"name": "Main.chest", "section": 3})
    bad["bind"] = [r for r in bad["bind"] if r["name"] != "Main.chest"]
    try:
        validate(bad, fields, digest, packed)
        fail("Main.chest invariant fallback did not fail closed")
    except SystemExit as e:
        if "must not be invariant" not in str(e) and "must be writable and bound" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "WorldGen.heartPos":
            row["kind"] = "SB_I32_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("WorldGen.heartPos Int32[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_POINT_ARR" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "WorldGen.CountedTiles":
            row["kind"] = "SB_I32_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("WorldGen.CountedTiles Int32[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_DICT_POINT_BOOL" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["writable"] = [r for r in bad["writable"] if r["name"] != "WorldGen.CountedTiles"]
    bad["invariant"].append({"name": "WorldGen.CountedTiles", "section": 0})
    bad["bind"] = [r for r in bad["bind"] if r["name"] != "WorldGen.CountedTiles"]
    try:
        validate(bad, fields, digest, packed)
        fail("WorldGen.CountedTiles invariant fallback did not fail closed")
    except SystemExit as e:
        if "must not be invariant" not in str(e) and "must be writable and bound" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    for row in bad["bind"]:
        if row["name"] == "Main.npc":
            row["kind"] = "SB_CHEST_ARR"
            break
    try:
        validate(bad, fields, digest, packed)
        fail("Main.npc Chest[] kind did not fail closed")
    except SystemExit as e:
        if "does not match schema" not in str(e) and "bind kind must be SB_NPC_ARR" not in str(e):
            raise

    bad = json.loads(json.dumps(mapping))
    bad["writable"] = [r for r in bad["writable"] if r["name"] != "Main.npc"]
    bad["invariant"].append({"name": "Main.npc", "section": 3})
    bad["bind"] = [r for r in bad["bind"] if r["name"] != "Main.npc"]
    try:
        validate(bad, fields, digest, packed)
        fail("Main.npc invariant fallback did not fail closed")
    except SystemExit as e:
        if "must not be invariant" not in str(e) and "must be writable and bound" not in str(e):
            raise

    print("PASS gen_schema_inc selftest")


def main(argv: list[str]) -> int:
    if len(argv) >= 2 and argv[1] == "selftest":
        if len(argv) != 5:
            fail("usage: gen_schema_inc.py selftest MAP.json SCHEMA.bin PACKED_DIR")
        selftest(Path(argv[2]), Path(argv[3]), Path(argv[4]))
        return 0
    if len(argv) not in (4, 5):
        fail("usage: gen_schema_inc.py MAP.json SCHEMA.bin OUTDIR [PACKED_DIR]")
    packed = Path(argv[4]) if len(argv) == 5 else None
    generate(Path(argv[1]), Path(argv[2]), Path(argv[3]), packed)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
