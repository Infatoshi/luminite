#!/usr/bin/env python3
"""Standalone full-fidelity evaluation gate for Luminite policies.

Always instantiates the environment with:
    eval_mode=1, liquid_radius=0, skip_dust=0, skip_dirty=0, tile_updates=0 (or 1 with --full-tile-updates)
and fails closed if any fast-path relaxation is active.
"""
import argparse
import ast
import configparser
import ctypes
import json
import math
import os
import struct
import sys
import time

# Parse --device early so CUDA_VISIBLE_DEVICES is set before importing torch / _C.
def _early_device():
    for i, a in enumerate(sys.argv[1:]):
        if a == "--device" and i + 2 < len(sys.argv):
            return sys.argv[i + 2]
        if a.startswith("--device="):
            return a.split("=", 1)[1]
    return "cpu"


_EARLY_DEV = _early_device()
if _EARLY_DEV.startswith("cuda:") and "CUDA_VISIBLE_DEVICES" not in os.environ:
    os.environ["CUDA_VISIBLE_DEVICES"] = _EARLY_DEV.split(":", 1)[1]

TRAIN_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSRC_ROOT = os.path.dirname(TRAIN_ROOT)
REPO_ROOT = os.path.dirname(CSRC_ROOT)
sys.path.insert(0, CSRC_ROOT)

import numpy as np  # noqa: E402

from nn import _C, validate_luminite_eval_cfg  # noqa: E402
from nn.config_bridge import (  # noqa: E402
    load_config_sections,
    parse_ini,
    resolve_data_path,
    sections_to_pufferl_cfg,
)


def build_eval_config(args):
    default_cfg = os.path.join(
        REPO_ROOT, "configs", "boss_eoc.yaml" if args.env_mode == 2 else "prog_t0.yaml"
    )
    cfg_path = args.config or default_cfg
    sections, _meta = load_config_sections(cfg_path, repo_root=REPO_ROOT)
    holdout_from_cfg = sections.get("env", {}).get("holdout_file", "")
    merged = sections_to_pufferl_cfg(sections)

    merged["env_name"] = "luminite"
    merged["rank"] = 0
    merged["world_size"] = 1
    merged["gpu_id"] = 0
    merged["nccl_id"] = b""
    merged["profile"] = False
    merged["cudagraphs"] = -1
    merged["reset_state"] = False

    merged["vec"]["total_agents"] = args.num_envs
    merged["vec"]["num_buffers"] = args.num_buffers

    env = merged["env"]
    env["sim_backend"] = args.sim_backend
    env["client_mode"] = args.client
    env["max_steps"] = args.max_steps
    # Stall horizon: an episode-end rule (no sim fast path), so the eval gate allows it.
    env["stall_steps"] = args.stall_steps if args.env_mode == 1 else 0
    env["seed"] = args.seed
    env["env_mode"] = args.env_mode
    if args.env_mode in (1, 2):
        env["critic_obs_size"] = 32
    if args.env_mode == 2:
        env["boss_type"] = args.boss_type
        env["boss_hp_pct"] = 100  # unseen holdout is always full-HP
    env["zero_obs"] = int(args.zero_obs)
    if args.scenario:
        env["scenario"] = resolve_data_path(args.scenario, repo_root=REPO_ROOT)
        env["scenarios_file"] = ""
    elif args.scenarios_file:
        env["scenarios_file"] = resolve_data_path(args.scenarios_file, repo_root=REPO_ROOT)
    elif holdout_from_cfg:
        env["scenarios_file"] = holdout_from_cfg

    # Strict full-fidelity gate invariants: zero fast-path relaxations allowed.
    env["eval_mode"] = 1
    env["liquid_radius"] = 0
    env["skip_dust"] = 0
    env["skip_dirty"] = 0
    env["skip_light"] = 0
    env["goexplore_p"] = 0.0
    env["recycle_path"] = ""
    env["tile_updates"] = 1 if args.full_tile_updates else 0
    env["trace_path"] = trace_bin_path(args) if args.record_best_trace else ""

    assert env["eval_mode"] == 1
    assert env["liquid_radius"] == 0
    assert env["skip_dust"] == 0
    assert env["skip_dirty"] == 0
    assert env["skip_light"] == 0
    if args.env_mode == 2:
        assert env["boss_hp_pct"] == 100
    args.frame_skip = int(env.get("frame_skip", 4))
    validate_luminite_eval_cfg(merged)
    return merged


MILESTONE_NAMES = [
    "wood_1", "wood_10", "craft_bench", "place_bench", "stone_20", "mine_ore", "craft_torch",
    "craft_furnace", "craft_sword", "kill_hostile", "place_furnace", "metal_bar", "craft_anvil",
    "place_anvil", "metal_pick", "craft_bow", "armor_piece", "life_crystal", "boss_summon", "kill_boss",
]

LTR1_HDR = struct.Struct("<4s5Iq4ifi8I1024s")  # LumTrHeader in ocean/luminite/luminite.h (1112 B)

# env_mode 2 per-episode env log keys (ocean/luminite/binding.c my_log)
BOSS_KEYS = ["boss_kill", "boss_hp_frac", "boss_dmg", "grapple_uses", "heal_uses"]


def trace_bin_path(args):
    return args.record_best_trace + ".ltr"


def decode_milestones(mask):
    return [name for b, name in enumerate(MILESTONE_NAMES) if (int(mask) >> b) & 1]


def read_ltr1(path):
    with open(path, "rb") as f:
        raw = f.read()
    if len(raw) < LTR1_HDR.size:
        raise ValueError(f"{path}: truncated LTR1 header")
    fields = LTR1_HDR.unpack_from(raw, 0)
    (magic, version, obs_dim, num_atns, info_dim, frames, seed, scen_slot, milestones,
     start_stage, end_stage, ret, env_idx) = fields[:13]
    act_sizes = list(fields[13:21])[:num_atns]
    scenario = fields[21].split(b"\0", 1)[0].decode("utf-8", "replace")
    if magic != b"LTR1" or version != 1:
        raise ValueError(f"{path}: bad LTR1 magic/version {magic!r}/{version}")
    off = LTR1_HDR.size
    obs = np.frombuffer(raw, np.float32, frames * obs_dim, off).reshape(frames, obs_dim)
    off += 4 * frames * obs_dim
    act = np.frombuffer(raw, np.uint8, frames * num_atns, off).reshape(frames, num_atns)
    off += frames * num_atns
    info = np.frombuffer(raw, np.float32, frames * info_dim, off).reshape(frames, info_dim)
    off += 4 * frames * info_dim
    ms = np.frombuffer(raw, np.uint32, frames, off)
    off += 4 * frames
    if off != len(raw):
        raise ValueError(f"{path}: size mismatch ({off} != {len(raw)})")
    return {
        "obs_dim": obs_dim, "num_atns": num_atns, "info_dim": info_dim, "frames": frames,
        "seed": seed, "scen_slot": scen_slot, "scenario": scenario, "milestones": milestones,
        "start_stage": start_stage, "end_stage": end_stage, "ret": ret, "env_idx": env_idx,
        "act_sizes": act_sizes, "obs": obs, "actions": act, "info": info, "step_milestones": ms,
    }


def write_trace_json(args, summary):
    """Convert the env's LTR1 best-episode trace into the replay JSON at --record-best-trace."""
    bin_path = trace_bin_path(args)
    if not os.path.exists(bin_path):
        raise RuntimeError(f"--record-best-trace: env wrote no trace ({bin_path} missing; no clean episode ended)")
    tr = read_ltr1(bin_path)
    boss = args.env_mode == 2
    errs = int(np.count_nonzero(tr["info"][:, 13] > 0.0)) if (tr["info_dim"] > 13 and not boss) else 0
    out = {
        "format": "luminite-replay-trace-v1",
        "source_ltr1": os.path.abspath(bin_path),
        "checkpoint": os.path.abspath(args.checkpoint) if args.checkpoint else "",
        "scenarios_file": args.scenarios_file,
        "scenario": tr["scenario"],
        "scen_slot": tr["scen_slot"],
        "seed": tr["seed"],
        "seed_note": "episode reset seed; 0 = first episode on the image RNG",
        "eval_seed": args.seed,
        "env_idx": tr["env_idx"],
        "max_steps": args.max_steps,
        "stall_steps": args.stall_steps if args.env_mode == 1 else 0,
        "frame_skip": int(getattr(args, "frame_skip", 4)),
        "eval_mode": 1,
        "env_mode": args.env_mode,
        "zero_obs": int(args.zero_obs),
        "frames": tr["frames"],
        "return": float(tr["ret"]),
        "milestones": int(tr["milestones"]),
        "milestone_names": decode_milestones(tr["milestones"]),
        "milestone_count": bin(int(tr["milestones"])).count("1"),
        "end_stage": tr["end_stage"],
        "step_errors": errs,
        "act_sizes": tr["act_sizes"],
        "actions": tr["actions"].astype(int).tolist(),
        "step_milestones": tr["step_milestones"].astype(int).tolist(),
        "info": np.round(tr["info"].astype(np.float64), 6).tolist(),
        "obs": np.round(tr["obs"].astype(np.float64), 6).tolist(),
        "eval_summary": summary,
    }
    if boss:
        last = tr["info"][-1] if tr["frames"] > 0 else np.zeros(tr["info_dim"], np.float32)
        out["boss_type"] = args.boss_type
        out["boss_hp_pct"] = 100
        out["boss_kill"] = bool(tr["end_stage"] >= 100)
        out["boss_hp_frac_final"] = float(last[11]) if tr["info_dim"] > 11 else float("nan")
        out["milestone_names"] = []
    os.makedirs(os.path.dirname(os.path.abspath(args.record_best_trace)), exist_ok=True)
    tmp = args.record_best_trace + ".tmp"
    with open(tmp, "w") as f:
        json.dump(out, f)
    os.replace(tmp, args.record_best_trace)
    print(f"[trace] wrote {args.record_best_trace} frames={tr['frames']} milestones={out['milestone_names']} "
          f"return={out['return']:.3f} seed={tr['seed']} scenario={tr['scenario']} step_errors={errs}")
    return out


def _build_torch_policy(cfg, obs_size, act_sizes, device):
    import torch
    from nn.models import DefaultDecoder, DefaultEncoder, MinGRU, Policy

    hidden = cfg.get("policy", {}).get("hidden_size", 256)
    num_layers = cfg.get("policy", {}).get("num_layers", 2)
    encoder = DefaultEncoder(obs_size, hidden)
    network = MinGRU(hidden, num_layers=num_layers)
    decoder = DefaultDecoder(act_sizes, hidden)
    policy = Policy(encoder, decoder, network).to(device)
    policy.eval()
    return policy


def _eval_vecenv(cfg, args):
    try:
        import torch
    except ImportError:
        torch = None

    cfg["vec"]["num_buffers"] = 1
    vec = _C.create_vec(cfg, 0)
    try:
        n_envs = vec.total_agents
        obs_size = vec.obs_size
        num_atns = vec.num_atns
        act_sizes = list(vec.act_sizes)

        obs_np = np.ctypeslib.as_array(
            (ctypes.c_float * (n_envs * obs_size)).from_address(vec.obs_ptr)
        ).reshape(n_envs, obs_size)
        rew_np = np.ctypeslib.as_array(
            (ctypes.c_float * n_envs).from_address(vec.rewards_ptr)
        )
        term_np = np.ctypeslib.as_array(
            (ctypes.c_float * n_envs).from_address(vec.terminals_ptr)
        )
        actions_np = np.zeros((n_envs, num_atns), dtype=np.float32)

        if torch is not None:
            torch_dev = torch.device(
                "cuda:0" if args.device.startswith("cuda") and torch.cuda.is_available() else "cpu"
            )
            policy = _build_torch_policy(cfg, obs_size, act_sizes, torch_dev)
            if args.checkpoint:
                if args.checkpoint.endswith(".pt") or args.checkpoint.endswith(".pth"):
                    sd = torch.load(args.checkpoint, map_location=torch_dev)
                    sd = {k.replace("module.", ""): v for k, v in sd.items()}
                    policy.load_state_dict(sd, strict=False)
                else:
                    raise ValueError(
                        f"VecEnv torch evaluator only loads .pt/.pth checkpoints; got {args.checkpoint}. "
                        "Use --device cuda:X --deterministic 0 for native .bin checkpoints."
                    )
            state = policy.initial_state(n_envs, torch_dev)
        else:
            if args.checkpoint:
                raise RuntimeError(
                    "torch is not installed in this Python environment; "
                    "use --device cuda:X --deterministic 0 for native .bin checkpoints."
                )
            rng = np.random.default_rng(args.seed)
            heads = [rng.normal(0.0, 0.05, size=(obs_size, a)).astype(np.float32) for a in act_sizes]

        vec.reset()
        ep_returns = np.zeros(n_envs, dtype=np.float64)
        ep_lengths = np.zeros(n_envs, dtype=np.int64)
        done_returns = []
        done_lengths = []
        total_steps = 0
        t0 = time.perf_counter()

        while len(done_returns) < args.episodes:
            if torch is not None:
                with torch.no_grad():
                    obs_t = torch.from_numpy(obs_np).to(torch_dev, non_blocking=False)
                    logits_list, _, state = policy.forward_eval(obs_t, state)
                    if args.deterministic:
                        acts = torch.stack([lg.argmax(dim=-1) for lg in logits_list], dim=-1)
                    else:
                        acts = torch.stack(
                            [torch.distributions.Categorical(logits=lg).sample() for lg in logits_list],
                            dim=-1,
                        )
                    actions_np[:] = acts.cpu().numpy().astype(np.float32)
            else:
                for h_idx, w in enumerate(heads):
                    logits = obs_np @ w
                    if args.deterministic:
                        actions_np[:, h_idx] = np.argmax(logits, axis=-1).astype(np.float32)
                    else:
                        logits = logits - logits.max(axis=-1, keepdims=True)
                        probs = np.exp(logits)
                        probs /= probs.sum(axis=-1, keepdims=True)
                        cdf = np.cumsum(probs, axis=-1)
                        u = rng.random((n_envs, 1))
                        actions_np[:, h_idx] = (cdf < u).sum(axis=-1).astype(np.float32)

            vec.cpu_step(actions_np.ctypes.data)
            total_steps += n_envs

            ep_returns += rew_np
            ep_lengths += 1
            done_mask = term_np > 0.5
            if np.any(done_mask):
                for idx in np.flatnonzero(done_mask):
                    done_returns.append(float(ep_returns[idx]))
                    done_lengths.append(int(ep_lengths[idx]))
                    ep_returns[idx] = 0.0
                    ep_lengths[idx] = 0
                    if torch is not None and state is not None:
                        state[:, idx] = 0.0

        wall_s = time.perf_counter() - t0
        env_stats = vec.log()
    finally:
        vec.close()

    done_returns = done_returns[: args.episodes]
    done_lengths = done_lengths[: args.episodes]
    mean_ret = float(np.mean(done_returns)) if done_returns else 0.0
    std_ret = float(np.std(done_returns)) if done_returns else 0.0
    mean_len = float(np.mean(done_lengths)) if done_lengths else 0.0
    sps = total_steps / wall_s if wall_s > 0 else 0.0

    summary = {
        "eval_mode": 1,
        "liquid_radius": 0,
        "skip_dust": 0,
        "skip_dirty": 0,
        "tile_updates": cfg["env"]["tile_updates"],
        "env_mode": args.env_mode,
        "client": args.client,
        "episodes": len(done_returns),
        "num_envs": args.num_envs,
        "deterministic": args.deterministic,
        "mean_return": mean_ret,
        "std_return": std_ret,
        "mean_len": mean_len,
        "stall_steps": int(cfg["env"].get("stall_steps", 0)),
        "zero_obs": int(args.zero_obs),
        "errors": float(env_stats.get("err_rate", 0.0)),
        "sps": sps,
        "wall_s": wall_s,
    }
    if args.env_mode == 0:
        summary["mean_kills"] = float(env_stats.get("kills", 0.0))
        summary["mean_cells"] = float(env_stats.get("cells", 0.0))
    elif args.env_mode == 2:
        for k in BOSS_KEYS:
            summary[k] = float(env_stats.get(k, 0.0))
    else:
        milestone_keys = sorted(k for k in env_stats.keys() if k.startswith("milestone") or k.startswith("m_"))
        summary["mean_milestones"] = float(env_stats.get("milestones", 0.0))
        summary["milestone_rates"] = {k: float(env_stats[k]) for k in milestone_keys}
    return summary


def _eval_cuda_native(cfg, args):
    cfg["train"]["horizon"] = min(args.max_steps, 256)
    cfg["train"]["minibatch_size"] = cfg["train"]["horizon"]
    pufferl = _C.create_pufferl(cfg)
    try:
        if args.checkpoint:
            _C.load_weights(pufferl, args.checkpoint)
        t0 = time.perf_counter()
        steps0 = pufferl.global_step
        ep_returns = []
        ep_lengths = []
        kills_list = []
        cells_list = []
        err_list = []
        milestone_vals = []
        milestone_rates = {}
        boss_vals = {k: [] for k in BOSS_KEYS}

        n_done = 0
        while n_done < args.episodes:
            _C.rollouts(pufferl)
            # Use _C.log (resets per-env log counters each call, src/vecenv.h:726);
            # _C.eval_log is cumulative and would double-count episodes in this loop.
            lg = _C.log(pufferl)
            ev = lg.get("env", {})
            n_ep = int(ev.get("n", 0))
            if n_ep > 0:
                ret = float(ev.get("episode_return", 0.0))
                elen = float(ev.get("episode_length", 0.0))
                if math.isfinite(ret):
                    ep_returns.extend([ret] * n_ep)
                if math.isfinite(elen):
                    ep_lengths.extend([elen] * n_ep)
                if "kills" in ev and math.isfinite(ev["kills"]):
                    kills_list.extend([float(ev["kills"])] * n_ep)
                if "cells" in ev and math.isfinite(ev["cells"]):
                    cells_list.extend([float(ev["cells"])] * n_ep)
                if "err_rate" in ev and math.isfinite(ev["err_rate"]):
                    err_list.extend([float(ev["err_rate"])] * n_ep)
                if "milestones" in ev and math.isfinite(ev["milestones"]):
                    milestone_vals.extend([float(ev["milestones"])] * n_ep)
                for k, v in ev.items():
                    if (k.startswith("milestone") or k.startswith("m_")) and math.isfinite(v):
                        milestone_rates.setdefault(k, []).extend([float(v)] * n_ep)
                for k in BOSS_KEYS:
                    if k in ev and math.isfinite(ev[k]):
                        boss_vals[k].extend([float(ev[k])] * n_ep)
                n_done += n_ep

        wall_s = time.perf_counter() - t0
        total_steps = pufferl.global_step - steps0
    finally:
        _C.close(pufferl)

    mean_ret = float(np.mean(ep_returns[: args.episodes])) if ep_returns else 0.0
    std_ret = float(np.std(ep_returns[: args.episodes])) if ep_returns else 0.0
    mean_len = float(np.mean(ep_lengths[: args.episodes])) if ep_lengths else 0.0
    sps = total_steps / wall_s if wall_s > 0 else 0.0

    summary = {
        "eval_mode": 1,
        "liquid_radius": 0,
        "skip_dust": 0,
        "skip_dirty": 0,
        "tile_updates": cfg["env"]["tile_updates"],
        "env_mode": args.env_mode,
        "client": args.client,
        "episodes": min(n_done, args.episodes),
        "num_envs": args.num_envs,
        "deterministic": args.deterministic,
        "mean_return": mean_ret,
        "std_return": std_ret,
        "mean_len": mean_len,
        "stall_steps": int(cfg["env"].get("stall_steps", 0)),
        "zero_obs": int(args.zero_obs),
        "errors": float(np.mean(err_list[: args.episodes])) if err_list else 0.0,
        "sps": sps,
        "wall_s": wall_s,
    }
    if args.env_mode == 0:
        summary["mean_kills"] = float(np.mean(kills_list[: args.episodes])) if kills_list else 0.0
        summary["mean_cells"] = float(np.mean(cells_list[: args.episodes])) if cells_list else 0.0
    elif args.env_mode == 2:
        for k in BOSS_KEYS:
            vs = boss_vals[k][: args.episodes]
            summary[k] = float(np.mean(vs)) if vs else 0.0
    else:
        summary["mean_milestones"] = float(np.mean(milestone_vals[: args.episodes])) if milestone_vals else 0.0
        summary["milestone_rates"] = {
            k: float(np.mean(vs[: args.episodes])) for k, vs in sorted(milestone_rates.items())
        }
    return summary


def print_summary(summary):
    print("\n=== Full-Fidelity Eval Gate Summary ===")
    rows = [
        ("eval_mode", summary["eval_mode"]),
        ("fastpath", f"lr={summary['liquid_radius']} dust={summary['skip_dust']} dirty={summary['skip_dirty']}"),
        ("env_mode / client", f"{summary['env_mode']} / {summary['client']}"),
        ("zero_obs", summary.get("zero_obs", 0)),
        ("episodes / envs", f"{summary['episodes']} / {summary['num_envs']}"),
        ("mean_return", f"{summary['mean_return']:.4f} +/- {summary['std_return']:.4f}"),
        ("mean_len", f"{summary['mean_len']:.1f}"),
        ("errors", f"{summary['errors']:.4f}"),
        ("sps / wall_s", f"{summary['sps']:,.1f} / {summary['wall_s']:.2f}s"),
    ]
    if summary["env_mode"] == 0:
        rows.append(("mean_kills", f"{summary.get('mean_kills', 0.0):.3f}"))
        rows.append(("mean_cells", f"{summary.get('mean_cells', 0.0):.2f}"))
    elif summary["env_mode"] == 2:
        for k in BOSS_KEYS:
            rows.append((k, f"{summary.get(k, 0.0):.4f}"))
    else:
        rows.append(("mean_milestones", f"{summary.get('mean_milestones', 0.0):.3f}"))
        for k, v in summary.get("milestone_rates", {}).items():
            rows.append((k, f"{v:.3f}"))
    for k, v in rows:
        print(f"  {k:<20s} : {v}")
    print("\nJSON_SUMMARY " + json.dumps(summary, sort_keys=True))


def main():
    ap = argparse.ArgumentParser(description="Full-fidelity eval gate for Luminite")
    ap.add_argument("--checkpoint", default="", help="Path to .bin (CUDA native) or .pt (torch) checkpoint")
    ap.add_argument("--scenario", default="", help="Single scenario path override")
    ap.add_argument("--scenarios-file", default="", help="Scenarios file path override")
    ap.add_argument("--env-mode", type=int, choices=[0, 1, 2], default=0,
                    help="0=combat, 1=progression, 2=boss gauntlet")
    ap.add_argument("--config", default="",
                    help="Env YAML or INI config (default configs/prog_t0.yaml, configs/boss_eoc.yaml for --env-mode 2)")
    ap.add_argument("--boss-type", type=int, default=50,
                    help="env_mode 2 boss NPC type (50 King Slime, 4 EoC, 222 Queen Bee, 113 WoF)")
    ap.add_argument("--zero-obs", type=int, choices=[0, 1], default=0,
                    help="1 = zero every observation before the policy forward (blind-policy sanity)")
    ap.add_argument("--client", type=int, choices=[0, 1], default=0, help="0=server, 1=client")
    ap.add_argument("--num-envs", type=int, default=8)
    ap.add_argument("--num-buffers", type=int, default=2)
    ap.add_argument("--episodes", type=int, default=8)
    ap.add_argument("--max-steps", type=int, default=1000)
    ap.add_argument("--stall-steps", type=int, default=0,
                    help="env_mode 1: end an episode after this many steps without a new "
                         "milestone (0 = off, fixed --max-steps)")
    ap.add_argument("--device", default="cpu", help="cpu or cuda:X")
    ap.add_argument("--deterministic", type=int, choices=[0, 1], default=0)
    ap.add_argument("--full-tile-updates", action="store_true", help="Set tile_updates=1")
    ap.add_argument("--sim-backend", type=int, default=1)
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--json-out", default="", help="Optional path to write JSON summary")
    ap.add_argument("--record-best-trace", default="",
                    help="Write the best episode (actions, obs, info, milestones, seed, scenario) "
                         "as replay JSON here (env_mode 1: most milestones; env_mode 2: boss kill / "
                         "most boss HP removed; raw LTR1 kept at PATH.ltr)")
    args = ap.parse_args()
    if args.record_best_trace and args.env_mode not in (1, 2):
        ap.error("--record-best-trace needs --env-mode 1 or 2")
    if args.record_best_trace and os.path.exists(trace_bin_path(args)):
        os.remove(trace_bin_path(args))

    cfg = build_eval_config(args)
    use_cuda_native = (
        args.device.startswith("cuda")
        and hasattr(_C, "create_pufferl")
        and args.deterministic == 0
        and (not args.checkpoint or not (args.checkpoint.endswith(".pt") or args.checkpoint.endswith(".pth")))
    )
    if use_cuda_native:
        summary = _eval_cuda_native(cfg, args)
    else:
        summary = _eval_vecenv(cfg, args)

    print_summary(summary)
    if args.record_best_trace:
        tr = write_trace_json(args, summary)
        summary["best_trace"] = {
            "path": os.path.abspath(args.record_best_trace),
            "frames": tr["frames"],
            "milestone_names": tr["milestone_names"],
            "return": tr["return"],
            "seed": tr["seed"],
            "scenario": tr["scenario"],
        }
    if args.json_out:
        os.makedirs(os.path.dirname(os.path.abspath(args.json_out)), exist_ok=True)
        with open(args.json_out, "w") as f:
            json.dump(summary, f, indent=2, sort_keys=True)


if __name__ == "__main__":
    main()
