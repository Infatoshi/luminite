#!/usr/bin/env python3
"""mutable-statics.py: list every mutable static variable in hellstone/src
(file scope and function-local) with its owning lane and status, as
docs/mutable-statics.tsv. A process that runs more than one sim, or reuses
a sim buffer (tick_accept --batch, tick_env, real_eval), shares these.

status:
  reset-at-load   named inside a *reset* function (run from tr_tick_sim_load)
  annotated       a comment on the declaration or its group says why it is
                  safe (scratch written before every read, build-once table,
                  lookup hint, process-wide by design, worldgen-only, ...)
  table           a k_-prefixed name table (build-once static data)
  function-local  a static inside a function, not otherwise marked
  open            none of the above: review it
keyed: sim-keyed when compared to or assigned from a sim pointer.

    python3 scripts/mutable-statics.py > docs/mutable-statics.tsv
"""
import os
import re
import sys

HS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "hellstone")
NOTE = re.compile(r"scratch|written before|rewritten|build[- ]once|built once|before every read|reset before|"
                  r"reset at the top|hint|worldgen[- ]only|read-only|debug|loader config|from static data|"
                  r"per-call|per call|not sim state|by design", re.I)


def lane(p):
    if "/tables/" in p:
        return "generated-tables"
    if p.startswith("src/player/"):
        return "player-full"
    if p.startswith("src/npc/ai_style_007"):
        return "critters"
    if p.startswith(("src/npc/", "src/projectile/")):
        return "npc-combat"
    if p.startswith(("src/world/", "src/worldgen/")):
        return "world"
    if re.search(r"src/tick/(client_|light|waterfall|ambient_wind|dust_update|client_skies)", p):
        return "client-world"
    return "harness2"


def main():
    srcs = {}
    for dp, _, fs in os.walk(os.path.join(HS, "src")):
        for f in fs:
            if f.endswith(".c"):
                p = os.path.join(dp, f)
                srcs[os.path.relpath(p, HS)] = open(p, errors="replace").read()
    reset = set()
    for p, s in srcs.items():
        for m in re.finditer(r"\n[^\n]*\b(\w*reset\w*)\s*\([^;{]*\)\s*\{", s):
            i, depth = m.end(), 1
            while i < len(s) and depth:
                depth += {"{": 1, "}": -1}.get(s[i], 0)
                i += 1
            reset.update((p, w) for w in re.findall(r"\b[A-Za-z_]\w*\b", s[m.end():i]))
    rows = []
    for p, s in sorted(srcs.items()):
        lines = s.split("\n")
        depth = 0
        for i, l in enumerate(lines, 1):
            t = l.strip()
            if t.startswith("static ") and not t.startswith("static inline"):
                decl = t.split("=")[0]
                if "(" in decl and not re.search(r"\(\s*\*", decl):
                    depth += l.count("{") - l.count("}")
                    continue
                isconst = "const" in decl and ("*" not in decl or re.search(r"\*\s*const", decl))
                m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\]\s*)*$", decl.rstrip(" ;"))
                if not isconst and m:
                    name = m.group(1)
                    j, ctx = i - 2, [l]
                    while j >= 0:
                        u = lines[j].strip()
                        if u.startswith(("static ", "/*", "*", "//")) or u.endswith("*/"):
                            ctx.append(u)
                            j -= 1
                        else:
                            break
                    if (p, name) in reset:
                        st = "reset-at-load"
                    elif NOTE.search(" ".join(ctx)):
                        st = "annotated"
                    elif name.startswith("k_"):
                        st = "table"
                    elif depth > 0:
                        st = "function-local"
                    else:
                        st = "open"
                    keyed = "sim-keyed" if re.search(r"\b%s\b\s*[!=]=\s*sim\b|\b%s\s*=\s*sim\s*;" % (re.escape(name), re.escape(name)), s) else "global"
                    rows.append((lane(p), "hellstone/" + p, i, "file" if depth == 0 else "function-local",
                                 name, keyed, st, t[:110]))
            depth += l.count("{") - l.count("}")
    out = sys.stdout
    out.write("# Mutable statics in hellstone/src (scripts/mutable-statics.py). Status open = needs review;\n")
    out.write("# the others are reset at sim load, annotated as safe, name tables, or function-local.\n")
    out.write("lane\tfile\tline\tscope\tname\tkeyed\tstatus\tdeclaration\n")
    for r in rows:
        out.write("\t".join(str(x) for x in r) + "\n")


if __name__ == "__main__":
    main()
