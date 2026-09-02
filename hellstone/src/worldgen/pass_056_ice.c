#include "terraria/worldgen_pass_056_ice.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_ice_helpers.h"

enum {
    TR_TILE_THIN_ICE = 162,
    TR_TILE_EBONSANDSTONE = 226,
    TR_P56_X_PAD = 10,
    TR_P56_Y_BOTTOM_PAD = 100
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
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

int tr_worldgen_pass_056_ice(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_lo;
    int32_t y_hi;
    int32_t num572;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_EBONSANDSTONE)
        return TR_WG_ERR_RANGE;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10056-10058: notTheBees calls NotTheBees(). Secret seeds
     * including notTheBees fail closed above. */

    /* WorldGen.cs 10061: for (num572 = 10; num572 < Main.maxTilesX - 10). */
    x_hi = cs_sub(max_x, TR_P56_X_PAD);
    /* WorldGen.cs 10062: (int)Main.worldSurface. Main.worldSurface is double. */
    rc = conv_i32(sim->main_world_surface, &y_lo);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 10062: num573 < Main.maxTilesY - 100. */
    y_hi = cs_sub(max_y, TR_P56_Y_BOTTOM_PAD);

    for (num572 = TR_P56_X_PAD; num572 < x_hi; num572 = cs_add(num572, 1)) {
        int32_t num573;

        for (num573 = y_lo; num573 < y_hi; num573 = cs_add(num573, 1)) {
            size_t id;

            if (num572 < 0 || num573 < 0 || num572 >= w->width
                || num573 >= w->height)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num572, num573);
            /* WorldGen.cs 10063: liquid > 0 && (!lava() || remixWorldGen).
             * remixWorldGen is fail-closed, so lava tiles are skipped. */
            if (w->liquid[id].amount > 0
                && !tr_worldgen_tile_lava(w, id)) {
                rc = tr_worldgen_make_watery_ice_thing(sim, num572, num573);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    /* WorldGen.cs 10068-10069. */
    sim->tile_solid[TR_TILE_EBONSANDSTONE] = 0;
    sim->tile_solid[TR_TILE_THIN_ICE] = 0;
    return TR_WG_OK;
}
