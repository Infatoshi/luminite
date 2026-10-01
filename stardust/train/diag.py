"""diag.py BINARY POLICY|scripted|random [env args...]: behaviour statistics."""
import sys
import numpy as np
import torch
from envclient import TickEnv, INFO_NAMES
from train import Policy, NVEC
I = {n: k for k, n in enumerate(INFO_NAMES)}
binary, pol = sys.argv[1], sys.argv[2]
n = 32; dev = torch.device("cuda:2")
env = TickEnv(binary, n, "/dev/shm/lum-diag", max_steps=1000, seed=99, extra_args=sys.argv[3:])
net = None
if pol not in ("scripted", "random", "roam"):
    ck = torch.load(pol, map_location=dev); net = Policy(env.obs_dim, ck.get("hidden", 256)).to(dev)
    net.load_state_dict(ck["net"]); mean, var = ck["mean"], ck["var"]
rng = np.random.default_rng(0); idx = np.arange(n)
near = use_near = kills = steps = 0; aim_hist = np.zeros(9); move_hist = np.zeros(3); dist = []
for s in range(1000):
    o = env.obs.copy()
    if net is not None:
        with torch.no_grad():
            x = torch.clamp((torch.from_numpy(o).to(dev) - mean) / torch.sqrt(var + 1e-8), -10, 10)
            lg, _ = net(x)
            a = torch.stack([torch.distributions.Categorical(logits=p).sample() for p in torch.split(lg, NVEC, -1)], 1).cpu().numpy()
    elif pol == "roam":
        reach = o[:, 8] > 0
        a = np.zeros((n, 4), np.int64); a[:, 0] = np.where(reach, 0, 2)
        a[:, 1] = (rng.random(n) < 0.2); a[:, 2] = s % 2; a[:, 3] = 8
    elif pol == "random":
        a = np.stack([rng.integers(0, k, n) for k in NVEC], 1)
    else:
        # Nearest monster among the 6 NPC slots (hostile flag), walk to it,
        # swing with auto-aim when within reach.
        base = 11 + 21 * 15
        slots = o[:, base:base + 30].reshape(n, 6, 5)
        hostile = slots[:, :, 3] > 0
        first = np.argmax(hostile, 1); anyh = hostile.any(1)
        dx = slots[np.arange(n), first, 0]
        reach = o[:, 8] > 0
        a = np.zeros((n, 4), np.int64)
        a[:, 0] = np.where(anyh & ~reach, np.where(dx < 0, 1, 2), 0)
        a[:, 1] = (rng.random(n) < 0.15); a[:, 2] = s % 2; a[:, 3] = 8
    d = env.info[:, I["nearest_hostile"]].copy()
    env.send(idx, a.astype(np.int32)); env.recv(idx)
    close = (d >= 0) & (d < 3)
    near += close.sum(); use_near += (close & (a[:, 2] == 1)).sum(); steps += n
    kills += env.info[:, I["kills"]].sum(); dist += list(d[d >= 0])
    np.add.at(aim_hist, a[:, 3], 1); np.add.at(move_hist, a[:, 0], 1)
print(pol, f"kills/1000={kills/steps*1000:.2f} frac_steps_within_3_tiles={near/steps:.3f} "
      f"use_rate_when_close={use_near/max(near,1):.2f} median_dist={np.median(dist):.1f}")
print(" aim dist", np.round(aim_hist / aim_hist.sum(), 2), " move", np.round(move_hist / move_hist.sum(), 2))
env.close()
