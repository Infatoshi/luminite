#!/usr/bin/env python3
"""Index every method in the decompiled game source: file, type, method,
first and last line. The reference tree is the live oracle source,
cs/tModLoader/src/tModLoader/Terraria (tModLoader 1.4.4.9 + cs/strip
0001-0078); the C port's RNG site numbers and the oracle's rng.zst sites are
lines in this tree. Output goes to out/ (derived from decompiled source;
regenerate, never commit).

    uv run --no-project python scripts/csharp_index.py [--root DIR] [--out FILE]
    rg -w AI_001_Slimes out/csharp/methods.tsv
"""

from __future__ import annotations

import argparse
import os
import re

DECL = re.compile(
    r"^\s*(?:\[[^\]]*\]\s*)*"
    r"(?:(?:public|private|protected|internal|static|virtual|override|abstract|sealed|extern|unsafe|new|async|partial|readonly)\s+)+"
    r"(?:[\w<>\[\],.?()\s]+?\s+)?(?P<name>[A-Za-z_]\w*)\s*(?:<[^>]*>)?\s*\(")
TYPE = re.compile(r"\b(?:class|struct|interface|record|enum)\s+(?P<name>[A-Za-z_]\w*)")
SKIP = {"if", "for", "foreach", "while", "switch", "using", "lock", "return", "catch", "new"}


def strip_noise(line: str, in_block: bool) -> tuple[str, bool]:
    """Remove comments, strings and chars so braces can be counted."""
    out = []
    i = 0
    n = len(line)
    while i < n:
        if in_block:
            j = line.find("*/", i)
            if j < 0:
                return "".join(out), True
            i = j + 2
            in_block = False
            continue
        c = line[i]
        if line.startswith("//", i):
            break
        if line.startswith("/*", i):
            in_block = True
            i += 2
            continue
        if c == '"' or c == "'":
            verbatim = c == '"' and i > 0 and line[i - 1] == "@"
            q = c
            i += 1
            while i < n:
                if not verbatim and line[i] == "\\":
                    i += 2
                    continue
                if line[i] == q:
                    if verbatim and i + 1 < n and line[i + 1] == q:
                        i += 2
                        continue
                    break
                i += 1
            i += 1
            out.append(" ")
            continue
        out.append(c)
        i += 1
    return "".join(out), in_block


def index_file(path: str, rel: str, rows: list):
    with open(path, encoding="utf-8", errors="replace") as fh:
        lines = fh.read().split("\n")
    depth = 0
    in_block = False
    types: list[tuple[str, int]] = []  # (name, depth at which its body opened)
    pending_type = None
    open_methods: list[tuple[str, str, int, int]] = []  # (type, name, start, body depth)
    pending_method = None
    for ln, raw in enumerate(lines, 1):
        code, in_block = strip_noise(raw, in_block)
        if not open_methods:
            m = TYPE.search(code)
            if m:
                pending_type = m.group("name")
            m = DECL.match(code)
            if m and m.group("name") not in SKIP and not code.rstrip().endswith(";"):
                tname = types[-1][0] if types else ""
                pending_method = (tname, m.group("name"), ln)
            if pending_method and "=>" in code and code.rstrip().endswith(";"):
                rows.append((rel, pending_method[0], pending_method[1], pending_method[2], ln))
                pending_method = None
        for ch in code:
            if ch == "{":
                depth += 1
                if pending_method is not None and not open_methods:
                    open_methods.append((*pending_method, depth))
                    pending_method = None
                elif pending_type is not None and not open_methods:
                    types.append((pending_type, depth))
                    pending_type = None
            elif ch == "}":
                if open_methods and depth == open_methods[-1][3]:
                    t, name, start, _ = open_methods.pop()
                    rows.append((rel, t, name, start, ln))
                if types and depth == types[-1][1]:
                    types.pop()
                depth -= 1
        if pending_method and code.rstrip().endswith(";") and "=>" not in code and "{" not in code:
            pending_method = None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default="cs/tModLoader/src/tModLoader/Terraria")
    ap.add_argument("--out", default="out/csharp/methods.tsv")
    a = ap.parse_args()
    rows: list = []
    for dirpath, dirnames, files in os.walk(a.root):
        dirnames[:] = sorted(d for d in dirnames if d not in ("bin", "obj"))
        for f in sorted(files):
            if f.endswith(".cs"):
                p = os.path.join(dirpath, f)
                index_file(p, os.path.relpath(p, a.root), rows)
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w") as fh:
        fh.write("file\ttype\tmethod\tstart\tend\tlines\n")
        for rel, t, name, s, e in rows:
            fh.write(f"{rel}\t{t}\t{name}\t{s}\t{e}\t{e - s + 1}\n")
    print(f"{len(rows)} methods -> {a.out}")


if __name__ == "__main__":
    main()
