"""summarize.py RUN_DIR [RUN_DIR ...]: learning curve and real-tick result per run.

Reads out/arena/runs/<run>/train.log (PufferLib's dashboard, printed every
update) and real_eval.json (the last checkpoint on the real CPU tick), and
prints one JSON object per run: args, curve [(steps, sps, score, perf,
kill_share, spawns, err_rate)], final values, real-tick result.
"""
import json
import os
import re
import sys

UNIT = {"K": 1e3, "M": 1e6, "B": 1e9, "G": 1e9}
PAIR = re.compile(r"([A-Za-z_]+)\s+(-?[0-9.]+)([KMBG]?)(?=\s)")


def num(v, u):
    return float(v) * UNIT.get(u, 1.0)


def parse_log(path):
    curve = []
    cur = {}
    for line in open(path, errors="replace"):
        line = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", line)
        if "PufferLib" in line and cur:
            if "Steps" in cur:
                curve.append(cur)
            cur = {}
        for k, v, u in PAIR.findall(line.replace("│", " ") + " "):
            if k in ("Steps", "SPS", "score", "perf", "kill_share", "spawns", "err_rate",
                     "episode_return", "episode_length", "hits", "gel", "Epoch"):
                cur[k] = num(v, u)
    if cur.get("Steps"):
        curve.append(cur)
    # The dashboard repeats; keep one point per distinct step count.
    out = []
    seen = set()
    for c in curve:
        if c["Steps"] in seen:
            continue
        seen.add(c["Steps"])
        out.append(c)
    return out


def main():
    for d in sys.argv[1:]:
        rec = {"run": os.path.basename(d.rstrip("/"))}
        try:
            rec["args"] = open(os.path.join(d, "args")).read().strip()
        except OSError:
            pass
        lp = os.path.join(d, "train.log")
        if os.path.exists(lp):
            rec["curve"] = parse_log(lp)
            if rec["curve"]:
                rec["final"] = rec["curve"][-1]
        rp = os.path.join(d, "real_eval.json")
        if os.path.exists(rp):
            try:
                rec["real"] = json.load(open(rp))
            except ValueError:
                rec["real"] = None
        print(json.dumps(rec))


if __name__ == "__main__":
    main()
