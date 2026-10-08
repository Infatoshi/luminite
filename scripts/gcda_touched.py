#!/usr/bin/env python3
"""gcda_touched.py ROOT OBJDIR: list the hellstone sources a coverage replay
executed. ROOT is the GCOV_PREFIX the run used; OBJDIR the absolute object
directory of the --coverage build (its gcda files land at ROOT + OBJDIR).
A source is touched when its gcda has any nonzero arc counter. Prints paths
relative to hellstone/ (src/npc/spawn_npc.c), one per line, sorted.

gcda layout (GCC 12+): 16-byte header (magic 'gcda', version, stamp,
checksum), then records of tag (u32), length in bytes (s32; negative means
a counter record whose counters are all zero and omitted), payload. Arc
counters are tag 0x01a10000, u64 each."""
import os
import struct
import sys

ARCS = 0x01A10000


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
