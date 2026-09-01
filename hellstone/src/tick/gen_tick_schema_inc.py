#!/usr/bin/env python3
"""Emit hellstone/src/tick/tick_schema_*.inc from the format-3 tick schema.

Never hand-edit the generated includes. Unknown kinds, unknown fields, and
unknown object layouts fail closed.
"""

from __future__ import annotations

import hashlib
import json
import struct
import sys
from pathlib import Path

SECTION_ORDER = (
    "identity",
    "tiles",
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random",
)

BIN_SECTIONS = (
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random",
)

PACKED_EXTRAS = {
    "structures": ("GenVars.structures",),
    "collections": (
        "Main.chest",
        "Main.sign",
        "Main.npc",
        "Main.item",
        "Main.projectile",
        "Main.player",
        "Main.dust",
        "Main.gore",
    ),
    "work": ("Main.liquid", "Main.liquidBuffer"),
    "random": ("Main._rand", "WorldGen._genRand", "WorldGen._lastSeed"),
}

KIND_MAP_REQUIRED = {
    "null": 0,
    "bool": 1,
    "i8": 2,
    "u8": 3,
    "i16": 4,
    "u16": 5,
    "i32": 6,
    "u32": 7,
    "i64": 8,
    "u64": 9,
    "f32": 10,
    "f64": 11,
    "string": 12,
    "enum": 13,
    "array": 14,
    "list": 15,
    "queue": 16,
    "hashset": 17,
    "dict": 18,
    "object": 19,
    "point": 20,
    "point16": 21,
    "rect": 22,
    "vec2": 23,
    "vec2d": 24,
    "color": 25,
    "nullable": 26,
    "tuple2": 27,
    "guid": 28,
    "datetime": 29,
    "slot_handle": 30,
    "unsupported": 255,
}

SCHEMA_MAGIC = 0x53544D4C
SCHEMA_FORMAT = 3
SCHEMA_VERSION = 1


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_tick_schema_inc: " + msg)


def c_escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def rd_u32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated u32 in schema.bin")
    (v,) = struct.unpack_from("<I", data, o)
    return v, o + 4


def rd_i32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated i32 in schema.bin")
    (v,) = struct.unpack_from("<i", data, o)
    return v, o + 4


def rd_u8(data: bytes, o: int) -> tuple[int, int]:
    if o >= len(data):
        fail("truncated u8 in schema.bin")
    return data[o], o + 1


def rd_str(data: bytes, o: int) -> tuple[str, int]:
    n, o = rd_i32(data, o)
    if n < 0 or o + n > len(data):
        fail("truncated string in schema.bin")
    return data[o : o + n].decode("utf-8"), o + n


def load_json(path: Path) -> dict:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def packed_names(packed_dir: Path) -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    for section in BIN_SECTIONS:
        path = packed_dir / (section + ".bin")
        if not path.is_file():
            fail("packed section missing " + str(path))
        data = path.read_bytes()
        mag, o = rd_u32(data, 0)
        ver, o = rd_u32(data, o)
        cnt, o = rd_i32(data, o)
        if mag != 0x31474D4C or ver != 1 or cnt < 0:
            fail("bad packed section " + section)
        names: list[str] = []
        seen: set[str] = set()
        for _ in range(cnt):
            name, o = rd_str(data, o)
            plen, o = rd_i32(data, o)
            if plen < 0 or o + plen > len(data):
                fail("bad packed payload " + section)
            o += plen
            if name in seen:
                fail("duplicate packed name %s in %s" % (name, section))
            seen.add(name)
            names.append(name)
        if o != len(data):
            fail("trailing packed bytes " + section)
        out[section] = names
    return out


def verify_schema_bin(schema_bin: Path, digest: str, json_schema: dict) -> None:
    data = schema_bin.read_bytes()
    got = hashlib.sha256(data).hexdigest()
    if got != digest:
        fail("schema.bin sha256 %s want %s" % (got, digest))
    o = 0
    magic, o = rd_u32(data, o)
    fmt, o = rd_u32(data, o)
    ver, o = rd_u32(data, o)
    field_count, o = rd_u32(data, o)
    include_count, o = rd_u32(data, o)
    skip_count, o = rd_u32(data, o)
    unknown_count, o = rd_u32(data, o)
    if magic != SCHEMA_MAGIC or fmt != SCHEMA_FORMAT or ver != SCHEMA_VERSION:
        fail("bad schema.bin header")
    if field_count != int(json_schema["field_count"]):
        fail("schema.bin field_count mismatch")
    if include_count != int(json_schema["include_count"]):
        fail("schema.bin include_count mismatch")
    if skip_count != int(json_schema["skip_count"]):
        fail("schema.bin skip_count mismatch")
    if unknown_count != int(json_schema["unknown_count"]):
        fail("schema.bin unknown_count mismatch")
    for _ in range(field_count):
        _path, o = rd_str(data, o)
        _section, o = rd_str(data, o)
        _decl, o = rd_str(data, o)
        _name, o = rd_str(data, o)
        _clr, o = rd_str(data, o)
        _kind, o = rd_u8(data, o)
        _action, o = rd_u8(data, o)
        _static, o = rd_u8(data, o)
        _reason, o = rd_str(data, o)
        _evidence, o = rd_str(data, o)
    layout_count, o = rd_u32(data, o)
    if layout_count != int(json_schema["object_layout_count"]):
        fail("schema.bin object_layout_count mismatch")
    for _ in range(layout_count):
        _wire, o = rd_str(data, o)
        _base, o = rd_str(data, o)
        nfields, o = rd_u32(data, o)
        for _f in range(nfields):
            _decl, o = rd_str(data, o)
            _name, o = rd_str(data, o)
            _kind, o = rd_u8(data, o)
            _clr, o = rd_str(data, o)
    if o != len(data):
        fail("trailing schema.bin bytes")


def validate_schema(schema: dict, digest: str) -> None:
    if int(schema.get("schema_version", -1)) != 1:
        fail("schema_version must be 1")
    if int(schema.get("format_version", -1)) != SCHEMA_FORMAT:
        fail("format_version must be 3")
    if schema.get("magic") != "LMTS":
        fail("magic must be LMTS")
    if int(schema.get("unknown_count", -1)) != 0:
        fail("unknown_count must be 0")
    fields = schema.get("fields")
    layouts = schema.get("object_layouts")
    kind_map = schema.get("kind_map")
    sections = schema.get("sections")
    tile = schema.get("tile")
    if not isinstance(fields, list) or not isinstance(layouts, list):
        fail("fields/object_layouts must be arrays")
    if not isinstance(kind_map, dict):
        fail("kind_map missing")
    if sections != list(SECTION_ORDER):
        fail("sections order mismatch")
    if not isinstance(tile, dict):
        fail("tile block missing")
    if int(tile.get("bytes", -1)) != 15 or int(tile.get("chunk_size", -1)) != 64:
        fail("tile bytes/chunk_size mismatch")
    for name, code in KIND_MAP_REQUIRED.items():
        if int(kind_map.get(name, -1)) != code:
            fail("kind_map.%s want %d" % (name, code))
    extra = set(kind_map) - set(KIND_MAP_REQUIRED)
    if extra:
        fail("unknown kind_map key " + sorted(extra)[0])
    if len(fields) != int(schema["field_count"]):
        fail("field_count does not match fields array")
    if len(layouts) != int(schema["object_layout_count"]):
        fail("object_layout_count does not match object_layouts array")
    include = 0
    skip = 0
    unknown = 0
    seen: set[str] = set()
    for i, field in enumerate(fields):
        if not isinstance(field, dict):
            fail("fields[%d] is not an object" % i)
        path = field.get("path")
        if not isinstance(path, str) or not path:
            fail("fields[%d] missing path" % i)
        if path in seen:
            fail("duplicate schema path " + path)
        seen.add(path)
        kind = int(field.get("kind", -1))
        action = field.get("action")
        reason = field.get("reason_code") or ""
        if action == "include":
            include += 1
            if reason:
                fail("include field has reason_code " + path)
            if kind == 255:
                fail("unsupported kind on included field " + path)
            if kind < 0 or kind > 30:
                fail("out-of-range kind on included field " + path)
        elif action == "skip":
            skip += 1
            if reason == "unknown_unencodable":
                unknown += 1
            if kind != 255 and (kind < 0 or kind > 30):
                fail("out-of-range kind on skipped field " + path)
        else:
            fail("fields[%d] bad action" % i)
        if field.get("section") not in SECTION_ORDER and field.get("section") != "instance":
            fail("fields[%d] bad section %s" % (i, field.get("section")))
    if include != int(schema["include_count"]) or skip != int(schema["skip_count"]):
        fail("include/skip counts do not match classified fields")
    if unknown != int(schema["unknown_count"]):
        fail("unknown_count does not match unknown_unencodable skips")
    seen_wire: set[str] = set()
    for i, layout in enumerate(layouts):
        if not isinstance(layout, dict):
            fail("object_layouts[%d] is not an object" % i)
        wire = layout.get("wire_type")
        if not isinstance(wire, str) or not wire:
            fail("object_layouts[%d] missing wire_type" % i)
        if wire in seen_wire:
            fail("duplicate object layout " + wire)
        seen_wire.add(wire)
        lfields = layout.get("fields")
        if not isinstance(lfields, list):
            fail("layout %s fields missing" % wire)
        if int(layout.get("field_count", -1)) != len(lfields):
            fail("layout %s field_count mismatch" % wire)
        names: set[str] = set()
        for f in lfields:
            name = f.get("name")
            if not isinstance(name, str) or not name:
                fail("layout %s missing field name" % wire)
            if name in names:
                fail("duplicate layout field %s.%s" % (wire, name))
            names.add(name)
            kind = int(f.get("kind", -1))
            if kind == 255:
                fail("unsupported kind on layout field %s.%s" % (wire, name))
            if kind < 0 or kind > 30:
                fail("out-of-range kind on layout field %s.%s" % (wire, name))
    if not digest:
        fail("schema digest missing")


def by_path(schema: dict) -> dict[str, dict]:
    out: dict[str, dict] = {}
    for field in schema["fields"]:
        out[field["path"]] = field
    return out


def packed_for_section(schema: dict, section: str) -> list[dict]:
    lookup = by_path(schema)
    names: set[str] = set()
    for field in schema["fields"]:
        if field.get("action") == "include" and field.get("static") and field.get("section") == section:
            names.add(field["path"])
    for extra in PACKED_EXTRAS.get(section, ()):
        if extra not in lookup:
            fail("packed extra missing from schema: " + extra)
        names.add(extra)
    ordered = sorted(names)
    rows: list[dict] = []
    for name in ordered:
        meta = lookup[name]
        rows.append(
            {
                "path": name,
                "kind": int(meta["kind"]),
                "clr": meta["clr_type"],
            }
        )
    return rows


def emit_fields(schema: dict) -> str:
    blocks: list[str] = []
    for section in BIN_SECTIONS:
        rows = packed_for_section(schema, section)
        ident = section
        names = ",\n".join('    "%s"' % c_escape(r["path"]) for r in rows)
        kinds = ",\n".join("    %d" % r["kind"] for r in rows)
        clrs = ",\n".join('    "%s"' % c_escape(r["clr"]) for r in rows)
        if not rows:
            names = "    NULL"
            kinds = "    0"
            clrs = "    NULL"
        blocks.append(
            """static const char *const k_%s_fields[] = {
%s
};
static const uint8_t k_%s_fields_kinds[] = {
%s
};
static const char *const k_%s_fields_clr[] = {
%s
};
enum { k_%s_fields_count = %d };
"""
            % (ident, names, ident, kinds, ident, clrs, ident, len(rows))
        )
    tables = "\n".join(blocks)
    return tables + """
static const char *const *const k_tick_section_fields[6] = {
    k_world_globals_fields,
    k_generation_globals_fields,
    k_structures_fields,
    k_collections_fields,
    k_work_fields,
    k_random_fields
};
static const uint8_t *const k_tick_section_kinds[6] = {
    k_world_globals_fields_kinds,
    k_generation_globals_fields_kinds,
    k_structures_fields_kinds,
    k_collections_fields_kinds,
    k_work_fields_kinds,
    k_random_fields_kinds
};
static const char *const *const k_tick_section_clr[6] = {
    k_world_globals_fields_clr,
    k_generation_globals_fields_clr,
    k_structures_fields_clr,
    k_collections_fields_clr,
    k_work_fields_clr,
    k_random_fields_clr
};
static const int32_t k_tick_section_field_counts[6] = {
    k_world_globals_fields_count,
    k_generation_globals_fields_count,
    k_structures_fields_count,
    k_collections_fields_count,
    k_work_fields_count,
    k_random_fields_count
};
"""


def emit_layouts(schema: dict) -> str:
    layouts = schema["object_layouts"]
    chunks: list[str] = []
    wire_lines: list[str] = []
    base_lines: list[str] = []
    names_lines: list[str] = []
    kinds_lines: list[str] = []
    clr_lines: list[str] = []
    n_lines: list[str] = []
    for i, layout in enumerate(layouts):
        fields = layout["fields"]
        if fields:
            names = ",\n".join('    "%s"' % c_escape(f["name"]) for f in fields)
            kinds = ",\n".join("    %d" % int(f["kind"]) for f in fields)
            clrs = ",\n".join('    "%s"' % c_escape(f["clr_type"]) for f in fields)
        else:
            names = "    NULL"
            kinds = "    0"
            clrs = "    NULL"
        chunks.append(
            """static const char k_tick_layout_wire_%d[] = "%s";
static const char k_tick_layout_base_%d[] = "%s";
static const char *const k_tick_layout_names_%d[] = {
%s
};
static const uint8_t k_tick_layout_kinds_%d[] = {
%s
};
static const char *const k_tick_layout_clr_%d[] = {
%s
};
enum { k_tick_layout_n_%d = %d };
"""
            % (
                i,
                c_escape(layout["wire_type"]),
                i,
                c_escape(layout.get("base_type") or ""),
                i,
                names,
                i,
                kinds,
                i,
                clrs,
                i,
                len(fields),
            )
        )
        wire_lines.append("    k_tick_layout_wire_%d" % i)
        base_lines.append("    k_tick_layout_base_%d" % i)
        names_lines.append("    k_tick_layout_names_%d" % i)
        kinds_lines.append("    k_tick_layout_kinds_%d" % i)
        clr_lines.append("    k_tick_layout_clr_%d" % i)
        n_lines.append("    k_tick_layout_n_%d" % i)
    body = "\n".join(chunks)
    return """%s
enum { k_tick_object_layout_count = %d };

static const char *const k_tick_layout_wire[] = {
%s
};
static const char *const k_tick_layout_base[] = {
%s
};
static const char *const *const k_tick_layout_names[] = {
%s
};
static const uint8_t *const k_tick_layout_kinds[] = {
%s
};
static const char *const *const k_tick_layout_clr[] = {
%s
};
static const int32_t k_tick_layout_n[] = {
%s
};
""" % (
        body,
        len(layouts),
        ",\n".join(wire_lines),
        ",\n".join(base_lines),
        ",\n".join(names_lines),
        ",\n".join(kinds_lines),
        ",\n".join(clr_lines),
        ",\n".join(n_lines),
    )


def emit_header(schema: dict, digest: str) -> str:
    packed_counts = [len(packed_for_section(schema, s)) for s in BIN_SECTIONS]
    return """/* Generated from luminite-tick.schema.json format 3.
 * schema_sha256 %s
 * field_count %d include_count %d skip_count %d layouts %d
 * packed %s
 * Do not hand-edit.
 */
#define TR_TICK_SCHEMA_SHA256_HEX "%s"
#define TR_TICK_SCHEMA_FORMAT 3
#define TR_TICK_SCHEMA_VERSION 1
#define TR_TICK_SCHEMA_MAGIC UINT32_C(0x53544D4C)
#define TR_TICK_FIELD_COUNT %d
#define TR_TICK_INCLUDE_COUNT %d
#define TR_TICK_SKIP_COUNT %d
#define TR_TICK_UNKNOWN_COUNT %d
#define TR_TICK_OBJECT_LAYOUT_COUNT %d
#define TR_TICK_KIND_SLOT_HANDLE 30
#define TR_TICK_KIND_UNSUPPORTED 255

enum {
    TR_TICK_KIND_NULL = 0,
    TR_TICK_KIND_BOOL = 1,
    TR_TICK_KIND_I8 = 2,
    TR_TICK_KIND_U8 = 3,
    TR_TICK_KIND_I16 = 4,
    TR_TICK_KIND_U16 = 5,
    TR_TICK_KIND_I32 = 6,
    TR_TICK_KIND_U32 = 7,
    TR_TICK_KIND_I64 = 8,
    TR_TICK_KIND_U64 = 9,
    TR_TICK_KIND_F32 = 10,
    TR_TICK_KIND_F64 = 11,
    TR_TICK_KIND_STRING = 12,
    TR_TICK_KIND_ENUM = 13,
    TR_TICK_KIND_ARRAY = 14,
    TR_TICK_KIND_LIST = 15,
    TR_TICK_KIND_QUEUE = 16,
    TR_TICK_KIND_HASHSET = 17,
    TR_TICK_KIND_DICT = 18,
    TR_TICK_KIND_OBJECT = 19,
    TR_TICK_KIND_POINT = 20,
    TR_TICK_KIND_POINT16 = 21,
    TR_TICK_KIND_RECT = 22,
    TR_TICK_KIND_VEC2 = 23,
    TR_TICK_KIND_VEC2D = 24,
    TR_TICK_KIND_COLOR = 25,
    TR_TICK_KIND_NULLABLE = 26,
    TR_TICK_KIND_TUPLE2 = 27,
    TR_TICK_KIND_GUID = 28,
    TR_TICK_KIND_DATETIME = 29
};

static const int32_t k_tick_packed_counts[6] = { %s };
""" % (
        digest,
        int(schema["field_count"]),
        int(schema["include_count"]),
        int(schema["skip_count"]),
        int(schema["object_layout_count"]),
        ",".join(str(n) for n in packed_counts),
        digest,
        int(schema["field_count"]),
        int(schema["include_count"]),
        int(schema["skip_count"]),
        int(schema["unknown_count"]),
        int(schema["object_layout_count"]),
        ", ".join(str(n) for n in packed_counts),
    )


def write_atomic(path: Path, text: str) -> None:
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


def generate(schema_json: Path, outdir: Path, packed_dir: Path | None) -> None:
    schema = load_json(schema_json)
    schema_bin = schema_json.with_name("luminite-tick.schema.bin")
    digest_file = schema_json.with_name("luminite-tick.schema.sha256")
    if not schema_bin.is_file():
        fail("schema.bin missing: " + str(schema_bin))
    digest = sha256_file(schema_bin)
    if digest_file.is_file():
        listed = digest_file.read_text(encoding="utf-8").strip()
        if listed != digest:
            fail("schema.sha256 file %s want %s" % (listed, digest))
    validate_schema(schema, digest)
    verify_schema_bin(schema_bin, digest, schema)
    if packed_dir is not None:
        packed = packed_names(packed_dir)
        for section in BIN_SECTIONS:
            want = [r["path"] for r in packed_for_section(schema, section)]
            got = packed[section]
            if want != got:
                fail(
                    "packed name mismatch in %s want %d got %d first_diff %s/%s"
                    % (
                        section,
                        len(want),
                        len(got),
                        next((a for a, b in zip(want, got) if a != b), "<len>"),
                        next((b for a, b in zip(want, got) if a != b), "<len>"),
                    )
                )
    outdir.mkdir(parents=True, exist_ok=True)
    header = emit_header(schema, digest)
    fields = (
        "/* Generated from luminite-tick.schema.json. Do not hand-edit. */\n"
        + emit_fields(schema)
    )
    layouts = (
        "/* Generated from luminite-tick.schema.json. Do not hand-edit. */\n"
        + emit_layouts(schema)
    )
    write_atomic(outdir / "tick_schema_header.inc", header)
    write_atomic(outdir / "tick_schema_fields.inc", fields)
    write_atomic(outdir / "tick_schema_layouts.inc", layouts)
    print(
        "wrote tick_schema_*.inc schema_sha256 %s fields=%d layouts=%d packed=%s"
        % (
            digest,
            int(schema["field_count"]),
            int(schema["object_layout_count"]),
            ",".join(str(len(packed_for_section(schema, s))) for s in BIN_SECTIONS),
        )
    )


def selftest(schema_json: Path, packed_dir: Path) -> None:
    schema = load_json(schema_json)
    schema_bin = schema_json.with_name("luminite-tick.schema.bin")
    digest = sha256_file(schema_bin)
    validate_schema(schema, digest)
    verify_schema_bin(schema_bin, digest, schema)
    packed = packed_names(packed_dir)
    for section in BIN_SECTIONS:
        want = [r["path"] for r in packed_for_section(schema, section)]
        if want != packed[section]:
            fail("selftest packed mismatch " + section)
    if int(schema["kind_map"]["slot_handle"]) != 30:
        fail("selftest slot_handle kind")
    if int(schema["unknown_count"]) != 0:
        fail("selftest unknown_count")
    bad = json.loads(json.dumps(schema))
    bad["kind_map"]["slot_handle"] = 31
    try:
        validate_schema(bad, digest)
        fail("bad kind_map did not fail closed")
    except SystemExit as e:
        if "kind_map.slot_handle" not in str(e):
            raise
    bad = json.loads(json.dumps(schema))
    bad["fields"] = list(bad["fields"]) + [bad["fields"][0]]
    bad["field_count"] = len(bad["fields"])
    try:
        validate_schema(bad, digest)
        fail("duplicate path did not fail closed")
    except SystemExit as e:
        if "duplicate schema path" not in str(e):
            raise
    print("PASS gen_tick_schema_inc selftest")


def main(argv: list[str]) -> None:
    if len(argv) >= 2 and argv[1] == "selftest":
        if len(argv) != 4:
            fail("usage: gen_tick_schema_inc.py selftest SCHEMA.json PACKED_DIR")
        selftest(Path(argv[2]), Path(argv[3]))
        return
    if len(argv) not in (3, 4):
        fail("usage: gen_tick_schema_inc.py SCHEMA.json OUTDIR [PACKED_DIR]")
    packed = Path(argv[3]) if len(argv) == 4 else None
    generate(Path(argv[1]), Path(argv[2]), packed)


if __name__ == "__main__":
    main(sys.argv)
