/* Registered pass 106: WorldGen "Final Cleanup" lambda, WorldGen.cs 13852-14123.
 * Helpers: FillWallHolesInArea 5232-5370, ShimmerCleanUp 21997-22075,
 * ShimmerRemoveWater 22077-22093, Convert purity 39887-40604,
 * TryKillingTreesAboveIfTheyWouldBecomeInvalid 39834-39873,
 * Liquid.tilesIgnoreWater Liquid.cs 45-50, Main.AnglerQuestSwap Main.cs 3422-3488,
 * GetWorldSize 2484-2493. */

#include "terraria/worldgen_pass_106_final_cleanup.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

#ifndef TR_STATE_WALL_COLOR_MASK
#define TR_STATE_WALL_COLOR_MASK UINT32_C(0x00001f00)
#define TR_STATE_WALL_COLOR_SHIFT 8
#endif

enum {
    TR_TILE_P106_DIRT = 0,
    TR_TILE_P106_STONE = 1,
    TR_TILE_P106_GRASS = 2,
    TR_TILE_P106_TREE = 5,
    TR_TILE_P106_CLOSED_DOOR = 10,
    TR_TILE_P106_OPEN_DOOR = 11,
    TR_TILE_P106_ALTAR = 26,
    TR_TILE_P106_POT = 28,
    TR_TILE_P106_THORN = 32,
    TR_TILE_P106_SAND = 53,
    TR_TILE_P106_OBSIDIAN = 56,
    TR_TILE_P106_JUNGLE_GRASS = 60,
    TR_TILE_P106_MUSHROOM_STEM = 72,
    TR_TILE_P106_EBONSAND = 112,
    TR_TILE_P106_SILT = 123,
    TR_TILE_P106_DART_TRAP = 137,
    TR_TILE_P106_BOULDER = 138,
    TR_TILE_P106_SNOW = 147,
    TR_TILE_P106_ICE = 161,
    TR_TILE_P106_STALACTITE = 165,
    TR_TILE_P106_LARGE_PILE2 = 187,
    TR_TILE_P106_MOSS = 184,
    TR_TILE_P106_MINECART = 314,
    TR_TILE_P106_PALM = 323,
    TR_TILE_P106_GOLF_TEE = 332,
    TR_TILE_P106_CRIMSON_THORN = 352,
    TR_TILE_P106_HARDENED_SAND = 397,
    TR_TILE_P106_EBON_HARDENED = 398,
    TR_TILE_P106_CRIM_HARDENED = 399,
    TR_TILE_P106_SANDSTONE = 396,
    TR_TILE_P106_ROLLING_CACTUS = 484,
    TR_TILE_P106_ANTLION_EGGS = 485,
    TR_TILE_P106_CRIMSAND = 234,
    TR_TILE_P106_SLUSH = 224,
    TR_TILE_P106_AETHERIUM = 659,
    TR_TILE_P106_DIRTIEST = 668,
    TR_WALL_HARDENED_SAND = 216,
    TR_WALL_SANDSTONE = 187,
    TR_WALL_LIVING_WOOD = 191,
    TR_P106_HOLE_CAP = 150,
    TR_P106_LIST_CAP = 1024,
    TR_P106_WALL_CAP = 150,
    TR_P106_HOLE_FLUFF = 2,
    TR_P106_BEACH = TR_WORLDGEN_BEACH_DISTANCE,
    SITE_P106_SHIMMER = 10600,
    SITE_P106_CONVERT_W10 = 10601,
    SITE_P106_CONVERT_W3 = 10602,
    SITE_P106_DIRT_X = 10603,
    SITE_P106_DIRT_Y = 10604,
    SITE_P106_ANGLER = 10605,
    SITE_P106_SKY_TREE = 10606,
    SITE_P106_MUSH_PAINT = 10607,
    SITE_P106_MUSH_STEP = 10608,
    SITE_P106_TREE_PAINT = 10609,
    SITE_P106_BOULDER = 10610,
    SITE_P106_GOOD_B0 = 10611,
    SITE_P106_GOOD_B44A = 10612,
    SITE_P106_GOOD_B44B = 10613,
    SITE_P106_GOOD_B44C = 10614,
    SITE_P106_GOOD_B43 = 10615,
    SITE_P106_GOOD_B41 = 10616,
    SITE_P106_GOOD_ASH = 10617,
    SITE_P106_GOOD_CHEST = 10618,
    SITE_P106_DRUNK_COLOR = 10619,
    SITE_P106_DRUNK_PINK = 10620,
    SITE_P106_DRUNK_PINK_ALT = 10621,
    SITE_P106_DRUNK_PINK_HI = 10622,
    SITE_P106_DRUNK_GREEN = 10623,
    SITE_P106_DRUNK_BLUE = 10624,
    SITE_P106_DRUNK_CHEST_A = 10625,
    SITE_P106_DRUNK_CHEST_B = 10626,
    TR_P106_DRUNK_WALL_PAINT = 25,
    TR_P106_DRUNK_LIHZARD_PAINT = 16,
    TR_ITEM_JOJA_COLA = 5001,
    TR_ITEM_ALE = 678
};

#ifndef TR_STATE_WALL_COLOR_MASK
#define TR_STATE_WALL_COLOR_MASK UINT32_C(0x00001f00)
#define TR_STATE_WALL_COLOR_SHIFT 8
#endif

static const int32_t k_angler_quest_ids[41] = {
    2450, 2451, 2452, 2453, 2454, 2455, 2456, 2457, 2458, 2459, 2460, 2461,
    2462, 2463, 2464, 2465, 2466, 2467, 2468, 2469, 2470, 2471, 2472, 2473,
    2474, 2475, 2476, 2477, 2478, 2479, 2480, 2481, 2482, 2483, 2484, 2485,
    2486, 2487, 2488, 4393, 4394
};

typedef struct {
    int32_t x;
    int32_t y;
} p106_pt_t;

typedef struct {
    uint16_t wall;
    int32_t count;
} p106_wall_count_t;

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL
        || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_P106_DIRTIEST
        || sim->tile_solid_top_len <= TR_TILE_P106_DIRTIEST)
        return TR_WG_ERR_RANGE;
    if (sim->tile_solid_len <= 546)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 14092-14110 secret-seed finishers. */
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_or_throw(const tr_world_t *w, int32_t x, int32_t y,
                            size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static uint8_t tile_slope(const tr_world_t *w, size_t id)
{
    return (uint8_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, size_t id)
{
    uint8_t b = tile_slope(w, id);

    return (b == 1 || b == 2);
}

static int tile_half_brick(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static void set_slope0_half0(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_tile_color(tr_world_t *w, size_t id, uint8_t color)
{
    w->state[id].bits &= ~TR_STATE_TILE_COLOR_MASK;
    w->state[id].bits |= ((uint32_t)(color & 0x1f) << TR_STATE_TILE_COLOR_SHIFT);
}

static void set_wall_color(tr_world_t *w, size_t id, uint8_t color)
{
    w->state[id].bits &= ~TR_STATE_WALL_COLOR_MASK;
    w->state[id].bits |= ((uint32_t)(color & 0x1f) << TR_STATE_WALL_COLOR_SHIFT);
}

static void set_liquid_type(tr_world_t *w, size_t id, uint8_t ltype)
{
    uint8_t rest;

    rest = (uint8_t)(w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    w->liquid[id].flags = (uint8_t)(rest | (uint8_t)(ltype & TR_LIQUID_TYPE_MASK));
}

static void liquid_lava(tr_world_t *w, size_t id, int on)
{
    /* Tile.cs 402-408. lava(true) replaces the type field; lava(false)
     * clears only the lava bit. */
    if (on)
        set_liquid_type(w, id, (uint8_t)TR_LIQUID_LAVA);
    else
        w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & (uint8_t)~UINT8_C(1));
}

static int tile_shimmer(const tr_world_t *w, size_t id)
{
    uint8_t ltype;

    ltype = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    return ltype == (uint8_t)TR_LIQUID_SHIMMER;
}

static void clear_everything(tr_world_t *w, size_t id)
{
    /* Tile.ClearEverything / TileData.ClearSingle. Tile.cs 117-132. */
    w->tile_type[id] = 0;
    w->wall_type[id] = 0;
    w->liquid[id].amount = 0;
    w->liquid[id].flags = 0;
    w->visibility[id] = 0;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits = 0;
}

static void clear_tile(tr_world_t *w, size_t id)
{
    /* Tile.ClearTile. Tile.cs 141-147. */
    set_slope0_half0(w, id);
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
}

static int pt_eq(p106_pt_t a, p106_pt_t b)
{
    return a.x == b.x && a.y == b.y;
}

static int hash_contains(const p106_pt_t *set, int32_t n, p106_pt_t p)
{
    int32_t i;

    for (i = 0; i < n; i = cs_add(i, 1)) {
        if (pt_eq(set[i], p))
            return 1;
    }
    return 0;
}

static int fill_wall_holes_in_spot(tr_worldgen_sim_t *sim, int32_t origin_x,
                                   int32_t origin_y, int32_t max_walls)
{
    /* WorldGen.cs 5266-5369. Bounded stand-in for List/HashSet/Dictionary. */
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    p106_pt_t hash_set[TR_P106_HOLE_CAP];
    p106_pt_t list[TR_P106_LIST_CAP];
    p106_pt_t list2[TR_P106_LIST_CAP];
    p106_wall_count_t dict[TR_P106_WALL_CAP];
    int32_t hash_n = 0;
    int32_t list_n = 0;
    int32_t list_head = 0;
    int32_t list2_n = 0;
    int32_t dict_n = 0;
    int32_t i;
    uint16_t wall = 0;
    int32_t num = -1;

    if (!tr_worldgen_in_world(origin_x, origin_y, TR_P106_HOLE_FLUFF, max_x,
                              max_y))
        return 0;

    if (list2_n >= TR_P106_LIST_CAP)
        return TR_WG_ERR_RANGE;
    list2[list2_n].x = origin_x;
    list2[list2_n].y = origin_y;
    list2_n = cs_add(list2_n, 1);

    while (list2_n > 0) {
        list_n = 0;
        list_head = 0;
        if (list2_n > TR_P106_LIST_CAP)
            return TR_WG_ERR_RANGE;
        for (i = 0; i < list2_n; i = cs_add(i, 1)) {
            if (list_n >= TR_P106_LIST_CAP)
                return TR_WG_ERR_RANGE;
            list[list_n] = list2[i];
            list_n = cs_add(list_n, 1);
        }
        list2_n = 0;
        while (list_head < list_n) {
            p106_pt_t item;
            size_t id;
            int rc;
            int flag;
            int32_t d;

            if (hash_n >= max_walls)
                return 0;
            item = list[list_head];
            list_head = cs_add(list_head, 1);
            if (hash_contains(hash_set, hash_n, item))
                continue;
            if (!tr_worldgen_in_world(item.x, item.y, 1, max_x, max_y))
                continue;
            if (hash_n >= TR_P106_HOLE_CAP)
                return TR_WG_ERR_RANGE;
            hash_set[hash_n] = item;
            hash_n = cs_add(hash_n, 1);
            rc = tile_id_or_throw(w, item.x, item.y, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->wall_type[id] != 0) {
                uint16_t tw = w->wall_type[id];
                int found = 0;

                for (d = 0; d < dict_n; d = cs_add(d, 1)) {
                    if (dict[d].wall == tw) {
                        dict[d].count = cs_add(dict[d].count, 1);
                        found = 1;
                        break;
                    }
                }
                if (!found) {
                    if (dict_n >= TR_P106_WALL_CAP)
                        return TR_WG_ERR_RANGE;
                    dict[dict_n].wall = tw;
                    dict[dict_n].count = 1;
                    dict_n = cs_add(dict_n, 1);
                }
                continue;
            }
            flag = 0;
            {
                int32_t y = item.y;
                int32_t xi;

                for (xi = cs_sub(item.x, 1); xi <= cs_add(item.x, 1);
                     xi = cs_add(xi, 1)) {
                    size_t nid;

                    rc = tile_id_or_throw(w, xi, y, &nid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, nid)) {
                        flag = 1;
                        break;
                    }
                }
            }
            if (!flag) {
                int32_t x = item.x;
                int32_t yj;

                for (yj = cs_sub(item.y, 1); yj <= cs_add(item.y, 1);
                     yj = cs_add(yj, 1)) {
                    size_t nid;

                    rc = tile_id_or_throw(w, x, yj, &nid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, nid)) {
                        flag = 1;
                        break;
                    }
                }
            }
            if (flag) {
                p106_pt_t nb[4];
                int32_t nbi;

                nb[0].x = cs_sub(item.x, 1);
                nb[0].y = item.y;
                nb[1].x = cs_add(item.x, 1);
                nb[1].y = item.y;
                nb[2].x = item.x;
                nb[2].y = cs_sub(item.y, 1);
                nb[3].x = item.x;
                nb[3].y = cs_add(item.y, 1);
                for (nbi = 0; nbi < 4; nbi = cs_add(nbi, 1)) {
                    if (hash_contains(hash_set, hash_n, nb[nbi]))
                        continue;
                    if (list2_n >= TR_P106_LIST_CAP)
                        return TR_WG_ERR_RANGE;
                    list2[list2_n] = nb[nbi];
                    list2_n = cs_add(list2_n, 1);
                }
            }
        }
    }

    if (hash_n == 1)
        return 0;
    for (i = 0; i < dict_n; i = cs_add(i, 1)) {
        if (dict[i].count > num) {
            wall = dict[i].wall;
            num = dict[i].count;
        }
    }
    if (num == -1)
        wall = 2;
    for (i = 0; i < hash_n; i = cs_add(i, 1)) {
        size_t id;
        int rc;

        rc = tile_id_or_throw(w, hash_set[i].x, hash_set[i].y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] == 0)
            w->wall_type[id] = wall;
    }
    return 1;
}

static int fill_wall_holes_in_column(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t start_y, int32_t end_y)
{
    /* WorldGen.cs 5243-5263. */
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t i;
    int flag = 0;
    int rc;

    x = cs_clamp_i32(x, 2, cs_sub(cs_sub(max_x, 1), 2));
    if (start_y < 2)
        start_y = 2;
    if (end_y > cs_sub(max_y, 2))
        end_y = cs_sub(max_y, 2);
    for (i = start_y; i < end_y; i = cs_add(i, 1)) {
        size_t id;

        rc = tile_id_or_throw(sim->world, x, i, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->world->wall_type[id] == 0) {
            if (flag) {
                flag = 0;
                rc = fill_wall_holes_in_spot(sim, x, i, TR_P106_HOLE_CAP);
                if (rc < 0)
                    return rc;
            }
        } else {
            flag = 1;
        }
    }
    return TR_WG_OK;
}

static int fill_wall_holes_in_area(tr_worldgen_sim_t *sim, int32_t left,
                                   int32_t top, int32_t right, int32_t bottom)
{
    /* WorldGen.cs 5232-5241. */
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t num;
    int32_t num2;
    int32_t i;
    int rc;

    num = left;
    if (num < 0)
        num = 0;
    num2 = right;
    if (num2 > max_x)
        num2 = max_x;
    for (i = num; i <= num2; i = cs_add(i, 1)) {
        if (i >= 0 && i < max_x) {
            rc = fill_wall_holes_in_column(sim, i, top, bottom);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int try_killing_trees_above(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                   int32_t new_floor)
{
    /* WorldGen.cs 39834-39873. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int flag;
    int rc;

    if (new_floor < 0)
        return TR_WG_OK;
    if (!tr_worldgen_in_world_sim(sim, i, j, 2))
        return TR_WG_OK;
    rc = tile_id_or_throw(w, i, cs_sub(j, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    if (!tr_tile_sets_is_atree_trunk(type) && type != TR_TILE_P106_PALM)
        return TR_WG_OK;
    flag = 1;
    switch (type) {
    case TR_TILE_P106_MUSHROOM_STEM:
        flag = (new_floor == 70);
        break;
    case TR_TILE_P106_PALM:
        flag = tr_tile_sets_conversion_sand(new_floor);
        break;
    default:
        flag = tr_tile_sets_conversion_grass(new_floor)
            || tr_tile_sets_conversion_jungle_grass(new_floor)
            || tr_tile_sets_conversion_snow(new_floor);
        break;
    }
    if (flag) {
        switch (type) {
        case 583:
        case 584:
        case 585:
        case 586:
        case 587:
        case 588:
        case 589:
            flag = tr_worldgen_gem_tree_ground_test(new_floor);
            break;
        case 596:
        case 616:
            flag = tr_worldgen_vanity_tree_ground_test(new_floor);
            break;
        case 634:
            flag = tr_worldgen_ash_tree_ground_test(new_floor);
            break;
        default:
            break;
        }
    }
    if (!flag) {
        rc = tr_worldgen_kill_tile_basic(sim, i, cs_sub(j, 1));
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static int convert_purity(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t size)
{
    /* WorldGen.cs 39887-40604, conversionType 0 (purity). */
    tr_world_t *w = sim->world;
    int32_t k;
    int32_t l;
    int rc;

    for (k = cs_sub(i, size); k <= cs_add(i, size); k = cs_add(k, 1)) {
        for (l = cs_sub(j, size); l <= cs_add(j, size); l = cs_add(l, 1)) {
            size_t id;
            int32_t type;
            int32_t wall;
            int convert_wall;
            int convert_tile;
            int32_t adx;
            int32_t ady;

            if (!tr_worldgen_in_world_sim(sim, k, l, 1))
                continue;
            adx = k >= i ? cs_sub(k, i) : cs_sub(i, k);
            ady = l >= j ? cs_sub(l, j) : cs_sub(j, l);
            if (cs_add(adx, ady) >= 6)
                continue;
            rc = tile_id_or_throw(w, k, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            type = (int32_t)w->tile_type[id];
            wall = (int32_t)w->wall_type[id];
            convert_wall = (wall > 0);
            convert_tile = active_at(w, id);
            if (!convert_wall)
                goto skip_wall;
            if (w->wall_type[id] == 69 || w->wall_type[id] == 70
                || w->wall_type[id] == 81) {
                if ((double)l < sim->main_world_surface) {
                    if (tr_rng_next_max(&sim->gen_rand, 10, SITE_P106_CONVERT_W10)
                        == 0)
                        w->wall_type[id] = 65;
                    else
                        w->wall_type[id] = 63;
                } else {
                    w->wall_type[id] = 64;
                }
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_stone(wall) && wall != 1
                       && wall != 262 && wall != 274 && wall != 61
                       && wall != 185) {
                w->wall_type[id] = 1;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_stone(wall) && wall == 262) {
                w->wall_type[id] = 61;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_stone(wall) && wall == 274) {
                w->wall_type[id] = 185;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (tr_wall_sets_conversion_new_wall1(wall) && wall != 212) {
                w->wall_type[id] = 212;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 213) {
                w->wall_type[id] = 213;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 214) {
                w->wall_type[id] = 214;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 215) {
                w->wall_type[id] = 215;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (w->wall_type[id] == 80) {
                int32_t roll_a;
                int32_t roll_b;
                int first;

                roll_a = tr_rng_next_max(&sim->gen_rand, 3, SITE_P106_CONVERT_W3);
                first = ((double)l < sim->main_world_surface + 4.0
                         + (double)roll_a);
                if (!first) {
                    roll_b = tr_rng_next_max(&sim->gen_rand, 3,
                                             SITE_P106_CONVERT_W3);
                    first = ((double)l
                             > ((double)sim->identity.max_tiles_y
                                + sim->main_rock_layer)
                                   / 2.0
                                 - 3.0 + (double)roll_b);
                }
                if (first)
                    w->wall_type[id] = 15;
                else
                    w->wall_type[id] = 64;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_hardened_sand(wall)
                       && wall != 216) {
                w->wall_type[id] = 216;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 187) {
                w->wall_type[id] = 187;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            }
        skip_wall:
            if (!convert_tile)
                continue;
            if (w->tile_type[id] == 492) {
                rc = try_killing_trees_above(sim, k, l, 477);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 477;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_jungle_grass(type) && type != 60) {
                rc = try_killing_trees_above(sim, k, l, 60);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 60;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_grass(type) && type != 2
                       && type != 477) {
                rc = try_killing_trees_above(sim, k, l, 2);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 2;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_stone(type) && type != 1) {
                rc = try_killing_trees_above(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 1;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_sand(type) && type != 53) {
                rc = try_killing_trees_above(sim, k, l, 53);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 53;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_hardened_sand(type)
                       && type != 397) {
                w->tile_type[id] = 397;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_sandstone(type) && type != 396) {
                w->tile_type[id] = 396;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_ice(type) && type != 161) {
                rc = try_killing_trees_above(sim, k, l, 161);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 161;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_mushroom_grass(type)) {
                rc = try_killing_trees_above(sim, k, l, 60);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 60;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (w->tile_type[id] == 32 || w->tile_type[id] == 352) {
                rc = tr_worldgen_kill_tile_basic(sim, k, l);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int convert_hallow(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t size)
{
    /* WorldGen.cs 39887-40133, conversionType 2 (hallow). */
    tr_world_t *w = sim->world;
    int32_t k;
    int32_t l;
    int rc;

    for (k = cs_sub(i, size); k <= cs_add(i, size); k = cs_add(k, 1)) {
        for (l = cs_sub(j, size); l <= cs_add(j, size); l = cs_add(l, 1)) {
            size_t id;
            int32_t type;
            int32_t wall;
            int convert_wall;
            int convert_tile;
            int32_t adx;
            int32_t ady;

            if (!tr_worldgen_in_world_sim(sim, k, l, 1))
                continue;
            adx = k >= i ? cs_sub(k, i) : cs_sub(i, k);
            ady = l >= j ? cs_sub(l, j) : cs_sub(j, l);
            if (cs_add(adx, ady) >= 6)
                continue;
            rc = tile_id_or_throw(w, k, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            type = (int32_t)w->tile_type[id];
            wall = (int32_t)w->wall_type[id];
            convert_wall = (wall > 0);
            convert_tile = active_at(w, id);
            if (!convert_wall)
                goto skip_wall_hallow;
            if (tr_wall_sets_conversion_grass(wall) && wall != 70) {
                w->wall_type[id] = 70;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_stone(wall) && wall != 28) {
                w->wall_type[id] = 28;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_hardened_sand(wall)
                       && wall != 219) {
                w->wall_type[id] = 219;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 222) {
                w->wall_type[id] = 222;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall1(wall) && wall != 200) {
                w->wall_type[id] = 200;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 201) {
                w->wall_type[id] = 201;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 202) {
                w->wall_type[id] = 202;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 203) {
                w->wall_type[id] = 203;
                rc = tr_worldgen_square_wall_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            }
        skip_wall_hallow:
            if (!convert_tile)
                continue;
            if ((tr_worldgen_tbl_moss(type) || tr_tile_sets_conversion_stone(type))
                && type != 117) {
                rc = try_killing_trees_above(sim, k, l, 117);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 117;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_golf_grass(type) && type != 492) {
                rc = try_killing_trees_above(sim, k, l, 492);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 492;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_grass(type) && type != 109
                       && type != 492) {
                rc = try_killing_trees_above(sim, k, l, 109);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 109;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_ice(type) && type != 164) {
                rc = try_killing_trees_above(sim, k, l, 164);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 164;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_sand(type) && type != 116) {
                rc = try_killing_trees_above(sim, k, l, 116);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id] = 116;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_hardened_sand(type)
                       && type != 402) {
                w->tile_type[id] = 402;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_sandstone(type) && type != 403) {
                w->tile_type[id] = 403;
                rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (tr_tile_sets_conversion_thorn(type)) {
                rc = tr_worldgen_kill_tile_basic(sim, k, l);
                if (rc < 0)
                    return rc;
            }
            if (type == 59) {
                size_t n0;
                size_t n1;
                size_t n2;
                size_t n3;

                rc = tile_id_or_throw(w, cs_sub(k, 1), l, &n0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_or_throw(w, cs_add(k, 1), l, &n1);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_or_throw(w, k, cs_sub(l, 1), &n2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_or_throw(w, k, cs_add(l, 1), &n3);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[n0] == 109 || w->tile_type[n1] == 109
                    || w->tile_type[n2] == 109 || w->tile_type[n3] == 109) {
                    w->tile_type[id] = 0;
                    rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}

static int convert_sky_islands(tr_worldgen_sim_t *sim, int grow_trees)
{
    /* WorldGen.cs 14474-14505. convertType 2. */
    tr_world_t *w = sim->world;
    int32_t num = 0;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int32_t max_x = sim->identity.max_tiles_x;
    int rc;

    for (i = 20; (double)i < sim->main_world_surface; i = cs_add(i, 1)) {
        for (j = 20; j < cs_sub(max_x, 20); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, j, i))
                continue;
            id = tr_tile_id(w, j, i);
            if (active_at(w, id) && tr_tile_sets_clouds((int32_t)w->tile_type[id])) {
                num = i;
                break;
            }
        }
    }
    for (k = 20; k <= cs_sub(max_x, 20); k = cs_add(k, 1)) {
        for (l = 20; l < num; l = cs_add(l, 1)) {
            size_t id;
            size_t above;
            uint16_t above_type;
            int grown;

            if (!in_array(w, k, l) || !in_array(w, k, cs_sub(l, 1)))
                continue;
            id = tr_tile_id(w, k, l);
            above = tr_tile_id(w, k, cs_sub(l, 1));
            if (!(active_at(w, id) && w->tile_type[id] == 2))
                continue;
            if (w->tile_type[above] == 596 || w->tile_type[above] == 616) {
                rc = tr_worldgen_kill_tile_basic(sim, k, cs_sub(l, 1));
                if (rc < 0)
                    return rc;
            }
            rc = convert_hallow(sim, k, l, 1);
            if (rc != TR_WG_OK)
                return rc;
            above_type = w->tile_type[above];
            if ((uint32_t)(above_type - 82) <= 1u
                || (uint32_t)(above_type - 185) <= 2u || above_type == 227) {
                rc = tr_worldgen_kill_tile_basic(sim, k, cs_sub(l, 1));
                if (rc < 0)
                    return rc;
            }
            if (grow_trees
                && tr_rng_next_max(&sim->gen_rand, 3, SITE_P106_SKY_TREE) == 0) {
                grown = 0;
                rc = tr_worldgen_grow_tree(sim, k, l, &grown);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int paint_the_mushrooms(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 14223-14275. */
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(sim->identity.max_tiles_y, 20);
    uint8_t b;
    int32_t num3;
    int32_t k;
    int32_t l;
    int32_t max_x = sim->identity.max_tiles_x;

    b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 1, 13, SITE_P106_MUSH_PAINT);
    b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 1, 13, SITE_P106_MUSH_PAINT);
    num3 = 0;
    for (k = 20; k < cs_sub(max_x, 20); k = cs_add(k, 1)) {
        for (l = 20; l < num; l = cs_add(l, 1)) {
            size_t id;
            uint16_t t;
            uint16_t wall;

            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            t = w->tile_type[id];
            wall = w->wall_type[id];
            if (active_at(w, id)
                && (t == 70 || t == 578 || t == 190 || t == 71 || t == 528
                    || (t == 519 && w->state[id].frame_y == 90))) {
                set_tile_color(w, id, b);
                num3 = 10;
            }
            if (wall == 80 || wall == 74) {
                set_wall_color(w, id, b);
                num3 = 10;
            }
        }
        num3 = cs_sub(num3, 1);
        if (num3 == 0) {
            b = (uint8_t)cs_add((int32_t)b,
                                tr_rng_next_range(&sim->gen_rand, 1, 3,
                                                  SITE_P106_MUSH_STEP));
            if (b > 12)
                b = 1;
        }
    }
    return TR_WG_OK;
}

static int paint_the_trees(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 14277-14303. */
    tr_world_t *w = sim->world;
    int32_t num = 20;
    uint8_t b;
    int flag = 0;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 1, 13, SITE_P106_TREE_PAINT);
    for (i = 20; i < cs_sub(max_x, 20); i = cs_add(i, 1)) {
        int flag2 = 0;

        for (j = num; j < cs_sub(max_y, 20); j = cs_add(j, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = w->tile_type[id];
            if (active_at(w, id)
                && (t == 5 || t == 323 || t == 596 || t == 616)) {
                set_tile_color(w, id, b);
                flag2 = 1;
                flag = 1;
            }
        }
        if (flag && !flag2) {
            flag = 0;
            b = (uint8_t)cs_add((int32_t)b, 1);
            if (b > 12)
                b = 1;
        }
    }
    return TR_WG_OK;
}

static int paint_the_sand(tr_worldgen_sim_t *sim, uint8_t tile_paint)
{
    /* WorldGen.cs 14305-14331. wallPaintColor unused; walls use tile color. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 20; i < cs_sub(max_x, 20); i = cs_add(i, 1)) {
        for (j = 20; j < cs_sub(max_y, 20); j = cs_add(j, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = w->tile_type[id];
            if (active_at(w, id) && (t == 53 || t == 396 || t == 397)) {
                set_tile_color(w, id, tile_paint);
                if ((double)j > sim->main_world_surface) {
                    size_t a1;
                    size_t a2;
                    size_t b1;
                    size_t b2;

                    a1 = tr_tile_id(w, i, cs_sub(j, 1));
                    a2 = tr_tile_id(w, i, cs_sub(j, 2));
                    b1 = tr_tile_id(w, i, cs_add(j, 1));
                    b2 = tr_tile_id(w, i, cs_add(j, 2));
                    if (w->tile_type[a1] == 165 || w->tile_type[a1] == 185
                        || w->tile_type[a1] == 186 || w->tile_type[a1] == 187)
                        set_tile_color(w, a1, tile_paint);
                    if (w->tile_type[a2] == 165 || w->tile_type[a2] == 185
                        || w->tile_type[a2] == 186 || w->tile_type[a2] == 187)
                        set_tile_color(w, a2, tile_paint);
                    if (w->tile_type[b1] == 165)
                        set_tile_color(w, b1, tile_paint);
                    if (w->tile_type[b2] == 165)
                        set_tile_color(w, b2, tile_paint);
                }
            }
            if (w->wall_type[id] == 187 || w->wall_type[id] == 216)
                set_wall_color(w, id, tile_paint);
        }
    }
    return TR_WG_OK;
}

static int paint_the_pyramids(tr_worldgen_sim_t *sim, uint8_t tile_paint,
                              uint8_t wall_paint)
{
    /* WorldGen.cs 14360-14372. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) && w->tile_type[id] == 151)
                set_tile_color(w, id, tile_paint);
            if (w->wall_type[id] == 34)
                set_wall_color(w, id, wall_paint);
        }
    }
    return TR_WG_OK;
}

static int paint_the_temple(tr_worldgen_sim_t *sim, uint8_t tile_paint,
                            uint8_t wall_paint)
{
    /* WorldGen.cs 14374-14398. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;
            int flag;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id)) {
                flag = 0;
                if (w->tile_type[id] == 226)
                    flag = 1;
                if (w->tile_type[id] == 137) {
                    int32_t fy = (int32_t)w->state[id].frame_y / 18;

                    if (fy >= 1 && fy <= 4)
                        flag = 1;
                }
                if (flag)
                    set_tile_color(w, id, tile_paint);
            }
            if (w->wall_type[id] == 87)
                set_wall_color(w, id, wall_paint);
        }
    }
    return TR_WG_OK;
}

static int paint_the_clouds(tr_worldgen_sim_t *sim, uint8_t tile_paint,
                            uint8_t wall_paint)
{
    /* WorldGen.cs 14400-14412. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = w->tile_type[id];
            if (active_at(w, id) && (t == 189 || t == 196 || t == 460))
                set_tile_color(w, id, tile_paint);
            if (w->wall_type[id] == 73)
                set_wall_color(w, id, wall_paint);
        }
    }
    return TR_WG_OK;
}

static int paint_the_dungeon(tr_worldgen_sim_t *sim, uint8_t tile_paint,
                             uint8_t wall_paint)
{
    /* WorldGen.cs 14414-14434. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = w->tile_type[id];
            if (active_at(w, id)) {
                if (tr_tile_sets_main_tile_dungeon((int32_t)t)
                    || tr_tile_sets_cracked_bricks((int32_t)t))
                    set_tile_color(w, id, tile_paint);
                if (t == 19) {
                    int32_t fy = (int32_t)w->state[id].frame_y / 18;

                    if (fy >= 6 && fy <= 12)
                        set_tile_color(w, id, tile_paint);
                }
            }
            if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id]))
                set_wall_color(w, id, wall_paint);
        }
    }
    return TR_WG_OK;
}

static void get_vine_top(const tr_world_t *w, int32_t i, int32_t j, int32_t *x,
                         int32_t *y)
{
    /* WorldGen.cs 46121-46132. */
    *x = i;
    *y = j;
    if (!in_array(w, *x, *y))
        return;
    if (tr_tile_sets_is_vine((int32_t)w->tile_type[tr_tile_id(w, *x, *y)])) {
        while (*y > 20) {
            size_t id = tr_tile_id(w, *x, *y);

            if (!active_at(w, id)
                || !tr_tile_sets_is_vine((int32_t)w->tile_type[id]))
                break;
            *y = cs_sub(*y, 1);
            if (!in_array(w, *x, *y))
                break;
        }
    }
}

static int paint_the_living_trees(tr_worldgen_sim_t *sim, uint8_t tile_paint,
                                  uint8_t wall_paint)
{
    /* WorldGen.cs 14436-14472. */
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = w->tile_type[id];
            if (active_at(w, id)) {
                if (w->wall_type[id] == 244) {
                    set_tile_color(w, id, tile_paint);
                } else if (t == 192 || t == 191) {
                    set_tile_color(w, id, tile_paint);
                } else if (t == 52 || t == 382) {
                    int32_t vx;
                    int32_t vy;

                    get_vine_top(w, i, j, &vx, &vy);
                    if (in_array(w, vx, vy)
                        && w->tile_type[tr_tile_id(w, vx, vy)] == 192)
                        set_tile_color(w, id, tile_paint);
                } else if (t == 187) {
                    int32_t num = 0;
                    uint16_t walk = t;

                    while (walk == 187) {
                        num = cs_add(num, 1);
                        if (!in_array(w, i, cs_add(j, num)))
                            break;
                        walk = w->tile_type[tr_tile_id(w, i, cs_add(j, num))];
                    }
                    if (walk == 192)
                        set_tile_color(w, id, tile_paint);
                }
            }
            if (w->wall_type[id] == 244)
                set_wall_color(w, id, wall_paint);
        }
    }
    return TR_WG_OK;
}

static int counted_has(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;

    for (i = 0; i < sim->counted_tiles.count; i = cs_add(i, 1)) {
        if (sim->counted_tiles.x[i] == x && sim->counted_tiles.y[i] == y)
            return 1;
    }
    return 0;
}

static int shimmerator_next(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 22331-22346. */
    tr_world_t *w = sim->world;
    int solid;
    size_t id;
    int rc;

    if (!(sim->num_tile_count < sim->max_tile_count))
        return TR_WG_OK;
    if (x <= 1 || x >= cs_sub(sim->identity.max_tiles_x, 1) || y <= 1
        || y >= cs_sub(sim->identity.max_tiles_y, 1)) {
        sim->num_tile_count = sim->max_tile_count;
        return TR_WG_OK;
    }
    if (counted_has(sim, x, y))
        return TR_WG_OK;
    solid = tr_worldgen_solid_tile(sim, x, y, 0);
    if (solid < 0)
        return solid;
    id = tr_tile_id(w, x, y);
    if (!((!solid && !tile_shimmer(w, id) && w->liquid[id].amount > 0)
          || (active_at(w, id) && w->tile_type[id] == 56)))
        return TR_WG_OK;
    if (sim->counted_tiles.count >= TR_WG_COUNTED_TILES_CAP)
        return TR_WG_ERR_OVERFLOW;
    {
        int32_t n = sim->counted_tiles.count;

        sim->counted_tiles.x[n] = x;
        sim->counted_tiles.y[n] = y;
        sim->counted_tiles.val[n] = 1;
        sim->counted_tiles.count = cs_add(n, 1);
    }
    sim->num_tile_count = cs_add(sim->num_tile_count, 1);
    rc = shimmerator_next(sim, cs_sub(x, 1), y);
    if (rc != TR_WG_OK)
        return rc;
    rc = shimmerator_next(sim, cs_add(x, 1), y);
    if (rc != TR_WG_OK)
        return rc;
    rc = shimmerator_next(sim, x, cs_sub(y, 1));
    if (rc != TR_WG_OK)
        return rc;
    return shimmerator_next(sim, x, cs_add(y, 1));
}

static int shimminate(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 22311-22319. Insertion order. */
    tr_world_t *w = sim->world;
    int32_t i;
    int rc;

    for (i = 0; i < sim->counted_tiles.count; i = cs_add(i, 1)) {
        int32_t x = sim->counted_tiles.x[i];
        int32_t y = sim->counted_tiles.y[i];
        size_t id;
        uint16_t t;

        if (!in_array(w, x, y))
            continue;
        id = tr_tile_id(w, x, y);
        set_liquid_type(w, id, (uint8_t)TR_LIQUID_SHIMMER);
        w->liquid[id].amount = 255;
        t = w->tile_type[id];
        if (t == 5 || t == 56
            || (tr_tile_sets_main_tile_cut((int32_t)t) && t != 28)) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int shimmerator(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 22322-22328. */
    int rc;

    sim->num_tile_count = 0;
    sim->counted_tiles.count = 0;
    rc = shimmerator_next(sim, x, y);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->num_tile_count > 0 && sim->num_tile_count < sim->max_tile_count)
        return shimminate(sim);
    return TR_WG_OK;
}

static int finish_tenth_anniversary_world(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 14189-14221. */
    int rc;
    int32_t i;
    int32_t j;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    tr_world_t *w = sim->world;

    if (!sim->identity.remix) {
        if (!sim->identity.for_the_worthy && !sim->identity.drunk) {
            rc = convert_sky_islands(sim, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = paint_the_dungeon(sim, 24, 24);
        if (rc != TR_WG_OK)
            return rc;
        rc = paint_the_living_trees(sim, 12, 12);
        if (rc != TR_WG_OK)
            return rc;
        rc = paint_the_temple(sim, 10, 5);
        if (rc != TR_WG_OK)
            return rc;
        rc = paint_the_clouds(sim, 12, 12);
        if (rc != TR_WG_OK)
            return rc;
        rc = paint_the_sand(sim, 7);
        if (rc != TR_WG_OK)
            return rc;
        rc = paint_the_pyramids(sim, 12, 12);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = paint_the_trees(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = paint_the_mushrooms(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (!sim->identity.for_the_worthy) {
        for (i = 50; i < cs_sub(max_x, 50); i = cs_add(i, 1)) {
            for (j = 50; j < cs_sub(max_y, 50); j = cs_add(j, 1)) {
                size_t id;

                if (!in_array(w, i, j))
                    continue;
                id = tr_tile_id(w, i, j);
                if (tr_rng_next_max(&sim->gen_rand, 4, SITE_P106_BOULDER) == 0
                    && active_at(w, id) && w->tile_type[id] == 138
                    && w->state[id].frame_x == 0
                    && w->state[id].frame_y == 0) {
                    size_t a;
                    size_t b;
                    size_t c;

                    a = tr_tile_id(w, i, cs_add(j, 1));
                    b = tr_tile_id(w, cs_add(i, 1), j);
                    c = tr_tile_id(w, cs_add(i, 1), cs_add(j, 1));
                    w->tile_type[id] = 665;
                    w->tile_type[a] = 665;
                    w->tile_type[b] = 665;
                    w->tile_type[c] = 665;
                }
            }
        }
        rc = tr_worldgen_improve_all_chest_contents(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int shimmer_remove_water(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 22077-22093. */
    tr_world_t *w = sim->world;
    double sx = sim->shimmer_position.x;
    double sy = sim->shimmer_position.y;
    int32_t num = 150;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;
    int32_t j;
    int rc;

    if (!sim->generating_world)
        return TR_WG_OK;
    rc = conv_i32(sx, &num2);
    if (rc != TR_WG_OK)
        return rc;
    num2 = cs_sub(num2, num);
    rc = conv_i32(sx, &num3);
    if (rc != TR_WG_OK)
        return rc;
    num3 = cs_add(num3, num);
    rc = conv_i32(sy, &num4);
    if (rc != TR_WG_OK)
        return rc;
    num4 = cs_sub(num4, num);
    rc = conv_i32(sy, &num5);
    if (rc != TR_WG_OK)
        return rc;
    num5 = cs_add(num5, num / 2);
    for (i = num4; i <= num5; i = cs_add(i, 1)) {
        for (j = num2; j <= num3; j = cs_add(j, 1)) {
            int32_t ix;
            int32_t iy;
            double dx;
            double dy;
            int32_t dist;

            if (!tr_worldgen_in_world_sim(sim, j, i, 0))
                continue;
            rc = conv_i32(sx, &ix);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(sy, &iy);
            if (rc != TR_WG_OK)
                return rc;
            dx = (double)(j >= ix ? cs_sub(j, ix) : cs_sub(ix, j));
            dy = (double)(i >= iy ? cs_sub(i, iy) : cs_sub(iy, i));
            dist = tr_f64_to_i32(sqrt(pow(dx, 2.0) + pow(dy, 2.0)));
            if (dist < num && !tile_shimmer(w, tr_tile_id(w, j, i)))
                w->liquid[tr_tile_id(w, j, i)].amount = 0;
        }
    }
    return TR_WG_OK;
}

static void tiles_ignore_water(tr_worldgen_sim_t *sim, int ignore)
{
    /* Liquid.cs 45-50. */
    uint8_t v = ignore ? 0 : 1;

    sim->tile_solid[138] = v;
    sim->tile_solid[484] = v;
    sim->tile_solid[546] = v;
}

static int shimmer_clean_up(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 21997-22075. */
    tr_world_t *w = sim->world;
    int32_t num = 120;
    int32_t num2 = 90;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int32_t j;
    int32_t num8;
    int32_t num9;
    uint8_t b;
    int32_t sx_i;
    int32_t sy_i;
    int rc;

    rc = shimmer_remove_water(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->shimmer_position.x, &sx_i);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->shimmer_position.y, &sy_i);
    if (rc != TR_WG_OK)
        return rc;
    num3 = cs_sub(sx_i, num);
    num4 = cs_add(sx_i, num);
    num5 = cs_sub(sy_i, num);
    num6 = cs_add(sy_i, num);
    for (i = num5; i <= num6; i = cs_add(i, 1)) {
        for (j = num3; j <= num4; j = cs_add(j, 1)) {
            double ax;
            double ay;
            int32_t num7;
            size_t id;

            ax = fabs((double)j - sim->shimmer_position.x);
            ay = fabs((double)i - sim->shimmer_position.y);
            num7 = tr_f64_to_i32(sqrt(pow(ax, 2.0) + pow(ay, 2.0)));
            if (in_array(w, j, i)) {
                id = tr_tile_id(w, j, i);
                if (num7 < num) {
                    if (w->tile_type[id] == 22 || w->tile_type[id] == 204)
                        w->tile_type[id] = 1;
                    if (w->tile_type[id] == 51 || w->tile_type[id] == 56
                        || w->tile_type[id] == 229 || w->tile_type[id] == 230
                        || w->tile_type[id] == 659)
                        set_active(w, id, 0);
                    if (tr_tile_sets_conversion_moss((int32_t)w->tile_type[id]))
                        w->tile_type[id] = 1;
                    if (w->tile_type[id] == 184)
                        set_active(w, id, 0);
                }
            }
            if (!((double)i > sim->shimmer_position.y)) {
                ax = fabs((double)j - sim->shimmer_position.x)
                    * (1.0 + tr_rng_next_double(&sim->gen_rand, SITE_P106_SHIMMER)
                                  * 0.02);
                ay = fabs((double)i - sim->shimmer_position.y) * 1.4
                    * (1.0 + tr_rng_next_double(&sim->gen_rand, SITE_P106_SHIMMER)
                                  * 0.02);
            } else {
                ax = fabs((double)j - sim->shimmer_position.x)
                    * (1.0 + tr_rng_next_double(&sim->gen_rand, SITE_P106_SHIMMER)
                                  * 0.02);
                ay = fabs((double)i - sim->shimmer_position.y) * 1.2
                    * (1.0 + tr_rng_next_double(&sim->gen_rand, SITE_P106_SHIMMER)
                                  * 0.02);
            }
            num7 = tr_f64_to_i32(sqrt(pow(ax, 2.0) + pow(ay, 2.0)));
            if (num7 < num2) {
                rc = convert_purity(sim, j, i, 3);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    num8 = sx_i;
    num9 = sy_i;
    b = 127;
    tiles_ignore_water(sim, 1);
    while (1) {
        size_t id;

        rc = tile_id_or_throw(w, num8, num9, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!(w->liquid[id].amount <= b || !tile_shimmer(w, id)))
            break;
        while (1) {
            rc = tile_id_or_throw(w, num8, num9, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                break;
            w->liquid[id].amount = b;
            set_liquid_type(w, id, (uint8_t)TR_LIQUID_SHIMMER);
            num8 = cs_sub(num8, 1);
        }
        for (num8 = sx_i;; num8 = cs_add(num8, 1)) {
            rc = tile_id_or_throw(w, num8, num9, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                break;
            w->liquid[id].amount = b;
            set_liquid_type(w, id, (uint8_t)TR_LIQUID_SHIMMER);
        }
        num8 = sx_i;
        num9 = cs_add(num9, 1);
        b = 255;
        rc = tile_id_or_throw(w, num8, num9, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            break;
    }

    /* WorldGen.cs 22053-22066. tilesIgnoreWater still true. */
    if (sim->identity.tenth_anniversary) {
        int32_t num10 = 170;
        int32_t k;
        int32_t l;
        int32_t y_lo;
        int32_t y_hi;
        int32_t sx;
        int32_t sy;

        rc = conv_i32(sim->shimmer_position.x, &sx);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(sim->shimmer_position.y, &sy);
        if (rc != TR_WG_OK)
            return rc;
        y_lo = cs_add(sy, 40);
        y_hi = cs_sub(cs_sub(sim->identity.max_tiles_y, 330), 100);
        for (k = cs_sub(sx, num10);
             (double)k <= sim->shimmer_position.x + (double)num10;
             k = cs_add(k, 1)) {
            for (l = y_lo; l < y_hi; l = cs_add(l, 1)) {
                size_t id;

                if (!in_array(w, k, l))
                    continue;
                id = tr_tile_id(w, k, l);
                if (w->tile_type[id] == 375 || w->tile_type[id] == 374
                    || w->tile_type[id] == 373)
                    set_active(w, id, 0);
                if (w->liquid[id].amount > 0 && !tile_shimmer(w, id)) {
                    rc = shimmerator(sim, k, l);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    tiles_ignore_water(sim, 0);
    {
        int32_t m;
        int32_t n;
        int32_t x_hi = cs_sub(sim->identity.max_tiles_x, 10);
        int32_t y_hi = cs_sub(sim->identity.max_tiles_y, 10);

        for (m = 10; m < x_hi; m = cs_add(m, 1)) {
            for (n = 10; n < y_hi; n = cs_add(n, 1)) {
                size_t id = tr_tile_id(w, m, n);

                if (w->liquid[id].amount > 0 && tile_shimmer(w, id)
                    && w->tile_type[id] == TR_TILE_P106_TREE) {
                    rc = tr_worldgen_kill_tile_basic(sim, m, n);
                    if (rc < 0)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}

static int angler_quest_swap(tr_worldgen_sim_t *sim)
{
    /* Main.cs 3422-3488. netMode is 0 during worldgen. */
    int flag;
    int flag2;
    int hard_mode = 0;
    int32_t try_count = 0;
    int32_t quest;
    int32_t num;

    /* Worldgen has not defeated bosses and is not hardmode. */
    flag = 0;
    flag2 = 1;
    while (flag2) {
        try_count = cs_add(try_count, 1);
        if (try_count > 1000)
            break;
        flag2 = 0;
        quest = tr_rng_next_max(&sim->main_rand, 41, SITE_P106_ANGLER);
        num = k_angler_quest_ids[quest];
        if (num == 2454 && (!hard_mode || sim->crimson))
            flag2 = 1;
        if (num == 2457 && sim->crimson)
            flag2 = 1;
        if (num == 2462 && !hard_mode)
            flag2 = 1;
        if (num == 2463 && (!hard_mode || !sim->crimson))
            flag2 = 1;
        if (num == 2465 && !hard_mode)
            flag2 = 1;
        if (num == 2468 && !hard_mode)
            flag2 = 1;
        if (num == 2471 && !hard_mode)
            flag2 = 1;
        if (num == 2473 && !hard_mode)
            flag2 = 1;
        if (num == 2477 && !sim->crimson)
            flag2 = 1;
        if (num == 2480 && !hard_mode)
            flag2 = 1;
        if (num == 2483 && !hard_mode)
            flag2 = 1;
        if (num == 2484 && !hard_mode)
            flag2 = 1;
        if (num == 2485 && sim->crimson)
            flag2 = 1;
        if ((num == 2476 || num == 2453 || num == 2473) && !flag)
            flag2 = 1;
    }
    (void)quest;
    return TR_WG_OK;
}

static uint16_t harden_loose(uint16_t type)
{
    switch (type) {
    case 53:
        return 397;
    case 112:
        return 398;
    case 234:
        return 399;
    case 224:
        return 147;
    case 123:
        return 1;
    default:
        return type;
    }
}

static int is_loose_sand(uint16_t type)
{
    return type == 53 || type == 112 || type == 234 || type == 224
        || type == 123;
}

static int p106_solid_table(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= sim->tile_solid_len)
        return TR_WG_ERR_RANGE;
    return sim->tile_solid[type] ? 1 : 0;
}

static int p106_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= sim->tile_solid_top_len)
        return TR_WG_ERR_RANGE;
    return sim->tile_solid_top[type] ? 1 : 0;
}

static int kill_if_type(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        uint16_t type)
{
    tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (w->tile_type[id] != type)
        return TR_WG_OK;
    return tr_worldgen_kill_tile_basic(sim, x, y);
}

/* WorldGen.cs 15108-15193 FinishDrunkGen. */
static int finish_drunk_gen(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t color;
    int32_t i;
    int32_t j;
    int32_t num3;
    uint8_t b = (uint8_t)TR_P106_DRUNK_LIHZARD_PAINT;

    color = tr_rng_next_range(&sim->gen_rand, 13, 25, SITE_P106_DRUNK_COLOR);
    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id;
            uint16_t type;

            if (!in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (!active_at(w, id)
                || !tr_tile_sets_main_tile_dungeon((int32_t)w->tile_type[id]))
                continue;
            type = w->tile_type[id];
            if (type == 44u) {
                color = tr_rng_next_range(&sim->gen_rand, 13, 15,
                                          SITE_P106_DRUNK_PINK);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P106_DRUNK_PINK_ALT)
                    == 0)
                    color = tr_rng_next_range(&sim->gen_rand, 23, 25,
                                              SITE_P106_DRUNK_PINK_HI);
            }
            if (type == 43u)
                color = tr_rng_next_range(&sim->gen_rand, 15, 19,
                                          SITE_P106_DRUNK_GREEN);
            if (type == 41u)
                color = tr_rng_next_range(&sim->gen_rand, 19, 23,
                                          SITE_P106_DRUNK_BLUE);
        }
    }
    for (i = 10; i < cs_sub(max_x, 10); i = cs_add(i, 1)) {
        for (j = 10; j < cs_sub(max_y, 10); j = cs_add(j, 1)) {
            size_t id;
            uint16_t type;
            int flag2 = 0;
            int32_t m;
            int32_t n;

            if (!in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            type = w->tile_type[id];
            if (active_at(w, id)
                && (tr_tile_sets_main_tile_dungeon((int32_t)type)
                    || tr_tile_sets_cracked_bricks((int32_t)type)))
                set_tile_color(w, id, (uint32_t)color);
            if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id]))
                set_wall_color(w, id, (uint32_t)TR_P106_DRUNK_WALL_PAINT);
            /* WorldGen.cs 15143-15166: type 60 / 226 / 137 only when active.
             * 15168 wall 87 paint is outside that block, including empty cells. */
            if (active_at(w, id)) {
                if (type == 60u) {
                    for (m = cs_sub(i, 1); m <= cs_add(i, 1); m = cs_add(m, 1)) {
                        for (n = cs_sub(j, 1); n <= cs_add(j, 1);
                             n = cs_add(n, 1)) {
                            size_t nid;
                            uint16_t nt;

                            if (!in_array(w, m, n))
                                return TR_WG_ERR_RANGE;
                            nid = tr_tile_id(w, m, n);
                            nt = w->tile_type[nid];
                            if (nt == 147u || nt == 161u)
                                w->tile_type[nid] = 59;
                        }
                    }
                }
                if (type == 226u)
                    flag2 = 1;
                if (type == 137u) {
                    int32_t num2 = (int32_t)w->state[id].frame_y / 18;

                    if (num2 >= 1 && num2 <= 4)
                        flag2 = 1;
                }
                if (flag2)
                    set_tile_color(w, id, (uint32_t)b);
            }
            if (w->wall_type[id] == 87u)
                set_wall_color(w, id, (uint32_t)b);
        }
    }
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    for (num3 = 0; num3 < TR_WG_CHEST_CAP; num3 = cs_add(num3, 1)) {
        tr_worldgen_chest_slot_t *ch;
        int32_t num4;

        ch = &sim->chests->chests[num3];
        if (!ch->occupied)
            break;
        if (tr_rng_next_max(&sim->gen_rand, 15, SITE_P106_DRUNK_CHEST_A) == 0
            && ch->item[1].stack != 0) {
            for (num4 = 1; num4 < TR_WG_CHEST_ITEMS; num4 = cs_add(num4, 1)) {
                if (ch->item[num4].stack == 0) {
                    ch->item[num4].type = TR_ITEM_JOJA_COLA;
                    ch->item[num4].stack = 1;
                    ch->item[num4].prefix = 0;
                    break;
                }
            }
        }
        if (tr_rng_next_max(&sim->gen_rand, 30, SITE_P106_DRUNK_CHEST_B) != 0
            || ch->item[1].stack == 0)
            continue;
        for (num4 = 1; num4 < TR_WG_CHEST_ITEMS; num4 = cs_add(num4, 1)) {
            if (ch->item[num4].stack == 0) {
                ch->item[num4].type = TR_ITEM_ALE;
                ch->item[num4].stack = 1;
                ch->item[num4].prefix = 0;
                break;
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 14804-14930 FinishGetGoodWorld. */
static int finish_get_good_world(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t surf_i;
    int32_t num;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int32_t m;
    int32_t n;
    int32_t num3;
    int32_t num4;
    uint8_t b;
    int flag;
    int rc;

    rc = conv_i32(sim->main_world_surface, &surf_i);
    if (rc != TR_WG_OK)
        return rc;
    num = 0;
    /* WorldGen.cs 14807-14814: last cloud row in [20, worldSurface). */
    for (i = 20; i < surf_i; i = cs_add(i, 1)) {
        for (j = 20; j < cs_sub(max_x, 20); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, j, i))
                continue;
            id = tr_tile_id(w, j, i);
            if (active_at(w, id)
                && tr_tile_sets_clouds((int32_t)w->tile_type[id])) {
                num = i;
                break;
            }
        }
    }
    b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 13, 25, SITE_P106_GOOD_B0);
    /* WorldGen.cs 14817-14838: flag is never set; scan every column. */
    for (k = 0; k < max_x; k = cs_add(k, 1)) {
        flag = 0;
        for (l = 0; l < max_y; l = cs_add(l, 1)) {
            size_t id;
            uint16_t t;

            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            t = w->tile_type[id];
            if (!active_at(w, id)
                || !tr_tile_sets_main_tile_dungeon((int32_t)t))
                continue;
            if (t == 44) {
                b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 13, 15,
                                               SITE_P106_GOOD_B44A);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P106_GOOD_B44B)
                    == 0)
                    b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 23, 25,
                                                   SITE_P106_GOOD_B44C);
            }
            if (t == 43)
                b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 15, 19,
                                               SITE_P106_GOOD_B43);
            if (t == 41)
                b = (uint8_t)tr_rng_next_range(&sim->gen_rand, 19, 23,
                                               SITE_P106_GOOD_B41);
        }
        if (flag)
            break;
    }
    for (m = 0; m < max_x; m = cs_add(m, 1)) {
        for (n = 5; n < cs_sub(max_y, 5); n = cs_add(n, 1)) {
            size_t id;
            size_t above;
            uint16_t t;
            int flag2;

            if (!in_array(w, m, n))
                continue;
            id = tr_tile_id(w, m, n);
            t = w->tile_type[id];
            if (active_at(w, id)
                && (tr_tile_sets_main_tile_dungeon((int32_t)t)
                    || tr_tile_sets_cracked_bricks((int32_t)t)))
                set_tile_color(w, id, b);
            if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id]))
                set_wall_color(w, id, b);
            if (active_at(w, id)) {
                flag2 = 0;
                if (t == 226)
                    flag2 = 1;
                if (t == 137) {
                    int32_t num2 = (int32_t)w->state[id].frame_y / 18;

                    if (num2 >= 1 && num2 <= 4)
                        flag2 = 1;
                }
                if (flag2)
                    set_tile_color(w, id, 17);
            }
            if (w->wall_type[id] == 87)
                set_wall_color(w, id, 25);
            if (!active_at(w, id))
                continue;
            t = w->tile_type[id];
            if (!sim->identity.remix && t == 57
                && tr_rng_next_max(&sim->gen_rand, 15, SITE_P106_GOOD_ASH)
                    == 0) {
                if (in_array(w, m, cs_sub(n, 1))) {
                    above = tr_tile_id(w, m, cs_sub(n, 1));
                    if (w->tile_type[above] == 57)
                        set_active(w, id, 0);
                }
                w->liquid[id].amount = 255;
                liquid_lava(w, id, 1);
            }
            if (n < num && w->tile_type[id] == 2) {
                if (sim->crimson)
                    w->tile_type[id] = 199;
                else
                    w->tile_type[id] = 23;
                if (in_array(w, m, cs_sub(n, 1))) {
                    above = tr_tile_id(w, m, cs_sub(n, 1));
                    if (w->tile_type[above] == 3)
                        set_active(w, above, 0);
                    if (w->tile_type[above] == 73)
                        set_active(w, above, 0);
                }
                rc = kill_if_type(sim, m, cs_sub(n, 1), 27);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 596);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 616);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 82);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 83);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 186);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 187);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 185);
                if (rc != TR_WG_OK)
                    return rc;
                rc = kill_if_type(sim, m, cs_sub(n, 1), 227);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    for (num3 = 0; num3 < TR_WG_CHEST_CAP; num3 = cs_add(num3, 1)) {
        tr_worldgen_chest_slot_t *ch = &sim->chests->chests[num3];

        if (!ch->occupied)
            break;
        if (tr_rng_next_max(&sim->gen_rand, 10, SITE_P106_GOOD_CHEST) != 0
            || ch->item[1].stack == 0)
            continue;
        for (num4 = 1; num4 < TR_WG_CHEST_ITEMS; num4 = cs_add(num4, 1)) {
            if (ch->item[num4].stack == 0) {
                ch->item[num4].type = 678;
                ch->item[num4].stack = 1;
                ch->item[num4].prefix = 0;
                break;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_106_final_cleanup(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t surf_i;
    int32_t i;
    int32_t j;
    int32_t num15;
    int32_t num16;
    int32_t num17;
    int32_t min_value;
    int32_t min_value2;
    int32_t max_value;
    int32_t max_value2;
    int32_t num18;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = conv_i32(sim->main_world_surface, &surf_i);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 13853. */
    sim->tile_solid[TR_TILE_P106_ROLLING_CACTUS] = 0;

    /* WorldGen.cs 13854. Rectangle(0, 0, maxTilesX, (int)worldSurface). */
    rc = fill_wall_holes_in_area(sim, 0, 0, max_x, surf_i);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 13855-14045. */
    for (i = 0; i < max_x; i = cs_add(i, 1)) {
        for (j = 0; j < max_y; j = cs_add(j, 1)) {
            size_t id = tr_tile_id(w, i, j);
            uint16_t type = w->tile_type[id];
            int solid_below;
            size_t id_below;
            size_t id_above;

            solid_below = tr_worldgen_solid_tile(sim, i, cs_add(j, 1), 0);
            if (solid_below < 0)
                return solid_below;
            if (active_at(w, id) && !solid_below && is_loose_sand(type)) {
                int in_air;

                in_air = ((double)j < sim->main_world_surface + 10.0);
                if (in_air) {
                    rc = tile_id_or_throw(w, i, cs_add(j, 1), &id_below);
                    if (rc != TR_WG_OK)
                        return rc;
                    in_air = !active_at(w, id_below)
                        && w->wall_type[id_below] != TR_WALL_LIVING_WOOD
                        && !tr_worldgen_ocean_depths(sim, i, j);
                }
                if (in_air) {
                    int32_t num = 10;
                    int32_t num2 = cs_add(j, 1);
                    int32_t k;

                    for (k = num2; k < cs_add(num2, 10); k = cs_add(k, 1)) {
                        size_t kid;

                        rc = tile_id_or_throw(w, i, k, &kid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, kid)
                            && w->tile_type[kid] == TR_TILE_P106_MINECART) {
                            num = 0;
                            break;
                        }
                    }
                    while (1) {
                        size_t id2;
                        size_t id_prev;

                        rc = tile_id_or_throw(w, i, num2, &id2);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, id2) || num <= 0
                            || num2 >= cs_sub(max_y, 50))
                            break;
                        rc = tile_id_or_throw(w, i, cs_sub(num2, 1), &id_prev);
                        if (rc != TR_WG_OK)
                            return rc;
                        set_slope0_half0(w, id_prev);
                        set_active(w, id2, 1);
                        w->tile_type[id2] = w->tile_type[id];
                        set_slope0_half0(w, id2);
                        num2 = cs_add(num2, 1);
                        num = cs_sub(num, 1);
                    }
                    {
                        size_t id2;

                        rc = tile_id_or_throw(w, i, num2, &id2);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (num == 0 && !active_at(w, id2)) {
                            uint16_t ht = harden_loose(w->tile_type[id]);

                            w->tile_type[id2] = ht;
                            set_active(w, id2, 1);
                        } else if (active_at(w, id2)) {
                            int st = p106_solid_table(sim,
                                                      (int32_t)w->tile_type[id2]);
                            int top = p106_solid_top(sim,
                                                     (int32_t)w->tile_type[id2]);

                            if (st < 0)
                                return st;
                            if (top < 0)
                                return top;
                            if (st && !top)
                                set_slope0_half0(w, id2);
                        }
                    }
                } else {
                    rc = tile_id_or_throw(w, i, cs_add(j, 1), &id_below);
                    if (rc != TR_WG_OK)
                        return rc;
                    {
                        int st = p106_solid_table(sim,
                                                  (int32_t)w->tile_type[id_below]);
                        int top = p106_solid_top(sim,
                                                 (int32_t)w->tile_type[id_below]);

                        if (st < 0)
                            return st;
                        if (top < 0)
                            return top;
                        if (st && !top
                            && (tile_top_slope(w, id_below)
                                || tile_half_brick(w, id_below))) {
                            set_slope0_half0(w, id_below);
                        } else {
                            w->tile_type[id] = harden_loose(w->tile_type[id]);
                        }
                    }
                }
                if (j >= 1) {
                    rc = tile_id_or_throw(w, i, cs_sub(j, 1), &id_above);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->tile_type[id_above] == TR_TILE_P106_PALM) {
                        rc = tr_worldgen_tile_frame(sim, i, cs_sub(j, 1), 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                } else {
                    return TR_WG_ERR_RANGE;
                }
            }

            if ((w->wall_type[id] == TR_WALL_SANDSTONE
                 || w->wall_type[id] == TR_WALL_HARDENED_SAND)
                && w->liquid[id].amount > 0 && !sim->identity.remix) {
                w->liquid[id].amount = 255;
                liquid_lava(w, id, 1);
            }

            type = w->tile_type[id];
            if (type == TR_TILE_P106_ANTLION_EGGS || type == TR_TILE_P106_LARGE_PILE2
                || type == TR_TILE_P106_STALACTITE) {
                rc = tr_worldgen_tile_frame(sim, i, j, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (w->tile_type[id] == TR_TILE_P106_POT) {
                rc = tr_worldgen_tile_frame(sim, i, j, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (w->tile_type[id] == TR_TILE_P106_CLOSED_DOOR
                || w->tile_type[id] == TR_TILE_P106_OPEN_DOOR) {
                rc = tr_worldgen_tile_frame(sim, i, j, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (w->tile_type[id] == TR_TILE_P106_ALTAR) {
                rc = tr_worldgen_tile_frame(sim, i, j, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (tr_tile_sets_is_atree_trunk((int32_t)w->tile_type[id])
                || w->tile_type[id] == TR_TILE_P106_PALM) {
                rc = tr_worldgen_tile_frame(sim, i, j, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (w->tile_type[id] == TR_TILE_P106_DART_TRAP)
                set_slope0_half0(w, id);

            if (active_at(w, id)
                && tr_tile_sets_boulders((int32_t)w->tile_type[id])) {
                int32_t num3 = (int32_t)w->state[id].frame_x / 18;
                int32_t num4 = cs_sub(i, num3);
                int32_t num5 = (int32_t)w->state[id].frame_y / 18;
                int32_t num6 = cs_sub(j, num5);
                int flag = 0;
                int32_t l;

                for (l = 0; l < 2; l = cs_add(l, 1)) {
                    size_t tid;
                    int32_t m;

                    rc = tile_id_or_throw(w, cs_add(num4, l), cs_sub(num6, 1),
                                          &tid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, tid)
                        && w->tile_type[tid] == TR_TILE_P106_ALTAR) {
                        flag = 1;
                        break;
                    }
                    for (m = 0; m < 2; m = cs_add(m, 1)) {
                        int32_t num7 = cs_add(num4, l);
                        int32_t num8 = cs_add(num6, m);
                        size_t nid;

                        rc = tile_id_or_throw(w, num7, num8, &nid);
                        if (rc != TR_WG_OK)
                            return rc;
                        set_active(w, nid, 1);
                        set_slope0_half0(w, nid);
                        w->tile_type[nid] = w->tile_type[id];
                        w->state[nid].frame_x = (int16_t)(l * 18);
                        w->state[nid].frame_y = (int16_t)(m * 18);
                    }
                }
                if (flag) {
                    uint16_t repl = 0;
                    int32_t n;
                    int32_t num9;

                    if (w->tile_type[id] == TR_TILE_P106_ROLLING_CACTUS)
                        repl = 397;
                    for (n = 0; n < 2; n = cs_add(n, 1)) {
                        for (num9 = 0; num9 < 2; num9 = cs_add(num9, 1)) {
                            int32_t num10 = cs_add(num4, n);
                            int32_t num11 = cs_add(num6, num9);
                            size_t nid;

                            rc = tile_id_or_throw(w, num10, num11, &nid);
                            if (rc != TR_WG_OK)
                                return rc;
                            set_active(w, nid, 1);
                            set_slope0_half0(w, nid);
                            w->tile_type[nid] = repl;
                            w->state[nid].frame_x = 0;
                            w->state[nid].frame_y = 0;
                        }
                    }
                }
            }

            if (w->tile_type[id] == TR_TILE_P106_PALM && w->liquid[id].amount > 0) {
                rc = tr_worldgen_kill_tile_basic(sim, i, j);
                if (rc < 0)
                    return rc;
            }

            if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id])) {
                liquid_lava(w, id, 0);
                if (active_at(w, id)
                    && w->tile_type[id] == TR_TILE_P106_OBSIDIAN) {
                    rc = tr_worldgen_kill_tile_basic(sim, i, j);
                    if (rc < 0)
                        return rc;
                    liquid_lava(w, id, 0);
                    w->liquid[id].amount = 255;
                }
            }

            if (active_at(w, id) && w->tile_type[id] == TR_TILE_P106_MINECART) {
                int32_t num12 = 15;
                int32_t num13 = 1;
                int32_t num14 = j;

                while (cs_sub(j, num14) < num12) {
                    size_t lid;

                    rc = tile_id_or_throw(w, i, num14, &lid);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->liquid[lid].amount = 0;
                    num14 = cs_sub(num14, 1);
                }
                for (num14 = j; cs_sub(num14, j) < num13; num14 = cs_add(num14, 1)) {
                    size_t lid;

                    rc = tile_id_or_throw(w, i, num14, &lid);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->liquid[lid].amount = 0;
                }
            }

            if (active_at(w, id) && w->tile_type[id] == TR_TILE_P106_GOLF_TEE) {
                size_t below;

                rc = tile_id_or_throw(w, i, cs_add(j, 1), &below);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, below)) {
                    clear_everything(w, below);
                    set_active(w, below, 1);
                    w->tile_type[below] = TR_TILE_P106_GOLF_TEE;
                }
            }

            if (i > TR_P106_BEACH && i < cs_sub(max_x, TR_P106_BEACH)
                && (double)j < sim->main_world_surface
                && w->liquid[id].amount > 0 && w->liquid[id].amount < 255) {
                size_t left;
                size_t right;
                size_t down;

                rc = tile_id_or_throw(w, cs_sub(i, 1), j, &left);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_or_throw(w, cs_add(i, 1), j, &right);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_or_throw(w, i, cs_add(j, 1), &down);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->liquid[left].amount < 255 && w->liquid[right].amount < 255
                    && w->liquid[down].amount < 255
                    && !tr_tile_sets_clouds((int32_t)w->tile_type[left])
                    && !tr_tile_sets_clouds((int32_t)w->tile_type[right])
                    && !tr_tile_sets_clouds((int32_t)w->tile_type[down]))
                    w->liquid[id].amount = 0;
            }
        }
    }

    /* WorldGen.cs 14047-14090. GetWorldSize 2484-2493. */
    num15 = 0;
    num16 = 3;
    if (max_x <= 4200)
        num16 = 3;
    else if (max_x <= 6400)
        num16 = 6;
    else
        num16 = 9;
    /* WorldGen.cs 14061-14062. */
    if (sim->identity.tenth_anniversary)
        num16 *= 5;
    num17 = 50;
    min_value = num17;
    min_value2 = num17;
    max_value = cs_sub(max_x, num17);
    max_value2 = cs_sub(max_y, 200);
    num18 = 3000;
    if (min_value > max_value || min_value2 > max_value2)
        return TR_WG_ERR_RANGE;
    while (num15 < num16) {
        int32_t num19;
        int32_t num20;
        size_t tid;
        int flag2;

        num18 = cs_sub(num18, 1);
        if (num18 <= 0)
            break;
        num19 = tr_rng_next_range(&sim->gen_rand, min_value, max_value,
                                  SITE_P106_DIRT_X);
        num20 = tr_rng_next_range(&sim->gen_rand, min_value2, max_value2,
                                  SITE_P106_DIRT_Y);
        rc = tile_id_or_throw(w, num19, num20, &tid);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, tid)) {
            flag2 = tr_tile_sets_dirt((int32_t)w->tile_type[tid]);
            if (flag2) {
                num15 = cs_add(num15, 1);
                clear_tile(w, tid);
                set_active(w, tid, 1);
                w->tile_type[tid] = TR_TILE_P106_DIRTIEST;
            }
        }
    }

    /* WorldGen.cs 14092-14110. remix/drunk/notTheBees stay fail-closed.
     * tenth FinishTenthAnniversaryWorld and getGood FinishGetGoodWorld. */
    if (sim->identity.tenth_anniversary) {
        rc = finish_tenth_anniversary_world(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (sim->identity.drunk) {
        rc = finish_drunk_gen(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (sim->identity.for_the_worthy) {
        rc = finish_get_good_world(sim);
        if (rc != TR_WG_OK)
            return rc;
    }

    rc = shimmer_clean_up(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 14113-14121. */
    sim->identity.not_the_bees = false;
    sim->identity.for_the_worthy = false;
    sim->no_tile_actions = false;
    sim->tile_solid[TR_TILE_P106_AETHERIUM] = 1;
    sim->tile_solid_659 = true;
    if ((int32_t)sim->cracked_type >= sim->tile_solid_len)
        return TR_WG_ERR_RANGE;
    sim->tile_solid[sim->cracked_type] = 1;
    sim->tile_solid[TR_TILE_P106_ROLLING_CACTUS] = 1;
    sim->gen = false;
    rc = angler_quest_swap(sim);
    if (rc != TR_WG_OK)
        return rc;
    sim->skip_framing_during_gen = false;
    return TR_WG_OK;
}
