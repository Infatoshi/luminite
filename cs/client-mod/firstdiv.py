#!/usr/bin/env python3
"""firstdiv.py A B [--ignore RE] [--track RE] [--top N] [--until T]
Field-level first divergence between two LSL1 state logs (A = oracle).
For every flattened field that ever differs: first tick, ticks differing,
and the A/B values at the first tick. --track RE prints the matching
fields of both logs at every tick where they differ (e.g. player position).
Keys are compared every tick both logs have re-encoded or carry them."""
import argparse, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import statelog as sl

ap = argparse.ArgumentParser()
ap.add_argument("a"); ap.add_argument("b")
ap.add_argument("--ignore"); ap.add_argument("--track")
ap.add_argument("--top", type=int, default=80); ap.add_argument("--until", type=int, default=10**9)
x = ap.parse_args()
ign = re.compile(x.ignore) if x.ignore else None
trk = re.compile(x.track) if x.track else None
ra, rb = sl.Reader(x.a), sl.Reader(x.b)
sa, sb, ca, cb = {}, {}, {}, {}
first, count, val = {}, {}, {}
chunk_first = {}
memo = {}
def flat(raw, key):
    out = {}
    if raw is None: return out
    try:
        sl.flatten(sl.decode(raw), key, out)
    except Exception as e:
        out[key] = f"<undecodable {e}>"
    return out
# Sound-handle exception (fail-closed: an explicit list, not a key regex).
# These Old One's Army NPCs keep a looping sound's SoundEngine SlotId in a
# localAI slot as a float (SlotId.ToFloat), as do the projectiles in
# PROJ_SOUND_SLOTS. The real client has audio and the
# oracle none, so the handles differ; nothing else reads them. Skipped only
# for these (type, localAI index) pairs, and only when both values look like
# a SlotId float (nonzero, magnitude below 1e-30: a small packed integer).
SOUND_SLOTS = {
    (549, 3),               # Eternia Crystal portal, NPC.cs 31936 / 31974
    (551, 2),               # Betsy, AI_110 NPC.cs 46670
    (572, 0), (572, 1),     # kobolds, AI_107 NPC.cs 47641-47667
    (573, 0), (573, 1),
    (568, 1), (569, 1),     # wither beasts, AI_107 NPC.cs 47735
    (558, 1), (558, 2),     # wyverns, AI_108 NPC.cs 49641 / 49643
    (559, 1), (559, 2),
    (560, 1), (560, 2),
    (574, 1), (574, 2),     # kobold gliders, AI_108 NPC.cs 49646 / 49665
    (575, 1), (575, 2),
}
# Projectiles that keep a tracked sound's SlotId in localAI the same way.
PROJ_SOUND_SLOTS = {
    (706, 0),               # Phantom Phoenix shot, AI_001 Projectile.cs 39670-39687
    (1020, 2),              # Jim's Drone, AI_195_JimsDrone Projectile.cs 28882-28885
}
NPC_LOCALAI = re.compile(r"^(co:Main\.(npc|projectile)\[\d+\])\.localAI\[(\d)\]$")
def slot_float(v):
    return isinstance(v, float) and v != 0.0 and abs(v) < 1e-30
def sound_slot(k, f, fa, fb):
    m = NPC_LOCALAI.match(f)
    if m is None or m.group(1) != k:
        return False
    ta, tb = fa.get(k + ".type"), fb.get(k + ".type")
    slots = SOUND_SLOTS if m.group(2) == "npc" else PROJ_SOUND_SLOTS
    return (ta == tb and (ta, int(m.group(3))) in slots
            and slot_float(fa.get(f)) and slot_float(fb.get(f)))

# Draw-time projectile alpha (type-aware, fail-closed): Projectile.GetAlpha
# writes alpha while drawing for types 575, 596 and 659 once timeLeft < 30
# (Projectile.cs 57859-57863: alpha = (int)(255 - 255 * timeLeft / 30)); the
# tick reads their alpha only while timeLeft > 30 (Projectile.cs ~25838). The
# real client draws, the oracle does not. Skipped only for those types, only
# the alpha field, and only when timeLeft < 30 in both logs.
PROJ_KEY = re.compile(r"^co:Main\.projectile\[\d+\]$")
def draw_alpha(k, f, fa, fb):
    if f != k + ".alpha" or PROJ_KEY.match(k) is None:
        return False
    ta, tb = fa.get(k + ".type"), fb.get(k + ".type")
    la, lb = fa.get(k + ".timeLeft"), fb.get(k + ".timeLeft")
    return (ta == tb and ta in (575, 596, 659) and isinstance(la, int) and isinstance(lb, int)
            and la < 30 and lb < 30)

for ta, tb in zip(ra.ticks(), rb.ticks()):
    t = ta["tick"]
    if t > x.until: break
    touched = set()
    for st, tk in ((sa, ta), (sb, tb)):
        for key, flags, n, body in tk["entries"]:
            st[key] = sl.apply(st.get(key), flags, n, body); touched.add(key)
    tch = set()
    for cs, tk in ((ca, ta), (cb, tb)):
        for c, flags, n, body in tk["chunks"]:
            cs[c] = sl.apply(cs.get(c), flags, n, body); tch.add(c)
    for c in tch:
        if ca.get(c) != cb.get(c) and c not in chunk_first: chunk_first[c] = t
    for k in touched:
        if ign and ign.search(k): continue
        ra_, rb_ = sa.get(k), sb.get(k)
        if ra_ == rb_: continue
        m = memo.get(k)
        if m is not None and m[0] is ra_ and m[1] is rb_ and not trk:
            # Same raw pair as the last comparison: same differing fields.
            for f in m[2]:
                count[f] = count.get(f, 0) + 1
            continue
        fa, fb = flat(ra_, k), flat(rb_, k)
        diff_fields = []
        memo[k] = (ra_, rb_, diff_fields)
        for f in set(fa) | set(fb):
            va, vb = fa.get(f, "(absent)"), fb.get(f, "(absent)")
            if va == vb: continue
            if ign and ign.search(f): continue
            if sound_slot(k, f, fa, fb): continue
            if draw_alpha(k, f, fa, fb): continue
            diff_fields.append(f)
            count[f] = count.get(f, 0) + 1
            if f not in first:
                first[f] = t; val[f] = (va, vb)
            if trk and trk.search(f):
                print(f"track t{t} {f}: {sl.fmt(va) if va!='(absent)' else va} -> {sl.fmt(vb) if vb!='(absent)' else vb}")
groups = {}
for f in first:
    g = re.sub(r"\[\d+\]", "[*]", f)
    groups.setdefault(g, []).append(f)
print(f"\n{len(first)} fields differ in {len(groups)} groups ([n] -> [*]); first {x.top} groups by first tick:")
s = lambda v: v if isinstance(v, str) and v.startswith("(") else sl.fmt(v)
order = sorted(groups, key=lambda g: (min(first[f] for f in groups[g]), g))
for g in order[:x.top]:
    fs = groups[g]; f = min(fs, key=lambda f: (first[f], f)); va, vb = val[f]
    print(f"  t{first[f]:<5d} ticks={max(count[q] for q in fs):<5d} fields={len(fs):<5d} {g}  e.g. {f}: {s(va)[:50]} -> {s(vb)[:50]}")
if chunk_first:
    print("tile chunks first differing:", ", ".join(f"{c}@t{t}" for c, t in sorted(chunk_first.items(), key=lambda kv: kv[1])[:20]), f"({len(chunk_first)} chunks)")
