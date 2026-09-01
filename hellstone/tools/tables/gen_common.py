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
STR = "str"
NSTR = "nstr"
F32 = "f32"
F64 = "f64"
NF32 = "nf32"
NF64 = "nf64"
LIST_BOOL = "list_bool"
LIST_I32 = "list_i32"
LIST_STR = "list_str"
OBJ = "obj"
NOBJ = "nobj"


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


def infer_kind(key: str, rows: list[dict[str, Any]], skipped: dict[str, str]) -> dict[str, Any]:
    if key in skipped:
        return {"kind": "skipped", "reason": skipped[key]}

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
    obj_field_kinds: dict[str, set[str]] = {}

    for row in rows:
        if key not in row:
            fail(f"row id={row.get('id')!r} missing key {key!r}")
        v = row[key]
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
                kinds = obj_field_kinds.setdefault(fk, set())
                if fv is None:
                    kinds.add("null")
                elif isinstance(fv, bool):
                    kinds.add("bool")
                elif isinstance(fv, int):
                    kinds.add("int")
                elif isinstance(fv, str):
                    kinds.add("str")
                elif is_float_token(fv):
                    kinds.add("f32" if float_width(fv) == 32 else "f64")
                else:
                    kinds.add(type(fv).__name__)
            continue
        fail(f"key {key!r} has unsupported python type {type(v).__name__}")

    flags = (has_bool, has_int, has_str, has_list, has_obj, has_f32, has_f64)
    ntrue = sum(1 for x in flags if x)
    if ntrue == 0:
        fail(f"key {key!r} is all null")

    spec: dict[str, Any] = {"key": key, "ident": c_ident(key), "nullable": has_null}

    if has_bool and ntrue == 1:
        spec["kind"] = NBOOL if has_null else BOOL
        return spec
    if has_int and ntrue == 1:
        lo = min(ints) if ints else 0
        hi = max(ints) if ints else 0
        spec["lo"] = lo
        spec["hi"] = hi
        if has_null:
            spec["kind"] = NI32
        elif -32768 <= lo and hi <= 32767:
            spec["kind"] = I16
        else:
            spec["kind"] = I32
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
            fail(f"key {key!r}: nullable lists are not represented")
        if list_elem == {"bool"}:
            spec["kind"] = LIST_BOOL
            spec["list_lens"] = sorted(list_lens)
            return spec
        if list_elem == {"int"}:
            spec["kind"] = LIST_I32
            spec["list_lens"] = sorted(list_lens)
            return spec
        if list_elem == {"str"}:
            spec["kind"] = LIST_STR
            spec["list_lens"] = sorted(list_lens)
            return spec
        fail(f"key {key!r}: list element kinds {sorted(list_elem)} are not represented")
    if has_obj and ntrue == 1:
        if len(obj_keys) != 1:
            fail(f"key {key!r}: object key sets differ: {sorted(obj_keys)}")
        keys = next(iter(obj_keys))
        fields = []
        for fk in keys:
            kinds = obj_field_kinds[fk]
            if "null" in kinds:
                fail(f"key {key!r}.{fk}: nullable object fields are not represented")
            rest = kinds - {"null"}
            if rest == {"bool"}:
                fk_kind = "bool"
            elif rest == {"int"}:
                fk_kind = "int"
            elif rest == {"str"}:
                fk_kind = "str"
            elif rest == {"f32"}:
                fk_kind = "f32"
            elif rest == {"f64"}:
                fk_kind = "f64"
            else:
                fail(f"key {key!r}.{fk}: object field kinds {sorted(kinds)} are not represented")
            fields.append({"key": fk, "ident": c_ident(fk), "kind": fk_kind})
        spec["kind"] = NOBJ if has_null else OBJ
        spec["obj_fields"] = fields
        return spec

    fail(f"key {key!r}: mixed kinds are not represented")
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


def emit_int_array(typ: str, name: str, values: list[int], hex_bytes: bool = False) -> str:
    n = len(values)
    lines = [f"static const {typ} {name}[{n}] = {{"]
    chunk: list[str] = []
    width = 16 if hex_bytes else 20

    def flush() -> None:
        if chunk:
            lines.append("    " + ", ".join(chunk) + ",")
            chunk.clear()

    for v in values:
        chunk.append("0x%02x" % v if hex_bytes else str(v))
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
            kind = spec["kind"]
            col: dict[str, Any] = {"spec": spec}
            vals = [row[key] for row in self.rows]
            if kind == BOOL:
                bits = [1 if v else 0 for v in vals]
                col["bits"] = pack_bits(bits)
                col["plain"] = bits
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
            elif kind in (I16, I32):
                col["ints"] = [int(v) for v in vals]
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
                            fail(f"{key}: mixed float widths")
                        bits.append(parse_bits(v["bits"]))
                        present.append(1)
                col["bits"] = bits
                col["present"] = present
                col["width"] = width
            elif kind in (LIST_BOOL, LIST_I32, LIST_STR):
                pool: list[Any] = []
                offs: list[int] = []
                counts: list[int] = []
                intern: dict[tuple[Any, ...], int] = {}
                for v in vals:
                    if kind == LIST_BOOL:
                        t = tuple(1 if x else 0 for x in v)
                    elif kind == LIST_I32:
                        t = tuple(int(x) for x in v)
                    else:
                        t = tuple(self.strtab.add(x) for x in v)
                    if t not in intern:
                        intern[t] = len(pool)
                        pool.extend(t)
                    offs.append(intern[t])
                    counts.append(len(t))
                col["pool"] = pool
                col["off"] = offs
                col["count"] = counts
            elif kind in (OBJ, NOBJ):
                uniq: list[dict[str, Any]] = []
                intern: dict[str, int] = {}
                idx: list[int] = []
                for v in vals:
                    if v is None:
                        idx.append(-1)
                        continue
                    sig = json.dumps(v, sort_keys=True, separators=(",", ":"))
                    if sig not in intern:
                        intern[sig] = len(uniq)
                        uniq.append(v)
                    idx.append(intern[sig])
                col["idx"] = idx
                col["uniq"] = uniq
                field_store: dict[str, list[Any]] = {}
                for field in spec["obj_fields"]:
                    fk = field["key"]
                    fk_kind = field["kind"]
                    series: list[Any] = []
                    for obj in uniq:
                        fv = obj[fk]
                        if fk_kind == "bool":
                            series.append(1 if fv else 0)
                        elif fk_kind == "int":
                            series.append(int(fv))
                        elif fk_kind == "str":
                            series.append(self.strtab.add(fv))
                        elif fk_kind in ("f32", "f64"):
                            series.append(parse_bits(fv["bits"]))
                        else:
                            fail(f"{key}.{fk}: bad object field kind")
                    field_store[fk] = series
                col["fields"] = field_store
            else:
                fail(f"unhandled kind {kind} for {key}")
            self.columns[key] = col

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
            kind = spec["kind"]
            col = self.columns[key]
            if kind == BOOL:
                out[key] = bool(col["plain"][i])
            elif kind == NBOOL:
                v = col["i8"][i]
                out[key] = None if v < 0 else bool(v)
            elif kind in (I16, I32):
                out[key] = col["ints"][i]
            elif kind == NI32:
                out[key] = col["ints"][i] if col["present"][i] else None
            elif kind in (STR, NSTR):
                if not col["present"][i]:
                    out[key] = None
                else:
                    off = col["off"][i]
                    out[key] = self._str_at(off)
            elif kind in (F32, F64, NF32, NF64):
                if kind in (NF32, NF64) and not col["present"][i]:
                    out[key] = None
                else:
                    width = col["width"]
                    bits = col["bits"][i]
                    hex_len = 8 if width == 32 else 16
                    # Reconstruct via original row for value; bits must match.
                    orig = self.rows[i][key]
                    if orig is None:
                        out[key] = None
                    else:
                        out[key] = {"bits": orig["bits"], "value": orig["value"]}
                        if parse_bits(orig["bits"]) != bits:
                            fail(f"{key} bits reconstruct mismatch")
                        if len(orig["bits"]) != hex_len:
                            fail(f"{key} bits width mismatch")
            elif kind == LIST_BOOL:
                off = col["off"][i]
                n = col["count"][i]
                out[key] = [bool(x) for x in col["pool"][off : off + n]]
            elif kind == LIST_I32:
                off = col["off"][i]
                n = col["count"][i]
                out[key] = list(col["pool"][off : off + n])
            elif kind == LIST_STR:
                off = col["off"][i]
                n = col["count"][i]
                out[key] = [self._str_at(x) for x in col["pool"][off : off + n]]
            elif kind in (OBJ, NOBJ):
                ix = col["idx"][i]
                if ix < 0:
                    out[key] = None
                else:
                    obj = {}
                    for field in spec["obj_fields"]:
                        fk = field["key"]
                        fk_kind = field["kind"]
                        fv = col["fields"][fk][ix]
                        if fk_kind == "bool":
                            obj[fk] = bool(fv)
                        elif fk_kind == "int":
                            obj[fk] = fv
                        elif fk_kind == "str":
                            obj[fk] = self._str_at(fv)
                        elif fk_kind in ("f32", "f64"):
                            orig = self.rows[i][key][fk]
                            obj[fk] = orig
                    out[key] = obj
            else:
                fail(f"reconstruct: unhandled {kind}")
        return out

    def _uses_strtab(self) -> bool:
        for spec in self.specs:
            kind = spec["kind"]
            if kind in (STR, NSTR, LIST_STR):
                return True
            if kind in (OBJ, NOBJ):
                for field in spec["obj_fields"]:
                    if field["kind"] == "str":
                        return True
        return False

    def _dump_needs(self) -> set[str]:
        needs: set[str] = set()
        for spec in self.specs:
            kind = spec["kind"]
            if kind in (BOOL, NBOOL, LIST_BOOL):
                needs.add("bool")
            if kind in (I16, I32, NI32, LIST_I32) or (
                kind in (OBJ, NOBJ) and any(f["kind"] == "int" for f in spec["obj_fields"])
            ):
                needs.add("i32")
            if kind in (STR, NSTR, LIST_STR) or (
                kind in (OBJ, NOBJ) and any(f["kind"] == "str" for f in spec["obj_fields"])
            ):
                needs.add("string")
            if kind in (F32, NF32) or (
                kind in (OBJ, NOBJ) and any(f["kind"] == "f32" for f in spec["obj_fields"])
            ):
                needs.add("f32")
            if kind in (F64, NF64) or (
                kind in (OBJ, NOBJ) and any(f["kind"] == "f64" for f in spec["obj_fields"])
            ):
                needs.add("f64")
            if kind in (LIST_BOOL, LIST_I32, LIST_STR):
                needs.add("list")
            if kind in (OBJ, NOBJ) and any(f["kind"] == "bool" for f in spec["obj_fields"]):
                needs.add("bool")
        return needs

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
        self.out_h.write_text(self._header_text(), encoding="utf-8")
        self.out_c.write_text(self._c_text(), encoding="utf-8")
        self.out_dump.write_text(self._dump_c_text_final(), encoding="utf-8")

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
            ident = spec["ident"]
            kind = spec["kind"]
            fn = self.fn(ident)
            if kind == BOOL:
                lines.append(f"int {fn}(int32_t id);")
            elif kind == NBOOL:
                lines.append(f"int {fn}_is_null(int32_t id);")
                lines.append(f"int {fn}(int32_t id);")
            elif kind in (I16, I32):
                lines.append(f"int32_t {fn}(int32_t id);")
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
            elif kind in (LIST_BOOL, LIST_I32, LIST_STR):
                lines.append(f"int32_t {fn}_count(int32_t id);")
                if kind == LIST_BOOL:
                    lines.append(f"int {fn}_at(int32_t id, int32_t index);")
                elif kind == LIST_I32:
                    lines.append(f"int32_t {fn}_at(int32_t id, int32_t index);")
                else:
                    lines.append(f"const char *{fn}_at(int32_t id, int32_t index);")
            elif kind in (OBJ, NOBJ):
                lines.append(f"int {fn}_is_null(int32_t id);")
                for field in spec["obj_fields"]:
                    fident = field["ident"]
                    fk_kind = field["kind"]
                    ff = self.fn(ident, fident)
                    if fk_kind == "bool":
                        lines.append(f"int {ff}(int32_t id);")
                    elif fk_kind == "int":
                        lines.append(f"int32_t {ff}(int32_t id);")
                    elif fk_kind == "str":
                        lines.append(f"const char *{ff}(int32_t id);")
                    elif fk_kind == "f32":
                        lines.append(f"uint32_t {ff}_bits(int32_t id);")
                    elif fk_kind == "f64":
                        lines.append(f"uint64_t {ff}_bits(int32_t id);")
            lines.append("")
        lines.append(f"#endif /* {guard} */")
        lines.append("")
        return "\n".join(lines)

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
                "    return (int)((bits[u >> 3] >> (u & 7u)) & 1u);",
                "}",
                "",
            ]

        for spec in self.specs:
            key = spec["key"]
            ident = spec["ident"]
            kind = spec["kind"]
            col = self.columns[key]
            base = f"col_{ident}"
            if kind == BOOL:
                lines.append(emit_int_array("uint8_t", base + "_bits", col["bits"], hex_bytes=True))
                lines.append("")
            elif kind == NBOOL:
                lines.append(emit_int_array("int8_t", base, col["i8"]))
                lines.append("")
            elif kind == I16:
                lines.append(emit_int_array("int16_t", base, col["ints"]))
                lines.append("")
            elif kind in (I32, NI32):
                if kind == NI32:
                    lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
                lines.append(emit_int_array("int32_t", base, col["ints"]))
                lines.append("")
            elif kind in (STR, NSTR):
                if kind == NSTR:
                    lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
                lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
                lines.append("")
            elif kind in (F32, NF32):
                if kind == NF32:
                    lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
                lines.append(emit_int_array("uint32_t", base + "_bits", col["bits"]))
                lines.append("")
            elif kind in (F64, NF64):
                if kind == NF64:
                    lines.append(emit_int_array("uint8_t", base + "_present", col["present"]))
                lines.append(emit_int_array("uint64_t", base + "_bits", col["bits"]))
                lines.append("")
            elif kind == LIST_BOOL:
                pool = col["pool"]
                lines.append(emit_int_array("uint8_t", base + "_pool", pool))
                lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
                lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
                lines.append("")
            elif kind == LIST_I32:
                lines.append(emit_int_array("int32_t", base + "_pool", col["pool"]))
                lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
                lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
                lines.append("")
            elif kind == LIST_STR:
                lines.append(emit_int_array("uint32_t", base + "_pool", col["pool"]))
                lines.append(emit_int_array("uint32_t", base + "_off", col["off"]))
                lines.append(emit_int_array("uint32_t", base + "_count", col["count"]))
                lines.append("")
            elif kind in (OBJ, NOBJ):
                lines.append(emit_int_array("int16_t", base + "_idx", col["idx"]))
                for field in spec["obj_fields"]:
                    fk = field["key"]
                    fident = field["ident"]
                    fk_kind = field["kind"]
                    series = col["fields"][fk]
                    aname = f"{base}_{fident}"
                    if fk_kind == "bool":
                        lines.append(emit_int_array("uint8_t", aname, series))
                    elif fk_kind == "int":
                        lines.append(emit_int_array("int32_t", aname, series))
                    elif fk_kind == "str":
                        lines.append(emit_int_array("uint32_t", aname, series))
                    elif fk_kind == "f32":
                        lines.append(emit_int_array("uint32_t", aname + "_bits", series))
                    elif fk_kind == "f64":
                        lines.append(emit_int_array("uint64_t", aname + "_bits", series))
                lines.append("")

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
            kind = spec["kind"]
            fn = self.fn(ident)
            base = f"col_{ident}"
            if kind == BOOL:
                lines += [
                    f"int {fn}(int32_t id)",
                    "{",
                    f"    return bit_at({base}_bits, id);",
                    "}",
                    "",
                ]
            elif kind == NBOOL:
                lines += [
                    f"int {fn}_is_null(int32_t id)",
                    "{",
                    f"    if (!in_range(id))",
                    "        return 1;",
                    f"    return {base}[id] < 0;",
                    "}",
                    "",
                    f"int {fn}(int32_t id)",
                    "{",
                    f"    if (!in_range(id))",
                    "        return 0;",
                    f"    if ({base}[id] < 0)",
                    "        return 0;",
                    f"    return {base}[id] ? 1 : 0;",
                    "}",
                    "",
                ]
            elif kind == I16:
                lines += [
                    f"int32_t {fn}(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 0;",
                    f"    return (int32_t){base}[id];",
                    "}",
                    "",
                ]
            elif kind == I32:
                lines += [
                    f"int32_t {fn}(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 0;",
                    f"    return {base}[id];",
                    "}",
                    "",
                ]
            elif kind == NI32:
                lines += [
                    f"int {fn}_is_null(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 1;",
                    f"    return {base}_present[id] ? 0 : 1;",
                    "}",
                    "",
                    f"int32_t {fn}(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 0;",
                    f"    if (!{base}_present[id])",
                    "        return 0;",
                    f"    return {base}[id];",
                    "}",
                    "",
                ]
            elif kind in (STR, NSTR):
                if kind == NSTR:
                    lines += [
                        f"int {fn}_is_null(int32_t id)",
                        "{",
                        "    if (!in_range(id))",
                        "        return 1;",
                        f"    return {base}_present[id] ? 0 : 1;",
                        "}",
                        "",
                    ]
                lines += [
                    f"const char *{fn}(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return NULL;",
                ]
                if kind == NSTR:
                    lines += [
                        f"    if (!{base}_present[id])",
                        "        return NULL;",
                    ]
                lines += [
                    f"    return strtab + {base}_off[id];",
                    "}",
                    "",
                ]
            elif kind in (F32, NF32, F64, NF64):
                bits_t = "uint32_t" if kind in (F32, NF32) else "uint64_t"
                nullable = kind in (NF32, NF64)
                if nullable:
                    lines += [
                        f"int {fn}_is_null(int32_t id)",
                        "{",
                        "    if (!in_range(id))",
                        "        return 1;",
                        f"    return {base}_present[id] ? 0 : 1;",
                        "}",
                        "",
                    ]
                lines += [
                    f"{bits_t} {fn}_bits(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    f"        return ({bits_t})0;",
                ]
                if nullable:
                    lines += [
                        f"    if (!{base}_present[id])",
                        f"        return ({bits_t})0;",
                    ]
                lines += [
                    f"    return {base}_bits[id];",
                    "}",
                    "",
                ]
            elif kind in (LIST_BOOL, LIST_I32, LIST_STR):
                ret_at = "int" if kind == LIST_BOOL else ("int32_t" if kind == LIST_I32 else "const char *")
                zero_at = "0" if kind != LIST_STR else "NULL"
                lines += [
                    f"int32_t {fn}_count(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 0;",
                    f"    return (int32_t){base}_count[id];",
                    "}",
                    "",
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
            elif kind in (OBJ, NOBJ):
                lines += [
                    f"int {fn}_is_null(int32_t id)",
                    "{",
                    "    if (!in_range(id))",
                    "        return 1;",
                    f"    return {base}_idx[id] < 0;",
                    "}",
                    "",
                ]
                for field in spec["obj_fields"]:
                    fident = field["ident"]
                    fk_kind = field["kind"]
                    ff = self.fn(ident, fident)
                    aname = f"{base}_{fident}"
                    if fk_kind == "bool":
                        ret, zero, body = "int", "0", f"return {aname}[ix] ? 1 : 0;"
                    elif fk_kind == "int":
                        ret, zero, body = "int32_t", "0", f"return {aname}[ix];"
                    elif fk_kind == "str":
                        ret, zero, body = "const char *", "NULL", f"return strtab + {aname}[ix];"
                    elif fk_kind == "f32":
                        ret, zero, body = "uint32_t", "(uint32_t)0", f"return {aname}_bits[ix];"
                    elif fk_kind == "f64":
                        ret, zero, body = "uint64_t", "(uint64_t)0", f"return {aname}_bits[ix];"
                    else:
                        fail("bad obj field")
                        ret, zero, body = "int", "0", "return 0;"
                    lines += [
                        f"{ret} {ff}(int32_t id)",
                        "{",
                        "    int16_t ix;",
                        "    if (!in_range(id))",
                        f"        return {zero};",
                        f"    ix = {base}_idx[id];",
                        "    if (ix < 0)",
                        f"        return {zero};",
                        f"    {body}",
                        "}",
                        "",
                    ]

        return "\n".join(lines)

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
            kind = spec["kind"]
            fn = self.fn(ident)
            key_lit = '"' + "\\\"" + key + "\\\":" + '"'
            lines += [
                "        if (!first)",
                "            fputc(',', stdout);",
                "        first = 0;",
                f"        fputs({key_lit}, stdout);",
            ]
            if kind == BOOL:
                lines.append(f"        print_bool(stdout, {fn}(id));")
            elif kind == NBOOL:
                lines += [
                    f"        if ({fn}_is_null(id))",
                    '            fputs("null", stdout);',
                    "        else",
                    f"            print_bool(stdout, {fn}(id));",
                ]
            elif kind in (I16, I32):
                lines.append(f"        print_i32(stdout, {fn}(id));")
            elif kind == NI32:
                lines += [
                    f"        if ({fn}_is_null(id))",
                    '            fputs("null", stdout);',
                    "        else",
                    f"            print_i32(stdout, {fn}(id));",
                ]
            elif kind in (STR, NSTR):
                if kind == NSTR:
                    lines += [
                        f"        if ({fn}_is_null(id))",
                        '            fputs("null", stdout);',
                        "        else",
                        f"            print_string(stdout, {fn}(id));",
                    ]
                else:
                    lines.append(f"        print_string(stdout, {fn}(id));")
            elif kind in (F32, NF32):
                if kind == NF32:
                    lines += [
                        f"        if ({fn}_is_null(id))",
                        '            fputs("null", stdout);',
                        "        else",
                        f"            print_f32(stdout, {fn}_bits(id));",
                    ]
                else:
                    lines.append(f"        print_f32(stdout, {fn}_bits(id));")
            elif kind in (F64, NF64):
                if kind == NF64:
                    lines += [
                        f"        if ({fn}_is_null(id))",
                        '            fputs("null", stdout);',
                        "        else",
                        f"            print_f64(stdout, {fn}_bits(id));",
                    ]
                else:
                    lines.append(f"        print_f64(stdout, {fn}_bits(id));")
            elif kind == LIST_BOOL:
                lines += [
                    f"        count = {fn}_count(id);",
                    "        fputc('[', stdout);",
                    "        for (i = 0; i < count; i++) {",
                    "            if (i)",
                    "                fputc(',', stdout);",
                    f"            print_bool(stdout, {fn}_at(id, i));",
                    "        }",
                    "        fputc(']', stdout);",
                ]
            elif kind == LIST_I32:
                lines += [
                    f"        count = {fn}_count(id);",
                    "        fputc('[', stdout);",
                    "        for (i = 0; i < count; i++) {",
                    "            if (i)",
                    "                fputc(',', stdout);",
                    f"            print_i32(stdout, {fn}_at(id, i));",
                    "        }",
                    "        fputc(']', stdout);",
                ]
            elif kind == LIST_STR:
                lines += [
                    f"        count = {fn}_count(id);",
                    "        fputc('[', stdout);",
                    "        for (i = 0; i < count; i++) {",
                    "            if (i)",
                    "                fputc(',', stdout);",
                    f"            print_string(stdout, {fn}_at(id, i));",
                    "        }",
                    "        fputc(']', stdout);",
                ]
            elif kind in (OBJ, NOBJ):
                lines += [
                    f"        if ({fn}_is_null(id)) {{",
                    '            fputs("null", stdout);',
                    "        } else {",
                    "            fputc('{', stdout);",
                ]
                for fi, field in enumerate(spec["obj_fields"]):
                    fident = field["ident"]
                    fk_kind = field["kind"]
                    ff = self.fn(ident, fident)
                    fk_lit = '"' + "\\\"" + field["key"] + "\\\":" + '"'
                    if fi:
                        lines.append("            fputc(',', stdout);")
                    lines.append(f"            fputs({fk_lit}, stdout);")
                    if fk_kind == "bool":
                        lines.append(f"            print_bool(stdout, {ff}(id));")
                    elif fk_kind == "int":
                        lines.append(f"            print_i32(stdout, {ff}(id));")
                    elif fk_kind == "str":
                        lines.append(f"            print_string(stdout, {ff}(id));")
                    elif fk_kind == "f32":
                        lines.append(f"            print_f32(stdout, {ff}_bits(id));")
                    elif fk_kind == "f64":
                        lines.append(f"            print_f64(stdout, {ff}_bits(id));")
                lines += [
                    "            fputc('}', stdout);",
                    "        }",
                ]

        lines += [
            "        fputc('}', stdout);",
            "        fputc('\\n', stdout);",
            "    }",
            "    return 0;",
            "}",
            "",
        ]
        return "\n".join(lines)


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
