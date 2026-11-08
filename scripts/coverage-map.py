#!/usr/bin/env python3
"""coverage-map.py: how much of the C# tick code the port covers.

Joins three sources per C# method (out/csharp/methods.tsv, from
scripts/csharp_index.py):
  - the port's citations of C# lines in hellstone/src and include
    (File.cs:123, File.cs 123, File.cs 123-456, File.cs Method);
  - which C functions any fixture executes: the union of the per-run
    function lists run-sweep.sh caches (runsweep-cache/RUN.fns, from the
    --coverage tick_tape), with C function line ranges from its gcno files;
  - fail-closed sites: a citation inside an UNIMPLEMENTED/unimplemented
    message.

The unit is a method, except that methods over --big lines (NPC.VanillaAI_Inner,
Projectile.VanillaAI, VanillaFindFrame, ...: per-type dispatch) are split at
their top-level statements and switch cases, recursively, into pieces of at
most --big lines, so a giant method with three ported branches does not
count as ported. Each unit is one of
  table         produced by a generated table from an oracle dump
                (Item.SetDefaults1-5, NPC.SetDefaults, recipes, shops, ...)
  exercised     cited from a C function some fixture executes
  unexercised   cited, but no fixture executes the citing code
  fail-closed   only UNIMPLEMENTED messages cite it
  not-ported    never cited
  deferred      out of scope by decision (DEFERRED, e.g. expert mode)
  presentation  client presentation with no state the sim reads
                (PRESENTATION, e.g. critter-cage animation, text input)
weighted by line count and grouped by docs/subsystems.tsv (anchors, then
csharp_refs ranges), else by C# file. "partial" counts the ported units
that also carry an UNIMPLEMENTED site. "exercised" is function-level: the
citing C function ran, not necessarily the cited branch.

Reach: a name-based C# call graph from Main.Update and Main.DoUpdate.
"X.M(" with X a type resolves to X's M; an unqualified call to the
caller's type (else every M); "expr.M(" to every type with an M. That
over-approximates (virtual Update calls reach every Update), so the work
list drops UI/graphics/audio/net/mod-loader code and subsystems marked not
sim-relevant.

    uv run --no-project python scripts/coverage-map.py [--all] [--top 30] [--tsv OUT]
        [--why Type.Method]   print a call path from Main.Update

Citation line numbers come from various strip levels and drift by up to
about 20 lines; a line between methods goes to the nearest method within
--slack lines.
"""

from __future__ import annotations

import argparse
import bisect
import collections
import glob
import json
import os
import re
import subprocess
import sys
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), ".."))

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from csharp_index import strip_noise  # noqa: E402
from gcda_touched import gcno_functions  # noqa: E402

LUM = LUMINITE_ROOT
CITE = re.compile(r"\b((?:[A-Za-z_]\w*/)*[A-Za-z_][\w.]*\.cs)(?::\s*|\s+)(\d+)(?:\s*-\s*(\d+))?")
CITE_NAME = re.compile(r"\b((?:[A-Za-z_]\w*/)*[A-Za-z_][\w.]*\.cs)(?::|\s+)([A-Za-z_]\w*)")
MORE = re.compile(r"\s*(?:,|/|and)\s*(\d{2,})(?:\s*-\s*(\d+))?(?![\w.])")
UNIMP = re.compile(r"unimpl", re.I)
STRING = re.compile(r'"(?:[^"\\]|\\.)*"')
CALL = re.compile(r"(?<!\bnew )(?:\b([A-Za-z_]\w*)\s*\.\s*|(\.)\s*|\b)([A-Za-z_]\w*)\s*(?:<[\w\s,.<>\[\]]*>)?\s*\(")
CASE = re.compile(r"^\s*(?:case\b[^:]*|default\s*):")
KEYWORDS = {"if", "for", "foreach", "while", "switch", "using", "lock", "return", "catch", "new",
            "typeof", "sizeof", "nameof", "default", "checked", "unchecked", "base", "this", "fixed",
            "when", "throw", "await", "is", "as", "in", "out", "ref", "var", "int", "float", "double",
            "bool", "string", "long", "short", "byte", "uint", "ulong", "ushort", "sbyte", "char", "object"}
# Code (paths relative to Terraria/) that is presentation, I/O, tooling or the
# oracle harness, never part of the simulated tick. The call graph does not
# enter it and the work list leaves it out.
NON_SIM = ("UI/", "GameContent/UI/", "Graphics/", "GameContent/Drawing/", "Audio/", "Social/",
           "Localization/", "Initializers/", "Net/", "ModLoader/UI/", "ModLoader/Setup/",
           "ModLoader/Engine/", "ModLoader/Config/", "ModLoader/Core/", "ModLoader/IO/",
           "ModLoader/Default/", "ModLoader/Assets/", "ModLoader/Exceptions/", "GameContent/Skies/",
           "GameContent/Shaders/", "GameContent/RGB/", "GameContent/Dyes/", "IO/", "Utilities/",
           "Testing/", "Cinematics/", "GameContent/Creative/", "GameContent/Bestiary/", "Map/",
           "GameInput/", "Chat/", "Achievements/", "GameContent/Achievements/", "GameContent/NetModules/",
           "Server/", "GameContent/LootSimulation/", "GameContent/TextureAssets/", "Luminite",
           "TerraRL", "MessageBuffer.cs", "Lighting.cs", "Program.cs", "Lang.cs", "Netplay.cs",
           "GameContent/Golf/GolfHelper", "GameContent/Liquid/LiquidRenderer", "Steam", "WindowsLaunch",
           "GameContent/Generation/", "WorldBuilding/", "PopupText.cs")
# tModLoader's hook plumbing (NPCLoader.AI, PlayerLoader.PreUpdate, ...):
# the call graph walks through it to reach vanilla code, but with no mods
# loaded it does nothing, so it is not counted.
NO_COUNT = ("ModLoader/",)
NON_SIM_NAME = re.compile(r"Draw|GUI|Music|Audio|Sound|MouseText|HelpText|Tooltip|Menu|Bestiary|"
                          r"Creative|Achievement|Shader|Texture|^Load|^Unload|^Save|^Net|^Send|^Receive|"
                          r"Cursor|Interface|Chat|Hover|Camera|Screen|Render|Dust$|Gore$|^Make.*Dust|"
                          r"Visuals?$|Lighting|Background|Ambience|Emote|^Old|Dedserv|DedServ|Steam|Display|Sync|PvP|Hue$")
# Methods replaced by generated tables from oracle dumps (hellstone/tables,
# hellstone/tools/tables): (type, method name or prefix*).
TABLES = [("Item", "SetDefaults1"), ("Item", "SetDefaults2"), ("Item", "SetDefaults3"),
          ("Item", "SetDefaults4"), ("Item", "SetDefaults5"), ("Item", "SetFoodDefaults"),
          ("Item", "DefaultTo*"), ("Item", "BannerToItem"), ("Item", "NPCtoBanner"),
          ("Item", "BannerToNPC"), ("NPC", "SetDefaults"), ("Projectile", "SetDefaults"),
          ("Projectile", "SetDefaults1"), ("Projectile", "SetDefaults2"), ("Projectile", "SetDefaults3"),
          ("Recipe", "SetupRecipes"), ("Recipe", "Add*"), ("Main", "Initialize_TileAndNPCData*"), ("Chest", "VanillaSetupShop"), ("ItemDropDatabase", "*"),
          ("Sets", "*"), ("Main", "SetupTileMerge"), ("Main", "Initialize_TileAndNPCData1"),
          ("Main", "Initialize_TileAndNPCData2"), ("Main", "Initialize_Items"),
          ("Lang", "FillNameCacheArray")]


# Methods deliberately left out of scope (type, method): reason. They count
# as "deferred", not "not-ported", and leave the work list.
DEFERRED = {
    # (Expert/master ScaleStats was deferred until 2026-10-09; it is ported
    # in npc_new.c apply_live_scale now.)
}

# Methods nothing in 1.4.4.9 calls (type, method): evidence. They count as
# "unreachable", not "not-ported", and leave the work list.
UNREACHABLE_METHODS = {
    # Projectile.cs 31350 is the only occurrence of AI_015_Flails_Old; the
    # aiStyle 15 dispatch (Projectile.cs 18855) calls AI_015_Flails.
    # npc-combat lane, coordinator 2026-10-09.
    ("Projectile", "AI_015_Flails_Old"): "no caller: only its definition at Projectile.cs 31350",
    # player-full lane, 2026-10-11: rg over the whole tModLoader source finds
    # only the definitions of these.
    ("Player", "ItemCheck_TryPlacingWearablesOnMannequins"): "no caller: only its definition at Player.cs 43100",
    ("Player", "PlaceThing_Tiles_PlaceIt_StaffOfRegrowthCheck"): "no caller: only its definition at Player.cs 33756",
    ("Player", "SmartSelectLookup_GetTargetTile"): "no caller: SmartSelectLookup (Player.cs 14812) calls SmartSelectGamepadPointer's",
    ("Player", "TryInterruptingItemUsage"): "no caller: only its definition at Player.cs 20135",
    ("Mount", "EmitGolfCartSmoke"): "no caller: only its definition at Mount.cs 3484",
    ("Mount", "FindTileHeight"): "no caller: only its definition at Mount.cs 4895",
    ("Item", "GetPrefixCategory"): "no caller: only its definition at Item.cs 1537 and a comment in PrefixLoader.cs 141",
    # player-full lane, 2026-10-11: callers exist, but none on a tick path.
    # HandleHotbar is only called from the local input block (Player.cs
    # 20928), which Player.cs 20546 skips for the film-controlled tape player
    # (LuminiteTickTape.ApplyAction sets isControlledByFilm; the port fails
    # closed at 20539 otherwise). ScrollHotbar's only caller is HandleHotbar.
    ("Player", "HandleHotbar"): "local input block only (Player.cs 20928), skipped for the film-controlled player (20546)",
    ("Player", "ScrollHotbar"): "called only from HandleHotbar (Player.cs 25627)",
    # TrySwitchingLoadout: TriggersSet.cs 602-608 (input triggers), Main.cs
    # 35809 (inventory UI draw), MessageBuffer.cs 3871 (net message 147).
    ("Player", "TrySwitchingLoadout"): "callers are input triggers, inventory UI draw and net message 147 only",
    # Unity Potion: Main.cs 48876-48889, the team-teleport map UI, gated on
    # netMode == 1.
    ("Player", "HasUnityPotion"): "multiplayer map UI only (Main.cs 48876, netMode == 1)",
    ("Player", "TakeUnityPotion"): "multiplayer map UI only (Main.cs 48889, netMode == 1)",
    # RefreshItems runs only from Spawn(SpawningIntoWorld) (Player.cs 31181),
    # called on world entry (Main.cs 6006, WorldGen.cs 2827, MessageBuffer.cs
    # 2273), before the tick fixture starts; Item.Refresh's other caller is
    # Recipe.UpdateItemVariants (Recipe.cs 728-732), called from RefreshItems.
    ("Player", "RefreshItems"): "world entry only: Spawn(SpawningIntoWorld) Player.cs 31181",
    ("Item", "Refresh"): "world entry only: Player.RefreshItems and Recipe.UpdateItemVariants",
    ("Recipe", "UpdateItemVariants"): "world entry only: Player.RefreshItems Player.cs 29090",
}

# Fail-closed sites no tape can reach (C# file, cited line): reason with the
# evidence. A fail-closed citation of that line counts as neither a port
# nor an UNIMPLEMENTED site. Coordinator, 2026-10-09. (Named UNREACHABLE
# until 2026-10-11, which shadowed the method dict above.)
UNREACHABLE_SITES = {
    # DashMovement's StopVanityActions (Player.cs 17905) only runs with
    # dashDelay < 0, a dash started by a double-tap of left or right (tape
    # controls have no dash key). Those controls first stand the player up:
    # UpdateSitting (PlayerSittingHelper.cs 45-68) and sleeping.UpdateState
    # (PlayerSleepingHelper.cs 66-110) run from Player.Update 21792-21795,
    # before DashMovement, and SitUp/StopSleeping on controlLeft or
    # controlRight. hellstone/src/player/dash.c keeps the arm fail-closed.
    ("Player.cs", 17905): "dash while seated or asleep: the dash's left/right stands the player up first",
}

# Client presentation (type, method): reason. In the call graph from
# DoUpdate, but no simulated state depends on them; they count as
# "presentation", not "not-ported", and leave the work list.
# Coordinator, 2026-10-09.
PRESENTATION = {
    ("Main", "AnimateTiles_CritterCages"): "critter-cage frame animation",
    ("Cloud", "addCloud"): "background clouds",
    ("Main", "GetInputText"): "text input",
    ("Main", "DoUpdate_WhilePaused"): "paused game",
    # Cloud.Update (Cloud.cs 264-339): writes only the Cloud instance's own
    # fields (position, Alpha, kill, ...) and draws Cloud's private static
    # UnifiedRandom (Cloud.cs 24), not Main.rand or WorldGen.genRand; Main.cloud
    # is outside the tick schema (LuminiteTickSchema.cs 671), so nothing it
    # writes is checkpoint or state-log state. Coordinator, 2026-10-09.
    ("Cloud", "Update"): "background clouds: own Cloud.rand stream, Main.cloud not in the schema",
    # NPC.UpdateRGBPeriheralProbe (NPC.cs 1358-1430): no random draws; its only
    # write is CommonConditions.Boss.HighestTierBossOrEvent, which only the RGB
    # keyboard conditions read (GameContent/RGB/CommonConditions.cs) and which
    # is not a tick-schema field.
    ("NPC", "UpdateRGBPeriheralProbe"): "RGB peripheral lighting: HighestTierBossOrEvent is read only by GameContent/RGB, not in the schema",
    # Animation.SetDefaults (Animation.cs 29-95): no random draws; fills the
    # tile Animation's own frame fields. Animation's statics (_animations,
    # _temporaryAnimations) are outside the tick schema and are read only by
    # TileDrawing (GetTemporaryFrame, TileDrawing.cs 3970-4093).
    ("Animation", "SetDefaults"): "tile frame animations: read only by TileDrawing, not in the schema",
    # AmbienceServer.Update / SpawnForcedEntities (AmbienceServer.cs 86-149):
    # sky entities only. Main.DoUpdate runs it (Main.cs 14809-14810) outside
    # DoUpdateInWorld; the 0083 RNG split puts it on the Cosmetic stream in the
    # oracle and in the client mod (LuminiteClientFrame.cs 40-58,
    # cs/client-mod/LuminiteClient.cs 707-733). Coordinator, 2026-10-11.
    ("AmbienceServer", "Update"): "sky ambience: Cosmetic stream under the 0083 split (LuminiteClientFrame.cs 40-58)",
    ("AmbienceServer", "SpawnForcedEntities"): "sky ambience: Cosmetic stream under the 0083 split (LuminiteClientFrame.cs 40-58)",
    # Main.DoUpdate_AnimateWaterfalls (Main.cs 16621-16641): wFrame/wFrCounter
    # are read by nothing else (only Main.cs 16621-16641 touch them) and
    # WaterfallManager.UpdateFrame advances its own draw counters; the oracle's
    # client frame replays only DoUpdate_AnimateWalls / AnimateTiles /
    # AnimateItemIcons (LuminiteClientFrame.cs 119-120, 1214).
    ("Main", "DoUpdate_AnimateWaterfalls"): "waterfall draw frames: wFrame read by nothing in the sim",
    # Critter-cage animation helpers under AnimateTiles_CritterCages, which
    # returns while Main.critterCage is false (only TileDrawing sets it).
    ("Main", "UpdateDragonflyJarFrames"): "critter-cage frame animation",
    ("Main", "UpdateDragonflyJarFrame"): "critter-cage frame animation",
    ("Main", "UpdateOwlCageFrame"): "critter-cage frame animation",
    # NPC.IsDeerclopsHostile (NPC.cs 32306-32324): read only by
    # UpdateFoundActiveNPCs' highestTierBossOrEvent (NPC.cs 1413), which feeds
    # only the RGB peripheral conditions (see UpdateRGBPeriheralProbe).
    ("NPC", "IsDeerclopsHostile"): "RGB peripheral boss tier: read only by GameContent/RGB",
    # ChromaHotkeyPainter / PaintKey (GameContent/ChromaHotkeyPainter.cs):
    # RGB keyboard hotkey colours; only Main references the painter.
    ("ChromaHotkeyPainter", "CollectBoundKeys"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "PressKey"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "SetGroupClear"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "SetGroupColorBase"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_ClearAll"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_Grapple"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_Jump"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_KeybindsMenu"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_Mount"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_Movement"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_QuickHeal"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_QuickMana"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_SmartKeys"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_Throw"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Step_UpdateReactiveKeys"): "RGB keyboard hotkey painter",
    ("ChromaHotkeyPainter", "Update"): "RGB keyboard hotkey painter",
    ("PaintKey", "Bind"): "RGB keyboard hotkey painter",
    ("PaintKey", "PaintKey"): "RGB keyboard hotkey painter",
    ("PaintKey", "SetAlert"): "RGB keyboard hotkey painter",
    ("PaintKey", "SetClear"): "RGB keyboard hotkey painter",
    ("PaintKey", "SetSolid"): "RGB keyboard hotkey painter",
    ("PaintKey", "Unbind"): "RGB keyboard hotkey painter",
    # ScreenDarkness / ScreenObstruction Update: screenObstruction is read
    # only by their own Draw methods (Moon Lord / WoF screen dimming).
    ("ScreenDarkness", "Update"): "screen dimming: screenObstruction read only by its Draw",
    ("ScreenObstruction", "Update"): "screen dimming: screenObstruction read only by its Draw",
    # WorldGen.UpdateMapTile (WorldGen.cs 59961-59977) returns false at once
    # under Main.dedServ; it only queues map refreshes.
    ("WorldGen", "UpdateMapTile"): "minimap refresh queue, off under dedServ",
    # NPC.GetColor (NPC.cs 76393-76434): every caller is a SpriteBatch.Draw.
    ("NPC", "GetColor"): "draw tint, read only by Draw calls",
    # WorldGen.GetLiquidChangeType (WorldGen.cs 1141-1162): its result only
    # feeds PlayLiquidChangeSound and the server's SendTileSquare.
    ("WorldGen", "GetLiquidChangeType"): "liquid-merge sound and net message kind only",
    # Mount.Draw (Mount.cs 4204-4677): drawing only. No random draws; its one
    # write is mount 35's ExtraFrameMountData frame and frameCounter
    # (4489-4512), which only Draw itself reads. Coordinator, 2026-10-11.
    ("Mount", "Draw"): "mount drawing: writes only mount 35's ExtraFrameMountData, read only by Draw",
}


def is_table(m):
    for t, n in TABLES:
        if m["type"] == t and (n == m["name"] or n == "*" or (n.endswith("*") and m["name"].startswith(n[:-1]))):
            return True
    return False


def read_code(root, fl, cache={}):
    if fl not in cache:
        with open(os.path.join(root, fl), errors="replace") as f:
            lines = f.read().split("\n")
        code = []
        blk = False
        for raw in lines:
            c, blk = strip_noise(raw, blk)
            code.append(c)
        cache[fl] = code
    return cache[fl]


def load_methods(path):
    ms = []
    with open(path) as f:
        next(f)
        for line in f:
            fl, t, name, s, e, n = line.rstrip("\n").split("\t")
            ms.append({"file": fl, "type": t, "name": name, "start": int(s), "end": int(e),
                       "lines": int(n)})
    return ms


def split_method(code, s, e, big):
    """Pieces [(a, b)] of a method body: top-level statements and switch
    cases, split recursively until each is at most big lines."""
    # Depth at each line's start and the minimum depth inside the line,
    # relative to the method's own braces.
    d = 0
    dstart, dmin = {}, {}
    for ln in range(s, e + 1):
        dstart[ln] = d
        lo = d
        for c in code[ln - 1]:
            if c == "{":
                d += 1
            elif c == "}":
                d -= 1
                lo = min(lo, d)
        dmin[ln] = lo

    def cut(a, b, k):
        if b - a + 1 <= big or k > 12:
            return [(a, b)]
        starts = [a]
        for ln in range(a + 1, b + 1):
            if dmin[ln] <= k or (CASE.match(code[ln - 1]) and dstart[ln] <= k + 1):
                starts.append(ln)
        pieces = []
        for i, st in enumerate(starts):
            en = starts[i + 1] - 1 if i + 1 < len(starts) else b
            if pieces and (en - st + 1 < 15 or pieces[-1][1] - pieces[-1][0] + 1 < 15):
                pieces[-1] = (pieces[-1][0], en)  # merge slivers
            else:
                pieces.append((st, en))
        if len(pieces) == 1:
            return cut(a, b, k + 1)
        out = []
        for pa, pb in pieces:
            out += cut(pa, pb, k + 1) if pb - pa + 1 > big else [(pa, pb)]
        return out

    return cut(s, e, 1)


def make_units(root, ms, big):
    units = []
    for mi, m in enumerate(ms):
        base = {"file": m["file"], "type": m["type"], "name": m["name"], "method": mi,
                "cites": 0, "exec": 0, "unimp": 0, "sub": None, "table": is_table(m),
                "deferred": DEFERRED.get((m["type"], m["name"])),
                "presentation": PRESENTATION.get((m["type"], m["name"])),
                "unreachable": UNREACHABLE_METHODS.get((m["type"], m["name"]))}
        pieces = [(m["start"], m["end"])]
        if m["lines"] > big and not base["table"]:
            pieces = split_method(read_code(root, m["file"]), m["start"], m["end"], big)
        for a, b in pieces:
            u = dict(base, start=a, end=b, lines=b - a + 1)
            u["label"] = "%s.%s" % (m["type"], m["name"]) + ("" if len(pieces) == 1 else "@%d-%d" % (a, b))
            units.append(u)
    return units


class Index:
    def __init__(self, us):
        self.by_file = collections.defaultdict(list)
        for i, u in enumerate(us):
            self.by_file[u["file"]].append(i)
        for fl in self.by_file:
            self.by_file[fl].sort(key=lambda i: us[i]["start"])
        self.starts = {fl: [us[i]["start"] for i in ix] for fl, ix in self.by_file.items()}
        self.base = collections.defaultdict(list)
        for fl in self.by_file:
            self.base[os.path.basename(fl)].append(fl)
        self.us = us

    def resolve_file(self, ref):
        while ref.startswith(("Terraria/", "tModLoader/")):
            ref = ref.split("/", 1)[1]
        if "/" in ref:
            return [fl for fl in self.by_file if fl == ref or fl.endswith("/" + ref)]
        fls = self.base.get(ref, [])
        top = [fl for fl in fls if "/" not in fl]
        return top or fls

    def at(self, fl, line, slack):
        """Innermost unit containing line, else the nearest within slack."""
        ix = self.by_file[fl]
        k = bisect.bisect_right(self.starts[fl], line)
        best = None
        for j in range(k - 1, max(-1, k - 60), -1):
            u = self.us[ix[j]]
            if u["start"] <= line <= u["end"] and (best is None or u["lines"] < self.us[best]["lines"]):
                best = ix[j]
        if best is not None:
            return [best]
        near = []
        if k > 0 and line - self.us[ix[k - 1]]["end"] <= slack:
            near.append((line - self.us[ix[k - 1]]["end"], ix[k - 1]))
        if k < len(ix) and self.us[ix[k]]["start"] - line <= slack:
            near.append((self.us[ix[k]]["start"] - line, ix[k]))
        return [min(near)[1]] if near else []

    def overlap(self, fl, a, b):
        """Units overlapping [a, b] by at least half their lines, or the
        innermost unit containing the whole range."""
        out = []
        inner = None
        for i in self.by_file[fl]:
            u = self.us[i]
            if u["end"] < a or u["start"] > b:
                continue
            ov = min(b, u["end"]) - max(a, u["start"]) + 1
            if ov * 2 >= u["lines"]:
                out.append(i)
            elif u["start"] <= a and b <= u["end"] and (inner is None or u["lines"] < self.us[inner]["lines"]):
                inner = i
        return out or ([inner] if inner is not None else [])


def c_functions(objdir):
    """{source: sorted [(start, end, name)]} over every gcno in objdir."""
    out = collections.defaultdict(set)
    for dp, _, fs in os.walk(objdir):
        for fn in fs:
            if fn.endswith(".gcno"):
                for name, src, sl, el in gcno_functions(os.path.join(dp, fn)).values():
                    out[src].add((sl, el, name))
    return {k: sorted(v) for k, v in out.items()}


def executed(cachedir, tapes_only=False):
    ex = set()
    n = 0
    for fn in os.listdir(cachedir):
        if tapes_only and fn.startswith("accept--"):
            continue
        if fn.endswith(".fns"):
            n += 1
            with open(os.path.join(cachedir, fn)) as f:
                for line in f:
                    src, name = line.rstrip("\n").split("\t")
                    ex.add((src, name))
    return ex, n


FILE_HEADER = "<file header>"


def citing_function(funcs, line):
    """The C function containing line; a comment between functions belongs
    to the next one (doc comments precede their function)."""
    if not funcs:
        return None
    best = None
    for sl, el, name in funcs:
        if sl <= line <= el and (best is None or el - sl < best[1] - best[0]):
            best = (sl, el, name)
    if best:
        return best[2]
    if line < funcs[0][0] and line < 40:
        return FILE_HEADER  # the file's header comment describes the whole file
    for sl, el, name in funcs:
        if sl > line:
            return name
    return funcs[-1][2]


# --- Citation drift -----------------------------------------------------------
# Port citations are line numbers in the live oracle tree (tModLoader plus
# the cs/strip patches). A strip that inserts lines into a game file shifts
# every later line, so a citation written before that strip points too
# early. Each citation is dated by the commit that last touched its line
# (git blame of the canonical repo's statelog, matched by line text), and
# mapped through the hunks of every strip installed after that date
# (patch file mtime = install time, as run-sweep.sh reads it).

HUNK = re.compile(r"@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def load_strips(strip_dir):
    """[(mtime, {basename: [(old_start, old_len, {old_line: new_line}, new_end_shift)]})]"""
    out = []
    for p in sorted(glob.glob(os.path.join(strip_dir, "[0-9][0-9][0-9][0-9]-*.patch"))):
        files = {}
        cur = None
        hunk = None
        o = n = 0
        for line in open(p, errors="replace"):
            if line.startswith("+++ "):
                cur = os.path.basename(line[4:].split()[0])
                files.setdefault(cur, [])
                hunk = None
                continue
            m = HUNK.match(line)
            if m and cur:
                os_, ol, ns, nl = int(m.group(1)), int(m.group(2) or 1), int(m.group(3)), int(m.group(4) or 1)
                hunk = [os_, ol, {}, (ns + nl) - (os_ + ol)]
                files[cur].append(hunk)
                o, n = (os_ if ol else os_ + 1), (ns if nl else ns + 1)
                continue
            if hunk is None or not line or line[0] not in " +-":
                continue
            if line[0] == " ":
                hunk[2][o] = n
                o += 1
                n += 1
            elif line[0] == "-":
                hunk[2][o] = n  # a removed line maps to where the next line now is
                o += 1
            else:
                n += 1
        out.append((os.stat(p).st_mtime, files))
    return out


def remap_line(strips, first, fname, line):
    """LINE in FNAME as of strip index FIRST (strips[:first] applied) -> now."""
    for _, files in strips[first:]:
        hs = files.get(fname)
        if not hs:
            continue
        shift = 0
        for os_, ol, inside, end_shift in hs:
            if line < os_ or (ol == 0 and line <= os_):
                break
            if line in inside:
                line = inside[line]
                shift = None
                break
            shift = end_shift
        if shift:
            line += shift
    return line


def blame_times(lum, files, cache_path):
    """{repo-relative path: {line text: newest commit time}} from git blame
    of LUM's statelog, cached per statelog commit."""
    try:
        head = subprocess.run(["git", "-C", lum, "rev-parse", "statelog"], capture_output=True,
                              text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return {}
    try:
        with open(cache_path) as f:
            c = json.load(f)
        if c.get("head") == head:
            return c["files"]
    except (OSError, ValueError):
        pass
    out = {}
    for rel in files:
        try:
            txt = subprocess.run(["git", "-C", lum, "blame", "--line-porcelain", "statelog", "--", rel],
                                 capture_output=True, text=True, check=True).stdout
        except (OSError, subprocess.CalledProcessError):
            continue
        times = {}
        t = 0
        for ln in txt.split("\n"):
            if ln.startswith("committer-time "):
                t = int(ln.split()[1])
            elif ln.startswith("\t"):
                k = ln[1:]
                if ".cs" in k and times.get(k, 0) < t:
                    times[k] = t
        out[rel] = times
    os.makedirs(os.path.dirname(cache_path), exist_ok=True)
    with open(cache_path + ".tmp", "w") as f:
        json.dump({"head": head, "files": out}, f)
    os.replace(cache_path + ".tmp", cache_path)
    return out


def scan_port(hs, idx, cfuncs, ex, slack, strips=None, blames=None):
    stats = collections.Counter()
    for top in ("src", "include"):
        for dp, _, fs in os.walk(os.path.join(hs, top)):
            for fn in fs:
                if not fn.endswith((".c", ".h", ".inc")):
                    continue
                path = os.path.join(dp, fn)
                rel = os.path.relpath(path, hs)
                funcs = cfuncs.get(rel)
                with open(path, errors="replace") as f:
                    lines = f.read().split("\n")
                last_unimp = -10
                btimes = (blames or {}).get("hellstone/" + rel, {})
                for ln, text in enumerate(lines, 1):
                    if "UNIMPLEMENTED" in text or "UNIMP(" in text:
                        last_unimp = ln
                    if ".cs" not in text:
                        continue
                    strs = " ".join(STRING.findall(text))
                    # Strip level the citation was written at (see remap_line).
                    first = len(strips or [])
                    if strips and text in btimes:
                        t = btimes[text]
                        first = sum(1 for mt, _ in strips if mt <= t)
                    cf = citing_function(funcs, ln)
                    if cf is None and rel.endswith(".h"):
                        continue  # a declaration's comment; the .c carries the port
                    if cf == FILE_HEADER:
                        run = any((rel, f[2]) in ex for f in funcs)
                    else:
                        run = cf is not None and (rel, cf) in ex
                    for pat, named in ((CITE, False), (CITE_NAME, True)):
                        for mo in pat.finditer(text):
                            # "File.cs 57-482, 840-1019": every range in the list.
                            spans = [] if named else [(mo.group(2), mo.group(3))]
                            pos = mo.end()
                            while not named:
                                more = MORE.match(text, pos)
                                if not more:
                                    break
                                spans.append((more.group(1), more.group(2)))
                                pos = more.end()
                            hits = []
                            for fl in idx.resolve_file(mo.group(1)):
                                if named:
                                    # A name claims a whole method, not one piece of a split one.
                                    hits += [i for i in idx.by_file[fl] if idx.us[i]["name"] == mo.group(2)
                                             and "@" not in idx.us[i]["label"]]
                                for a_, b_ in spans:
                                    a2 = int(a_)
                                    b2 = int(b_) if b_ else None
                                    if strips and first < len(strips):
                                        bn = os.path.basename(fl)
                                        a3 = remap_line(strips, first, bn, a2)
                                        if a3 != a2:
                                            stats["remapped"] += 1
                                        a2 = a3
                                        if b2:
                                            b2 = remap_line(strips, first, bn, b2)
                                    if b2 and b2 > a2:
                                        hits += idx.overlap(fl, a2, b2)
                                    else:
                                        hits += idx.at(fl, a2, slack)
                            if not hits:
                                if not named:
                                    stats["unresolved"] += 1
                                continue
                            stats["citations"] += 1
                            unimp = mo.group(0) in strs and (UNIMP.search(strs) or ln - last_unimp <= 3)
                            if unimp and not named and any(
                                    (os.path.basename(fl), int(a_)) in UNREACHABLE_SITES
                                    for fl in idx.resolve_file(mo.group(1)) for a_, _ in spans):
                                stats["unreachable"] += 1
                                continue
                            for i in set(hits):
                                u = idx.us[i]
                                u["cites"] += 1
                                if not unimp:
                                    u.setdefault("citers", set()).add("%s:%s" % (rel, cf or "-"))
                                if unimp:
                                    u["unimp"] += 1
                                elif run:
                                    u["exec"] += 1
    return stats


def classify(u):
    if u["table"]:
        return "table"
    if u["deferred"] and not u["cites"]:
        return "deferred"
    if u["presentation"] and not u["cites"]:
        return "presentation"
    if u["unreachable"] and u["cites"] == u["unimp"]:
        return "unreachable"
    ported = u["cites"] - u["unimp"]
    if u["exec"]:
        return "exercised"
    if ported:
        return "unexercised"
    if u["unimp"]:
        return "fail-closed"
    return "not-ported"


def load_subsystems(path, idx):
    subs = []
    ref = re.compile(r"((?:\w+/)*[\w.]+\.cs)[: ]+(?:([A-Za-z_]\w*)[ :]*)?(\d+)-(\d+)")
    with open(path) as f:
        rows = [ln.rstrip("\n").split("\t") for ln in f if not ln.startswith("#")]
    head = rows[0]
    for r in rows[1:]:
        d = dict(zip(head, r))
        exact, loose = set(), set()
        for col, dest in (("anchors", exact), ("csharp_refs", loose)):
            for mo in ref.finditer(d.get(col, "")):
                a, b = int(mo.group(3)), int(mo.group(4))
                for fl in idx.resolve_file(mo.group(1)):
                    dest.update(idx.overlap(fl, a, b))
        subs.append((d["area"], d["subsystem"], d.get("sim_relevant") == "True", exact, loose))
    # Narrow claims first: a subsystem citing one AI style beats one citing
    # the whole dispatcher.
    for prio in (3, 4):
        for k in sorted(range(len(subs)), key=lambda k: sum(idx.us[i]["lines"] for i in subs[k][prio])):
            for i in subs[k][prio]:
                if idx.us[i]["sub"] is None:
                    idx.us[i]["sub"] = k
    return subs


def sim_method(m):
    return not (m["file"].startswith(NON_SIM) or NON_SIM_NAME.search(m["name"]))


# An instance call "expr.M(" names no type. When more than INSTANCE_FANOUT
# types define M, resolve it only within the game's entity types, so that
# player.Update() does not reach every Update in the codebase.
INSTANCE_FANOUT = 3
ENTITY_TYPES = {"Player", "NPC", "Projectile", "Item", "Mount", "Chest", "Main", "WorldGen", "Tile",
                "Minecart", "Wiring", "Collision", "Liquid", "Gore", "Rain", "Cloud", "Sign",
                "TileEntity", "Recipe", "Lighting", "Dust"}


def call_graph_reach(root, ms, roots):
    by_name = collections.defaultdict(list)
    by_type_name = collections.defaultdict(list)
    types = set()
    for i, m in enumerate(ms):
        if not sim_method(m):
            continue
        by_name[m["name"]].append(i)
        by_type_name[(m["type"], m["name"])].append(i)
        types.add(m["type"])
    parent = {r: None for r in roots}
    stack = list(roots)
    while stack:
        i = stack.pop()
        m = ms[i]
        body = "\n".join(read_code(root, m["file"])[m["start"] - 1:m["end"]])
        for mo in CALL.finditer(body):
            q, dot, name = mo.group(1), mo.group(2), mo.group(3)
            if name in KEYWORDS or name not in by_name:
                continue
            if q in types:
                tgt = by_type_name.get((q, name), [])
            elif q or dot:
                tgt = by_name[name]
                if len({ms[j]["type"] for j in tgt}) > INSTANCE_FANOUT:
                    tgt = [j for j in tgt if ms[j]["type"] in ENTITY_TYPES or ms[j]["type"] == m["type"]]
            else:
                tgt = by_type_name.get((m["type"], name)) or by_name[name]
            for j in tgt:
                if j not in parent:
                    parent[j] = i
                    stack.append(j)
    return parent


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap.add_argument("--methods", default=os.path.join(here, "out/csharp/methods.tsv"))
    ap.add_argument("--root", default=LUM + "/cs/tModLoader/src/tModLoader/Terraria")
    ap.add_argument("--hellstone", default=os.path.join(here, "hellstone"))
    ap.add_argument("--objdir", default=os.path.join(here, "out/hellstone-cov/obj-tick"))
    ap.add_argument("--cache", default=LUM + "/out/cs/statelog-dev/runsweep-cache/" + os.path.basename(here),
                    help="run-sweep.sh cache of this tree (default: runsweep-cache/<tree>)")
    ap.add_argument("--subsystems", default=os.path.join(here, "docs/subsystems.tsv"))
    ap.add_argument("--tapes-only", action="store_true",
                    help="count only tape runs, not the accept fixtures (accept-coverage.sh)")
    ap.add_argument("--slack", type=int, default=25)
    ap.add_argument("--big", type=int, default=200)
    ap.add_argument("--top", type=int, default=30)
    ap.add_argument("--all", action="store_true", help="every subsystem, not only the 40 with most left")
    ap.add_argument("--tsv", help="write the per-unit table here")
    ap.add_argument("--why", help="print the call path from Main.Update to Type.Method")
    ap.add_argument("--no-remap", action="store_true",
                    help="take citation line numbers as they are (no strip-drift remapping)")
    ap.add_argument("--strips", default=LUM + "/cs/strip", help="installed strip patches (for remapping)")
    ap.add_argument("--unexercised", type=int, metavar="N",
                    help="list the N C functions citing the most unexercised tick-scope lines")
    a = ap.parse_args()

    # The method index must describe the live tree: rebuild it when a strip
    # is newer than it.
    newest = max((os.stat(p).st_mtime for p in glob.glob(os.path.join(a.strips, "[0-9][0-9][0-9][0-9]-*.patch"))),
                 default=0)
    if not os.path.exists(a.methods) or os.stat(a.methods).st_mtime < newest:
        os.makedirs(os.path.dirname(a.methods), exist_ok=True)
        subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "csharp_index.py"),
                        "--root", a.root, "--out", a.methods], check=True, stdout=subprocess.DEVNULL)
    ms = load_methods(a.methods)
    roots = [i for i, m in enumerate(ms) if m["type"] == "Main" and m["file"] == "Main.cs"
             and m["name"] in ("Update", "DoUpdate")]
    parent = call_graph_reach(a.root, ms, roots)
    if a.why:
        for i, m in enumerate(ms):
            if "%s.%s" % (m["type"], m["name"]) == a.why:
                path = []
                j = i if i in parent else None
                while j is not None:
                    path.append("%s.%s (%s:%d)" % (ms[j]["type"], ms[j]["name"], ms[j]["file"], ms[j]["start"]))
                    j = parent[j]
                print(" <- ".join(path) if path else "%s:%d not reached" % (m["file"], m["start"]))
        return

    us = make_units(a.root, ms, a.big)
    idx = Index(us)
    cfuncs = c_functions(a.objdir)
    ex, nruns = executed(a.cache, a.tapes_only)
    strips = blames = None
    if not a.no_remap:
        strips = load_strips(a.strips)
        files = []
        for top in ("src", "include"):
            for dp, _, fs in os.walk(os.path.join(a.hellstone, top)):
                files += [os.path.join("hellstone", os.path.relpath(os.path.join(dp, f), a.hellstone))
                          for f in fs if f.endswith((".c", ".h", ".inc"))]
        blames = blame_times(LUM, sorted(files), os.path.join(os.path.dirname(a.methods), "cite-blame.json"))
    st = scan_port(a.hellstone, idx, cfuncs, ex, a.slack, strips, blames)
    subs = load_subsystems(a.subsystems, idx)
    classes = ("table", "exercised", "unexercised", "fail-closed", "not-ported", "deferred", "presentation",
               "unreachable")
    for u in us:
        u["class"] = classify(u)
        u["reached"] = u["method"] in parent
        u["sim"] = (sim_method(ms[u["method"]]) and not u["file"].startswith(NO_COUNT)
                    and (u["sub"] is None or subs[u["sub"]][2]))
        u["partial"] = u["class"] in ("exercised", "unexercised") and u["unimp"] > 0

    def table(title, groups):
        print(title)
        print("  %-58s %7s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s" % (
            "", "lines", "table", "exer", "unexer", "fclose", "notp", "defer", "pres", "unrch", "done", "part"))
        for name, g in groups:
            tot = sum(u["lines"] for u in g) or 1
            by = collections.Counter()
            for u in g:
                by[u["class"]] += u["lines"]
                if u["partial"]:
                    by["partial"] += u["lines"]
            pct = lambda x: 100.0 * x / tot
            print("  %-58s %7d %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%% %5.1f%%" % (
                name[:58], tot, *(pct(by[c]) for c in classes),
                pct(by["table"] + by["exercised"] + by["unexercised"]), pct(by["partial"])))
        print()

    work = [u for u in us if u["reached"] and u["sim"]]
    print("coverage-map: %d C# methods in %d units (%d lines), %d port citations (%d unresolved,"
          " %d at UNREACHABLE sites, %d line numbers remapped for strip drift)," % (
              len(ms), len(us), sum(u["lines"] for u in us), st["citations"],
              st["unresolved"], st["unreachable"], st["remapped"]))
    print("  %d C functions executed by %d cached runs; tick scope = sim code on the name-based"
          " call graph from Main.Update/DoUpdate\n" % (len(ex), nruns))
    print("columns: share of lines; done = table + exercised + unexercised; defer = out of scope;"
          " pres = client presentation; unrch = no caller in 1.4.4.9; part = ported units"
          " that also have an UNIMPLEMENTED site\n")
    table("totals", [("all C# methods", us), ("tick scope", work)])

    areas = collections.defaultdict(list)
    per_sub = collections.defaultdict(list)
    for u in work:
        if u["sub"] is None:
            areas["(no subsystem) " + u["file"].split("/")[0]].append(u)
        else:
            areas[subs[u["sub"]][0]].append(u)
            per_sub[u["sub"]].append(u)
    big = sorted(areas.items(), key=lambda kv: -sum(u["lines"] for u in kv[1]))
    head = [kv for kv in big if not kv[0].startswith("(no")]
    rest = [kv for kv in big if kv[0].startswith("(no")]
    table("tick scope by area (subsystems.tsv), then unmapped code by C# file", head + rest[:15])
    left = lambda g: sum(u["lines"] for u in g if u["class"] in ("not-ported", "fail-closed"))
    order = sorted(per_sub.items(), key=lambda kv: -left(kv[1]))
    if not a.all:
        order = order[:40]
    table("tick scope by subsystem, most fail-closed + not-ported lines first%s"
          % ("" if a.all else " (top 40; --all for every one)"), [(subs[k][1], g) for k, g in order])

    todo = sorted((u for u in work if u["class"] == "not-ported"), key=lambda u: -u["lines"])
    print("top %d not-ported units in tick scope, by lines" % a.top)
    for u in todo[:a.top]:
        sub = subs[u["sub"]][1] if u["sub"] is not None else "-"
        print("  %5d  %s:%d-%d %s  [%s]" % (u["lines"], u["file"], u["start"], u["end"], u["label"], sub[:50]))
    if a.unexercised:
        groups = collections.defaultdict(list)
        for u in work:
            if u["class"] == "unexercised":
                for c in sorted(u.get("citers", ())):
                    groups[c].append(u)
        ranked = sorted(groups.items(), key=lambda kv: -sum(u["lines"] for u in kv[1]))
        tot = sum(u["lines"] for u in work if u["class"] == "unexercised")
        print("\nunexercised tick-scope lines by citing C function (%d lines in all; a unit"
              " cited from several functions counts under each)" % tot)
        for c, g in ranked[:a.unexercised]:
            print("  %5d  %s" % (sum(u["lines"] for u in g), c))
            for u in sorted(g, key=lambda u: -u["lines"])[:4]:
                print("         %5d %s:%d %s" % (u["lines"], u["file"], u["start"], u["label"]))
    if a.tsv:
        with open(a.tsv, "w") as f:
            f.write("file\tunit\tstart\tend\tlines\tclass\tcites\texec_cites\tunimpl_cites\treached\tsim\tsubsystem\n")
            for u in us:
                f.write("%s\t%s\t%d\t%d\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%s\n" % (
                    u["file"], u["label"], u["start"], u["end"], u["lines"], u["class"], u["cites"],
                    u["exec"], u["unimp"], u["reached"], u["sim"],
                    subs[u["sub"]][1] if u["sub"] is not None else ""))


if __name__ == "__main__":
    main()
