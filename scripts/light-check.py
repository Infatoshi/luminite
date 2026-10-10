#!/usr/bin/env python3
"""light-check.py ORACLE_STATELOG REPLAY_STATELOG: the light-map gate, streamed.

The replay logs at the oracle's light_log level, so equal light maps give
byte-identical decompressed light.zst. Both streams are compared in 1 MB
blocks (no record lists in memory); only on a byte difference are the
records walked in lockstep (cs/client-mod/lightlog.py's decoder) to the first
record that differs in value (S scan with its mask, P per-frame lights as a
multiset, B blurred map; no tolerances). Prints "LIGHT equal (N bytes)" or
"FAIL tick=T light STAGE: ..." and exits 0 or 1.
"""
import collections
import os
import sys

import numpy as np
import zstandard

HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, "..", "cs", "client-mod", "lightlog.py")).read().split("def summary")[0])


def stream(path):
    with open(os.path.join(path, "light.zst"), "rb") as fh:
        rd = zstandard.ZstdDecompressor().stream_reader(fh)
        while True:
            b = rd.read(1 << 20)
            if not b:
                return
            yield b


def bytes_equal(a, b):
    ga, gb = stream(a), stream(b)
    ba = bb = b""
    n = 0
    while True:
        if not ba:
            ba = next(ga, b"")
        if not bb:
            bb = next(gb, b"")
        if not ba and not bb:
            return True, n
        if not ba or not bb:
            return False, n
        k = min(len(ba), len(bb))
        if ba[:k] != bb[:k]:
            return False, n
        n += k
        ba, bb = ba[k:], bb[k:]


def first_diff(a, b):
    ra, rb = records(a), records(b)
    for p in ra:
        q = next(rb, None)
        if q is None:
            return f"FAIL tick={p['tick']} light {p['stage']}: the replay's light log ends here"
        hp = (p["stage"], p["tick"], p.get("x"), p.get("y"), p.get("w"), p.get("h"))
        hq = (q["stage"], q["tick"], q.get("x"), q.get("y"), q.get("w"), q.get("h"))
        if hp != hq:
            return f"FAIL tick={p['tick']} light {p['stage']}: record header {hp} vs {hq}"
        if p["stage"] == "P":
            ka = collections.Counter((int(l["x"]), int(l["y"]), tuple(l["c"])) for l in p["lights"] if np.any(l["c"] != 0))
            kb = collections.Counter((int(l["x"]), int(l["y"]), tuple(l["c"])) for l in q["lights"] if np.any(l["c"] != 0))
            if ka != kb:
                return f"FAIL tick={p['tick']} light P: {sum(ka.values())} vs {sum(kb.values())} lights"
            continue
        d = np.argwhere(np.abs(p["col"] - q["col"]).max(axis=2) > 0)
        if len(d):
            x, y = d[0]
            return (f"FAIL tick={p['tick']} light {p['stage']}: {len(d)} cells differ; first tile "
                    f"({p['x'] + x},{p['y'] + y}) {p['col'][x, y]} vs {q['col'][x, y]}")
        if p["stage"] == "S" and not np.array_equal(p["mask"], q["mask"]):
            return f"FAIL tick={p['tick']} light S: mask differs"
    if next(rb, None) is not None:
        return "FAIL tick=0 light: the replay's light log has extra records"
    return None


def main():
    a, b = sys.argv[1], sys.argv[2]
    for d in (a, b):
        if not os.path.exists(os.path.join(d, "light.zst")):
            print(f"FAIL tick=0 light: no light.zst in {d}")
            return 1
    try:
        eq, n = bytes_equal(a, b)
        if eq:
            print(f"LIGHT equal ({n} bytes)")
            return 0
        msg = first_diff(a, b)
    except Exception as e:  # truncated or unreadable log: fail closed
        print(f"FAIL tick=0 light: light log unreadable: {type(e).__name__}: {str(e)[:100]}")
        return 1
    if msg is None:
        print(f"LIGHT equal (bytes differ only in float encoding)")
        return 0
    print(msg)
    return 1


if __name__ == "__main__":
    sys.exit(main())
