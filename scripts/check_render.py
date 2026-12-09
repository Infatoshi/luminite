#!/usr/bin/env python3
"""Automated pixel, flicker, dynamic-range, and lighting parity verification.

Checks rendered MP4 clips or directories of PNG keyframes for:
  (a) 0 solid-black, constant, NaN, or corrupted frames
  (b) temporal stability (no 1-frame brightness/flicker glitches in video streams)
  (c) non-trivial sprite detail (edge energy) & lighting dynamic range (p99 - p01)
  (d) optional byte-exact C vs C# light-map parity via scripts/light-check.py

Usage:
  python3 scripts/check_render.py KEYFRAMES_DIR_OR_VIDEO [...]
  python3 scripts/check_render.py /data/luminite_parity/render_verify/ --json-out report.json
  python3 scripts/check_render.py clip.mp4 --light-oracle ORACLE_LOG --light-replay REPLAY_LOG
"""
import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def natural_key(path: Path):
    return [int(tok) if tok.isdigit() else tok.lower() for tok in re.split(r'(\d+)', path.name)]


def ffprobe_video(path: Path) -> tuple[int, int]:
    out = subprocess.run(
        [
            'ffprobe', '-v', 'error', '-select_streams', 'v:0',
            '-show_entries', 'stream=width,height', '-of', 'json', str(path),
        ],
        check=True, capture_output=True, text=True,
    ).stdout
    streams = json.loads(out).get('streams', [])
    if not streams:
        raise RuntimeError(f'no video stream in {path}')
    return int(streams[0]['width']), int(streams[0]['height'])


def analyze_frame(rgb: np.ndarray) -> dict:
    if rgb.ndim != 3 or rgb.shape[2] != 3:
        return {'corrupt': True, 'reason': f'bad shape {rgb.shape}'}
    h, w, _ = rgb.shape
    if h < 90 or w < 160:
        return {'corrupt': True, 'reason': f'too small {w}x{h}'}
    arr = rgb.astype(np.float32)
    if not np.isfinite(arr).all():
        return {'corrupt': True, 'reason': 'non-finite pixel values'}

    luma = 0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2]
    mean_luma = float(luma.mean())
    std_luma = float(luma.std())
    p01, p50, p99 = [float(v) for v in np.percentile(luma, [1.0, 50.0, 99.0])]
    dyn_range = p99 - p01

    # Edge energy (mean pixel-to-pixel luma gradient) verifies crisp sprites & tiles.
    gx = np.abs(np.diff(luma, axis=1)).mean()
    gy = np.abs(np.diff(luma, axis=0)).mean()
    edge_energy = float(gx + gy)

    # Quantized unique color count on a 4x4 strided subsample catches flat/corrupted frames.
    sub = (rgb[::4, ::4, :] >> 3).reshape(-1, 3)
    unique_q = int(np.unique(sub, axis=0).shape[0])

    return {
        'corrupt': False,
        'width': w,
        'height': h,
        'mean_luma': round(mean_luma, 3),
        'std_luma': round(std_luma, 3),
        'p01': round(p01, 2),
        'p50': round(p50, 2),
        'p99': round(p99, 2),
        'dyn_range': round(dyn_range, 2),
        'edge_energy': round(edge_energy, 3),
        'unique_qcolors': unique_q,
    }


def check_frame_metrics(label: str, m: dict, args) -> list[str]:
    errs = []
    if m.get('corrupt'):
        return [f'{label}: corrupt ({m.get("reason")})']
    if m['mean_luma'] < args.min_mean_luma or m['p99'] < args.min_p99_luma:
        errs.append(f'{label}: solid-black/dark frame (mean={m["mean_luma"]:.2f}, p99={m["p99"]:.2f})')
    if m['std_luma'] < args.min_std_luma:
        errs.append(f'{label}: flat/constant frame (std={m["std_luma"]:.2f})')
    if m['dyn_range'] < args.min_dyn_range:
        errs.append(f'{label}: low dynamic range ({m["dyn_range"]:.2f} < {args.min_dyn_range})')
    if m['edge_energy'] < args.min_edge_energy:
        errs.append(f'{label}: low sprite/edge detail ({m["edge_energy"]:.2f} < {args.min_edge_energy})')
    if m['unique_qcolors'] < args.min_unique_colors:
        errs.append(f'{label}: too few colors ({m["unique_qcolors"]} < {args.min_unique_colors})')
    return errs


def check_temporal_flicker(lumas: list[float], name: str, args) -> tuple[list[str], dict]:
    """Detect single-frame brightness spikes without flagging sustained transitions or explosions."""
    spikes = []
    max_spike = 0.0
    max_step = 0.0
    for i in range(1, len(lumas)):
        step = abs(lumas[i] - lumas[i - 1])
        if step > max_step:
            max_step = step
    for i in range(1, len(lumas) - 1):
        nbr_avg = 0.5 * (lumas[i - 1] + lumas[i + 1])
        nbr_diff = abs(lumas[i - 1] - lumas[i + 1])
        spike = abs(lumas[i] - nbr_avg)
        if spike > max_spike:
            max_spike = spike
        # Isolated 1-frame spike: frame jumps away from a stable before/after baseline.
        if spike > args.flicker_thresh and nbr_diff < args.flicker_baseline_tol:
            spikes.append((i, round(lumas[i - 1], 2), round(lumas[i], 2), round(lumas[i + 1], 2), round(spike, 2)))
    errs = []
    if len(spikes) > args.max_flicker_spikes:
        sample = spikes[:3]
        errs.append(f'{name}: {len(spikes)} single-frame flicker spike(s) > {args.flicker_thresh} (first: {sample})')
    return errs, {
        'max_frame_step': round(max_step, 3),
        'max_1frame_spike': round(max_spike, 3),
        'flicker_spikes': len(spikes),
    }


def verify_pngs(paths: list[Path], args, check_temporal: bool) -> dict:
    errors = []
    frames = []
    lumas = []
    for p in paths:
        try:
            with Image.open(p) as im:
                rgb = np.asarray(im.convert('RGB'))
        except Exception as exc:
            errors.append(f'{p}: unreadable PNG ({exc})')
            continue
        m = analyze_frame(rgb)
        m['file'] = str(p)
        frames.append(m)
        if not m.get('corrupt'):
            lumas.append(m['mean_luma'])
        errors.extend(check_frame_metrics(p.name, m, args))

    temporal = None
    if check_temporal and len(lumas) >= 3:
        t_errs, temporal = check_temporal_flicker(lumas, str(paths[0].parent), args)
        errors.extend(t_errs)

    return {
        'kind': 'png_set',
        'count': len(paths),
        'frames': frames,
        'temporal': temporal,
        'errors': errors,
        'ok': len(errors) == 0 and len(paths) > 0,
    }


def verify_video(path: Path, args) -> dict:
    w, h = ffprobe_video(path)
    frame_bytes = w * h * 3
    cmd = ['ffmpeg', '-v', 'error', '-i', str(path), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-']
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    errors = []
    lumas = []
    dyn_ranges = []
    edge_energies = []
    checked = 0
    idx = 0
    try:
        assert proc.stdout is not None
        while True:
            buf = proc.stdout.read(frame_bytes)
            if not buf:
                break
            if len(buf) != frame_bytes:
                errors.append(f'{path.name} frame {idx}: truncated ({len(buf)}/{frame_bytes} bytes)')
                break
            if idx % args.stride == 0:
                rgb = np.frombuffer(buf, dtype=np.uint8).reshape((h, w, 3))
                m = analyze_frame(rgb)
                checked += 1
                if not m.get('corrupt'):
                    lumas.append(m['mean_luma'])
                    dyn_ranges.append(m['dyn_range'])
                    edge_energies.append(m['edge_energy'])
                f_errs = check_frame_metrics(f'{path.name}#f{idx}', m, args)
                if f_errs and len(errors) < 20:
                    errors.extend(f_errs)
                if args.max_frames > 0 and checked >= args.max_frames:
                    break
            idx += 1
    finally:
        if proc.stdout:
            proc.stdout.close()
        stderr = proc.stderr.read().decode('utf-8', 'replace') if proc.stderr else ''
        if proc.stderr:
            proc.stderr.close()
        proc.terminate()
        rc = proc.wait()
        if args.max_frames == 0 and rc != 0:
            errors.append(f'{path.name}: ffmpeg exited {rc}: {stderr.strip()}')

    if checked == 0:
        errors.append(f'{path.name}: decoded 0 frames')

    t_errs, temporal = check_temporal_flicker(lumas, path.name, args) if len(lumas) >= 3 else ([], None)
    errors.extend(t_errs)
    return {
        'kind': 'video',
        'file': str(path),
        'width': w,
        'height': h,
        'frames_checked': checked,
        'mean_luma_range': [round(min(lumas), 2), round(max(lumas), 2)] if lumas else [0.0, 0.0],
        'min_dyn_range': round(min(dyn_ranges), 2) if dyn_ranges else 0.0,
        'min_edge_energy': round(min(edge_energies), 3) if edge_energies else 0.0,
        'temporal': temporal,
        'errors': errors,
        'ok': len(errors) == 0 and checked > 0,
    }


def run_light_check(oracle_dir: str, replay_dir: str) -> dict:
    here = Path(__file__).resolve().parent
    sh_script = here / 'light-check.sh'
    py_script = here / 'light-check.py'
    cmd = [str(sh_script), oracle_dir, replay_dir] if sh_script.is_file() else [sys.executable, str(py_script), oracle_dir, replay_dir]
    res = subprocess.run(cmd, capture_output=True, text=True)
    msg = (res.stdout + res.stderr).strip()
    return {
        'oracle': oracle_dir,
        'replay': replay_dir,
        'ok': res.returncode == 0 and 'LIGHT equal' in msg,
        'returncode': res.returncode,
        'output': msg,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description='Verify rendered frames/videos for corruption, flicker, lighting range, and light parity.')
    ap.add_argument('inputs', nargs='*', help='MP4 videos, PNG files, or directories of PNG keyframes')
    ap.add_argument('--stride', type=int, default=1, help='Check every Nth video frame (default: 1)')
    ap.add_argument('--max-frames', type=int, default=600, help='Max frames per video (0 = all, default: 600)')
    ap.add_argument('--temporal', action='store_true', help='Also run 1-frame flicker check across PNG directory order')
    ap.add_argument('--min-mean-luma', type=float, default=2.0)
    ap.add_argument('--min-p99-luma', type=float, default=20.0)
    ap.add_argument('--min-std-luma', type=float, default=4.0)
    ap.add_argument('--min-dyn-range', type=float, default=40.0)
    ap.add_argument('--min-edge-energy', type=float, default=0.5)
    ap.add_argument('--min-unique-colors', type=int, default=12)
    ap.add_argument('--flicker-thresh', type=float, default=28.0)
    ap.add_argument('--flicker-baseline-tol', type=float, default=12.0)
    ap.add_argument('--max-flicker-spikes', type=int, default=0)
    ap.add_argument('--light-oracle', default=None, help='Optional oracle statelog dir for byte-exact light-check.py')
    ap.add_argument('--light-replay', default=None, help='Optional C replay statelog dir for byte-exact light-check.py')
    ap.add_argument('--json-out', default=None, help='Optional JSON report output path')
    a = ap.parse_args()

    if not a.inputs and not (a.light_oracle and a.light_replay):
        ap.error('provide at least one PNG/dir/MP4 input or --light-oracle + --light-replay')

    results = []
    all_ok = True
    loose_pngs: list[Path] = []
    for raw in a.inputs:
        p = Path(raw).expanduser()
        if p.is_dir():
            pngs = sorted(p.glob('*.png'), key=natural_key)
            if not pngs:
                results.append({'kind': 'png_set', 'dir': str(p), 'ok': False, 'errors': [f'{p}: no .png files found']})
                all_ok = False
                continue
            r = verify_pngs(pngs, a, check_temporal=a.temporal)
            results.append(r)
            all_ok = all_ok and r['ok']
        elif p.suffix.lower() == '.png':
            loose_pngs.append(p)
        elif p.is_file():
            r = verify_video(p, a)
            results.append(r)
            all_ok = all_ok and r['ok']
        else:
            results.append({'kind': 'missing', 'path': str(p), 'ok': False, 'errors': [f'{p}: not found']})
            all_ok = False

    if loose_pngs:
        r = verify_pngs(loose_pngs, a, check_temporal=a.temporal)
        results.append(r)
        all_ok = all_ok and r['ok']

    light_res = None
    if a.light_oracle or a.light_replay:
        if not (a.light_oracle and a.light_replay):
            ap.error('--light-oracle and --light-replay must both be specified')
        light_res = run_light_check(a.light_oracle, a.light_replay)
        all_ok = all_ok and light_res['ok']

    report = {'ok': all_ok, 'results': results, 'light_check': light_res}
    if a.json_out:
        out_p = Path(a.json_out).expanduser()
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_text(json.dumps(report, indent=2) + '\n')

    for r in results:
        if r['kind'] == 'png_set':
            for m in r.get('frames', []):
                print(
                    f'PNG {os.path.basename(m["file"])}: {m.get("width", 0)}x{m.get("height", 0)} '
                    f'luma={m.get("mean_luma", 0):.1f} std={m.get("std_luma", 0):.1f} '
                    f'dyn={m.get("dyn_range", 0):.1f} edge={m.get("edge_energy", 0):.2f} '
                    f'qcol={m.get("unique_qcolors", 0)}'
                )
        elif r['kind'] == 'video':
            t = r.get('temporal') or {}
            print(
                f'VID {os.path.basename(r["file"])}: {r["width"]}x{r["height"]} '
                f'checked={r["frames_checked"]} luma={r["mean_luma_range"][0]:.1f}..{r["mean_luma_range"][1]:.1f} '
                f'min_dyn={r["min_dyn_range"]:.1f} min_edge={r["min_edge_energy"]:.2f} '
                f'max_spike={t.get("max_1frame_spike", 0):.1f} spikes={t.get("flicker_spikes", 0)}'
            )
        for err in r.get('errors', []):
            print(f'FAIL: {err}', file=sys.stderr)
    if light_res is not None:
        print(f'LIGHT: {light_res["output"]}')

    print('PASS' if all_ok else 'FAIL')
    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
