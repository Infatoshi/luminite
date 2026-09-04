#include "terraria/worldgen_pass_082_sunflowers.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_GRASS = 2,
    TR_TILE_SUNFLOWER = 27,
    SITE_P82_CENTER = 8200,
    SITE_P82_OFFSET_LEFT = 8201,
    SITE_P82_OFFSET_RIGHT = 8202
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

int tr_worldgen_pass_082_sunflowers(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 12195-12224. */
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    double num283;
    int32_t num284;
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

    /* WorldGen.cs 12197: double num283 = (double)Main.maxTilesX * 0.002; */
    num283 = (double)max_x * 0.002;

    /* WorldGen.cs 12198: for (int num284 = 0; (double)num284 < num283; num284++) */
    for (num284 = 0; (double)num284 < num283; num284 = cs_add(num284, 1)) {
        int32_t num285;
        int32_t num286;
        int32_t num287;
        int32_t num288;
        int32_t num289;
        int32_t surface_int;
        int32_t num290;

        /* WorldGen.cs 12202: int num287 = genRand.Next(Main.maxTilesX); */
        num287 = tr_rng_next_max(&sim->gen_rand, max_x, SITE_P82_CENTER);

        /* WorldGen.cs 12203: num285 = num287 - genRand.Next(10) - 7; */
        num285 = cs_sub(cs_sub(num287, tr_rng_next_max(&sim->gen_rand, 10,
                                                       SITE_P82_OFFSET_LEFT)),
                        7);

        /* WorldGen.cs 12204: num286 = num287 + genRand.Next(10) + 7; */
        num286 = cs_add(cs_add(num287, tr_rng_next_max(&sim->gen_rand, 10,
                                                       SITE_P82_OFFSET_RIGHT)),
                        7);

        /* WorldGen.cs 12205-12208: bounds clamp. */
        if (num285 < 0)
            num285 = 0;
        if (num286 > cs_sub(max_x, 1))
            num286 = cs_sub(max_x, 1);

        /* WorldGen.cs 12209: int num288 = 1; */
        num288 = 1;

        /* WorldGen.cs 12210: int num289 = (int)Main.worldSurface - 1; */
        rc = conv_i32(sim->main_world_surface, &surface_int);
        if (rc != TR_WG_OK)
            return rc;
        num289 = cs_sub(surface_int, 1);

        /* WorldGen.cs 12211-12222: column scans. */
        for (num290 = num285; num290 < num286; num290 = cs_add(num290, 1)) {
            int32_t num291;

            for (num291 = num288; num291 < num289; num291 = cs_add(num291, 1)) {
                size_t id;
                size_t id_above;

                if (!tr_worldgen_tile_in_array(w, num290, num291)
                    || !tr_worldgen_tile_in_array(w, num290, cs_sub(num291, 1)))
                    return TR_WG_ERR_RANGE;

                id = tr_tile_id(w, num290, num291);
                id_above = tr_tile_id(w, num290, cs_sub(num291, 1));

                /* WorldGen.cs 12213-12215:
                 * if (Main.tile[num290, num291].type == 2
                 *     && Main.tile[num290, num291].active()
                 *     && !Main.tile[num290, num291 - 1].active())
                 *     PlaceTile(num290, num291 - 1, 27, mute: true);
                 */
                if (w->tile_type[id] == (uint16_t)TR_TILE_GRASS
                    && (w->state[id].bits & TR_STATE_ACTIVE) != 0
                    && (w->state[id_above].bits & TR_STATE_ACTIVE) == 0) {
                    rc = tr_worldgen_place_tile(sim, num290, cs_sub(num291, 1),
                                                TR_TILE_SUNFLOWER, true, false,
                                                -1, 0);
                    if (rc < 0)
                        return rc;
                }

                /* WorldGen.cs 12216-12217:
                 * if (Main.tile[num290, num291].active())
                 *     break;
                 */
                if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
                    break;
            }
        }
    }

    return TR_WG_OK;
}
