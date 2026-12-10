#!/usr/bin/env python3
"""Online DAgger trajectory collector using native train/_C + prog_teacher.h."""

import argparse
import os
import sys
import time

CSRC_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
REPO_ROOT = os.path.dirname(CSRC_ROOT)
if CSRC_ROOT not in sys.path:
    sys.path.insert(0, CSRC_ROOT)

from nn import _C  # noqa: E402
from nn.config_bridge import (  # noqa: E402
    load_config_sections,
    resolve_data_path,
    sections_to_pufferl_cfg,
)


def main():
    ap = argparse.ArgumentParser(description="Collect online DAgger LBC1 trajectories via native C/CUDA rollouts")
    ap.add_argument("--config", required=True, help="YAML or INI config path")
    ap.add_argument("--checkpoint", required=True, help="Student policy .bin weights")
    ap.add_argument("--scenarios-file", required=True, help="Training scenarios list file")
    ap.add_argument("--out", required=True, help="Output LBC1 path")
    ap.add_argument("--episodes", type=int, default=96, help="DAgger episodes to record")
    ap.add_argument("--beta", type=float, default=0.25, help="Per-step teacher execution probability")
    ap.add_argument("--num-envs", type=int, default=16, help="Parallel envs")
    ap.add_argument("--num-buffers", type=int, default=2, help="Async buffer groups")
    ap.add_argument("--n-threads", type=int, default=4, help="Sim threads per buffer group")
    ap.add_argument("--max-steps", type=int, default=6000, help="Agent steps per episode")
    ap.add_argument("--stall-steps", type=int, default=1500, help="Stall cutoff in agent steps")
    ap.add_argument("--client", type=int, choices=[0, 1], default=1, help="0=headless, 1=client-faithful")
    ap.add_argument("--skip-light", type=int, choices=[0, 1], default=0, help="0=full lighting, 1=skip light")
    ap.add_argument("--wood-target", type=int, default=48, help="Teacher wood target base (randomized +0..12)")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--device", default="cuda:0")
    args = ap.parse_args()

    sections, _ = load_config_sections(args.config, repo_root=REPO_ROOT)
    cfg = sections_to_pufferl_cfg(sections)
    cfg["env_name"] = "luminite"
    cfg["rank"] = 0
    cfg["world_size"] = 1
    cfg["gpu_id"] = 0
    cfg["nccl_id"] = b""
    cfg["profile"] = False
    cfg["cudagraphs"] = -1
    cfg["reset_state"] = False

    cfg["vec"]["total_agents"] = args.num_envs
    cfg["vec"]["num_buffers"] = args.num_buffers
    cfg["vec"]["num_threads"] = max(2, args.n_threads)

    env = cfg["env"]
    env["env_mode"] = 1
    env["sim_backend"] = 1
    env["eval_mode"] = 0
    env["passthrough_reset"] = 0
    env["n_threads"] = args.n_threads
    env["scenarios_file"] = resolve_data_path(args.scenarios_file, repo_root=REPO_ROOT)
    env["client_mode"] = args.client
    env["skip_light"] = args.skip_light
    env["skip_dust"] = 0 if args.client else 1
    env["skip_dirty"] = 0 if args.client else 1
    env["liquid_radius"] = 0 if args.client else 200
    env["max_steps"] = args.max_steps
    env["stall_steps"] = args.stall_steps
    env["goexplore_p"] = 0.0
    env["seed"] = args.seed
    env["recycle_path"] = ""
    env["dagger_path"] = os.path.abspath(args.out)
    env["dagger_beta"] = float(args.beta)
    env["dagger_max_eps"] = int(args.episodes)
    env["dagger_wood_target"] = int(args.wood_target)

    cfg["train"]["horizon"] = 256
    cfg["train"]["minibatch_size"] = 256
    cfg["train"]["seed"] = args.seed

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    pufferl = _C.create_pufferl(cfg)
    try:
        _C.load_weights(pufferl, os.path.abspath(args.checkpoint))
        t0 = time.perf_counter()
        steps0 = pufferl.global_step
        done_eps = 0
        # Roll out until dagger_max_eps clean episodes are recorded (check via extra margin
        # for dropped errors; once dg_full triggers, the final flush already completed).
        target_eps = args.episodes + max(8, args.num_envs)
        while done_eps < target_eps:
            _C.rollouts(pufferl)
            lg = _C.log(pufferl)
            ev = lg.get("env", {})
            n_ep = int(ev.get("n", 0))
            if n_ep > 0:
                done_eps += n_ep
            if os.path.isfile(args.out):
                meta_p = args.out + ".meta.jsonl"
                if os.path.isfile(meta_p):
                    with open(meta_p, "r", encoding="utf-8") as mf:
                        if sum(1 for _ in mf) >= args.episodes:
                            break
        wall_s = time.perf_counter() - t0
        steps = pufferl.global_step - steps0
    finally:
        _C.close(pufferl)

    size_mb = os.path.getsize(args.out) / (1024 * 1024) if os.path.isfile(args.out) else 0.0
    sps = steps / wall_s if wall_s > 0 else 0.0
    print(
        f"[collect_dagger] DONE {os.path.basename(args.out)} client={args.client} beta={args.beta:.2f} "
        f"done_eps={done_eps} steps={steps} wall_s={wall_s:.1f} sps={sps:.0f} size_mb={size_mb:.1f}",
        flush=True,
    )


if __name__ == "__main__":
    main()
