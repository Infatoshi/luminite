"""Phase profile of train.py's loop (same code paths, timers around each piece).

prof.py --envs N --updates U [--envonly] [--torchprof FILE] [--sync]
--envonly: random actions, no torch: the env + IPC ceiling (--idle: no-op
actions).
--sync: cuda synchronize after each GPU phase so its time is its own.
"""
import argparse, json, os, sys, time
from collections import defaultdict
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument("--envs", type=int, default=512)
ap.add_argument("--steps", type=int, default=128)
ap.add_argument("--updates", type=int, default=10)
ap.add_argument("--envonly", action="store_true")
ap.add_argument("--sync", action="store_true")
ap.add_argument("--idle", action="store_true", help="--envonly with no-op actions (the census workload)")
ap.add_argument("--torchprof", default="")
ap.add_argument("--env-args", default="--tile-updates 0 --arena 1")
ap.add_argument("--binary", default="../../out/hellstone/tick_env")
a = ap.parse_args()

from envclient import TickEnv, INFO_NAMES
T_ = defaultdict(float)
clk = time.perf_counter


class tm:
    def __init__(self, k): self.k = k
    def __enter__(self): self.t = clk()
    def __exit__(self, *e): T_[self.k] += clk() - self.t


env = TickEnv(a.binary, a.envs, f"/dev/shm/lum-prof{os.getpid()}",
              max_steps=1000, seed=1, extra_args=a.env_args.split())
n, T, D = a.envs, a.steps, env.obs_dim
halves = [np.arange(0, n // 2), np.arange(n // 2, n)]

def env_cpu():
    """CPU seconds (user, kernel) of every tick_env process, own plus
    reaped children."""
    usr = sys_ = 0.0
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            st = open(f"/proc/{pid}/stat").read()
        except OSError:
            continue
        if "(tick_env" not in st:
            continue
        f = st.rsplit(")", 1)[1].split()
        usr += int(f[11]) + int(f[13])
        sys_ += int(f[12]) + int(f[14])
    hz = os.sysconf("SC_CLK_TCK")
    return usr / hz, sys_ / hz


if a.envonly:
    rng = np.random.default_rng(0)
    hi = np.array([1, 1, 1, 1]) if a.idle else np.array([3, 2, 2, 9])
    for h in (0, 1):
        env.send(halves[h], (rng.random((len(halves[h]), 4)) * hi).astype(np.int32))
    c0 = env_cpu(); r0 = os.times()
    t0 = clk()
    steps = 0
    for u in range(a.updates):
        for k in range(T):
            for h in (0, 1):
                idx = halves[h]
                with tm("recv_wait"):
                    env.recv(idx)
                with tm("send"):
                    env.send(idx, (rng.random((len(idx), 4)) * hi).astype(np.int32))
                steps += len(idx)
    dt = clk() - t0
    c1 = env_cpu(); r1 = os.times()
    print(json.dumps({"mode": "idle" if a.idle else "envonly", "envs": n, "sps": round(steps / dt), "wall": round(dt, 2),
                      "env_cpu_us_per_step": round((sum(c1) - sum(c0)) / steps * 1e6, 1),
                      "env_kernel_frac": round((c1[1] - c0[1]) / max(1e-9, sum(c1) - sum(c0)), 3),
                      "env_cores_busy": round((sum(c1) - sum(c0)) / dt, 1),
                      "py_cpu_s": round((r1.user + r1.system) - (r0.user + r0.system), 2),
                      **{k: round(v / a.updates, 4) for k, v in T_.items()}}))
    env.close()
    sys.exit()

import torch, torch.nn as nn
sys.argv = sys.argv[:1]
from train import Policy, Actor, logp_ent, NVEC
from rewards import REWARDS
I = {nm: k for k, nm in enumerate(INFO_NAMES)}
dev = torch.device("cuda:0")
torch.cuda.set_device(dev)
torch.manual_seed(1)
rfn = REWARDS["hunt_v5"]
net = Policy(D, 256).to(dev)
mean = torch.zeros(D, device=dev); var = torch.ones(D, device=dev); count = 1e-4
opt = torch.optim.Adam(net.parameters(), lr=3e-4, eps=1e-5)
actors = [Actor(net, mean, var, len(h), D, dev) for h in halves]
halves_t = [torch.as_tensor(h, device=dev) for h in halves]
raw_b = torch.zeros(T, n, D, device=dev)
act_b = torch.zeros(T, n, len(NVEC), dtype=torch.long, device=dev)
logp_b = torch.zeros(T, n, device=dev); val_b = torch.zeros(T + 1, n, device=dev)
rew = np.zeros((T, n), np.float32); term = np.zeros((T, n), np.float32)
done_np = np.zeros((T, n), np.float32); valid = np.zeros((T, n), np.float32)
cur_obs = env.obs.copy(); prev_info = env.info.copy(); pending = np.zeros(n, dtype=bool)
ep = {k: np.zeros(n) for k in ["ret", "dealt", "kills", "taken", "len", "hits"]}
finished = []
S = torch.cuda.synchronize if a.sync else (lambda: None)


def act(h, k):
    idx = halves[h]; it = halves_t[h]
    with tm("act.obs_index"):
        o = cur_obs[idx]
    with tm("act.h2d+graph"):
        acts, lp, v = actors[h](o); S()
    with tm("act.scatter"):
        raw_b[k, it] = actors[h].x_raw; act_b[k, it] = acts; logp_b[k, it] = lp; val_b[k, it] = v; S()
        valid[k, idx] = ~pending[idx]
    with tm("act.d2h"):
        a_np = np.zeros((len(idx), 4), dtype=np.int32); a_np[:] = acts.cpu().numpy()
    with tm("act.send"):
        env.send(idx, a_np)


def collect(h, k):
    idx = halves[h]
    with tm("collect.recv_wait"):
        env.recv(idx)
    with tm("collect.reward"):
        info = env.info[idx].copy(); done = env.done[idx].astype(bool); err = env.err[idx].copy()
        r, t = rfn(info, prev_info[idx]); v = valid[k, idx] > 0
        r = np.where(v, r, 0.0); rew[k, idx] = r; term[k, idx] = t & v; done_np[k, idx] = done & v
    with tm("collect.pyloop"):
        vf = v.astype(np.float64)
        ep["ret"][idx] += r * vf
        for k2 in ("dealt", "kills", "taken", "hits"):
            ep[k2][idx] += info[:, I[k2]] * vf
        ep["len"][idx] += vf
        for j in np.flatnonzero(done & v):
            i = idx[j]
            finished.append({k2: float(ep[k2][i]) for k2 in ep})
            for k2 in ep:
                ep[k2][i] = 0
    with tm("collect.copy"):
        pending[idx] = done & v; cur_obs[idx] = env.obs[idx]; prev_info[idx] = info


prof = None
steps = 0
t_all = clk()
for u in range(a.updates):
    if a.torchprof and u == a.updates - 1:
        prof = torch.profiler.profile(activities=[torch.profiler.ProfilerActivity.CPU,
                                                  torch.profiler.ProfilerActivity.CUDA])
        prof.__enter__()
    act(0, 0); act(1, 0)
    for k in range(T):
        for h in (0, 1):
            collect(h, k)
            if k + 1 < T:
                act(h, k + 1)
    with tm("gae"):
        with torch.no_grad():
            val_b[T] = net(torch.clamp((torch.from_numpy(cur_obs).to(dev) - mean) / torch.sqrt(var + 1e-8), -10, 10))[1]
            rew_t = torch.from_numpy(rew).to(dev); term_t = torch.from_numpy(term).to(dev)
            done_t = torch.from_numpy(done_np).to(dev); valid_t = torch.from_numpy(valid).to(dev)
            adv = torch.zeros(T, n, device=dev); last = torch.zeros(n, device=dev)
            for t in reversed(range(T)):
                delta = rew_t[t] + 0.995 * val_b[t + 1] * (1 - term_t[t]) - val_b[t]
                last = (delta + 0.995 * 0.95 * (1 - done_t[t]) * last) * valid_t[t]
                adv[t] = last
            ret = adv + val_b[:T]
        torch.cuda.synchronize()
    with tm("ppo"):
        B = T * n; sel = valid_t.reshape(B) > 0
        fx = torch.clamp((raw_b.reshape(B, D)[sel] - mean) / torch.sqrt(var + 1e-8), -10, 10)
        fa, fl = act_b.reshape(B, -1)[sel], logp_b.reshape(B)[sel]
        fadv, fret = adv.reshape(B)[sel], ret.reshape(B)[sel]
        Bv = fx.shape[0]; mb = max(1, Bv // 4); stats = []
        for _ in range(4):
            perm = torch.randperm(Bv, device=dev)
            for s in range(0, Bv - mb + 1, mb):
                idx = perm[s:s + mb]
                logits, v = net(fx[idx]); lp, ent = logp_ent(logits, fa[idx]); ent = ent.mean()
                ratio = torch.exp(lp - fl[idx]); av = fadv[idx]; av = (av - av.mean()) / (av.std() + 1e-8)
                pg = -torch.min(ratio * av, torch.clamp(ratio, 0.8, 1.2) * av).mean()
                vl = 0.5 * ((v - fret[idx]) ** 2).mean(); loss = pg + 0.5 * vl - 0.01 * ent
                opt.zero_grad(set_to_none=False); loss.backward()
                nn.utils.clip_grad_norm_(net.parameters(), 0.5); opt.step()
                stats.append(torch.stack([pg.detach(), vl.detach(), ent.detach()]))
        torch.cuda.synchronize()
    with tm("obsnorm+log"):
        with torch.no_grad():
            xb = raw_b.reshape(B, D)[sel]; bm, bv, bc = xb.mean(0), xb.var(0, unbiased=False), xb.shape[0]
            d = bm - mean; tot = count + bc; mean.add_(d * bc / tot)
            var.copy_((var * count + bv * bc + d * d * count * bc / tot) / tot); count = tot
        steps += int(sel.sum().item()); torch.stack(stats).mean(0).tolist(); finished = []
    if prof is not None:
        prof.__exit__(None, None, None)
dt = clk() - t_all
out = {"mode": "train", "envs": n, "sync": a.sync, "sps": round(steps / dt), "per_update_s": round(dt / a.updates, 3)}
out.update({k: round(v / a.updates, 4) for k, v in sorted(T_.items())})
print(json.dumps(out))
if prof is not None:
    ka = prof.key_averages()
    try:
        tab = ka.table(sort_by="device_time_total", row_limit=25)
    except Exception:
        tab = ka.table(sort_by="cuda_time_total", row_limit=25)
    open(a.torchprof, "w").write(tab + "\n\n" + ka.table(sort_by="cpu_time_total", row_limit=25))
env.close()
