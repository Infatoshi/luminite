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

def ticks_of(path, client, maxtick):
    """Stream (tick, in-update draws, client-only Counter) one tick at a time
    (the whole trace of a long run does not fit in memory)."""
    cur = None; per = []; extra = Counter()
    for row in lines(path):
        t = int(row[0])
        if t > maxtick:
            break
        if t != cur:
            if cur is not None:
                yield cur, per, extra
            cur, per, extra = t, [], Counter()
        site = row[6] if len(row) > 6 else "?"
        tag = None
        m = TAG.match(site)
        if m:
            tag = m.group(1) + (" thread" if m.group(2) else "")
            site = site[m.end():]
        if not client and SKIP and SKIP.search(site):
            continue
        if client and tag:
            extra[(tag, site_of(site))] += 1
        else:
            per.append((row[2], row[3], row[4], site_of(site), row[5]))
    if cur is not None:
        yield cur, per, extra

def merged(oracle, client, maxtick):
    """Both traces tick by tick, a missing tick as empty."""
    E = (None, [], Counter())
    io_, ic = ticks_of(oracle, False, maxtick), ticks_of(client, True, maxtick)
    a, b = next(io_, E), next(ic, E)
    while a[0] is not None or b[0] is not None:
        if b[0] is None or (a[0] is not None and a[0] < b[0]):
            yield a[0], a[1], [], Counter(); a = next(io_, E)
        elif a[0] is None or b[0] < a[0]:
            yield b[0], [], b[1], b[2]; b = next(ic, E)
        else:
            yield a[0], a[1], b[1], b[2]; a, b = next(io_, E), next(ic, E)

ap = argparse.ArgumentParser()
ap.add_argument("oracle"); ap.add_argument("client")
ap.add_argument("--ticks", type=int, default=10**9)
ap.add_argument("--show", type=int, default=12)
ap.add_argument("--oracle-skip", help="regex of oracle sites that are client pre-update work (e.g. emulated UpdateWeather)")
a = ap.parse_args()
SKIP = re.compile(a.oracle_skip) if a.oracle_skip else None
first_seq = first_val = None
ctx_seq = ctx_val = None
tot = Counter()
nticks = 0
print("tick  oracle  client_upd  client_only(by tag)")
V = lambda x: x[:3] + x[4:]   # op, a, b, result (site labels move with JIT inlining)
for t, ot, ct, ex_t in merged(a.oracle, a.client, a.ticks):
    nticks += 1
    tot.update(ex_t)
    ex = Counter()
    for (tag, _), n in ex_t.items(): ex[tag] += n
    if t <= 8 or t % 64 == 0:
        print(f"{t:4d} {len(ot):7d} {len(ct):11d}  " + " ".join(f"{k}={v}" for k, v in sorted(ex.items())))
    if first_seq is None:
        A = [x[:3] for x in ot]; B = [x[:3] for x in ct]
        if A != B:
            i = next((k for k in range(min(len(A), len(B))) if A[k] != B[k]), min(len(A), len(B)))
            first_seq = (t, i); ctx_seq = (ot, ct)
    if first_val is None and [V(x) for x in ot] != [V(x) for x in ct]:
        i = next((k for k in range(min(len(ot), len(ct))) if V(ot[k]) != V(ct[k])), min(len(ot), len(ct)))
        first_val = (t, i); ctx_val = (ot, ct)
for name, fv, ctx in (("first in-update difference in op/args/result (site labels ignored)", first_val, ctx_val), ("first in-update op/args difference (values and site labels ignored)", first_seq, ctx_seq)):
    if fv is None:
        print(f"{name}: none"); continue
    t, i = fv
    ot, ct = ctx
    print(f"{name}: tick {t} call {i}")
    lo = max(0, i - 3)
    print("   oracle:"); [print("     ", k, *ot[k]) for k in range(lo, min(len(ot), i + 4))]
    print("   client:"); [print("     ", k, *ct[k]) for k in range(lo, min(len(ct), i + 4))]
print(f"client-only draws total {sum(tot.values())} over {nticks} ticks; top consumers:")
for (tag, site), n in tot.most_common(a.show):
    print(f"  {n:7d}  [{tag}] {site}")
