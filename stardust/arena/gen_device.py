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


def write_if_changed(path, text):
    """Rewrite a generated file only when its text changes (keeps mtimes for make)."""
    try:
        if open(path).read() == text:
            return
    except OSError:
        pass
    open(path, "w").write(text)

HERE = os.path.dirname(os.path.abspath(__file__))
HS = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "hellstone")

# (source file relative to hellstone, root functions to lift)
DEVICE_ROOTS = [
    ("include/terraria/random.h", ["tr_random_sample_fast", "tr_random_next_double_fast",
                                   "tr_random_next_max_fast", "tr_random_next_range_fast"], "rnd_"),
    ("src/random/random.c", ["tr_random_init"], "rndc_"),
    ("src/worldgen/tile_query.c", ["tr_worldgen_tbl_solid", "tr_worldgen_tbl_solid_top",
                                   "tr_worldgen_tile_lava", "tr_worldgen_in_world"], "tq_"),
    ("src/collision/collision_tile.c", [
        "tr_collision_tile_collision", "tr_collision_slope_collision",
        "tr_collision_wet_collision", "tr_collision_lava_collision",
        "tr_collision_solid_collision", "tr_collision_tbl_platform",
        "tr_collision_tbl_pressure_plate",
        # full Player.Update
        "tr_collision_is_clear_spot_test",
    ], "ctile_"),

    # world lane (arena_phase_world.h): tile/wall set tables for biomes and
    # SpawnNPC. Third element: prefix for the file's private helpers and
    # tables (tile_sets.c and wall_sets.c both define in_range/bit_at).
    ("src/tables/tile_sets.c", [
        "tr_tile_sets_is_desert_biome_sand", "tr_tile_sets_hallow_biome",
        "tr_tile_sets_snow_biome", "tr_tile_sets_mushroom_biome", "tr_tile_sets_sand_biome",
        "tr_tile_sets_dungeon_biome", "tr_tile_sets_corrupt_biome",
        "tr_tile_sets_crimson_biome", "tr_tile_sets_jungle_biome",
        "tr_tile_sets_is_skipped_for_npcspawning_ground_type_check", "tr_tile_sets_conversion_sand",
        # full Player.Update
        "tr_tile_sets_negates_fall_damage", "tr_tile_sets_suffocate", "tr_tile_sets_platforms",
        "tr_tile_sets_main_tile_rope", "tr_tile_sets_touch_damage_immediate",
        "tr_tile_sets_touch_damage_hot", "tr_tile_sets_touch_damage_bleeding",
        "tr_tile_sets_touch_damage_destroy_tile", "tr_tile_sets_cracked_bricks",
        "tr_tile_sets_pressure_plate", "tr_tile_sets_open_door_id", "tr_tile_sets_main_tile_sign",
        "tr_tile_sets_ice_skate_slippery", "tr_tile_sets_conveyor_direction",
        "tr_tile_sets_conversion_sandstone", "tr_tile_sets_conversion_hardened_sand",
        "tr_tile_sets_basic_chest",
        # the light map (light.c, TG_LIGHT_OBS builds)
        "tr_tile_sets_main_tile_no_sun_light", "tr_tile_sets_main_tile_lighted",
        "tr_tile_sets_main_tile_block_light", "tr_tile_sets_allow_light_in_water",
        # SpawnNPC water chain
        "tr_tile_sets_main_tile_sand",
        # WorldGen.PlaceTile / TileFrame (worldgen_tile_core.c)
        "tr_tile_sets_hell_special", "tr_tile_sets_main_tile_no_attach", "tr_tile_sets_main_tile_cut",
        "tr_tile_sets_is_beam", "tr_tile_sets_not_really_solid", "tr_tile_sets_main_tile_table",
        "tr_tile_sets_is_atree_trunk", "tr_tile_sets_breakable_when_placing",
        "tr_tile_sets_main_tile_large_frames", "tr_tile_sets_forced_dirt_merging",
        "tr_tile_sets_conversion_grass", "tr_tile_sets_basic_dresser", "tr_tile_sets_basic_chest_fake",
        "tr_tile_sets_torch", "tr_tile_sets_stone", "tr_tile_sets_snow", "tr_tile_sets_prevents_sandfall",
        "tr_tile_sets_ore_merges_with_mud", "tr_tile_sets_main_tile_blend_all", "tr_tile_sets_ices_slush",
        "tr_tile_sets_conversion_ice", "tr_tile_sets_block_merges_with_merge_all_block",
        "tr_tile_sets_main_tile_moss", "tr_tile_sets_tree_sapling", "tr_tile_sets_tile_moss_brick",
        "tr_tile_sets_main_tile_alch", "tr_tile_sets_ices_snow",
        "tr_tile_sets_falling_block_projectile_is_null",
        "tr_tile_sets_falling_block_projectile_falling_projectile_type",
        "tr_tile_sets_falling_block_projectile_falling_projectile_damage",
        "tr_tile_sets_conversion_stone", "tr_tile_sets_boulders", "tr_tile_sets_ash",
        "tr_tile_sets_all_tiles", "tr_tile_sets_has_slope_frames",
        # Projectile.Update / Kill
        "tr_tile_sets_tile_cut_ignore_none", "tr_tile_sets_main_tile_solid_top",
        "tr_tile_sets_tile_cut_ignore_ignore_dont_hurt_nature", "tr_tile_sets_main_tile_solid",
        "tr_tile_sets_falling",
        # WorldGen tile framing (statelog e6b68da8)
        "tr_tile_sets_main_tile_brick", "tr_tile_sets_gemspark_framing_types",
    ], "tsets_"),
    ("src/tables/npc_sets.c", ["tr_npc_sets_danger_that_prevents_other_dangers",
        "tr_npc_sets_special_spawning_rules", "tr_npc_sets_special_spawning_rules_is_null",
        "tr_npc_sets_counts_as_critter", "tr_npc_sets_can_hit_past_shimmer",
        "tr_npc_sets_belongs_to_invasion_pirate", "tr_npc_sets_belongs_to_invasion_martian_madness",
        "tr_npc_sets_belongs_to_invasion_goblin_army", "tr_npc_sets_belongs_to_invasion_frost_legion",
        "tr_npc_sets_trailing_mode", "tr_npc_sets_is_town_pet", "tr_npc_sets_doesnt_despawn_to_inactivity_and_counts_npcslots",
        "tr_npc_sets_uses_new_targetting",
    ], "nsets_"),
    ("src/tables/item_sets.c", [
        "tr_item_sets_items_that_allow_repeated_right_click",
        # client use and hold styles (use_style.c)
        "tr_item_sets_is_food", "tr_item_sets_uses_better_melee_item_location",
        # item visuals (item_visual.inc)
        "tr_item_sets_water_torches", "tr_item_sets_boss_bag", "tr_item_sets_torches",
        "tr_item_sets_extractinator_mode",
        # attack speed (attack_speed.c)
        "tr_item_sets_bonus_attack_speed_multiplier_bits",
        # banners (loot.c CountKillForBannersAndDropThem)
        "tr_item_sets_kills_to_banner",
        # banner defense (hurt.c banner_defense_mul)
        "tr_item_sets_banner_strength_is_null",
        "tr_item_sets_banner_strength_expert_damage_received_bits",
        "tr_item_sets_banner_strength_normal_damage_received_bits",
        # Item.Prefix (prefix.c)
        "tr_item_sets_can_get_prefixes",
    ], "isets_"),
    ("src/npc/loot.c", ["tr_item_npc_to_banner", "tr_item_banner_to_item"], "loot_"),
    ("src/tables/proj_sets.c", [
        "tr_proj_sets_turret_feature", "tr_proj_sets_minion_targetting_feature",
        "tr_proj_sets_dismounts_players_on_hit",
        # Projectile.Update / Kill (projectile_update.c)
        "tr_proj_sets_main_proj_pet", "tr_proj_sets_is_agolf_ball", "tr_proj_sets_explosive",
        "tr_proj_sets_is_awhip", "tr_proj_sets_dont_cancel_channel_on_kill",
        "tr_proj_sets_falling_block_does_not_fall_through_platforms",
        "tr_proj_sets_falling_block_tile_item_is_null",
        "tr_proj_sets_falling_block_tile_item_item_type",
        "tr_proj_sets_falling_block_tile_item_tile_type", "tr_proj_sets_force_plate_detection",
        "tr_proj_sets_force_plate_detection_is_null", "tr_proj_sets_is_add2_turret",
        "tr_proj_sets_rockets_skip_damage_for_players", "tr_proj_sets_trailing_mode",
        "tr_proj_sets_wind_physics_immunity", "tr_proj_sets_wind_physics_immunity_is_null",
        "tr_proj_sets_player_hurt_damage_ignores_difficulty_scaling",
        "tr_proj_sets_stardust_dragon", "tr_proj_sets_needs_uuid", "tr_proj_sets_is_agravestone",
        "tr_proj_sets_trail_cache_length", "tr_proj_sets_main_proj_frames",
        "tr_proj_sets_is_interactable",
    ], "psets_"),
    # Projectile.SetDefaults rows (projectile_new.c apply_set_defaults).
    ("src/tables/projectile_defaults.c", sorted(set(re.findall(
        r"\btr_projectile_defaults_\w+",
        open(os.path.join(HS, "src/projectile/projectile_new.c")).read()
        + open(os.path.join(HS, "src/projectile/projectile_update.c")).read()))
        - {"tr_projectile_defaults_h"}),
     "pdef_"),
    ("src/tables/item_defaults.c", ["tr_item_defaults_damage_class_type_id",
                                    "tr_item_defaults_armor_penetration", "tr_item_defaults_crit",
                                    "tr_item_defaults_damage",
                                    "tr_item_defaults_attack_speed_only_affects_weapon_animation",
                                    "tr_item_defaults_allow_reforge_for_stackable_item"],
     "idef_"),
    ("src/tables/texture_sizes.c", ["tr_npc_texture_size", "tr_item_texture_size"], "tex_"),
    ("src/rng/fast_random.c", ["tr_fast_random_init_i32", "tr_fast_random_next_range",
                               "tr_fast_random_init_u64", "tr_fast_random_next_seed",
                               "tr_fast_random_with_modifier_u64",
                               "tr_fast_random_with_modifier_xy"], "frnd_"),
    ("src/tables/wall_sets.c", [
        "tr_wall_sets_main_wall_house", "tr_wall_sets_conversion_sandstone",
        "tr_wall_sets_conversion_hardened_sand",
        "tr_wall_sets_allows_underground_desert_enemies_to_spawn", "tr_wall_sets_main_wall_light",
        "tr_wall_sets_allows_plants_to_grow", "tr_wall_sets_allows_wind",
    ], "wsets_"),
]

IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")

# Tile reads and writes go through the per-env overlay (arena_dev.h
# tg_tiles_t): `W->tile_type[I]` becomes tg_rd_tile_type(W, I), a const
# reference to the overlay record when the env has edited that tile, else
# to the shared array; a write (the access, an optional .member, then an
# assignment operator) becomes tg_wr_*(W, I), which copies the tile into
# the overlay first. A write the regex misses lands on a const reference
# and does not compile.
TILE_ARR = re.compile(r"([A-Za-z_]\w*(?:\s*(?:->|\.)\s*[A-Za-z_]\w*)*)\s*(->|\.)\s*"
                      r"(tile_type|wall_type|liquid|visibility|state)\s*\[")
WRITE_AFTER = re.compile(r"\s*(?:\.\s*[A-Za-z_]\w*\s*)?(?:=(?!=)|\|=|&=|\^=|\+=|-=|\*=|/=|<<=|>>=|\+\+|--)")


def tile_rw(text):
    out = []
    pos = 0
    while True:
        m = TILE_ARR.search(text, pos)
        if not m:
            out.append(text[pos:])
            return "".join(out)
        depth = 1
        k = m.end()
        while depth:
            if text[k] == "[":
                depth += 1
            elif text[k] == "]":
                depth -= 1
            k += 1
        idx = tile_rw(text[m.end():k - 1])
        base = m.group(1)
        ptr = base if m.group(2) == "->" else "&" + base
        kind = "wr" if WRITE_AFTER.match(text, k) else "rd"
        out.append(text[pos:m.start()])
        out.append("tg_%s_%s(%s, %s)" % (kind, m.group(3), ptr, idx))
        pos = k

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
        for ident in dict.fromkeys(IDENT.findall(text)):
            if ident in by_name and ident not in seen:
                todo.append(ident)
    tables = [nm for nm in want if by_name[nm][0] == "data"]
    used_macros = []
    for nm in want:
        for ident in dict.fromkeys(IDENT.findall(by_name[nm][1])):
            if ident in macros and ident not in used_macros:
                used_macros.append(ident)
    order = [name for kind, name, _ in items if name in seen and kind in ("fn", "data")]
    if prefix:
        # Private helpers and tables get a per-file prefix so files that
        # reuse names (in_range, bit_at) can be lifted into one unit.
        ren = {nm: prefix + nm for nm in order if nm not in roots}

        def sub(text):
            # Members (after . or ->) keep their names.
            return re.sub(r"(?<![.>\w])[A-Za-z_][A-Za-z0-9_]*",
                          lambda m: ren.get(m.group(0), m.group(0)), text)
        by_name = {ren.get(nm, nm): (k, sub(t)) for nm, (k, t) in by_name.items() if nm in seen}
        order = [ren.get(nm, nm) for nm in order]
        tables = [ren.get(nm, nm) for nm in tables]
    out = ["/* ---- %s ---- */" % path]
    for mname in used_macros:
        out.append("#ifndef %s\n%s\n#endif" % (mname, tile_rw(macros[mname])))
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
            base_nm = nm[len(prefix):] if prefix and nm.startswith(prefix) else nm
            if path.endswith("collision_tile.c") and base_nm == "tile_in":
                brace = body.index("{") + 1
                body = (body[:brace] + "\n#ifdef __CUDA_ARCH__\n    if (ctx != NULL && ctx->world != NULL)\n"
                        "        return tg_tile_in_dev(x, y);\n#endif" + body[brace:])
            if path.endswith("collision_tile.c") and base_nm in FAST:
                brace = body.index("{") + 1
                body = (body[:brace] + "\n#ifdef __CUDA_ARCH__\n    {\n"
                        "        uint32_t p;\n"
                        "        if (tg_tile_pack_get(ctx, x, y, &p))\n"
                        "            " + FAST[base_nm] + "\n"
                        "    }\n#endif" + body[brace:])
            if path.endswith("collision_tile.c"):
                # The live Main.tileSolid / tileSolidTop (ctx tables or the
                # tick-sim-load copy) differ from the worldgen dump only for
                # tile types no arena world holds (parity.c
                # tg_check_solid_tables fails the import otherwise), so the
                # slim reads the dump tables.
                for a in ("ctx->tile_solid_top", "ctx->tile_solid"):
                    body = body.replace(a, "((const uint8_t *)0)")
                body = re.sub(r"\bs_live_set\b", "0", body)
                body = re.sub(r"\bs_live_solid(_top)?\[type\]", "0", body)
            # Diagnostics to stderr have no device version.
            body = re.sub(r"fprintf\s*\(\s*stderr[^;]*;", "(void)0;", body)
            body = re.sub(r"\babort\s*\(\s*\)", "tg_abort()", body)
            out.append("TG_HD static " + tile_rw(body))
    return "\n\n".join(out)


# ---- sim lifts: verified tick functions on tr_tick_sim_t -------------------
#
# Each entry lifts the named root functions of one hellstone source file and
# every static helper, table, type and enum of that file they reach, into a
# C++ namespace of its own (so per-file helpers such as require_slot do not
# collide). The text is unchanged except for:
#   - TG_HD static on every function, `static` dropped from function-local
#     tables (device code), file tables read through TG_T();
#   - tr_tick_sim_fail(sim, code, fmt, ...) becomes TG_SIM_FAIL(line, sim,
#     code, ...), line being the hellstone source line, so a fail-closed
#     site records where it is;
#   - names in `skip` are not lifted: arena_player_full.h provides them
#     (checkpoint-tree code, presentation, or calls into the slim).
# The tick types (tr_tick_sim_t, tr_tick_player_t, ...) are mapped onto the
# slim ones by arena_player_full.h before the include, so a field the slim
# does not keep is a compile error. Roots are exported to the global
# namespace with using-declarations; calls to functions outside the lift
# set resolve to arena_player_full.h.
SIM_LIFT = [
    ("src/collision/tile_collision.c",
     ["tr_tick_tile_collision", "tr_tick_slope_collision", "tr_tick_wet_collision",
      "tr_tick_lava_collision"], []),
    ("src/player/immunity.c", ["tr_tick_player_update_immunity"], []),
    ("src/player/reset_effects.c", ["tr_tick_player_reset_effects"], []),
    # Player.statDefense / DefenseEffectiveness and attack speed (sim-level
    # state, sim->player_defense / player_attack_speed).
    ("src/player/defense.c", ["tr_player_defense_reset", "tr_player_defense_add",
                              "tr_player_defense_div"], []),
    ("src/player/attack_speed.c", ["tr_player_attack_speed_reset", "tr_player_attack_speed_add",
                                   "tr_player_total_attack_speed", "tr_player_inverse_melee_speed",
                                   "tr_player_total_use_speed_multiplier",
                                   "tr_player_total_use_time",
                                   "tr_player_total_animation_time",
                                   "tr_player_total_crit_chance", "tr_player_weapon_crit",
                                   "tr_player_total_damage_apply", "tr_player_damage_mul",
                                   "tr_player_damage_add", "tr_player_crit_add",
                                   "tr_player_armor_pen_add", "tr_player_total_armor_pen",
                                   "tr_player_weapon_armor_pen",
                                   "tr_player_knockback_mul", "tr_player_knockback_base_add",
                                   "tr_player_total_knockback_apply"], []),
    # Player.BiomeTorchHoldStyle (Player.Update's body frame for a held torch).
    ("src/player/item_check.c", ["tr_player_biome_torch_hold_style"], [], {}, None,
     {"ns": "tgl_item_check_bt"}),
    # NPC.SpawnNPC (the spawn_npc phase), lifted whole in place of the hand
    # copy in arena_world_spawn.h.
    ("src/npc/spawn_npc.c", ["tr_tick_phase_spawn_npc", "tr_npc_spawn_solid_tile"], [], {}, None, {"ns": "tgl_spawn_npc"}),
    ("src/npc/npc_spawn_tables.c", ["tr_npc_spawn_underground", "tr_npc_spawn_cavern"], [], {}, None,
     {"ns": "tgl_npc_spawn_tables"}),
    # Player.RotatedRelativePoint (projectile AI styles 20 and 160).
    ("src/player/item_check.c", ["tr_player_rotated_relative_point"], [], {}, None,
     {"ns": "tgl_item_check_rrp"}),
    ("src/player/fall.c", ["tr_player_fall"], []),
    ("src/player/regen.c", ["tr_tick_player_update_life_regen", "tr_tick_player_update_mana_regen"],
     []),
    ("src/player/jump.c", ["tr_player_jump_movement", "tr_player_update_jump_height",
                           "tr_tick_player_jump_movement", "tr_tick_player_update_jump_height"], []),
    ("src/player/movement.c", ["tr_player_update_player_position", "tr_player_update_sitting",
                               "tr_player_update_state"], []),
    ("src/player/rope.c", ["tr_player_rope_find_pulley", "tr_player_rope_pulley",
                           "tr_player_update_control_holds"], []),
    ("src/player/wings.c", ["tr_player_wing_air_logic_tweaks_p", "tr_player_wing_air_visuals_p",
                            "tr_player_wing_movement_p", "tr_player_wing_frame_p",
                            "tr_player_wing_flap_sound_p", "tr_player_wing_hover_fall_p"], []),
    ("src/player/extra_jumps.c", ["tr_player_extra_jump_horizontal_speeds"], []),
    ("src/player/item_shoot.c", ["tr_player_change_dir"], []),
    ("src/player/dash.c", ["tr_player_dash_movement"], ["apply_damage_to_npc", "collections_array"]),
    ("src/player/water.c", ["tr_player_check_drowning", "tr_player_water_collision"], []),
    ("src/player/lava_honey.c", ["tr_player_lava_honey", "tr_player_honey_collision"],
     ["splash_particles"]),
    ("src/player/grapple.c", ["tr_tick_player_grapple_movement"], []),
    ("src/player/mount.c", ["tr_mount_allow_direction_change", "tr_mount_type_height_boost"],
     ["tr_mount_supported"]),
    ("src/player/minions.c", ["tr_player_update_max_turrets", "tr_tick_player_update_minion_target",
                              "tr_tick_player_update_projectile_caches"], []),
    ("src/player/touch.c", ["tr_tick_player_update_touching_tiles",
                            "tr_tick_player_apply_touch_damage",
                            "tr_tick_player_sticky_movement"], ["store_touched_tiles"]),
    # The s_hurt_* file statics pass state from the NPC collision loop into
    # tr_player_hurt; per-env state on the GPU, so they become tg_sim_t
    # members (the fourth element renames them).
    ("src/player/hurt.c", ["tr_tick_player_update_npc_collision", "tr_player_hurt_from_projectile"],
     ["apply_damage_to_npc", "dust_new"],
     {"s_hurt_incoming_mul": "sim->tgs_hurt_incoming_mul", "s_hurt_npc": "sim->tgs_hurt_npc",
      "s_hurt_proj_type": "sim->tgs_hurt_proj_type", "s_hurt_pvp": "sim->tgs_hurt_pvp",
      "s_hurt_source_mul": "sim->tgs_hurt_source_mul",
      "s_hurt_death_player": "sim->tgs_hurt_death_player"}),
    ("src/world/pressure_plate.c", ["tr_tick_player_switch_tiles"], ["tr_world_switch_tiles"]),
    ("src/world/door.c", ["tr_tick_player_look_for_tile_interactions",
                          "tr_player_in_tile_interaction_range"],
     ["tr_tick_mark_tile_dirty", "tr_tick_tile_frame_ex", "tile_interactions_use",
      "read_sign_no_create"]),
    # ItemCheck_ApplyUseStyle / ApplyHoldStyle and Item.GetDrawHitbox (the
    # client's held-item frame); arena_combat.h tg_item_check calls them.
    ("src/player/use_style.c",
     ["tr_item_get_draw_hitbox", "tr_player_apply_use_style", "tr_player_apply_hold_style"], []),
    # The 0083 client frame (oracle strip 0083: a single-player client).
    # Tile and wall animation is presentation (Main.tileFrame is read only by
    # projectile AI 25), so its stream is not kept; the cursor text intern
    # reads the string pool, which the slim has none of.
    ("src/tick/client_frame.c",
     ["tr_client_frame_before_tick", "tr_client_frame_after_action", "tr_client_light_tiles",
      "tr_client_reset_wind_counter", "tr_client_preferred_bg_style"],
     ["animate_walls", "animate_tiles", "animate_weather_vane"],
     {"sim->str_n": "TG_STR_N_NONE", "sim->str_len": "tg_str_len_none"}),
    ("src/tick/client_frame_world.c", ["tr_client_frame_world_steps", "tr_client_frame_draw_bg"],
     []),
    ("src/tick/phase_weather.c",
     ["tr_tick_weather_on_thunder_zero", "tr_tick_weather_lightning_speed",
      "tr_tick_weather_lightning_decay", "tr_tick_weather_storming", "tr_tick_weather_graveyard",
      "tr_tick_weather_num_clouds_catchup"], []),
    # Item.UpdateItem_VisualEffects (generated item_visual.inc): the
    # light-flicker draws and the world lights of items on the ground.
    ("src/item/item_update.c", ["item_visual_effects"], []),
    # The light map (oracle strips 0088/0089, light.c) for the pixel
    # observation, TG_LIGHT_OBS builds only (arena_light.h). The tick keeps
    # the per-frame lights and the decays; the observation runs the blur...
    ("src/tick/light.c",
     ["tr_light_add", "tr_light_add_pos", "tr_light_add_torch", "tr_light_torch_color",
      "tr_light_update_global_brightness", "update_light_decay", "map_blur", "blur_line"],
     ["light_log_map", "light_log_lights"], {}, "TG_LIGHT_OBS"),
    # ...and the scan, on the world values a Scan state recorded
    # (tg_light_scan_t stands in for the sim, tg_light_world_t for the world).
    ("src/tick/light.c", ["get_tile_light", "tile_mask"], ["draw_invisible_walls"], {},
     "TG_LIGHT_OBS",
     {"ns": "tgl_light_px", "export": False,
      "remap": [("tr_tick_sim_t", "tg_light_scan_t", "tg_sim_t"),
                ("tr_tick_world_t", "tg_light_world_t", "tg_world_t")]}),
    # Projectile.Update / Kill / NewProjectile (projectile_update.c,
    # projectile_new.c) with the AI styles the arena reaches (10 falling
    # sand, 161 shortsword stab); every other style is a fail-closed stub
    # (arena_proj.h). Main.dust[6000] / Main.gore / trail writes on the
    # checkpoint tree are slim replacements (arena_proj.h).
    ("src/projectile/projectile_update.c",
     ["tr_tick_phase_projectile", "tr_projectile_kill", "tr_projectile_damage", "proj_spread_light"],
     ["vanilla_ai", "ck_obj_field", "ck_find_field", "ck_set_bool", "shift_extra_trail", "shift_ck_array_tail",
      "shift_extra_proj_trail", "link_extra_proj_trail_from_sim", "add_extra_proj_trail_pos",
      "ck_set_bool", "ck_set_i32", "ck_set_u8", "ck_set_f32", "ck_set_vec2",
      "dust_sentinel_mul_scale", "dust_sentinel_mul_vel", "dust_sentinel_set_vel",
      "dust_sentinel_add_vel", "dust_sentinel_no_gravity", "gore_new", "gore_slot_obj",
      "gore_add_vel", "gore_mul_vel", "gore_mul_scale", "dust_dummy_perfect",
      "tr_projectile_dust_dummy_no_gravity", "dust_dummy_scale_velocity",
      "splash_dummy_writes"],
     {"tr_player_hurt_set_pvp": "sim->tgs_hurt_pvp = ",
      "tr_player_hurt_set_death_player": "sim->tgs_hurt_death_player = ",
      "s_trail_pos_only": "sim->tgs_trail_pos_only"}),
    ("src/projectile/ai_style_010.c",
     ["tr_projectile_ai_style_010", "tr_projectile_ai_style_010_kill_visuals",
      "tr_projectile_style10_supported_type"],
     ["ck_obj_field", "ck_find_field", "dust_sentinel_mul_vel", "dust_sentinel_sub_vel"]),
    ("src/projectile/ai_style_161.c",
     ["tr_projectile_ai_style_161", "tr_projectile_style161_supported_type"], []),
    ("src/projectile/projectile_new.c", ["tr_projectile_new", "tr_projectile_new_supported_type"],
     ["ck_obj_field", "resize_trail_array", "apply_trail_cache_length"]),
    ("src/projectile/hostile_hit.c", ["tr_projectile_damage_hostile"], []),
    ("src/projectile/projectile_shell.c",
     ["tr_projectile_damage_hostile_player", "tr_projectile_find_oldest"], [],
     {"tr_player_hurt_set_death_player": "sim->tgs_hurt_death_player = "}),
    ("src/projectile/projectile_tiles.c", ["tr_projectile_tiles_kill_cut", "tr_projectile_tiles_slope"],
     []),
    ("src/projectile/ai_style_016.c", ["tr_projectile_resize"], []),
    ("src/projectile/projectile_switch_tiles.c", ["tr_projectile_switch_tiles"], []),
    # WorldGen.PlaceTile / SquareTileFrame / SpawnFallingBlockProjectile on
    # the env's tile overlay (arena_wg.h tg_wg_t stands in for the worldgen
    # sim; arena_proj.h binds it per call).
    ("src/worldgen/worldgen_tile_core.c",
     ["tr_worldgen_place_tile", "tr_worldgen_square_tile_frame", "tr_worldgen_can_pound_tile"],
     ["tr_worldgen_spawn_falling_block_projectile", "tr_tick_wg_copy_players"],
     {"s_tile_reframe_count": "sim->tick->tgs_tile_reframe_count",
      "re:tr_tick_wg_copy_players\\(": "tg_wg_copy_players(sim, "}, None,
     {"ns": "tgl_wg", "remap": [("tr_worldgen_sim_t", "tg_wg_t", None)]}),
    ("src/worldgen/tile_query.c",
     ["tr_worldgen_in_world_sim", "tr_worldgen_tile_in_array", "tr_worldgen_tile_solid",
      "tr_worldgen_use_block_colors", "tr_worldgen_tbl_frame_important", "tr_worldgen_tbl_brick",
      "tr_worldgen_tbl_merge_dirt", "tr_worldgen_tbl_moss", "tr_worldgen_solid_tile",
      "tr_worldgen_solid_tile2", "tr_worldgen_solid_tile_allow_bottom_slope"], [], {}, None,
     {"ns": "tgl_tq", "remap": [("tr_worldgen_sim_t", "tg_wg_t", None)],
      "export": ["tr_worldgen_in_world_sim", "tr_worldgen_tile_in_array", "tr_worldgen_tile_solid",
                 "tr_worldgen_use_block_colors", "tr_worldgen_tbl_frame_important",
                 "tr_worldgen_tbl_brick", "tr_worldgen_tbl_merge_dirt", "tr_worldgen_tbl_moss",
                 "tr_worldgen_solid_tile", "tr_worldgen_solid_tile2",
                 "tr_worldgen_solid_tile_allow_bottom_slope"]}),
    ("src/worldgen/wall_frame.c",
     ["tr_worldgen_skip_framing_because_of_gen", "tr_worldgen_square_wall_frame"], [], {}, None,
     {"ns": "tgl_wall_frame", "remap": [("tr_worldgen_sim_t", "tg_wg_t", None)]}),
    ("src/player/equips.c", ["tr_player_worldgen_solid_tile", "tr_player_set_item_ref"], []),
    # KillTile(fail, effectOnly)'s dust for WorldGen.SlopeTile (arena_proj.h
    # tr_tick_slope_tile): the breakability check and the dust rolls on the
    # worldgen binding, the per-tile dust on the tick (tick_tile_dust.c).
    ("src/worldgen/pass_015_support.c",
     ["tr_worldgen_kill_tile_dust_rolls", "tr_worldgen_check_tile_breakability"],
     ["tr_worldgen_smash_altar", "tr_worldgen_weapons_rack_te", "tr_worldgen_orb_smash_drops",
      "tr_worldgen_plantera_bulb_spawn", "tr_worldgen_tile_dust"], {}, None,
     {"ns": "tgl_p15", "remap": [("tr_worldgen_sim_t", "tg_wg_t", None)],
      "export": ["tr_worldgen_kill_tile_dust_rolls", "tr_worldgen_check_tile_breakability"]}),
    ("src/tick/tick_tile_dust.c", ["tr_world_make_tile_dust"], []),
    ("src/worldgen/worldgen_tile_rules.c", ["tr_tile_is_stone", "tr_tile_is_ore", "tr_tile_merges"], []),
    ("src/world/tile_fall.c", ["tr_worldgen_spawn_falling_block_projectile"], [],
     {"re:tr_tick_wg_current\\(\\)": "sim->tick"}, None,
     {"ns": "tgl_tile_fall", "remap": [("tr_worldgen_sim_t", "tg_wg_t", None)]}),
    # Item.Prefix (King Slime's Slime Gun drops with prefix -1).
    ("src/item/prefix.c", ["tr_item_prefix"], [], {}, None, {"ns": "tgl_prefix"}),
    # King Slime (NPC aiStyle 15, the arena-ks scenario): AI and FindFrame.
    # Dust, gore, NewNPC and TargetClosest resolve to the slim's own ports
    # (arena_player_full.h); the per-tick slime dust is replaced there
    # (style15_slime_dust writes the dust through the checkpoint tree).
    # The night surface (arena-eoc with natural spawns): SpawnNPC's night
    # table, demon eyes (aiStyle 2) and zombies (aiStyle 3), FindFrame 2 / 3.
    ("src/npc/npc_spawn_tables.c", ["tr_npc_spawn_night_surface"], [], {}, None,
     {"ns": "tgl_spawn_night"}),
    # NPC Collision_DecideFallThroughPlatforms (npc_collision.c), for every
    # covered type.
    ("src/npc/npc_collision.c", ["decide_fall_through"], [], {}, None,
     {"ns": "tgl_npc_fall", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1")]}),
    ("src/npc/ai_style_002.c", ["tr_npc_ai_style_002"], [], {}, None,
     {"ns": "tgl_npc_ai002", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1")]}),
    ("src/npc/ai_style_003.c", ["tr_npc_ai_style_003"], ["vx_chase"],
     {"vx_chase_time": "sim->tgs_vx_chase_time"}, None,
     {"ns": "tgl_npc_ai003", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1")]}),
    ("src/npc/npc_update.c", ["tr_npc_find_frame_style2", "tr_npc_find_frame_style3"],
     ["dust_sentinel_write"], {}, None, {"ns": "tgl_npc_ff23", "export": False}),
    # Eye of Cthulhu (aiStyle 4) and the Servants of Cthulhu (aiStyle 5), the
    # arena-eoc scenario.
    ("src/npc/ai_style_004.c", ["tr_npc_ai_style_004", "tr_npc_find_frame_style4"], [], {}, None,
     {"ns": "tgl_npc_ai004"}),
    ("src/npc/ai_style_005.c", ["tr_npc_ai_style_005"], [], {}, None, {"ns": "tgl_npc_ai005"}),
    ("src/npc/npc_update.c", ["tr_npc_find_frame_style5"], ["dust_sentinel_write"], {}, None,
     {"ns": "tgl_npc_ff5", "export": False}),
    ("src/npc/ai_style_015.c", ["tr_npc_ai_style_015", "tr_npc_find_frame_style15"],
     ["style15_slime_dust", "ck_obj_field", "can_hit_line_centers", "fill_cq"], {}, None,
     {"ns": "tgl_npc_ai015"}),
    # Shared projectile helpers the npc-combat lane moved into their own
    # files (statelog 9112e416): Main.hslToRgb and FindTargetWithLineOfSight.
    ("src/projectile/ai_style_001.c", ["tr_projectile_hsl_to_rgb"], [], {}, None,
     {"ns": "tgl_proj_hsl"}),
    ("src/projectile/ai_style_171.c", ["tr_projectile_find_target_los"], [], {}, None,
     {"ns": "tgl_proj_los"}),
    # NPC.CheckActive (despawn.c), replacing the slim's hand port: the
    # DoesntDespawnToInactivity types, the worm and boss-segment arms and
    # CheckActive_WormSegments (the Eater of Worlds). The town-NPC slot count
    # and the ladybug luck are not arena paths.
    ("src/npc/despawn.c", ["tr_npc_check_active"],
     ["add_into_players_town_npc_slots", "lady_bug_luck"], {}, None,
     {"ns": "tgl_despawn", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1")]}),
    # Step 4, the Eater of Worlds: AI_006 (worm segments) and AI_009 (Vile
    # Spit), with FindFrame 6 (npc_update.c) and 9.
    # worm_die / worm_retype touch the full NPC record (HitEffect, checkDead,
    # SetDefaults keeping the sparse interaction and immune arrays): slim
    # versions in arena_player_full.h.
    ("src/npc/ai_style_006.c", ["tr_npc_ai_style_006"], ["worm_die", "worm_retype", "copy_interactions"], {}, None,
     {"ns": "tgl_npc_ai006", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1"), ("TR_TICK_CS_MAX_NPCS", "200", "200")]}),
    ("src/npc/ai_style_009.c", ["tr_npc_ai_style_009", "tr_npc_find_frame_style9"], [], {}, None,
     {"ns": "tgl_npc_ai009", "players_ext": True,
      "remap": [("TR_TICK_SIM_PLAYER_CAP", "256", "1")]}),
    ("src/npc/npc_update.c", ["tr_npc_find_frame_style6"], ["dust_sentinel_write"], {}, None,
     {"ns": "tgl_npc_ff6", "export": False}),
    # Dawn (step 3): Main.UpdateTime_StartDay and its invasion rolls. The
    # checkpoint-only list clear (Main.anglerWhoFinishedToday) reads
    # world_field, which the slim answers with NULL (no tree).
    ("src/world/time_events.c", ["tr_tick_time_start_day"], ["world_field", "set_celebrating"], {},
     None, {"ns": "tgl_start_day"}),
    ("src/world/invasion_start.c", ["tr_tick_update_time_start_day_invasions"],
     ["tr_tick_start_invasion"], {}, None, {"ns": "tgl_start_day_inv"}),
    ("src/player/player_update_full.c", ["tr_player_update_full_tail"],
     ["step_conveyor_belt", "conveyor_list", "update_touching_and_bounce", "aabb_line2",
      "make_floor_dust", "g_cja_len", "g_cja_items", "movement_cache_copy_from",
      "movement_cache_paste_into", "quick_grapple", "update_blacklist_for_grappling",
      "s_bl_items", "grapple_blacklist", "torch_attack", "relight_torches", "yoraiz0r_eye"]),
]


def undesignate(text):
    """C99 `[i] = v` array initializers (C++ has none) as a positional list."""
    brace = text.find("{")
    inner = text[brace + 1:text.rfind("}")]
    pairs = re.findall(r"\[\s*(\d+)\s*\]\s*=\s*([^,\s}]+)", inner)
    if not pairs or re.sub(r"\[\s*\d+\s*\]\s*=\s*[^,\s}]+|[\s,]", "", inner):
        return text
    vals = {int(i): v for i, v in pairs}
    body = ", ".join(vals.get(i, "0") for i in range(max(vals) + 1))
    return text[:brace + 1] + body + text[text.rfind("}"):]


def sim_lift(path, roots, skip, statics=None, opts=None):
    statics = statics or {}
    opts = opts or {}
    full = os.path.join(HS, path)
    src = strip_comments(expand_includes(full))
    raw_items = top_items(src)
    items = []
    k = 0
    while k < len(raw_items):
        kind, name, text = raw_items[k]
        # top_items splits `typedef struct {...} name;` after the brace.
        if (kind == "data" and re.match(r"\s*typedef\b", text) and not text.rstrip().endswith(";")
                and k + 1 < len(raw_items) and raw_items[k + 1][0] == "decl"):
            items.append(("data", None, text + " " + raw_items[k + 1][2]))
            k += 2
            continue
        items.append((kind, name, text))
        k += 1
    by_name = {}
    types = []
    macros = {}
    for kind, name, text in items:
        if kind == "fn" and name:
            by_name[name] = ("fn", text)
        elif kind == "data" and name and "=" in text.split("{")[0] and name not in (statics or {}):
            by_name[name] = ("data", text)
        elif kind in ("data", "decl") and re.match(r"\s*(typedef|enum|struct)\b", text):
            types.append(text)
        if kind == "pp":
            m = re.match(r"#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)", text)
            if m:
                macros[m.group(1)] = text
    seen = []
    todo = list(roots)
    while todo:
        nm = todo.pop()
        if nm in seen or nm not in by_name or nm in skip:
            continue
        seen.append(nm)
        for ident in dict.fromkeys(IDENT.findall(by_name[nm][1])):
            if ident in by_name and ident not in seen and ident not in skip:
                todo.append(ident)
    order = [name for kind, name, _ in items if name in seen and name in by_name]
    tables = [nm for nm in order if by_name[nm][0] == "data"]
    ns = opts.get("ns") or "tgl_" + re.sub(r"[^a-z0-9]", "_", os.path.splitext(os.path.basename(path))[0])
    used_macros = []
    for nm in order:
        for ident in dict.fromkeys(IDENT.findall(by_name[nm][1])):
            if ident in macros and ident not in used_macros:
                used_macros.append(ident)
    head = ["/* ---- %s (namespace %s) ---- */" % (path, ns)]
    # Public functions (non-static in hellstone) are TG_LIFT_PUB: static in
    # the single-unit builds, external in -rdc builds (TG_RDC), where each
    # lift's bodies are their own translation unit (gen_lift/NS.inc) and
    # only the public prototypes are shared. Private prototypes travel with
    # the bodies.
    public = set(nm for nm in order if by_name[nm][0] == "fn"
                 and (nm in roots or not re.match(r"\s*static\b", by_name[nm][1])))
    protos = ["namespace %s {" % ns]
    protos += types
    private_protos = ["namespace %s {" % ns]
    for nm in order:
        if by_name[nm][0] == "fn":
            t = by_name[nm][1]
            h = re.sub(r"^\s*static\s+", "", t[:t.find("{")].strip())
            h = re.sub(r"__attribute__\s*\(\(\s*weak\s*\)\)\s*", "", h)
            if nm in public:
                protos.append("TG_HD TG_LIFT_PUB %s;" % h)
            else:
                private_protos.append("TG_HD static %s;" % h)
    protos.append("}")
    private_protos.append("}")
    # Export every non-static function (the file's public API) so lifted
    # files call each other like the hellstone objects link.
    exp = opts.get("export", True)
    if exp:
        protos += ["using %s::%s;" % (ns, nm) for nm in order
                   if by_name[nm][0] == "fn" and not re.match(r"\s*static\b", by_name[nm][1])
                   and (exp is True or nm in exp)]
    # The file's macros are defined around its bodies only, so a macro name
    # (light.c's MW) cannot reach another file's text.
    body = ["#ifndef %s\n%s\n#define TGL_UNDEF_%s\n#endif"
            % (m, tile_rw(re.sub(r"\bsim->ck->world\b", "sim->tiles.world", macros[m])), m)
            for m in used_macros]
    body.extend(private_protos)
    body.append("namespace %s {" % ns)
    for nm in order:
        kind, text = by_name[nm]
        if kind == "data":
            text = undesignate(text)
            dev = re.sub(r"\b%s\b" % nm, nm + "_d", text, count=1)
            dev = re.sub(r"^\s*static\s+", "", dev)
            body.append(text)
            body.append("#ifdef __CUDACC__\n__device__ static " + dev + "\n#endif")
            continue
        start = src.find(text)
        t = text
        out = []
        pos = 0
        for m in re.finditer(r"\btr_tick_sim_fail\(", t):
            line = src.count("\n", 0, start + m.start()) + 1
            out.append(t[pos:m.start()])
            out.append("TG_SIM_FAIL(%d, " % line)
            pos = m.end()
        out.append(t[pos:])
        t = "".join(out)
        for tb in tables:
            t = re.sub(r"\b%s\b" % tb, "TG_T(%s)" % tb, t)
        for k, v in statics.items():
            if k.startswith("re:"):
                t = re.sub(k[3:], v, t)
            else:
                t = re.sub(r"\b%s\b" % k, v, t)
        # Diagnostics to stderr and weak linkage have no device / namespace
        # versions.
        t = re.sub(r"fprintf\s*\(\s*stderr[^;]*;", "(void)0;", t)
        t = re.sub(r"fflush\s*\(\s*stderr\s*\)\s*;", "(void)0;", t)
        t = re.sub(r"__attribute__\s*\(\(\s*weak\s*\)\)", "", t)
        # libc string calls have no device versions: arena_player_full.h
        # provides tg_strcmp / tg_strlen / tg_memcmp.
        t = re.sub(r"\b(strcmp|strlen|memcmp|strncmp)\(", r"tg_\1(", t)
        brace = t.find("{")
        t = t[:brace] + re.sub(r"(\n\s*)static\s+const\b", r"\1const", t[brace:])
        t = re.sub(r"^\s*static\s+", "", t)
        t = re.sub(r"\bsim->ck->world\b", "sim->tiles.world", t)
        if opts.get("players_ext"):
            # Main.player[i] for any slot: the slim keeps player 0; slots
            # 1-255 read the shared player_ext record (tg_player_ref).
            t = re.sub(r"\bsim->players\[([^\[\]]+)\]", r"(*tg_player_ref(sim, \1))", t)
        body.append(("TG_HD TG_LIFT_PUB TG_LIFT_ATTR " if nm in public else "TG_HD static TG_LIFT_ATTR ")
                    + tile_rw(t))
    body.append("}")
    for m in used_macros:
        body.append("#ifdef TGL_UNDEF_%s\n#undef %s\n#undef TGL_UNDEF_%s\n#endif" % (m, m, m))
    # Type remaps for this lift only (the tick type macros of
    # arena_player_full.h point elsewhere around its text).
    pre = "".join("#undef %s\n#define %s %s\n" % (a, a, b) for a, b, _ in opts.get("remap", []))
    post = "".join("#undef %s\n" % a + ("#define %s %s\n" % (a, c) if c else "")
                   for a, _, c in opts.get("remap", []))
    return ("\n\n".join(head), pre + "\n".join(protos) + "\n" + post,
            pre + "\n\n".join(body) + "\n" + post, ns)


# Fail-closed stubs for functions the lifted text calls but the arena does
# not lift: (name pattern, body). Prototypes come from the hellstone
# headers; `FAIL` records the unported site 990100 + the style number.
STUB_RULES = [
    (r"tr_projectile_style(\d+)_supported_type", "return 0;"),
    (r"tr_player_fishing_bobber_kill", "FAIL:51702"),
    (r"tr_projectile_kill_explode_tiles", "FAIL:57000"),
    # WorldGen tile edits not lifted yet (tick_worldgen.c).
    # Mounts and minecarts: the arena player never mounts.
    (r"tr_mount_(set|hover)", "FAIL:990210"),
    (r"tr_projectile_spawn_princess_weapon", "FAIL:990220"),
    (r"tr_projectile_try_placing_portal", "FAIL:990222"),
    (r"tr_projectile_kill_601", "FAIL:990223"),
    (r"tr_wiring_mass_wire_operation", "FAIL:990224"),
    (r"tr_npc_spawn_faelings", "FAIL:14384"),
    (r"tr_mount_use_drill", "FAIL:990226"),
    (r"tr_minecart_spawn_fart_cloud", "FAIL:990227"),
    # NPC paths outside the night-surface types (fail closed).
    (r"tr_npc_find_frame_(style2_extra|critter|town_like)", "FAIL:990236"),
    (r"tr_npc_transform", "FAIL:990237"),
    (r"tr_npc_attempt_teleport_spot", "FAIL:990238"),
    (r"tr_collision_solid_tiles", "FAIL:990239"),
    # Zombies at a door: KillTile(fail) bashing, OpenDoor, tall gates.
    (r"tr_tick_kill_tile_fail", "FAIL:990240"),
    # StartDay: an invasion start (goblins after a shadow orb, pirates in
    # hardmode) and a party (BirthdayParty with 5 town NPCs) fail closed.
    (r"tr_tick_start_invasion", "FAIL:56777"),
    # statelog ca282f02 (player lane): ghost player (Player.Ghost) and the
    # chest gas trap; the arena player is never a ghost and opens no chest.
    (r"tr_player_ghost", "FAIL:990242"),
    # AI_006 / AI_009 arms outside the Eater of Worlds and Vile Spit: the
    # Stardust worm mark, the instant-kill strike of other style-9 types.
    (r"tr_npc_stardust_mark", "FAIL:990244"),
    # statelog 7a41d3b2 (projectile, player, worldgen lanes): liquid-placing
    # and tile-converting projectiles, food platters, crystal darts, NPC buffs
    # from projectiles, the football's hurt drop; none on the arena loadout.
    (r"tr_world_square_tile_frame|tr_tick_square_tile_frame_reset|tr_liquid_add_water", "FAIL:990246"),
    (r"tr_tick_worldgen_convert", "FAIL:990247"),
    (r"tr_tick_te_food_platter_item", "FAIL:990248"),
    (r"tr_projectile_crystal_dart_retarget", "FAIL:990249"),
    (r"tr_npc_add_buff", "FAIL:990250"),
    (r"tr_item_set_defaults", "FAIL:990251"),
    (r"add_into_players_town_npc_slots", "FAIL:59234"),
    (r"lady_bug_luck", "FAIL:59263"),
    (r"tr_npc_strike_npc_hit", "FAIL:990245"),
    # statelog 491b4943: Main.CoinRevenge's enemy cache when an NPC carrying
    # picked-up coins despawns (coin_revenge.c); no arena NPC holds coins.
    (r"tr_world_revenge_cache_enemy", "FAIL:990253"),
    # RevengeManager.CheckRespawns: its markers live in the checkpoint tree.
    # Nothing to respawn is a no-op; any marker fails closed.
    (r"tr_world_revenge_check_respawns", "return sim->tgs_revenge_pending ? tg_sim_fail_at(sim, 990255u) : TG_OK;"),
    (r"tr_player_gas_trap_check", "FAIL:990243"),
    (r"set_celebrating", "FAIL:283"),
    (r"tr_world_(open_door|shift_tall_gate)", "FAIL:990241"),
    (r"tr_player_item_cut_tiles", "FAIL:990234"),
    (r"tr_player_mow_grass_tile", "FAIL:990235"),
    (r"tr_projectile_scarab_explode", "FAIL:990228"),
    (r"tr_projectile_scarab_dig_snap8", "FAILV:990229"),
    (r"tr_projectile_spear_extension_hitbox", "FAIL:990233"),
    (r"tr_projectile_hsl_full_sat_half_lum", "FAIL:990221"),
    (r"tr_minecart_(wheel_sparks|track_rotation|track_collision|on_track|get_on_track)", "FAIL:990211"),
    # WorldGen paths a placed block's framing can reach that the arena does
    # not port (KillTile and its drops, multi-tile checks, plants, trees).
    (r"tr_worldgen_(kill_tile|check_3x2|check_bamboo|check_cat_tail|check_lily_pad|check_palm_tree"
     r"|check_tree_with_settings|check_underwater_plant|drop_door_item|minecart_frame_track"
     r"|minecart_place_track|new_item_stack|orb_smash_drops|place_bamboo|place_cat_tail"
     r"|place_lily_pad|place_underwater_plant|place_jungle_plant|plantera_bulb_spawn|pot_break|sign_broken"
     r"|tile_break_item|wall_multitile_drop|add_water|weapons_rack_te|tile_break_projectile"
     r"|smash_altar|food_platter_te|te_kill)", "WG_FAIL"),
    (r"tr_projectile_style(\d+)_\w+", "FAIL"),
    (r"tr_projectile_ai_style_(\d+)(?:_\w+)?", "FAIL"),
]
STUB_HEADERS = ["include/terraria/projectile/projectile.h",
                "include/terraria/projectile/projectile_ai.h",
                "include/terraria/projectile/explosion.h",
                "include/terraria/player/fishing.h", "include/terraria/player/player.h",
                "include/terraria/tick_worldgen.h", "include/terraria/world/coin_revenge.h"] + sorted(
    os.path.relpath(os.path.join(dp, f), HS) for dp, _, fs in os.walk(os.path.join(HS, "include/terraria"))
    for f in fs if f.startswith("worldgen") and f.endswith(".h"))


_PROTO_IDX = {}
_SRC_IDX = []


def proto_index(text, end):
    """name -> match of the first `RET name(PARAMS)` followed by END in text.

    One pass per text instead of one regex search per stub name (the
    per-name search was most of the generator's run time)."""
    key = (id(text), end)
    if key not in _PROTO_IDX:
        idx = {}
        pat = re.compile(r"(?:^|\n)\s*([A-Za-z_][\w \t*]*?)\b(\w+)\s*\(([^;{]*)\)\s*" + re.escape(end))
        pos = 0
        while True:
            m = pat.search(text, pos)
            if not m:
                break
            idx.setdefault(m.group(2), _Head(m.group(1), m.group(3)))
            # resume just past this name so overlapping heads are still seen
            pos = m.start(2) + 1
        _PROTO_IDX[key] = (text, idx)
    return _PROTO_IDX[key][1]


class _Head:
    """The two groups the stub writer reads (return type, parameters)."""

    def __init__(self, ret, params):
        self._g = (None, ret, params)

    def group(self, i):
        return self._g[i]


def src_def_index():
    """name -> head of its first definition in hellstone/src (walk order)."""
    if not _SRC_IDX:
        idx = {}
        for dp, _, fs in os.walk(os.path.join(HS, "src")):
            for f in fs:
                if f.endswith(".c"):
                    txt = strip_comments(open(os.path.join(dp, f)).read())
                    txt = re.sub(r"__attribute__\s*\(\(\s*weak\s*\)\)", "", txt)
                    for k, v in proto_index(txt, "{").items():
                        idx.setdefault(k, v)
        _SRC_IDX.append(idx)
    return _SRC_IDX[0]


def stubs(bodies, protos):
    lifted = set(re.findall(r"TG_HD (?:static|TG_LIFT_PUB) [^;(]*?\b(\w+)\s*\(",
                            "\n".join(protos + bodies)))
    called = set(re.findall(r"\b([a-z_][a-z0-9_]*)\s*\(", "\n".join(bodies)))
    hdr = "\n".join(strip_comments(open(os.path.join(HS, h)).read()) for h in STUB_HEADERS)
    out = []
    for name in sorted(called - lifted):
        for pat, body in STUB_RULES:
            m = re.fullmatch(pat, name)
            if not m:
                continue
            pm = proto_index(hdr, ";").get(name)
            if not pm:
                # No header prototype: the definition's head in the sources.
                pm = src_def_index().get(name)
            if not pm:
                raise SystemExit("stub %s: no prototype in %s" % (name, STUB_HEADERS))
            ret = re.sub(r"\bstatic\s+", "", pm.group(1)).strip()
            params = " ".join(pm.group(2).split())
            names = [re.findall(r"(\w+)\s*$", q.strip())[0] for q in params.split(",")
                     if q.strip() and q.strip() != "void"]
            voids = "".join("(void)%s; " % n for n in names)
            if body == "WG_FAIL":
                params = params.replace("tr_worldgen_sim_t", "tg_wg_t")
                text = voids + ("" if ret == "void" else "return TR_WG_ERR_UNIMPLEMENTED;")
            elif body.startswith("FAILV:"):
                # a void function that records the unported site
                text = voids + "(void)tg_sim_fail_at(sim, %du);" % int(body[6:])
            elif body.startswith("FAIL"):
                site = int(body[5:]) if body.startswith("FAIL:") else 990100 + int(m.group(1))
                if ret == "void":
                    text = voids
                else:
                    text = voids + ("return tg_sim_fail_at(sim, %du);" % site
                                    if "sim" in names else "return TG_ERR_UNPORTED;")
            else:
                text = voids + body
            out.append("TG_HD static %s %s(%s) { %s }" % (ret, name, params, text))
            break
    return "/* Fail-closed stubs (gen_device.py STUB_RULES). */\n" + "\n".join(out)


# Shared pure helpers: the static inline functions of the hellstone headers
# (rotate.h, numeric.h, ...) that lifted text calls are included as-is (with
# TG_HD) unless the slim's hand-written headers already define the name.
# tick_sim.h and the worldgen headers hold full-sim or worldgen state helpers
# and are never taken.
HEADER_LIFT_SKIP = ("tick_sim.h",)


def header_inlines():
    idx = {}
    root = os.path.join(HS, "include/terraria")
    for dp, _, fs in sorted(os.walk(root)):
        for f in sorted(fs):
            if not f.endswith(".h") or f.startswith("worldgen") or f in HEADER_LIFT_SKIP:
                continue
            rel = os.path.relpath(os.path.join(dp, f), HS)
            src = strip_comments(open(os.path.join(dp, f)).read())
            for pos, (kind, name, text) in enumerate(top_items(src)):
                if kind == "fn" and name and re.match(r"\s*static\s+inline\b", text):
                    idx.setdefault(name, (rel, pos, text))
    return idx


def slim_defined():
    names = set()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("arena_") and f.endswith((".h", ".cpp", ".cu")):
            txt = strip_comments(open(os.path.join(HERE, f)).read())
            names.update(re.findall(r"\b([A-Za-z_]\w*)\s*\([^;{}()]*(?:\([^()]*\)[^;{}()]*)*\)\s*\{", txt))
            names.update(re.findall(r"#\s*define\s+([A-Za-z_]\w*)", txt))
    return names


def header_lift(bodies, protos):
    lifted = set(re.findall(r"TG_HD (?:static|TG_LIFT_PUB) [^;(]*?\b(\w+)\s*\(",
                            "\n".join(protos + bodies)))
    have = slim_defined() | lifted
    idx = header_inlines()
    take = {}
    todo = set(re.findall(r"\b([a-z_][a-z0-9_]*)\s*\(", "\n".join(bodies)))
    while todo:
        nm = todo.pop()
        if nm in take or nm in have or nm not in idx:
            continue
        take[nm] = idx[nm]
        todo |= set(re.findall(r"\b([a-z_][a-z0-9_]*)\s*\(", idx[nm][2]))
    out = ["/* Shared inline helpers from the hellstone headers (gen_device.py header_lift). */"]
    for nm, (rel, pos, text) in sorted(take.items(), key=lambda kv: (kv[1][0], kv[1][1])):
        out.append("/* %s */\nTG_HD %s" % (rel, text.strip()))
    return "\n".join(out)


def main():
    parts = ["/* Generated by gen_device.py from hellstone sources. Do not hand-edit. */"]
    for entry in DEVICE_ROOTS:
        parts.append(lift(*entry))
    write_if_changed(os.path.join(HERE, "arena_dev_gen.inc"), "\n\n".join(parts) + "\n")
    heads, protos, bodies, units = [], [], [], []
    for entry in SIM_LIFT:
        h, pr, b, ns = sim_lift(*entry[:4], opts=entry[5] if len(entry) > 5 else None)
        guard = entry[4] if len(entry) > 4 else None
        if guard:
            h, pr, b = ["#ifdef %s\n%s\n#endif" % (guard, x) for x in (h, pr, b)]
        heads.append(h)
        protos.append(pr)
        bodies.append(b)
        units.append((ns, b))
    # -rdc builds: one unit per lift (gen_lift/NS.inc), and the list.
    ldir = os.path.join(HERE, "gen_lift")
    os.makedirs(ldir, exist_ok=True)
    for ns, b in units:
        path = os.path.join(ldir, ns + ".inc")
        text = "/* Generated by gen_device.py. Do not hand-edit. */\n" + b + "\n"
        if not os.path.exists(path) or open(path).read() != text:
            open(path, "w").write(text)
    open(os.path.join(ldir, "units.txt"), "w").write("\n".join(ns for ns, _ in units) + "\n")
    write_if_changed(os.path.join(HERE, "arena_player_gen.inc"),
        "/* Generated by gen_device.py (SIM_LIFT) from hellstone sources. Do not hand-edit. */\n"
        + "\n\n".join(heads) + "\n\n" + "\n\n".join(protos) + "\n\n"
        + header_lift(bodies, protos) + "\n\n"
        + stubs(bodies, protos + [header_lift(bodies, protos)]) + "\n\n#include \"arena_proj.h\"\n\n#ifndef TG_RDC\n"
        + "\n\n".join(bodies) + "\n#endif\n")
    print("arena_dev_gen.inc, arena_player_gen.inc written")


if __name__ == "__main__":
    main()
