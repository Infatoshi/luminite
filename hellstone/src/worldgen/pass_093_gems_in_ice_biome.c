/* Registered pass 93: WorldGen "Gems In Ice Biome" lambda,
 * WorldGen.cs 12772-12793. */

#include "terraria/worldgen_pass_093_gems_in_ice_biome.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_THIN_ICE = 162,
    TR_TILE_SLUSH = 224,
    TR_TILE_EXPOSED_GEM = 178,
    SITE_P93_Y = 9300,
    SITE_P93_X = 9301,
    SITE_P93_WEST = 9302,
    SITE_P93_EAST = 9303,
    SITE_P93_NORTH = 9304,
    SITE_P93_SOUTH = 9305,
    SITE_P93_STYLE = 9306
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
    /* WorldGen.cs 12775 remixWorldGen y-range is unsupported. Other secret
     * seeds fail closed with the rest of the standard prefix. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    int64_t span;

    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    span = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (span > (int64_t)INT32_MAX)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int snow_read(const int32_t *arr, int32_t len, int32_t idx, int32_t *out)
{
    if (arr == NULL || out == NULL || idx < 0 || idx >= len)
        return TR_WG_ERR_RANGE;
    *out = arr[idx];
    return TR_WG_OK;
}

static int ice_host_type(uint16_t type)
{
    /* WorldGen.cs 12777: 147 snow, 161 ice, 162 thin ice, 224 slush. */
    return type == (uint16_t)TR_TILE_SNOW || type == (uint16_t)TR_TILE_ICE
        || type == (uint16_t)TR_TILE_THIN_ICE
        || type == (uint16_t)TR_TILE_SLUSH;
}

int tr_worldgen_pass_093_gems_in_ice_biome(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t y_lo;
    int32_t mix_i;
    double num_limit;
    int32_t num198;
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
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 12774: (double)Main.maxTilesX * 0.25 */
    num_limit = (double)max_x * 0.25;
    if (num_limit > 0.0) {
        if (sim->snow_min_x == NULL || sim->snow_max_x == NULL)
            return TR_WG_ERR_RANGE;
    }

    /* WorldGen.cs 12775: (int)(Main.worldSurface + Main.rockLayer) / 2 */
    rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &mix_i);
    if (rc != TR_WG_OK)
        return rc;
    y_lo = mix_i / 2;

    /* WorldGen.cs 12774: for (num198 = 0; (double)num198 < num_limit) */
    for (num198 = 0; (double)num198 < num_limit; num198 = cs_add(num198, 1)) {
        int32_t num199;
        int32_t num200;
        int32_t snow_lo;
        int32_t snow_hi;
        size_t id;

        /* WorldGen.cs 12775 non-remix: Next(y_lo, GenVars.lavaLine) */
        rc = next_range_or_throw(&sim->gen_rand, y_lo, sim->lava_line,
                                 SITE_P93_Y, &num199);
        if (rc != TR_WG_OK)
            return rc;
        rc = snow_read(sim->snow_min_x, sim->snow_min_x_len, num199, &snow_lo);
        if (rc != TR_WG_OK)
            return rc;
        rc = snow_read(sim->snow_max_x, sim->snow_max_x_len, num199, &snow_hi);
        if (rc != TR_WG_OK)
            return rc;
        /* WorldGen.cs 12776: Next(snowMinX[y], snowMaxX[y]) */
        rc = next_range_or_throw(&sim->gen_rand, snow_lo, snow_hi, SITE_P93_X,
                                 &num200);
        if (rc != TR_WG_OK)
            return rc;

        /* WorldGen.cs 12777 Tilemap indexer throws on OOB. */
        if (!tr_worldgen_tile_in_array(w, num200, num199))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, num200, num199);
        if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
            && ice_host_type(w->tile_type[id])) {
            int32_t num201;
            int32_t num202;
            int32_t num203;
            int32_t num204;
            int32_t num205;
            int32_t num206;
            int32_t num207;

            /* WorldGen.cs 12778-12782: four Next(1, 4) then Next(12). */
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P93_WEST,
                                     &num201);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P93_EAST,
                                     &num202);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P93_NORTH,
                                     &num203);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P93_SOUTH,
                                     &num204);
            if (rc != TR_WG_OK)
                return rc;
            num205 = tr_rng_next_max(&sim->gen_rand, 12, SITE_P93_STYLE);
            /* WorldGen.cs 12784-12785 style by Next(12) buckets. */
            num206 = 0;
            if (num205 >= 3)
                num206 = (num205 < 6) ? 1
                    : ((num205 < 8) ? 2
                       : ((num205 < 10) ? 3
                          : ((num205 >= 11) ? 5 : 4)));

            /* WorldGen.cs 12785-12790 cluster around the host cell. */
            for (num207 = cs_sub(num200, num201);
                 num207 < cs_add(num200, num202);
                 num207 = cs_add(num207, 1)) {
                int32_t num208;

                for (num208 = cs_sub(num199, num203);
                     num208 < cs_add(num199, num204);
                     num208 = cs_add(num208, 1)) {
                    size_t cid;

                    if (!tr_worldgen_tile_in_array(w, num207, num208))
                        return TR_WG_ERR_RANGE;
                    cid = tr_tile_id(w, num207, num208);
                    if ((w->state[cid].bits & TR_STATE_ACTIVE) == 0) {
                        rc = tr_worldgen_place_tile(sim, num207, num208,
                                                    TR_TILE_EXPOSED_GEM, true,
                                                    false, -1, num206);
                        if (rc < 0)
                            return rc;
                    }
                }
            }
        }
    }
    return TR_WG_OK;
}
