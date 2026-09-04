#include "terraria/worldgen_pass_065_gem_caves.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

enum {
    TR_P65_X_PAD = 200,
    TR_P65_Y_ROCK_PAD = 30,
    TR_P65_Y_BOTTOM_PAD = 230,
    TR_P65_RETRY_CAP = 1000,
    TR_P65_COUNT_LO = 50,
    TR_P65_MAX_TILE_COUNT = 300,
    SITE_P65_X = 65000,
    SITE_P65_Y = 65001
};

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
    /* WorldGen.cs 10518-10525: notTheBees skips the pass; tenthAnniversary
     * and starGame scale the count; remixWorldGen changes y. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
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

int tr_worldgen_pass_065_gem_caves(tr_worldgen_sim_t *sim,
                                   tr_worldgen_gem_caves_workspace_t *workspace)
{
    int32_t max_x;
    int32_t max_y;
    int32_t rock_i;
    int32_t x_lo;
    int32_t x_hi;
    int32_t y_lo;
    int32_t y_hi;
    int32_t num510;
    double num509;
    int rc;

    /* WorldGen.cs 10517-10554. */
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0 || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > sim->world->width || max_y > sim->world->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10520-10521: maxTileCount = 300; num509 = maxTilesX * 0.003. */
    workspace->max_tile_count = TR_P65_MAX_TILE_COUNT;
    sim->max_tile_count = TR_P65_MAX_TILE_COUNT;
    num509 = (double)max_x * 0.003;
    /* WorldGen.cs 10522-10523. */
    if (sim->identity.tenth_anniversary)
        num509 *= 1.5;
    rc = conv_i32(sim->main_rock_layer, &rock_i);
    if (rc != TR_WG_OK)
        return rc;
    x_lo = TR_P65_X_PAD;
    x_hi = cs_sub(max_x, TR_P65_X_PAD);
    y_lo = cs_add(rock_i, TR_P65_Y_ROCK_PAD);
    y_hi = cs_sub(max_y, TR_P65_Y_BOTTOM_PAD);
    if (num509 > 0.0) {
        if (x_lo > x_hi || y_lo > y_hi)
            return TR_WG_ERR_RANGE;
    }

    for (num510 = 0; (double)num510 < num509; num510 = cs_add(num510, 1)) {
        int32_t num511 = 0;
        int32_t x9;
        int32_t y7;
        int32_t num512;

        /* WorldGen.cs 10530 progress.Set is presentation; skipped. */
        rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P65_X, &x9);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P65_Y, &y7);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_gem_caves_count_tiles(sim, workspace, x9, y7, 0, 0, &num512);
        if (rc != TR_WG_OK)
            return rc;
        while ((num512 >= TR_P65_MAX_TILE_COUNT || num512 < TR_P65_COUNT_LO
                || workspace->lava_count > 0 || workspace->ice_count > 0
                || workspace->rock_count == 0)
               && num511 < TR_P65_RETRY_CAP) {
            num511 = cs_add(num511, 1);
            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P65_X,
                                     &x9);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P65_Y,
                                     &y7);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_gem_caves_count_tiles(sim, workspace, x9, y7, 0, 0,
                                         &num512);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (num511 < TR_P65_RETRY_CAP) {
            rc = tr_worldgen_gem_cave(sim, workspace, x9, y7);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
