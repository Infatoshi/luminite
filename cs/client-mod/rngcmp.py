#!/usr/bin/env python3
"""rngcmp.py ORACLE_STATELOG CLIENT_STATELOG [--ticks N] [--show K]
Client-vs-oracle Main.rand comparison by phase. The client trace tags every
draw outside DoUpdateInWorld's player-to-world part with [pre]/[ent]/[draw]
(and [tag tN] off the main thread). Prints, per tick: oracle draws, client
in-update draws, client-only draws by tag; the first tick where the
in-update op/arg/site sequence differs from the oracle's (values ignored),
with context; and the client-only consumers ranked by count."""
import argparse, io, os, re, sys
from collections import Counter, defaultdict
import zstandard

def lines(path):
    if os.path.isdir(path):
        path = os.path.join(path, "rng.zst")
    with open(path, "rb") as fh, zstandard.ZstdDecompressor().stream_reader(fh) as rd:
        for line in io.TextIOWrapper(rd, encoding="utf-8"):
            yield line.rstrip("\n").split("\t")

TAG = re.compile(r"^\[([^\]]+?)( t\d+)?\] ")

def site_of(s):  # 'Player.cs:19439 Player.X' -> 'Player.X:19439'
    head, _, meth = s.partition(" ")
    return f"{meth}:{head.rsplit(':',1)[-1]}" if ":" in head else s

def load(path, client, maxtick):
    per = defaultdict(list); extra = defaultdict(Counter)
    for row in lines(path):
        t = int(row[0])
        if t > maxtick: break
        site = row[6] if len(row) > 6 else "?"
        tag = None
        m = TAG.match(site)
        if m:
            tag = m.group(1) + (" thread" if m.group(2) else "")
            site = site[m.end():]
        if not client and SKIP and SKIP.search(site):
            continue
        if client and tag:
            extra[t][(tag, site_of(site))] += 1
        else:
            per[t].append((row[2], row[3], row[4], site_of(site), row[5]))
    return per, extra

ap = argparse.ArgumentParser()
ap.add_argument("oracle"); ap.add_argument("client")
ap.add_argument("--ticks", type=int, default=10**9)
ap.add_argument("--show", type=int, default=12)
ap.add_argument("--oracle-skip", help="regex of oracle sites that are client pre-update work (e.g. emulated UpdateWeather)")
a = ap.parse_args()
SKIP = re.compile(a.oracle_skip) if a.oracle_skip else None
o, _ = load(a.oracle, False, a.ticks)
c, extra = load(a.client, True, a.ticks)
ticks = sorted(set(o) | set(c))
first_seq = first_val = None
print("tick  oracle  client_upd  client_only(by tag)")
for t in ticks:
    ex = Counter()
    for (tag, _), n in extra[t].items(): ex[tag] += n
    if t <= 8 or t % 64 == 0:
        print(f"{t:4d} {len(o[t]):7d} {len(c[t]):11d}  " + " ".join(f"{k}={v}" for k, v in sorted(ex.items())))
    if first_seq is None:
        A = [x[:3] for x in o[t]]; B = [x[:3] for x in c[t]]
        if A != B:
            i = next((k for k in range(min(len(A), len(B))) if A[k] != B[k]), min(len(A), len(B)))
            first_seq = (t, i)
    V = lambda x: x[:3] + x[4:]   # op, a, b, result (site labels move with JIT inlining)
    if first_val is None and [V(x) for x in o[t]] != [V(x) for x in c[t]]:
        i = next((k for k in range(min(len(o[t]), len(c[t]))) if V(o[t][k]) != V(c[t][k])), min(len(o[t]), len(c[t])))
        first_val = (t, i)
for name, fv in (("first in-update difference in op/args/result (site labels ignored)", first_val), ("first in-update op/args difference (values and site labels ignored)", first_seq)):
    if fv is None:
        print(f"{name}: none"); continue
    t, i = fv
    print(f"{name}: tick {t} call {i}")
    lo = max(0, i - 3)
    print("   oracle:"); [print("     ", k, *o[t][k]) for k in range(lo, min(len(o[t]), i + 4))]
    print("   client:"); [print("     ", k, *c[t][k]) for k in range(lo, min(len(c[t]), i + 4))]
tot = Counter()
for t in extra:
    for k, n in extra[t].items(): tot[k] += n
print(f"client-only draws total {sum(tot.values())} over {len(ticks)} ticks; top consumers:")
for (tag, site), n in tot.most_common(a.show):
    print(f"  {n:7d}  [{tag}] {site}")
