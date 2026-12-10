#!/usr/bin/env python3
"""Zero-cheat Boss Gauntlet trainer (env_mode=2) + strict full-fidelity holdout eval.

Trains on config/luminite_boss.ini (training fast paths allowed) and every
--eval-every-steps runs scripts/eval_full_fidelity.py on the unseen holdout
worlds with eval_mode=1, client=0, liquid_radius=0, skip_dust/dirty/light=0
and boss_hp_pct=100, plus a --zero-obs 1 blind-policy sanity eval. The best
checkpoint by holdout (boss_kill, then boss HP removed, then return) is saved
as best_holdout.bin, and its best unseen-holdout episode is recorded via
eval_full_fidelity.py --record-best-trace.

Reverse-HP curriculum: --hp-schedule 25:50:100 trains against a boss at 25%
HP until the training kill rate over the last --ratchet-window epochs reaches
--ratchet-kill-rate, then 50%, then 100%. boss_hp_pct is fixed at pool
creation, so a ratchet saves weights, recreates the trainer with the next HP
and reloads the weights (optimizer moments restart). --hp-schedule 100 trains
at full HP throughout. Holdout evals are always at 100% HP.

Needs libluminite_env.so built with TR_MT_HAS_BOSS; env_mode=2 fails closed
at pool creation otherwise.
"""
import argparse
import ast
import collections
import configparser
import json
import math
import os
import subprocess
import sys
import time


def _early_device():
    for i, a in enumerate(sys.argv[1:]):
        if a == "--device" and i + 2 < len(sys.argv):
            return sys.argv[i + 2]
        if a.startswith("--device="):
            return a.split("=", 1)[1]
    return "cuda:0"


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
    resolve_data_path,
    sections_to_pufferl_cfg,
)

BOSS_KEYS = ["boss_kill", "boss_hp_frac", "boss_dmg", "grapple_uses", "heal_uses"]


def parse_hp_schedule(s):
    hps = [int(x) for x in str(s).split(":") if x.strip()]
    if not hps or any(h < 1 or h > 100 for h in hps):
        raise ValueError(f"--hp-schedule {s!r}: values must be in [1, 100]")
    if any(b <= a for a, b in zip(hps, hps[1:])):
        raise ValueError(f"--hp-schedule {s!r}: must be strictly increasing")
    if hps[-1] != 100:
        raise ValueError(f"--hp-schedule {s!r}: must end at 100 (the holdout HP)")
    return hps


def config_path(args):
    if os.path.isabs(args.config) and os.path.exists(args.config):
        return args.config
    for base in (REPO_ROOT, TRAIN_ROOT):
        cand = os.path.join(base, args.config)
        if os.path.exists(cand):
            return cand
    return os.path.join(REPO_ROOT, args.config)


def build_train_config(args, hp_pct, total_timesteps):
    sections, _meta = load_config_sections(config_path(args), repo_root=REPO_ROOT)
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
    env["env_mode"] = 2
    env["zero_obs"] = 0
    env["goexplore_p"] = 0.0
    env["recycle_path"] = ""
    if args.boss_type is not None:
        env["boss_type"] = args.boss_type
    env["boss_hp_pct"] = int(hp_pct)
    env["seed"] = args.seed
    if args.train_file:
        env["scenarios_file"] = resolve_data_path(args.train_file, repo_root=REPO_ROOT)
    if args.max_steps is not None:
        env["max_steps"] = args.max_steps

    train = merged["train"]
    for key, val in (("learning_rate", args.lr), ("ent_coef", args.ent_coef),
                     ("ref_kl_coef", args.ref_kl_coef)):
        if val is not None:
            train[key] = val
    train["total_timesteps"] = int(total_timesteps)
    horizon = train["horizon"]
    if total_timesteps < num_envs * horizon:
        horizon = max(32, min(horizon, total_timesteps // max(1, num_envs)))
        train["horizon"] = horizon
    mb = train["minibatch_size"]
    if mb > horizon * num_envs or (mb % horizon) != 0:
        train["minibatch_size"] = horizon * min(num_envs, max(1, mb // max(1, horizon)))
    return merged


def eval_max_steps(args):
    if args.max_steps is not None:
        return int(args.max_steps)
    sections, meta = load_config_sections(config_path(args), repo_root=REPO_ROOT)
    eval_meta = meta.get("eval", {}) if isinstance(meta.get("eval"), dict) else {}
    return int(eval_meta.get("max_steps", sections.get("env", {}).get("max_steps", 2400)))


def run_holdout_eval(ckpt_path, json_out, args, zero_obs=0, trace_out=""):
    sections, _meta = load_config_sections(config_path(args), repo_root=REPO_ROOT)
    holdout_file = args.holdout_file or sections.get("env", {}).get("holdout_file", "")
    boss_type = args.boss_type if args.boss_type is not None else int(sections.get("env", {}).get("boss_type", 50))
    cmd = [
        sys.executable,
        os.path.join(TRAIN_ROOT, "scripts", "eval_full_fidelity.py"),
        "--checkpoint", ckpt_path,
        "--config", config_path(args),
        "--scenarios-file", resolve_data_path(holdout_file, repo_root=REPO_ROOT),
        "--env-mode", "2",
        "--boss-type", str(boss_type),
        "--client", "1",
        "--zero-obs", str(int(zero_obs)),
        "--num-envs", str(args.eval_num_envs),
        "--episodes", str(args.eval_episodes),
        "--max-steps", str(eval_max_steps(args)),
        "--device", args.device,
        "--seed", str(args.eval_seed),
        "--json-out", json_out,
    ]
    if trace_out:
        cmd += ["--record-best-trace", trace_out]
    subprocess.run(cmd, check=True)
    with open(json_out) as f:
        res = json.load(f)
    # Strict full-fidelity holdout contract (eval_full_fidelity.py also asserts these).
    for k, want in (("eval_mode", 1), ("liquid_radius", 0), ("skip_dust", 0), ("skip_dirty", 0)):
        if k in res and int(res[k]) != want:
            raise RuntimeError(f"holdout eval not full-fidelity: {k}={res[k]}")
    return res


def holdout_key(res):
    """Rank: kill rate, then actual boss damage dealt (immune to despawn), then return."""
    return (float(res.get("boss_kill", 0.0)),
            float(res.get("boss_dmg", 0.0)),
            float(res.get("mean_return", -math.inf)))


def main():
    ap = argparse.ArgumentParser(description="Boss Gauntlet (env_mode=2) trainer + full-fidelity holdout eval")
    ap.add_argument("--config", default="configs/boss_eoc.yaml")
    ap.add_argument("--device", default="cuda:0",
                    help="CUDA device; an inherited CUDA_VISIBLE_DEVICES wins (then cuda:0 = that GPU)")
    ap.add_argument("--out-dir", default=os.path.join(REPO_ROOT, "out", "train", "boss"))
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--eval-seed", type=int, default=1234)
    ap.add_argument("--total-timesteps", type=int, default=None)
    ap.add_argument("--num-envs", type=int, default=None, help="Override vec.total_agents (default: config)")
    ap.add_argument("--buffers", type=int, default=None, help="Override vec.num_buffers (default: config)")
    ap.add_argument("--max-steps", type=int, default=None, help="Override env.max_steps (default: config)")
    ap.add_argument("--boss-type", type=int, default=None,
                    help="50 King Slime, 4 Eye of Cthulhu, 222 Queen Bee, 113 Wall of Flesh (default: config)")
    ap.add_argument("--hp-schedule", default=None,
                    help="Reverse-HP curriculum, e.g. 25:50:100 (must end at 100); 100 = fixed full HP")
    ap.add_argument("--ratchet-kill-rate", type=float, default=0.5,
                    help="Advance to the next HP once mean train boss_kill over the window reaches this")
    ap.add_argument("--ratchet-window", type=int, default=20, help="Epochs averaged for the ratchet test")
    ap.add_argument("--train-file", default="")
    ap.add_argument("--holdout-file", default="")
    ap.add_argument("--eval-every-steps", type=int, default=5_000_000)
    ap.add_argument("--eval-episodes", type=int, default=32)
    ap.add_argument("--eval-num-envs", type=int, default=16)
    ap.add_argument("--no-zero-obs-eval", action="store_true", help="Skip the --zero-obs 1 sanity eval")
    ap.add_argument("--init-weights", default="", help="Optional .bin warm start")
    ap.add_argument("--lr", type=float, default=None, help="Override train.learning_rate")
    ap.add_argument("--ent-coef", type=float, default=None, help="Override train.ent_coef")
    ap.add_argument("--ref-kl-coef", type=float, default=None, help="Override train.ref_kl_coef")
    args = ap.parse_args()

    sections, meta = load_config_sections(config_path(args), repo_root=REPO_ROOT)
    boss_meta = meta.get("boss", {}) if isinstance(meta.get("boss"), dict) else {}
    if args.boss_type is None:
        args.boss_type = int(sections.get("env", {}).get("boss_type", 50))
    if args.total_timesteps is None:
        args.total_timesteps = int(sections.get("train", {}).get("total_timesteps", 100_000_000))
    hp_sched_str = args.hp_schedule or str(boss_meta.get("hp_schedule", "100"))
    hps = parse_hp_schedule(hp_sched_str)
    os.makedirs(args.out_dir, exist_ok=True)
    traj_path = os.path.join(args.out_dir, "trajectory.jsonl")
    latest_ckpt = os.path.join(args.out_dir, "latest.bin")
    ratchet_ckpt = os.path.join(args.out_dir, "ratchet.bin")
    best_ckpt = os.path.join(args.out_dir, "best_holdout.bin")
    eval_json = os.path.join(args.out_dir, "holdout_eval.json")
    zero_json = os.path.join(args.out_dir, "holdout_zero_obs.json")
    best_trace = os.path.join(args.out_dir, "best_holdout_trace.json")

    from nn import _C, validate_luminite_eval_cfg

    hp_idx = 0
    steps_total = 0
    best_key = None
    best_eval = None
    last_eval = None
    zero_eval = None
    next_eval_step = args.eval_every_steps if args.eval_every_steps > 0 else args.total_timesteps
    kill_window = collections.deque(maxlen=max(1, args.ratchet_window))
    epoch = 0
    t_start = time.perf_counter()
    init_weights = args.init_weights

    with open(traj_path, "w") as jf:
        while steps_total < args.total_timesteps:
            hp = hps[hp_idx]
            cfg = build_train_config(args, hp, args.total_timesteps - steps_total)
            validate_luminite_eval_cfg(cfg)
            pufferl = _C.create_pufferl(cfg)
            ratchet = False
            print(f"[boss] phase hp={hp}% boss_type={args.boss_type} from step {steps_total}", flush=True)
            try:
                if init_weights:
                    _C.load_weights(pufferl, init_weights)
                    if hasattr(_C, "snapshot_ref_anchor"):
                        _C.snapshot_ref_anchor(pufferl)
                _C.rollouts(pufferl)  # warmup (CUDA graph capture)
                _C.train(pufferl)
                _C.log(pufferl)
                steps0 = int(pufferl.global_step)
                cur_total = steps_total
                while cur_total < args.total_timesteps:
                    ep_t0 = time.perf_counter()
                    _C.rollouts(pufferl)
                    _C.train(pufferl)
                    lg = _C.log(pufferl)
                    epoch += 1
                    phase_steps = int(pufferl.global_step) - steps0
                    cur_total = steps_total + phase_steps
                    wall_s = time.perf_counter() - t_start
                    ev = lg.get("env", {})
                    pf = lg.get("perf", {})
                    boss = {k: float(ev[k]) for k in BOSS_KEYS if k in ev and math.isfinite(float(ev[k]))}
                    if "boss_kill" in boss:
                        kill_window.append(boss["boss_kill"])
                    rec = {
                        "epoch": epoch,
                        "steps": cur_total,
                        "boss_hp_pct": hp,
                        "wall_s": wall_s,
                        "epoch_s": time.perf_counter() - ep_t0,
                        "sps": cur_total / wall_s if wall_s > 0 else 0.0,
                        "perf": {k: float(pf.get(k, 0.0)) for k in ("rollout", "eval_env", "eval_gpu", "train")},
                        "train_return": float(ev.get("episode_return", 0.0)),
                        "train_len": float(ev.get("episode_length", 0.0)),
                        "train_err": float(ev.get("err_rate", 0.0)),
                        "boss": boss,
                    }

                    is_final = cur_total >= args.total_timesteps
                    if cur_total >= next_eval_step or is_final:
                        _C.save_weights(pufferl, latest_ckpt)
                        res = run_holdout_eval(latest_ckpt, eval_json, args)
                        last_eval = res
                        rec["holdout"] = {k: res.get(k) for k in BOSS_KEYS + ["mean_return", "mean_len", "errors", "sps"]}
                        if not args.no_zero_obs_eval:
                            zres = run_holdout_eval(latest_ckpt, zero_json, args, zero_obs=1)
                            zero_eval = zres
                            rec["holdout_zero_obs"] = {k: zres.get(k) for k in BOSS_KEYS + ["mean_return"]}
                        key = holdout_key(res)
                        if best_key is None or key > best_key:
                            best_key = key
                            best_eval = res
                            _C.save_weights(pufferl, best_ckpt)
                            # Re-run the new best checkpoint once to record its best holdout episode.
                            run_holdout_eval(best_ckpt, os.path.join(args.out_dir, "best_trace_eval.json"),
                                             args, trace_out=best_trace)
                            rec["new_best"] = True
                        while next_eval_step <= cur_total:
                            next_eval_step += max(1, args.eval_every_steps)

                    if (hp_idx + 1 < len(hps) and len(kill_window) == kill_window.maxlen
                            and sum(kill_window) / len(kill_window) >= args.ratchet_kill_rate):
                        rec["ratchet"] = {"from_hp": hp, "to_hp": hps[hp_idx + 1]}
                        ratchet = True

                    jf.write(json.dumps(rec, sort_keys=True) + "\n")
                    jf.flush()
                    if ratchet:
                        _C.save_weights(pufferl, ratchet_ckpt)
                        break
                steps_total = cur_total
            finally:
                _C.close(pufferl)
            if ratchet:
                hp_idx += 1
                init_weights = ratchet_ckpt
                kill_window.clear()
                print(f"[boss] ratchet -> hp={hps[hp_idx]}% at step {steps_total}", flush=True)
            else:
                break

    summary = {
        "steps": steps_total,
        "final_boss_hp_pct": hps[hp_idx],
        "hp_schedule": hps,
        "trajectory_jsonl": traj_path,
        "best_checkpoint": best_ckpt if os.path.exists(best_ckpt) else latest_ckpt,
        "best_trace": best_trace if os.path.exists(best_trace) else "",
        "best_holdout": best_eval,
        "last_holdout": last_eval,
        "last_holdout_zero_obs": zero_eval,
    }
    with open(os.path.join(args.out_dir, "summary.json"), "w") as f:
        json.dump(summary, f, indent=2, sort_keys=True)
    print(json.dumps({k: summary[k] for k in ("steps", "final_boss_hp_pct", "best_checkpoint", "best_trace")}),
          flush=True)


if __name__ == "__main__":
    main()
