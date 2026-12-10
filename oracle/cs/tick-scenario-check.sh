#!/usr/bin/env bash
# Assert a tick scenario checkpoint has zero active projectiles, items, gores, and dust.
set -euo pipefail

if [[ $# -lt 1 ]]; then
	echo "usage: $0 <scenario-checkpoint-dir>" >&2
	exit 2
fi
CKPT="$1"
COLLECTIONS="$CKPT/sections/collections.bin"
if [[ ! -f "$COLLECTIONS" ]]; then
	echo "tick-scenario-check: missing $COLLECTIONS" >&2
	exit 1
fi

uv run --no-project python -B - "$COLLECTIONS" <<'PY'
import struct
import sys

KIND_NULL = 0
KIND_BOOL = 1
KIND_I8 = 2
KIND_U8 = 3
KIND_I16 = 4
KIND_U16 = 5
KIND_I32 = 6
KIND_U32 = 7
KIND_I64 = 8
KIND_U64 = 9
KIND_F32 = 10
KIND_F64 = 11
KIND_STRING = 12
KIND_ENUM = 13
KIND_ARRAY = 14
KIND_LIST = 15
KIND_QUEUE = 16
KIND_HASHSET = 17
KIND_DICT = 18
KIND_OBJECT = 19
KIND_POINT = 20
KIND_POINT16 = 21
KIND_RECT = 22
KIND_VEC2 = 23
KIND_VEC2D = 24
KIND_COLOR = 25
KIND_NULLABLE = 26
KIND_TUPLE2 = 27
KIND_GUID = 28
KIND_DATETIME = 29
KIND_SLOT = 30
SECTION_MAGIC = 0x31474D4C


class Reader:
    def __init__(self, data: bytes):
        self.data = data
        self.off = 0

    def remaining(self) -> int:
        return len(self.data) - self.off

    def need(self, n: int) -> None:
        if n < 0 or self.off + n > len(self.data):
            raise ValueError("truncated at %d" % self.off)

    def u8(self) -> int:
        self.need(1)
        v = self.data[self.off]
        self.off += 1
        return v

    def i8(self) -> int:
        v = self.u8()
        return v - 256 if v >= 128 else v

    def u16(self) -> int:
        self.need(2)
        v = struct.unpack_from("<H", self.data, self.off)[0]
        self.off += 2
        return v

    def i16(self) -> int:
        self.need(2)
        v = struct.unpack_from("<h", self.data, self.off)[0]
        self.off += 2
        return v

    def u32(self) -> int:
        self.need(4)
        v = struct.unpack_from("<I", self.data, self.off)[0]
        self.off += 4
        return v

    def i32(self) -> int:
        self.need(4)
        v = struct.unpack_from("<i", self.data, self.off)[0]
        self.off += 4
        return v

    def u64(self) -> int:
        self.need(8)
        v = struct.unpack_from("<Q", self.data, self.off)[0]
        self.off += 8
        return v

    def i64(self) -> int:
        self.need(8)
        v = struct.unpack_from("<q", self.data, self.off)[0]
        self.off += 8
        return v

    def f32(self) -> float:
        self.need(4)
        v = struct.unpack_from("<f", self.data, self.off)[0]
        self.off += 4
        return v

    def f64(self) -> float:
        self.need(8)
        v = struct.unpack_from("<d", self.data, self.off)[0]
        self.off += 8
        return v

    def raw(self, n: int) -> bytes:
        self.need(n)
        v = self.data[self.off : self.off + n]
        self.off += n
        return v

    def string(self):
        n = self.i32()
        if n < 0:
            return None
        return self.raw(n).decode("utf-8")

    def bytes_len(self):
        n = self.u32()
        return self.raw(n)


def read_value(r: Reader):
    kind = r.u8()
    if kind == KIND_NULL:
        return None
    if kind == KIND_BOOL:
        v = r.u8()
        if v == 0:
            return False
        if v == 1:
            return True
        raise ValueError("bad bool")
    if kind == KIND_I8:
        return r.i8()
    if kind == KIND_U8:
        return r.u8()
    if kind == KIND_I16:
        return r.i16()
    if kind == KIND_U16:
        return r.u16()
    if kind == KIND_I32:
        return r.i32()
    if kind == KIND_U32:
        return r.u32()
    if kind == KIND_I64:
        return r.i64()
    if kind == KIND_U64:
        return r.u64()
    if kind == KIND_F32:
        return r.f32()
    if kind == KIND_F64:
        return r.f64()
    if kind == KIND_STRING:
        return r.string()
    if kind == KIND_ENUM:
        r.string()
        return r.i32()
    if kind == KIND_ARRAY:
        r.string()
        rank = r.i32()
        total = 1
        for _ in range(rank):
            total *= r.i32()
        return [read_value(r) for _ in range(total)]
    if kind in (KIND_LIST, KIND_QUEUE, KIND_HASHSET):
        r.string()
        count = r.i32()
        return [read_value(r) for _ in range(count)]
    if kind == KIND_DICT:
        r.string()
        count = r.i32()
        out = []
        for _ in range(count):
            out.append((read_value(r), read_value(r)))
        return out
    if kind == KIND_OBJECT:
        r.string()
        count = r.i32()
        fields = {}
        for _ in range(count):
            name = r.string()
            fields[name] = read_value(r)
        return fields
    if kind == KIND_POINT:
        return (r.i32(), r.i32())
    if kind == KIND_POINT16:
        return (r.i16(), r.i16())
    if kind == KIND_RECT:
        return (r.i32(), r.i32(), r.i32(), r.i32())
    if kind == KIND_VEC2:
        return (r.f32(), r.f32())
    if kind == KIND_VEC2D:
        return (r.f64(), r.f64())
    if kind == KIND_COLOR:
        return (r.u8(), r.u8(), r.u8(), r.u8())
    if kind == KIND_NULLABLE:
        return read_value(r)
    if kind == KIND_TUPLE2:
        r.string()
        return (read_value(r), read_value(r))
    if kind == KIND_GUID:
        return r.raw(16)
    if kind == KIND_DATETIME:
        return (r.i64(), r.i32())
    if kind == KIND_SLOT:
        return (r.u8(), r.i32())
    raise ValueError("unknown kind %d" % kind)


def unpack_section(data: bytes):
    r = Reader(data)
    magic = r.u32()
    if magic != SECTION_MAGIC:
        raise ValueError("bad section magic 0x%x" % magic)
    ver = r.u32()
    if ver != 1:
        raise ValueError("unsupported section version %d" % ver)
    count = r.i32()
    out = {}
    for _ in range(count):
        name = r.string()
        payload = r.bytes_len()
        if name in out:
            raise ValueError("duplicate field " + name)
        out[name] = payload
    if r.remaining() != 0:
        raise ValueError("trailing section bytes")
    return out


def count_active(payload: bytes) -> int:
    value = read_value(Reader(payload))
    if not isinstance(value, list):
        raise ValueError("pool is not an array")
    n = 0
    for item in value:
        if item is None:
            continue
        if not isinstance(item, dict):
            raise ValueError("pool element is not an object")
        if item.get("active") is True:
            n += 1
    return n


path = sys.argv[1]
with open(path, "rb") as f:
    section = unpack_section(f.read())

wanted = ("Main.projectile", "Main.item", "Main.gore", "Main.dust")
counts = {}
missing = []
for name in wanted:
    if name not in section:
        missing.append(name)
        continue
    counts[name] = count_active(section[name])

if missing:
    print("tick-scenario-check: missing pools: " + ", ".join(missing), file=sys.stderr)
    sys.exit(1)

bad = {k: v for k, v in counts.items() if v != 0}
print("active.projectile = %d" % counts["Main.projectile"])
print("active.item = %d" % counts["Main.item"])
print("active.gore = %d" % counts["Main.gore"])
print("active.dust = %d" % counts["Main.dust"])
if bad:
    print("tick-scenario-check: non-zero active counts: " + ", ".join("%s=%d" % (k, v) for k, v in bad.items()), file=sys.stderr)
    sys.exit(1)
print("tick-scenario-check: ok")
PY
