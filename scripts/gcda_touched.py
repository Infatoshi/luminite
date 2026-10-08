#!/usr/bin/env python3
"""gcda_touched.py ROOT OBJDIR: list the hellstone sources a coverage replay
executed. ROOT is the GCOV_PREFIX the run used; OBJDIR the absolute object
directory of the --coverage build (its gcda files land at ROOT + OBJDIR).
A source is touched when its gcda has any nonzero arc counter. Prints paths
relative to hellstone/ (src/npc/spawn_npc.c), one per line, sorted.

gcda layout (GCC 12+): 16-byte header (magic 'gcda', version, stamp,
checksum), then records of tag (u32), length in bytes (s32; negative means
a counter record whose counters are all zero and omitted), payload. Arc
counters are tag 0x01a10000, u64 each. A function record (tag 0x01000000:
ident, lineno and cfg checksums) precedes its arc counters; the matching
gcno function record names it (gcno_functions)."""
import os
import struct
import sys

ARCS = 0x01A10000
FUNC = 0x01000000


def touched_idents(path):
    """Idents of the functions in a gcda with any nonzero arc counter."""
    with open(path, "rb") as f:
        b = f.read()
    out = set()
    if b[:4] != b"adcg":
        return out
    o = 16
    cur = None
    while o + 8 <= len(b):
        tag, ln = struct.unpack_from("<Ii", b, o)
        o += 8
        if ln < 0:
            continue
        if tag == FUNC and ln >= 4:
            cur = struct.unpack_from("<I", b, o)[0]
        elif tag == ARCS and cur is not None:
            n = ln // 8
            if any(struct.unpack_from("<%dQ" % n, b, o)):
                out.add(cur)
        o += ln
    return out


def _gcno_string(b, o):
    n = struct.unpack_from("<I", b, o)[0]
    o += 4
    return b[o:o + n].rstrip(b"\0").decode("utf-8", "replace"), o + n


def gcno_functions(path):
    """{ident: (name, source, start_line, end_line)} from a GCC 12+ gcno
    (strings are a byte length then the bytes, unpadded)."""
    with open(path, "rb") as f:
        b = f.read()
    out = {}
    if b[:4] != b"oncg":
        return out
    o = 16
    _, o = _gcno_string(b, o)  # cwd
    o += 4  # has_unexecuted_blocks
    while o + 8 <= len(b):
        tag, ln = struct.unpack_from("<Ii", b, o)
        o += 8
        if tag == FUNC:
            ident = struct.unpack_from("<I", b, o)[0]
            p = o + 12
            name, p = _gcno_string(b, p)
            p += 4  # artificial
            src, p = _gcno_string(b, p)
            sl, _, el, _ = struct.unpack_from("<4I", b, p)
            out[ident] = (name, src, sl, el)
        o += max(ln, 0)
    return out


def touched(path):
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"adcg":
        return True  # unknown layout: count as touched (conservative)
    o = 16
    while o + 8 <= len(b):
        tag, ln = struct.unpack_from("<Ii", b, o)
        o += 8
        if ln < 0:
            continue
        if tag == ARCS:
            n = ln // 8
            if any(struct.unpack_from("<%dQ" % n, b, o)):
                return True
        o += ln
    return False


def main():
    root, objdir = sys.argv[1], sys.argv[2].rstrip("/")
    base = root + objdir
    out = []
    for dp, _, files in os.walk(base):
        for fn in files:
            if fn.endswith(".gcda") and touched(os.path.join(dp, fn)):
                rel = os.path.relpath(os.path.join(dp, fn[:-5] + ".c"), base)
                out.append(rel)
    for p in sorted(out):
        print(p)


if __name__ == "__main__":
    main()
