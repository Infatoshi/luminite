"""bundle.py OUT.json: collect the night's results into one small JSON.

Run on Tetra from the repo root. Reads out/arena/runs/*/ (train.log curves,
args, real_eval_g0/g1.json summaries), out/arena/results/*.txt (parity
runs, GPU parity), out/arena/perf/ (env bench, L2 test, kernel split) and
sweep logs under the PufferLib tree, and writes OUT.json for the report.
"""
import csv
import datetime
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from summarize import parse_log  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "out", "arena")
PL = os.path.expanduser("~/dev/pufferlib-lum")


def real(path):
    try:
        return json.load(open(path))["summary"]
    except (OSError, ValueError, KeyError):
        return None


def runs():
    out = []
    for d in sorted(glob.glob(os.path.join(ROOT, "runs", "*"))):
        rec = {"run": os.path.basename(d)}
        try:
            rec["args"] = open(os.path.join(d, "args")).read().strip()
        except OSError:
            pass
        lp = os.path.join(d, "train.log")
        if os.path.exists(lp):
            curve = [c for c in parse_log(lp) if "score" in c]
            rec["curve"] = curve
        for g in (0, 1):
            r = real(os.path.join(d, "real_eval_g%d.json" % g))
            if r:
                rec["real_g%d" % g] = r
        ck = os.path.join(d, "ckpt_real.jsonl")
        if os.path.exists(ck):
            rec["ckpt_real"] = [json.loads(l) for l in open(ck) if l.strip()]
        r = real(os.path.join(d, "real_eval.json"))
        if r and "real_g0" not in rec:
            rec["real_g0"] = r
        out.append(rec)
    return out


def _jl(path):
    try:
        return json.load(open(path))
    except (OSError, ValueError):
        return None


def text(path):
    try:
        return open(path).read()
    except OSError:
        return ""


def bench(path):
    rows = []
    for line in text(path).splitlines():
        m = re.search(r"n=\s*(\d+) steps/s\s+([0-9.]+)M ticks/s\s+([0-9.]+)M us/step\s+([0-9.]+).*?err ([0-9.]+) kills/1k ([0-9.]+) state ([0-9.]+) GB", line)
        if m:
            rows.append({"n": int(m.group(1)), "msteps": float(m.group(2)), "mticks": float(m.group(3)),
                         "us_step": float(m.group(4)), "err": float(m.group(5)),
                         "kills_1k": float(m.group(6)), "state_gb": float(m.group(7))})
    return rows


def kern(path):
    try:
        rows = [r for r in csv.reader(open(path)) if len(r) > 8][1:]
    except OSError:
        return None
    tot = sum(float(r[1]) for r in rows)
    groups = {"env step": 0.0, "observation grid": 0.0, "policy forward/backward": 0.0}
    for r in rows:
        name = r[8]
        t = float(r[1])
        if "tg_k_step" in name or "tg_k_reset" in name:
            groups["env step"] += t
        elif "tg_k_obs" in name:
            groups["observation grid"] += t
        else:
            groups["policy forward/backward"] += t
    return {k: v / tot for k, v in groups.items()} if tot else None


def sweeps():
    out = []
    start = os.path.join(ROOT, "sweep_start.txt")
    after = int(os.path.getmtime(start) * 1000) if os.path.exists(start) else None
    for f in glob.glob(os.path.join(PL, "logs", "terraria", "*.ini")):
        m = re.search(r"(\d{10,})", os.path.basename(f))
        if not m:
            continue
        rid = int(m.group(1))
        if after is None or rid < after:
            continue
        s = text(f)
        if "[metrics]" not in s:
            continue
        def get(sec, key):
            m = re.search(r"^\[%s\][^\[]*?^%s = ([^\n]+)" % (re.escape(sec), re.escape(key)), s, re.M | re.S)
            return m.group(1).strip() if m else None
        m = re.search(r"^env/score = ([^\n]+)", s, re.M)
        ln = re.search(r"^env/episode_length = ([^\n]+)", s, re.M)
        er = re.search(r"^env/err_rate = ([^\n]+)", s, re.M)
        st = re.search(r"^agent_steps = ([^\n]+)", s, re.M)
        sps = re.search(r"^SPS = ([^\n]+)", s, re.M)
        if not m:
            continue
        sc = [float(x) for x in m.group(1).split(",") if x]
        out.append({"file": os.path.basename(f), "score": sc[-1] if sc else None,
                    "steps": float(st.group(1).split(",")[-1]) if st else None,
                    "sps": float(sps.group(1).split(",")[-1]) if sps else None,
                    "lr": get("train", "learning_rate"), "ent": get("train", "ent_coef"),
                    "gamma": get("train", "gamma"), "lam": get("train", "gae_lambda"),
                    "hidden": get("policy", "hidden_size"), "layers": get("policy", "num_layers"),
                    "agents": get("vec", "total_agents"), "horizon": get("train", "horizon"),
                    "mb": get("train", "minibatch_size"), "total": get("train", "total_timesteps"),
                    "approach": get("env", "r_approach"),
                    "length": float(ln.group(1).split(",")[-1]) if ln else None,
                    "err": float(er.group(1).split(",")[-1]) if er else None})
    return out


def main():
    res = os.path.join(ROOT, "results")
    perf = os.path.join(ROOT, "perf")
    data = {
        "runs": runs(),
        "parity": {os.path.basename(p)[:-4]: text(p).strip().splitlines()[-1] if text(p).strip() else ""
                   for p in glob.glob(os.path.join(res, "parity_*.txt"))},
        "gpu_parity": text(os.path.join(res, "gpu_parity_2048.txt")),
        "bench_full": bench(os.path.join(perf, "bench_full.txt")),
        "bench_noobs": bench(os.path.join(perf, "bench_noobs.txt")),
        "l2": {os.path.basename(p): (re.findall(r"SPS +([0-9.]+)M", text(p)) or [None])[-1]
               for p in glob.glob(os.path.join(perf, "train_l2_*.log"))},
        "kern": kern(os.path.join(perf, "kern_sum.csv")),
        "random_real": real(os.path.join(ROOT, "results", "real_random.json")),
        "random_fence": real(os.path.join(ROOT, "results", "real_random_fence.json")),
        "random_battle": real(os.path.join(ROOT, "results", "real_random_battle.json")),
        "old_pytorch_sample": _jl(os.path.join(ROOT, "results", "old_pytorch_sample.json")),
        "old_pytorch_greedy": _jl(os.path.join(ROOT, "results", "old_pytorch_greedy.json")),
        "sweep": sweeps(),
        "commit": text(os.path.join(res, "commit.txt")).strip(),
        "end_time": datetime.datetime.now().strftime("%-I:%M %p").lower(),
    }
    json.dump(data, open(sys.argv[1], "w"))
    print(sys.argv[1], len(data["runs"]), "runs", len(data["sweep"]), "sweep trials")


if __name__ == "__main__":
    main()
