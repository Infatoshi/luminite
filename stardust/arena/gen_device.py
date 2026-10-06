"""gen_device.py: lift verified hellstone C functions into host+device code.

For each root function named in DEVICE_ROOTS, copy its definition and every
top-level static helper and table it reaches from the hellstone source, unchanged
except for three mechanical edits:
  - every function gets TG_HD (__host__ __device__ under nvcc) and static
    linkage, so the slim arena and the CPU tick can link into one binary;
  - every static table gets a __device__ twin, and uses read TG_T(name),
    which picks the twin in device code;
  - #include lines are dropped (arena_dev.h provides the headers).
The GPU then runs the same text as the oracle-verified CPU port.

Writes arena_dev_gen.inc next to this file.
Usage: python3 gen_device.py [hellstone_dir]
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
HS = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "hellstone")

# (source file relative to hellstone, root functions to lift)
DEVICE_ROOTS = [
    ("include/terraria/random.h", ["tr_random_sample_fast", "tr_random_next_double_fast",
                                   "tr_random_next_max_fast", "tr_random_next_range_fast"]),
    ("src/random/random.c", ["tr_random_init"]),
    ("src/worldgen/tile_query.c", ["tr_worldgen_tbl_solid", "tr_worldgen_tbl_solid_top",
                                   "tr_worldgen_tile_lava", "tr_worldgen_in_world"]),
    ("src/collision/collision_tile.c", [
        "tr_collision_tile_collision", "tr_collision_slope_collision",
        "tr_collision_wet_collision", "tr_collision_lava_collision",
        "tr_collision_solid_collision", "tr_collision_tbl_platform",
        "tr_collision_tbl_pressure_plate",
    ]),
    # world lane (arena_phase_world.h): tile/wall set tables for biomes and
    # SpawnNPC. Third element: prefix for the file's private helpers and
    # tables (tile_sets.c and wall_sets.c both define in_range/bit_at).
    ("src/tables/tile_sets.c", [
        "tr_tile_sets_is_desert_biome_sand", "tr_tile_sets_hallow_biome",
        "tr_tile_sets_snow_biome", "tr_tile_sets_mushroom_biome", "tr_tile_sets_sand_biome",
        "tr_tile_sets_dungeon_biome", "tr_tile_sets_corrupt_biome",
        "tr_tile_sets_crimson_biome", "tr_tile_sets_jungle_biome",
        "tr_tile_sets_is_skipped_for_npcspawning_ground_type_check", "tr_tile_sets_conversion_sand",
    ], "tsets_"),
    ("src/tables/wall_sets.c", [
        "tr_wall_sets_main_wall_house", "tr_wall_sets_conversion_sandstone",
        "tr_wall_sets_conversion_hardened_sand",
        "tr_wall_sets_allows_underground_desert_enemies_to_spawn",
    ], "wsets_"),
]

IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")

# Device-only fast paths: on the GPU, when sim->ck->tile_pack is set, these
# collision_tile.c accessors read one packed uint32 per tile (type, flags,
# liquid; see tg_tile_pack in arena_dev.h) instead of three arrays. The host
# keeps the original body, so gpu_parity checks the fast path against it.
FAST = {
    "tile_active": "return (int)((p >> 16) & 1u);",
    "tile_actuated": "return (int)((p >> 17) & 1u);",
    "tile_half": "return (int)((p >> 18) & 1u);",
    "tile_slope": "return (uint8_t)((p >> 19) & 7u);",
    "tile_type": "return (uint16_t)(p & 0xffffu);",
    "tile_liquid": "return (uint8_t)(p >> 24);",
    "tile_liquid_type": "return (uint8_t)((p >> 22) & 3u);",
}


def strip_comments(s):
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: " " * 0 if m.group(0).startswith("//") else
                  "\n" * m.group(0).count("\n"), s, flags=re.S)


def expand_includes(path, seen=None):
    """Inline local .inc includes (generated tables) so tables are visible."""
    seen = seen or set()
    out = []
    base = os.path.dirname(path)
    for line in open(path).read().splitlines():
        m = re.match(r'\s*#include\s+"([^"]+\.inc)"', line)
        if m:
            p = os.path.join(base, m.group(1))
            if os.path.exists(p) and p not in seen:
                seen.add(p)
                out.append(expand_includes(p, seen))
                continue
        out.append(line)
    return "\n".join(out)


def top_items(src):
    """Split C source into top-level items: (kind, name, text)."""
    items = []
    i = 0
    n = len(src)
    start = 0
    depth = 0
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == "\\" else 1
            i = j + 1
            continue
        if c == "#" and (i == 0 or src[i - 1] == "\n") and depth == 0:
            j = src.find("\n", i)
            while j > 0 and src[j - 1] == "\\":
                j = src.find("\n", j + 1)
            j = n if j < 0 else j
            items.append(("pp", None, src[i:j]))
            i = j + 1
            start = i
            continue
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                k = i + 1
                while k < n and src[k] in " \t":
                    k += 1
                text = src[start:i + 1]
                head = text[:text.find("{")]
                if k < n and src[k] == ";":
                    text = src[start:k + 1]
                    i = k
                if re.search(r"\)\s*$", head.strip()) and "=" not in head:
                    m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*\([^()]*(\([^()]*\)[^()]*)*\)\s*$", head.strip())
                    items.append(("fn", m.group(1) if m else None, text.strip()))
                else:
                    m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*(\[[^\]]*\])*\s*=", head)
                    items.append(("data", m.group(1) if m else None, text.strip()))
                start = i + 1
        elif c == ";" and depth == 0:
            text = src[start:i + 1].strip()
            if text:
                m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*(\[[^\]]*\])*\s*(=[^;]*)?;$", text)
                items.append(("decl", m.group(1) if m else None, text))
            start = i + 1
        i += 1
    return items


def lift(path, roots, prefix=""):
    src = strip_comments(expand_includes(os.path.join(HS, path)))
    items = top_items(src)
    by_name = {}
    macros = {}
    for kind, name, text in items:
        if name and kind in ("fn", "data"):
            by_name[name] = (kind, text)
        if kind == "pp":
            m = re.match(r"#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)", text)
            if m:
                macros[m.group(1)] = text
    want = []
    todo = list(roots)
    seen = set()
    while todo:
        nm = todo.pop()
        if nm in seen or nm not in by_name:
            continue
        seen.add(nm)
        kind, text = by_name[nm]
        want.append(nm)
        for ident in set(IDENT.findall(text)):
            if ident in by_name and ident not in seen:
                todo.append(ident)
    tables = [nm for nm in want if by_name[nm][0] == "data"]
    used_macros = []
    for nm in want:
        for ident in set(IDENT.findall(by_name[nm][1])):
            if ident in macros and ident not in used_macros:
                used_macros.append(ident)
    order = [name for kind, name, _ in items if name in seen and kind in ("fn", "data")]
    if prefix:
        # Private helpers and tables get a per-file prefix so files that
        # reuse names (in_range, bit_at) can be lifted into one unit.
        ren = {nm: prefix + nm for nm in order if nm not in roots}

        def sub(text):
            return IDENT.sub(lambda m: ren.get(m.group(0), m.group(0)), text)
        by_name = {ren.get(nm, nm): (k, sub(t)) for nm, (k, t) in by_name.items() if nm in seen}
        order = [ren.get(nm, nm) for nm in order]
        tables = [ren.get(nm, nm) for nm in tables]
    out = ["/* ---- %s ---- */" % path]
    for mname in used_macros:
        out.append("#ifndef %s\n%s\n#endif" % (mname, macros[mname]))
    # Prototypes first: lifted functions may call each other in any order.
    for nm in order:
        kind, text = by_name[nm]
        if kind == "fn":
            head = text[:text.find("{")].strip()
            head = re.sub(r"^\s*static\s+", "", head)
            out.append("TG_HD static %s;" % head)
    for nm in order:
        kind, text = by_name[nm]
        if kind == "data":
            dev = re.sub(r"\b%s\b" % nm, nm + "_d", text, count=1)
            dev = re.sub(r"^\s*static\s+", "", dev)
            out.append(text)
            out.append("#ifdef __CUDACC__\n__device__ static " + dev + "\n#endif")
        else:
            body = text
            for t in tables:
                body = re.sub(r"\b%s\b" % t, "TG_T(%s)" % t, body)
            body = re.sub(r"^\s*static\s+", "", body)
            if path.endswith("collision_tile.c") and nm in FAST:
                brace = body.index("{") + 1
                body = (body[:brace] + "\n#ifdef __CUDA_ARCH__\n    {\n"
                        "        uint32_t p;\n"
                        "        if (tg_tile_pack_get(ctx, x, y, &p))\n"
                        "            " + FAST[nm] + "\n"
                        "    }\n#endif" + body[brace:])
            out.append("TG_HD static " + body)
    return "\n\n".join(out)


def main():
    parts = ["/* Generated by gen_device.py from hellstone sources. Do not hand-edit. */"]
    for entry in DEVICE_ROOTS:
        parts.append(lift(*entry))
    open(os.path.join(HERE, "arena_dev_gen.inc"), "w").write("\n\n".join(parts) + "\n")
    print("arena_dev_gen.inc written")


if __name__ == "__main__":
    main()
