/* Registered pass 88: WorldGen "Glowing Mushrooms and Jungle Plants"
 * lambda, WorldGen.cs 12352-12374.
 * GrowTree is WorldGen.cs 18059. PlaceTile 71/61 is WorldGen.cs 43122 /
 * 43074. */

#include "terraria/worldgen_pass_088_glowing_mushrooms.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_MUSHROOM_GRASS = 70,
    TR_TILE_GLOWING_MUSHROOM = 71,
    TR_TILE_JUNGLE_PLANTS = 61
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

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_088_glowing_mushrooms(tr_worldgen_sim_t *sim)
{
    tr_wg_rng_scope("Glowing Mushrooms and Jungle Plants");
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t world_surface_i;
    int32_t num257;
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
    rc = conv_i32(sim->main_world_surface, &world_surface_i);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 12354-12372 */
    for (num257 = 0; num257 < max_x; num257 = cs_add(num257, 1)) {
        int32_t num258;

        for (num258 = 0; num258 < max_y; num258 = cs_add(num258, 1)) {
            size_t id;
            uint16_t type;
            int grown;

            if (num257 < 0 || num258 < 0 || num257 >= w->width
                || num258 >= w->height)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num257, num258);
            if (!active_at(w, id))
                continue;
            type = w->tile_type[id];

            /* WorldGen.cs 12357-12366 */
            if (num258 >= world_surface_i && type == TR_TILE_MUSHROOM_GRASS) {
                size_t above;

                if (num258 < 1)
                    return TR_WG_ERR_RANGE;
                above = tr_tile_id(w, num257, cs_sub(num258, 1));
                if (!active_at(w, above)) {
                    grown = 0;
                    rc = tr_worldgen_grow_tree(sim, num257, num258, &grown);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, above)) {
                        grown = 0;
                        rc = tr_worldgen_grow_tree(sim, num257, num258,
                                                   &grown);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!active_at(w, above)) {
                            grown = 0;
                            rc = tr_worldgen_grow_tree(sim, num257, num258,
                                                       &grown);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (!active_at(w, above)) {
                                rc = tr_worldgen_place_tile(
                                    sim, num257, cs_sub(num258, 1),
                                    TR_TILE_GLOWING_MUSHROOM, true, false, -1,
                                    0);
                                if (rc < 0)
                                    return rc;
                            }
                        }
                    }
                }
            }

            /* WorldGen.cs 12369-12370. Short-circuit skips y-1 when type
             * is not 60. y==0 and type 60 would throw in C#. */
            if (type == TR_TILE_JUNGLE_GRASS) {
                size_t above;

                if (num258 < 1)
                    return TR_WG_ERR_RANGE;
                above = tr_tile_id(w, num257, cs_sub(num258, 1));
                if (!active_at(w, above)) {
                    rc = tr_worldgen_place_tile(sim, num257,
                                                cs_sub(num258, 1),
                                                TR_TILE_JUNGLE_PLANTS, true,
                                                false, -1, 0);
                    if (rc < 0)
                        return rc;
                }
            }
        }
    }

    return TR_WG_OK;
}
