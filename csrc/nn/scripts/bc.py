#!/usr/bin/env python3
"""Native C/CUDA offline behavioral cloning runner for Luminite (via train/src/bc.cu)."""

import argparse
import json
import os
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
    os.environ["CUDA_VISIBLE_DEVICES"] = _DEV.split(":", 1)[1]

TRAIN_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSRC_ROOT = os.path.dirname(TRAIN_ROOT)
REPO_ROOT = os.path.dirname(CSRC_ROOT)
sys.path.insert(0, CSRC_ROOT)

from nn import _C  # noqa: E402
from nn.config_bridge import (  # noqa: E402
    load_config_sections,
    resolve_data_path,
    sections_to_pufferl_cfg,
)


def main():
    ap = argparse.ArgumentParser(description="Native C/CUDA behavioral cloning (LBC1) for Luminite")
    ap.add_argument("--config", default="configs/prog_t0.yaml", help="YAML or INI config path")
    ap.add_argument("--data", required=True, help="Path to LBC1 trajectory dataset (.lbc)")
    ap.add_argument("--out", required=True, help="Output weights path (.bin)")
    ap.add_argument("--init", default="", help="Optional initial weights (.bin)")
    ap.add_argument("--epochs", type=int, default=20, help="BC training epochs")
    ap.add_argument("--lr", type=float, default=1e-3, help="Learning rate")
    ap.add_argument("--press-weight", type=float, default=4.0, help="Weight on action transitions")
    ap.add_argument("--rare-weight", type=float, default=12.0, help="Weight on rare action classes")
    ap.add_argument("--rare-freq", type=float, default=0.02, help="Rare action frequency threshold")
    ap.add_argument("--max-eps", type=int, default=0, help="Cap episodes loaded (0 = all)")
    ap.add_argument("--batch-envs", type=int, default=16, help="Dummy env count for policy init")
    ap.add_argument("--horizon", type=int, default=256, help="BPTT chunk horizon")
    ap.add_argument("--device", default="cuda:0", help="CUDA device")
    ap.add_argument("--json-out", default="", help="Optional JSON metrics path")
    args = ap.parse_args()

    data_path = resolve_data_path(args.data, repo_root=REPO_ROOT)
    if not os.path.exists(data_path):
        raise FileNotFoundError(f"LBC1 dataset not found: {data_path}")

    sections, _meta = load_config_sections(args.config, repo_root=REPO_ROOT)
    cfg = sections_to_pufferl_cfg(sections)
    cfg["env_name"] = "luminite"
    cfg["rank"] = 0
    cfg["world_size"] = 1
    cfg["gpu_id"] = 0
    cfg["nccl_id"] = b""
    cfg["profile"] = False
    cfg["reset_state"] = False
    cfg["vec"]["total_agents"] = args.batch_envs
    cfg["vec"]["num_buffers"] = 1
    cfg["vec"]["num_threads"] = 1
    cfg["env"]["sim_backend"] = 1
    cfg["env"]["n_threads"] = 1
    cfg["env"]["eval_mode"] = 0
    cfg["env"]["scenarios_file"] = ""
    cfg["env"]["goexplore_p"] = 0.0
    cfg["env"]["recycle_path"] = ""
    cfg["env"]["dagger_path"] = ""
    cfg["train"]["horizon"] = args.horizon
    cfg["train"]["minibatch_size"] = args.batch_envs * args.horizon
    cfg["train"]["device"] = "cuda:0"

    pufferl = _C.create_pufferl(cfg)
    try:
        if args.init:
            _C.load_weights(pufferl, args.init)
        t0 = time.perf_counter()
        res = _C.bc_train(
            pufferl,
            data_path,
            epochs=args.epochs,
            lr=args.lr,
            press_weight=args.press_weight,
            rare_weight=args.rare_weight,
            rare_freq=args.rare_freq,
            max_eps=args.max_eps,
            snapshot_anchor=True,
        )
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        _C.save_weights(pufferl, args.out)
        stats = {
            k: (list(v) if isinstance(v, (list, tuple)) else v)
            for k, v in dict(res).items()
        }
        stats["out"] = os.path.abspath(args.out)
        stats["data"] = data_path
        stats["epochs"] = args.epochs
        stats["lr"] = args.lr
        stats["total_wall_s"] = round(time.perf_counter() - t0, 3)
        print(
            f"[bc] saved {args.out}: epochs={args.epochs} lr={args.lr:.2e} "
            f"loss={stats['loss']:.4f} acc={[round(x, 3) for x in stats['acc']]} "
            f"wall={stats['wall_s']:.2f}s",
            flush=True,
        )
        print("JSON_SUMMARY " + json.dumps(stats, sort_keys=True))
        if args.json_out:
            os.makedirs(os.path.dirname(os.path.abspath(args.json_out)), exist_ok=True)
            with open(args.json_out, "w", encoding="utf-8") as fh:
                json.dump(stats, fh, indent=2, sort_keys=True)
    finally:
        _C.close(pufferl)


if __name__ == "__main__":
    main()
