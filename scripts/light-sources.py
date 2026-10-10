#!/usr/bin/env python3
"""light-sources.py ORACLE_STATELOG PORT_STATELOG: which AddLight sites the port misses.

ORACLE_STATELOG comes from an oracle replay with light_log = 3 (light.zst
plus light-src.zst: one line per Lighting.AddLight, "tick x y r g b site");
PORT_STATELOG from a port replay with light_log = 2. For every P record
(per-frame lights) the oracle lights the port lacks are matched to their
source sites; prints the first tick with a P difference (tick, missing,
extra) and the missing-light sites by count. scripts/light-sources.sh runs
both replays.
"""
import collections
import io
import os
import sys

import numpy as np
import zstandard

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "..", "cs", "client-mod", "lightlog.py")).read()
exec(src.split("def summary")[0])  # records(): lightlog.py's decoder


def main():
    O, P = sys.argv[1], sys.argv[2]
    po = {r["tick"]: r for r in records(O) if r["stage"] == "P"}
    pp = {r["tick"]: r for r in records(P) if r["stage"] == "P"}

    def key(x, y, c):
        return (int(x), int(y), tuple(np.round(np.asarray(c, dtype=np.float32), 5)))

    srcs = collections.defaultdict(list)
    with open(os.path.join(O, "light-src.zst"), "rb") as fh:
        for line in io.TextIOWrapper(zstandard.ZstdDecompressor().stream_reader(fh)):
            f = line.rstrip("\n").split("\t")
            srcs[int(f[0])].append(f)
    sites = collections.Counter()
    first = None
    for t in sorted(po):
        if t not in pp:
            continue
        a = collections.Counter(key(l["x"], l["y"], l["c"]) for l in po[t]["lights"] if np.any(l["c"] != 0))
        b = collections.Counter(key(l["x"], l["y"], l["c"]) for l in pp[t]["lights"] if np.any(l["c"] != 0))
        miss, extra = a - b, b - a
        if miss or extra:
            for f in srcs.get(t, []):
                if key(f[1], f[2], [float(f[3]), float(f[4]), float(f[5])]) in miss:
                    sites[f[6]] += 1
            if first is None:
                first = (t, sum(miss.values()), sum(extra.values()))
    print("first P diff (tick, missing, extra):", first, "missing-light sites:", sites.most_common(8))


if __name__ == "__main__":
    main()
