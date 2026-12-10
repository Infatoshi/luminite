"""light.zst reader (strip 0088 LuminiteLightLog).
  lightlog.py summary LOG            records per stage, areas, value ranges
  lightlog.py diff A B [--stage B] [--tol 0] [--show 5]
                                     per record pair: differing cells, max |d|, first cells
  lightlog.py cell LOG TICK X Y [--stage B]
LOG is a statelog dir or a light.zst path."""
import argparse, io, os, struct, sys
import numpy as np, zstandard

def records(path):
    if os.path.isdir(path):
        path = os.path.join(path, "light.zst")
    with open(path, "rb") as fh:
        rd = zstandard.ZstdDecompressor().stream_reader(fh)
        buf = io.BufferedReader(rd, 1 << 20)
        while True:
            h = buf.read(5)
            if len(h) < 5:
                return
            stage = chr(h[0]); tick = struct.unpack("<i", h[1:5])[0]
            if stage == "P":
                n = struct.unpack("<i", buf.read(4))[0]
                a = np.frombuffer(buf.read(20 * n), dtype=np.dtype([("x", "<i4"), ("y", "<i4"), ("c", "<f4", 3)]))
                yield dict(stage=stage, tick=tick, lights=a)
                continue
            x, y, w, hh = struct.unpack("<4i", buf.read(16))
            n = w * hh
            col = np.frombuffer(buf.read(12 * n), dtype="<f4").reshape(w, hh, 3)
            mask = None
            if stage == "S":
                mask = np.frombuffer(buf.read(n), dtype="u1").reshape(w, hh)
            yield dict(stage=stage, tick=tick, x=x, y=y, w=w, h=hh, col=col, mask=mask)

def summary(a):
    cnt = {}
    for r in records(a.log):
        cnt[r["stage"]] = cnt.get(r["stage"], 0) + 1
        if cnt[r["stage"]] <= a.show:
            if r["stage"] == "P":
                print(f"P tick {r['tick']}: {len(r['lights'])} lights")
            else:
                print(f"{r['stage']} tick {r['tick']}: area {r['x']},{r['y']} {r['w']}x{r['h']} max {r['col'].max():.4f} nonzero {(r['col'].max(axis=2) > 0).sum()}")
    print("records", cnt)

# Known tolerance (DEVLOG 2026-10-08): TileLightScanner.cs:2264 sets the blue
# channel of deep surface water (liquid >= 200, water style 13 / liquidAlpha[13])
# to sky_b * 0.175 * (1 + Main.rand.NextFloat() * 0.13) * liquidAlpha[13]. The
# real client draws that NextFloat from the cosmetic stream its whole draw and UI
# share, the oracle from its own draw step, so the values differ. Scoped to that
# site: red and green identical everywhere and every blue difference within the
# term's range sky_b * 0.175 * 0.13 <= 0.02275 (blur only shrinks it).
COSMETIC_BLUE_MAX = 0.175 * 0.13 + 1e-6

def cosmetic_only(pa, pb):
    if not np.array_equal(pa[..., 0], pb[..., 0]) or not np.array_equal(pa[..., 1], pb[..., 1]):
        return False
    return float(np.abs(pa[..., 2] - pb[..., 2]).max()) <= COSMETIC_BLUE_MAX

# Known tolerance (DEVLOG 2026-10-09): the waterfall sparkle. WaterfallManager.
# TrySparkling (WaterfallManager.cs 789-803) runs while drawing, where Main.rand
# is the draw (cosmetic) stream: Main.rand.Next(20000) < light/30 spawns dust 43
# (Dust.NewDust ... 43, alpha 254, white, 0.5), which then lights itself
# (Dust.cs 1261-1295: Lighting.AddLight at the dust tile). In the real client
# that stream also feeds the whole draw and UI, so sparkles appear at other
# ticks and tiles than in the oracle (strip 0109 rolls them on its own draw
# step). Scope: a P record may differ only by lights within one tile of a dust
# 43 in either log in the ticks that record covers, when the two logs' dust 43
# sets there differ (the timing);
# a B record may differ only in cells within the blur reach of those lights
# (L1 distance <= log(0.0185 / v) / log(0.91), v the light's largest channel:
# BlurLine stops below 0.0185 and air decays by 0.91 per tile). Everything else
# stays exact. Needs the state logs next to the light logs (statelog dirs).
def _dust43_windows(statedir, ticks):
    """tick -> (set of (x, y) tiles, set of (tick, x, y, scale, alpha)) of active
    dust 43 at the ends of ticks t-5..t
    (a P record logged before tick t holds the lights added in ticks t-4..t-1,
    each by a dust that existed at the end of the tick before)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import statelog as sl
    want = {}
    for t in ticks:
        for k in range(t - 5, t + 1):
            want.setdefault(k, []).append(t)
    out = {t: set() for t in ticks}
    sig = {t: set() for t in ticks}
    if not want:
        return out
    last = max(want)
    st = {}
    for tk in sl.Reader(statedir).ticks():
        for key, flags, n, body in tk["entries"]:
            if key.startswith("co:Main.dust["):
                st[key] = sl.apply(st.get(key), flags, n, body)
        t = tk["tick"]
        if t in want:
            tiles = set()
            sigs = set()
            for v in st.values():
                d = sl.decode(v)
                if isinstance(d, dict) and d.get("active") and d.get("type") == 43:
                    pos = d.get("position")
                    tile = (int(pos[1] / 16.0), int(pos[2] / 16.0))
                    tiles.add(tile)
                    sigs.add((t,) + tile + (round(float(d.get("scale", 0.0)), 4), d.get("alpha")))
            for rt in want[t]:
                out[rt] |= tiles
                sig[rt] |= sigs
        if t >= last:
            break
    return out, sig

def _lights(r):
    l = r["lights"][np.any(r["lights"]["c"] != 0, axis=1)]
    from collections import Counter
    return Counter((int(x["x"]), int(x["y"]), tuple(float(c) for c in x["c"])) for x in l)

def sparkle_sources(a_dir, b_dir):
    """tick -> list of (x, y, v) sparkle lights that explain that tick's P
    difference, or None when the P records are equal or the difference is not
    explained by sparkle timing."""
    pa = {r["tick"]: r for r in records(a_dir) if r["stage"] == "P"}
    pb = {r["tick"]: r for r in records(b_dir) if r["stage"] == "P"}
    diffs = {}
    for t in pa:
        if t not in pb:
            continue
        ca, cb = _lights(pa[t]), _lights(pb[t])
        if ca != cb:
            diffs[t] = list(((ca - cb) + (cb - ca)).elements())
    if not diffs:
        return {}
    sa, ga = _dust43_windows(a_dir, sorted(diffs))
    sb, gb = _dust43_windows(b_dir, sorted(diffs))
    out = {}
    for t, lights in diffs.items():
        # Timing: the two logs' sparkles differ in the window (by tile, or by
        # age at the same tile: scale and alpha); each differing light sits at
        # a sparkle tile of either log.
        near = sa[t] | sb[t]
        ok = ga[t] != gb[t] and all(any(abs(x - dx) <= 1 and abs(y - dy) <= 1 for dx, dy in near)
                                    for x, y, _ in lights)
        out[t] = [(x, y, max(c)) for x, y, c in lights] if ok else None
    return out

def sparkle_explains(p, q, sources):
    """B record pair: every differing cell within blur reach of a source."""
    if not sources:
        return False
    d = np.abs(p["col"] - q["col"]).max(axis=2)
    idx = np.argwhere(d > 0)
    import math
    reach = [(x, y, math.log(0.0185 / v) / math.log(0.91) if v > 0.0185 else 0.0) for x, y, v in sources]
    for i, j in idx:
        cx, cy = p["x"] + int(i), p["y"] + int(j)
        if not any(abs(cx - x) + abs(cy - y) <= r for x, y, r in reach):
            return False
    return True

def diff(a):
    ra = [r for r in records(a.a) if r["stage"] == a.stage]
    rb = [r for r in records(a.b) if r["stage"] == a.stage]
    print(f"{len(ra)} vs {len(rb)} {a.stage} records")
    shown = 0
    bad = 0
    cos = 0
    spk = 0
    srcs = {}
    if a.sparkle and os.path.isdir(a.a) and os.path.isdir(a.b) \
            and os.path.exists(os.path.join(a.a, "state.zst")) and os.path.exists(os.path.join(a.b, "state.zst")):
        srcs = sparkle_sources(a.a, a.b)
    for p, q in zip(ra, rb):
        if p["tick"] != q["tick"] or (p.get("x"), p.get("y"), p.get("w"), p.get("h")) != (q.get("x"), q.get("y"), q.get("w"), q.get("h")):
            print(f"header differs: A tick {p['tick']} {p.get('x')},{p.get('y')} {p.get('w')}x{p.get('h')} vs B tick {q['tick']} {q.get('x')},{q.get('y')} {q.get('w')}x{q.get('h')}")
            bad += 1
            if bad > 3: return
            continue
        if a.stage == "P":
            lp = p["lights"][np.any(p["lights"]["c"] != 0, axis=1)]
            lq = q["lights"][np.any(q["lights"]["c"] != 0, axis=1)]
            p = dict(p, lights=lp); q = dict(q, lights=lq)
            if len(p["lights"]) != len(q["lights"]) or not np.array_equal(np.sort(p["lights"], order=["x", "y"]), np.sort(q["lights"], order=["x", "y"])):
                if srcs.get(p["tick"]):
                    spk += 1
                    continue
                print(f"P tick {p['tick']}: {len(p['lights'])} vs {len(q['lights'])} lights")
                bad += 1
            continue
        d = np.abs(p["col"] - q["col"]).max(axis=2)
        idx = np.argwhere(d > a.tol)
        if len(idx) and a.cosmetic and cosmetic_only(p["col"], q["col"]):
            cos += 1
            continue
        if len(idx) and sparkle_explains(p, q, srcs.get(p["tick"])):
            spk += 1
            continue
        if len(idx):
            bad += 1
            if shown < a.show:
                shown += 1
                i, j = idx[0]
                print(f"{a.stage} tick {p['tick']}: {len(idx)} cells differ, max {d.max():.6g}; first tile ({p['x']+i},{p['y']+j}) A {p['col'][i,j]} B {q['col'][i,j]}")
                if a.stage == "S" and not np.array_equal(p["mask"], q["mask"]):
                    print(f"   mask differs at {int((p['mask'] != q['mask']).sum())} cells")
    print("records differing:", bad)
    if spk:
        print(f"waterfall-sparkle light tolerance: {spk} records (WaterfallManager.cs 789-803 dust 43 on the draw stream)")
    if cos:
        print(f"cosmetic-stream light tolerance: {cos} records (TileLightScanner.cs:2264 surface-water Main.rand, blue only, |d| <= {COSMETIC_BLUE_MAX:.5f})")

def cell(a):
    for r in records(a.log):
        if r["stage"] == a.stage and r["tick"] == a.tick:
            i, j = a.x - r["x"], a.y - r["y"]
            print(r["col"][i, j], None if r["mask"] is None else r["mask"][i, j])

ap = argparse.ArgumentParser()
sub = ap.add_subparsers(dest="cmd", required=True)
p = sub.add_parser("summary"); p.add_argument("log"); p.add_argument("--show", type=int, default=5)
p = sub.add_parser("diff"); p.add_argument("a"); p.add_argument("b"); p.add_argument("--stage", default="B"); p.add_argument("--tol", type=float, default=0.0); p.add_argument("--show", type=int, default=5); p.add_argument("--sparkle", type=int, default=1, help="1: count waterfall-sparkle dust 43 light timing as a tolerance (needs state.zst)"); p.add_argument("--cosmetic", type=int, default=1, help="1: count the TileLightScanner.cs:2264 cosmetic-stream blue term as a tolerance, not a diff")
p = sub.add_parser("cell"); p.add_argument("log"); p.add_argument("tick", type=int); p.add_argument("x", type=int); p.add_argument("y", type=int); p.add_argument("--stage", default="B")
a = ap.parse_args()
{"summary": summary, "diff": diff, "cell": cell}[a.cmd](a)
