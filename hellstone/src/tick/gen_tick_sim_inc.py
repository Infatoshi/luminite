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
    # NPC.RevengeManager: _gameTime is ticked by DoUpdateInWorld every tick;
    # flattened so the tick (and the GPU env) read a typed field. _markers
    # stays in the checkpoint tree.
    "Terraria.GameContent.CoinLossRevengeSystem",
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
# tr_tick_item_t.
PLAYER_ITEM_ARRAY_FIELDS = {
    "inventory",
}
PLAYER_NESTED_ITEM_FIELDS = {
    "lastVisualizedSelectedItem",
}

# Player.bank4 is a Chest. Bind Chest.item (40 slots, Chest.maxItems) so
# GetItem_VoidVault / ItemSpaceForCofveve can read and write the void vault.
PLAYER_CHEST_ITEM_FIELDS = {
    "bank4": 40,
}

# Armor/dye/miscDyes stay Item[] in the checkpoint tree. Bind the scalar
# fields UpdateDyes and UpdateVisibleAccessories read. Inventory stays a
# full Item array for ItemCheck.
PLAYER_ITEM_SCALAR_ARRAY_FIELDS = {
    "armor": (
        "type",
        "stack",
        "dye",
        "headSlot",
        "bodySlot",
        "legSlot",
        "handOnSlot",
        "handOffSlot",
        "backSlot",
        "frontSlot",
        "shoeSlot",
        "waistSlot",
        "shieldSlot",
        "neckSlot",
        "faceSlot",
        "beardSlot",
        "balloonSlot",
        "wingSlot",
        "stringColor",
    ),
    "dye": ("type", "stack", "dye"),
    "miscDyes": ("type", "stack", "dye"),
}

# ExtraJumpLoader.ResetEnableFlags writes ExtraJumpState[] in ResetEffects.
VALUE_ARRAY_FLATTEN_CLR = {
    "Terraria.DataStructures.ExtraJumpState",
}

SCALAR_KINDS = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 20, 21, 22, 23, 24, 25, 28, 29
}

C_KEYWORDS = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "while", "_alignas", "_alignof",
    "_atomic", "_bool", "_complex", "_generic", "_imaginary", "_noreturn",
    "_static_assert", "_thread_local", "true", "false",
}

KIND_C = {
    1: "uint8_t",
    2: "int8_t",
    3: "uint8_t",
    4: "int16_t",
    5: "uint16_t",
    6: "int32_t",
    7: "uint32_t",
    8: "int64_t",
    9: "uint64_t",
    10: "float",
    11: "double",
    12: "int32_t",
    13: "int32_t",
    20: "tr_tick_point_t",
    21: "tr_tick_point16_t",
    22: "tr_tick_rect_t",
    23: "tr_tick_vec2_t",
    24: "tr_tick_vec2d_t",
    25: "tr_tick_color_t",
    28: "tr_tick_guid_t",
    29: "tr_tick_datetime_t",
    30: "tr_tick_slot_t",
}

TSB_NAME = {
    1: "TSB_BOOL",
    2: "TSB_I8",
    3: "TSB_U8",
    4: "TSB_I16",
    5: "TSB_U16",
    6: "TSB_I32",
    7: "TSB_U32",
    8: "TSB_I64",
    9: "TSB_U64",
    10: "TSB_F32",
    11: "TSB_F64",
    12: "TSB_STRING",
    13: "TSB_ENUM",
    20: "TSB_POINT",
    21: "TSB_POINT16",
    22: "TSB_RECT",
    23: "TSB_VEC2",
    24: "TSB_VEC2D",
    25: "TSB_COLOR",
    28: "TSB_GUID",
    29: "TSB_DATETIME",
    30: "TSB_SLOT",
}

PREFIX_STRIP = (
    "Terraria.GameContent.Events.",
    "Terraria.GameContent.",
    "Terraria.",
    "Main.",
)


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_tick_sim_inc: " + msg)


def c_escape(s: str) -> str:
    return tschema.c_escape(s)


def protect_acronyms(name: str) -> str:
    repl = (
        ("NPCs", "Npcs"),
        ("NPC", "Npc"),
        ("IDs", "Ids"),
        ("ID", "Id"),
        ("BGs", "Bgs"),
        ("BG", "Bg"),
        ("AI", "Ai"),
        ("UI", "Ui"),
        ("HP", "Hp"),
        ("DD2", "Dd2"),
    )
    out = name
    for a, b in repl:
        out = out.replace(a, b)
    return out


def camel_to_snake(name: str) -> str:
    name = protect_acronyms(name.lstrip("_"))
    out: list[str] = []
    for i, ch in enumerate(name):
        if ch.isupper():
            if i > 0 and (name[i - 1].islower() or name[i - 1].isdigit()):
                out.append("_")
            elif (
                i > 0
                and i + 1 < len(name)
                and name[i + 1].islower()
                and name[i - 1].isupper()
            ):
                out.append("_")
        if ch in "+.`":
            out.append("_")
        elif ch.isalnum() or ch == "_":
            out.append(ch.lower())
        else:
            out.append("_")
    s = "".join(out)
    while "__" in s:
        s = s.replace("__", "_")
    return s.strip("_")


def ident_ok(name: str) -> str:
    if not name:
        name = "field"
    if name[0].isdigit():
        name = "f_" + name
    if name in C_KEYWORDS:
        name = name + "_v"
    return name


def world_ident(path: str) -> str:
    p = path
    for pref in PREFIX_STRIP:
        if p.startswith(pref):
            p = p[len(pref):]
            break
    parts = [camel_to_snake(x) for x in p.split(".") if x]
    return ident_ok("_".join(x for x in parts if x))


def field_ident(name: str) -> str:
    return ident_ok(camel_to_snake(name))


def layout_ident(wire: str) -> str:
    s = wire.split(",")[0]
    s = s.replace("+", ".")
    parts = s.split(".")
    tail = parts[-1] if parts else "obj"
    if tail in ("Player", "NPC", "Projectile", "Item") and len(parts) >= 2:
        return ident_ok(camel_to_snake(parts[-2] + "_" + tail) if parts[-2] != "Terraria" else camel_to_snake(tail))
    return ident_ok(camel_to_snake(tail))


def strip_assembly(clr: str) -> str:
    depth = 0
    for i, ch in enumerate(clr):
        if ch == "[":
            depth += 1
        elif ch == "]":
            depth -= 1
        elif ch == "," and depth == 0:
            return clr[:i].strip()
    return clr.strip()


def peel_array(clr: str) -> tuple[str, int]:
    s = strip_assembly(clr)
    if s.endswith("[,]"):
        return s[:-3], 2
    if s.endswith("[,,]"):
        return s[:-4], 3
    if s.endswith("[]"):
        return s[:-2], 1
    return s, 0


def kind_from_clr(clr: str) -> int:
    s = strip_assembly(clr)
    table = {
        "System.Boolean": 1,
        "System.SByte": 2,
        "System.Byte": 3,
        "System.Int16": 4,
        "System.UInt16": 5,
        "System.Int32": 6,
        "System.UInt32": 7,
        "System.Int64": 8,
        "System.UInt64": 9,
        "System.Single": 10,
        "System.Double": 11,
        "System.String": 12,
        "Microsoft.Xna.Framework.Point": 20,
        "Terraria.DataStructures.Point16": 21,
        "Microsoft.Xna.Framework.Rectangle": 22,
        "Microsoft.Xna.Framework.Vector2": 23,
        "Microsoft.Xna.Framework.Vector2D": 24,
        "Microsoft.Xna.Framework.Color": 25,
        "System.Guid": 28,
        "System.DateTime": 29,
    }
    if s in table:
        return table[s]
    if s.endswith("[]") or "[," in s:
        return 14
    if s.startswith("System.Collections.Generic.List`"):
        return 15
    if s.startswith("System.Collections.Generic.Queue`"):
        return 16
    if s.startswith("System.Collections.Generic.HashSet`"):
        return 17
    if s.startswith("System.Collections.Generic.Dictionary`"):
        return 18
    return 19


def is_value_layout(layout: dict) -> bool:
    return (layout.get("base_type") or "") == "System.ValueType"


def rd_i32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated i32 in packed harvest")
    return struct.unpack_from("<i", data, o)[0], o + 4


def rd_u32(data: bytes, o: int) -> tuple[int, int]:
    if o + 4 > len(data):
        fail("truncated u32 in packed harvest")
    return struct.unpack_from("<I", data, o)[0], o + 4


def rd_str(data: bytes, o: int) -> tuple[str | None, int]:
    n, o = rd_i32(data, o)
    if n < 0:
        return None, o
    if o + n > len(data):
        fail("truncated string in packed harvest")
    return data[o : o + n].decode("utf-8"), o + n


def skip_value(data: bytes, o: int) -> int:
    if o >= len(data):
        fail("truncated value in packed harvest")
    kind = data[o]
    o += 1
    if kind == 0:
        return o
    if kind in (1, 2, 3):
        return o + 1
    if kind in (4, 5):
        return o + 2
    if kind in (6, 7, 10):
        return o + 4
    if kind in (8, 9, 11):
        return o + 8
    if kind == 12:
        _, o = rd_str(data, o)
        return o
    if kind == 13:
        _, o = rd_str(data, o)
        return o + 4
    if kind in (14, 15, 16, 17):
        _, o = rd_str(data, o)
        if kind == 14:
            rank, o = rd_i32(data, o)
            total = 1
            for _ in range(rank):
                ln, o = rd_i32(data, o)
                total *= ln
            count = total
        else:
            count, o = rd_i32(data, o)
        for _ in range(count):
            o = skip_value(data, o)
        return o
    if kind == 18:
        _, o = rd_str(data, o)
        n, o = rd_i32(data, o)
        for _ in range(n):
            o = skip_value(data, o)
            o = skip_value(data, o)
        return o
    if kind == 19:
        _, o = rd_str(data, o)
        n, o = rd_i32(data, o)
        for _ in range(n):
            _, o = rd_str(data, o)
            o = skip_value(data, o)
        return o
    if kind == 20:
        return o + 8
    if kind == 21:
        return o + 4
    if kind == 22:
        return o + 16
    if kind == 23:
        return o + 8
    if kind == 24:
        return o + 16
    if kind == 25:
        return o + 4
    if kind == 26:
        return skip_value(data, o)
    if kind == 27:
        _, o = rd_str(data, o)
        o = skip_value(data, o)
        return skip_value(data, o)
    if kind == 28:
        return o + 16
    if kind == 29:
        return o + 12
    if kind == 30:
        return o + 5
    fail("unknown packed kind %d" % kind)
    return o


def peek_array(data: bytes, o: int) -> dict | None:
    if o >= len(data):
        return None
    kind = data[o]
    info: dict = {"kind": kind}
    if kind == 0:
        return info
    if kind != 14:
        if kind in (15, 16, 17):
            oo = o + 1
            t, oo = rd_str(data, oo)
            n, oo = rd_i32(data, oo)
            info.update(type=t, n=n)
            return info
        if kind == 19:
            oo = o + 1
            t, oo = rd_str(data, oo)
            n, oo = rd_i32(data, oo)
            info.update(type=t, n=n)
            return info
        return info
    oo = o + 1
    t, oo = rd_str(data, oo)
    rank, oo = rd_i32(data, oo)
    lens = []
    total = 1
    for _ in range(rank):
        ln, oo = rd_i32(data, oo)
        lens.append(ln)
        total *= max(ln, 0)
    info.update(type=t, rank=rank, lengths=lens, n=total)
    return info


def parse_section_payloads(path: Path) -> list[tuple[str, bytes]]:
    data = path.read_bytes()
    mag, o = rd_u32(data, 0)
    ver, o = rd_u32(data, o)
    cnt, o = rd_i32(data, o)
    if mag != 0x31474D4C or ver != 1 or cnt < 0:
        fail("bad packed section " + str(path))
    out = []
    for _ in range(cnt):
        name, o = rd_str(data, o)
        plen, o = rd_i32(data, o)
        if plen < 0 or o + plen > len(data):
            fail("bad packed payload " + str(path))
        payload = data[o : o + plen]
        o += plen
        if name is None:
            fail("null packed name")
        out.append((name, payload))
    return out


def harvest_world_arrays(packed_dir: Path) -> dict[str, tuple[int, list[int]]]:
    rows = parse_section_payloads(packed_dir / "world_globals.bin")
    out: dict[str, tuple[int, list[int]]] = {}
    for name, payload in rows:
        info = peek_array(payload, 0)
        if not info or info.get("kind") != 14:
            continue
        lens = info.get("lengths") or []
        n = int(info.get("n") or 0)
        out[name] = (n, list(lens))
    return out


def harvest_world_objects(packed_dir: Path) -> dict[str, dict[str, tuple[int, list[int]]]]:
    """Array lengths inside packed world object fields (Main.SceneMetrics)."""
    rows = parse_section_payloads(packed_dir / "world_globals.bin")
    out: dict[str, dict[str, tuple[int, list[int]]]] = {}
    for name, payload in rows:
        nested = harvest_object_arrays(payload)
        if nested:
            out[name] = nested
    return out


def harvest_pool_caps(packed_dir: Path) -> dict[str, int]:
    rows = parse_section_payloads(packed_dir / "collections.bin")
    want = {
        "Main.player": "player",
        "Main.npc": "npc",
        "Main.projectile": "projectile",
        "Main.item": "item",
    }
    caps: dict[str, int] = {}
    for name, payload in rows:
        key = want.get(name)
        if not key:
            continue
        info = peek_array(payload, 0)
        if not info or info.get("kind") != 14:
            fail("entity array %s is not rank-1 in packed collections" % name)
        n = int(info.get("n") or 0)
        if n <= 0:
            fail("entity array %s has no slots" % name)
        caps[key] = n
    for key in ("player", "npc", "projectile", "item"):
        if key not in caps:
            fail("missing entity array harvest for " + key)
    return caps


def first_object_payload(array_payload: bytes) -> bytes | None:
    if not array_payload or array_payload[0] != 14:
        return None
    o = 1
    _, o = rd_str(array_payload, o)
    rank, o = rd_i32(array_payload, o)
    total = 1
    for _ in range(rank):
        ln, o = rd_i32(array_payload, o)
        total *= ln
    for _ in range(total):
        if o >= len(array_payload):
            break
        kind = array_payload[o]
        if kind == 19:
            start = o
            end = skip_value(array_payload, o)
            return array_payload[start:end]
        o = skip_value(array_payload, o)
    return None


def harvest_object_arrays(obj_payload: bytes) -> dict[str, tuple[int, list[int]]]:
    out: dict[str, tuple[int, list[int]]] = {}
    if not obj_payload or obj_payload[0] != 19:
        return out
    o = 1
    _, o = rd_str(obj_payload, o)
    n, o = rd_i32(obj_payload, o)
    for _ in range(n):
        name, o = rd_str(obj_payload, o)
        info = peek_array(obj_payload, o)
        if info and info.get("kind") == 14:
            out[name or ""] = (int(info.get("n") or 0), list(info.get("lengths") or []))
        o = skip_value(obj_payload, o)
    return out


def harvest_layout_arrays(packed_dir: Path) -> dict[str, dict[str, tuple[int, list[int]]]]:
    rows = parse_section_payloads(packed_dir / "collections.bin")
    mapping = {
        "Main.player": "Terraria.Player",
        "Main.npc": "Terraria.NPC",
        "Main.projectile": "Terraria.Projectile",
        "Main.item": "Terraria.Item",
    }
    out: dict[str, dict[str, tuple[int, list[int]]]] = {}
    for name, payload in rows:
        wire = mapping.get(name)
        if not wire:
            continue
        obj = first_object_payload(payload)
        if obj is None:
            out[wire] = {}
            continue
        out[wire] = harvest_object_arrays(obj)
    ur = parse_section_payloads(packed_dir / "random.bin")
    for name, payload in ur:
        if name != "Main._rand":
            continue
        if payload and payload[0] == 19:
            out["Terraria.Utilities.UnifiedRandom"] = harvest_object_arrays(payload)
    return out


class Member:
    __slots__ = ("ident", "ctype", "dims", "comment")

    def __init__(self, ident: str, ctype: str, dims: list[int] | None, comment: str):
        self.ident = ident
        self.ctype = ctype
        self.dims = dims or []
        self.comment = comment


class BindRow:
    __slots__ = ("section", "name", "sub", "kind", "elem_kind", "count", "offset_expr", "layout_index")

    def __init__(
        self,
        section: int,
        name: str,
        sub: str | None,
        kind: str,
        elem_kind: int,
        count: int,
        offset_expr: str,
        layout_index: int,
    ):
        self.section = section
        self.name = name
        self.sub = sub
        self.kind = kind
        self.elem_kind = elem_kind
        self.count = count
        self.offset_expr = offset_expr
        self.layout_index = layout_index


class UnboundRow:
    __slots__ = ("layout", "name", "reason")

    def __init__(self, layout: str, name: str, reason: str):
        self.layout = layout
        self.name = name
        self.reason = reason


class LayoutPlan:
    def __init__(self, wire: str, ident: str):
        self.wire = wire
        self.ident = ident
        self.members: list[Member] = []
        self.binds: list[BindRow] = []
        self.unbound: list[UnboundRow] = []
        self.used_nested: set[str] = set()


def unique_idents(raw: list[str]) -> list[str]:
    seen: dict[str, int] = {}
    out: list[str] = []
    for name in raw:
        base = name
        n = seen.get(base, 0)
        seen[base] = n + 1
        if n:
            ident = ident_ok("%s_%d" % (base, n))
        else:
            ident = base
        out.append(ident)
    return out


def classify_array(
    clr: str,
    harvest: tuple[int, list[int]] | None,
    layouts: dict[str, dict],
    name: str = "",
) -> tuple[str, str]:
    elem, rank = peel_array(clr)
    ek = kind_from_clr(elem)
    if harvest is None:
        return "unbound", "array length not in packed schema evidence"
    n, lens = harvest
    if n <= 0:
        return "unbound", "zero-length array"
    if n > MAX_ARRAY_ELEMS:
        return "unbound", "array too large (%d)" % n
    if ek in SCALAR_KINDS or ek == 12:
        return "array", ""
    if ek == 19:
        if name in PLAYER_ITEM_ARRAY_FIELDS and elem == "Terraria.Item":
            return "item_array", ""
        lay = layouts.get(elem)
        if lay and is_value_layout(lay) and n <= MAX_VALUE_ARRAY and lay.get("field_count", 0) > 0:
            return "value_array", ""
        return "unbound", "array of %s not flattened" % elem
    return "unbound", "array element kind %d not flattened" % ek


def flattenable_object(clr: str, layouts: dict[str, dict], allow_world: bool) -> tuple[bool, str]:
    if clr in ENTITY_CLR:
        return False, "entity reference"
    lay = layouts.get(clr)
    if lay is None:
        return False, "unknown object layout %s" % clr
    if int(lay.get("field_count") or 0) == 0:
        return False, "empty object layout"
    if is_value_layout(lay):
        return True, ""
    if allow_world and clr in WORLD_FLATTEN_CLR:
        return True, ""
    if clr in PLAYER_FLATTEN_CLR:
        return True, ""
    return False, "class reference not flattened"


def plan_layout(
    wire: str,
    layout: dict,
    layouts: dict[str, dict],
    harvest: dict[str, tuple[int, list[int]]],
    section: int,
    allow_world_flatten: bool,
    nested_plans: dict[str, LayoutPlan],
    depth: int,
) -> LayoutPlan:
    ident = {
        "Terraria.Player": "player",
        "Terraria.NPC": "npc",
        "Terraria.Projectile": "projectile",
        "Terraria.Item": "item",
        "Terraria.Utilities.UnifiedRandom": "unified_random",
    }.get(wire, layout_ident(wire))
    plan = LayoutPlan(wire, ident)
    fields = layout["fields"]
    raw_idents = []
    specs: list[tuple[dict, int, str]] = []
    for i, field in enumerate(fields):
        fid = field_ident(field["name"])
        raw_idents.append(fid)
        specs.append((field, i, fid))
    idents = unique_idents(raw_idents)
    for (field, idx, _), member_ident in zip(specs, idents):
        kind = int(field["kind"])
        clr = field["clr_type"]
        name = field["name"]
        path = "%s.%s" % (wire, name)
        if kind in SCALAR_KINDS:
            plan.members.append(Member(member_ident, KIND_C[kind], [], path))
            plan.binds.append(
                BindRow(
                    section,
                    name,
                    None,
                    TSB_NAME[kind],
                    0,
                    1,
                    member_ident,
                    idx,
                )
            )
            continue
        if kind == 12:
            plan.members.append(Member(member_ident, "int32_t", [], path + " string pool index"))
            plan.binds.append(
                BindRow(section, name, None, "TSB_STRING", 0, 1, member_ident, idx)
            )
            continue
        if kind == 30:
            plan.members.append(Member(member_ident, "tr_tick_slot_t", [], path))
            plan.binds.append(
                BindRow(section, name, None, "TSB_SLOT", 0, 1, member_ident, idx)
            )
            continue
        if kind in (15, 16, 17):
            plan.members.append(Member(member_ident, "int32_t", [], path + " collection count"))
            plan.binds.append(
                BindRow(section, name, None, "TSB_SEQ_COUNT", kind, 1, member_ident, idx)
            )
            plan.unbound.append(UnboundRow(wire, name, "collection elements remain in checkpoint tree"))
            continue
        if kind == 14:
            hv = harvest.get(name)
            elem_clr, _rank = peel_array(clr)
            if (
                wire == "Terraria.Player"
                and name == "inventory"
                and strip_assembly(elem_clr) == "Terraria.Item"
                and hv is not None
            ):
                n, lens = hv
                if n <= 0 or n > MAX_VALUE_ARRAY:
                    plan.unbound.append(
                        UnboundRow(wire, name, "Player.inventory length %d not flattened" % n)
                    )
                    continue
                plan.members.append(
                    Member(member_ident, "tr_tick_item_t", lens if lens else [n], path)
                )
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        None,
                        "TSB_OBJECT_ARRAY",
                        ITEM_SECTION,
                        n,
                        member_ident,
                        idx,
                    )
                )
                continue
            if (
                strip_assembly(elem_clr) == "Terraria.Item"
                and name in PLAYER_ITEM_SCALAR_ARRAY_FIELDS
                and hv is not None
            ):
                item_lay = layouts.get("Terraria.Item")
                if item_lay is None:
                    fail("missing Terraria.Item layout for %s" % name)
                by_name = {f["name"]: f for f in item_lay["fields"]}
                n, lens = hv
                if n <= 0:
                    plan.unbound.append(
                        UnboundRow(wire, name, "zero-length Item array")
                    )
                    continue
                for subname in PLAYER_ITEM_SCALAR_ARRAY_FIELDS[name]:
                    sf = by_name.get(subname)
                    if sf is None:
                        fail("Item field %s missing for %s" % (subname, name))
                    sk = int(sf["kind"])
                    if sk not in SCALAR_KINDS:
                        fail(
                            "Item field %s kind %d not scalar for %s"
                            % (subname, sk, name)
                        )
                    member_name = ident_ok(
                        field_ident(name) + "_" + field_ident(subname)
                    )
                    plan.members.append(
                        Member(
                            member_name,
                            KIND_C[sk],
                            [n] if not lens else list(lens),
                            path + "." + subname,
                        )
                    )
                    plan.binds.append(
                        BindRow(
                            section,
                            name,
                            subname,
                            "TSB_ARRAY",
                            sk,
                            n,
                            member_name,
                            idx,
                        )
                    )
                continue
            mode, reason = classify_array(clr, hv, layouts, name)
            if mode == "array" and hv is not None:
                elem, _rank = peel_array(clr)
                ek = kind_from_clr(elem)
                n, lens = hv
                ctype = KIND_C.get(ek, "int32_t") if ek != 12 else "int32_t"
                plan.members.append(Member(member_ident, ctype, lens, path))
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        None,
                        "TSB_ARRAY",
                        ek if ek != 12 else 12,
                        n,
                        member_ident,
                        idx,
                    )
                )
                continue
            if mode == "item_array" and hv is not None:
                n, lens = hv
                plan.members.append(Member(member_ident, "tr_tick_item_t", lens, path))
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        None,
                        "TSB_ITEM_LAYOUT",
                        0,
                        n,
                        member_ident,
                        idx,
                    )
                )
                continue
            if mode == "value_array":
                elem, _rank = peel_array(clr)
                if elem not in VALUE_ARRAY_FLATTEN_CLR or hv is None:
                    plan.unbound.append(
                        UnboundRow(wire, name, "array of value-type objects not flattened")
                    )
                    continue
                n, _lens = hv
                if elem not in nested_plans:
                    nested_plans[elem] = plan_layout(
                        elem,
                        layouts[elem],
                        layouts,
                        {},
                        section,
                        False,
                        nested_plans,
                        depth + 1,
                    )
                nplan = nested_plans[elem]
                plan.used_nested.add(elem)
                plan.members.append(
                    Member(member_ident, "tr_tick_%s_t" % nplan.ident, [n], path)
                )
                for i in range(n):
                    for brow in nplan.binds:
                        if brow.sub is not None:
                            plan.unbound.append(
                                UnboundRow(
                                    wire,
                                    "%s[%d].%s.%s" % (name, i, brow.name, brow.sub),
                                    "nested depth",
                                )
                            )
                            continue
                        off = (
                            "(offsetof(tr_tick_%s_t, %s) + (size_t)%d * sizeof(tr_tick_%s_t) + offsetof(tr_tick_%s_t, %s))"
                            % (ident, member_ident, i, nplan.ident, nplan.ident, brow.offset_expr)
                        )
                        plan.binds.append(
                            BindRow(
                                section,
                                name,
                                brow.name,
                                brow.kind,
                                brow.elem_kind,
                                i,
                                off,
                                idx,
                            )
                        )
                continue
            plan.unbound.append(UnboundRow(wire, name, reason or "array not flattened"))
            continue
        if kind == 19:
            if name in PLAYER_NESTED_ITEM_FIELDS and clr == "Terraria.Item":
                plan.members.append(
                    Member(member_ident, "tr_tick_item_t", [], path)
                )
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        None,
                        "TSB_ITEM_LAYOUT",
                        0,
                        1,
                        member_ident,
                        idx,
                    )
                )
                continue
            if (
                wire == "Terraria.Player"
                and name in PLAYER_CHEST_ITEM_FIELDS
                and strip_assembly(clr) == "Terraria.Chest"
            ):
                n = PLAYER_CHEST_ITEM_FIELDS[name]
                chest_ident = ident_ok(field_ident(name) + "_item")
                plan.members.append(
                    Member(
                        chest_ident,
                        "tr_tick_item_t",
                        [n],
                        path + ".item",
                    )
                )
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        "item",
                        "TSB_OBJECT_ARRAY",
                        ITEM_SECTION,
                        n,
                        chest_ident,
                        idx,
                    )
                )
                continue
            ok, reason = flattenable_object(clr, layouts, allow_world_flatten and depth == 0)
            if not ok:
                plan.unbound.append(UnboundRow(wire, name, reason))
                continue
            if clr not in nested_plans:
                nested_plans[clr] = plan_layout(
                    clr,
                    layouts[clr],
                    layouts,
                    {},
                    section,
                    False,
                    nested_plans,
                    depth + 1,
                )
            nplan = nested_plans[clr]
            plan.used_nested.add(clr)
            plan.members.append(
                Member(member_ident, "tr_tick_%s_t" % nplan.ident, [], path)
            )
            for brow in nplan.binds:
                if brow.sub is not None:
                    # Two-level nest (sitting.details.IsAToilet). bind_leaf
                    # walks dotted sub.
                    plan.binds.append(
                        BindRow(
                            section,
                            name,
                            "%s.%s" % (brow.name, brow.sub),
                            brow.kind,
                            brow.elem_kind,
                            brow.count,
                            member_ident + "." + brow.offset_expr,
                            idx,
                        )
                    )
                    continue
                plan.binds.append(
                    BindRow(
                        section,
                        name,
                        brow.name,
                        brow.kind,
                        brow.elem_kind,
                        brow.count,
                        member_ident + "." + brow.offset_expr,
                        idx,
                    )
                )
            for u in nplan.unbound:
                plan.unbound.append(UnboundRow(wire, name + "." + u.name, u.reason))
            continue
        plan.unbound.append(
            UnboundRow(wire, name, "kind %d not flattened" % kind)
        )
    return plan


def plan_world(
    schema: dict,
    layouts: dict[str, dict],
    harvest: dict[str, tuple[int, list[int]]],
    nested_plans: dict[str, LayoutPlan],
    object_harvest: dict[str, dict[str, tuple[int, list[int]]]] | None = None,
) -> LayoutPlan:
    plan = LayoutPlan("world_globals", "world")
    fields = [
        f
        for f in schema["fields"]
        if f.get("action") == "include" and f.get("static") and f.get("section") == "world_globals"
    ]
    fields = sorted(fields, key=lambda f: f["path"])
    raw = [world_ident(f["path"]) for f in fields]
    # only assign idents for bound members later; first classify
    used: dict[str, int] = {}

    def take_ident(path: str) -> str:
        base = world_ident(path)
        n = used.get(base, 0)
        used[base] = n + 1
        return ident_ok(base if n == 0 else "%s_%d" % (base, n))

    packed_names = [r["path"] for r in tschema.packed_for_section(schema, "world_globals")]
    by_path = {f["path"]: f for f in fields}
    if packed_names != [f["path"] for f in fields]:
        # packed_for_section uses the same include+static+section filter and sort
        pass
    for path in packed_names:
        field = by_path.get(path)
        if field is None:
            fail("packed world field missing from schema " + path)
        kind = int(field["kind"])
        clr = field["clr_type"]
        member_ident = take_ident(path)
        if kind in SCALAR_KINDS:
            plan.members.append(Member(member_ident, KIND_C[kind], [], path))
            plan.binds.append(
                BindRow(
                    WORLD_SECTION,
                    path,
                    None,
                    TSB_NAME[kind],
                    0,
                    1,
                    member_ident,
                    -1,
                )
            )
            continue
        if kind == 12:
            plan.members.append(Member(member_ident, "int32_t", [], path + " string"))
            plan.binds.append(
                BindRow(WORLD_SECTION, path, None, "TSB_STRING", 0, 1, member_ident, -1)
            )
            continue
        if kind == 30:
            plan.members.append(Member(member_ident, "tr_tick_slot_t", [], path))
            plan.binds.append(
                BindRow(WORLD_SECTION, path, None, "TSB_SLOT", 0, 1, member_ident, -1)
            )
            continue
        if kind in (15, 16, 17):
            plan.members.append(Member(member_ident, "int32_t", [], path + " count"))
            plan.binds.append(
                BindRow(WORLD_SECTION, path, None, "TSB_SEQ_COUNT", kind, 1, member_ident, -1)
            )
            plan.unbound.append(
                UnboundRow("world_globals", path, "collection elements remain in checkpoint tree")
            )
            continue
        if kind == 14:
            hv = harvest.get(path)
            mode, reason = classify_array(clr, hv, layouts)
            if mode == "array" and hv is not None:
                elem, _r = peel_array(clr)
                ek = kind_from_clr(elem)
                n, lens = hv
                ctype = KIND_C.get(ek, "int32_t") if ek != 12 else "int32_t"
                plan.members.append(Member(member_ident, ctype, lens, path))
                plan.binds.append(
                    BindRow(
                        WORLD_SECTION,
                        path,
                        None,
                        "TSB_ARRAY",
                        ek if ek != 12 else 12,
                        n,
                        member_ident,
                        -1,
                    )
                )
                continue
            plan.unbound.append(UnboundRow("world_globals", path, reason or "array not flattened"))
            continue
        if kind == 19:
            if path == "Main.mouseItem" and strip_assembly(clr) == "Terraria.Item":
                plan.members.append(Member(member_ident, "tr_tick_item_t", [], path))
                plan.binds.append(
                    BindRow(
                        WORLD_SECTION,
                        path,
                        None,
                        "TSB_ITEM_LAYOUT",
                        0,
                        1,
                        member_ident,
                        -1,
                    )
                )
                continue
            ok, reason = flattenable_object(clr, layouts, True)
            if not ok:
                plan.unbound.append(UnboundRow("world_globals", path, reason))
                continue
            obj_hv = {}
            if object_harvest:
                obj_hv = object_harvest.get(path) or {}
            if clr not in nested_plans or obj_hv:
                nested_plans[clr] = plan_layout(
                    clr, layouts[clr], layouts, obj_hv, WORLD_SECTION, True, nested_plans, 1
                )
            nplan = nested_plans[clr]
            plan.used_nested.add(clr)
            plan.members.append(Member(member_ident, "tr_tick_%s_t" % nplan.ident, [], path))
            for brow in nplan.binds:
                if brow.sub is not None:
                    plan.unbound.append(
                        UnboundRow("world_globals", path + "." + brow.name, "nested depth")
                    )
                    continue
                plan.binds.append(
                    BindRow(
                        WORLD_SECTION,
                        path,
                        brow.name,
                        brow.kind,
                        brow.elem_kind,
                        brow.count,
                        member_ident + "." + brow.offset_expr,
                        -1,
                    )
                )
            for u in nplan.unbound:
                plan.unbound.append(UnboundRow("world_globals", path + "." + u.name, u.reason))
            continue
        plan.unbound.append(UnboundRow("world_globals", path, "kind %d not flattened" % kind))
    return plan


# Main.projectileIdentity is [owner][identity]; single player uses owner 0
# (the local player) and 255 (the world and NPCs). The sim keeps those two
# rows (tick_sim.c proj_id_in / proj_id_out, tr_tick_proj_identity) and the
# other 254 stay in the checkpoint tree untouched: 8 KB instead of 1 MB.
TWO_ROW = {"projectile_identity"}


def emit_member(m: Member) -> str:
    dims = "".join("[%d]" % d for d in m.dims)
    if m.ident in TWO_ROW and len(m.dims) == 2:
        dims = "[2][%d]" % m.dims[1]
    return "    %s %s%s; /* %s */" % (m.ctype, m.ident, dims, m.comment.replace("*/", "* /"))


def topo_nested(nested_plans: dict[str, LayoutPlan], used: set[str]) -> list[LayoutPlan]:
    seen: set[str] = set()
    order: list[LayoutPlan] = []

    def walk(wire: str) -> None:
        if wire in seen:
            return
        seen.add(wire)
        plan = nested_plans.get(wire)
        if plan is None:
            return
        for dep in sorted(plan.used_nested):
            walk(dep)
        order.append(plan)

    for wire in sorted(used):
        walk(wire)
    return order


def emit_files(
    digest: str,
    world: LayoutPlan,
    player: LayoutPlan,
    npc: LayoutPlan,
    proj: LayoutPlan,
    item: LayoutPlan,
    urand: LayoutPlan,
    nested_plans: dict[str, LayoutPlan],
    caps: dict[str, int],
) -> tuple[str, str]:
    used = set(world.used_nested)
    for p in (player, npc, proj, item):
        used |= p.used_nested
    nested_order = topo_nested(nested_plans, used - {"Terraria.Item"})

    stats_lines = [
        "#define TR_TICK_SIM_WORLD_BOUND %d" % len(world.binds),
        "#define TR_TICK_SIM_WORLD_UNBOUND %d" % len(world.unbound),
        "#define TR_TICK_SIM_PLAYER_BOUND %d" % len(player.binds),
        "#define TR_TICK_SIM_PLAYER_UNBOUND %d" % len(player.unbound),
        "#define TR_TICK_SIM_NPC_BOUND %d" % len(npc.binds),
        "#define TR_TICK_SIM_NPC_UNBOUND %d" % len(npc.unbound),
        "#define TR_TICK_SIM_PROJECTILE_BOUND %d" % len(proj.binds),
        "#define TR_TICK_SIM_PROJECTILE_UNBOUND %d" % len(proj.unbound),
        "#define TR_TICK_SIM_ITEM_BOUND %d" % len(item.binds),
        "#define TR_TICK_SIM_ITEM_UNBOUND %d" % len(item.unbound),
        "#define TR_TICK_SIM_URAND_BOUND %d" % len(urand.binds),
        "#define TR_TICK_SIM_URAND_UNBOUND %d" % len(urand.unbound),
        "#define TR_TICK_SIM_PLAYER_CAP %d" % caps["player"],
        "#define TR_TICK_SIM_NPC_CAP %d" % caps["npc"],
        # TR_SLIM_CAPS (the stardust GPU env and its CPU reference): 256
        # projectile slots, 7x the most any of the 2,042 scenario saves uses
        # (full_cpu census); allocation past it fails closed.
        "#ifdef TR_SLIM_CAPS",
        "#define TR_TICK_SIM_PROJECTILE_CAP 256",
        "#else",
        "#define TR_TICK_SIM_PROJECTILE_CAP %d" % caps["projectile"],
        "#endif",
        "#define TR_TICK_SIM_ITEM_CAP %d" % caps["item"],
        # Saves intern about 40 strings and 400 bytes; the tick adds a few
        # (death texts, set bonuses, deduplicated). Past the cap, interning
        # fails closed. Smaller caps keep the GPU env's own sim pieces at
        # four 2 MB granules (stardust/world on branch gpu).
        "#define TR_TICK_SIM_STR_CAP 2048",
        "#define TR_TICK_SIM_STR_BYTES 65536",
    ]

    helper = """typedef struct { int32_t x, y; } tr_tick_point_t;
typedef struct { int16_t x, y; } tr_tick_point16_t;
typedef struct { int32_t x, y, w, h; } tr_tick_rect_t;
typedef struct { float x, y; } tr_tick_vec2_t;
typedef struct { double x, y; } tr_tick_vec2d_t;
typedef struct { uint8_t r, g, b, a; } tr_tick_color_t;
typedef struct { uint8_t b[16]; } tr_tick_guid_t;
typedef struct { int64_t ticks; int32_t kind; } tr_tick_datetime_t;
typedef struct { uint8_t pool; int32_t slot; } tr_tick_slot_t;
"""

    nested_txt = []
    for nplan in nested_order:
        body = "\n".join(emit_member(m) for m in nplan.members) or "    uint8_t _pad;"
        nested_txt.append(
            "typedef struct {\n%s\n} tr_tick_%s_t;\n" % (body, nplan.ident)
        )

    def struct_txt(plan: LayoutPlan, tname: str) -> str:
        body = "\n".join(emit_member(m) for m in plan.members)
        if not body:
            body = "    uint8_t _pad;"
        return "typedef struct {\n%s\n} %s;\n" % (body, tname)

    layout_txt = """/* Generated from luminite-tick.schema.json format 3.
 * schema_sha256 %s
 * Do not hand-edit.
 */
%s
%s
%s
%s
%s
%s
%s
%s
""" % (
        digest,
        "\n".join(stats_lines),
        helper,
        "\n".join(nested_txt),
        struct_txt(item, "tr_tick_item_t"),
        struct_txt(world, "tr_tick_world_t"),
        struct_txt(player, "tr_tick_player_t"),
        struct_txt(npc, "tr_tick_npc_t"),
        struct_txt(proj, "tr_tick_projectile_t"),
    )

    def emit_binds(plan: LayoutPlan, off_macro: str) -> str:
        lines = []
        for b in plan.binds:
            sub = "NULL" if not b.sub else '"%s"' % c_escape(b.sub)
            if "offsetof(" in b.offset_expr or "sizeof(" in b.offset_expr:
                off = b.offset_expr
            else:
                off = "%s(%s)" % (off_macro, b.offset_expr)
            lines.append(
                '    {%d, %s, %d, %d, %d, %s, "%s", %s},'
                % (
                    b.section,
                    b.kind,
                    b.elem_kind,
                    2 * (b.count // 256) if b.offset_expr in TWO_ROW else b.count,
                    b.layout_index,
                    off,
                    c_escape(b.name),
                    sub,
                )
            )
        return "\n".join(lines) if lines else "    {0, 0, 0, 0, -1, 0, NULL, NULL},"

    unbound_all = (
        world.unbound + player.unbound + npc.unbound + proj.unbound + item.unbound + urand.unbound
    )
    u_lines = [
        '    {"%s", "%s", "%s"},'
        % (c_escape(u.layout), c_escape(u.name), c_escape(u.reason))
        for u in unbound_all
    ]
    if not u_lines:
        u_lines = ['    {"", "", ""},']

    bind_txt = """/* Generated from luminite-tick.schema.json format 3.
 * schema_sha256 %s
 * Bind table used once at load/store. Do not hand-edit.
 */
enum {
    TSB_BOOL = 1,
    TSB_I8 = 2,
    TSB_U8 = 3,
    TSB_I16 = 4,
    TSB_U16 = 5,
    TSB_I32 = 6,
    TSB_U32 = 7,
    TSB_I64 = 8,
    TSB_U64 = 9,
    TSB_F32 = 10,
    TSB_F64 = 11,
    TSB_STRING = 12,
    TSB_ENUM = 13,
    TSB_POINT = 20,
    TSB_POINT16 = 21,
    TSB_RECT = 22,
    TSB_VEC2 = 23,
    TSB_VEC2D = 24,
    TSB_COLOR = 25,
    TSB_GUID = 28,
    TSB_DATETIME = 29,
    TSB_SLOT = 30,
    TSB_ARRAY = 40,
    TSB_SEQ_COUNT = 41,
    TSB_OBJECT_ARRAY = 42,
    TSB_ITEM_LAYOUT = 43
};

enum {
    TSB_SEC_WORLD = 0,
    TSB_SEC_PLAYER = 8,
    TSB_SEC_NPC = 9,
    TSB_SEC_PROJ = 10,
    TSB_SEC_ITEM = 11,
    TSB_SEC_URAND = 12
};

typedef struct {
    uint8_t section;
    uint8_t kind;
    uint8_t elem_kind;
    uint32_t count;
    int32_t layout_index;
    size_t offset;
    const char *name;
    const char *sub;
} tr_tick_sim_bind_row_t;

typedef struct {
    const char *layout;
    const char *name;
    const char *reason;
} tr_tick_sim_unbound_row_t;

#define TSB_OFF_WORLD(m) ((size_t)offsetof(tr_tick_world_t, m))
#define TSB_OFF_PLAYER(m) ((size_t)offsetof(tr_tick_player_t, m))
#define TSB_OFF_NPC(m) ((size_t)offsetof(tr_tick_npc_t, m))
#define TSB_OFF_PROJ(m) ((size_t)offsetof(tr_tick_projectile_t, m))
#define TSB_OFF_ITEM(m) ((size_t)offsetof(tr_tick_item_t, m))

static const tr_tick_sim_bind_row_t k_tick_sim_world_bind[] = {
%s
};
enum { k_tick_sim_world_bind_count = (int)(sizeof(k_tick_sim_world_bind) / sizeof(k_tick_sim_world_bind[0])) };

static const tr_tick_sim_bind_row_t k_tick_sim_player_bind[] = {
%s
};
enum { k_tick_sim_player_bind_count = (int)(sizeof(k_tick_sim_player_bind) / sizeof(k_tick_sim_player_bind[0])) };

static const tr_tick_sim_bind_row_t k_tick_sim_npc_bind[] = {
%s
};
enum { k_tick_sim_npc_bind_count = (int)(sizeof(k_tick_sim_npc_bind) / sizeof(k_tick_sim_npc_bind[0])) };

static const tr_tick_sim_bind_row_t k_tick_sim_proj_bind[] = {
%s
};
enum { k_tick_sim_proj_bind_count = (int)(sizeof(k_tick_sim_proj_bind) / sizeof(k_tick_sim_proj_bind[0])) };

static const tr_tick_sim_bind_row_t k_tick_sim_item_bind[] = {
%s
};
enum { k_tick_sim_item_bind_count = (int)(sizeof(k_tick_sim_item_bind) / sizeof(k_tick_sim_item_bind[0])) };

static const tr_tick_sim_unbound_row_t k_tick_sim_unbound[] = {
%s
};
enum { k_tick_sim_unbound_count = %d };

#undef TSB_OFF_WORLD
#undef TSB_OFF_PLAYER
#undef TSB_OFF_NPC
#undef TSB_OFF_PROJ
#undef TSB_OFF_ITEM
""" % (
        digest,
        emit_binds(world, "TSB_OFF_WORLD"),
        emit_binds(player, "TSB_OFF_PLAYER"),
        emit_binds(npc, "TSB_OFF_NPC"),
        emit_binds(proj, "TSB_OFF_PROJ"),
        emit_binds(item, "TSB_OFF_ITEM"),
        "\n".join(u_lines),
        len(unbound_all),
    )
    return layout_txt, bind_txt


def write_atomic(path: Path, text: str) -> None:
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


def generate(schema_json: Path, outdir: Path, packed_dir: Path) -> None:
    schema = tschema.load_json(schema_json)
    schema_bin = schema_json.with_name("luminite-tick.schema.bin")
    digest_file = schema_json.with_name("luminite-tick.schema.sha256")
    if not schema_bin.is_file():
        fail("schema.bin missing: " + str(schema_bin))
    digest = tschema.sha256_file(schema_bin)
    if digest_file.is_file():
        listed = digest_file.read_text(encoding="utf-8").strip()
        if listed != digest:
            fail("schema.sha256 file %s want %s" % (listed, digest))
    tschema.validate_schema(schema, digest)
    tschema.verify_schema_bin(schema_bin, digest, schema)
    if not packed_dir.is_dir():
        fail("packed dir missing " + str(packed_dir))

    layouts = {l["wire_type"]: l for l in schema["object_layouts"]}
    for req in (
        "Terraria.Player",
        "Terraria.NPC",
        "Terraria.Projectile",
        "Terraria.Item",
        "Terraria.Utilities.UnifiedRandom",
    ):
        if req not in layouts:
            fail("missing object layout " + req)

    world_arr = harvest_world_arrays(packed_dir)
    world_objs = harvest_world_objects(packed_dir)
    caps = harvest_pool_caps(packed_dir)
    layout_arr = harvest_layout_arrays(packed_dir)
    nested_plans: dict[str, LayoutPlan] = {}

    world = plan_world(schema, layouts, world_arr, nested_plans, world_objs)
    player = plan_layout(
        "Terraria.Player",
        layouts["Terraria.Player"],
        layouts,
        layout_arr.get("Terraria.Player") or {},
        PLAYER_SECTION,
        False,
        nested_plans,
        0,
    )
    npc = plan_layout(
        "Terraria.NPC",
        layouts["Terraria.NPC"],
        layouts,
        layout_arr.get("Terraria.NPC") or {},
        NPC_SECTION,
        False,
        nested_plans,
        0,
    )
    proj = plan_layout(
        "Terraria.Projectile",
        layouts["Terraria.Projectile"],
        layouts,
        layout_arr.get("Terraria.Projectile") or {},
        PROJ_SECTION,
        False,
        nested_plans,
        0,
    )
    item = plan_layout(
        "Terraria.Item",
        layouts["Terraria.Item"],
        layouts,
        layout_arr.get("Terraria.Item") or {},
        ITEM_SECTION,
        False,
        nested_plans,
        0,
    )
    urand = plan_layout(
        "Terraria.Utilities.UnifiedRandom",
        layouts["Terraria.Utilities.UnifiedRandom"],
        layouts,
        layout_arr.get("Terraria.Utilities.UnifiedRandom") or {"SeedArray": (56, [56])},
        URAND_SECTION,
        False,
        nested_plans,
        0,
    )

    outdir.mkdir(parents=True, exist_ok=True)
    layout_txt, bind_txt = emit_files(
        digest, world, player, npc, proj, item, urand, nested_plans, caps
    )
    write_atomic(outdir / "tick_sim_layout.inc", layout_txt)
    write_atomic(outdir / "tick_sim_bind.inc", bind_txt)
    print(
        "wrote tick_sim_*.inc schema_sha256 %s world=%d/%d player=%d/%d npc=%d/%d "
        "projectile=%d/%d item=%d/%d urand=%d/%d caps p=%d n=%d pr=%d i=%d"
        % (
            digest,
            len(world.binds),
            len(world.unbound),
            len(player.binds),
            len(player.unbound),
            len(npc.binds),
            len(npc.unbound),
            len(proj.binds),
            len(proj.unbound),
            len(item.binds),
            len(item.unbound),
            len(urand.binds),
            len(urand.unbound),
            caps["player"],
            caps["npc"],
            caps["projectile"],
            caps["item"],
        )
    )
    # path map for a few time-phase fields
    want = [
        "Main.bloodMoon",
        "Main.time",
        "Main.dayRate",
        "NPC.MoonLordCountdown",
        "Terraria.GameContent.Events.LanternNight.GenuineLanterns",
        "Terraria.GameContent.Events.BirthdayParty.CelebratingNPCs",
        "WorldGen.mysticLogsEvent",
        "Main.PylonSystem",
        "WorldGen.spawnEye",
        "WorldGen.spawnHardBoss",
    ]
    wmap = {m.comment.split(" ")[0]: m.ident for m in world.members}
    for p in want:
        print("map", p, "->", wmap.get(p, "?"))


def selftest(schema_json: Path, packed_dir: Path) -> None:
    schema = tschema.load_json(schema_json)
    digest = tschema.sha256_file(schema_json.with_name("luminite-tick.schema.bin"))
    tschema.validate_schema(schema, digest)
    layouts = {l["wire_type"]: l for l in schema["object_layouts"]}
    if "Terraria.Player" not in layouts:
        fail("selftest missing Player")
    caps = harvest_pool_caps(packed_dir)
    if caps["player"] < 255 or caps["npc"] < 200:
        fail("selftest pool caps too small")
    world_arr = harvest_world_arrays(packed_dir)
    if "Main.bloodMoon" in world_arr:
        fail("selftest bloodMoon is not an array")
    nested: dict[str, LayoutPlan] = {}
    world = plan_world(
        schema, layouts, world_arr, nested, harvest_world_objects(packed_dir)
    )
    names = {b.name for b in world.binds}
    if "Main.bloodMoon" not in names:
        fail("selftest Main.bloodMoon not bound")
    if "Main.time" not in names:
        fail("selftest Main.time not bound")
    player = plan_layout(
        "Terraria.Player",
        layouts["Terraria.Player"],
        layouts,
        harvest_layout_arrays(packed_dir).get("Terraria.Player") or {},
        PLAYER_SECTION,
        False,
        nested,
        0,
    )
    pnames = {b.name for b in player.binds}
    if "active" not in pnames or "consumedLifeCrystals" not in pnames:
        fail("selftest player fields not bound")
    print("PASS gen_tick_sim_inc selftest")


def main(argv: list[str]) -> None:
    if len(argv) >= 2 and argv[1] == "selftest":
        if len(argv) != 4:
            fail("usage: gen_tick_sim_inc.py selftest SCHEMA.json PACKED_DIR")
        selftest(Path(argv[2]), Path(argv[3]))
        return
    if len(argv) != 4:
        fail("usage: gen_tick_sim_inc.py SCHEMA.json OUTDIR PACKED_DIR")
    generate(Path(argv[1]), Path(argv[2]), Path(argv[3]))


if __name__ == "__main__":
    main(sys.argv)
