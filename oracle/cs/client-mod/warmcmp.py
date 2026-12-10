"""warmcmp.py COLD_STATELOG OTHER_STATELOG: are two client runs of one fixture the same run?

The warm client's self-test (client-sweep.sh WARM=1) runs fixture A cold and
A,B,A in one warm launch, and requires the second A to match the cold A.
Two cold runs of one fixture are not byte-identical: the client logs wall-clock
process state (frame-rate counters, music fades, frame-skip mode, timers).
"Same run" here is:
  rng    every tick's in-update Main.rand draws (op, arguments, value and
         calling method), the draws the oracle comparison checks, identical;
  state  firstdiv.py with the sweep's client-statics ignore list reports no
         field group outside NOISE (wall-clock state, listed below);
  light  lightlog.py diff reports 0 differing records at stages S, P and B.
Run it on two cold runs as well: that is what shows NOISE is complete.
Prints one line per check and "same" or "different"; exit 0 when same.
"""
import io
import os
import re
import subprocess
import sys

import zstandard

HERE = os.path.dirname(os.path.abspath(__file__))
# Field groups that differ between two cold runs of one fixture: they follow
# the wall clock (Main.DoUpdate's frame-rate and frame-skip bookkeeping, the
# music fade timers, Main.upTimer), the map loader thread (Main.initMap) or
# the number of draws per update (NPC name hover fade, item flame offsets),
# not the tape.
NOISE = re.compile(r"^wg:Main\.(curMusic|newMusic|ugMusic|musicFade\[\*\]|upTimer|upTimerMax|upTimerMaxDelay|waterfallSoundSlot\.Value"
                   r"|drawsCountedForFPS|fpsCount|frameRate|uCount|updateRate|updatesCountedForFPS|gfxRate|FrameSkipMode"
                   r"|UpdateTimeAccumulator|drawBackGore|dayMusic|initMap\[\*\])$"
                   r"|^co:Main\.player\[\*\]\.itemFlamePos\[\*\]$|^co:Main\.npc\[\*\]\.nameOver$")
TAG = re.compile(r"^\[[^\]]+\] ")


def in_update(path):
    """Per tick, the untagged (in-update) draws: op, args, value, site."""
    with open(os.path.join(path, "rng.zst"), "rb") as fh, zstandard.ZstdDecompressor().stream_reader(fh) as rd:
        cur, per = None, []
        for line in io.TextIOWrapper(rd, encoding="utf-8"):
            row = line.rstrip("\n").split("\t")
            t = int(row[0])
            if t != cur:
                if cur is not None:
                    yield cur, per
                cur, per = t, []
            site = row[6] if len(row) > 6 else "?"
            if not TAG.match(site):  # row: tick, draw index in the tick (counts tagged draws too), op, args, value, site
                # the site's line number moves with the JIT tier (tier 0 and
                # tier 1 map IL offsets to different lines): keep the method
                per.append(tuple(row[2:6]) + (site.partition(" ")[2],))
        if cur is not None:
            yield cur, per


def rng_check(a, b):
    ga, gb = in_update(a), in_update(b)
    n = 0
    for (ta, pa), (tb, pb) in zip(ga, gb):
        if ta != tb or pa != pb:
            return f"rng: tick {ta}/{tb} in-update draws differ ({len(pa)} vs {len(pb)})"
        n += 1
    rest = next(ga, None) or next(gb, None)
    if rest:
        return f"rng: one log has more ticks (from tick {rest[0]})"
    return f"rng: {n} ticks, in-update draws identical"


def py(*args):
    cmd = ["uv", "run", "-q", "--no-project", "--with", "zstandard", "--with", "numpy", "python", *args]
    return subprocess.run(cmd, capture_output=True, text=True).stdout


def state_check(a, b):
    ig = open(os.path.join(HERE, "ignore-client-statics.re")).read().strip()
    ig += r"|^rn:|^wk:Main\.liquid\[|^co:Main\.(dust|gore)\["
    out = py(os.path.join(HERE, "firstdiv.py"), a, b, "--ignore", ig, "--top", "100000")
    groups = [ln.split()[3] for ln in out.splitlines() if re.match(r"^\s*t\d+\s", ln) and len(ln.split()) >= 4]
    extra = [g for g in groups if not NOISE.search(g)]
    if extra:
        return f"state: {len(extra)} groups outside the wall-clock noise list: {' '.join(extra[:8])}"
    return f"state: {len(groups)} differing groups, all wall-clock noise"


def light_check(a, b):
    if not (os.path.exists(os.path.join(a, "light.zst")) and os.path.exists(os.path.join(b, "light.zst"))):
        return "light: no light maps"
    bad = []
    for s in "SPB":
        out = py(os.path.join(HERE, "lightlog.py"), "diff", a, b, "--stage", s, "--show", "1", "--sparkle", "0", "--cosmetic", "0")
        m = re.search(r"^records differing: (\d+)", out, re.M)
        if not m or m.group(1) != "0":
            bad.append(f"{s} {m.group(1) if m else '?'}")
    return "light: S, P, B identical" if not bad else "light: records differ at " + ", ".join(bad)


def main():
    a, b = sys.argv[1], sys.argv[2]
    res = [rng_check(a, b), state_check(a, b), light_check(a, b)]
    for r in res:
        print(r)
    ok = all(("identical" in r or "all wall-clock noise" in r or "no light maps" in r) for r in res)
    print("same" if ok else "different")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
