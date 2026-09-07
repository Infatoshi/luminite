#include "terraria/worldgen_pass_058_life_crystals.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

enum {
    TR_TILE_OBSIDIAN = 56,
    TR_TILE_HIVE = 225,
    TR_P58_OFF_LIMIT_BORDER = 40,
    TR_P58_Y_BOTTOM_PAD = 300,
    TR_P58_RETRY_CAP = 10000,
    SITE_P58_Y = 58000,
    SITE_P58_X = 58001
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
    /* WorldGen.cs 10114-10118, 10122-10126, 10135-10136: getGoodWorldGen,
     * notTheBees, tenthAnniversaryWorldGen, starGame, and remixWorldGen
     * change count or placement. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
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

int tr_worldgen_pass_058_life_crystals(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 10113-10150. */
    int32_t max_x;
    int32_t max_y;
    int32_t bound;
    int32_t mix_i;
    int32_t y_lo;
    int32_t y_hi;
    int32_t x_lo;
    int32_t x_hi;
    int32_t num566;
    double num565;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_HIVE)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10114-10115: getGoodWorldGen clears obsidian solidity. */
    if (sim->identity.for_the_worthy)
        sim->tile_solid[TR_TILE_OBSIDIAN] = 0;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > sim->world->width || max_y > sim->world->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10121-10123: count * 1.2 on tenthAnniversaryWorldGen. */
    num565 = (double)cs_mul(max_x, max_y) * 2E-05;
    if (sim->identity.tenth_anniversary)
        num565 *= 1.2;
    rc = conv_i32(num565, &bound);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10134: (int)(worldSurface * 2.0 + rockLayer) / 3. */
    rc = conv_i32(sim->main_world_surface * 2.0 + sim->main_rock_layer, &mix_i);
    if (rc != TR_WG_OK)
        return rc;
    y_lo = mix_i / 3;
    y_hi = cs_sub(max_y, TR_P58_Y_BOTTOM_PAD);
    x_lo = TR_P58_OFF_LIMIT_BORDER;
    x_hi = cs_sub(max_x, TR_P58_OFF_LIMIT_BORDER);
    if (bound > 0) {
        if (y_lo > y_hi || x_lo > x_hi)
            return TR_WG_ERR_RANGE;
    }

    for (num566 = 0; num566 < bound; num566 = cs_add(num566, 1)) {
        int flag33 = 0;
        int32_t num567 = 0;

        /* WorldGen.cs 10129 progress.Set is presentation; skipped. */
        while (!flag33) {
            int32_t j3;
            int32_t x;
            int placed = 0;

            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P58_Y,
                                     &j3);
            if (rc != TR_WG_OK)
                return rc;
            /* WorldGen.cs 10138: Next(offLimit, maxX-offLimit) then AddLifeCrystal. */
            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P58_X,
                                     &x);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_add_life_crystal(sim, x, j3, &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (placed) {
                flag33 = 1;
            } else {
                num567 = cs_add(num567, 1);
                if (num567 >= TR_P58_RETRY_CAP)
                    flag33 = 1;
            }
        }
    }

    /* WorldGen.cs 10149 Main.tileSolid[225] = false. Hive. */
    sim->tile_solid[TR_TILE_HIVE] = 0;
    return TR_WG_OK;
}
