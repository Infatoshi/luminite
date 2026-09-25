#!/usr/bin/env python3
"""Generate compact C tables from an oracle JSONL dump.

No dump value is typed by hand. Column-major static arrays, interned
string table, interned list pools, bit-packed bool columns, float bits
as uint32_t/uint64_t. Unknown field kinds must be listed in SKIPPED.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path
from typing import Any

Kind = str

BOOL = "bool"
NBOOL = "nbool"
I16 = "i16"
I32 = "i32"
NI32 = "ni32"
U32 = "u32"
STR = "str"
NSTR = "nstr"
F32 = "f32"
F64 = "f64"
NF32 = "nf32"
NF64 = "nf64"
LIST_BOOL = "list_bool"
LIST_I32 = "list_i32"
LIST_STR = "list_str"
LIST_NBOOL = "list_nbool"
OBJ = "obj"
NOBJ = "nobj"
NULL = "null"

LEAF_KINDS = {
    BOOL, NBOOL, I16, I32, NI32, U32, STR, NSTR, F32, F64, NF32, NF64, NULL
}
LIST_KINDS = {LIST_BOOL, LIST_I32, LIST_STR, LIST_NBOOL}


def write_if_changed(path: Path, text: str) -> bool:
    """Write text only when it differs, so make sees an unchanged mtime.

    Generated tables are prerequisites of every tick test binary; rewriting
    identical bytes on each make forced a relink of all of them.
    """
    if path.is_file() and path.read_text(encoding="utf-8") == text:
        return False
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)
    return True


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_table: " + msg)


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as fh:
        for lineno, line in enumerate(fh, 1):
            if line.strip() == "":
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError as exc:
                fail(f"{path}:{lineno}: {exc}")
            if not isinstance(row, dict):
                fail(f"{path}:{lineno}: row is not an object")
            rows.append(row)
    if not rows:
        fail(f"{path}: no rows")
    return rows


def file_sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def c_ident(key: str) -> str:
    out: list[str] = []
    prev_alnum_lower = False
    for ch in key:
        if ch == ".":
            out.append("_")
            prev_alnum_lower = False
            continue
        if not (ch.isalnum() or ch == "_"):
            out.append("_")
            prev_alnum_lower = False
            continue
        if ch.isupper() and prev_alnum_lower:
            out.append("_")
        out.append(ch.lower())
        prev_alnum_lower = ch.islower() or ch.isdigit()
    ident = re.sub(r"_+", "_", "".join(out)).strip("_")
    if not ident:
        fail(f"empty identifier for key {key!r}")
    if ident[0].isdigit():
        ident = "f_" + ident
    return ident


def is_float_token(v: Any) -> bool:
    if not isinstance(v, dict):
        return False
    if set(v.keys()) != {"bits", "value"}:
        return False
    bits = v.get("bits")
    return isinstance(bits, str) and len(bits) in (8, 16)


def float_width(v: dict[str, Any]) -> int:
    n = len(v["bits"])
    if n == 8:
        return 32
    if n == 16:
        return 64
    fail("float bits length is not 8 or 16")
    return 0


def parse_bits(hex_str: str) -> int:
    try:
        return int(hex_str, 16)
    except ValueError:
        fail(f"invalid float bits {hex_str!r}")
        return 0


def infer_from_values(values: list[Any], path: str, allow_i16: bool) -> dict[str, Any]:
    has_null = False
    has_bool = False
    has_int = False
    has_str = False
    has_list = False
    has_obj = False
    has_f32 = False
    has_f64 = False
    ints: list[int] = []
    list_elem: set[str] = set()
    list_lens: set[int] = set()
    obj_keys: set[tuple[str, ...]] = set()
    obj_field_vals: dict[str, list[Any]] = {}

    for v in values:
        if v is None:
            has_null = True
            continue
        if isinstance(v, bool):
            has_bool = True
            continue
        if isinstance(v, int):
            has_int = True
            ints.append(v)
            continue
        if isinstance(v, str):
            has_str = True
            continue
        if isinstance(v, list):
            has_list = True
            list_lens.add(len(v))
            for item in v:
                if isinstance(item, bool):
                    list_elem.add("bool")
                elif isinstance(item, int):
                    list_elem.add("int")
                elif isinstance(item, str):
                    list_elem.add("str")
                elif item is None:
                    list_elem.add("null")
                elif is_float_token(item):
                    list_elem.add("float")
                else:
                    list_elem.add(type(item).__name__)
            continue
        if is_float_token(v):
            if float_width(v) == 32:
                has_f32 = True
            else:
                has_f64 = True
            continue
        if isinstance(v, dict):
            has_obj = True
            keys = tuple(sorted(v.keys()))
            obj_keys.add(keys)
            for fk, fv in v.items():
                obj_field_vals.setdefault(fk, []).append(fv)
            continue
        fail(f"{path}: unsupported python type {type(v).__name__}")

    flags = (has_bool, has_int, has_str, has_list, has_obj, has_f32, has_f64)
    ntrue = sum(1 for x in flags if x)
    spec: dict[str, Any] = {"path": path, "nullable": has_null}

    if ntrue == 0:
        spec["kind"] = NULL
        return spec
    if has_bool and ntrue == 1:
        spec["kind"] = NBOOL if has_null else BOOL
        return spec
    if has_int and ntrue == 1:
        lo = min(ints) if ints else 0
        hi = max(ints) if ints else 0
        spec["lo"] = lo
        spec["hi"] = hi
        if has_null:
            if lo < -2147483648 or hi > 2147483647:
                fail(f"{path}: nullable integer {lo}..{hi} does not fit int32_t")
            spec["kind"] = NI32
        elif ints and lo >= 0 and hi > 2147483647:
            if hi > 4294967295:
                fail(f"{path}: integer {lo}..{hi} does not fit uint32_t")
            spec["kind"] = U32
        elif allow_i16 and -32768 <= lo and hi <= 32767:
            spec["kind"] = I16
        elif -2147483648 <= lo and hi <= 2147483647:
            spec["kind"] = I32
        elif lo >= 0 and hi <= 4294967295:
            spec["kind"] = U32
        else:
            fail(f"{path}: integer {lo}..{hi} does not fit int32_t or uint32_t")
        return spec
    if has_str and ntrue == 1:
        spec["kind"] = NSTR if has_null else STR
        return spec
    if has_f32 and ntrue == 1 and not has_f64:
        spec["kind"] = NF32 if has_null else F32
        return spec
    if has_f64 and ntrue == 1 and not has_f32:
        spec["kind"] = NF64 if has_null else F64
        return spec
    if has_list and ntrue == 1:
        if has_null:
            fail(f"{path}: nullable lists are not represented")
        spec["list_lens"] = sorted(list_lens)
        if list_elem == {"bool"}:
            spec["kind"] = LIST_BOOL
            return spec
        if list_elem == {"int"}:
            spec["kind"] = LIST_I32
            return spec
        if list_elem == {"str"}:
            spec["kind"] = LIST_STR
            return spec
        if list_elem and list_elem <= {"bool", "null"}:
            spec["kind"] = LIST_NBOOL
            return spec
        fail(f"{path}: list element kinds {sorted(list_elem)} are not represented")
    if has_obj and ntrue == 1:
        if len(obj_keys) != 1:
            fail(f"{path}: object key sets differ: {sorted(obj_keys)}")
        keys = next(iter(obj_keys))
        fields = []
        for fk in keys:
            fspec = infer_from_values(obj_field_vals[fk], path + "." + fk, allow_i16=False)
            fspec["key"] = fk
            fspec["ident"] = c_ident(fk)
            if fspec["kind"] in LIST_KINDS:
                fail(f"{path}.{fk}: lists inside objects are not represented")
            fields.append(fspec)
        spec["kind"] = NOBJ if has_null else OBJ
        spec["obj_fields"] = fields
        return spec

    fail(f"{path}: mixed kinds are not represented")
    return spec


def infer_kind(key: str, rows: list[dict[str, Any]], skipped: dict[str, str]) -> dict[str, Any]:
    if key in skipped:
        return {"kind": "skipped", "reason": skipped[key], "key": key, "ident": c_ident(key)}
    for row in rows:
        if key not in row:
            fail(f"row id={row.get('id')!r} missing key {key!r}")
    spec = infer_from_values([row[key] for row in rows], key, allow_i16=True)
    spec["key"] = key
    spec["ident"] = c_ident(key)
    return spec


def pack_bits(flags: list[int]) -> list[int]:
    n = (len(flags) + 7) // 8
    out = [0] * n
    for i, bit in enumerate(flags):
        if bit:
            out[i >> 3] |= 1 << (i & 7)
    return out


def c_escape_string(s: str) -> str:
    parts = ['"']
    for ch in s:
        o = ord(ch)
        if ch == "\\":
            parts.append("\\\\")
        elif ch == '"':
            parts.append('\\"')
        elif ch == "\n":
            parts.append("\\n")
        elif ch == "\r":
            parts.append("\\r")
        elif ch == "\t":
            parts.append("\\t")
        elif o < 32 or o > 126:
            parts.append("\\x%02x" % o)
        else:
            parts.append(ch)
    parts.append('"')
    return "".join(parts)


def emit_int_array(
    typ: str,
    name: str,
    values: list[int],
    hex_bytes: bool = False,
    suffix: str = "",
) -> str:
    n = len(values)
    if n == 0:
        return f"static const {typ} {name}[1] = {{ 0 }};"
    lines = [f"static const {typ} {name}[{n}] = {{"]
    chunk: list[str] = []
    width = 16 if hex_bytes else 20

    def flush() -> None:
        if chunk:
            lines.append("    " + ", ".join(chunk) + ",")
            chunk.clear()

    for v in values:
        if hex_bytes:
            token = "0x%02x" % v
        else:
            token = str(int(v)) + suffix
        chunk.append(token)
        if len(chunk) >= width:
            flush()
    flush()
    lines.append("};")
    return "\n".join(lines)


def emit_strtab_literal(buf: bytes) -> str:
    # Emit as a C string with explicit NULs so offsets stay stable.
    parts: list[str] = []
    i = 0
    n = len(buf)
    while i < n:
        j = i
        while j < n and buf[j] != 0:
            j += 1
        piece = buf[i:j].decode("utf-8")
        parts.append(c_escape_string(piece)[:-1] + '\\0"')
        i = j + 1
    if not parts:
        parts.append('"\\0"')
    joined = "\n    ".join(parts)
    return f"static const char strtab[] =\n    {joined};"


class StrTab:
    def __init__(self) -> None:
        self.buf = bytearray([0])
        self.map: dict[str, int] = {"": 0}

    def add(self, s: str) -> int:
        if s in self.map:
            return self.map[s]
        off = len(self.buf)
        encoded = s.encode("utf-8")
        if b"\x00" in encoded:
            fail("string contains NUL")
        self.buf.extend(encoded)
        self.buf.append(0)
        self.map[s] = off
        return off


class TableGen:
    def __init__(
        self,
        table: str,
        dump: Path,
        skipped: dict[str, str],
        out_c: Path,
        out_h: Path,
        out_dump: Path,
        prefix: str | None = None,
    ) -> None:
        self.table = table
        self.dump = dump
        self.skipped = dict(skipped)
        self.out_c = out_c
        self.out_h = out_h
        self.out_dump = out_dump
        self.prefix = prefix or ("tr_" + table)
        self.macro = table.upper()
        self.rows = load_jsonl(dump)
        self.sha = file_sha256(dump)
        self.n = len(self.rows)
        self.keys = list(self.rows[0].keys())
        self._validate()
        self.specs = [
            infer_kind(k, self.rows, self.skipped) for k in self.keys if k not in self.skipped
        ]
        self.strtab = StrTab()
        self.columns: dict[str, dict[str, Any]] = {}
        self._build_columns()
        self._self_check()
        self.uses_strtab = self._uses_strtab()
        self.dump_needs = self._dump_needs()

    def fn(self, ident: str, suffix: str = "") -> str:
        name = self.prefix + "_" + ident
        if suffix:
            name += "_" + suffix
        return name

    def _validate(self) -> None:
        for i, row in enumerate(self.rows):
            if list(row.keys()) != self.keys:
                fail(f"row {i}: key set or order differs from row 0")
            if self.keys != sorted(self.keys):
                fail("dump keys are not sorted")
            rid = row.get("id")
            if rid != i:
                fail(f"row {i}: id is {rid!r}, want {i}")
        man_path = self.dump.parent / "manifest.json"
        if not man_path.is_file():
            fail(f"missing manifest {man_path}")
        man = json.loads(man_path.read_text(encoding="utf-8"))
        tables = man.get("tables")
        if not isinstance(tables, dict) or self.table not in tables:
            fail(f"manifest has no tables.{self.table}")
        info = tables[self.table]
        if int(info["rows"]) != self.n:
            fail(f"manifest rows {info['rows']} != dump rows {self.n}")
        if str(info["sha256"]) != self.sha:
            fail(f"manifest sha256 {info['sha256']} != file sha256 {self.sha}")
        unknown_skip = [k for k in self.skipped if k not in self.keys]
        if unknown_skip:
            fail("SKIPPED names not in dump: " + ", ".join(unknown_skip))

    def _build_columns(self) -> None:
        for spec in self.specs:
            key = spec["key"]
            vals = [row[key] for row in self.rows]
            self.columns[key] = self._store_spec(spec, vals, intern_objects=True)

    def _store_spec(self, spec: dict[str, Any], vals: list[Any], intern_objects: bool) -> dict[str, Any]:
        kind = spec["kind"]
        col: dict[str, Any] = {"spec": spec}
        if kind == BOOL:
            bits = [0 if v is None else (1 if v else 0) for v in vals]
            col["plain"] = bits
            if intern_objects:
                col["bits"] = pack_bits(bits)
            else:
                col["u8"] = bits
        elif kind == NBOOL:
            packed = []
            for v in vals:
                if v is None:
                    packed.append(-1)
                elif v:
                    packed.append(1)
                else:
                    packed.append(0)
            col["i8"] = packed
        elif kind in (I16, I32, U32):
            col["ints"] = [0 if v is None else int(v) for v in vals]
        elif kind == NI32:
            present = []
            ints = []
            for v in vals:
                if v is None:
                    present.append(0)
                    ints.append(0)
                else:
                    present.append(1)
                    ints.append(int(v))
            col["present"] = present
            col["ints"] = ints
        elif kind in (STR, NSTR):
            offs = []
            present = []
            for v in vals:
                if v is None:
                    offs.append(0)
                    present.append(0)
                else:
                    offs.append(self.strtab.add(v))
                    present.append(1)
            col["off"] = offs
            col["present"] = present
        elif kind in (F32, F64, NF32, NF64):
            width = 32 if kind in (F32, NF32) else 64
            bits = []
            present = []
            for v in vals:
                if v is None:
                    bits.append(0)
                    present.append(0)
                else:
                    if float_width(v) != width:
                        fail(f"{spec.get('path', spec.get('key'))}: mixed float widths")
                    bits.append(parse_bits(v["bits"]))
                    present.append(1)
            col["bits"] = bits
            col["present"] = present
            col["width"] = width
        elif kind in (LIST_BOOL, LIST_I32, LIST_STR, LIST_NBOOL):
            pool: list[Any] = []
            offs: list[int] = []
            counts: list[int] = []
            intern: dict[tuple[Any, ...], int] = {}
            for v in vals:
                if kind == LIST_BOOL:
                    t = tuple(1 if x else 0 for x in v)
                elif kind == LIST_I32:
                    t = tuple(int(x) for x in v)
                elif kind == LIST_STR:
                    t = tuple(self.strtab.add(x) for x in v)
                else:
                    t = tuple(-1 if x is None else (1 if x else 0) for x in v)
                if t not in intern:
                    intern[t] = len(pool)
                    pool.extend(t)
                offs.append(intern[t])
                counts.append(len(t))
            col["pool"] = pool
            col["off"] = offs
            col["count"] = counts
        elif kind in (OBJ, NOBJ):
            if intern_objects:
                uniq: list[dict[str, Any]] = []
                intern_map: dict[str, int] = {}
                idx: list[int] = []
                for v in vals:
                    if v is None:
                        idx.append(-1)
                        continue
                    sig = json.dumps(v, sort_keys=True, separators=(",", ":"))
                    if sig not in intern_map:
                        intern_map[sig] = len(uniq)
                        uniq.append(v)
                    idx.append(intern_map[sig])
                col["idx"] = idx
                col["uniq"] = uniq
                aligned = uniq
            else:
                col["present"] = [0 if v is None else 1 for v in vals]
                aligned = vals
            col["fields"] = {}
            for field in spec["obj_fields"]:
                fk = field["key"]
                child_vals = [None if obj is None else obj[fk] for obj in aligned]
                col["fields"][fk] = self._store_spec(field, child_vals, intern_objects=False)
        elif kind == NULL:
            pass
        else:
            fail(f"unhandled kind {kind} for {spec.get('path', spec.get('key'))}")
        return col

    def _self_check(self) -> None:
        for i, row in enumerate(self.rows):
            got = self._reconstruct_row(i)
            for key in self.keys:
                if key in self.skipped:
                    continue
                if not values_equal(row[key], got[key]):
                    fail(
                        f"generator reconstruct mismatch row={i} key={key} "
                        f"expected={row[key]!r} actual={got[key]!r}"
                    )

    def _reconstruct_row(self, i: int) -> dict[str, Any]:
        out: dict[str, Any] = {}
        for spec in self.specs:
            key = spec["key"]
            orig = self.rows[i][key]
            out[key] = self._reconstruct_value(spec, self.columns[key], i, orig, row_indexed=True)
        return out

    def _reconstruct_value(
        self,
        spec: dict[str, Any],
        col: dict[str, Any],
        i: int,
        orig: Any,
        row_indexed: bool,
    ) -> Any:
        kind = spec["kind"]
        if kind == NULL:
            return None
        if kind == BOOL:
            return bool(col["plain"][i])
        if kind == NBOOL:
            v = col["i8"][i]
            return None if v < 0 else bool(v)
        if kind in (I16, I32, U32):
            return col["ints"][i]
        if kind == NI32:
            return col["ints"][i] if col["present"][i] else None
        if kind in (STR, NSTR):
            if not col["present"][i]:
                return None
            return self._str_at(col["off"][i])
        if kind in (F32, F64, NF32, NF64):
            if kind in (NF32, NF64) and not col["present"][i]:
                return None
            bits = col["bits"][i]
            if orig is None:
                return None
            if parse_bits(orig["bits"]) != bits:
                fail(f"{spec.get('path', spec.get('key'))} bits reconstruct mismatch")
            return {"bits": orig["bits"], "value": orig["value"]}
        if kind == LIST_BOOL:
            off = col["off"][i]
            n = col["count"][i]
            return [bool(x) for x in col["pool"][off : off + n]]
        if kind == LIST_I32:
            off = col["off"][i]
            n = col["count"][i]
            return list(col["pool"][off : off + n])
        if kind == LIST_STR:
            off = col["off"][i]
            n = col["count"][i]
            return [self._str_at(x) for x in col["pool"][off : off + n]]
        if kind == LIST_NBOOL:
            off = col["off"][i]
            n = col["count"][i]
            out_list = []
            for x in col["pool"][off : off + n]:
                if x < 0:
                    out_list.append(None)
                else:
                    out_list.append(bool(x))
            return out_list
        if kind in (OBJ, NOBJ):
            if row_indexed:
                ix = col["idx"][i]
                if ix < 0:
                    return None
                if orig is None:
                    fail(f"{spec.get('path')}: idx present but orig is null")
                obj = {}
                for field in spec["obj_fields"]:
                    fk = field["key"]
                    obj[fk] = self._reconstruct_value(
                        field, col["fields"][fk], ix, orig[fk], row_indexed=False
                    )
                return obj
            if spec["kind"] == NOBJ and not col.get("present", [1] * (i + 1))[i]:
                return None
            if orig is None:
                return None
            obj = {}
            for field in spec["obj_fields"]:
                fk = field["key"]
                obj[fk] = self._reconstruct_value(
                    field, col["fields"][fk], i, orig[fk], row_indexed=False
                )
            return obj
        fail(f"reconstruct: unhandled {kind}")
        return None

    def _uses_strtab(self) -> bool:
        return any(self._spec_uses_strtab(spec) for spec in self.specs)

    def _spec_uses_strtab(self, spec: dict[str, Any]) -> bool:
        kind = spec["kind"]
        if kind in (STR, NSTR, LIST_STR):
            return True
        if kind in (OBJ, NOBJ):
            return any(self._spec_uses_strtab(f) for f in spec["obj_fields"])
        return False

    def _dump_needs(self) -> set[str]:
        needs: set[str] = set()
        for spec in self.specs:
            self._dump_needs_spec(spec, needs)
        return needs

    def _dump_needs_spec(self, spec: dict[str, Any], needs: set[str]) -> None:
        kind = spec["kind"]
        if kind in (BOOL, NBOOL, LIST_BOOL, LIST_NBOOL):
            needs.add("bool")
        if kind in (I16, I32, NI32, LIST_I32):
            needs.add("i32")
        if kind == U32:
            needs.add("u32")
        if kind in (STR, NSTR, LIST_STR):
            needs.add("string")
        if kind in (F32, NF32):
            needs.add("f32")
        if kind in (F64, NF64):
            needs.add("f64")
        if kind in LIST_KINDS:
            needs.add("list")
        if kind in (OBJ, NOBJ):
            for field in spec["obj_fields"]:
                self._dump_needs_spec(field, needs)

    def _str_at(self, off: int) -> str:
        if off < 0 or off >= len(self.strtab.buf):
            fail(f"string offset {off} out of range")
        end = self.strtab.buf.find(0, off)
        if end < 0:
            fail("unterminated string table")
        return self.strtab.buf[off:end].decode("utf-8")

    def write(self) -> None:
        self.out_h.parent.mkdir(parents=True, exist_ok=True)
        self.out_c.parent.mkdir(parents=True, exist_ok=True)
        self.out_dump.parent.mkdir(parents=True, exist_ok=True)
        write_if_changed(self.out_h, self._header_text())
        write_if_changed(self.out_c, self._c_text())
        write_if_changed(self.out_dump, self._dump_c_text_final())

    def _header_text(self) -> str:
        guard = f"TERRARIA_TABLES_{self.macro}_H"
        p = self.prefix
        lines = [
            f"/* Generated by tools/tables/gen_{self.table}.py. Do not edit. */",
            f"#ifndef {guard}",
            f"#define {guard}",
            "",
            "#include <stdint.h>",
            "",
            f"enum {{ TR_{self.macro}_COUNT = {self.n} }};",
            f"#define TR_{self.macro}_DUMP_SHA256 \"{self.sha}\"",
            "",
            f"int32_t {p}_count(void);",
            f"const char *{p}_dump_sha256(void);",
            "",
            "/* Out-of-range ids fail closed: 0, NULL, or is_null = 1. */",
            "",
        ]
        for spec in self.specs:
            self._header_spec(lines, spec["ident"], spec)
            lines.append("")
        lines.append(f"#endif /* {guard} */")
        lines.append("")
        return "\n".join(lines)

    def _header_spec(self, lines: list[str], ident: str, spec: dict[str, Any]) -> None:
        kind = spec["kind"]
        fn = self.fn(ident)
        if kind == BOOL:
            lines.append(f"int {fn}(int32_t id);")
        elif kind == NBOOL:
            lines.append(f"int {fn}_is_null(int32_t id);")
            lines.append(f"int {fn}(int32_t id);")
        elif kind in (I16, I32):
            lines.append(f"int32_t {fn}(int32_t id);")
        elif kind == U32:
            lines.append(f"uint32_t {fn}(int32_t id);")
        elif kind == NI32:
            lines.append(f"int {fn}_is_null(int32_t id);")
            lines.append(f"int32_t {fn}(int32_t id);")
        elif kind in (STR, NSTR):
            if kind == NSTR:
                lines.append(f"int {fn}_is_null(int32_t id);")
            lines.append(f"const char *{fn}(int32_t id);")
        elif kind in (F32, NF32):
            if kind == NF32:
                lines.append(f"int {fn}_is_null(int32_t id);")
            lines.append(f"uint32_t {fn}_bits(int32_t id);")
        elif kind in (F64, NF64):
            if kind == NF64:
                lines.append(f"int {fn}_is_null(int32_t id);")
            lines.append(f"uint64_t {fn}_bits(int32_t id);")
        elif kind in (LIST_BOOL, LIST_I32, LIST_STR, LIST_NBOOL):
            lines.append(f"int32_t {fn}_count(int32_t id);")
            if kind == LIST_NBOOL:
                lines.append(f"int {fn}_is_null_at(int32_t id, int32_t index);")
            if kind in (LIST_BOOL, LIST_NBOOL):
                lines.append(f"int {fn}_at(int32_t id, int32_t index);")
            elif kind == LIST_I32:
                lines.append(f"int32_t {fn}_at(int32_t id, int32_t index);")
            else:
                lines.append(f"const char *{fn}_at(int32_t id, int32_t index);")
        elif kind in (OBJ, NOBJ):
            lines.append(f"int {fn}_is_null(int32_t id);")
            for field in spec["obj_fields"]:
                self._header_spec(lines, ident + "_" + field["ident"], field)
        elif kind == NULL:
            lines.append(f"int {fn}_is_null(int32_t id);")

    def _c_text(self) -> str:
        p = self.prefix
        count_macro = f"TR_{self.macro}_COUNT"
        uses_bits = any(spec["kind"] == BOOL for spec in self.specs)
        lines = [
            f"/* Generated by tools/tables/gen_{self.table}.py. Do not edit. */",
            f'#include "terraria/tables/{self.table}.h"',
            "",
            "#include <stddef.h>",
            "#include <stdint.h>",
            "",
        ]
        if self.uses_strtab:
            lines += [emit_strtab_literal(bytes(self.strtab.buf)), ""]
        lines += [
            "static int in_range(int32_t id)",
            "{",
            f"    return id >= 0 && id < {count_macro};",
            "}",
            "",
        ]
        if uses_bits:
            lines += [
                "static int bit_at(const uint8_t *bits, int32_t id)",
                "{",
                "    uint32_t u;",
                "    if (!in_range(id))",
                "        return 0;",
                "    u = (uint32_t)id;",
                "    return (int)(((unsigned)bits[u >> 3] >> (u & 7u)) & 1u);",
                "}",
                "",
            ]

        for spec in self.specs:
            ident = spec["ident"]
            col = self.columns[spec["key"]]
            self._emit_arrays(lines, f"col_{ident}", spec, col, interned=True)

        lines += [
            f"int32_t {p}_count(void)",
            "{",
            f"    return {count_macro};",
            "}",
            "",
            f"const char *{p}_dump_sha256(void)",
            "{",
            f"    return TR_{self.macro}_DUMP_SHA256;",
            "}",
            "",
        ]

        for spec in self.specs:
            ident = spec["ident"]
            self._emit_accessors(
                lines,
                ident,
                spec,
                f"col_{ident}",
                idx_base=None,
            )

        return "\n".join(lines)

    def _emit_arrays(
        self,
        lines: list[str],
        base: str,
        spec: dict[str, Any],
        col: dict[str, Any],
        interned: bool,
    ) -> None:
        kind = spec["kind"]
        blank = interned
        if kind == BOOL:
            if interned:
                lines.append(emit_int_array("uint8_t", base + "_bits", col["bits"], hex_bytes=True))
            else:
                lines.append(emit_int_array("uint8_t", base, col["u8"]))
        elif kind == NBOOL:
            lines.append(emit_int_array("int8_t", base, col["i8"]))
        elif kind == I16:
            lines.append(emit_int_array("int16_t", base, col["ints"]))
        elif kind == U32:
            lines.append(emit_int_array("uint32_t", base, col["ints"], suffix="u"))
        elif kind in (I32, NI32):
            if kind == NI32:
                lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
            lines.append(emit_int_array("int32_t", base, col["ints"]))
        elif kind in (STR, NSTR):
            if kind == NSTR:
                lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
            off_name = base if not interned and kind == STR else base + "_off"
            lines.append(emit_int_array("uint32_t", off_name, col["off"]))
        elif kind in (F32, NF32):
            if kind == NF32:
                lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
            lines.append(emit_int_array("uint32_t", base + "_bits", col["bits"]))
        elif kind in (F64, NF64):
            if kind == NF64:
                lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
            lines.append(emit_int_array("uint64_t", base + "_bits", col["bits"]))
        elif kind == LIST_BOOL:
            lines.append(emit_int_array("uint8_t", base + "_pool", col["pool"]))
            lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
            lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
        elif kind == LIST_NBOOL:
            lines.append(emit_int_array("int8_t", base + "_pool", col["pool"]))
            lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
            lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
        elif kind == LIST_I32:
            lines.append(emit_int_array("int32_t", base + "_pool", col["pool"]))
            lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
            lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
        elif kind == LIST_STR:
            lines.append(emit_int_array("uint32_t", base + "_pool", col["pool"]))
            lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
            lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
        elif kind in (OBJ, NOBJ):
            if interned:
                lines.append(emit_int_array("int16_t", base + "_idx", col["idx"]))
            elif kind == NOBJ:
                lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
            for field in spec["obj_fields"]:
                self._emit_arrays(
                    lines,
                    base + "_" + field["ident"],
                    field,
                    col["fields"][field["key"]],
                    interned=False,
                )
            blank = interned
        elif kind == NULL:
            blank = False
        else:
            fail(f"emit arrays: unhandled {kind}")
        if blank:
            lines.append("")

    def _emit_accessors(
        self,
        lines: list[str],
        ident: str,
        spec: dict[str, Any],
        base: str,
        idx_base: str | None,
    ) -> None:
        kind = spec["kind"]
        fn = self.fn(ident)
        indexed = idx_base is not None
        ix_name = "ix" if indexed else "id"

        def start_fn(ret: str, zero: str, name_suffix: str = "") -> list[str]:
            body = [f"{ret} {fn}{name_suffix}(int32_t id)", "{"]
            if indexed:
                body.append("    int16_t ix;")
            body += [
                "    if (!in_range(id))",
                f"        return {zero};",
            ]
            if indexed:
                body += [
                    f"    ix = {idx_base}_idx[id];",
                    "    if (ix < 0)",
                    f"        return {zero};",
                ]
            return body

        if kind == BOOL:
            if indexed:
                lines += start_fn("int", "0")
                lines += [
                    f"    return {base}[ix] ? 1 : 0;",
                    "}",
                    "",
                ]
            else:
                lines += [
                    f"int {fn}(int32_t id)",
                    "{",
                    f"    return bit_at({base}_bits, id);",
                    "}",
                    "",
                ]
            return
        if kind == NBOOL:
            slot = f"{base}[{ix_name}]"
            lines += start_fn("int", "1", "_is_null")
            lines += [
                f"    return {slot} < 0;",
                "}",
                "",
            ]
            lines += start_fn("int", "0")
            lines += [
                f"    if ({slot} < 0)",
                "        return 0;",
                f"    return {slot} ? 1 : 0;",
                "}",
                "",
            ]
            return
        if kind in (I16, I32, U32):
            ret = "uint32_t" if kind == U32 else "int32_t"
            zero = f"({ret})0" if kind == U32 else "0"
            cast = "(int32_t)" if kind == I16 else ""
            lines += start_fn(ret, zero)
            lines += [
                f"    return {cast}{base}[{ix_name}];",
                "}",
                "",
            ]
            return
        if kind == NI32:
            lines += start_fn("int", "1", "_is_null")
            lines += [
                f"    return {base}_present[{ix_name}] ? 0 : 1;",
                "}",
                "",
            ]
            lines += start_fn("int32_t", "0")
            lines += [
                f"    if (!{base}_present[{ix_name}])",
                "        return 0;",
                f"    return {base}[{ix_name}];",
                "}",
                "",
            ]
            return
        if kind in (STR, NSTR):
            off_name = base if indexed and kind == STR else base + "_off"
            if kind == NSTR:
                lines += start_fn("int", "1", "_is_null")
                lines += [
                    f"    return {base}_present[{ix_name}] ? 0 : 1;",
                    "}",
                    "",
                ]
            lines += start_fn("const char *", "NULL")
            if kind == NSTR:
                lines += [
                    f"    if (!{base}_present[{ix_name}])",
                    "        return NULL;",
                ]
            lines += [
                f"    return strtab + {off_name}[{ix_name}];",
                "}",
                "",
            ]
            return
        if kind in (F32, NF32, F64, NF64):
            bits_t = "uint32_t" if kind in (F32, NF32) else "uint64_t"
            nullable = kind in (NF32, NF64)
            if nullable:
                lines += start_fn("int", "1", "_is_null")
                lines += [
                    f"    return {base}_present[{ix_name}] ? 0 : 1;",
                    "}",
                    "",
                ]
            lines += start_fn(bits_t, f"({bits_t})0", "_bits")
            if nullable:
                lines += [
                    f"    if (!{base}_present[{ix_name}])",
                    f"        return ({bits_t})0;",
                ]
            lines += [
                f"    return {base}_bits[{ix_name}];",
                "}",
                "",
            ]
            return
        if kind in (LIST_BOOL, LIST_I32, LIST_STR, LIST_NBOOL):
            if indexed:
                fail("lists inside objects are not represented")
            ret_at = "int" if kind in (LIST_BOOL, LIST_NBOOL) else (
                "int32_t" if kind == LIST_I32 else "const char *"
            )
            zero_at = "0" if kind != LIST_STR else "NULL"
            lines += [
                f"int32_t {fn}_count(int32_t id)",
                "{",
                "    if (!in_range(id))",
                "        return 0;",
                f"    return (int32_t){base}_count[id];",
                "}",
                "",
            ]
            if kind == LIST_NBOOL:
                lines += [
                    f"int {fn}_is_null_at(int32_t id, int32_t index)",
                    "{",
                    "    uint32_t n;",
                    "    uint32_t u;",
                    "    if (!in_range(id) || index < 0)",
                    "        return 1;",
                    f"    n = {base}_count[id];",
                    "    u = (uint32_t)index;",
                    "    if (u >= n)",
                    "        return 1;",
                    f"    return {base}_pool[{base}_off[id] + u] < 0;",
                    "}",
                    "",
                ]
            lines += [
                f"{ret_at} {fn}_at(int32_t id, int32_t index)",
                "{",
                "    uint32_t n;",
                "    uint32_t u;",
                "    if (!in_range(id) || index < 0)",
                f"        return {zero_at};",
                f"    n = {base}_count[id];",
                "    u = (uint32_t)index;",
                "    if (u >= n)",
                f"        return {zero_at};",
            ]
            if kind == LIST_BOOL:
                lines += [
                    f"    return {base}_pool[{base}_off[id] + u] ? 1 : 0;",
                ]
            elif kind == LIST_NBOOL:
                lines += [
                    f"    if ({base}_pool[{base}_off[id] + u] < 0)",
                    "        return 0;",
                    f"    return {base}_pool[{base}_off[id] + u] ? 1 : 0;",
                ]
            elif kind == LIST_I32:
                lines += [
                    f"    return {base}_pool[{base}_off[id] + u];",
                ]
            else:
                lines += [
                    f"    return strtab + {base}_pool[{base}_off[id] + u];",
                ]
            lines += [
                "}",
                "",
            ]
            return
        if kind in (OBJ, NOBJ):
            if indexed:
                lines += start_fn("int", "1", "_is_null")
                if kind == NOBJ:
                    lines += [
                        f"    return {base}_present[ix] ? 0 : 1;",
                    ]
                else:
                    lines += [
                        "    return 0;",
                    ]
                lines += [
                    "}",
                    "",
                ]
            else:
                lines += [
                    f"int {fn}_is_null(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 1;",
                    f"    return {base}_idx[id] < 0;",
                    "}",
                    "",
                ]
            child_idx = idx_base if indexed else base
            for field in spec["obj_fields"]:
                self._emit_accessors(
                    lines,
                    ident + "_" + field["ident"],
                    field,
                    base + "_" + field["ident"],
                    idx_base=child_idx,
                )
            return
        if kind == NULL:
            lines += [
                f"int {fn}_is_null(int32_t id)",
                "{",
                "    (void)id;",
                "    return 1;",
                "}",
                "",
            ]
            return
        fail(f"emit accessors: unhandled {kind}")

    def _dump_c_text_final(self) -> str:
        p = self.prefix
        needs = self.dump_needs
        lines = [
            f"/* Generated by tools/tables/gen_{self.table}.py. Do not edit. */",
            f'#include "terraria/tables/{self.table}.h"',
            "",
            "#include <stdint.h>",
            "#include <stdio.h>",
            "",
        ]
        if "bool" in needs:
            lines += [
                "static void print_bool(FILE *fp, int v)",
                "{",
                '    fputs(v ? "true" : "false", fp);',
                "}",
                "",
            ]
        if "i32" in needs:
            lines += [
                "static void print_i32(FILE *fp, int32_t v)",
                "{",
                '    fprintf(fp, "%d", (int)v);',
                "}",
                "",
            ]
        if "u32" in needs:
            lines += [
                "static void print_u32(FILE *fp, uint32_t v)",
                "{",
                '    fprintf(fp, "%u", v);',
                "}",
                "",
            ]
        if "f32" in needs or "f64" in needs:
            if "f32" in needs:
                lines += [
                    "static void print_u32_hex(FILE *fp, uint32_t v)",
                    "{",
                    '    fprintf(fp, "%08x", v);',
                    "}",
                    "",
                ]
            if "f64" in needs:
                lines += [
                    "static void print_u64_hex(FILE *fp, uint64_t v)",
                    "{",
                    '    fprintf(fp, "%016llx", (unsigned long long)v);',
                    "}",
                    "",
                ]
        if "string" in needs:
            lines += [
                "static void print_string(FILE *fp, const char *s)",
                "{",
                "    const unsigned char *p;",
                "    fputc('\"', fp);",
                "    if (s == NULL) {",
                "        fputc('\"', fp);",
                "        return;",
                "    }",
                "    for (p = (const unsigned char *)s; *p != 0; p++) {",
                "        unsigned char c = *p;",
                "        if (c == '\"' || c == '\\\\') {",
                "            fputc('\\\\', fp);",
                "            fputc((char)c, fp);",
                "        } else if (c == '\\n') {",
                '            fputs("\\\\n", fp);',
                "        } else if (c < 0x20u) {",
                '            fprintf(fp, "\\\\u%04x", (unsigned)c);',
                "        } else {",
                "            fputc((char)c, fp);",
                "        }",
                "    }",
                "    fputc('\"', fp);",
                "}",
                "",
            ]
        if "f32" in needs:
            lines += [
                "static void print_f32(FILE *fp, uint32_t bits)",
                "{",
                "    union { uint32_t u; float f; } conv;",
                "    conv.u = bits;",
                '    fputs("{\\"bits\\":\\"", fp);',
                "    print_u32_hex(fp, bits);",
                '    fputs("\\",\\"value\\":", fp);',
                '    fprintf(fp, "%.9g", (double)conv.f);',
                "    fputc('}', fp);",
                "}",
                "",
            ]
        if "f64" in needs:
            lines += [
                "static void print_f64(FILE *fp, uint64_t bits)",
                "{",
                "    union { uint64_t u; double d; } conv;",
                "    conv.u = bits;",
                '    fputs("{\\"bits\\":\\"", fp);',
                "    print_u64_hex(fp, bits);",
                '    fputs("\\",\\"value\\":", fp);',
                '    fprintf(fp, "%.17g", conv.d);',
                "    fputc('}', fp);",
                "}",
                "",
            ]
        decls = [
            f"    int32_t n = {p}_count();",
            "    int32_t id;",
            "    int first;",
        ]
        if "list" in needs:
            decls += [
                "    int32_t i;",
                "    int32_t count;",
            ]
        lines += [
            "int main(void)",
            "{",
        ]
        lines += decls
        lines += [
            "    for (id = 0; id < n; id++) {",
            "        first = 1;",
            "        fputc('{', stdout);",
        ]

        for spec in self.specs:
            key = spec["key"]
            ident = spec["ident"]
            key_lit = '"' + "\\\"" + key + "\\\":" + '"'
            lines += [
                "        if (!first)",
                "            fputc(',', stdout);",
                "        first = 0;",
                f"        fputs({key_lit}, stdout);",
            ]
            self._dump_emit_value(lines, ident, spec, "        ")

        lines += [
            "        fputc('}', stdout);",
            "        fputc('\\n', stdout);",
            "    }",
            "    return 0;",
            "}",
            "",
        ]
        return "\n".join(lines)

    def _dump_emit_value(
        self,
        lines: list[str],
        ident: str,
        spec: dict[str, Any],
        indent: str,
    ) -> None:
        kind = spec["kind"]
        fn = self.fn(ident)
        if kind == BOOL:
            lines.append(f"{indent}print_bool(stdout, {fn}(id));")
        elif kind == NBOOL:
            lines += [
                f"{indent}if ({fn}_is_null(id))",
                f'{indent}    fputs("null", stdout);',
                f"{indent}else",
                f"{indent}    print_bool(stdout, {fn}(id));",
            ]
        elif kind in (I16, I32):
            lines.append(f"{indent}print_i32(stdout, {fn}(id));")
        elif kind == U32:
            lines.append(f"{indent}print_u32(stdout, {fn}(id));")
        elif kind == NI32:
            lines += [
                f"{indent}if ({fn}_is_null(id))",
                f'{indent}    fputs("null", stdout);',
                f"{indent}else",
                f"{indent}    print_i32(stdout, {fn}(id));",
            ]
        elif kind in (STR, NSTR):
            if kind == NSTR:
                lines += [
                    f"{indent}if ({fn}_is_null(id))",
                    f'{indent}    fputs("null", stdout);',
                    f"{indent}else",
                    f"{indent}    print_string(stdout, {fn}(id));",
                ]
            else:
                lines.append(f"{indent}print_string(stdout, {fn}(id));")
        elif kind in (F32, NF32):
            if kind == NF32:
                lines += [
                    f"{indent}if ({fn}_is_null(id))",
                    f'{indent}    fputs("null", stdout);',
                    f"{indent}else",
                    f"{indent}    print_f32(stdout, {fn}_bits(id));",
                ]
            else:
                lines.append(f"{indent}print_f32(stdout, {fn}_bits(id));")
        elif kind in (F64, NF64):
            if kind == NF64:
                lines += [
                    f"{indent}if ({fn}_is_null(id))",
                    f'{indent}    fputs("null", stdout);',
                    f"{indent}else",
                    f"{indent}    print_f64(stdout, {fn}_bits(id));",
                ]
            else:
                lines.append(f"{indent}print_f64(stdout, {fn}_bits(id));")
        elif kind == LIST_BOOL:
            lines += [
                f"{indent}count = {fn}_count(id);",
                f"{indent}fputc('[', stdout);",
                f"{indent}for (i = 0; i < count; i++) {{",
                f"{indent}    if (i)",
                f"{indent}        fputc(',', stdout);",
                f"{indent}    print_bool(stdout, {fn}_at(id, i));",
                f"{indent}}}",
                f"{indent}fputc(']', stdout);",
            ]
        elif kind == LIST_NBOOL:
            lines += [
                f"{indent}count = {fn}_count(id);",
                f"{indent}fputc('[', stdout);",
                f"{indent}for (i = 0; i < count; i++) {{",
                f"{indent}    if (i)",
                f"{indent}        fputc(',', stdout);",
                f"{indent}    if ({fn}_is_null_at(id, i))",
                f'{indent}        fputs("null", stdout);',
                f"{indent}    else",
                f"{indent}        print_bool(stdout, {fn}_at(id, i));",
                f"{indent}}}",
                f"{indent}fputc(']', stdout);",
            ]
        elif kind == LIST_I32:
            lines += [
                f"{indent}count = {fn}_count(id);",
                f"{indent}fputc('[', stdout);",
                f"{indent}for (i = 0; i < count; i++) {{",
                f"{indent}    if (i)",
                f"{indent}        fputc(',', stdout);",
                f"{indent}    print_i32(stdout, {fn}_at(id, i));",
                f"{indent}}}",
                f"{indent}fputc(']', stdout);",
            ]
        elif kind == LIST_STR:
            lines += [
                f"{indent}count = {fn}_count(id);",
                f"{indent}fputc('[', stdout);",
                f"{indent}for (i = 0; i < count; i++) {{",
                f"{indent}    if (i)",
                f"{indent}        fputc(',', stdout);",
                f"{indent}    print_string(stdout, {fn}_at(id, i));",
                f"{indent}}}",
                f"{indent}fputc(']', stdout);",
            ]
        elif kind in (OBJ, NOBJ):
            inner = indent + "    "
            lines += [
                f"{indent}if ({fn}_is_null(id)) {{",
                f'{indent}    fputs("null", stdout);',
                f"{indent}}} else {{",
                f"{indent}    fputc('{{', stdout);",
            ]
            for fi, field in enumerate(spec["obj_fields"]):
                fident = ident + "_" + field["ident"]
                fk_lit = '"' + "\\\"" + field["key"] + "\\\":" + '"'
                if fi:
                    lines.append(f"{inner}fputc(',', stdout);")
                lines.append(f"{inner}fputs({fk_lit}, stdout);")
                self._dump_emit_value(lines, fident, field, inner)
            lines += [
                f"{indent}    fputc('}}', stdout);",
                f"{indent}}}",
            ]
        elif kind == NULL:
            lines += [
                f"{indent}if (!{fn}_is_null(id))",
                f"{indent}    return 1;",
                f'{indent}fputs("null", stdout);',
            ]
        else:
            fail(f"dump emit: unhandled {kind}")


def values_equal(e: Any, a: Any) -> bool:
    if e is None or a is None:
        return e is a
    if isinstance(e, bool) or isinstance(a, bool):
        return isinstance(e, bool) and isinstance(a, bool) and e is a
    if is_float_token(e) or is_float_token(a):
        if not is_float_token(e) or not is_float_token(a):
            return False
        return str(e["bits"]).lower() == str(a["bits"]).lower()
    if isinstance(e, dict) and isinstance(a, dict):
        if set(e.keys()) != set(a.keys()):
            return False
        return all(values_equal(e[k], a[k]) for k in e)
    if isinstance(e, list) and isinstance(a, list):
        if len(e) != len(a):
            return False
        return all(values_equal(x, y) for x, y in zip(e, a))
    return e == a


def default_hellstone() -> Path:
    return Path(__file__).resolve().parents[2]


def generate(
    table: str,
    dump: Path,
    skipped: dict[str, str],
    out_c: Path | None = None,
    out_h: Path | None = None,
    out_dump: Path | None = None,
) -> TableGen:
    root = default_hellstone()
    if out_c is None:
        out_c = root / "src" / "tables" / f"{table}.c"
    if out_h is None:
        out_h = root / "include" / "terraria" / "tables" / f"{table}.h"
    if out_dump is None:
        out_dump = root / "tests" / f"tables_{table}_dump.c"
    gen = TableGen(table, dump, skipped, out_c, out_h, out_dump)
    gen.write()
    return gen


def add_common_args(parser: argparse.ArgumentParser, table: str, default_dump: str) -> None:
    root = default_hellstone()
    parser.add_argument("--dump", type=Path, default=Path(default_dump))
    parser.add_argument("--out-c", type=Path, default=root / "src" / "tables" / f"{table}.c")
    parser.add_argument("--out-h", type=Path, default=root / "include" / "terraria" / "tables" / f"{table}.h")
    parser.add_argument(
        "--out-dump",
        type=Path,
        default=root / "tests" / f"tables_{table}_dump.c",
    )
