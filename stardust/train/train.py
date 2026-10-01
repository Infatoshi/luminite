"""PPO on the native Terraria tick (hellstone tick_env), policy on the GPU.

The envs are split in two halves that stay one step in flight: while one
half simulates on the CPU, the GPU picks actions for the other. Inference
for each half is one CUDA graph. Rewards are built here from tick_env's
info fields, so they change without rebuilding C.
"""
import argparse
import json
import os
import time

import numpy as np
import torch
import torch.nn as nn

from envclient import TickEnv, INFO_NAMES
from rewards import REWARDS

I = {n: k for k, n in enumerate(INFO_NAMES)}
NVEC = [3, 2, 2, 9]  # move, jump, use, aim (8 = nearest monster); hotbar fixed to the sword


class Policy(nn.Module):
    def __init__(self, obs_dim, hidden):
        super().__init__()
        self.body = nn.Sequential(
            nn.Linear(obs_dim, hidden), nn.Tanh(),
            nn.Linear(hidden, hidden), nn.Tanh())
        self.pi = nn.Linear(hidden, sum(NVEC))
        self.v = nn.Linear(hidden, 1)
        nn.init.orthogonal_(self.pi.weight, 0.01)
        nn.init.zeros_(self.pi.bias)

    def forward(self, x):
        h = self.body(x)
        return self.pi(h), self.v(h).squeeze(-1)


def logp_ent(logits, act):
    lp = 0
    ent = 0
    for k, l in enumerate(torch.split(logits, NVEC, dim=-1)):
        ls = torch.log_softmax(l, -1)
        lp = lp + ls.gather(-1, act[:, k:k + 1]).squeeze(-1)
        ent = ent - (ls.exp() * ls).sum(-1)
    return lp, ent


class Actor:
    """Normalize, run the policy, sample: captured as a CUDA graph."""

    def __init__(self, net, mean, var, m, obs_dim, dev, graph=True):
        self.net, self.mean, self.var = net, mean, var
        self.x_raw = torch.zeros(m, obs_dim, device=dev)
        self.graph = None
        if graph:
            s = torch.cuda.Stream(dev)
            s.wait_stream(torch.cuda.current_stream(dev))
            with torch.cuda.stream(s):
                for _ in range(3):
                    self._run()
            torch.cuda.current_stream(dev).wait_stream(s)
            self.graph = torch.cuda.CUDAGraph()
            with torch.cuda.graph(self.graph):
                self.out = self._run()

    @torch.no_grad()
    def _run(self):
        x = torch.clamp((self.x_raw - self.mean) / torch.sqrt(self.var + 1e-8), -10, 10)
        logits, v = self.net(x)
        acts = []
        for l in torch.split(logits, NVEC, dim=-1):
            g = -torch.log(-torch.log(torch.rand_like(l).clamp_(1e-9, 1.0)))
            acts.append(torch.argmax(l + g, -1))
        act = torch.stack(acts, -1)
        lp, _ = logp_ent(logits, act)
        return act, lp, v

    def __call__(self, obs_np):
        self.x_raw.copy_(torch.from_numpy(obs_np), non_blocking=False)
        if self.graph is not None:
            self.graph.replay()
            act, lp, v = self.out
        else:
            act, lp, v = self._run()
        return act, lp, v


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", required=True)
    ap.add_argument("--binary", default="../../out/hellstone/tick_env")
    ap.add_argument("--envs", type=int, default=64)
    ap.add_argument("--steps", type=int, default=128, help="rollout length per env")
    ap.add_argument("--total", type=float, default=50e6, help="env steps")
    ap.add_argument("--reward", default="combat_v1")
    ap.add_argument("--hidden", type=int, default=256)
    ap.add_argument("--lr", type=float, default=3e-4)
    ap.add_argument("--gamma", type=float, default=0.995)
    ap.add_argument("--lam", type=float, default=0.95)
    ap.add_argument("--epochs", type=int, default=4)
    ap.add_argument("--minibatches", type=int, default=4)
    ap.add_argument("--ent", type=float, default=0.01)
    ap.add_argument("--max-steps", type=int, default=1000)
    ap.add_argument("--gpu", type=int, default=0)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--no-graph", action="store_true")
    ap.add_argument("--init", default="", help="policy.pt to start from")
    ap.add_argument("--env-args", default="", help="extra tick_env flags, e.g. '--tile-updates 0'")
    a = ap.parse_args()
    os.makedirs(a.run, exist_ok=True)
    json.dump(vars(a), open(os.path.join(a.run, "config.json"), "w"), indent=1)
    dev = torch.device(f"cuda:{a.gpu}")
    torch.cuda.set_device(dev)
    torch.manual_seed(a.seed)
    rfn = REWARDS[a.reward]

    env = TickEnv(a.binary, a.envs, f"/dev/shm/lum-{os.path.basename(a.run)}",
                  max_steps=a.max_steps, seed=a.seed, extra_args=a.env_args.split())
    n, T, D = a.envs, a.steps, env.obs_dim
    halves = [np.arange(0, n // 2), np.arange(n // 2, n)]
    halves_t = [torch.as_tensor(h, device=dev) for h in halves]
    net = Policy(D, a.hidden).to(dev)
    mean = torch.zeros(D, device=dev)
    var = torch.ones(D, device=dev)
    count = 1e-4
    if a.init:
        ck = torch.load(a.init, map_location=dev)
        net.load_state_dict(ck["net"])
        mean.copy_(ck["mean"])
        var.copy_(ck["var"])
        count = 1e6
    opt = torch.optim.Adam(net.parameters(), lr=a.lr, eps=1e-5)
    actors = [Actor(net, mean, var, len(h), D, dev, graph=not a.no_graph) for h in halves]

    raw_b = torch.zeros(T, n, D, device=dev)
    act_b = torch.zeros(T, n, len(NVEC), dtype=torch.long, device=dev)
    logp_b = torch.zeros(T, n, device=dev)
    val_b = torch.zeros(T + 1, n, device=dev)
    rew = np.zeros((T, n), np.float32)
    term = np.zeros((T, n), np.float32)
    done_np = np.zeros((T, n), np.float32)
    valid = np.zeros((T, n), np.float32)

    cur_obs = env.obs.copy()
    prev_info = env.info.copy()
    pending = np.zeros(n, dtype=bool)  # last step ended an episode
    ep = {k: np.zeros(n) for k in ["ret", "dealt", "kills", "taken", "len", "hits"]}
    finished = []
    log = open(os.path.join(a.run, "log.jsonl"), "a")
    total, update = 0, 0
    t_start = time.time()

    def act(h, k):
        idx = halves[h]
        it = halves_t[h]
        acts, lp, v = actors[h](cur_obs[idx])
        raw_b[k, it] = actors[h].x_raw
        act_b[k, it] = acts
        logp_b[k, it] = lp
        val_b[k, it] = v
        valid[k, idx] = ~pending[idx]
        a_np = np.zeros((len(idx), 4), dtype=np.int32)
        a_np[:] = acts.cpu().numpy()
        env.send(idx, a_np)

    def collect(h, k):
        idx = halves[h]
        env.recv(idx)
        info = env.info[idx].copy()
        done = env.done[idx].astype(bool)
        err = env.err[idx].copy()
        r, t = rfn(info, prev_info[idx])
        v = valid[k, idx] > 0
        r = np.where(v, r, 0.0)
        rew[k, idx] = r
        term[k, idx] = t & v
        done_np[k, idx] = done & v
        for j, i in enumerate(idx):
            if not v[j]:
                continue
            ep["ret"][i] += r[j]
            ep["dealt"][i] += info[j, I["dealt"]]
            ep["kills"][i] += info[j, I["kills"]]
            ep["taken"][i] += info[j, I["taken"]]
            ep["hits"][i] += info[j, I["hits"]]
            ep["len"][i] += 1
            if done[j]:
                finished.append({k2: float(ep[k2][i]) for k2 in ep} |
                                {"dead": bool(t[j]), "err": int(err[j]),
                                 "gel": float(info[j, I["gel"]]),
                                 "coins": float(info[j, I["coins"]]),
                                 "x": float(info[j, I["x"]])})
                for k2 in ep:
                    ep[k2][i] = 0
        pending[idx] = done & v
        cur_obs[idx] = env.obs[idx]
        prev_info[idx] = info

    while total < a.total:
        t0 = time.time()
        wait_s = 0.0
        act(0, 0)
        act(1, 0)
        for k in range(T):
            for h in (0, 1):
                tw = time.time()
                collect(h, k)
                wait_s += time.time() - tw
                if k + 1 < T:
                    act(h, k + 1)
        with torch.no_grad():
            val_b[T] = actors[0].net(torch.clamp((torch.from_numpy(cur_obs).to(dev) - mean)
                                                 / torch.sqrt(var + 1e-8), -10, 10))[1]
            rew_t = torch.from_numpy(rew).to(dev)
            term_t = torch.from_numpy(term).to(dev)
            done_t = torch.from_numpy(done_np).to(dev)
            valid_t = torch.from_numpy(valid).to(dev)
            adv = torch.zeros(T, n, device=dev)
            last = torch.zeros(n, device=dev)
            for t in reversed(range(T)):
                delta = rew_t[t] + a.gamma * val_b[t + 1] * (1 - term_t[t]) - val_b[t]
                last = (delta + a.gamma * a.lam * (1 - done_t[t]) * last) * valid_t[t]
                adv[t] = last
            ret = adv + val_b[:T]
        t_roll = time.time() - t0
        B = T * n
        sel = valid_t.reshape(B) > 0
        fx = torch.clamp((raw_b.reshape(B, D)[sel] - mean) / torch.sqrt(var + 1e-8), -10, 10)
        fa, fl = act_b.reshape(B, -1)[sel], logp_b.reshape(B)[sel]
        fadv, fret = adv.reshape(B)[sel], ret.reshape(B)[sel]
        Bv = fx.shape[0]
        mb = max(1, Bv // a.minibatches)
        stats = []
        for _ in range(a.epochs):
            perm = torch.randperm(Bv, device=dev)
            for s in range(0, Bv - mb + 1, mb):
                idx = perm[s:s + mb]
                logits, v = net(fx[idx])
                lp, ent = logp_ent(logits, fa[idx])
                ent = ent.mean()
                ratio = torch.exp(lp - fl[idx])
                av = fadv[idx]
                av = (av - av.mean()) / (av.std() + 1e-8)
                pg = -torch.min(ratio * av, torch.clamp(ratio, 0.8, 1.2) * av).mean()
                vl = 0.5 * ((v - fret[idx]) ** 2).mean()
                loss = pg + 0.5 * vl - a.ent * ent
                opt.zero_grad(set_to_none=False)
                loss.backward()
                nn.utils.clip_grad_norm_(net.parameters(), 0.5)
                opt.step()
                stats.append(torch.stack([pg.detach(), vl.detach(), ent.detach(),
                                          ((ratio - 1) - torch.log(ratio)).mean().detach()]))
        # Observation statistics update between rollouts, in place (the
        # captured graphs read these tensors).
        with torch.no_grad():
            xb = raw_b.reshape(B, D)[sel]
            bm, bv, bc = xb.mean(0), xb.var(0, unbiased=False), xb.shape[0]
            d = bm - mean
            tot = count + bc
            mean.add_(d * bc / tot)
            var.copy_((var * count + bv * bc + d * d * count * bc / tot) / tot)
            count = tot
        total += int(sel.sum().item())
        update += 1
        dt = time.time() - t0
        st = torch.stack(stats).mean(0).tolist()
        rec = {"update": update, "env_steps": total, "wall_s": round(time.time() - t_start, 1),
               "sps": round(B / dt), "rollout_s": round(t_roll, 3), "wait_s": round(wait_s, 3),
               "pg": st[0], "vloss": st[1], "entropy": st[2], "kl": st[3],
               "episodes": len(finished)}
        if finished:
            for k2 in ["ret", "dealt", "kills", "taken", "len", "hits", "gel", "coins"]:
                rec[k2] = float(np.mean([f[k2] for f in finished]))
            rec["death_rate"] = float(np.mean([f["dead"] for f in finished]))
            rec["err_rate"] = float(np.mean([f["err"] > 0 for f in finished]))
            rec["kills_max"] = float(np.max([f["kills"] for f in finished]))
            rec["x_spread"] = float(np.std([f["x"] for f in finished]))
        log.write(json.dumps(rec) + "\n")
        log.flush()
        finished = []
        if update % 25 == 0 or total >= a.total:
            torch.save({"net": net.state_dict(), "mean": mean, "var": var, "hidden": a.hidden,
                        "update": update, "env_steps": total},
                       os.path.join(a.run, "policy.pt"))
    env.close()


if __name__ == "__main__":
    main()
