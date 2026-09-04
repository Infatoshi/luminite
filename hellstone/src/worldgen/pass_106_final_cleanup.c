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
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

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
    SITE_P106_ANGLER = 10605
};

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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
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

    /* WorldGen.cs 14092-14110: secret finishers fail-closed above. */

    rc = shimmer_clean_up(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 14113-14121. */
    sim->identity.not_the_bees = false;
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
