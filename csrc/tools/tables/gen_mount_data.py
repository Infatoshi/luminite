#!/usr/bin/env python3
"""Generate src/player/mount_data.inc from the oracle's Mount.mounts data.

The oracle has no MountData table dump, but a mounted player carries the
whole MountData object in the tick schema (Player.mount._data), and the state
log prints every field on the tick the mount is set. One cached oracle run per
mount type (tbl-mount-N: quick-mount on tick 2, recorded with
scen/pf-mk.sh and tapes/tbl-mount.tape, carts on the pf-cart-mech track) gives
the dump:

  gen_mount_data.py --extract --runs DIR --statelog-tool statelog.py --dump OUT.jsonl
  gen_mount_data.py --dump OUT.jsonl            (write src/player/mount_data.inc)
  gen_mount_data.py --dump OUT.jsonl --check    (exit 1 if stale)

Mount.Initialize (Mount.cs 428) builds the data; the dump is what it built.
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_common import fail, load_jsonl, write_if_changed  # noqa: E402

MOUNT_COUNT = 54
YOFF_MAX = 32

# tr_mount_data_t column order (src/player/mount.c) -> MountData field.
COLUMNS = [
    ("spawnDust", "i"), ("spawnDustNoGravity", "b"), ("buff", "i"), ("extraBuff", "i"),
    ("heightBoost", "i"), ("flightTimeMax", "i"), ("fallDamage", "f"), ("runSpeed", "f"),
    ("dashSpeed", "f"), ("acceleration", "f"), ("jumpHeight", "i"), ("jumpSpeed", "f"),
    ("swimSpeed", "f"), ("constantJump", "b"), ("fatigueMax", "i"), ("abilityChargeMax", "i"),
    ("abilityCooldown", "i"), ("abilityDuration", "i"), ("standingFrameStart", "i"),
    ("standingFrameCount", "i"), ("standingFrameDelay", "i"), ("runningFrameStart", "i"),
    ("runningFrameCount", "i"), ("runningFrameDelay", "i"), ("flyingFrameStart", "i"),
    ("flyingFrameCount", "i"), ("flyingFrameDelay", "i"), ("inAirFrameStart", "i"),
    ("inAirFrameCount", "i"), ("inAirFrameDelay", "i"), ("idleFrameStart", "i"),
    ("idleFrameCount", "i"), ("idleFrameDelay", "i"), ("idleFrameLoop", "b"),
    ("swimFrameStart", "i"), ("swimFrameCount", "i"), ("swimFrameDelay", "i"),
    ("dashingFrameStart", "i"), ("dashingFrameCount", "i"), ("dashingFrameDelay", "i"),
    ("Minecart", "b"), ("MinecartDirectional", "b"), ("usesHover", "b"),
    ("blockExtraJumps", "b"), ("emitsLight", "b"), ("xOffset", "i"), ("yOffset", "i"),
    ("playerHeadOffset", "i"), ("bodyFrame", "i"), ("totalFrames", "i"),
    ("lightColor.X", "f"), ("lightColor.Y", "f"), ("lightColor.Z", "f"),
]
# Fields the port keeps as constants (mount.c install_mount_data) or does not
# carry; the generator checks they hold the values it assumes.
CONSTANTS = {
    "MinecartUpgradeAcceleration": 0.1, "MinecartUpgradeDashSpeed": 20.0,
    "MinecartUpgradeJumpHeight": 15, "MinecartUpgradeJumpSpeed": 5.15,
    "MinecartUpgradeRunSpeed": 20.0, "playerXOffset": 0,
    "textureWidth": 0, "textureHeight": 0,
}

LINE = re.compile(r"co:Main\.player\[0\]\.mount\.(_type|_data\.([A-Za-z.]+(?:\[\d+\])?)): (.*) -> (.*)$")


def f32(v: float) -> float:
    return struct.unpack("<f", struct.pack("<f", v))[0]


def c_float(v: float) -> str:
    x = f32(v)
    for p in range(1, 12):
        s = "%.*f" % (p, x)
        if f32(float(s)) == x:
            break
    return s + "f"


def parse_value(text: str):
    text = text.strip()
    if text in ("True", "False"):
        return text == "True"
    try:
        return int(text)
    except ValueError:
        return float(text)


def extract(args) -> None:
    rows = []
    for t in range(MOUNT_COUNT):
        run = Path(args.runs) / f"tbl-mount-{t}" / "statelog"
        if not run.is_dir():
            fail(f"no oracle run {run}")
        out = subprocess.run(
            ["uv", "run", "--quiet", "--with", "zstandard", "python", args.statelog_tool,
             "show", str(run), "0-8", "--limit", "1000000"],
            check=True, capture_output=True, text=True).stdout
        fields: dict = {}
        mtype = None
        for line in out.splitlines():
            m = LINE.search(line.strip())
            if not m:
                continue
            if m.group(1) == "_type":
                mtype = parse_value(m.group(4))
                continue
            if m.group(4).strip() in ("(absent)", "None"):
                continue
            fields[m.group(2)] = parse_value(m.group(4))
        if mtype != t:
            fail(f"tbl-mount-{t}: mount._type became {mtype}, not {t}")
        n = fields.get("playerYOffsets.count")
        if n is None:
            fail(f"tbl-mount-{t}: no playerYOffsets")
        yoff = [fields.get(f"playerYOffsets[{i}]", 0) for i in range(n)]
        rows.append({"type": t, "fields": {k: v for k, v in fields.items()
                                            if not k.startswith("playerYOffsets")},
                     "playerYOffsets": yoff})
    Path(args.dump).parent.mkdir(parents=True, exist_ok=True)
    with open(args.dump, "w", encoding="utf-8") as fh:
        for r in rows:
            fh.write(json.dumps(r, sort_keys=True) + "\n")
    print(f"extracted {len(rows)} mount rows -> {args.dump}")


def generate(args) -> None:
    rows = sorted(load_jsonl(Path(args.dump)), key=lambda r: r["type"])
    if [r["type"] for r in rows] != list(range(MOUNT_COUNT)):
        fail("dump must hold mount types 0..%d" % (MOUNT_COUNT - 1))
    lines = [
        "/* Generated by tools/tables/gen_mount_data.py from the oracle's",
        " * Mount.mounts data (Mount.Initialize Mount.cs:428), read off the state",
        " * logs of the tbl-mount-N runs. Do not hand-edit. */",
        "enum { TR_MOUNT_YOFF_MAX = %d };" % YOFF_MAX,
        "",
        "/* spawn_dust, spawn_dust_no_gravity, buff, extra_buff, height_boost, flight_time_max, fall_damage, run_speed, dash_speed, acceleration, jump_height, jump_speed, swim_speed, constant_jump, fatigue_max, ability_charge_max, ability_cooldown, ability_duration, standing_frame_start, standing_frame_count, standing_frame_delay, running_frame_start, running_frame_count, running_frame_delay, flying_frame_start, flying_frame_count, flying_frame_delay, in_air_frame_start, in_air_frame_count, in_air_frame_delay, idle_frame_start, idle_frame_count, idle_frame_delay, idle_frame_loop, swim_frame_start, swim_frame_count, swim_frame_delay, dashing_frame_start, dashing_frame_count, dashing_frame_delay, minecart, minecart_directional, uses_hover, block_extra_jumps, emits_light, x_offset, y_offset, player_head_offset, body_frame, total_frames, light_r, light_g, light_b */",
        "static const tr_mount_data_t k_mounts[TR_MOUNT_COUNT] = {",
    ]
    yoff_lines, yoff_n = [], []
    for r in rows:
        f = r["fields"]
        for k, v in CONSTANTS.items():
            if k in f and (f32(f[k]) if isinstance(v, float) else f[k]) != (f32(v) if isinstance(v, float) else v):
                fail(f"mount {r['type']}: {k} = {f[k]}, the port assumes {v}")
        cells = []
        for name, kind in COLUMNS:
            if name not in f:
                fail(f"mount {r['type']}: no {name}")
            v = f[name]
            cells.append(c_float(v) if kind == "f" else str(int(v)) if kind == "i" else ("1" if v else "0"))
        lines.append("    /* %d */ { %s }," % (r["type"], ", ".join(cells)))
        y = r["playerYOffsets"]
        if len(y) > YOFF_MAX:
            fail(f"mount {r['type']}: {len(y)} playerYOffsets > {YOFF_MAX}")
        yoff_lines.append("    /* %d */ { %s }," % (r["type"], ", ".join(str(v) for v in y + [0] * (YOFF_MAX - len(y)))))
        yoff_n.append(str(len(y)))
    lines += ["};", "", "static const int32_t k_mount_yoff[TR_MOUNT_COUNT][TR_MOUNT_YOFF_MAX] = {"]
    lines += yoff_lines + ["};", "", "static const int32_t k_mount_yoff_n[TR_MOUNT_COUNT] = {",
                           "    " + ", ".join(yoff_n), "};", "", ""]
    text = "\n".join(lines)
    path = Path(args.out_dir) / "src/player/mount_data.inc"
    if args.check:
        if not path.is_file() or path.read_text(encoding="utf-8") != text:
            fail(f"stale generated file: {path}")
        print(f"PASS mount_data {len(rows)} rows")
    else:
        write_if_changed(path, text)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dump", required=True)
    ap.add_argument("--extract", action="store_true")
    ap.add_argument("--runs")
    ap.add_argument("--statelog-tool")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--out-dir", default=str(Path(__file__).resolve().parents[2]))
    args = ap.parse_args()
    if args.extract:
        if not args.runs or not args.statelog_tool:
            fail("--extract needs --runs and --statelog-tool")
        extract(args)
    else:
        generate(args)


if __name__ == "__main__":
    main()
