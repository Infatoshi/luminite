#!/usr/bin/env python3
"""fn_closure.py: function-level code identity for run-sweep.sh --changed.

The --coverage tick_tape objects are built with -ffunction-sections and
-fdata-sections, so every function and every variable sits in its own ELF
section. A section's local hash covers its bytes (size only for .bss), and
each relocation (offset, type, addend, target) where the target is named:
a symbol name, or for a section symbol the target section's name plus, for a
string or constant pool (SHF_MERGE), the hash of the whole pool.

A function node is every text section of one object whose base name is the
function's (.text.f, .text.f.part.0, .text.unlikely.f.cold, ...: clones and
split parts of f; gcov counts them under f's ident). Its closure hash covers
the node's local hashes and the local hashes of every data section reachable
from it through relocations (data to data, transitively; globals defined in
another object resolve to that object's section). Called functions are named,
not followed: a callee that runs is itself an executed function with its own
entry, and one that never runs cannot change the run.

So a run keyed by (object, function) -> closure hash for each function it
executed replays only when the compiled code or reachable data of something
it executed changed. A header edit that leaves an object's code for those
functions byte-identical (a new declaration, a new inline function used
elsewhere, a field used only by other code) no longer invalidates it.

  table OBJDIR OUT     one line per function node: OBJ<TAB>FN<TAB>HASH
"""
import hashlib
import os
import re
import struct
import sys

SHT_SYMTAB, SHT_RELA, SHT_NOBITS = 2, 4, 8
SHF_ALLOC, SHF_EXECINSTR, SHF_MERGE = 0x2, 0x4, 0x10
STT_SECTION = 3
STB_LOCAL = 0
GCDA = re.compile(rb"[^\0]*\.gcda\0")
TEXT_PREFIXES = (".text.unlikely.", ".text.hot.", ".text.startup.", ".text.exit.", ".text.")


def parse(path):
    """(sections, symbols, relas): sections [name, type, flags, bytes|size],
    symbols [(name, bind, type, shndx)], relas {target_shndx: [(off, type, addend, symidx)]}."""
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"\x7fELF" or b[4] != 2 or b[5] != 1:
        raise ValueError("not ELF64 LE: " + path)
    shoff, = struct.unpack_from("<Q", b, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", b, 0x3A)
    raw = [struct.unpack_from("<IIQQQQIIQQ", b, shoff + i * shentsize) for i in range(shnum)]
    so = raw[shstrndx][4]

    def cstr(base, o):
        e = b.index(b"\0", base + o)
        return b[base + o:e].decode("utf-8", "replace")

    secs = []
    for (nm, typ, flags, _a, off, size, link, info, _al, _es) in raw:
        data = size if typ == SHT_NOBITS else b[off:off + size]
        secs.append([cstr(so, nm), typ, flags, data, link, info])
    syms = []
    relas = {}
    for i, (name, typ, flags, data, link, info) in enumerate(secs):
        if typ == SHT_SYMTAB:
            stro = raw[link][4]
            for k in range(len(data) // 24):
                st_name, st_info, _o, shndx, _v, _s = struct.unpack_from("<IBBHQQ", data, k * 24)
                syms.append((cstr(stro, st_name) if st_name else "", st_info >> 4, st_info & 0xF, shndx))
    for i, (name, typ, flags, data, link, info) in enumerate(secs):
        if typ == SHT_RELA:
            rl = []
            for k in range(len(data) // 24):
                off, rinfo, add = struct.unpack_from("<QQq", data, k * 24)
                rl.append((off, rinfo & 0xFFFFFFFF, add, rinfo >> 32))
            relas[info] = rl
    return secs, syms, relas


def base_fn(secname):
    for p in TEXT_PREFIXES:
        if secname.startswith(p):
            return secname[len(p):].split(".", 1)[0]
    return None


def build(objdir):
    """{(obj, fn): closure hash} for every function node under objdir."""
    objs = {}
    for dp, _, fs in os.walk(objdir):
        for fn in fs:
            if fn.endswith(".o"):
                p = os.path.join(dp, fn)
                objs[os.path.relpath(p, objdir)] = parse(p)
    # Global definitions: name -> (obj, shndx).
    gdef = {}
    for o, (secs, syms, _r) in objs.items():
        for (name, bind, typ, shndx) in syms:
            if bind != STB_LOCAL and name and 0 < shndx < 0xFF00:
                gdef[name] = (o, shndx)
    local = {}   # (obj, shndx) -> local hash
    edges = {}   # (obj, shndx) -> data nodes it references
    pool = {}
    for o, (secs, syms, relas) in objs.items():
        for i, (name, typ, flags, data, link, info) in enumerate(secs):
            if not flags & SHF_ALLOC or (flags & SHF_MERGE):
                continue
            h = hashlib.sha256()
            h.update(("%s|%d|%d|" % (name, typ, flags)).encode())
            h.update(str(data).encode() if typ == SHT_NOBITS else data)
            out = set()
            for (off, rtyp, add, si) in relas.get(i, []):
                sname, bind, styp, shndx = syms[si]
                tgt = None
                if styp == STT_SECTION:
                    ts = secs[shndx]
                    if ts[2] & SHF_MERGE:
                        k = (o, shndx)
                        if k not in pool:
                            # The pool also holds the object's gcda path
                            # (absolute, the tree's): hash it tree-free.
                            pool[k] = hashlib.sha256(GCDA.sub(b"@GCDA\0", ts[3])).hexdigest()
                        desc = "pool:%s:%s" % (ts[0], pool[k])
                    else:
                        desc = "sec:" + ts[0]
                        tgt = (o, shndx)
                elif 0 < shndx < 0xFF00:
                    desc = "sym:" + sname
                    tgt = (o, shndx)
                else:
                    desc = "sym:" + sname
                    tgt = gdef.get(sname)
                h.update(("%d|%d|%d|%s\n" % (off, rtyp, add, desc)).encode())
                if tgt is not None:
                    tsec = objs[tgt[0]][0][tgt[1]]
                    if tsec[2] & SHF_ALLOC and not tsec[2] & SHF_EXECINSTR:
                        out.add(tgt)
            local[(o, i)] = h.hexdigest()
            edges[(o, i)] = out
    table = {}
    for o, (secs, _s, _r) in objs.items():
        groups = {}
        for i, s in enumerate(secs):
            if s[2] & SHF_EXECINSTR and s[2] & SHF_ALLOC:
                f = base_fn(s[0])
                # gcov's constructor and destructor (_sub_I_00100_0,
                # _sub_D_00100_1) point at the object's gcov_info, which
                # carries a per-build stamp; no run executes them as port code.
                if f and not f.startswith(("_sub_I_", "_sub_D_")):
                    groups.setdefault(f, []).append((o, i))
        for f, nodes in groups.items():
            seen = set(nodes)
            stack = list(nodes)
            while stack:
                for t in edges.get(stack.pop(), ()):
                    if t not in seen:
                        seen.add(t)
                        stack.append(t)
            h = hashlib.sha256()
            for n in sorted(seen):
                h.update(("%s|%s|%s\n" % (n[0], objs[n[0]][0][n[1]][0], local.get(n, "?"))).encode())
            table[(o, f)] = h.hexdigest()
    return table


def main():
    if sys.argv[1] == "table":
        t = build(sys.argv[2])
        with open(sys.argv[3] + ".tmp", "w") as f:
            for (o, fn), h in sorted(t.items()):
                f.write("%s\t%s\t%s\n" % (o, fn, h))
        os.replace(sys.argv[3] + ".tmp", sys.argv[3])
    else:
        sys.exit("unknown command " + sys.argv[1])


if __name__ == "__main__":
    main()
