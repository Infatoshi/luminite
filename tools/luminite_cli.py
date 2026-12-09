#!/usr/bin/env python3
"""Unified top-level CLI for Luminite (Terraria 1.4.4.9 C engine + native C/CUDA trainer)."""

import argparse
import datetime
import os
import shutil
import subprocess
import sys
import tempfile

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if REPO_ROOT not in sys.path:
    sys.path.insert(0, REPO_ROOT)

from train.config_bridge import (  # noqa: E402
    load_config_sections,
    resolve_data_path,
    write_resolved_ini,
)

HELP_TEXT = """\
luminite - Terraria 1.4.4.9 bit-exact C engine + native C/CUDA RL stack

Usage:
  out/bin/luminite <command> [options]

Core Commands:
  setup   [--terraria DIR] [--town-json FILE]
          Extract legal Steam assets, unpack Town.json, build C engine,
          renderers, profiler/player tools, and native C/CUDA trainer.
  gate    [--quick | --custom | --all]
          Verify bit-exact parity: make test (--quick), 43 custom live C#
          oracle scenarios (--custom), or 2,145-run whole-cache sweep (--all).
  profile [--envs N] [--client 0|1] [--steps N]
          Benchmark multi-env C engine throughput (out/hellstone/luminite_profile).
  train   <config.yaml> [--steps N] [--init W.bin] [--gpu ID] [--out DIR]
          Run native C/CUDA RL training inside train/ from a YAML config.
  eval    <config.yaml> <weights.bin> [--episodes N] [--zero-obs] [--client 0|1]
          [--max-steps N] [--record-best OUT.json] [--gpu ID]
          Run strict full-fidelity evaluation (zero fast paths, eval_mode=1).
  bc      <config.yaml> --data FILE.lbc --out WEIGHTS.bin [--epochs N] [--lr F]
          [--init W.bin] [--gpu ID]
          Run native C/CUDA offline behavioral cloning (train/src/bc.cu).
  render  <trace_or_run> --out FILE.mp4 [--width 960] [--height 540] [--sfx] [--xray]
          Render an episode trace or oracle run via terraria_render (+ optional SFX).
  play    [--scenario PATH] [--seed N]
          Launch interactive playable C client (out/hellstone/luminite_play).
  help    [command]
          Show this summary or detailed help for a subcommand.

Configs (configs/):
  configs/prog_t0.yaml        159-world t=0 progression RL + Go-Explore
  configs/prog_t0_anvil.yaml  High-Anvil RL from calibrated BC soup
  configs/boss_eoc.yaml       Eye of Cthulhu zero-cheat combat RL
  configs/boss_gauntlet.yaml  4-boss generalist combat RL gauntlet
"""


def _nproc():
    try:
        return str(os.cpu_count() or 8)
    except Exception:
        return "8"


def _find_python():
    env_py = os.environ.get("PYTHON_BIN", "").strip()
    if env_py and os.access(env_py, os.X_OK):
        return env_py
    venv_py = os.path.join(REPO_ROOT, ".venv", "bin", "python")
    if os.access(venv_py, os.X_OK):
        return venv_py
    cand = resolve_data_path(".venv/bin/python", repo_root=REPO_ROOT)
    if os.access(cand, os.X_OK):
        return cand
    return sys.executable


def _find_town_json(explicit=""):
    if explicit:
        p = os.path.abspath(os.path.expanduser(explicit))
        if not os.path.isfile(p):
            raise FileNotFoundError(f"--town-json not found: {p}")
        return p
    env_town = os.environ.get("TOWN_NAMES_JSON", "").strip()
    if env_town and os.path.isfile(env_town):
        return env_town
    candidates = [
        os.path.join(REPO_ROOT, "out", "Town.json"),
        os.path.join(
            REPO_ROOT,
            "cs",
            "tModLoader",
            "src",
            "tModLoader",
            "Terraria",
            "Localization",
            "Content",
            "en-US",
            "Town.json",
        ),
        resolve_data_path("out/Town.json", repo_root=REPO_ROOT),
    ]
    for c in candidates:
        if c and os.path.isfile(c):
            return c
    return ""


def _make_town_args(town_json=""):
    path = _find_town_json(town_json)
    return [f"TOWN_NAMES_JSON={path}"] if path else []


def _run(cmd, env=None, cwd=REPO_ROOT):
    pretty = " ".join(cmd)
    print(f"[luminite] $ {pretty}", flush=True)
    rc = subprocess.run(cmd, cwd=cwd, env=env).returncode
    return rc


def _gpu_env(gpu_arg):
    env = os.environ.copy()
    if gpu_arg is None or str(gpu_arg).strip() == "":
        return env, "cuda:0"
    g = str(gpu_arg).strip().lower()
    if g in ("cpu", "none", "-1"):
        env["CUDA_VISIBLE_DEVICES"] = ""
        return env, "cpu"
    if g.startswith("cuda:"):
        g = g.split(":", 1)[1]
    env["CUDA_VISIBLE_DEVICES"] = g
    return env, "cuda:0"


def _stamp():
    return datetime.datetime.now().strftime("%Y%m%d-%H%M%S")


def _make_target_exists(makefile_dir, target):
    rc = subprocess.run(
        ["make", "-C", makefile_dir, "-q", target],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    ).returncode
    # make -q returns 0 (up-to-date) or 1 (needs rebuild); 2 means no rule / error
    return rc in (0, 1)


def cmd_setup(args):
    py = _find_python()
    setup_assets = os.path.join(REPO_ROOT, "scripts", "setup_assets.py")
    if os.path.isfile(setup_assets):
        cmd = [py, setup_assets]
        if args.terraria:
            cmd += ["--terraria", os.path.abspath(os.path.expanduser(args.terraria))]
        if args.town_json:
            cmd += ["--town-json", os.path.abspath(os.path.expanduser(args.town_json))]
        rc = _run(cmd)
        if rc != 0:
            return rc

    # Populate out/Town.json if found or explicitly supplied
    town_src = _find_town_json(args.town_json or "")
    out_town = os.path.join(REPO_ROOT, "out", "Town.json")
    if town_src:
        os.makedirs(os.path.dirname(out_town), exist_ok=True)
        if os.path.abspath(town_src) != os.path.abspath(out_town):
            shutil.copy2(town_src, out_town)
            print(f"[luminite] unpacked Town.json -> {out_town}", flush=True)
    else:
        print(
            "[luminite] warning: Town.json not found; pass --town-json FILE or see docs/SETUP.md",
            file=sys.stderr,
        )

    # Unpack committed golden test data (schemas, table dumps, worldgen fixtures)
    testdata_sh = os.path.join(REPO_ROOT, "verify", "golden", "testdata.sh")
    if os.path.isfile(testdata_sh):
        rc = _run(["bash", testdata_sh])
        if rc != 0:
            return rc

    town_args = _make_town_args(out_town if os.path.isfile(out_town) else "")
    jobs = f"-j{_nproc()}"

    # Build hellstone core + libhellstone_env.so
    hs_dir = os.path.join(REPO_ROOT, "hellstone")
    rc = _run(["make", jobs, "-C", hs_dir, *town_args])
    if rc != 0:
        return rc
    rc = _run(["make", jobs, "-C", hs_dir, *town_args, "mt-env-lib"])
    if rc != 0:
        return rc

    # Build renderers (terraria_render, worldgen_timelapse)
    render_sh = os.path.join(REPO_ROOT, "scripts", "build_renderers.sh")
    if os.path.isfile(render_sh):
        rc = _run(["bash", render_sh, *town_args])
        if rc != 0:
            return rc

    # Build profiler and interactive player binaries when present
    prof_play_sh = os.path.join(REPO_ROOT, "scripts", "build_profiler_play.sh")
    if os.path.isfile(prof_play_sh):
        env_pp = os.environ.copy()
        if os.path.isfile(out_town):
            env_pp["TOWN_NAMES_JSON"] = out_town
        rc = _run(["bash", prof_play_sh], env=env_pp)
        if rc != 0:
            return rc

    # Build native C/CUDA trainer inside train/
    trainer_sh = os.path.join(REPO_ROOT, "train", "build_trainer.sh")
    env = os.environ.copy()
    env["PYTHON_BIN"] = py
    if os.path.isfile(out_town):
        env["TOWN_NAMES_JSON"] = out_town
    rc = _run(["bash", trainer_sh], env=env)
    return rc


def cmd_gate(args):
    town_args = _make_town_args()
    jobs = f"-j{_nproc()}"
    mode = "quick"
    if args.all:
        mode = "all"
    elif args.custom:
        mode = "custom"

    if mode in ("quick", "all"):
        tick_dir = os.path.join(REPO_ROOT, "out", "cs", "tick")
        if os.path.islink(tick_dir):
            # When out/cs/tick is symlinked to a read-only archive mount, run native tests
            # + golden replay directly without testdata.sh rewriting the mounted store.
            rc = _run(["make", jobs, "-C", os.path.join(REPO_ROOT, "hellstone"), *town_args, "test"])
            if rc != 0:
                return rc
            golden_sh = os.path.join(REPO_ROOT, "verify", "test-golden.sh")
            if os.path.isfile(golden_sh):
                rc = _run(["bash", golden_sh])
                if rc != 0:
                    return rc
        else:
            rc = _run(["make", jobs, *town_args, "test"])
            if rc != 0:
                return rc
        if mode == "quick":
            return 0

    sweep_sh = os.path.join(REPO_ROOT, "scripts", "run-sweep.sh")
    if not os.path.isfile(sweep_sh):
        print(f"Error: {sweep_sh} not found", file=sys.stderr)
        return 1

    env = os.environ.copy()
    env.setdefault("SNAPBASE", "/data/luminite_parity/port-snap")
    if town_args:
        env.setdefault("TOWN_NAMES_JSON", town_args[0].split("=", 1)[1])

    if mode == "custom":
        env["RUNS"] = "^custom"
        out_table = os.path.join(REPO_ROOT, "out", "gate", f"custom-{_stamp()}", "table.txt")
        os.makedirs(os.path.dirname(out_table), exist_ok=True)
        return _run(["bash", sweep_sh, REPO_ROOT, out_table], env=env)

    # --all: full 2,145-run whole-cache sweep
    out_table = os.path.join(REPO_ROOT, "out", "gate", f"all-{_stamp()}", "table.txt")
    os.makedirs(os.path.dirname(out_table), exist_ok=True)
    return _run(["bash", sweep_sh, REPO_ROOT, out_table], env=env)


def _default_scenario():
    for cand in (
        os.path.join(REPO_ROOT, "out", "golden", "golden", "scen", "base-v2", "scenario"),
        resolve_data_path("out/golden/golden/scen/base-v2/scenario", repo_root=REPO_ROOT),
    ):
        if cand and os.path.exists(cand):
            return cand
    return ""


def cmd_profile(args, extra):
    bin_path = os.path.join(REPO_ROOT, "out", "hellstone", "luminite_profile")
    if not os.access(bin_path, os.X_OK):
        prof_sh = os.path.join(REPO_ROOT, "scripts", "build_profiler_play.sh")
        if os.path.isfile(prof_sh):
            env_pp = os.environ.copy()
            town_p = _find_town_json()
            if town_p:
                env_pp["TOWN_NAMES_JSON"] = town_p
            rc = _run(["bash", prof_sh], env=env_pp)
            if rc != 0:
                return rc
    if not os.access(bin_path, os.X_OK):
        print(
            f"Error: {bin_path} not built. Run `out/bin/luminite setup` or `bash scripts/build_profiler_play.sh`.",
            file=sys.stderr,
        )
        return 1
    cmd = [bin_path]
    has_scen = any(x == "--scenario" or x.startswith("--scenario=") for x in extra)
    if not has_scen:
        default_scen = _default_scenario()
        if default_scen:
            cmd += ["--scenario", default_scen]
    if args.envs is not None:
        cmd += ["--threads", str(args.envs)]
    if args.client is not None:
        cmd += ["--client", str(args.client)]
    if args.steps is not None:
        cmd += ["--ticks", str(args.steps)]
    cmd += extra
    return _run(cmd)


def cmd_train(args):
    py = _find_python()
    sections, meta = load_config_sections(args.config, repo_root=REPO_ROOT)
    mode = str(meta.get("mode", "")).strip().lower()
    env_mode = int(sections.get("env", {}).get("env_mode", 1))
    if not mode:
        mode = "boss" if env_mode == 2 else "prog"

    cfg_name = str(meta.get("name") or os.path.splitext(os.path.basename(args.config))[0])
    out_dir = os.path.abspath(args.out or os.path.join(REPO_ROOT, "out", "train", f"{cfg_name}-{_stamp()}"))
    os.makedirs(out_dir, exist_ok=True)

    resolved_ini = write_resolved_ini(sections, os.path.join(out_dir, "resolved.ini"))
    env, device = _gpu_env(args.gpu)

    eval_meta = meta.get("eval", {}) if isinstance(meta.get("eval"), dict) else {}
    env_sec = sections.get("env", {})

    if mode == "boss":
        boss_meta = meta.get("boss", {}) if isinstance(meta.get("boss"), dict) else {}
        gauntlet = boss_meta.get("gauntlet") if args.boss_type is None else None
        stages = gauntlet if isinstance(gauntlet, list) and gauntlet else [
            {
                "boss_type": args.boss_type if args.boss_type is not None else int(env_sec.get("boss_type", 50)),
                "name": cfg_name,
                "scenarios_file": env_sec.get("scenarios_file", ""),
                "holdout_file": env_sec.get("holdout_file", ""),
            }
        ]
        init_w = os.path.abspath(args.init) if args.init else ""
        for idx, stage in enumerate(stages):
            stage_name = stage.get("name", f"boss_{stage['boss_type']}")
            stage_out = out_dir if len(stages) == 1 else os.path.join(out_dir, f"{idx:02d}_{stage_name}")
            os.makedirs(stage_out, exist_ok=True)
            train_f = resolve_data_path(stage.get("scenarios_file", ""), repo_root=REPO_ROOT)
            holdout_f = resolve_data_path(stage.get("holdout_file", ""), repo_root=REPO_ROOT)
            cmd = [
                py,
                "-u",
                os.path.join(REPO_ROOT, "train", "scripts", "train_boss.py"),
                "--config",
                resolved_ini,
                "--device",
                device,
                "--out-dir",
                stage_out,
                "--boss-type",
                str(stage["boss_type"]),
                "--hp-schedule",
                str(args.hp_schedule or boss_meta.get("hp_schedule", "100")),
                "--ratchet-kill-rate",
                str(boss_meta.get("ratchet_kill_rate", 0.5)),
                "--ratchet-window",
                str(boss_meta.get("ratchet_window", 20)),
                "--eval-every-steps",
                str(eval_meta.get("every_steps", 5_000_000)),
                "--eval-episodes",
                str(eval_meta.get("episodes", 32)),
                "--eval-num-envs",
                str(eval_meta.get("num_envs", 16)),
                "--seed",
                str(args.seed if args.seed is not None else int(env_sec.get("seed", 42))),
            ]
            if args.steps is not None:
                cmd += ["--total-timesteps", str(args.steps)]
            if train_f:
                cmd += ["--train-file", train_f]
            if holdout_f:
                cmd += ["--holdout-file", holdout_f]
            if init_w:
                cmd += ["--init-weights", init_w]
            if args.envs is not None:
                cmd += ["--num-envs", str(args.envs)]
            if args.buffers is not None:
                cmd += ["--buffers", str(args.buffers)]
            rc = _run(cmd, env=env)
            if rc != 0:
                return rc
            best_ckpt = os.path.join(stage_out, "best_holdout.bin")
            if os.path.isfile(best_ckpt):
                init_w = best_ckpt
        return 0

    # Progression RL + Go-Explore (env_mode=1): pass original YAML/INI path so
    # train_prog.py retains [eval] metadata (client=1, max_steps=4500).
    cmd = [
        py,
        "-u",
        os.path.join(REPO_ROOT, "train", "scripts", "train_prog.py"),
        "--config",
        os.path.abspath(args.config),
        "--device",
        device,
        "--out-dir",
        out_dir,
        "--eval-every-steps",
        str(eval_meta.get("every_steps", 2_000_000)),
        "--eval-episodes",
        str(eval_meta.get("episodes", 32)),
        "--eval-num-envs",
        str(eval_meta.get("num_envs", 8)),
        "--seed",
        str(args.seed if args.seed is not None else int(env_sec.get("seed", 42))),
    ]
    if args.steps is not None:
        cmd += ["--total-timesteps", str(args.steps)]
    if args.init:
        cmd += ["--init-weights", os.path.abspath(args.init)]
    if args.resume_state:
        cmd += ["--resume-state", os.path.abspath(args.resume_state)]
    if args.envs is not None:
        cmd += ["--num-envs", str(args.envs)]
    if args.buffers is not None:
        cmd += ["--buffers", str(args.buffers)]
    if env_sec.get("scenarios_file"):
        cmd += ["--train-file", env_sec["scenarios_file"]]
    if env_sec.get("holdout_file"):
        cmd += ["--holdout-file", env_sec["holdout_file"]]
    if env_sec.get("goexplore_p_end") is not None:
        cmd += ["--goexplore-p-end", str(env_sec["goexplore_p_end"])]
    if env_sec.get("goexplore_anneal_steps"):
        cmd += ["--goexplore-anneal-steps", str(env_sec["goexplore_anneal_steps"])]
    return _run(cmd, env=env)


def cmd_eval(args):
    py = _find_python()
    sections, meta = load_config_sections(args.config, repo_root=REPO_ROOT)
    eval_meta = meta.get("eval", {}) if isinstance(meta.get("eval"), dict) else {}
    env_sec = sections.get("env", {})
    env_mode = int(env_sec.get("env_mode", 1))

    episodes = args.episodes if args.episodes is not None else int(eval_meta.get("episodes", 32))
    client = args.client if args.client is not None else int(eval_meta.get("client", 1 if env_mode in (1, 2) else 0))
    max_steps = args.max_steps if args.max_steps is not None else int(eval_meta.get("max_steps", env_sec.get("max_steps", 4500)))
    req_envs = args.num_envs if args.num_envs is not None else int(eval_meta.get("num_envs", 8))
    num_envs = max(1, min(req_envs, episodes))
    req_bufs = int(eval_meta.get("num_buffers", 2))
    num_buffers = max(1, min(req_bufs, num_envs))
    while num_buffers > 1 and (num_envs % num_buffers) != 0:
        num_buffers -= 1

    env, device = _gpu_env(args.gpu)

    tmp_ini = None
    try:
        fd, tmp_ini = tempfile.mkstemp(prefix="luminite_eval_", suffix=".ini")
        os.close(fd)
        write_resolved_ini(sections, tmp_ini)

        cmd = [
            py,
            "-u",
            os.path.join(REPO_ROOT, "train", "scripts", "eval_full_fidelity.py"),
            "--config",
            tmp_ini,
            "--checkpoint",
            os.path.abspath(args.weights),
            "--env-mode",
            str(env_mode),
            "--client",
            str(client),
            "--episodes",
            str(episodes),
            "--num-envs",
            str(num_envs),
            "--num-buffers",
            str(num_buffers),
            "--max-steps",
            str(max_steps),
            "--zero-obs",
            str(int(args.zero_obs)),
            "--device",
            device,
            "--seed",
            str(args.seed),
        ]
        if env_mode == 2:
            boss_t = args.boss_type if args.boss_type is not None else int(env_sec.get("boss_type", 50))
            cmd += ["--boss-type", str(boss_t)]
        if args.scenario:
            cmd += ["--scenario", resolve_data_path(args.scenario, repo_root=REPO_ROOT)]
        elif args.scenarios_file:
            cmd += ["--scenarios-file", resolve_data_path(args.scenarios_file, repo_root=REPO_ROOT)]
        elif env_sec.get("holdout_file"):
            cmd += ["--scenarios-file", env_sec["holdout_file"]]
        if args.record_best:
            cmd += ["--record-best-trace", os.path.abspath(args.record_best)]
        if args.json_out:
            cmd += ["--json-out", os.path.abspath(args.json_out)]
        return _run(cmd, env=env)
    finally:
        if tmp_ini and os.path.exists(tmp_ini):
            os.remove(tmp_ini)


def cmd_bc(args):
    py = _find_python()
    sections, _meta = load_config_sections(args.config, repo_root=REPO_ROOT)
    env, device = _gpu_env(args.gpu)
    tmp_ini = None
    try:
        fd, tmp_ini = tempfile.mkstemp(prefix="luminite_bc_", suffix=".ini")
        os.close(fd)
        write_resolved_ini(sections, tmp_ini)
        cmd = [
            py,
            "-u",
            os.path.join(REPO_ROOT, "train", "scripts", "bc.py"),
            "--config",
            tmp_ini,
            "--data",
            resolve_data_path(args.data, repo_root=REPO_ROOT),
            "--out",
            os.path.abspath(args.out),
            "--epochs",
            str(args.epochs),
            "--lr",
            str(args.lr),
            "--device",
            device,
        ]
        if args.init:
            cmd += ["--init", os.path.abspath(args.init)]
        if args.json_out:
            cmd += ["--json-out", os.path.abspath(args.json_out)]
        return _run(cmd, env=env)
    finally:
        if tmp_ini and os.path.exists(tmp_ini):
            os.remove(tmp_ini)


def _find_atlas(explicit=""):
    if explicit:
        return os.path.abspath(os.path.expanduser(explicit))
    for cand in (
        os.path.join(REPO_ROOT, "out", "sprites.atlas"),
        resolve_data_path("out/sprites.atlas", repo_root=REPO_ROOT),
        "/tmp/luminite_renders/sprites.atlas",
    ):
        if cand and os.path.isfile(cand):
            return cand
    return ""


def cmd_render(args):
    renderer = os.path.join(REPO_ROOT, "out", "hellstone", "terraria_render")
    if not os.access(renderer, os.X_OK):
        render_sh = os.path.join(REPO_ROOT, "scripts", "build_renderers.sh")
        if os.path.isfile(render_sh):
            rc = _run(["bash", render_sh, *_make_town_args()])
            if rc != 0:
                return rc
    if not os.access(renderer, os.X_OK):
        print(f"Error: {renderer} not found. Run `out/bin/luminite setup`.", file=sys.stderr)
        return 1

    src = os.path.abspath(args.trace_or_run)
    out_mp4 = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out_mp4), exist_ok=True)

    is_dir = os.path.isdir(src)
    mode = "golden" if is_dir else "trace"

    atlas = _find_atlas(args.atlas or "")
    tmp_video = None
    tmp_sfx = None
    try:
        render_target = out_mp4
        if args.sfx:
            fd_v, tmp_video = tempfile.mkstemp(prefix="luminite_render_", suffix=".mp4")
            os.close(fd_v)
            fd_s, tmp_sfx = tempfile.mkstemp(prefix="luminite_sfx_", suffix=".tsv")
            os.close(fd_s)
            render_target = tmp_video

        cmd = [
            renderer,
            "--mode",
            mode,
            "--run" if is_dir else "--trace",
            src,
            "--out",
            render_target,
            "--width",
            str(args.width),
            "--height",
            str(args.height),
            "--xray",
            "1" if args.xray else "0",
        ]
        if atlas:
            cmd += ["--atlas", atlas]
        if tmp_sfx:
            cmd += ["--sfx-out", tmp_sfx]
        if args.ticks is not None:
            cmd += ["--ticks", str(args.ticks)]
        if args.label:
            cmd += ["--label", args.label]

        rc = _run(cmd)
        if rc != 0:
            return rc

        if args.sfx:
            mix_py = os.path.join(REPO_ROOT, "scripts", "mix_terraria_sfx.py")
            sounds_dir = resolve_data_path("out/cs/assets/Sounds", repo_root=REPO_ROOT)
            if not os.path.isdir(sounds_dir):
                sounds_dir = resolve_data_path("assets/sfx", repo_root=REPO_ROOT)
            mix_cmd = [
                _find_python(),
                mix_py,
                "--video",
                tmp_video,
                "--sfx",
                tmp_sfx,
                "--out",
                out_mp4,
                "--sounds",
                sounds_dir,
            ]
            return _run(mix_cmd)
        return 0
    finally:
        for p in (tmp_video, tmp_sfx):
            if p and os.path.exists(p):
                os.remove(p)


def cmd_play(args, extra):
    bin_path = os.path.join(REPO_ROOT, "out", "hellstone", "luminite_play")
    if not os.access(bin_path, os.X_OK):
        play_sh = os.path.join(REPO_ROOT, "scripts", "build_play.sh")
        if os.path.isfile(play_sh):
            env_pp = os.environ.copy()
            town_p = _find_town_json()
            if town_p:
                env_pp["TOWN_NAMES_JSON"] = town_p
            rc = _run(["bash", play_sh], env=env_pp)
            if rc != 0:
                return rc
    if not os.access(bin_path, os.X_OK):
        print(
            f"Error: {bin_path} not built. Run `out/bin/luminite setup` or `bash scripts/build_play.sh`.",
            file=sys.stderr,
        )
        return 1
    cmd = [bin_path]
    has_scen = bool(args.scenario) or any(x == "--scenario" or x.startswith("--scenario=") for x in extra)
    if args.scenario:
        cmd += ["--scenario", resolve_data_path(args.scenario, repo_root=REPO_ROOT)]
    elif not has_scen:
        default_scen = _default_scenario()
        if default_scen:
            cmd += ["--scenario", default_scen]
    has_atlas = any(x == "--atlas" or x.startswith("--atlas=") for x in extra)
    if not has_atlas:
        atlas = _find_atlas()
        if atlas:
            cmd += ["--atlas", atlas]
    if args.seed is not None:
        cmd += ["--seed", str(args.seed)]
    cmd += extra
    return _run(cmd)


def build_parser():
    ap = argparse.ArgumentParser(
        prog="luminite",
        description="Unified CLI for Luminite (Terraria 1.4.4.9 C engine + native C/CUDA RL stack)",
        add_help=False,
    )
    sub = ap.add_subparsers(dest="cmd")

    p_help = sub.add_parser("help", help="Show CLI usage summary")
    p_help.add_argument("topic", nargs="?", default="")

    p_setup = sub.add_parser("setup", help="Extract assets, build C engine, renderers, and CUDA trainer")
    p_setup.add_argument("--terraria", default="", help="Path to Steam Terraria install or Content/ directory")
    p_setup.add_argument("--town-json", default="", help="Path to en-US Town.json")

    p_gate = sub.add_parser("gate", help="Run parity verification gates")
    g_grp = p_gate.add_mutually_exclusive_group()
    g_grp.add_argument("--quick", action="store_true", help="Run make test (default)")
    g_grp.add_argument("--custom", action="store_true", help="Run 43 custom live C# oracle scenarios")
    g_grp.add_argument("--all", action="store_true", help="Run make test + 2,145-run whole-cache sweep")

    p_prof = sub.add_parser("profile", help="Run multi-env C throughput profiler")
    p_prof.add_argument("--envs", type=int, default=None, help="Number of parallel environments")
    p_prof.add_argument("--client", type=int, choices=[0, 1], default=None, help="0=headless, 1=client-faithful")
    p_prof.add_argument("--steps", type=int, default=None, help="Steps per environment")

    p_train = sub.add_parser("train", help="Run native C/CUDA RL training from YAML config")
    p_train.add_argument("config", help="Path to YAML (or INI) run config (e.g. configs/prog_t0.yaml)")
    p_train.add_argument("--steps", type=int, default=None, help="Override total_timesteps")
    p_train.add_argument("--init", default="", help="Optional warmstart weights (.bin)")
    p_train.add_argument("--resume-state", default="", help="Optional full training state (.state)")
    p_train.add_argument("--gpu", default=None, help="CUDA GPU index (e.g. 0 or 1)")
    p_train.add_argument("--out", default="", help="Output directory for checkpoints and logs")
    p_train.add_argument("--seed", type=int, default=None, help="Override RNG seed")
    p_train.add_argument("--envs", type=int, default=None, help="Override vec.total_agents")
    p_train.add_argument("--buffers", type=int, default=None, help="Override vec.num_buffers")
    p_train.add_argument("--boss-type", type=int, default=None, help="Boss NPC type override (50/4/222/113)")
    p_train.add_argument("--hp-schedule", default="", help="Boss reverse-HP schedule (e.g. 25:50:100)")

    p_eval = sub.add_parser("eval", help="Run strict full-fidelity evaluation")
    p_eval.add_argument("config", help="Path to YAML (or INI) run config")
    p_eval.add_argument("weights", help="Path to policy checkpoint (.bin or .pt)")
    p_eval.add_argument("--episodes", type=int, default=None, help="Number of evaluation episodes")
    p_eval.add_argument("--zero-obs", nargs="?", const=1, default=0, type=int, choices=[0, 1],
                        help="Zero observations before policy forward (blind-policy sanity check)")
    p_eval.add_argument("--client", type=int, choices=[0, 1], default=None, help="0=headless, 1=client-faithful")
    p_eval.add_argument("--max-steps", type=int, default=None, help="Max steps per episode")
    p_eval.add_argument("--record-best", default="", help="Write best episode replay trace JSON to path")
    p_eval.add_argument("--gpu", default=None, help="CUDA GPU index (or cpu)")
    p_eval.add_argument("--num-envs", type=int, default=None, help="Parallel eval envs")
    p_eval.add_argument("--seed", type=int, default=42, help="Eval RNG seed")
    p_eval.add_argument("--boss-type", type=int, default=None, help="Boss NPC type override (env_mode=2)")
    p_eval.add_argument("--scenario", default="", help="Single scenario checkpoint override")
    p_eval.add_argument("--scenarios-file", default="", help="Scenarios list file override")
    p_eval.add_argument("--json-out", default="", help="Write JSON summary to file")

    p_bc = sub.add_parser("bc", help="Run native C/CUDA behavioral cloning (bc.cu)")
    p_bc.add_argument("config", help="Path to YAML (or INI) config")
    p_bc.add_argument("--data", required=True, help="Input LBC1 trajectory file (.lbc)")
    p_bc.add_argument("--out", required=True, help="Output policy weights (.bin)")
    p_bc.add_argument("--epochs", type=int, default=20, help="BC training epochs")
    p_bc.add_argument("--lr", type=float, default=1e-3, help="BC learning rate")
    p_bc.add_argument("--init", default="", help="Optional initial weights (.bin)")
    p_bc.add_argument("--gpu", default=None, help="CUDA GPU index")
    p_bc.add_argument("--json-out", default="", help="Optional JSON metrics path")

    p_render = sub.add_parser("render", help="Render replay trace or oracle run to MP4")
    p_render.add_argument("trace_or_run", help="Path to trace JSON/LTR file or golden run directory")
    p_render.add_argument("--out", required=True, help="Output MP4 file")
    p_render.add_argument("--width", type=int, default=960, help="Video width (default 960)")
    p_render.add_argument("--height", type=int, default=540, help="Video height (default 540)")
    p_render.add_argument("--sfx", action="store_true", help="Mix Terraria WAV sound effects into MP4")
    p_render.add_argument("--xray", action="store_true", help="Enable fullbright x-ray lighting")
    p_render.add_argument("--atlas", default="", help="Path to packed sprites.atlas")
    p_render.add_argument("--ticks", type=int, default=None, help="Limit ticks rendered")
    p_render.add_argument("--label", default="", help="HUD overlay label")

    p_play = sub.add_parser("play", help="Launch interactive playable C client")
    p_play.add_argument("--scenario", default="", help="Scenario checkpoint path")
    p_play.add_argument("--seed", type=int, default=None, help="World/RNG seed")

    return ap, sub


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if not argv or argv[0] in ("-h", "--help"):
        print(HELP_TEXT)
        return 0

    ap, sub = build_parser()
    if argv[0] == "help":
        if len(argv) > 1 and argv[1] in sub.choices:
            sub.choices[argv[1]].print_help()
        else:
            print(HELP_TEXT)
        return 0

    if argv[0] in ("profile", "play"):
        args, extra = ap.parse_known_args(argv)
        if args.cmd == "profile":
            return cmd_profile(args, extra)
        return cmd_play(args, extra)

    args = ap.parse_args(argv)
    dispatch = {
        "setup": cmd_setup,
        "gate": cmd_gate,
        "train": cmd_train,
        "eval": cmd_eval,
        "bc": cmd_bc,
        "render": cmd_render,
    }
    fn = dispatch.get(args.cmd)
    if fn is None:
        print(HELP_TEXT)
        return 2
    return fn(args)


if __name__ == "__main__":
    sys.exit(main())
