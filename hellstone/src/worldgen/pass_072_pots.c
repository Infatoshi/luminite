/* Registered pass 72: WorldGen "Pots" lambda, WorldGen.cs 10948-11048.
 * Style selection and PlacePot across surface, underground, and underworld.
 * Remix, drunk, and other secret seeds are unsupported. */

#include "terraria/worldgen_pass_072_pots.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_POT = 28,
    TR_P72_RETRY_CAP = 10000,
    SITE_P72_Y = 7200,
    SITE_P72_X = 7201,
    SITE_P72_STYLE = 7202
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
    /* WorldGen.cs 10951-10972 secret-seed branches fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static inline int tile_shimmer(const tr_world_t *w, size_t id)
{
    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_SHIMMER;
}

int tr_worldgen_pass_072_pots(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    double num444;
    int32_t num445;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10949-10950: Main.tileSolid[137] = true; Main.tileSolid[130] = true; */
    if (sim->tile_solid == NULL || sim->tile_solid_len <= 137)
        return TR_WG_ERR_INVAL;
    sim->tile_solid[137] = 1;
    sim->tile_solid[130] = 1;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10975: (double)(Main.maxTilesX * Main.maxTilesY) * 0.0008 */
    num444 = (double)(max_x * max_y) * 0.0008;

    /* WorldGen.cs 10979: for (int num445 = 0; (double)num445 < num444; num445++) */
    for (num445 = 0; (double)num445 < num444; num445 = cs_add(num445, 1)) {
        double num446 = (double)num445 / num444;
        int flag25 = 0;
        int32_t num447 = 0;

        while (!flag25) {
            int32_t num448;
            int32_t num449;
            int flag26;
            int32_t num450;
            int32_t y_limit;

            /* WorldGen.cs 10984: genRand.Next((int)GenVars.worldSurfaceHigh, Main.maxTilesY - 10) */
            num448 = tr_rng_next_range(&sim->gen_rand,
                                       (int32_t)sim->gen_world_surface_high,
                                       cs_sub(max_y, 10), SITE_P72_Y);
            if (num446 > 0.93)
                num448 = cs_sub(max_y, 150);
            else if (num446 > 0.75)
                num448 = (int32_t)sim->gen_world_surface_low;

            /* WorldGen.cs 10990: genRand.Next(20, Main.maxTilesX - 20) */
            num449 = tr_rng_next_range(&sim->gen_rand, 20, cs_sub(max_x, 20),
                                       SITE_P72_X);

            flag26 = 0;
            y_limit = cs_sub(max_y, 20);

            /* WorldGen.cs 10992: for (int num450 = num448; num450 < Main.maxTilesY - 20; num450++) */
            for (num450 = num448; num450 < y_limit; num450 = cs_add(num450, 1)) {
                size_t id_curr;

                if (!tr_worldgen_tile_in_array(w, num449, num450))
                    return TR_WG_ERR_RANGE;
                id_curr = tr_tile_id(w, num449, num450);

                if (!flag26) {
                    /* WorldGen.cs 10994: tile active, tileSolid, above not lava, above not shimmer */
                    size_t id_above;
                    int solid;

                    if (!tr_worldgen_tile_in_array(w, num449, cs_sub(num450, 1)))
                        return TR_WG_ERR_RANGE;
                    id_above = tr_tile_id(w, num449, cs_sub(num450, 1));

                    solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id_curr]);
                    if (solid < 0)
                        solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[id_curr]);

                    if ((w->state[id_curr].bits & TR_STATE_ACTIVE) != 0
                        && solid
                        && !tr_worldgen_tile_lava(w, id_above)
                        && !tile_shimmer(w, id_above)) {
                        flag26 = 1;
                    }
                } else if (!((double)num450 < sim->main_world_surface)
                           || w->wall_type[id_curr] != 0) {
                    /* WorldGen.cs 10997-11036: style selection */
                    int32_t style = tr_rng_next_range(&sim->gen_rand, 0, 4,
                                                      SITE_P72_STYLE);
                    int32_t num451 = 0;
                    int32_t num452 = 0;

                    if (num450 < cs_sub(max_y, 5)) {
                        size_t id_below = tr_tile_id(w, num449, cs_add(num450, 1));
                        num451 = (int32_t)w->tile_type[id_below];
                        num452 = (int32_t)w->wall_type[id_curr];
                    }

                    if (num451 == 147 || num451 == 161 || num451 == 162)
                        style = tr_rng_next_range(&sim->gen_rand, 4, 7,
                                                  SITE_P72_STYLE);

                    if (num451 == 60)
                        style = tr_rng_next_range(&sim->gen_rand, 7, 10,
                                                  SITE_P72_STYLE);

                    if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id_curr]))
                        style = tr_rng_next_range(&sim->gen_rand, 10, 13,
                                                  SITE_P72_STYLE);

                    if (num451 == 41 || num451 == 43 || num451 == 44
                        || num451 == 481 || num451 == 482 || num451 == 483)
                        style = tr_rng_next_range(&sim->gen_rand, 10, 13,
                                                  SITE_P72_STYLE);

                    if (num451 == 22 || num451 == 23 || num451 == 25)
                        style = tr_rng_next_range(&sim->gen_rand, 16, 19,
                                                  SITE_P72_STYLE);

                    if (num451 == 199 || num451 == 203 || num451 == 204
                        || num451 == 200)
                        style = tr_rng_next_range(&sim->gen_rand, 22, 25,
                                                  SITE_P72_STYLE);

                    if (num451 == 367)
                        style = tr_rng_next_range(&sim->gen_rand, 31, 34,
                                                  SITE_P72_STYLE);

                    if (num451 == 226)
                        style = tr_rng_next_range(&sim->gen_rand, 28, 31,
                                                  SITE_P72_STYLE);

                    if (num452 == 187 || num452 == 216)
                        style = tr_rng_next_range(&sim->gen_rand, 34, 37,
                                                  SITE_P72_STYLE);

                    if (num450 > cs_sub(max_y, 200))
                        style = tr_rng_next_range(&sim->gen_rand, 13, 16,
                                                  SITE_P72_STYLE);

                    /* WorldGen.cs 11037: placement check */
                    if (!tr_worldgen_ocean_depths(sim, num449, num450)
                        && !tile_shimmer(w, id_curr)) {
                        rc = tr_worldgen_place_pot(sim, num449, num450,
                                                   (uint16_t)TR_TILE_POT,
                                                   style);
                        if (rc < 0)
                            return rc;
                        if (rc == 1) {
                            flag25 = 1;
                            break;
                        }
                    }

                    num447 = cs_add(num447, 1);
                    if (num447 >= TR_P72_RETRY_CAP) {
                        flag25 = 1;
                        break;
                    }
                }
            }
        }
    }

    return TR_WG_OK;
}
