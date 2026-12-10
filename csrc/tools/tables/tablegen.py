"""Shared helpers for type-C table generators.

Values come from the oracle dump. Do not hand-type table contents.
"""

from __future__ import annotations

import hashlib
import json
import re
from pathlib import Path
from typing import Any, Callable, Iterable


def fail(msg: str) -> None:
    raise SystemExit("FAIL tables: " + msg)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, 1):
            if line.strip() == "":
                continue
            try:
                obj = json.loads(line)
            except json.JSONDecodeError as exc:
                fail(f"{path} line {line_no}: {exc}")
            if not isinstance(obj, dict):
                fail(f"{path} line {line_no}: expected object")
            rows.append(obj)
    return rows


def load_manifest_table(path: Path, name: str) -> dict[str, Any]:
    try:
        manifest = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"manifest {path}: {exc}")
    tables = manifest.get("tables")
    if not isinstance(tables, list):
        fail(f"{path}: missing tables list")
    for entry in tables:
        if isinstance(entry, dict) and entry.get("name") == name:
            return entry
    fail(f"{path}: no table named {name}")
    return {}


def snake(name: str) -> str:
    s = name.replace(".", "_")
    s = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", s)
    s = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", s)
    s = re.sub(r"[^0-9a-zA-Z_]+", "_", s)
    s = s.lower().strip("_")
    if not s:
        fail("empty identifier")
    if s[0].isdigit():
        s = "n_" + s
    return s


def is_f32_obj(value: Any) -> bool:
    if not isinstance(value, dict):
        return False
    if "bits" not in value or "value" not in value:
        return False
    bits = value["bits"]
    return isinstance(bits, str) and len(bits) == 8


def is_f64_obj(value: Any) -> bool:
    if not isinstance(value, dict):
        return False
    if "bits" not in value or "value" not in value:
        return False
    bits = value["bits"]
    return isinstance(bits, str) and len(bits) == 16


def parse_f32_bits(value: Any, path: str) -> int:
    if not is_f32_obj(value):
        fail(f"{path}: expected f32 bits object")
    try:
        bits = int(value["bits"], 16)
    except (TypeError, ValueError):
        fail(f"{path}: bad f32 bits {value.get('bits')!r}")
    if bits < 0 or bits > 0xFFFFFFFF:
        fail(f"{path}: f32 bits out of range")
    return bits


def parse_f64_bits(value: Any, path: str) -> int:
    if not is_f64_obj(value):
        fail(f"{path}: expected f64 bits object")
    try:
        bits = int(value["bits"], 16)
    except (TypeError, ValueError):
        fail(f"{path}: bad f64 bits {value.get('bits')!r}")
    if bits < 0 or bits > 0xFFFFFFFFFFFFFFFF:
        fail(f"{path}: f64 bits out of range")
    return bits


def pack_bits(flags: Iterable[bool]) -> list[int]:
    flags_list = [bool(v) for v in flags]
    n = (len(flags_list) + 7) // 8
    out = [0] * n
    for i, v in enumerate(flags_list):
        if v:
            out[i >> 3] |= 1 << (i & 7)
    return out


def choose_int_ctype(vals: list[int]) -> str:
    if not vals:
        return "int32_t"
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
    if -2147483648 <= mn and mx <= 2147483647:
        return "int32_t"
    fail(f"integer {mn}..{mx} does not fit in int32_t")
    return "int32_t"


def emit_array(name: str, ctype: str, values: list[Any], fmt: Callable[[Any], str],
               per_line: int, count_expr: str | None = None) -> str:
    if count_expr is None:
        decl = f"static const {ctype} {name}[] = {{"
    else:
        decl = f"static const {ctype} {name}[{count_expr}] = {{"
    if not values:
        return decl + "\n    0\n};"
    lines = [decl]
    buf: list[str] = []
    for v in values:
        buf.append(fmt(v))
        if len(buf) >= per_line:
            lines.append("    " + ",".join(buf) + ",")
            buf = []
    if buf:
        lines.append("    " + ",".join(buf) + ",")
    lines.append("};")
    return "\n".join(lines)


def fmt_int(v: int) -> str:
    return str(int(v))


def fmt_u8(v: int) -> str:
    return str(int(v) & 0xFF)


def fmt_u32_hex(v: int) -> str:
    return f"0x{int(v) & 0xFFFFFFFF:08x}u"


def fmt_u64_hex(v: int) -> str:
    return f"UINT64_C(0x{int(v) & 0xFFFFFFFFFFFFFFFF:016x})"


def write_if_changed(path: Path, text: str) -> bool:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists() and path.read_text(encoding="utf-8") == text:
        return False
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)
    return True


def c_string_literal(s: str) -> str:
    out = ['"']
    for ch in s:
        o = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif o < 32 or o > 126:
            out.append(f"\\x{o:02x}")
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def build_string_table(strings: list[str]) -> tuple[str, dict[str, int], list[int]]:
    """Return (blob including NULs, map string->offset, offsets in input order)."""
    blob = bytearray(1)
    index: dict[str, int] = {"": 0}
    offsets: list[int] = []
    for s in strings:
        if s in index:
            offsets.append(index[s])
            continue
        off = len(blob)
        encoded = s.encode("utf-8")
        blob.extend(encoded)
        blob.append(0)
        index[s] = off
        offsets.append(off)
    text = "".join(chr(b) if 32 <= b < 127 and b not in (34, 92) else f"\\x{b:02x}"
                   for b in blob)
    return bytes(blob).decode("latin1"), index, offsets
