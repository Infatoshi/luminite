#include "terraria/worldgen_driver.h"

#include "terraria/worldgen_dirt_wall_backgrounds.h"
#include "terraria/worldgen_dirt_rock_wall.h"
#include "terraria/worldgen_clean_up_dirt.h"
#include "terraria/worldgen_dunes.h"
#include "terraria/worldgen_mount_caves.h"
#include "terraria/worldgen_muds_walls.h"
#include "terraria/worldgen_ocean_sand.h"
#include "terraria/worldgen_reset.h"
#include "terraria/worldgen_sand_patches.h"
#include "terraria/worldgen_terrain.h"
#include "terraria/worldgen_tunnels.h"
#include "terraria/worldgen_wood_tree_walls.h"
#include "terraria/worldgen_pass_092_mushrooms.h"
#include "terraria/worldgen_pass_008_rocks_in_dirt.h"
#include "terraria/worldgen_pass_009_dirt_in_rocks.h"
#include "terraria/worldgen_pass_010_clay.h"
#include "terraria/worldgen_pass_011_small_holes.h"
#include "terraria/worldgen_pass_012_dirt_layer_caves.h"
#include "terraria/worldgen_pass_013_rock_layer_caves.h"
#include "terraria/worldgen_pass_014_surface_caves.h"
#include "terraria/worldgen_pass_015_wavy_caves.h"
#include "terraria/worldgen_pass_016_generate_ice_biome.h"
#include "terraria/worldgen_pass_017_grass.h"
#include "terraria/worldgen_pass_018_jungle.h"
#include "terraria/worldgen_pass_019_mud_caves_grass.h"
#include "terraria/worldgen_pass_020_full_desert.h"
#include "terraria/worldgen_pass_021_floating_islands.h"
#include "terraria/worldgen_pass_022_mushroom_patches.h"
#include "terraria/worldgen_pass_023_marble.h"
#include "terraria/worldgen_pass_024_granite.h"
#include "terraria/worldgen_pass_025_dirt_to_mud.h"
#include "terraria/worldgen_pass_026_silt.h"
#include "terraria/worldgen_pass_027_shinies.h"
#include "terraria/worldgen_pass_028_webs.h"
#include "terraria/worldgen_pass_029_underworld.h"
#include "terraria/worldgen_pass_030_corruption.h"
#include "terraria/worldgen_pass_031_lakes.h"
#include "terraria/worldgen_pass_032_dungeon.h"
#include "terraria/worldgen_pass_033_slush.h"
#include "terraria/worldgen_pass_034_mountain_caves.h"
#include "terraria/worldgen_pass_035_beaches.h"
#include "terraria/worldgen_pass_036_gems.h"
#include "terraria/worldgen_pass_037_gravitating_sand.h"
#include "terraria/worldgen_pass_038_ocean_caves.h"
#include "terraria/worldgen_pass_039_shimmer.h"
#include "terraria/worldgen_pass_041_pyramids.h"
#include "terraria/worldgen_pass_043_living_trees.h"
#include "terraria/worldgen_pass_045_altars.h"
#include "terraria/worldgen_pass_046_wet_jungle.h"
#include "terraria/worldgen_pass_047_jungle_temple.h"
#include "terraria/worldgen_pass_048_hives.h"
#include "terraria/worldgen_pass_049_jungle_chests.h"
#include "terraria/worldgen_pass_050_settle_liquids.h"
#include "terraria/worldgen_pass_051_remove_water_from_sand.h"
#include "terraria/worldgen_pass_054_smooth_world.h"
#include "terraria/worldgen_pass_055_waterfalls.h"
#include "terraria/worldgen_pass_057_wall_variety.h"
#include "terraria/worldgen_pass_056_ice.h"
#include "terraria/worldgen_pass_060_buried_chests.h"
#include "terraria/worldgen_pass_052_oasis.h"
#include "terraria/worldgen_pass_053_shell_piles.h"
#include "terraria/worldgen_pass_063_water_chests.h"
#include "terraria/worldgen_pass_064_spider_caves.h"
#include "terraria/worldgen_pass_066_moss.h"
#include "terraria/worldgen_pass_071_quick_cleanup.h"
#include "terraria/worldgen_pass_072_pots.h"
#include "terraria/worldgen_pass_073_hellforge.h"
#include "terraria/worldgen_pass_074_spreading_grass.h"
#include "terraria/worldgen_pass_075_surface_ore_and_stone.h"
#include "terraria/worldgen_pass_076_place_fallen_log.h"
#include "terraria/worldgen_pass_077_traps.h"
#include "terraria/worldgen_pass_078_piles.h"
#include "terraria/worldgen_pass_079_spawn_point.h"
#include "terraria/worldgen_pass_082_sunflowers.h"
#include "terraria/worldgen_pass_085_dye_plants.h"
#include "terraria/worldgen_pass_086_webs_and_honey.h"
#include "terraria/worldgen_pass_087_weeds.h"
#include "terraria/worldgen_pass_088_glowing_mushrooms.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_pass_090_vines.h"
#include "terraria/worldgen_pass_091_flowers.h"
#include "terraria/worldgen_pass_094_random_gems.h"
#include "terraria/worldgen_pass_095_moss_grass.h"
#include "terraria/worldgen_pass_098_settle_liquids_again.h"
#include "terraria/worldgen_pass_100_tile_cleanup.h"
#include "terraria/worldgen_pass_101_lihzahrd_altars.h"
#include "terraria/worldgen_pass_102_micro_biomes.h"
#include "terraria/worldgen_pass_103_water_plants.h"
#include "terraria/worldgen_pass_104_stalac.h"
#include "terraria/worldgen_pass_105_remove_broken_traps.h"
#include "terraria/worldgen_pass_106_final_cleanup.h"
#include "terraria/worldgen_pass_059_statues.h"
#include "terraria/worldgen_pass_058_life_crystals.h"
#include "terraria/worldgen_pass_061_surface_chests.h"
#include "terraria/worldgen_pass_062_jungle_chests_placement.h"
#include "terraria/worldgen_pass_065_gem_caves.h"
#include "terraria/worldgen_pass_067_temple.h"
#include "terraria/worldgen_pass_068_cave_walls.h"
#include "terraria/worldgen_pass_069_jungle_trees.h"
#include "terraria/worldgen_pass_070_floating_island_houses.h"
#include "terraria/worldgen_pass_080_grass_wall.h"
#include "terraria/worldgen_pass_081_guide.h"
#include "terraria/worldgen_pass_083_planting_trees.h"
#include "terraria/worldgen_pass_084_herbs.h"
#include "terraria/worldgen_pass_093_gems_in_ice_biome.h"
#include "terraria/worldgen_pass_097_larva.h"
#include "terraria/worldgen_pass_099_cactus_palm_coral.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int stub_unimplemented(tr_worldgen_sim_t *sim)
{
    (void)sim;
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int pass_024_granite(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_pass_024_granite(sim, sim->granite);
}

static int pass_029_underworld(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_pass_029_underworld(sim, sim->chests);
}

static int pass_031_lakes(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_pass_031_lakes(sim, sim->lakes);
}

static int pass_032_dungeon(tr_worldgen_sim_t *sim)
{
    if (sim == NULL || sim->dungeon == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_pass_032_dungeon(sim, sim->dungeon);
}

static int pass_047_jungle_temple(tr_worldgen_sim_t *sim)
{
    tr_worldgen_temple_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_047_jungle_temple(sim, &ws);
}

static int pass_048_hives(tr_worldgen_sim_t *sim)
{
    tr_worldgen_hive_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_048_hives(sim, &ws);
}

static int pass_065_gem_caves(tr_worldgen_sim_t *sim)
{
    tr_worldgen_gem_caves_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_065_gem_caves(sim, &ws);
}

static _Thread_local tr_worldgen_oasis_workspace_t s_oasis_ws;

static int pass_052_oasis(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&s_oasis_ws, 0, sizeof(s_oasis_ws));
    return tr_worldgen_pass_052_oasis(sim, &s_oasis_ws);
}

static int pass_099_cactus_palm_coral(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->has_checkpoint)
        memset(&s_oasis_ws, 0, sizeof(s_oasis_ws));
    return tr_worldgen_pass_099_cactus_palm_coral(sim, &s_oasis_ws);
}

static int pass_043_living_trees(tr_worldgen_sim_t *sim)
{
    tr_worldgen_living_tree_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_043_living_trees(sim, &ws);
}

static int pass_064_spider_caves(tr_worldgen_sim_t *sim)
{
    tr_worldgen_spider_caves_workspace_t *ws;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    ws = (tr_worldgen_spider_caves_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_pass_064_spider_caves(sim, ws);
    free(ws);
    return rc;
}

static int pass_102_micro_biomes(tr_worldgen_sim_t *sim)
{
    tr_worldgen_pass_102_workspace_t *ws;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    ws = (tr_worldgen_pass_102_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_pass_102_micro_biomes(sim, ws);
    free(ws);
    return rc;
}

static int pass_066_moss(tr_worldgen_sim_t *sim)
{
    tr_worldgen_moss_workspace_t *ws;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    ws = (tr_worldgen_moss_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_pass_066_moss(sim, ws);
    free(ws);
    return rc;
}

static int pass_068_cave_walls(tr_worldgen_sim_t *sim)
{
    tr_worldgen_cave_walls_workspace_t *ws;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    ws = (tr_worldgen_cave_walls_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_pass_068_cave_walls(sim, ws);
    free(ws);
    return rc;
}

static int pass_080_grass_wall(tr_worldgen_sim_t *sim)
{
    tr_worldgen_grass_wall_workspace_t *ws;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    ws = (tr_worldgen_grass_wall_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_pass_080_grass_wall(sim, ws);
    free(ws);
    return rc;
}

static int pass_049_jungle_chests(tr_worldgen_sim_t *sim)
{
    tr_worldgen_jungle_chests_workspace_t ws;
    int32_t i;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    for (i = 0; i < sim->num_j_chests && i < TR_WG_JCHEST_CAP; i++) {
        ws.j_chest_x[i] = sim->j_chest_x[i];
        ws.j_chest_y[i] = sim->j_chest_y[i];
    }
    return tr_worldgen_pass_049_jungle_chests(sim, &ws);
}

static void fill_pass_ctx(tr_worldgen_sim_t *sim, tr_wg_pass_ctx_t *ctx,
                          tr_structure_sink_t *sink)
{
    memset(ctx, 0, sizeof(*ctx));
    tr_wg_pass_ctx_set_vanilla_pilot_config(ctx);
    ctx->world = sim->world;
    ctx->gen_rand = &sim->gen_rand;
    ctx->main_rand = &sim->main_rand;
    ctx->flags = 0;
    if (sim->identity.remix)
        ctx->flags |= TR_WG_FLAG_REMIX;
    if (sim->identity.drunk)
        ctx->flags |= TR_WG_FLAG_DRUNK;
    if (sim->identity.for_the_worthy)
        ctx->flags |= TR_WG_FLAG_GET_GOOD;
    ctx->left_beach_end = sim->left_beach_end;
    ctx->right_beach_start = sim->right_beach_start;
    ctx->jungle_origin_x = sim->jungle_origin_x;
    ctx->snow_origin_left = sim->snow_origin_left;
    ctx->snow_origin_right = sim->snow_origin_right;
    ctx->main_world_surface = sim->main_world_surface;
    ctx->main_rock_layer = sim->main_rock_layer;
    ctx->num_pyr = sim->num_pyr;
    ctx->pyr_capacity = sim->pyr_cap;
    ctx->pyr_length = sim->pyr_len;
    ctx->pyr_x = sim->pyr_x;
    ctx->pyr_y = sim->pyr_y;
    ctx->gen_world_surface = sim->gen_world_surface;
    ctx->gen_world_surface_low = sim->gen_world_surface_low;
    ctx->gen_world_surface_high = sim->gen_world_surface_high;
    ctx->gen_rock_layer = sim->gen_rock_layer;
    ctx->gen_rock_layer_low = sim->gen_rock_layer_low;
    ctx->gen_rock_layer_high = sim->gen_rock_layer_high;
    ctx->water_line = sim->water_line;
    ctx->lava_line = sim->lava_line;
    if (sink != NULL) {
        sink->add_structure = NULL;
        sink->user = sim;
        ctx->structures = sink;
    }
}

static void harvest_pass_ctx(tr_worldgen_sim_t *sim, const tr_wg_pass_ctx_t *ctx)
{
    sim->main_world_surface = ctx->main_world_surface;
    sim->main_rock_layer = ctx->main_rock_layer;
    sim->gen_world_surface = ctx->gen_world_surface;
    sim->gen_world_surface_low = ctx->gen_world_surface_low;
    sim->gen_world_surface_high = ctx->gen_world_surface_high;
    sim->gen_rock_layer = ctx->gen_rock_layer;
    sim->gen_rock_layer_low = ctx->gen_rock_layer_low;
    sim->gen_rock_layer_high = ctx->gen_rock_layer_high;
    sim->water_line = ctx->water_line;
    sim->lava_line = ctx->lava_line;
    sim->num_pyr = ctx->num_pyr;
    sim->pyr_len = ctx->pyr_length;
}

static void sim_add_structure(tr_structure_sink_t *sink, tr_rect_i32_t area, int32_t padding)
{
    tr_worldgen_sim_t *sim = (tr_worldgen_sim_t *)sink->user;
    area.x -= padding;
    area.y -= padding;
    area.width += padding * 2;
    area.height += padding * 2;
    if (sim->structures != NULL && sim->structure_count < sim->structure_cap)
        sim->structures[sim->structure_count++] = area;
    else
        sim->structure_count++;
}

static int pass_terrain(tr_worldgen_sim_t *sim)
{
    tr_wg_pass_ctx_t ctx;
    int rc;
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    fill_pass_ctx(sim, &ctx, NULL);
    rc = tr_worldgen_terrain(&ctx);
    if (rc != 0)
        return TR_WG_ERR_INVAL;
    harvest_pass_ctx(sim, &ctx);
    return TR_WG_OK;
}

static int pass_dunes(tr_worldgen_sim_t *sim)
{
    tr_wg_pass_ctx_t ctx;
    tr_structure_sink_t sink;
    int rc;
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    fill_pass_ctx(sim, &ctx, &sink);
    sink.add_structure = sim_add_structure;
    sink.user = sim;
    ctx.structures = &sink;
    rc = tr_worldgen_dunes(&ctx);
    if (rc != 0)
        return TR_WG_ERR_INVAL;
    harvest_pass_ctx(sim, &ctx);
    return TR_WG_OK;
}

static const char *const k_pass_names[TR_WG_PASS_COUNT] = {
    "Reset",
    "Terrain",
    "Dunes",
    "Ocean Sand",
    "Sand Patches",
    "Tunnels",
    "Mount Caves",
    "Dirt Wall Backgrounds",
    "Rocks In Dirt",
    "Dirt In Rocks",
    "Clay",
    "Small Holes",
    "Dirt Layer Caves",
    "Rock Layer Caves",
    "Surface Caves",
    "Wavy Caves",
    "Generate Ice Biome",
    "Grass",
    "Jungle",
    "Mud Caves To Grass",
    "Full Desert",
    "Floating Islands",
    "Mushroom Patches",
    "Marble",
    "Granite",
    "Dirt To Mud",
    "Silt",
    "Shinies",
    "Webs",
    "Underworld",
    "Corruption",
    "Lakes",
    "Dungeon",
    "Slush",
    "Mountain Caves",
    "Beaches",
    "Gems",
    "Gravitating Sand",
    "Create Ocean Caves",
    "Shimmer",
    "Clean Up Dirt",
    "Pyramids",
    "Dirt Rock Wall Runner",
    "Living Trees",
    "Wood Tree Walls",
    "Altars",
    "Wet Jungle",
    "Jungle Temple",
    "Hives",
    "Jungle Chests",
    "Settle Liquids",
    "Remove Water From Sand",
    "Oasis",
    "Shell Piles",
    "Smooth World",
    "Waterfalls",
    "Ice",
    "Wall Variety",
    "Life Crystals",
    "Statues",
    "Buried Chests",
    "Surface Chests",
    "Jungle Chests Placement",
    "Water Chests",
    "Spider Caves",
    "Gem Caves",
    "Moss",
    "Temple",
    "Cave Walls",
    "Jungle Trees",
    "Floating Island Houses",
    "Quick Cleanup",
    "Pots",
    "Hellforge",
    "Spreading Grass",
    "Surface Ore and Stone",
    "Place Fallen Log",
    "Traps",
    "Piles",
    "Spawn Point",
    "Grass Wall",
    "Guide",
    "Sunflowers",
    "Planting Trees",
    "Herbs",
    "Dye Plants",
    "Webs And Honey",
    "Weeds",
    "Glowing Mushrooms and Jungle Plants",
    "Jungle Plants",
    "Vines",
    "Flowers",
    "Mushrooms",
    "Gems In Ice Biome",
    "Random Gems",
    "Moss Grass",
    "Muds Walls In Jungle",
    "Larva",
    "Settle Liquids Again",
    "Cactus, Palm Trees, & Coral",
    "Tile Cleanup",
    "Lihzahrd Altars",
    "Micro Biomes",
    "Water Plants",
    "Stalac",
    "Remove Broken Traps",
    "Final Cleanup"
};

_Static_assert(sizeof(k_pass_names) / sizeof(k_pass_names[0]) == (size_t)TR_WG_PASS_COUNT,
               "registered pass name count");

typedef struct {
    const char *name;
    float weight;
} pass_weight_row_t;

/* PassLegacy._weightMap. Missing names use 1f. Terrain and Jungle use
 * their GenPass constructor doubles, not this table. */
static const pass_weight_row_t k_legacy_weights[] = {
    {"Reset", 0.9667f},
    {"Dunes", 239.7913f},
    {"Ocean Sand", 10.4129f},
    {"Sand Patches", 452.6755f},
    {"Tunnels", 4.3622f},
    {"Mount Caves", 49.9993f},
    {"Dirt Wall Backgrounds", 328.7817f},
    {"Rocks In Dirt", 1537.4661f},
    {"Dirt In Rocks", 1515.2301f},
    {"Clay", 314.8327f},
    {"Small Holes", 2955.9258f},
    {"Dirt Layer Caves", 238.2545f},
    {"Rock Layer Caves", 2708.3958f},
    {"Surface Caves", 42.3857f},
    {"Generate Ice Biome", 100.005f},
    {"Grass", 29.7885f},
    {"Marble", 5358.8843f},
    {"Granite", 2142.6638f},
    {"Mud Caves To Grass", 3319.761f},
    {"Full Desert", 9730.408f},
    {"Floating Islands", 1364.3461f},
    {"Mushroom Patches", 743.7686f},
    {"Dirt To Mud", 351.3519f},
    {"Silt", 211.84f},
    {"Shinies", 237.4298f},
    {"Webs", 50.6646f},
    {"Underworld", 8936.494f},
    {"Lakes", 12.1766f},
    {"Corruption", 1094.237f},
    {"Dungeon", 477.1963f},
    {"Slush", 55.1857f},
    {"Mountain Caves", 11.4819f},
    {"Beaches", 7.8287f},
    {"Gems", 895.426f},
    {"Gravitating Sand", 933.5295f},
    {"Clean Up Dirt", 697.0276f},
    {"Pyramids", 6.6884f},
    {"Dirt Rock Wall Runner", 24.7648f},
    {"Living Trees", 4.937f},
    {"Wood Tree Walls", 76.8709f},
    {"Altars", 72.6607f},
    {"Wet Jungle", 23.492f},
    {"Remove Water From Sand", 22.0898f},
    {"Jungle Temple", 595.8422f},
    {"Hives", 371.392f},
    {"Jungle Chests", 0.5896f},
    {"Smooth World", 5841.608f},
    {"Settle Liquids", 9398.525f},
    {"Waterfalls", 4118.666f},
    {"Ice", 163.0777f},
    {"Wall Variety", 5264.0215f},
    {"Life Crystals", 2.7582f},
    {"Statues", 64.5737f},
    {"Buried Chests", 1102.5532f},
    {"Surface Chests", 12.8337f},
    {"Jungle Chests Placement", 1.3546f},
    {"Water Chests", 12.5981f},
    {"Spider Caves", 475.4143f},
    {"Gem Caves", 36.0143f},
    {"Moss", 655.8314f},
    {"Temple", 5.6917f},
    {"Jungle Trees", 817.2459f},
    {"Floating Island Houses", 1.5022f},
    {"Quick Cleanup", 1374.467f},
    {"Pots", 1638.6091f},
    {"Hellforge", 2.8645f},
    {"Spreading Grass", 127.7581f},
    {"Place Fallen Log", 17.3377f},
    {"Traps", 562.9085f},
    {"Piles", 288.3675f},
    {"Spawn Point", 0.012f},
    {"Grass Wall", 604.9992f},
    {"Guide", 0.016f},
    {"Sunflowers", 4.1757f},
    {"Planting Trees", 325.0993f},
    {"Herbs", 120.1871f},
    {"Dye Plants", 226.6394f},
    {"Webs And Honey", 608.9524f},
    {"Weeds", 187.9759f},
    {"Jungle Plants", 1295.0378f},
    {"Vines", 1132.5549f},
    {"Flowers", 16.7723f},
    {"Mushrooms", 0.2294f},
    {"Gems In Ice Biome", 10.3092f},
    {"Random Gems", 18.4925f},
    {"Moss Grass", 687.742f},
    {"Muds Walls In Jungle", 89.7739f},
    {"Larva", 0.2074f},
    {"Settle Liquids Again", 7073.647f},
    {"Tile Cleanup", 1896.7603f},
    {"Lihzahrd Altars", 0.0071f},
    {"Micro Biomes", 3547.4304f},
    {"Stalac", 1180.9058f},
    {"Remove Broken Traps", 1293.4247f},
    {"Final Cleanup", 2080.294f}
};

static double pass_weight(int32_t id, const char *name)
{
    size_t i;
    if (id == TR_WG_PASS_TERRAIN)
        return 449.3721923828125;
    if (id == 18)
        return 10154.65234375;
    for (i = 0; i < sizeof(k_legacy_weights) / sizeof(k_legacy_weights[0]); i++) {
        if (strcmp(k_legacy_weights[i].name, name) == 0)
            return (double)k_legacy_weights[i].weight;
    }
    return 1.0;
}

/* build-once: pass table filled from constants on first use (g_table_ready). */
static tr_worldgen_pass_info_t g_table[TR_WG_PASS_COUNT];
static int g_table_ready;

static void ensure_table(void)
{
    int32_t i;
    if (g_table_ready)
        return;
    for (i = 0; i < TR_WG_PASS_COUNT; i++) {
        g_table[i].id = i;
        g_table[i].name = k_pass_names[i];
        g_table[i].weight = pass_weight(i, k_pass_names[i]);
        g_table[i].fn = stub_unimplemented;
    }
    g_table[TR_WG_PASS_RESET].fn = tr_worldgen_pass_reset;
    g_table[TR_WG_PASS_TERRAIN].fn = pass_terrain;
    g_table[TR_WG_PASS_DUNES].fn = pass_dunes;
    g_table[3].fn = tr_worldgen_ocean_sand;
    g_table[4].fn = tr_worldgen_sand_patches;
    g_table[5].fn = tr_worldgen_pass_tunnels;
    g_table[6].fn = tr_worldgen_pass_mount_caves;
    g_table[7].fn = tr_worldgen_dirt_wall_backgrounds;
    g_table[8].fn = tr_worldgen_pass_rocks_in_dirt;
    g_table[9].fn = tr_worldgen_pass_dirt_in_rocks;
    g_table[10].fn = tr_worldgen_pass_clay;
    g_table[11].fn = tr_worldgen_pass_small_holes;
    g_table[12].fn = tr_worldgen_pass_dirt_layer_caves;
    g_table[13].fn = tr_worldgen_pass_rock_layer_caves;
    g_table[14].fn = tr_worldgen_pass_surface_caves;
    g_table[15].fn = tr_worldgen_pass_wavy_caves;
    g_table[16].fn = tr_worldgen_pass_generate_ice_biome;
    g_table[17].fn = tr_worldgen_pass_grass;
    g_table[18].fn = tr_worldgen_pass_jungle;
    g_table[19].fn = tr_worldgen_pass_mud_caves_to_grass;
    g_table[20].fn = tr_worldgen_pass_020_full_desert;
    g_table[21].fn = tr_worldgen_pass_021_floating_islands;
    g_table[22].fn = tr_worldgen_pass_022_mushroom_patches;
    g_table[23].fn = tr_worldgen_pass_023_marble;
    g_table[24].fn = pass_024_granite;
    g_table[25].fn = tr_worldgen_pass_dirt_to_mud;
    g_table[26].fn = tr_worldgen_pass_silt;
    g_table[27].fn = tr_worldgen_pass_shinies;
    g_table[28].fn = tr_worldgen_pass_webs;
    g_table[29].fn = pass_029_underworld;
    g_table[30].fn = tr_worldgen_pass_030_corruption;
    g_table[31].fn = pass_031_lakes;
    g_table[32].fn = pass_032_dungeon;
    g_table[33].fn = tr_worldgen_pass_slush;
    g_table[34].fn = tr_worldgen_pass_034_mountain_caves;
    g_table[35].fn = tr_worldgen_pass_035_beaches;
    g_table[36].fn = tr_worldgen_pass_036_gems;
    g_table[37].fn = tr_worldgen_pass_037_gravitating_sand;
    g_table[38].fn = tr_worldgen_pass_038_ocean_caves;
    g_table[39].fn = tr_worldgen_pass_039_shimmer;
    g_table[40].fn = tr_worldgen_pass_clean_up_dirt;
    g_table[41].fn = tr_worldgen_pass_041_pyramids;
    g_table[42].fn = tr_worldgen_dirt_rock_wall_runner;
    g_table[43].fn = pass_043_living_trees;
    g_table[44].fn = tr_worldgen_wood_tree_walls;
    g_table[45].fn = tr_worldgen_pass_045_altars;
    g_table[46].fn = tr_worldgen_pass_wet_jungle;
    g_table[47].fn = pass_047_jungle_temple;
    g_table[48].fn = pass_048_hives;
    g_table[49].fn = pass_049_jungle_chests;
    g_table[50].fn = tr_worldgen_pass_050_settle_liquids;
    g_table[51].fn = tr_worldgen_pass_051_remove_water_from_sand;
    g_table[54].fn = tr_worldgen_pass_054_smooth_world;
    g_table[55].fn = tr_worldgen_pass_055_waterfalls;
    g_table[56].fn = tr_worldgen_pass_056_ice;
    g_table[52].fn = pass_052_oasis;
    g_table[53].fn = tr_worldgen_pass_053_shell_piles;
    g_table[60].fn = tr_worldgen_pass_060_buried_chests;
    g_table[61].fn = tr_worldgen_pass_061_surface_chests;
    g_table[62].fn = tr_worldgen_pass_062_jungle_chests_placement;
    g_table[63].fn = tr_worldgen_pass_063_water_chests;
    g_table[64].fn = pass_064_spider_caves;
    g_table[66].fn = pass_066_moss;
    g_table[68].fn = pass_068_cave_walls;
    g_table[71].fn = tr_worldgen_pass_071_quick_cleanup;
    g_table[72].fn = tr_worldgen_pass_072_pots;
    g_table[73].fn = tr_worldgen_pass_073_hellforge;
    g_table[70].fn = tr_worldgen_pass_070_floating_island_houses;
    g_table[74].fn = tr_worldgen_pass_074_spreading_grass;
    g_table[75].fn = tr_worldgen_pass_075_surface_ore_and_stone;
    g_table[76].fn = tr_worldgen_pass_076_place_fallen_log;
    g_table[77].fn = tr_worldgen_pass_077_traps;
    g_table[78].fn = tr_worldgen_pass_078_piles;
    g_table[79].fn = tr_worldgen_pass_079_spawn_point;
    g_table[80].fn = pass_080_grass_wall;
    g_table[81].fn = tr_worldgen_pass_081_guide;
    g_table[82].fn = tr_worldgen_pass_082_sunflowers;
    g_table[83].fn = tr_worldgen_pass_083_planting_trees;
    g_table[84].fn = tr_worldgen_pass_084_herbs;
    g_table[85].fn = tr_worldgen_pass_085_dye_plants;
    g_table[86].fn = tr_worldgen_pass_086_webs_and_honey;
    g_table[87].fn = tr_worldgen_pass_087_weeds;
    g_table[88].fn = tr_worldgen_pass_088_glowing_mushrooms;
    g_table[89].fn = tr_worldgen_pass_089_jungle_plants;
    g_table[90].fn = tr_worldgen_pass_090_vines;
    g_table[91].fn = tr_worldgen_pass_091_flowers;
    g_table[94].fn = tr_worldgen_pass_094_random_gems;
    g_table[95].fn = tr_worldgen_pass_095_moss_grass;
    g_table[99].fn = pass_099_cactus_palm_coral;
    g_table[100].fn = tr_worldgen_pass_100_tile_cleanup;
    g_table[101].fn = tr_worldgen_pass_101_lihzahrd_altars;
    g_table[102].fn = pass_102_micro_biomes;
    g_table[103].fn = tr_worldgen_pass_103_water_plants;
    g_table[104].fn = tr_worldgen_pass_104_stalac;
    g_table[105].fn = tr_worldgen_pass_105_remove_broken_traps;
    g_table[106].fn = tr_worldgen_pass_106_final_cleanup;
    g_table[57].fn = tr_worldgen_pass_057_wall_variety_entry;
    g_table[58].fn = tr_worldgen_pass_058_life_crystals;
    g_table[59].fn = tr_worldgen_pass_059_statues;
    g_table[65].fn = pass_065_gem_caves;
    g_table[67].fn = tr_worldgen_pass_067_temple;
    g_table[69].fn = tr_worldgen_pass_069_jungle_trees;
    g_table[92].fn = tr_worldgen_pass_mushrooms;
    g_table[93].fn = tr_worldgen_pass_093_gems_in_ice_biome;
    g_table[96].fn = tr_worldgen_muds_walls_in_jungle;
    g_table[97].fn = tr_worldgen_pass_097_larva;
    g_table[98].fn = tr_worldgen_pass_098_settle_liquids_again;
    g_table_ready = 1;
    if (!tr_worldgen_loader_present())
        tr_worldgen_attach_b3_loader();
}

const tr_worldgen_pass_info_t *tr_worldgen_pass_table(size_t *count)
{
    ensure_table();
    if (count != NULL)
        *count = (size_t)TR_WG_PASS_COUNT;
    return g_table;
}

const tr_worldgen_pass_info_t *tr_worldgen_pass_info(int32_t id)
{
    ensure_table();
    if (id < 0 || id >= TR_WG_PASS_COUNT)
        return NULL;
    return &g_table[id];
}

int tr_worldgen_pass_supported(int32_t id)
{
    ensure_table();
    if (id < 0 || id >= TR_WG_PASS_COUNT)
        return 0;
    return g_table[id].fn != NULL && g_table[id].fn != stub_unimplemented;
}

static int seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;
    if (sim->verify) {
        (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls, TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls, TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    return TR_WG_OK;
}

int tr_worldgen_run_range(tr_worldgen_sim_t *sim, int32_t start, int32_t end)
{
    int32_t i;
    ensure_table();
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (start < 0 || end < start || end > TR_WG_PASS_COUNT)
        return TR_WG_ERR_RANGE;

    for (i = start; i < end; i++) {
        int rc;
        (void)seed_pass_streams(sim);
        sim->last_pass_id = i;
        if (g_table[i].fn == NULL)
            return TR_WG_ERR_UNIMPLEMENTED;
        rc = g_table[i].fn(sim);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->gen_rand.overflow || sim->main_rand.overflow)
            return TR_WG_ERR_OVERFLOW;
        if (i >= TR_WG_PASS_RESET && i <= TR_WG_PASS_DUNES) {
            tr_worldgen_pass_rng_evidence_t *e = &sim->pass_rng[i];
            e->gen_draw_count = sim->gen_rand.draw_count;
            e->main_draw_count = sim->main_rand.draw_count;
            e->gen_state_digest = tr_rng_state_digest(&sim->gen_rand);
            e->main_state_digest = tr_rng_state_digest(&sim->main_rand);
            e->gen_transcript_digest = sim->gen_rand.digest;
            e->main_transcript_digest = sim->main_rand.digest;
            e->valid = true;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_accept_reset_matrix(const char *matrix_root, FILE *out)
{
    struct stat st;
    char manifest[1024];
    FILE *mf;
    char line[512];
    int rows = 0;
    int rc;

    if (!tr_worldgen_loader_present()) {
        if (out)
            fprintf(out, "BLOCKED missing B3 loader\n");
        return TR_WG_ERR_NO_LOADER;
    }
    if (matrix_root == NULL || matrix_root[0] == '\0') {
        if (out)
            fprintf(out, "BLOCKED missing matrix root\n");
        return TR_WG_ERR_NO_MATRIX;
    }
    if (stat(matrix_root, &st) != 0 || !S_ISDIR(st.st_mode)) {
        if (out)
            fprintf(out, "BLOCKED matrix root not a directory: %s\n", matrix_root);
        return TR_WG_ERR_NO_MATRIX;
    }

    if ((size_t)snprintf(manifest, sizeof(manifest), "%s/manifest.txt",
                         matrix_root) >= sizeof(manifest))
        return TR_WG_ERR_INVAL;
    mf = fopen(manifest, "r");
    if (mf == NULL) {
        if (out)
            fprintf(out, "BLOCKED missing %s\n", manifest);
        return TR_WG_ERR_NO_MATRIX;
    }

    while (fgets(line, (int)sizeof(line), mf) != NULL) {
        char name[256];
        char path0[768];
        char path1[768];
        tr_worldgen_sim_t sim;
        tr_worldgen_identity_t id;
        char *nl;
        int n;

        nl = strchr(line, '\n');
        if (nl)
            *nl = '\0';
        if (line[0] == '\0' || line[0] == '#')
            continue;
        n = sscanf(line, "%255s", name);
        if (n != 1)
            continue;
        if ((size_t)snprintf(path0, sizeof(path0), "%s/%s/boundary-0",
                             matrix_root, name) >= sizeof(path0)
            || (size_t)snprintf(path1, sizeof(path1), "%s/%s/boundary-1",
                                matrix_root, name) >= sizeof(path1)) {
            fclose(mf);
            return TR_WG_ERR_INVAL;
        }

        tr_worldgen_identity_default(&id);
        rc = tr_worldgen_sim_init(&sim, &id);
        if (rc != TR_WG_OK) {
            fclose(mf);
            return rc;
        }
        rc = tr_worldgen_load_boundary(&sim, path0);
        if (rc != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL %s load boundary 0 rc=%d\n", name, rc);
            tr_worldgen_sim_free(&sim);
            fclose(mf);
            return rc;
        }
        rc = tr_worldgen_run_range(&sim, TR_WG_PASS_RESET, TR_WG_PASS_TERRAIN);
        if (rc != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL %s reset rc=%d\n", name, rc);
            tr_worldgen_sim_free(&sim);
            fclose(mf);
            return rc;
        }
        rc = tr_worldgen_match_boundary(&sim, path1, out);
        tr_worldgen_sim_free(&sim);
        if (rc != TR_WG_OK) {
            if (out)
                fprintf(out, "FAIL %s match boundary 1 rc=%d\n", name, rc);
            fclose(mf);
            return rc;
        }
        if (out)
            fprintf(out, "PASS %s reset boundary 0->1\n", name);
        rows++;
    }
    fclose(mf);
    if (rows == 0) {
        if (out)
            fprintf(out, "BLOCKED empty matrix manifest\n");
        return TR_WG_ERR_NO_MATRIX;
    }
    return TR_WG_OK;
}
