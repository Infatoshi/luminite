"""Self-contained native C/CUDA trainer package for Luminite."""

__version__ = "1.0"


def validate_luminite_eval_cfg(args):
    """Fail closed if eval_mode != 0 with any fast-path relaxation, Go-Explore,
    online DAgger, or training-only recycler active."""
    env_cfg = args.get("env", {})
    if env_cfg.get("eval_mode", 0) != 0:
        bad = {
            k: env_cfg.get(k, 0)
            for k in ("liquid_radius", "skip_dust", "skip_dirty", "skip_light")
            if env_cfg.get(k, 0) != 0
        }
        if float(env_cfg.get("goexplore_p", 0.0) or 0.0) > 0.0:
            bad["goexplore_p"] = env_cfg.get("goexplore_p")
        if env_cfg.get("recycle_path", ""):
            bad["recycle_path"] = env_cfg.get("recycle_path")
        if env_cfg.get("dagger_path", ""):
            bad["dagger_path"] = env_cfg.get("dagger_path")
        if int(env_cfg.get("env_mode", 0) or 0) == 2 and int(env_cfg.get("boss_hp_pct", 100) or 100) != 100:
            bad["boss_hp_pct"] = env_cfg.get("boss_hp_pct")
        if bad:
            raise ValueError(
                f"eval_mode != 0 forbids fast-path relaxations / goexplore / recycle: {bad}"
            )
