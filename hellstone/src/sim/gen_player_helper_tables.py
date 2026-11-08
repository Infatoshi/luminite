#!/usr/bin/env python3
"""Emit player_helper_tables.inc from oracle dumps. Do not hand-edit the .inc."""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

ITEM_COUNT = 5456
DUMP_ENTITIES = Path(LUMINITE_ROOT + "/out/cs/tables/dump_entities/item_defaults.jsonl")
DUMP_SETS = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/item_sets.jsonl")
AMMO_CS = Path(
    LUMINITE_ROOT + "/out/agents/autopilot/promotions/integ-wave1"
    "/cs/tModLoader/src/tModLoader/Terraria/ID/AmmoID.cs"
)
AMMO_TML = Path(
    LUMINITE_ROOT + "/out/agents/autopilot/promotions/integ-wave1"
    "/cs/tModLoader/src/tModLoader/Terraria/ID/AmmoID.TML.cs"
)
OUT = Path(__file__).with_name("player_helper_tables.inc")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_jsonl(path: Path, count: int) -> list[dict]:
    rows: list[dict | None] = [None] * count
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            obj = json.loads(line)
            if "id" not in obj:
                raise SystemExit(f"{path}: line {line_no} missing id")
            i = obj["id"]
            if not isinstance(i, int) or i < 0 or i >= count:
                raise SystemExit(f"{path}: line {line_no} id {i} out of range")
            if rows[i] is not None:
                raise SystemExit(f"{path}: duplicate id {i}")
            rows[i] = obj
    for i, row in enumerate(rows):
        if row is None:
            raise SystemExit(f"{path}: missing id {i}")
    return rows  # type: ignore[return-value]


def parse_ammo_constants(path: Path) -> dict[str, int]:
    text = path.read_text(encoding="utf-8")
    found = dict(re.findall(r"public static int (\w+)\s*=\s*(-?\d+)\s*;", text))
    out = {k: int(v) for k, v in found.items()}
    if not out:
        raise SystemExit(f"{path}: no AmmoID constants")
    return out


def parse_ammo_set_names(path: Path, set_name: str) -> list[str]:
    text = path.read_text(encoding="utf-8")
    m = re.search(
        rf"public static bool\[\] {re.escape(set_name)}\s*=\s*Factory\.CreateBoolSet\((.*?)\);",
        text,
        re.S,
    )
    if m is None:
        raise SystemExit(f"{path}: missing {set_name}")
    body = m.group(1)
    names = re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\b", body)
    names = [n for n in names if n not in ("false", "true", "Factory", "CreateBoolSet")]
    if not names:
        raise SystemExit(f"{path}: {set_name} has no ids")
    return names


def pack_bits(flags: list[int]) -> list[int]:
    n = (len(flags) + 7) // 8
    out = [0] * n
    for i, v in enumerate(flags):
        if v:
            out[i >> 3] |= 1 << (i & 7)
    return out


def emit_i32_array(name: str, values: list[int]) -> str:
    parts = [f"static const int32_t {name}[{len(values)}] = {{"]
    line = "    "
    for i, v in enumerate(values):
        token = f"{v}"
        if i + 1 != len(values):
            token += ","
        if len(line) + len(token) + 1 > 100:
            parts.append(line)
            line = "    " + token + " "
        else:
            if not line.endswith("    "):
                line += " "
            line += token
    parts.append(line.rstrip())
    parts.append("};")
    return "\n".join(parts)


def emit_u8_array(name: str, values: list[int]) -> str:
    parts = [f"static const uint8_t {name}[{len(values)}] = {{"]
    line = "    "
    for i, v in enumerate(values):
        token = f"0x{v:02x}u"
        if i + 1 != len(values):
            token += ","
        if len(line) + len(token) + 1 > 100:
            parts.append(line)
            line = "    " + token + " "
        else:
            if not line.endswith("    "):
                line += " "
            line += token
    parts.append(line.rstrip())
    parts.append("};")
    return "\n".join(parts)


def main() -> int:
    if not DUMP_ENTITIES.is_file():
        print(f"missing dump {DUMP_ENTITIES}", file=sys.stderr)
        return 1
    if not DUMP_SETS.is_file():
        print(f"missing dump {DUMP_SETS}", file=sys.stderr)
        return 1
    if not AMMO_CS.is_file() or not AMMO_TML.is_file():
        print("missing AmmoID.cs for set generation", file=sys.stderr)
        return 1

    items = load_jsonl(DUMP_ENTITIES, ITEM_COUNT)
    sets = load_jsonl(DUMP_SETS, ITEM_COUNT)
    ammo = parse_ammo_constants(AMMO_CS)

    damage = []
    use_ammo = []
    for row in items:
        if "damage" not in row or "useAmmo" not in row:
            raise SystemExit("item_defaults missing damage or useAmmo")
        if not isinstance(row["damage"], int) or not isinstance(row["useAmmo"], int):
            raise SystemExit("item_defaults damage/useAmmo must be int")
        damage.append(row["damage"])
        use_ammo.append(row["useAmmo"])

    nebula = []
    specialist = []
    for row in sets:
        if "NebulaPickup" not in row or "IsRangedSpecialistWeapon" not in row:
            raise SystemExit("item_sets missing NebulaPickup or IsRangedSpecialistWeapon")
        nebula.append(1 if row["NebulaPickup"] else 0)
        specialist.append(1 if row["IsRangedSpecialistWeapon"] else 0)

    def ammo_flags(set_name: str) -> list[int]:
        flags = [0] * ITEM_COUNT
        for name in parse_ammo_set_names(AMMO_TML, set_name):
            if name not in ammo:
                raise SystemExit(f"AmmoID.{name} missing for {set_name}")
            idx = ammo[name]
            if idx < 0 or idx >= ITEM_COUNT:
                raise SystemExit(f"AmmoID.{name}={idx} out of range")
            flags[idx] = 1
        return flags

    is_arrow = ammo_flags("IsArrow")
    is_bullet = ammo_flags("IsBullet")
    is_specialist = ammo_flags("IsSpecialist")

    text = []
    text.append("/* Generated by gen_player_helper_tables.py. Do not hand-edit. */")
    text.append(f"#define TR_PLAYER_HELPER_ITEM_COUNT {ITEM_COUNT}")
    text.append(f'#define TR_PLAYER_HELPER_ITEM_DEFAULTS_SHA256 "{sha256_file(DUMP_ENTITIES)}"')
    text.append(f'#define TR_PLAYER_HELPER_ITEM_SETS_SHA256 "{sha256_file(DUMP_SETS)}"')
    text.append("")
    text.append(emit_i32_array("tr_ph_item_damage", damage))
    text.append("")
    text.append(emit_i32_array("tr_ph_item_use_ammo", use_ammo))
    text.append("")
    text.append(emit_u8_array("tr_ph_nebula_pickup_bits", pack_bits(nebula)))
    text.append("")
    text.append(emit_u8_array("tr_ph_specialist_weapon_bits", pack_bits(specialist)))
    text.append("")
    text.append(emit_u8_array("tr_ph_ammo_is_arrow_bits", pack_bits(is_arrow)))
    text.append("")
    text.append(emit_u8_array("tr_ph_ammo_is_bullet_bits", pack_bits(is_bullet)))
    text.append("")
    text.append(emit_u8_array("tr_ph_ammo_is_specialist_bits", pack_bits(is_specialist)))
    text.append("")
    OUT.write_text("\n".join(text), encoding="utf-8")
    print(f"wrote {OUT} bytes={OUT.stat().st_size}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
