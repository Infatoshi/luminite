#include "terraria/worldgen_sim.h"

#include <stdlib.h>
#include <string.h>

#include "terraria/unified_random.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_dungeon.h"
#include "terraria/worldgen_granite_biome.h"
#include "terraria/worldgen_pass_031_lakes.h"

/* by design: process-wide worldgen loader hook set by the host, not sim state. */
static const tr_worldgen_loader_t *g_loader;

#define FNV_OFFSET UINT64_C(14695981039346656037)
#define FNV_PRIME  UINT64_C(1099511628211)

static void fnv_u8(uint64_t *h, uint8_t v)
{
    *h ^= (uint64_t)v;
    *h *= FNV_PRIME;
}

static void fnv_u32(uint64_t *h, uint32_t v)
{
    fnv_u8(h, (uint8_t)(v & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 8) & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 16) & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 24) & 0xffu));
}

static void fnv_u64(uint64_t *h, uint64_t v)
{
    fnv_u32(h, (uint32_t)(v & 0xffffffffu));
    fnv_u32(h, (uint32_t)(v >> 32));
}

static uint64_t bits_f32(float x)
{
    uint32_t u;
    memcpy(&u, &x, sizeof(u));
    return (uint64_t)u;
}

static uint64_t bits_f64(double x)
{
    uint64_t u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

void tr_worldgen_identity_default(tr_worldgen_identity_t *id)
{
    memset(id, 0, sizeof(*id));
    id->effective_seed = 12345;
    id->worldfile_seed = 12345;
    id->max_tiles_x = 4200;
    id->max_tiles_y = 1200;
    id->evil = 0;
    id->calendar_year = 2024;
    id->calendar_month = 6;
    id->calendar_day = 15;
    id->dedicated_server = true;
}

int tr_worldgen_sim_init(tr_worldgen_sim_t *sim, const tr_worldgen_identity_t *id)
{
    size_t hive_n;
    size_t post_n;
    size_t shape_n;

    if (sim == NULL || id == NULL)
        return TR_WG_ERR_INVAL;
    if (id->max_tiles_x <= 0 || id->max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    if (id->max_tiles_x > TR_WG_HARDENED_MAX_TILES_X
        || id->max_tiles_y > TR_WG_HARDENED_MAX_TILES_Y)
        return TR_WG_ERR_OVERFLOW;

    hive_n = (size_t)TR_WG20_HIVE_MAP_W_CAP * (size_t)TR_WG20_HIVE_MAP_H_CAP;
    post_n = (size_t)TR_WG20_POST_W_CAP * (size_t)TR_WG20_POST_H_CAP;
    shape_n = (size_t)TR_WG20_SHAPE_SLOT_CAP * (size_t)TR_WG20_SHAPE_POINT_CAP;

    memset(sim, 0, sizeof(*sim));
    sim->identity = *id;
    sim->verify = true;
    sim->last_pass_id = -1;
    sim->liquid.max_liquid = TR_WG_LIQUID_CAP;
    sim->liquid_cap = TR_WG_LIQUID_CAP;
    sim->liquid_buffer_cap = TR_WG_LIQUID_BUFFER_CAP;

    sim->snow_min_x = (int32_t *)calloc((size_t)id->max_tiles_y, sizeof(int32_t));
    sim->snow_max_x = (int32_t *)calloc((size_t)id->max_tiles_y, sizeof(int32_t));
    if (sim->snow_min_x != NULL)
        sim->snow_min_x_len = id->max_tiles_y;
    if (sim->snow_max_x != NULL)
        sim->snow_max_x_len = id->max_tiles_y;
    sim->pyr_cap = TR_WG_PYR_CAP;
    sim->pyr_len = -1;
    sim->pyr_x = (int32_t *)calloc((size_t)TR_WG_PYR_CAP, sizeof(int32_t));
    sim->pyr_y = (int32_t *)calloc((size_t)TR_WG_PYR_CAP, sizeof(int32_t));
    sim->tile_solid_len = 699;
    sim->tile_solid = (uint8_t *)calloc((size_t)TR_WG_TILE_SOLID_MAX, sizeof(uint8_t));
    sim->tile_solid_top_len = 699;
    sim->tile_solid_top = (uint8_t *)calloc((size_t)TR_WG_TILE_SOLID_MAX, sizeof(uint8_t));
    sim->structure_cap = TR_WG_STRUCT_CAP;
    sim->structures = (tr_rect_i32_t *)calloc((size_t)TR_WG_STRUCT_CAP, sizeof(tr_rect_i32_t));
    sim->protected_structure_cap = TR_WG_STRUCT_CAP;
    sim->protected_structures = (tr_rect_i32_t *)calloc((size_t)TR_WG_STRUCT_CAP,
                                                        sizeof(tr_rect_i32_t));
    {
        size_t cave_n = (size_t)TR_WG_TUNNEL_CAP + (size_t)TR_WG_MCAVE_CAP * 2u;
        sim->tunnel_cap = TR_WG_TUNNEL_CAP;
        sim->m_cave_cap = TR_WG_MCAVE_CAP;
        sim->tunnel_x = (int32_t *)calloc(cave_n, sizeof(int32_t));
        if (sim->tunnel_x != NULL) {
            sim->m_cave_x = sim->tunnel_x + TR_WG_TUNNEL_CAP;
            sim->m_cave_y = sim->m_cave_x + TR_WG_MCAVE_CAP;
        }
    }
    sim->liquids = (tr_worldgen_liquid_t *)calloc((size_t)TR_WG_LIQUID_CAP,
                                                 sizeof(tr_worldgen_liquid_t));
    sim->liquid_buffer = (tr_worldgen_liquid_buffer_t *)calloc(
        (size_t)TR_WG_LIQUID_BUFFER_CAP, sizeof(tr_worldgen_liquid_buffer_t));
    sim->desert_surface_cap = TR_WG20_SURFACE_HEIGHT_CAP;
    sim->desert_surface_heights = (int16_t *)calloc((size_t)TR_WG20_SURFACE_HEIGHT_CAP,
                                                    sizeof(int16_t));
    sim->desert_hive_w_cap = TR_WG20_HIVE_MAP_W_CAP;
    sim->desert_hive_h_cap = TR_WG20_HIVE_MAP_H_CAP;
    sim->desert_hive_blocks = (uint8_t *)calloc(hive_n, sizeof(uint8_t));
    sim->desert_hive_clusters = (int32_t *)calloc(hive_n, sizeof(int32_t));
    sim->desert_post_w_cap = TR_WG20_POST_W_CAP;
    sim->desert_post_h_cap = TR_WG20_POST_H_CAP;
    sim->desert_post_effects = (uint8_t *)calloc(post_n, sizeof(uint8_t));
    sim->desert_shape_point_cap = TR_WG20_SHAPE_POINT_CAP;
    sim->desert_shape_slot_cap = TR_WG20_SHAPE_SLOT_CAP;
    sim->desert_shape_points = (tr_point16_t *)calloc(shape_n, sizeof(tr_point16_t));
    sim->granite = (tr_worldgen_granite_workspace_t *)calloc(
        1, sizeof(*sim->granite));
    sim->lakes = (tr_worldgen_lakes_workspace_t *)calloc(1, sizeof(*sim->lakes));
    if (sim->lakes != NULL) {
        sim->lake_x = sim->lakes->lake_x;
        sim->lake_cap = TR_WG_LAKE_CAP;
    }
    sim->chests = (tr_worldgen_buried_chest_workspace_t *)calloc(
        1, sizeof(*sim->chests));
    sim->dungeon = (tr_worldgen_dungeon_workspace_t *)calloc(
        1, sizeof(*sim->dungeon));
    if (sim->snow_min_x == NULL || sim->snow_max_x == NULL
        || sim->pyr_x == NULL || sim->pyr_y == NULL
        || sim->tile_solid == NULL || sim->tile_solid_top == NULL
        || sim->structures == NULL
        || sim->protected_structures == NULL
        || sim->tunnel_x == NULL || sim->m_cave_x == NULL
        || sim->m_cave_y == NULL
        || sim->liquids == NULL || sim->liquid_buffer == NULL
        || sim->desert_surface_heights == NULL
        || sim->desert_hive_blocks == NULL
        || sim->desert_hive_clusters == NULL
        || sim->desert_post_effects == NULL
        || sim->desert_shape_points == NULL
        || sim->granite == NULL
        || sim->lakes == NULL
        || sim->chests == NULL
        || sim->dungeon == NULL) {
        tr_worldgen_sim_free(sim);
        return TR_WG_ERR_INVAL;
    }
    tr_worldgen_attach_b3_loader();

    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls, TR_WG_RNG_CALL_CAP);
    (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls, TR_WG_RNG_CALL_CAP);
    return TR_WG_OK;
}

void tr_worldgen_sim_free(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return;
    if (sim->has_checkpoint) {
        sim->checkpoint.world_owned = 0;
        tr_checkpoint_release(&sim->checkpoint);
        sim->has_checkpoint = 0;
    }
    if (sim->world_owned) {
        tr_world_free(&sim->owned_world);
        sim->world_owned = 0;
    }
    free(sim->snow_min_x);
    free(sim->snow_max_x);
    sim->snow_min_x_len = 0;
    sim->snow_max_x_len = 0;
    free(sim->gen_calls);
    free(sim->main_calls);
    free(sim->pyr_x);
    free(sim->pyr_y);
    free(sim->tile_solid);
    free(sim->tile_solid_top);
    free(sim->structures);
    free(sim->protected_structures);
    free(sim->tunnel_x);
    free(sim->liquids);
    free(sim->liquid_buffer);
    free(sim->load_arena_mem);
    free(sim->desert_surface_heights);
    free(sim->desert_hive_blocks);
    free(sim->desert_hive_clusters);
    free(sim->desert_post_effects);
    free(sim->desert_shape_points);
    free(sim->granite);
    free(sim->lakes);
    free(sim->chests);
    free(sim->dungeon);
    sim->snow_min_x = NULL;
    sim->snow_max_x = NULL;
    sim->gen_calls = NULL;
    sim->main_calls = NULL;
    sim->pyr_x = NULL;
    sim->pyr_y = NULL;
    sim->tile_solid = NULL;
    sim->tile_solid_len = 0;
    sim->tile_solid_top = NULL;
    sim->tile_solid_top_len = 0;
    sim->structures = NULL;
    sim->protected_structures = NULL;
    sim->tunnel_x = NULL;
    sim->m_cave_x = NULL;
    sim->m_cave_y = NULL;
    sim->liquids = NULL;
    sim->liquid_buffer = NULL;
    sim->liquid_cap = 0;
    sim->liquid_buffer_cap = 0;
    sim->num_liquid_buffer = 0;
    sim->liquid.num_liquid = 0;
    sim->load_arena_mem = NULL;
    sim->world = NULL;
    sim->desert_surface_heights = NULL;
    sim->desert_surface_cap = 0;
    sim->desert_surface_len = 0;
    sim->desert_surface_x = 0;
    sim->desert_hive_blocks = NULL;
    sim->desert_hive_clusters = NULL;
    sim->desert_hive_w = 0;
    sim->desert_hive_h = 0;
    sim->desert_hive_w_cap = 0;
    sim->desert_hive_h_cap = 0;
    sim->desert_post_effects = NULL;
    sim->desert_post_w = 0;
    sim->desert_post_h = 0;
    sim->desert_post_w_cap = 0;
    sim->desert_post_h_cap = 0;
    sim->desert_shape_points = NULL;
    memset(sim->desert_shape_count, 0, sizeof(sim->desert_shape_count));
    sim->desert_shape_point_cap = 0;
    sim->desert_shape_slot_cap = 0;
    sim->granite = NULL;
    sim->lakes = NULL;
    sim->lake_x = NULL;
    sim->lake_cap = 0;
    sim->chests = NULL;
    sim->dungeon = NULL;
}

void tr_worldgen_sim_attach_world(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    if (sim != NULL)
        sim->world = world;
}

int tr_worldgen_append_tunnel(tr_worldgen_sim_t *sim, int32_t x)
{
    if (sim == NULL || sim->tunnel_x == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->num_tunnels < 0 || sim->tunnel_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_tunnels >= sim->tunnel_cap)
        return TR_WG_ERR_OVERFLOW;
    sim->tunnel_x[sim->num_tunnels] = x;
    sim->num_tunnels++;
    return TR_WG_OK;
}

int tr_worldgen_clear_mcaves(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    sim->num_mcaves = 0;
    return TR_WG_OK;
}

int tr_worldgen_append_mcave(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    if (sim == NULL || sim->m_cave_x == NULL || sim->m_cave_y == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->num_mcaves < 0 || sim->m_cave_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_mcaves >= sim->m_cave_cap)
        return TR_WG_ERR_OVERFLOW;
    sim->m_cave_x[sim->num_mcaves] = x;
    sim->m_cave_y[sim->num_mcaves] = y;
    sim->num_mcaves++;
    return TR_WG_OK;
}

int tr_worldgen_sim_apply_prepare_defaults(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;

    int32_t w = sim->identity.max_tiles_x;
    int32_t h = sim->identity.max_tiles_y;

    sim->generating_world = true;
    sim->gen = true;
    sim->destroy_object = false;
    sim->desert_hive_high = h;
    sim->desert_hive_low = 0;
    sim->desert_hive_left = w;
    sim->desert_hive_right = 0;
    sim->copper = 7;
    sim->iron = 6;
    sim->silver = 9;
    sim->gold = 8;
    sim->copper_bar = 20;
    sim->iron_bar = 22;
    sim->silver_bar = 21;
    sim->gold_bar = 19;
    sim->dungeon_side = 0;

    {
        tr_unified_random_t tmp;
        tr_urand_init(&tmp, sim->identity.effective_seed);
        sim->jungle_hut = (uint16_t)tr_urand_next_max(&tmp, 5);
    }

    sim->shell_start_x_left = 0;
    sim->shell_start_y_left = 0;
    sim->shell_start_x_right = 0;
    sim->shell_start_y_right = 0;
    sim->num_pyr = 0;
    sim->moss_tile = 179;
    sim->moss_wall = 54;
    sim->jungle_min_x = -1;
    sim->jungle_max_x = -1;
    sim->snow_top = 0;
    sim->snow_bottom = 0;
    if (sim->snow_min_x != NULL && sim->snow_min_x_len > 0)
        memset(sim->snow_min_x, 0, (size_t)sim->snow_min_x_len * sizeof(int32_t));
    if (sim->snow_max_x != NULL && sim->snow_max_x_len > 0)
        memset(sim->snow_max_x, 0, (size_t)sim->snow_max_x_len * sizeof(int32_t));

    sim->sky_lakes = 1;
    if (w > 8000)
        sim->sky_lakes++;
    if (w > 6000)
        sim->sky_lakes++;

    sim->beach_borders_width = 275;
    sim->beach_sand_random_center = sim->beach_borders_width + 5 + 40;
    sim->beach_sand_random_width_range = 20;
    sim->beach_sand_dungeon_extra_width = 40;
    sim->beach_sand_jungle_extra_width = 20;
    sim->ocean_water_start_random_min = 220;
    sim->ocean_water_start_random_max = sim->ocean_water_start_random_min + 40;
    sim->ocean_water_forced_jungle_length = 275;
    sim->left_beach_end = 0;
    sim->right_beach_start = 0;
    sim->evil_biome_beach_avoidance = sim->beach_sand_random_center + 60;
    sim->evil_biome_avoidance_mid_fixer = 50;
    sim->lakes_beach_avoidance = sim->beach_sand_random_center + 20;
    sim->small_holes_beach_avoidance = sim->beach_sand_random_center + 20;
    sim->surface_caves_beach_avoidance = sim->beach_sand_random_center + 20;
    sim->surface_caves_beach_avoidance2 = sim->beach_sand_random_center + 20;
    sim->jungle_origin_x = 0;
    sim->snow_origin_left = 0;
    sim->snow_origin_right = 0;
    sim->log_x = -1;
    sim->log_y = -1;
    sim->dungeon_location = 0;
    sim->crimson_left = true;
    sim->tile_solid_659 = true;
    sim->saved_copper = 7;
    sim->saved_iron = 6;
    sim->saved_silver = 9;
    sim->saved_gold = 8;
    return TR_WG_OK;
}

uint64_t tr_worldgen_reset_fields_digest(const tr_worldgen_sim_t *sim)
{
    uint64_t h = FNV_OFFSET;
    int i;

    fnv_u8(&h, sim->crimson_left ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->num_ocean_cave_treasure);
    fnv_u8(&h, sim->skip_desert_tile_check ? 1u : 0u);
    fnv_u8(&h, sim->grow_grass_underground ? 1u : 0u);
    fnv_u8(&h, sim->gen ? 1u : 0u);
    fnv_u8(&h, sim->no_tile_actions ? 1u : 0u);
    fnv_u8(&h, sim->destroy_object ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->liquid.skip_count);
    fnv_u32(&h, (uint32_t)sim->liquid.cycles);
    fnv_u32(&h, (uint32_t)sim->liquid.cur_max_liquid);
    fnv_u32(&h, (uint32_t)sim->liquid.num_liquid);
    fnv_u32(&h, (uint32_t)sim->num_clouds);
    fnv_u64(&h, bits_f32(sim->wind_speed_current));
    fnv_u64(&h, bits_f32(sim->wind_speed_target));
    fnv_u64(&h, bits_f32(sim->cloud_alpha));
    fnv_u64(&h, bits_f32(sim->max_raining));
    fnv_u8(&h, sim->raining ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->heart_count);
    fnv_u32(&h, (uint32_t)sim->extra_bast_statue_count);
    fnv_u32(&h, (uint32_t)sim->extra_bast_statue_count_max);
    fnv_u8(&h, sim->xmas ? 1u : 0u);
    fnv_u8(&h, sim->halloween ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->num_ore_patch);
    fnv_u32(&h, (uint32_t)sim->num_tunnels);
    fnv_u32(&h, (uint32_t)sim->num_lakes);
    fnv_u8(&h, sim->mud_wall ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->hell_chest);
    fnv_u64(&h, bits_f64(sim->last_dungeon_hall.x));
    fnv_u64(&h, bits_f64(sim->last_dungeon_hall.y));
    fnv_u64(&h, bits_f64(sim->shimmer_position.x));
    fnv_u64(&h, bits_f64(sim->shimmer_position.y));
    fnv_u32(&h, (uint32_t)sim->ocean_cave_treasure_x[0]);
    fnv_u32(&h, (uint32_t)sim->ocean_cave_treasure_y[0]);
    fnv_u32(&h, (uint32_t)sim->ocean_cave_treasure_x[1]);
    fnv_u32(&h, (uint32_t)sim->ocean_cave_treasure_y[1]);
    fnv_u32(&h, (uint32_t)sim->underground_desert_location.width);
    fnv_u32(&h, (uint32_t)sim->num_larva);
    for (i = 0; i < sim->hell_chest_item_count; i++)
        fnv_u32(&h, (uint32_t)sim->hell_chest_item[i]);
    fnv_u64(&h, bits_f64(sim->slime_rain_time));
    fnv_u64(&h, bits_f32(sim->cloud_bg_active));
    fnv_u8(&h, sim->skip_framing_during_gen ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->saved_copper);
    fnv_u32(&h, (uint32_t)sim->saved_iron);
    fnv_u32(&h, (uint32_t)sim->saved_silver);
    fnv_u32(&h, (uint32_t)sim->saved_gold);
    fnv_u32(&h, (uint32_t)sim->copper);
    fnv_u32(&h, (uint32_t)sim->iron);
    fnv_u32(&h, (uint32_t)sim->silver);
    fnv_u32(&h, (uint32_t)sim->gold);
    fnv_u32(&h, (uint32_t)sim->copper_bar);
    fnv_u32(&h, (uint32_t)sim->iron_bar);
    fnv_u32(&h, (uint32_t)sim->silver_bar);
    fnv_u32(&h, (uint32_t)sim->gold_bar);
    fnv_u8(&h, sim->crimson ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->jungle_hut);
    fnv_u32(&h, (uint32_t)sim->world_id);
    for (i = 0; i < 4; i++) {
        fnv_u32(&h, (uint32_t)sim->tree_x[i]);
        fnv_u32(&h, (uint32_t)sim->tree_style[i]);
        fnv_u32(&h, (uint32_t)sim->cave_back_x[i]);
        fnv_u32(&h, (uint32_t)sim->cave_back_style[i]);
    }
    fnv_u32(&h, (uint32_t)sim->ice_back_style);
    fnv_u32(&h, (uint32_t)sim->hell_back_style);
    fnv_u32(&h, (uint32_t)sim->jungle_back_style);
    fnv_u32(&h, (uint32_t)sim->tree_bg1);
    fnv_u32(&h, (uint32_t)sim->tree_bg2);
    fnv_u32(&h, (uint32_t)sim->tree_bg3);
    fnv_u32(&h, (uint32_t)sim->tree_bg4);
    fnv_u32(&h, (uint32_t)sim->corrupt_bg);
    fnv_u32(&h, (uint32_t)sim->jungle_bg);
    fnv_u32(&h, (uint32_t)sim->snow_bg);
    fnv_u32(&h, (uint32_t)sim->hallow_bg);
    fnv_u32(&h, (uint32_t)sim->crimson_bg);
    fnv_u32(&h, (uint32_t)sim->desert_bg);
    fnv_u32(&h, (uint32_t)sim->ocean_bg);
    fnv_u32(&h, (uint32_t)sim->mushroom_bg);
    fnv_u32(&h, (uint32_t)sim->underworld_bg);
    for (i = 0; i < 2; i++) {
        fnv_u32(&h, (uint32_t)sim->tree_mnt_bg_set1[i]);
        fnv_u32(&h, (uint32_t)sim->snow_mnt_bg[i]);
    }
    for (i = 0; i < 3; i++) {
        fnv_u32(&h, (uint32_t)sim->tree_bg_set1[i]);
        fnv_u32(&h, (uint32_t)sim->main_corrupt_bg[i]);
        fnv_u32(&h, (uint32_t)sim->main_jungle_bg[i]);
        fnv_u32(&h, (uint32_t)sim->main_snow_bg[i]);
    }
    fnv_u32(&h, (uint32_t)sim->main_ocean_bg);
    for (i = 0; i < TR_WG_TREE_TOPS; i++)
        fnv_u32(&h, (uint32_t)sim->tree_tops[i]);
    fnv_u32(&h, (uint32_t)sim->moon_type);
    fnv_u32(&h, (uint32_t)sim->dungeon_side);
    fnv_u32(&h, (uint32_t)sim->jungle_origin_x);
    fnv_u32(&h, (uint32_t)sim->snow_origin_left);
    fnv_u32(&h, (uint32_t)sim->snow_origin_right);
    fnv_u32(&h, (uint32_t)sim->left_beach_end);
    fnv_u32(&h, (uint32_t)sim->right_beach_start);
    fnv_u32(&h, (uint32_t)sim->dungeon_location);
    fnv_u32(&h, (uint32_t)sim->extra_bast_statue_count_max);
    fnv_u8(&h, sim->tile_solid_659 ? 1u : 0u);
    fnv_u32(&h, (uint32_t)sim->statue_count);
    for (i = 0; i < sim->statue_count; i++) {
        fnv_u32(&h, (uint32_t)(uint16_t)sim->statue_list[i].x);
        fnv_u32(&h, (uint32_t)(uint16_t)sim->statue_list[i].y);
    }
    fnv_u64(&h, sim->gen_rand.draw_count);
    fnv_u64(&h, sim->main_rand.draw_count);
    fnv_u64(&h, sim->gen_rand.digest);
    fnv_u64(&h, sim->main_rand.digest);
    fnv_u64(&h, tr_rng_state_digest(&sim->gen_rand));
    fnv_u64(&h, tr_rng_state_digest(&sim->main_rand));
    return h;
}

void tr_worldgen_register_loader(const tr_worldgen_loader_t *loader)
{
    g_loader = loader;
}

int tr_worldgen_load_boundary(tr_worldgen_sim_t *sim, const char *path)
{
    if (g_loader == NULL || g_loader->load_boundary == NULL)
        return TR_WG_ERR_NO_LOADER;
    if (sim == NULL || path == NULL)
        return TR_WG_ERR_INVAL;
    return g_loader->load_boundary(sim, path);
}

int tr_worldgen_match_boundary(const tr_worldgen_sim_t *sim, const char *path, FILE *diff)
{
    if (g_loader == NULL || g_loader->match_boundary == NULL)
        return TR_WG_ERR_NO_LOADER;
    if (sim == NULL || path == NULL)
        return TR_WG_ERR_INVAL;
    return g_loader->match_boundary(sim, path, diff);
}

int tr_worldgen_loader_present(void)
{
    return g_loader != NULL && g_loader->load_boundary != NULL;
}
