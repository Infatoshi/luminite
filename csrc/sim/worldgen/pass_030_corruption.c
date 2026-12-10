#include "terraria/worldgen_pass_030_corruption.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_chasm_runner.h"
#include "terraria/worldgen_crim_biome.h"
#include "terraria/worldgen_place_3x2.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_spread_grass.h"

enum {
    TR_P30_JUNGLE = 60,
    TR_P30_SNOW = 147,
    TR_P30_ICE = 161,
    TR_P30_DIRT = 0,
    TR_P30_STONE = 1,
    TR_P30_GRASS = 2,
    TR_P30_SAND = 53,
    TR_P30_MUD = 59,
    TR_P30_SANDSTONE = 396,
    TR_P30_HARDENED_SAND = 397,
    TR_P30_CORRUPT_GRASS = 23,
    TR_P30_EBONSTONE = 25,
    TR_P30_ALTAR = 26,
    TR_P30_SHADOW_ORB = 31,
    TR_P30_EBONSAND = 112,
    TR_P30_PURPLE_ICE = 163,
    TR_P30_CRIMSON_GRASS = 199,
    TR_P30_CRIMSTONE_ICE = 200,
    TR_P30_CRIMSTONE = 203,
    TR_P30_CRIMSAND = 234,
    TR_P30_CORRUPT_HARDENED = 398,
    TR_P30_CRIMSON_HARDENED = 399,
    TR_P30_CORRUPT_SANDSTONE = 400,
    TR_P30_CRIMSON_SANDSTONE = 401,
    TR_P30_CORRUPT_JUNGLE = 661,
    TR_P30_CRIMSON_JUNGLE = 662,
    TR_P30_WALL_HARDENED_SAND = 216,
    TR_P30_WALL_SANDSTONE = 187,
    TR_P30_WALL_CORRUPT_HARDENED = 217,
    TR_P30_WALL_CRIMSON_HARDENED = 218,
    TR_P30_WALL_CORRUPT_SANDSTONE = 220,
    TR_P30_WALL_CRIMSON_SANDSTONE = 221,
    TR_P30_PAD = 10,
    TR_P30_EDGE = 500,
    TR_P30_DUNGEON_PAD = 100,
    TR_P30_SPAN = 200,
    TR_P30_SPAN_EXTRA = 100,
    TR_P30_SPAWN_HALF = 200,
    TR_P30_DUNGEON_SIDE = 400,
    TR_P30_CHASM_COOLDOWN = 20,
    TR_P30_SIDE_COOLDOWN = 30,
    TR_P30_ORB_RAD = 13,
    TR_P30_ORB_X_PAD = 10,
    TR_P30_ORB_Y_PAD = 50,
    TR_P30_ALTAR_MIN = 10,
    TR_P30_ALTAR_MAX = 15,
    TR_P30_ALTAR_NEAR = 3,
    TR_P30_ALTAR_EXPAND_START = 10,
    TR_P30_ALTAR_GIVE_UP = 100,
    TR_P30_TILE_MAX = 662,
    SITE_P30_X = 30200,
    SITE_P30_LEFT = 30201,
    SITE_P30_RIGHT = 30202,
    SITE_P30_JUNGLE_H = 30203,
    SITE_P30_JUNGLE_L = 30204,
    SITE_P30_JUNGLE_R = 30205,
    SITE_P30_DRIFT = 30206,
    SITE_P30_SAND_L = 30207,
    SITE_P30_SAND_R = 30208,
    SITE_P30_STONE_L = 30209,
    SITE_P30_STONE_R = 30210,
    SITE_P30_CHASM_STEPS = 30211,
    SITE_P30_CHASM_TRY = 30212,
    SITE_P30_CHASM_SMALL = 30213,
    SITE_P30_ORB_MAN = 30214,
    SITE_P30_ORB_SKIP = 30215,
    SITE_P30_ORB_DX = 30216,
    SITE_P30_ORB_DY = 30217,
    SITE_P30_ALTAR_N = 30218,
    SITE_P30_ALTAR_X = 30219,
    SITE_P30_ALTAR_Y = 30220
};

typedef struct p30_ids {
    uint16_t sand;
    int32_t dirt_grass;
    int32_t mud_grass;
    uint16_t wall_hardened;
    uint16_t wall_sandstone;
    uint16_t stone;
    uint16_t grass;
    uint16_t jungle;
    uint16_t ice;
    uint16_t sandstone;
    uint16_t hardened;
    uint16_t shallow_jungle;
} p30_ids_t;

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P30_TILE_MAX
        || sim->tile_solid_top_len <= TR_P30_TILE_MAX)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int abs_i32(int32_t x, int32_t *out)
{
    if (x == INT32_MIN)
        return TR_WG_ERR_RANGE;
    if (x < 0)
        *out = (int32_t)(0u - (uint32_t)x);
    else
        *out = x;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

/*
 * INTEGRATE: replace with tr_worldgen_is_tile_nearby
 * WorldGen.IsTileNearby, WorldGen.cs 4494-4503. Same stand-in as
 * chasm_runner.c. world_utils does not own this symbol yet.
 */
static int is_tile_nearby(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t distance, int *found)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t x0;
    int32_t x1;
    int32_t y0;
    int32_t y1;

    w = sim->world;
    *found = 0;
    x0 = cs_sub(x, distance);
    x1 = cs_add(x, distance);
    y0 = cs_sub(y, distance);
    y1 = cs_add(y, distance);
    for (i = x0; i <= x1; i = cs_add(i, 1)) {
        for (j = y0; j <= y1; j = cs_add(j, 1)) {
            size_t id;
            int rc;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_active(w, id) && (int32_t)w->tile_type[id] == type) {
                *found = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int scan_jungle_snow(tr_worldgen_sim_t *sim, int32_t *jung_lo,
                            int32_t *jung_hi, int32_t *snow_lo,
                            int32_t *snow_hi)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t x;
    int32_t y;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    *jung_lo = max_x;
    *jung_hi = 0;
    *snow_lo = max_x;
    *snow_hi = 0;
    for (x = 0; x < max_x; x = cs_add(x, 1)) {
        for (y = 0; (double)y < sim->main_world_surface; y = cs_add(y, 1)) {
            size_t id;
            int rc;
            uint16_t type;

            rc = tile_id_at(w, x, y, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tile_active(w, id))
                continue;
            type = w->tile_type[id];
            if (type == (uint16_t)TR_P30_JUNGLE) {
                if (x < *jung_lo)
                    *jung_lo = x;
                if (x > *jung_hi)
                    *jung_hi = x;
            } else if (type == (uint16_t)TR_P30_SNOW
                       || type == (uint16_t)TR_P30_ICE) {
                if (x < *snow_lo)
                    *snow_lo = x;
                if (x > *snow_hi)
                    *snow_hi = x;
            }
        }
    }
    *jung_lo = cs_sub(*jung_lo, TR_P30_PAD);
    *jung_hi = cs_add(*jung_hi, TR_P30_PAD);
    *snow_lo = cs_sub(*snow_lo, TR_P30_PAD);
    *snow_hi = cs_add(*snow_hi, TR_P30_PAD);
    return TR_WG_OK;
}

static int pick_evil_center(tr_worldgen_sim_t *sim, int32_t num785,
                            int crimson_branch, int32_t *center)
{
    int32_t max_x;
    int32_t half;
    int32_t lo;
    int32_t hi;
    int rc;

    max_x = sim->identity.max_tiles_x;
    if (!sim->identity.drunk)
        return next_range_or_throw(&sim->gen_rand, num785,
                                   cs_sub(max_x, num785), SITE_P30_X, center);
    rc = conv_i32((double)max_x * 0.5, &half);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 8286-8288 crimson, 8487 corruption: crimsonLeft half. */
    if (crimson_branch) {
        if (sim->crimson_left) {
            lo = num785;
            hi = half;
        } else {
            lo = half;
            hi = cs_sub(max_x, num785);
        }
    } else if (sim->crimson_left) {
        lo = half;
        hi = cs_sub(max_x, num785);
    } else {
        lo = num785;
        hi = half;
    }
    return next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P30_X, center);
}

/* WorldGen.cs 8282-8348 / 8483-8537. Drunk uses half-world x and a 100
 * spawn pad on the crimson branch. Tenth skips the spawn-half reject. */
static int pick_evil_span(tr_worldgen_sim_t *sim, int32_t num785, int32_t num786,
                          int32_t *snow_lo, int32_t *snow_hi, int32_t *jung_lo,
                          int32_t *jung_hi, int crimson_branch, int32_t *out_x,
                          int32_t *out_left, int32_t *out_right)
{
    int32_t max_x;
    int32_t beach;
    int32_t mid;
    int32_t spawn_half;
    int flag;

    max_x = sim->identity.max_tiles_x;
    beach = sim->evil_biome_beach_avoidance;
    mid = sim->evil_biome_avoidance_mid_fixer;
    spawn_half = TR_P30_SPAWN_HALF;
    if (sim->identity.drunk && crimson_branch)
        spawn_half = 100;
    flag = 0;
    while (!flag) {
        int32_t center;
        int32_t left;
        int32_t right;
        int32_t draw;
        int32_t spawn;
        int32_t desert_x;
        int32_t desert_r;
        int rc;

        flag = 1;
        spawn = max_x / 2;
        rc = pick_evil_center(sim, num785, crimson_branch, &center);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_max_or_throw(&sim->gen_rand, TR_P30_SPAN, SITE_P30_LEFT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        left = cs_sub(cs_sub(center, draw), TR_P30_SPAN_EXTRA);
        rc = next_max_or_throw(&sim->gen_rand, TR_P30_SPAN, SITE_P30_RIGHT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        right = cs_add(cs_add(center, draw), TR_P30_SPAN_EXTRA);
        if (left < beach)
            left = beach;
        if (right > cs_sub(max_x, beach))
            right = cs_sub(max_x, beach);
        if (center < cs_add(left, mid))
            center = cs_add(left, mid);
        if (center > cs_sub(right, mid))
            center = cs_sub(right, mid);
        if (crimson_branch) {
            if (sim->dungeon_side < 0 && left < TR_P30_DUNGEON_SIDE)
                left = TR_P30_DUNGEON_SIDE;
            else if (sim->dungeon_side > 0
                     && left > cs_sub(max_x, TR_P30_DUNGEON_SIDE))
                left = cs_sub(max_x, TR_P30_DUNGEON_SIDE);
        }
        if (left < cs_add(sim->dungeon_location, num786)
            && right > cs_sub(sim->dungeon_location, num786))
            flag = 0;
        /* WorldGen.cs 8316-8326 / 8506-8515: tenth skips spawn-half reject.
         * Drunk crimson uses num797=100. */
        if (!sim->identity.tenth_anniversary) {
            if (center > cs_sub(spawn, spawn_half)
                && center < cs_add(spawn, spawn_half))
                flag = 0;
            if (left > cs_sub(spawn, spawn_half)
                && left < cs_add(spawn, spawn_half))
                flag = 0;
            if (right > cs_sub(spawn, spawn_half)
                && right < cs_add(spawn, spawn_half))
                flag = 0;
        }
        desert_x = sim->underground_desert_location.x;
        desert_r = cs_add(desert_x, sim->underground_desert_location.width);
        if (center > desert_x && center < desert_r)
            flag = 0;
        if (left > desert_x && left < desert_r)
            flag = 0;
        if (right > desert_x && right < desert_r)
            flag = 0;
        if (left < *snow_hi && right > *snow_lo) {
            *snow_lo = cs_add(*snow_lo, 1);
            *snow_hi = cs_sub(*snow_hi, 1);
            flag = 0;
        }
        if (left < *jung_hi && right > *jung_lo) {
            *jung_lo = cs_add(*jung_lo, 1);
            *jung_hi = cs_sub(*jung_hi, 1);
            flag = 0;
        }
        if (flag) {
            *out_x = center;
            *out_left = left;
            *out_right = right;
        }
    }
    return TR_WG_OK;
}

static int convert_shallow_jungle(tr_worldgen_sim_t *sim, int32_t x,
                                  int32_t left, int32_t right, int32_t y0,
                                  uint16_t jungle_type)
{
    const tr_world_t *w;
    int32_t y;

    w = sim->world;
    for (y = y0; (double)y < sim->main_world_surface - 1.0; y = cs_add(y, 1)) {
        size_t id;
        int32_t num800;
        int32_t num801;
        int32_t draw;
        int rc;

        rc = tile_id_at(w, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!tile_active(w, id))
            continue;
        rc = next_range_or_throw(&sim->gen_rand, 10, 14, SITE_P30_JUNGLE_H,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        num800 = cs_add(y, draw);
        for (num801 = y; num801 < num800; num801 = cs_add(num801, 1)) {
            size_t nid;
            int32_t left_d;
            int32_t right_d;

            rc = tile_id_at(w, x, num801, &nid);
            if (rc != TR_WG_OK)
                return rc;
            if ((int32_t)w->tile_type[nid] != TR_P30_JUNGLE)
                continue;
            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_JUNGLE_L, &draw);
            if (rc != TR_WG_OK)
                return rc;
            left_d = cs_add(left, draw);
            if (x < left_d)
                continue;
            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_JUNGLE_R, &draw);
            if (rc != TR_WG_OK)
                return rc;
            right_d = cs_sub(right, draw);
            if (x < right_d)
                sim->world->tile_type[nid] = jungle_type;
        }
        break;
    }
    return TR_WG_OK;
}

static int spread_at(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t dirt,
                     int32_t grass, int32_t *grass_spread)
{
    tr_tile_color_cache_t color;

    memset(&color, 0, sizeof(color));
    *grass_spread = 0;
    /* WorldGen.SpreadGrass, WorldGen.cs 55453. repeat defaults true. */
    return tr_worldgen_spread_grass(sim, x, y, dirt, grass, 1, color,
                                    grass_spread);
}

static int convert_surface_column(tr_worldgen_sim_t *sim, int32_t x,
                                  int32_t left, int32_t right, int32_t y0,
                                  double y_lim, const p30_ids_t *ids,
                                  int32_t *grass_spread)
{
    tr_world_t *w;
    int32_t y;
    int flag;

    w = sim->world;
    flag = 0;
    for (y = y0; (double)y < y_lim; y = cs_add(y, 1)) {
        size_t id;
        int32_t type;
        int32_t draw;
        int32_t left_d;
        int32_t right_d;
        int rc;

        rc = tile_id_at(w, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!tile_active(w, id))
            continue;
        type = (int32_t)w->tile_type[id];
        if (type == TR_P30_SAND) {
            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_SAND_L, &draw);
            if (rc != TR_WG_OK)
                return rc;
            left_d = cs_add(left, draw);
            if (x >= left_d) {
                rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_SAND_R, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                right_d = cs_sub(right, draw);
                if (x <= right_d)
                    w->tile_type[id] = ids->sand;
            }
        }
        if ((double)y < sim->main_world_surface - 1.0 && !flag) {
            type = (int32_t)w->tile_type[id];
            if (type == TR_P30_DIRT) {
                rc = spread_at(sim, x, y, TR_P30_DIRT, ids->dirt_grass,
                               grass_spread);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (type == TR_P30_MUD) {
                rc = spread_at(sim, x, y, TR_P30_MUD, ids->mud_grass,
                               grass_spread);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        flag = 1;
        if (w->wall_type[id] == (uint16_t)TR_P30_WALL_HARDENED_SAND)
            w->wall_type[id] = ids->wall_hardened;
        else if (w->wall_type[id] == (uint16_t)TR_P30_WALL_SANDSTONE)
            w->wall_type[id] = ids->wall_sandstone;
        type = (int32_t)w->tile_type[id];
        if (type == TR_P30_STONE) {
            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_STONE_L, &draw);
            if (rc != TR_WG_OK)
                return rc;
            left_d = cs_add(left, draw);
            if (x >= left_d) {
                rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P30_STONE_R,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                right_d = cs_sub(right, draw);
                if (x <= right_d)
                    w->tile_type[id] = ids->stone;
            }
        } else if (type == TR_P30_GRASS) {
            w->tile_type[id] = ids->grass;
        } else if (type == TR_P30_JUNGLE) {
            w->tile_type[id] = ids->jungle;
        } else if (type == TR_P30_ICE) {
            w->tile_type[id] = ids->ice;
        } else if (type == TR_P30_SANDSTONE) {
            w->tile_type[id] = ids->sandstone;
        } else if (type == TR_P30_HARDENED_SAND) {
            w->tile_type[id] = ids->hardened;
        }
    }
    return TR_WG_OK;
}

static int drift_and_convert(tr_worldgen_sim_t *sim, int32_t left, int32_t right,
                             int32_t y0, const p30_ids_t *ids,
                             int32_t *grass_spread)
{
    int32_t x;
    double num;

    num = sim->main_world_surface + 40.0;
    for (x = left; x < right; x = cs_add(x, 1)) {
        int32_t draw;
        int rc;

        rc = next_range_or_throw(&sim->gen_rand, -2, 3, SITE_P30_DRIFT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num += (double)draw;
        if (num < sim->main_world_surface + 30.0)
            num = sim->main_world_surface + 30.0;
        if (num > sim->main_world_surface + 50.0)
            num = sim->main_world_surface + 50.0;
        rc = convert_surface_column(sim, x, left, right, y0, num, ids,
                                    grass_spread);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 8540-8574 ChasmRunner plus shallow jungle. */
static int run_corruption_chasms(tr_worldgen_sim_t *sim, int32_t center,
                                 int32_t left, int32_t right, int32_t y0)
{
    const tr_world_t *w;
    int32_t x;
    int32_t num821;

    w = sim->world;
    num821 = 0;
    for (x = left; x < right; x = cs_add(x, 1)) {
        int32_t y;
        int rc;

        if (num821 > 0)
            num821 = cs_sub(num821, 1);
        if (x == center || num821 == 0) {
            for (y = y0; (double)y < sim->main_world_surface - 1.0;
                 y = cs_add(y, 1)) {
                size_t id;
                int32_t steps;
                int32_t draw;

                rc = tile_id_at(w, x, y, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (!tile_active(w, id) && w->wall_type[id] == 0)
                    continue;
                if (x == center) {
                    num821 = TR_P30_CHASM_COOLDOWN;
                    rc = next_max_or_throw(&sim->gen_rand, 150,
                                           SITE_P30_CHASM_STEPS, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    steps = cs_add(draw, 150);
                    /* WorldGen.ChasmRunner, WorldGen.cs 56005. */
                    rc = tr_worldgen_chasm_runner(sim, x, y, steps, true);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    rc = next_max_or_throw(&sim->gen_rand, 35,
                                           SITE_P30_CHASM_TRY, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (draw == 0 && num821 == 0) {
                        num821 = TR_P30_SIDE_COOLDOWN;
                        rc = next_max_or_throw(&sim->gen_rand, 50,
                                               SITE_P30_CHASM_SMALL, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        steps = cs_add(draw, 50);
                        rc = tr_worldgen_chasm_runner(sim, x, y, steps, true);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                break;
            }
        }
        rc = convert_shallow_jungle(sim, x, left, right, y0,
                                    (uint16_t)TR_P30_CORRUPT_JUNGLE);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 8631-8655 ebonstone halo around shadow orbs. */
static int wrap_shadow_orbs(tr_worldgen_sim_t *sim, int32_t left, int32_t right)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x;
    int32_t y_lim;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    y_lim = cs_sub(max_y, TR_P30_ORB_Y_PAD);
    for (x = left; x < right; x = cs_add(x, 1)) {
        int32_t y;

        for (y = 0; y < y_lim; y = cs_add(y, 1)) {
            size_t id;
            int32_t x0;
            int32_t x1;
            int32_t y0;
            int32_t y1;
            int32_t ix;
            int rc;

            rc = tile_id_at(w, x, y, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tile_active(w, id))
                continue;
            if ((int32_t)w->tile_type[id] != TR_P30_SHADOW_ORB)
                continue;
            x0 = cs_sub(x, TR_P30_ORB_RAD);
            x1 = cs_add(x, TR_P30_ORB_RAD);
            y0 = cs_sub(y, TR_P30_ORB_RAD);
            y1 = cs_add(y, TR_P30_ORB_RAD);
            for (ix = x0; ix < x1; ix = cs_add(ix, 1)) {
                int32_t iy;

                if (!(ix > TR_P30_ORB_X_PAD
                      && ix < cs_sub(max_x, TR_P30_ORB_X_PAD)))
                    continue;
                for (iy = y0; iy < y1; iy = cs_add(iy, 1)) {
                    size_t nid;
                    int32_t adx;
                    int32_t ady;
                    int32_t man;
                    int32_t draw;
                    int32_t lim;
                    int32_t skip;

                    rc = abs_i32(cs_sub(ix, x), &adx);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = abs_i32(cs_sub(iy, y), &ady);
                    if (rc != TR_WG_OK)
                        return rc;
                    man = cs_add(adx, ady);
                    rc = next_max_or_throw(&sim->gen_rand, 11, SITE_P30_ORB_MAN,
                                           &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    lim = cs_add(9, draw);
                    skip = 0;
                    if (man < lim) {
                        rc = next_max_or_throw(&sim->gen_rand, 3,
                                               SITE_P30_ORB_SKIP, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        skip = draw;
                    }
                    rc = tile_id_at(w, ix, iy, &nid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (man < lim && skip != 0
                        && (int32_t)w->tile_type[nid] != TR_P30_SHADOW_ORB) {
                        tile_set_active(w, nid, 1);
                        w->tile_type[nid] = (uint16_t)TR_P30_EBONSTONE;
                        if (adx <= 1 && ady <= 1)
                            tile_set_active(w, nid, 0);
                    }
                    if ((int32_t)w->tile_type[nid] != TR_P30_SHADOW_ORB) {
                        rc = next_max_or_throw(&sim->gen_rand, 3,
                                               SITE_P30_ORB_DX, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (adx <= cs_add(2, draw)) {
                            rc = next_max_or_throw(&sim->gen_rand, 3,
                                                   SITE_P30_ORB_DY, &draw);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (ady <= cs_add(2, draw))
                                tile_set_active(w, nid, 0);
                        }
                    }
                }
            }
        }
    }
    return TR_WG_OK;
}

static int walk_down_inactive(const tr_world_t *w, int32_t x, int32_t *y)
{
    for (;;) {
        size_t id;
        int rc;

        rc = tile_id_at(w, x, *y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tile_active(w, id))
            break;
        *y = cs_add(*y, 1);
    }
    *y = cs_sub(*y, 1);
    return TR_WG_OK;
}

static int walk_up_active_below_surface(const tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t *y)
{
    const tr_world_t *w;

    w = sim->world;
    for (;;) {
        size_t id;
        int rc;

        rc = tile_id_at(w, x, *y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!tile_active(w, id) || !((double)*y > sim->main_world_surface))
            break;
        *y = cs_sub(*y, 1);
    }
    return TR_WG_OK;
}

/* WorldGen.cs 8421-8460 crimson altar Place3x2 style 1. */
static int place_crimson_altars(tr_worldgen_sim_t *sim, int32_t left,
                                int32_t right)
{
    tr_world_t *w;
    int32_t num805;
    int32_t n;
    int rc;

    w = sim->world;
    rc = next_range_or_throw(&sim->gen_rand, TR_P30_ALTAR_MIN, TR_P30_ALTAR_MAX,
                             SITE_P30_ALTAR_N, &num805);
    if (rc != TR_WG_OK)
        return rc;
    for (n = 0; n < num805; n = cs_add(n, 1)) {
        int32_t num807;
        int flag52;
        int32_t num808;

        num807 = 0;
        flag52 = 0;
        num808 = 0;
        while (!flag52) {
            int32_t num809;
            int32_t num810;
            int32_t y_lo;
            int32_t y_hi;
            int32_t half;
            size_t id;
            int nearby;

            num807 = cs_add(num807, 1);
            rc = next_range_or_throw(&sim->gen_rand, cs_sub(left, num808),
                                     cs_add(right, num808), SITE_P30_ALTAR_X,
                                     &num809);
            if (rc != TR_WG_OK)
                return rc;
            half = num808 / 2;
            rc = conv_i32(sim->main_world_surface - (double)half, &y_lo);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(sim->main_world_surface + 100.0 + (double)num808,
                          &y_hi);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P30_ALTAR_Y,
                                     &num810);
            if (rc != TR_WG_OK)
                return rc;
            while (tr_worldgen_ocean_depths(sim, num809, num810)) {
                rc = next_range_or_throw(&sim->gen_rand, cs_sub(left, num808),
                                         cs_add(right, num808), SITE_P30_ALTAR_X,
                                         &num809);
                if (rc != TR_WG_OK)
                    return rc;
                half = num808 / 2;
                rc = conv_i32(sim->main_world_surface - (double)half, &y_lo);
                if (rc != TR_WG_OK)
                    return rc;
                rc = conv_i32(sim->main_world_surface + 100.0 + (double)num808,
                              &y_hi);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi,
                                         SITE_P30_ALTAR_Y, &num810);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (num807 > 100) {
                num808 = cs_add(num808, 1);
                num807 = 0;
            }
            rc = tile_id_at(w, num809, num810, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tile_active(w, id)) {
                rc = walk_down_inactive(w, num809, &num810);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                rc = walk_up_active_below_surface(sim, num809, &num810);
                if (rc != TR_WG_OK)
                    return rc;
            }
            nearby = 0;
            if (num808 > TR_P30_ALTAR_EXPAND_START) {
                rc = is_tile_nearby(sim, num809, num810, TR_P30_ALTAR,
                                    TR_P30_ALTAR_NEAR, &nearby);
                if (rc != TR_WG_OK)
                    return rc;
                if (!nearby) {
                    rc = tr_worldgen_place_3x2(sim, num809, num810,
                                               (uint16_t)TR_P30_ALTAR, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num809, num810, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if ((int32_t)w->tile_type[id] == TR_P30_ALTAR)
                        flag52 = 1;
                }
            } else {
                size_t below;
                int32_t y1;

                y1 = cs_add(num810, 1);
                rc = tile_id_at(w, num809, y1, &below);
                if (rc != TR_WG_OK)
                    return rc;
                if (tile_active(w, below)
                    && (int32_t)w->tile_type[below] == TR_P30_CRIMSTONE) {
                    rc = is_tile_nearby(sim, num809, num810, TR_P30_ALTAR,
                                        TR_P30_ALTAR_NEAR, &nearby);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!nearby) {
                        rc = tr_worldgen_place_3x2(sim, num809, num810,
                                                   (uint16_t)TR_P30_ALTAR, 1);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num809, num810, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if ((int32_t)w->tile_type[id] == TR_P30_ALTAR)
                            flag52 = 1;
                    }
                }
            }
            if (num808 > TR_P30_ALTAR_GIVE_UP)
                flag52 = 1;
        }
    }
    return TR_WG_OK;
}

static void fill_crimson_ids(p30_ids_t *ids)
{
    ids->sand = (uint16_t)TR_P30_CRIMSAND;
    ids->dirt_grass = TR_P30_CRIMSON_GRASS;
    ids->mud_grass = TR_P30_CRIMSON_JUNGLE;
    ids->wall_hardened = (uint16_t)TR_P30_WALL_CRIMSON_HARDENED;
    ids->wall_sandstone = (uint16_t)TR_P30_WALL_CRIMSON_SANDSTONE;
    ids->stone = (uint16_t)TR_P30_CRIMSTONE;
    ids->grass = (uint16_t)TR_P30_CRIMSON_GRASS;
    ids->jungle = (uint16_t)TR_P30_CRIMSON_JUNGLE;
    ids->ice = (uint16_t)TR_P30_CRIMSTONE_ICE;
    ids->sandstone = (uint16_t)TR_P30_CRIMSON_SANDSTONE;
    ids->hardened = (uint16_t)TR_P30_CRIMSON_HARDENED;
    ids->shallow_jungle = (uint16_t)TR_P30_CRIMSON_JUNGLE;
}

static void fill_corrupt_ids(p30_ids_t *ids)
{
    ids->sand = (uint16_t)TR_P30_EBONSAND;
    ids->dirt_grass = TR_P30_CORRUPT_GRASS;
    ids->mud_grass = TR_P30_CORRUPT_JUNGLE;
    ids->wall_hardened = (uint16_t)TR_P30_WALL_CORRUPT_HARDENED;
    ids->wall_sandstone = (uint16_t)TR_P30_WALL_CORRUPT_SANDSTONE;
    ids->stone = (uint16_t)TR_P30_EBONSTONE;
    ids->grass = (uint16_t)TR_P30_CORRUPT_GRASS;
    ids->jungle = (uint16_t)TR_P30_CORRUPT_JUNGLE;
    ids->ice = (uint16_t)TR_P30_PURPLE_ICE;
    ids->sandstone = (uint16_t)TR_P30_CORRUPT_SANDSTONE;
    ids->hardened = (uint16_t)TR_P30_CORRUPT_HARDENED;
    ids->shallow_jungle = (uint16_t)TR_P30_CORRUPT_JUNGLE;
}

int tr_worldgen_pass_030_corruption(tr_worldgen_sim_t *sim)
{
    tr_worldgen_crim_workspace_t crim_ws;
    const tr_world_t *w;
    p30_ids_t ids;
    int32_t max_x;
    int32_t max_y;
    int32_t jung_lo;
    int32_t jung_hi;
    int32_t snow_lo;
    int32_t snow_hi;
    int32_t num785;
    int32_t num786;
    int32_t y0;
    int32_t grass_spread;
    int flag49;
    double num787;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    memset(&crim_ws, 0, sizeof(crim_ws));
    grass_spread = 0;
    rc = scan_jungle_snow(sim, &jung_lo, &jung_hi, &snow_lo, &snow_hi);
    if (rc != TR_WG_OK)
        return rc;
    num785 = TR_P30_EDGE;
    num786 = TR_P30_DUNGEON_PAD;
    /* WorldGen.cs 8259-8261: tenthAnniversaryWorldGen doubles both pads. */
    if (sim->identity.tenth_anniversary) {
        num785 = cs_add(num785, num785);
        num786 = cs_add(num786, num786);
    }
    flag49 = sim->crimson ? 1 : 0;
    num787 = (double)max_x * 0.00045;
    /* WorldGen.cs 8264-8267: drunk always plants crimson then corruption,
     * each at half the standard biome count. */
    if (sim->identity.drunk) {
        flag49 = 1;
        num787 /= 2.0;
    }
    rc = conv_i32(sim->gen_world_surface_low, &y0);
    if (rc != TR_WG_OK)
        return rc;
    if (flag49) {
        int32_t num788;

        fill_crimson_ids(&ids);
        for (num788 = 0; (double)num788 < num787; num788 = cs_add(num788, 1)) {
            int32_t snow_a;
            int32_t snow_b;
            int32_t jung_a;
            int32_t jung_b;
            int32_t center;
            int32_t left;
            int32_t right;
            int32_t x;
            int32_t crim_y;

            snow_a = snow_lo;
            snow_b = snow_hi;
            jung_a = jung_lo;
            jung_b = jung_hi;
            rc = pick_evil_span(sim, num785, num786, &snow_a, &snow_b, &jung_a,
                                &jung_b, 1, &center, &left, &right);
            if (rc != TR_WG_OK)
                return rc;
            crim_y = cs_sub(y0, 10);
            /* WorldGen.CrimStart, WorldGen.cs 55662. */
            rc = tr_worldgen_crim_start(sim, center, crim_y, &crim_ws);
            if (rc != TR_WG_OK)
                return rc;
            for (x = left; x < right; x = cs_add(x, 1)) {
                rc = convert_shallow_jungle(sim, x, left, right, y0,
                                            ids.shallow_jungle);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = drift_and_convert(sim, left, right, y0, &ids, &grass_spread);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_crimson_altars(sim, left, right);
            if (rc != TR_WG_OK)
                return rc;
        }
        /* WorldGen.CrimPlaceHearts, WorldGen.cs 55870. */
        rc = tr_worldgen_crim_place_hearts(sim, &crim_ws);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (sim->identity.drunk)
        flag49 = 0;
    if (!flag49) {
        int32_t num811;

        fill_corrupt_ids(&ids);
        for (num811 = 0; (double)num811 < num787; num811 = cs_add(num811, 1)) {
            int32_t snow_a;
            int32_t snow_b;
            int32_t jung_a;
            int32_t jung_b;
            int32_t center;
            int32_t left;
            int32_t right;

            snow_a = snow_lo;
            snow_b = snow_hi;
            jung_a = jung_lo;
            jung_b = jung_hi;
            rc = pick_evil_span(sim, num785, num786, &snow_a, &snow_b, &jung_a,
                                &jung_b, 0, &center, &left, &right);
            if (rc != TR_WG_OK)
                return rc;
            rc = run_corruption_chasms(sim, center, left, right, y0);
            if (rc != TR_WG_OK)
                return rc;
            rc = drift_and_convert(sim, left, right, y0, &ids, &grass_spread);
            if (rc != TR_WG_OK)
                return rc;
            rc = wrap_shadow_orbs(sim, left, right);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
