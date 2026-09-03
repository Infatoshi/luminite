#include "terraria/worldgen_pass_061_surface_chests.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_sim.h"

enum {
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_WOOD_UNSAFE = 59,
    TR_WALL_LIVING_WOOD = 244,
    TR_P61_X_PAD = 200,
    TR_P61_OCEAN_PAD = 300,
    TR_P61_MAX_TRIES = 2000,
    TR_P61_RADIUS = 50,
    SITE_P61_X = 6100,
    SITE_P61_Y = 6101,
    SITE_P61_OCEAN_RETRY_X = 6102,
    SITE_P61_OCEAN_RETRY_Y = 6103,
    SITE_P61_CHOOSE_WOOD = 6104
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

    if (sim == NULL || sim->world == NULL || sim->chests == NULL)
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

int tr_worldgen_pass_061_surface_chests(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t surf_low;
    int32_t surf_high;
    int32_t total_chests;
    int32_t num536;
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
    if (max_x <= (int32_t)(TR_P61_OCEAN_PAD * 2))
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10306: (int)((double)Main.maxTilesX * 0.005). */
    rc = conv_i32((double)max_x * 0.005, &total_chests);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10313: (int)GenVars.worldSurfaceLow, (int)Main.worldSurface. */
    rc = conv_i32(sim->gen_world_surface_low, &surf_low);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->main_world_surface, &surf_high);
    if (rc != TR_WG_OK)
        return rc;
    if (surf_low >= surf_high)
        return TR_WG_ERR_RANGE;

    tr_wg_rng_scope("Surface Chests");
    for (num536 = 0; num536 < total_chests; num536 = cs_add(num536, 1)) {
        int flag30 = 0;
        int32_t num537 = 0;

        /* WorldGen.cs 10311-10353: while (!flag30). */
        while (!flag30) {
            int32_t num538;
            int32_t num539;
            size_t id538;
            int flag31 = 0;

            /* WorldGen.cs 10312-10313: genRand.Next(200, Main.maxTilesX - 200). */
            num538 = tr_rng_next_range(&sim->gen_rand, TR_P61_X_PAD,
                                       cs_sub(max_x, TR_P61_X_PAD), SITE_P61_X);
            num539 = tr_rng_next_range(&sim->gen_rand, surf_low, surf_high,
                                       SITE_P61_Y);

            /* WorldGen.cs 10318-10322: standard world ocean check loop. */
            while (tr_worldgen_ocean_depths(sim, num538, num539)) {
                num538 = tr_rng_next_range(
                    &sim->gen_rand, TR_P61_OCEAN_PAD,
                    cs_sub(max_x, TR_P61_OCEAN_PAD), SITE_P61_OCEAN_RETRY_X);
                num539 = tr_rng_next_range(&sim->gen_rand, surf_low, surf_high,
                                           SITE_P61_OCEAN_RETRY_Y);
            }

            if (num538 < 0 || num538 >= max_x || num539 < 0 || num539 >= max_y)
                return TR_WG_ERR_RANGE;
            id538 = tr_tile_id(w, num538, num539);

            /* WorldGen.cs 10325-10344. */
            if (!(w->state[id538].bits & TR_STATE_ACTIVE)) {
                uint16_t wall = w->wall_type[id538];

                if (wall == TR_WALL_DIRT_UNSAFE || wall == TR_WALL_WOOD_UNSAFE
                    || wall == TR_WALL_LIVING_WOOD)
                    flag31 = 1;
            } else {
                int32_t num540 = TR_P61_RADIUS;
                int32_t num541 = num538;
                int32_t num542 = num539;
                int32_t num543 = 1;
                int32_t num544;

                for (num544 = cs_sub(num541, num540);
                     num544 <= cs_add(num541, num540);
                     num544 = cs_add(num544, 2)) {
                    int32_t num545;

                    for (num545 = cs_sub(num542, num540);
                         num545 <= cs_add(num542, num540);
                         num545 = cs_add(num545, 2)) {
                        size_t id544;

                        if (num544 < 0 || num544 >= max_x || num545 < 0
                            || num545 >= max_y)
                            return TR_WG_ERR_RANGE;
                        id544 = tr_tile_id(w, num544, num545);
                        if ((double)num545 < sim->main_world_surface
                            && !(w->state[id544].bits & TR_STATE_ACTIVE)
                            && w->wall_type[id544] == TR_WALL_LIVING_WOOD
                            && tr_rng_next_max(&sim->gen_rand, num543,
                                               SITE_P61_CHOOSE_WOOD) == 0) {
                            num543 = cs_add(num543, 1);
                            flag31 = 1;
                            num538 = num544;
                            num539 = num545;
                        }
                    }
                }
            }

            /* WorldGen.cs 10346-10352: AddBuriedChest(num538, num539, 0, true, -1, false, 0). */
            if (flag31) {
                int placed = 0;

                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, num538, num539, 0, 1, -1, 0, 0, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                if (placed)
                    flag30 = 1;
                else {
                    num537 = cs_add(num537, 1);
                    if (num537 >= TR_P61_MAX_TRIES)
                        flag30 = 1;
                }
            } else {
                num537 = cs_add(num537, 1);
                if (num537 >= TR_P61_MAX_TRIES)
                    flag30 = 1;
            }
        }
    }

    return TR_WG_OK;
}
