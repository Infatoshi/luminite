#!/usr/bin/env python3
"""light-audit.py: every light call in the oracle's simulation sources
(Lighting.AddLight, CastLight / SpreadLight delegates through Utils.PlotTile*
or DelegateMethods) against the port's citations. A site counts as ported when
a hellstone source cites its file and line (exactly or inside a cited range)
within 25 lines of a light call (tr_light_*). Prints the missing sites by file
and method; --tsv OUT writes every site with its status.

  light-audit.py TML_TERRARIA_DIR HELLSTONE_DIR [--tsv OUT]
"""
import os, re, sys, collections

WIN = int(os.environ.get("WIN", "25"))
FILES = ["Projectile.cs", "NPC.cs", "Mount.cs", "Gore.cs", "Player.cs"]
CALL = re.compile(r"Lighting\.AddLight\(|DelegateMethods\.(CastLight\w*|SpreadLight\w*)|\bCastLight\w*\(")
METH = re.compile(r"^\t(?:public|private|internal|protected)[^=;]*?\b(\w+)\s*\(")
CITE = re.compile(r"\b(Projectile|NPC|Mount|Gore|Player)\.cs[ :]+(\d+)(?:\s*[-–]\s*(\d+))?((?:\s*,\s*\d+(?:\s*-\s*\d+)?)*)")
LIGHT = re.compile(r"(?i)light\w*\(|\bDLIGHT|\bLT_|\bPL_(ADD|SPREAD)\(")


def oracle_sites(tdir):
    out = []
    for f in FILES:
        meth = "?"
        for n, line in enumerate(open(os.path.join(tdir, f), errors="replace"), 1):
            m = METH.match(line)
            if m:
                meth = m.group(1)
            if CALL.search(line) and not line.lstrip().startswith("//"):
                if re.search(r"\b(public|private|internal|protected)\b.*\bCastLight\w*\(", line):
                    continue
                out.append((f, n, meth, line.strip()))
    return out


def port_cites(hdir):
    cov = collections.defaultdict(list)  # file -> [(lo, hi, path)]
    for root, _, names in os.walk(os.path.join(hdir, "src")):
        for name in names:
            if not name.endswith((".c", ".h", ".inc")):
                continue
            p = os.path.join(root, name)
            lines = open(p, errors="replace").read().split("\n")
            lightlines = [i for i, l in enumerate(lines) if LIGHT.search(l.split("/*")[0].split("//")[0])
                          and not l.lstrip().startswith(("*", "/*", "//"))]
            if not lightlines:
                continue
            for i, l in enumerate(lines):
                for m in CITE.finditer(l):
                    if not any(abs(i - k) <= WIN for k in lightlines):
                        continue
                    f = m.group(1) + ".cs"
                    lo = int(m.group(2)); hi = int(m.group(3) or lo)
                    if hi < lo:
                        hi = lo
                    cov[f].append((lo, hi, p))
                    for extra in re.findall(r"(\d+)(?:\s*-\s*(\d+))?", m.group(4) or ""):
                        a = int(extra[0]); b = int(extra[1] or a)
                        cov[f].append((a, max(a, b), p))
    return cov


def main():
    tdir, hdir = sys.argv[1], sys.argv[2]
    tsv = sys.argv[sys.argv.index("--tsv") + 1] if "--tsv" in sys.argv else None
    sites = oracle_sites(tdir)
    cov = port_cites(hdir)
    rows = []
    for f, n, meth, text in sites:
        hit = next((p for lo, hi, p in cov.get(f, []) if lo <= n <= hi), None)
        rows.append((f, n, meth, "ported" if hit else "missing", os.path.relpath(hit, hdir) if hit else "", text))
    c = collections.Counter((r[0], r[3]) for r in rows)
    for f in FILES:
        print(f"{f}: {c[(f, 'ported')]} ported, {c[(f, 'missing')]} missing")
    print(f"total: {sum(1 for r in rows if r[3] == 'ported')} ported, {sum(1 for r in rows if r[3] == 'missing')} missing of {len(rows)}")
    if tsv:
        with open(tsv, "w") as fh:
            fh.write("file\tline\tmethod\tstatus\tport\tcode\n")
            for r in rows:
                fh.write("\t".join(str(x) for x in r) + "\n")


if __name__ == "__main__":
    main()
