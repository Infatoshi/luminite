#!/usr/bin/env python3
"""Multi-seed Go-Explore progression training + strict full-fidelity holdout eval runner.

Launches live GPU progression training on train.txt (env_mode=1) with optional
bc.cu warmstart weights (--init-weights), logs per-epoch JSONL trajectories
(SPS, phase timers, milestone reach rates, holdout full-fidelity evals), and
saves the best checkpoint ranked by full-fidelity holdout milestones.
"""
import argparse
import ast
import configparser
import json
import math
import os
import subprocess
import sys
import tempfile
import time


def _early_device():
    for i, a in enumerate(sys.argv[1:]):
        if a == "--device" and i + 2 < len(sys.argv):
            return sys.argv[i + 2]
        if a.startswith("--device="):
            return a.split("=", 1)[1]
    return "cuda:0"


if "--worker-run" in sys.argv:
    _DEV = _early_device()
    if _DEV.startswith("cuda:") and "CUDA_VISIBLE_DEVICES" not in os.environ:
        # An inherited CUDA_VISIBLE_DEVICES (e.g. =3 on a shared host) always wins.
        os.environ["CUDA_VISIBLE_DEVICES"] = _DEV.split(":", 1)[1]

TRAIN_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSRC_ROOT = os.path.dirname(TRAIN_ROOT)
REPO_ROOT = os.path.dirname(CSRC_ROOT)
sys.path.insert(0, CSRC_ROOT)

from nn.config_bridge import (  # noqa: E402
    load_config_sections,
    parse_ini,
    resolve_data_path,
    sections_to_pufferl_cfg,
)


def resolve_config_path(cfg_arg):
    if os.path.isabs(cfg_arg) and os.path.exists(cfg_arg):
        return cfg_arg
    for base in (REPO_ROOT, TRAIN_ROOT):
        cand = os.path.join(base, cfg_arg)
        if os.path.exists(cand):
            return cand
    raise FileNotFoundError(f"Config file not found: {cfg_arg}")


def build_train_config(args, seed):
    prog_cfg_path = resolve_config_path(args.config)
    sections, _meta = load_config_sections(prog_cfg_path, repo_root=REPO_ROOT)
    merged = sections_to_pufferl_cfg(sections)

    merged["env_name"] = "luminite"
    merged["rank"] = 0
    merged["world_size"] = 1
    merged["gpu_id"] = 0
    merged["nccl_id"] = b""
    merged["profile"] = False
    merged["cudagraphs"] = merged.get("cudagraphs", 2)
    merged["reset_state"] = False

    if args.num_envs is not None:
        merged["vec"]["total_agents"] = args.num_envs
    if args.buffers is not None:
        merged["vec"]["num_buffers"] = args.buffers
    num_envs = int(merged["vec"]["total_agents"])

    env = merged["env"]
    env["sim_backend"] = 1
    env["eval_mode"] = 0
    env["env_mode"] = 1
    if args.max_steps is not None:
        env["max_steps"] = args.max_steps
    # Training stall horizon (holdout evals keep the fixed max_steps episode so
    # mean milestones stay comparable with earlier runs).
    if args.stall_steps is not None:
        env["stall_steps"] = args.stall_steps
    env["seed"] = seed
    if args.train_file:
        env["scenarios_file"] = resolve_data_path(args.train_file, repo_root=REPO_ROOT)
    if args.goexplore_p is not None:
        env["goexplore_p"] = args.goexplore_p
    if args.goexplore_decay is not None:
        env["goexplore_decay"] = args.goexplore_decay
    if args.skip_light is not None:
        env["skip_light"] = int(args.skip_light)
    if args.recycle_min_stage >= 0:
        env["recycle_path"] = recycle_path_for(args)
        env["recycle_min_stage"] = max(0, args.recycle_min_stage)
        env["recycle_max_eps"] = args.recycle_max_eps
        env["recycle_flush_every"] = args.recycle_flush_every
    else:
        env["recycle_path"] = ""

    train = merged["train"]
    for key, val in (("learning_rate", args.lr), ("ref_kl_coef", args.ref_kl_coef),
                     ("ref_kl_end", args.ref_kl_end), ("ref_kl_anneal_steps", args.ref_kl_anneal_steps),
                     ("ent_coef", args.ent_coef), ("ent_target", args.ent_target),
                     ("critic_warmup_epochs", args.critic_warmup_epochs)):
        if val is not None:
            train[key] = val

    total_timesteps = args.total_timesteps if args.total_timesteps is not None else int(train.get("total_timesteps", 50_000_000))
    merged["train"]["total_timesteps"] = total_timesteps
    horizon = merged["train"]["horizon"]
    if total_timesteps < num_envs * horizon:
        horizon = max(32, min(horizon, total_timesteps // max(1, num_envs)))
        merged["train"]["horizon"] = horizon
    mb = merged["train"]["minibatch_size"]
    if mb > horizon * num_envs or (mb % horizon) != 0:
        merged["train"]["minibatch_size"] = horizon * min(
            num_envs, max(1, mb // max(1, horizon))
        )
    return merged


def recycle_path_for(args):
    if args.recycle_path:
        return args.recycle_path
    return os.path.join(args.seed_out_dir or tempfile.gettempdir(), "recycle.lbc")


def lbc1_info(path):
    """(num_eps, obs_dim, num_atns, total_frames) of an LBC1 file, or None."""
    import struct
    try:
        with open(path, "rb") as f:
            hdr = f.read(64)
    except OSError:
        return None
    if len(hdr) != 64 or hdr[:4] != b"LBC1":
        return None
    _ver, n_eps, obs_dim, num_atns = struct.unpack_from("<4I", hdr, 4)
    (frames,) = struct.unpack_from("<Q", hdr, 56)
    return n_eps, obs_dim, num_atns, frames


def read_lbc1(path):
    import numpy as np
    with open(path, "rb") as f:
        hdr = f.read(64)
        info = lbc1_info(path)
        n_eps, obs_dim, num_atns, frames = info
        offs = np.frombuffer(f.read(8 * (n_eps + 1)), dtype=np.int64)
        obs = np.frombuffer(f.read(4 * frames * obs_dim), dtype=np.float32).reshape(frames, obs_dim)
        act = np.frombuffer(f.read(frames * num_atns), dtype=np.uint8).reshape(frames, num_atns)
    return hdr, offs, obs, act


def merge_lbc1(paths_and_caps, out_path):
    """Concatenate LBC1 files (each capped at max_eps, 0 = all) into out_path atomically.
    All inputs must share obs_dim / num_atns / act_sizes."""
    import struct
    import numpy as np
    hdr0 = None
    obs_parts, act_parts, lens = [], [], []
    for path, cap in paths_and_caps:
        hdr, offs, obs, act = read_lbc1(path)
        if hdr0 is None:
            hdr0 = hdr
        elif hdr[12:52] != hdr0[12:52]:
            raise ValueError(f"LBC1 shape mismatch merging {path}")
        n = len(offs) - 1
        if cap > 0:
            n = min(n, cap)
        end = int(offs[n])
        obs_parts.append(obs[:end])
        act_parts.append(act[:end])
        lens.extend(int(offs[e + 1] - offs[e]) for e in range(n))
    offs = np.zeros(len(lens) + 1, dtype=np.int64)
    offs[1:] = np.cumsum(lens)
    hdr = bytearray(hdr0)
    struct.pack_into("<I", hdr, 8, len(lens))
    struct.pack_into("<Q", hdr, 56, int(offs[-1]))
    tmp = f"{out_path}.tmp.{os.getpid()}"
    with open(tmp, "wb") as f:
        f.write(bytes(hdr))
        f.write(offs.tobytes())
        for o in obs_parts:
            f.write(np.ascontiguousarray(o).tobytes())
        for a in act_parts:
            f.write(np.ascontiguousarray(a).tobytes())
    os.replace(tmp, out_path)
    return len(lens), int(offs[-1])


def goexplore_p_at(start_p, end_p, anneal_steps, steps_done):
    """Linear goexplore_p anneal from start_p to end_p over anneal_steps."""
    if anneal_steps <= 0 or end_p is None:
        return start_p
    frac = min(1.0, max(0.0, steps_done / float(anneal_steps)))
    return start_p + (end_p - start_p) * frac


def run_distill(_C, pufferl, args, seed_dir, steps_done):
    """Self-distill recycled advance-only frontier episodes back into the t=0 policy.
    Returns a JSON-able record, or None when the recycle file is not ready."""
    rpath = recycle_path_for(args)
    info = lbc1_info(rpath)
    if info is None or info[0] < args.distill_min_eps:
        return {"skipped": True, "recycle_eps": info[0] if info else 0}
    train_path = rpath
    if args.bc_starter:
        train_path = os.path.join(seed_dir, "distill_mix.lbc")
        # Snapshot the live recycle file first: the env writer may rename over it.
        snap = os.path.join(seed_dir, "recycle_snapshot.lbc")
        import shutil
        shutil.copyfile(rpath, snap)
        n_mix, f_mix = merge_lbc1([(snap, 0), (args.bc_starter, args.bc_starter_max_eps)], train_path)
    res = _C.bc_train(
        pufferl, train_path, epochs=args.distill_epochs, lr=args.distill_lr,
        press_weight=4.0, rare_weight=6.0, rare_freq=0.05, max_eps=0, snapshot_anchor=False,
    )
    if hasattr(_C, "snapshot_ref_anchor"):
        _C.snapshot_ref_anchor(pufferl)
    out = {k: (list(v) if isinstance(v, (list, tuple)) else v) for k, v in dict(res).items()}
    out.update({"step": steps_done, "path": train_path, "recycle_eps": info[0], "recycle_frames": info[3]})
    print(f"[goexplore_prog] distill @ {steps_done}: {out}", flush=True)
    return out


def eval_max_steps(args):
    """Holdout episode length: --max-steps override, else the config's eval/env max_steps."""
    if args.max_steps is not None:
        return int(args.max_steps)
    cfg_path = resolve_config_path(args.config)
    sections, meta = load_config_sections(cfg_path, repo_root=REPO_ROOT)
    eval_meta = meta.get("eval", {}) if isinstance(meta.get("eval"), dict) else {}
    return int(eval_meta.get("max_steps", sections.get("env", {}).get("max_steps", 2000)))


def run_holdout_eval(ckpt_path, eval_json, args, seed):
    cfg_path = resolve_config_path(args.config)
    sections, meta = load_config_sections(cfg_path, repo_root=REPO_ROOT)
    eval_meta = meta.get("eval", {}) if isinstance(meta.get("eval"), dict) else {}
    holdout_file = args.holdout_file or sections.get("env", {}).get("holdout_file", "")
    eval_client = int(eval_meta.get("client", 0))
    eval_cmd = [
        sys.executable,
        os.path.join(TRAIN_ROOT, "scripts", "eval_full_fidelity.py"),
        "--checkpoint", ckpt_path,
        "--config", cfg_path,
        "--scenarios-file", resolve_data_path(holdout_file, repo_root=REPO_ROOT),
        "--env-mode", "1",
        "--client", str(eval_client),
        "--num-envs", str(args.eval_num_envs),
        "--episodes", str(args.eval_episodes),
        "--max-steps", str(eval_max_steps(args)),
        "--device", args.device,
        "--seed", str(seed),
        "--json-out", eval_json,
    ]
    subprocess.run(eval_cmd, check=True)
    with open(eval_json) as f:
        return json.load(f)


def run_worker(args):
    from nn import _C, validate_luminite_eval_cfg

    seed = args.seed
    seed_dir = args.seed_out_dir
    os.makedirs(seed_dir, exist_ok=True)
    traj_path = os.path.join(seed_dir, "trajectory.jsonl")
    latest_ckpt = os.path.join(seed_dir, "latest.bin")
    best_ckpt = os.path.join(seed_dir, "best_holdout.bin")
    best_ret_ckpt = os.path.join(seed_dir, "best_return.bin")
    # Full training state (master weights + Muon momentum + ref anchor) beside each .bin.
    latest_state = os.path.join(seed_dir, "latest.state")
    best_state = os.path.join(seed_dir, "best_holdout.state")
    best_ret_state = os.path.join(seed_dir, "best_return.state")
    has_state = hasattr(_C, "save_state")
    eval_json = os.path.join(seed_dir, "holdout_eval.json")

    cfg = build_train_config(args, seed)
    validate_luminite_eval_cfg(cfg)

    pufferl = _C.create_pufferl(cfg)
    best_milestones = -1.0
    best_return = -float("inf")
    best_ret_only = -float("inf")
    best_eval = None
    last_eval = None

    try:
        if args.resume_state:
            st = _C.load_state(pufferl, args.resume_state)
            print(f"[goexplore_prog] resume_state {args.resume_state}: {st}", flush=True)
            if args.refresh_ref_anchor or not st.get("ref_restored", False):
                if hasattr(_C, "snapshot_ref_anchor"):
                    _C.snapshot_ref_anchor(pufferl)
                    print("[goexplore_prog] ref anchor re-snapshotted from resumed weights", flush=True)
        elif args.init_weights:
            _C.load_weights(pufferl, args.init_weights)
            if hasattr(_C, "snapshot_ref_anchor"):
                _C.snapshot_ref_anchor(pufferl)
        elif args.bc_file:
            bc_res = _C.bc_train(
                pufferl,
                args.bc_file,
                epochs=args.bc_epochs,
                lr=args.bc_lr,
                press_weight=4.0,
                rare_weight=6.0,
                rare_freq=0.05,
                max_eps=0,
                snapshot_anchor=True,
            )
            print(f"[goexplore_prog] bc_train: {bc_res}", flush=True)

        # Warmup (CUDA graph capture)
        _C.rollouts(pufferl)
        _C.train(pufferl)
        _C.log(pufferl)

        steps0 = pufferl.global_step
        total_timesteps = int(cfg["train"]["total_timesteps"])
        t0 = time.perf_counter()
        next_eval_step = args.eval_every_steps if args.eval_every_steps > 0 else total_timesteps
        next_distill_step = args.distill_every_steps if args.distill_every_steps > 0 else None
        has_set_param = hasattr(_C, "set_env_param")
        cfg_sections, _ = load_config_sections(resolve_config_path(args.config), repo_root=REPO_ROOT)
        cfg_env_raw = cfg_sections.get("env", {})
        ge_start_p = float(cfg["env"].get("goexplore_p", 0.5))
        ge_end_p = args.goexplore_p_end if args.goexplore_p_end is not None else cfg_env_raw.get("goexplore_p_end", None)
        ge_anneal = args.goexplore_anneal_steps if args.goexplore_anneal_steps is not None else int(cfg_env_raw.get("goexplore_anneal_steps", 0))
        if ge_anneal > 0 and not has_set_param:
            print("[goexplore_prog] warn: _C.set_env_param missing; goexplore_p anneal disabled", flush=True)
        cur_ge_p = ge_start_p
        epoch = 0

        with open(traj_path, "w") as jf:
            while (pufferl.global_step - steps0) < total_timesteps:
                ep_t0 = time.perf_counter()
                _C.rollouts(pufferl)
                _C.train(pufferl)
                lg = _C.log(pufferl)
                epoch += 1

                steps_done = int(pufferl.global_step - steps0)
                wall_s = time.perf_counter() - t0
                ep_wall_s = time.perf_counter() - ep_t0
                pf = lg.get("perf", {})
                ev = lg.get("env", {})

                milestones = {
                    k: float(v)
                    for k, v in ev.items()
                    if (k == "milestones" or k == "max_milestones" or k.startswith("milestone") or k.startswith("m_"))
                    and math.isfinite(float(v))
                }
                ge_stats = {
                    k: float(ev[k])
                    for k in ("ge_cells", "ge_max_tier", "ge_ram_mb", "ge_samples", "recycle_eps", "recycle_ring")
                    if k in ev and math.isfinite(float(ev[k]))
                }
                if has_set_param and ge_anneal > 0:
                    new_p = goexplore_p_at(ge_start_p, ge_end_p, ge_anneal, steps_done)
                    if abs(new_p - cur_ge_p) > 1e-6:
                        _C.set_env_param("goexplore_p", new_p)
                        cur_ge_p = new_p
                ge_stats["goexplore_p"] = cur_ge_p
                # Fresh t=0 episodes only (no archive restore): the transfer metric.
                t0_stats = {
                    "milestones": float(ev.get("t0_milestones", 0.0)),
                    "frac": float(ev.get("t0_frac", 0.0)),
                }
                rec = {
                    "seed": seed,
                    "epoch": epoch,
                    "steps": steps_done,
                    "wall_s": wall_s,
                    "epoch_s": ep_wall_s,
                    "sps": steps_done / wall_s if wall_s > 0 else 0.0,
                    "perf": {k: float(pf.get(k, 0.0)) for k in ("rollout", "eval_env", "eval_gpu", "train")},
                    "train_return": float(ev.get("episode_return", 0.0)) if ev else 0.0,
                    "milestones": milestones,
                    "goexplore": ge_stats,
                    "t0": t0_stats,
                }

                is_final = steps_done >= total_timesteps
                if next_distill_step is not None and steps_done >= next_distill_step:
                    rec["distill"] = run_distill(_C, pufferl, args, seed_dir, steps_done)
                    while next_distill_step <= steps_done:
                        next_distill_step += args.distill_every_steps
                if steps_done >= next_eval_step or is_final:
                    _C.save_weights(pufferl, latest_ckpt)
                    if has_state:
                        _C.save_state(pufferl, latest_state)
                    holdout = run_holdout_eval(latest_ckpt, eval_json, args, seed)
                    last_eval = holdout
                    rec["holdout"] = {
                        "mean_milestones": holdout.get("mean_milestones", 0.0),
                        "mean_return": holdout.get("mean_return", 0.0),
                        "milestone_rates": holdout.get("milestone_rates", {}),
                        "sps": holdout.get("sps", 0.0),
                    }
                    hm = float(holdout.get("mean_milestones", 0.0))
                    hr = float(holdout.get("mean_return", 0.0))
                    step_ckpt = os.path.join(seed_dir, f"eval_{steps_done // 1_000_000}M.bin")
                    _C.save_weights(pufferl, step_ckpt)
                    if hm > best_milestones or (hm == best_milestones and hr > best_return):
                        best_milestones = hm
                        best_return = hr
                        best_eval = holdout
                        _C.save_weights(pufferl, best_ckpt)
                        if has_state:
                            _C.save_state(pufferl, best_state)
                    if hr > best_ret_only:
                        best_ret_only = hr
                        _C.save_weights(pufferl, best_ret_ckpt)
                        if has_state:
                            _C.save_state(pufferl, best_ret_state)
                    if args.eval_every_steps > 0:
                        while next_eval_step <= steps_done:
                            next_eval_step += args.eval_every_steps

                jf.write(json.dumps(rec, sort_keys=True) + "\n")
                jf.flush()
    finally:
        _C.close(pufferl)

    summary = {
        "seed": seed,
        "steps": int(steps_done) if "steps_done" in locals() else 0,
        "trajectory_jsonl": traj_path,
        "best_checkpoint": best_ckpt if os.path.exists(best_ckpt) else latest_ckpt,
        "best_holdout": best_eval,
        "last_holdout": last_eval,
    }
    with open(args.worker_json_out, "w") as f:
        json.dump(summary, f, indent=2, sort_keys=True)


def parse_seeds(args):
    if args.seeds.strip():
        return [int(s.strip()) for s in args.seeds.split(",") if s.strip()]
    return [args.seed]


def main():
    ap = argparse.ArgumentParser(
        description="Multi-seed Go-Explore progression trainer + full-fidelity holdout eval runner"
    )
    ap.add_argument("--config", default="configs/prog_t0.yaml", help="YAML or INI config path")
    ap.add_argument("--device", default="cuda:0", help="CUDA device (e.g. cuda:0)")
    ap.add_argument("--total-timesteps", type=int, default=None)
    ap.add_argument("--num-envs", type=int, default=None, help="Override vec.total_agents (default: config)")
    ap.add_argument("--buffers", type=int, default=None, help="Override vec.num_buffers (default: config)")
    ap.add_argument("--max-steps", type=int, default=None, help="Override env.max_steps (default: config)")
    ap.add_argument("--stall-steps", type=int, default=None,
                    help="End a training episode after this many steps without a new milestone "
                         "(0 = off); every armed Go-Explore restore gets a fresh window")
    ap.add_argument("--eval-every-steps", type=int, default=2_000_000)
    ap.add_argument("--eval-episodes", type=int, default=16)
    ap.add_argument("--eval-num-envs", type=int, default=8)
    ap.add_argument(
        "--holdout-file",
        default="",
        help="Full-fidelity holdout scenarios file (default: config env.holdout_file)",
    )
    ap.add_argument(
        "--train-file",
        default="",
        help="Training scenarios file (default: config env.scenarios_file)",
    )
    ap.add_argument("--init-weights", default="", help="Optional bc.cu warmstart .bin weights")
    ap.add_argument("--resume-state", default="",
                    help="Resume full .state (weights + Muon momentum + ref anchor); replaces --init-weights/--bc-file")
    ap.add_argument("--refresh-ref-anchor", type=int, choices=[0, 1], default=0,
                    help="With --resume-state: 1 = re-snapshot the ref anchor from resumed weights "
                         "(always done when the state file has no anchor)")
    ap.add_argument("--critic-warmup-epochs", type=int, default=None,
                    help="Override train.critic_warmup_epochs (critic-only PPO epochs before actor updates)")
    ap.add_argument("--ref-kl-end", type=float, default=None, help="Override train.ref_kl_end")
    ap.add_argument("--ref-kl-anneal-steps", type=int, default=None,
                    help="Override train.ref_kl_anneal_steps (0 = constant ref_kl_coef floor)")
    ap.add_argument("--bc-file", default="", help="Optional LBC1 file for in-process _C.bc_train warmstart")
    ap.add_argument("--bc-epochs", type=int, default=10, help="BC warmstart epochs when --bc-file is set")
    ap.add_argument("--bc-lr", type=float, default=0.003, help="BC warmstart learning rate")
    ap.add_argument("--goexplore-p", type=float, default=None, help="Archive reset probability (default: config)")
    ap.add_argument("--goexplore-p-end", type=float, default=None,
                    help="Final goexplore_p for linear annealing (default: config)")
    ap.add_argument("--goexplore-anneal-steps", type=int, default=None,
                    help="Steps over which goexplore_p anneals to --goexplore-p-end (default: config)")
    ap.add_argument("--lr", type=float, default=None, help="Override train.learning_rate")
    ap.add_argument("--ref-kl-coef", type=float, default=None, help="Override train.ref_kl_coef")
    ap.add_argument("--ent-coef", type=float, default=None, help="Override train.ent_coef")
    ap.add_argument("--ent-target", type=float, default=None, help="Override train.ent_target")
    ap.add_argument("--skip-light", type=int, choices=[0, 1], default=None,
                    help="Training-only skip_light fast path (needs TR_MT_HAS_SKIP_LIGHT lib; default: ini)")
    ap.add_argument("--recycle-min-stage", type=int, default=-1,
                    help="Enable advance-only LBC1 recycling at this min end_stage (-1 = off)")
    ap.add_argument("--recycle-path", default="", help="Recycle LBC1 path (default <seed_dir>/recycle.lbc)")
    ap.add_argument("--recycle-max-eps", type=int, default=256, help="Recycle ring capacity (episodes)")
    ap.add_argument("--recycle-flush-every", type=int, default=8, help="Ring inserts per LBC1 rewrite")
    ap.add_argument("--distill-every-steps", type=int, default=0,
                    help="Every N steps, bc_train on the recycled LBC1 + refresh the ref anchor (0 = off)")
    ap.add_argument("--distill-epochs", type=int, default=2)
    ap.add_argument("--distill-lr", type=float, default=0.001)
    ap.add_argument("--distill-min-eps", type=int, default=8, help="Min recycled episodes before distilling")
    ap.add_argument("--bc-starter", default="", help="Starter LBC1 mixed into every distillation pass")
    ap.add_argument("--bc-starter-max-eps", type=int, default=0, help="Cap starter episodes per mix (0 = all)")
    ap.add_argument("--goexplore-decay", type=float, default=None, help="Frontier tier rank decay (default: config)")
    ap.add_argument("--seed", type=int, default=42, help="Single seed (when --seeds is empty)")
    ap.add_argument("--seeds", default="", help="Comma-separated seeds for multi-seed sweep")
    ap.add_argument("--out-dir", default="", help="Output directory for checkpoints and JSONL logs")
    # Internal worker flags
    ap.add_argument("--worker-run", action="store_true", help=argparse.SUPPRESS)
    ap.add_argument("--seed-out-dir", default="", help=argparse.SUPPRESS)
    ap.add_argument("--worker-json-out", default="", help=argparse.SUPPRESS)
    args = ap.parse_args()

    if args.resume_state and (args.init_weights or args.bc_file):
        ap.error("--resume-state is exclusive with --init-weights / --bc-file")

    if args.worker_run:
        run_worker(args)
        return

    out_dir = args.out_dir or tempfile.mkdtemp(prefix="goexplore_prog_")
    os.makedirs(out_dir, exist_ok=True)
    seeds = parse_seeds(args)

    seed_results = []
    for seed in seeds:
        seed_dir = os.path.join(out_dir, f"seed_{seed}")
        worker_json = os.path.join(seed_dir, "summary.json")
        cmd = [
            sys.executable, __file__,
            "--worker-run",
            "--config", args.config,
            "--device", args.device,
        ]
        if args.total_timesteps is not None:
            cmd += ["--total-timesteps", str(args.total_timesteps)]
        for flag, val in (("--num-envs", args.num_envs), ("--buffers", args.buffers),
                          ("--max-steps", args.max_steps), ("--skip-light", args.skip_light),
                          ("--stall-steps", args.stall_steps)):
            if val is not None:
                cmd += [flag, str(val)]
        cmd += [
            "--eval-every-steps", str(args.eval_every_steps),
            "--eval-episodes", str(args.eval_episodes),
            "--eval-num-envs", str(args.eval_num_envs),
            "--seed", str(seed),
            "--seed-out-dir", seed_dir,
            "--worker-json-out", worker_json,
        ]
        for flag, val in (("--goexplore-p", args.goexplore_p), ("--goexplore-decay", args.goexplore_decay),
                          ("--goexplore-anneal-steps", args.goexplore_anneal_steps)):
            if val is not None:
                cmd += [flag, str(val)]
        if args.holdout_file:
            cmd += ["--holdout-file", args.holdout_file]
        if args.train_file:
            cmd += ["--train-file", args.train_file]
        if args.resume_state:
            cmd += ["--resume-state", args.resume_state, "--refresh-ref-anchor", str(args.refresh_ref_anchor)]
        if args.init_weights:
            cmd += ["--init-weights", args.init_weights]
        if args.bc_file:
            cmd += ["--bc-file", args.bc_file, "--bc-epochs", str(args.bc_epochs), "--bc-lr", str(args.bc_lr)]
        for flag, val in (("--goexplore-p-end", args.goexplore_p_end), ("--lr", args.lr),
                          ("--ref-kl-coef", args.ref_kl_coef), ("--ent-coef", args.ent_coef),
                          ("--ent-target", args.ent_target), ("--ref-kl-end", args.ref_kl_end),
                          ("--ref-kl-anneal-steps", args.ref_kl_anneal_steps),
                          ("--critic-warmup-epochs", args.critic_warmup_epochs)):
            if val is not None:
                cmd += [flag, str(val)]
        cmd += [
            "--recycle-min-stage", str(args.recycle_min_stage),
            "--recycle-max-eps", str(args.recycle_max_eps),
            "--recycle-flush-every", str(args.recycle_flush_every),
            "--distill-every-steps", str(args.distill_every_steps),
            "--distill-epochs", str(args.distill_epochs),
            "--distill-lr", str(args.distill_lr),
            "--distill-min-eps", str(args.distill_min_eps),
            "--bc-starter-max-eps", str(args.bc_starter_max_eps),
        ]
        if args.recycle_path:
            # One file per seed so concurrent / sequential seeds never share a ring.
            root, ext = os.path.splitext(args.recycle_path)
            cmd += ["--recycle-path", f"{root}_seed{seed}{ext or '.lbc'}" if len(seeds) > 1 else args.recycle_path]
        if args.bc_starter:
            cmd += ["--bc-starter", args.bc_starter]

        print(f"[goexplore_prog] launching seed={seed} -> {seed_dir}", flush=True)
        subprocess.run(cmd, check=True)
        with open(worker_json) as f:
            seed_results.append(json.load(f))

    agg = {
        "seeds": seeds,
        "results": seed_results,
    }
    agg_path = os.path.join(out_dir, "summary.json")
    with open(agg_path, "w") as f:
        json.dump(agg, f, indent=2, sort_keys=True)
    print(f"[goexplore_prog] finished {len(seeds)} seed(s); summary: {agg_path}", flush=True)


if __name__ == "__main__":
    main()
