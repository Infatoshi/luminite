#!/usr/bin/env python3
"""Luminite Visual Parity Flywheel: pixel-diff play_render.h against real C# Terraria 1.4.4.9.

Runs a curated 13-scenario multi-biome suite (surface forest, water/lava/shimmer,
slopes, walls/housing, stations, chests, town NPCs, underground caves, underworld,
evil biomes, dungeon/temple, night/blood moon, bosses) at exact matched camera
coordinates and resolution (960x720, --ui 0).

Outputs:
  - Per-scenario MAE, RMSE, % pixels >10, % pixels >32
  - Side-by-side comparison PNGs: [Real Terraria | Luminite C | 4x Diff Heatmap]
  - JSON + TSV summary sorted worst-first to drive iterative renderer upgrades.
"""
import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

DEFAULT_SCENARIOS = [
    ("base-v2-forest", "/home/infatoshi/dev/luminite/out/golden/golden/scen/base-v2/scenario"),
    ("liquids-obsidian", "/data/luminite_parity/custom/liquids-obsidian-drown/scenario"),
    ("mining-stations", "/data/luminite_parity/custom/mining-placing-stations/scenario"),
    ("chests-doors", "/data/luminite_parity/custom/chests-doors-loot-interact/scenario"),
    ("town-housing-npcs", "/data/luminite_parity/custom/town-housing-npcs/scenario"),
    ("slopes-minecart", "/data/luminite_parity/custom/minecart-fall-slopes-dash/scenario"),
    ("shimmer-liquid", "/data/luminite_parity/custom/shimmer-transmute-phase/scenario"),
    ("night-bloodmoon", "/data/luminite_parity/custom/events-night-bloodmoon-goblins/scenario"),
    ("boss-prehm", "/data/luminite_parity/custom/boss-prehm-combo/scenario"),
    ("underground-caves", "/data/luminite_parity/custom_r2/underground-biomes-combat/scenario"),
    ("underworld-lava", "/data/luminite_parity/custom_r2/underworld-lava-obsidian/scenario"),
    ("evil-biomes", "/data/luminite_parity/custom_r2/evil-biomes-altars-orbs/scenario"),
    ("temple-dungeon", "/data/luminite_parity/custom_r2/temple-dungeon-traps/scenario"),
]


def ensure_references(work_dir: Path, scenarios: list[tuple[str, str]], refresh: bool) -> list[dict]:
    ref_dir = work_dir / "ref"
    ref_dir.mkdir(parents=True, exist_ok=True)
    meta_path = ref_dir / "meta.json"
    if meta_path.exists() and not refresh:
        meta = json.loads(meta_path.read_text())
        if len(meta) == len(scenarios) and all(Path(m["ref_png"]).exists() for m in meta):
            return meta

    batch = [
        {"name": name, "scenario": scen, "out_png": str(ref_dir / f"{name}.png")}
        for name, scen in scenarios
        if Path(scen, "manifest.json").exists()
    ]
    batch_path = ref_dir / "batch.json"
    batch_path.write_text(json.dumps(batch, indent=2))

    env = os.environ.copy()
    env["PATH"] = f"{Path.home() / '.dotnet'}:{env.get('PATH', '')}"
    env["LD_LIBRARY_PATH"] = "/data/luminite_parity/native-linux"
    cmd = [
        "xvfb-run", "-a", "-s", "-screen 0 960x720x24",
        "dotnet", "/data/luminite_parity/visual-oracle/bin/Release/net8.0/VisualOracle.dll",
        "--batch", str(batch_path),
        "--meta-out", str(meta_path),
    ]
    print(f"[flywheel] Capturing {len(batch)} real Terraria reference PNGs...")
    subprocess.run(cmd, env=env, check=True)
    return json.loads(meta_path.read_text())


def render_c_client(play_bin: Path, atlas: Path, meta: list[dict], cur_dir: Path) -> None:
    cur_dir.mkdir(parents=True, exist_ok=True)
    for m in meta:
        out_png = cur_dir / f"{m['name']}.png"
        cmd = [
            str(play_bin),
            "--scenario", m["scenario"],
            "--atlas", str(atlas),
            "--width", str(m["width"]),
            "--height", str(m["height"]),
            "--ui", "0",
            "--client", "1",
            "--headless-frames", "8",
            "--headless-static",
            "--cam-x", f"{m['cam_x']:.2f}",
            "--cam-y", f"{m['cam_y']:.2f}",
            "--dump-png", str(out_png),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            print(f"[flywheel] C render FAIL {m['name']}: {res.stderr.strip()}")


def diff_scenario(name: str, ref_png: Path, cur_png: Path, diff_png: Path) -> dict:
    ref = np.asarray(Image.open(ref_png).convert("RGB"), dtype=np.float32)
    cur = np.asarray(Image.open(cur_png).convert("RGB"), dtype=np.float32)
    if ref.shape != cur.shape:
        return {"name": name, "error": f"shape mismatch {ref.shape} vs {cur.shape}"}

    abs_diff = np.abs(ref - cur)
    max_ch = abs_diff.max(axis=2)
    mae = float(abs_diff.mean())
    rmse = float(np.sqrt(np.mean((ref - cur) ** 2)))
    pct_10 = float((max_ch > 10.0).mean() * 100.0)
    pct_32 = float((max_ch > 32.0).mean() * 100.0)

    # Lower half (mostly terrain/water/entities) vs upper half (mostly sky/bg/trees)
    h = ref.shape[0]
    mae_top = float(abs_diff[: h // 2].mean())
    mae_bot = float(abs_diff[h // 2 :].mean())

    # Save side-by-side [Ref | Cur | 4x Amplified Diff]
    heat = np.clip(abs_diff * 4.0, 0, 255).astype(np.uint8)
    panel = np.concatenate([ref.astype(np.uint8), cur.astype(np.uint8), heat], axis=1)
    diff_png.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(panel).save(diff_png)

    return {
        "name": name,
        "mae": round(mae, 2),
        "rmse": round(rmse, 2),
        "pct_gt10": round(pct_10, 1),
        "pct_gt32": round(pct_32, 1),
        "mae_top": round(mae_top, 2),
        "mae_bot": round(mae_bot, 2),
        "diff_png": str(diff_png),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--work-dir", default="/data/luminite_parity/visual_flywheel")
    ap.add_argument("--play-bin", default="/home/infatoshi/dev/luminite/out/hellstone/luminite_play")
    ap.add_argument("--atlas", default="/home/infatoshi/dev/luminite/out/sprites.atlas")
    ap.add_argument("--refresh-ref", action="store_true")
    ap.add_argument("--tag", default="cur")
    args = ap.parse_args()

    work = Path(args.work_dir)
    meta = ensure_references(work, DEFAULT_SCENARIOS, args.refresh_ref)

    cur_dir = work / args.tag
    diff_dir = work / f"diff_{args.tag}"
    render_c_client(Path(args.play_bin), Path(args.atlas), meta, cur_dir)

    rows = []
    for m in meta:
        cur_png = cur_dir / f"{m['name']}.png"
        if not cur_png.exists():
            continue
        rows.append(diff_scenario(m["name"], Path(m["ref_png"]), cur_png, diff_dir / f"{m['name']}.png"))

    rows.sort(key=lambda r: r.get("mae", 999.0), reverse=True)
    mean_mae = float(np.mean([r["mae"] for r in rows if "mae" in r])) if rows else 0.0
    mean_bot = float(np.mean([r["mae_bot"] for r in rows if "mae_bot" in r])) if rows else 0.0
    mean_gt32 = float(np.mean([r["pct_gt32"] for r in rows if "pct_gt32" in r])) if rows else 0.0

    print(f"\n=== Visual Parity Flywheel ({args.tag}) | {len(rows)} scenarios | Mean MAE={mean_mae:.2f} | Bot MAE={mean_bot:.2f} | >32px={mean_gt32:.1f}% ===")
    print(f"{'Scenario':<22} {'MAE':>6} {'RMSE':>6} {'>10%':>6} {'>32%':>6} {'Top':>6} {'Bot':>6}")
    for r in rows:
        if "error" in r:
            print(f"{r['name']:<22} ERROR: {r['error']}")
        else:
            print(f"{r['name']:<22} {r['mae']:6.2f} {r['rmse']:6.2f} {r['pct_gt10']:5.1f}% {r['pct_gt32']:5.1f}% {r['mae_top']:6.2f} {r['mae_bot']:6.2f}")

    report = {"tag": args.tag, "mean_mae": round(mean_mae, 2), "mean_bot_mae": round(mean_bot, 2), "mean_pct_gt32": round(mean_gt32, 1), "scenarios": rows}
    (work / f"report_{args.tag}.json").write_text(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
