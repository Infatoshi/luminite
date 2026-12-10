#include "terraria/worldgen_pass_045_altars.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_place_3x2.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_P45_X_LO = 281,
    TR_P45_X_RIGHT_PAD = 283,
    TR_P45_RETRY_LIM = 10000,
    TR_P45_NEAR_DIST = 3,
    TR_P45_HELL_PAD = 350,
    TR_P45_SHIMMER_SAFE = 150,
    TR_TILE_ROLLING_CACTUS = 484,
    SITE_P45_X = 4500,
    SITE_P45_CENTER_X = 4501,
    SITE_P45_Y = 4502,
    SITE_P45_RETRY_X = 4503,
    SITE_P45_RETRY_CENTER_X = 4504,
    SITE_P45_RETRY_Y = 4505
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_ROLLING_CACTUS
        || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

/* WorldGen.cs 9403 and 9413: conv.i4 then integer / 3. */
static int y_bounds(const tr_worldgen_sim_t *sim, int32_t *lo, int32_t *hi)
{
    int32_t conv;
    int32_t two_below;
    int rc;

    rc = conv_i32(sim->main_world_surface * 2.0 + sim->main_rock_layer, &conv);
    if (rc != TR_WG_OK)
        return rc;
    *lo = conv / 3;
    two_below = cs_mul(cs_sub(sim->identity.max_tiles_y, TR_P45_HELL_PAD), 2);
    rc = conv_i32(sim->main_rock_layer + (double)two_below, &conv);
    if (rc != TR_WG_OK)
        return rc;
    *hi = conv / 3;
    return TR_WG_OK;
}

/*
 * WorldGen.cs 9398-9401 and 9408-9411: Next(281, maxTilesX-3-280) then the
 * 0.45/0.55 center rejection while.
 */
static int sample_altar_x(tr_worldgen_sim_t *sim, int32_t x_lo, int32_t x_hi,
                          uint32_t site, uint32_t center_site, int32_t *out)
{
    int32_t max_x;
    int rc;

    max_x = sim->identity.max_tiles_x;
    rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, site, out);
    if (rc != TR_WG_OK)
        return rc;
    while ((double)*out > (double)max_x * 0.45
           && (double)*out < (double)max_x * 0.55) {
        rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, center_site, out);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* ReLogic.Utilities.Vector2D.Distance: sqrt(dx*dx + dy*dy). */
static double vec2d_distance(double x0, double y0, double x1, double y1)
{
    double dx;
    double dy;

    dx = x0 - x1;
    dy = y0 - y1;
    return sqrt(dx * dx + dy * dy);
}

/*
 * INTEGRATE: replace with tr_worldgen_is_tile_nearby
 * WorldGen.IsTileNearby, WorldGen.cs 4494-4503. Same stand-in as
 * chasm_runner.c.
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

            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                && (int32_t)w->tile_type[id] == type) {
                *found = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_045_altars(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num660;
    int32_t num661;
    int32_t x_lo;
    int32_t x_hi;
    int32_t area;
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
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 9389 Main.tileSolid[484] = false. */
    sim->tile_solid[TR_TILE_ROLLING_CACTUS] = 0;

    /* WorldGen.cs 9391 (int)((double)(maxTilesX * maxTilesY) * 3.3E-06). */
    area = cs_mul(max_x, max_y);
    rc = conv_i32((double)area * 3.3E-06, &num660);
    if (rc != TR_WG_OK)
        return rc;

    x_lo = TR_P45_X_LO;
    x_hi = cs_sub(cs_sub(max_x, 3), 280);
    if (num660 > 0 && x_lo > x_hi)
        return TR_WG_ERR_RANGE;

    for (num661 = 0; num661 < num660; num661 = cs_add(num661, 1)) {
        int32_t num662;

        /* WorldGen.cs 9397-9426 inner 10000-try site search. */
        for (num662 = 0; num662 < TR_P45_RETRY_LIM; num662 = cs_add(num662, 1)) {
            int32_t num663;
            int32_t num664;
            int32_t y_lo;
            int32_t y_hi;
            int32_t style2;
            int nearby;

            rc = sample_altar_x(sim, x_lo, x_hi, SITE_P45_X, SITE_P45_CENTER_X,
                                &num663);
            if (rc != TR_WG_OK)
                return rc;
            rc = y_bounds(sim, &y_lo, &y_hi);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P45_Y,
                                     &num664);
            if (rc != TR_WG_OK)
                return rc;
            /* WorldGen.cs 9407 short-circuit: oceanDepths then Distance. */
            while (tr_worldgen_ocean_depths(sim, num663, num664)
                   || vec2d_distance((double)num663, (double)num664,
                                     sim->shimmer_position.x,
                                     sim->shimmer_position.y)
                          < (double)TR_P45_SHIMMER_SAFE) {
                rc = sample_altar_x(sim, x_lo, x_hi, SITE_P45_RETRY_X,
                                    SITE_P45_RETRY_CENTER_X, &num663);
                if (rc != TR_WG_OK)
                    return rc;
                rc = y_bounds(sim, &y_lo, &y_hi);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi,
                                         SITE_P45_RETRY_Y, &num664);
                if (rc != TR_WG_OK)
                    return rc;
            }

            /* WorldGen.cs 9418-9420. Drunk splits crimson/corruption by half. */
            style2 = sim->crimson ? 1 : 0;
            if (sim->identity.drunk)
                style2 = sim->crimson_left
                    ? ((num663 < max_x / 2) ? 1 : 0)
                    : ((num663 >= max_x / 2) ? 1 : 0);
            rc = is_tile_nearby(sim, num663, num664, (int32_t)TR_TILE_ALTAR_3X2,
                                TR_P45_NEAR_DIST, &nearby);
            if (rc != TR_WG_OK)
                return rc;
            if (!nearby) {
                rc = tr_worldgen_place_3x2(sim, num663, num664,
                                           (uint16_t)TR_TILE_ALTAR_3X2, style2);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (!tr_worldgen_tile_in_array(w, num663, num664))
                return TR_WG_ERR_RANGE;
            /* WorldGen.cs 9425 type == 26, no active() check. */
            if (w->tile_type[tr_tile_id(w, num663, num664)]
                == (uint16_t)TR_TILE_ALTAR_3X2)
                break;
        }
    }
    return TR_WG_OK;
}
