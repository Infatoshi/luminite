"""Evaluate a policy.pt (or a random policy) on fresh episodes.
usage: evaluate.py BINARY POLICY|random EPISODES_PER_ENV [envs] [gpu] [greedy]"""
import json
import sys

import numpy as np
import torch

from envclient import TickEnv, INFO_NAMES
from train import Policy, NVEC

I = {n: k for k, n in enumerate(INFO_NAMES)}


def main():
    binary, pol, per = sys.argv[1], sys.argv[2], int(sys.argv[3])
    n = int(sys.argv[4]) if len(sys.argv) > 4 else 16
    gpu = int(sys.argv[5]) if len(sys.argv) > 5 else 0
    greedy = len(sys.argv) > 6 and sys.argv[6] == "greedy"
    dev = torch.device(f"cuda:{gpu}")
    extra = sys.argv[7].split() if len(sys.argv) > 7 else []
    seed = int(sys.argv[8]) if len(sys.argv) > 8 else 12345
    env = TickEnv(binary, n, f"/dev/shm/lum-eval{gpu}", max_steps=1000, seed=seed,
                  extra_args=extra)
    net = None
    if pol != "random":
        ck = torch.load(pol, map_location=dev)
        net = Policy(env.obs_dim, ck.get("hidden", 256)).to(dev)
        net.load_state_dict(ck["net"])
        mean, var = ck["mean"], ck["var"]
    rng = np.random.default_rng(0)
    idx = np.arange(n)
    eps = []
    acc = {k: np.zeros(n) for k in ["kills", "dealt", "hits", "len"]}
    left = np.full(n, per)
    pending = np.zeros(n, bool)
    while (left > 0).any():
        if net is None:
            a = np.stack([rng.integers(0, k, n) for k in NVEC], 1)
        else:
            with torch.no_grad():
                x = torch.clamp((torch.from_numpy(env.obs.copy()).to(dev) - mean)
                                / torch.sqrt(var + 1e-8), -10, 10)
                logits, _ = net(x)
                parts = torch.split(logits, NVEC, -1)
                if greedy:
                    a = torch.stack([p.argmax(-1) for p in parts], 1)
                else:
                    a = torch.stack([torch.distributions.Categorical(logits=p).sample()
                                     for p in parts], 1)
                a = a.cpu().numpy()
        valid = ~pending
        env.send(idx, a.astype(np.int32))
        env.recv(idx)
        info = env.info
        for i in range(n):
            if not valid[i]:
                pending[i] = False
                continue
            acc["kills"][i] += info[i, I["kills"]]
            acc["dealt"][i] += info[i, I["dealt"]]
            acc["hits"][i] += info[i, I["hits"]]
            acc["len"][i] += 1
            if env.done[i]:
                if left[i] > 0:
                    eps.append({k: float(acc[k][i]) for k in acc} | {"err": int(env.err[i])})
                    left[i] -= 1
                for k in acc:
                    acc[k][i] = 0
                pending[i] = True
    env.close()
    full = [e for e in eps if e["len"] >= 1000]
    out = {"policy": pol, "greedy": greedy, "episodes": len(eps), "full_length": len(full),
           "kills_per_1000_steps": float(np.sum([e["kills"] for e in eps]) / np.sum([e["len"] for e in eps]) * 1000),
           "kills_mean_full": float(np.mean([e["kills"] for e in full])) if full else None,
           "kills_max": float(max(e["kills"] for e in eps)),
           "hits_per_1000_steps": float(np.sum([e["hits"] for e in eps]) / np.sum([e["len"] for e in eps]) * 1000),
           "err_rate": float(np.mean([e["err"] > 0 for e in eps]))}
    print(json.dumps(out))


if __name__ == "__main__":
    main()
