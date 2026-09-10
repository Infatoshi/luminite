#!/usr/bin/env python3
"""Emit tick_sim_layout.inc and tick_sim_bind.inc from the format-3 tick schema.

Extends gen_tick_schema_inc.py (import, do not fork). Never hand-edit the
generated includes. Nested object kinds that cannot flatten are listed in
TICK_SIM_UNBOUND with a reason.
"""

from __future__ import annotations

import importlib.util
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location(
    "gen_tick_schema_inc", HERE / "gen_tick_schema_inc.py"
)
if _spec is None or _spec.loader is None:
    raise SystemExit("FAIL gen_tick_sim_inc: cannot import gen_tick_schema_inc.py")
tschema = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tschema)

MAX_ARRAY_ELEMS = 512 * 1024
MAX_VALUE_ARRAY = 64
WORLD_SECTION = 0
PLAYER_SECTION = 8
NPC_SECTION = 9
PROJ_SECTION = 10
ITEM_SECTION = 11
URAND_SECTION = 12

ENTITY_CLR = {
    "Terraria.Player",
    "Terraria.NPC",
    "Terraria.Projectile",
    "Terraria.Item",
    "Terraria.Entity",
    "Terraria.Gore",
    "Terraria.Dust",
}

WORLD_FLATTEN_CLR = {
    "Terraria.GameContent.TeleportPylonsSystem",
    "Terraria.GameContent.Events.MysticLogFairiesEvent",
    "Terraria.DataStructures.TileObjectPreviewData",
    "Terraria.SceneMetrics",
}

# Player.mount is a class, but aiStyle 76 (and mount abilities) read and write
# the scalar Mount fields. Nested MountData / delegates stay unbound.
PLAYER_FLATTEN_CLR = {
    "Terraria.Mount",
}

# Player.inventory is Item[59]; lastVisualizedSelectedItem is a nested Item.
# Bind through TSB_ITEM_LAYOUT using the pool Item rows. Do not emit a second
