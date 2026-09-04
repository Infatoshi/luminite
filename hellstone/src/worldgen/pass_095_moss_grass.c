/* Registered pass 95: WorldGen "Moss Grass" lambda, WorldGen.cs 12826-12853.
 * Walks the world and PlaceTile type 184 on inactive faces of moss blocks. */

#include "terraria/worldgen_pass_095_moss_grass.h"

#include <stdint.h>

#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_MOSS_PLANT = 184,
    TR_P95_PAD = 5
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
    /* WorldGen.cs 12826-12853 has no secret-seed branch. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_095_moss_grass(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t num179;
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

    /* WorldGen.cs 12828-12829: 5 .. maxTilesX/Y - 5. */
    x_hi = cs_sub(max_x, TR_P95_PAD);
    y_hi = cs_sub(max_y, TR_P95_PAD);

    for (num179 = TR_P95_PAD; num179 < x_hi; num179 = cs_add(num179, 1)) {
        int32_t num180;

        for (num180 = TR_P95_PAD; num180 < y_hi; num180 = cs_add(num180, 1)) {
            size_t id;
            int32_t num181;

            if (!tr_worldgen_tile_in_array(w, num179, num180))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num179, num180);
            /* WorldGen.cs 12830: active && Main.tileMoss[type]. */
            if (!tile_active(w, id)
                || !tr_tile_sets_main_tile_moss((int32_t)w->tile_type[id]))
                continue;
            for (num181 = 0; num181 < 4; num181 = cs_add(num181, 1)) {
                int32_t num182 = num179;
                int32_t num183 = num180;
                size_t nid;
                int placed;

                /* WorldGen.cs 12834-12844. */
                if (num181 == 0)
                    num182 = cs_sub(num182, 1);
                if (num181 == 1)
                    num182 = cs_add(num182, 1);
                if (num181 == 2)
                    num183 = cs_sub(num183, 1);
                if (num181 == 3)
                    num183 = cs_add(num183, 1);
                if (!tr_worldgen_tile_in_array(w, num182, num183))
                    return TR_WG_ERR_RANGE;
                nid = tr_tile_id(w, num182, num183);
                if (tile_active(w, nid))
                    continue;
                /* WorldGen.cs 12847: PlaceTile(..., 184, mute: true). */
                placed = tr_worldgen_place_tile(sim, num182, num183,
                                                TR_TILE_MOSS_PLANT, true, false,
                                                -1, 0);
                if (placed < 0)
                    return placed;
            }
        }
    }
    return TR_WG_OK;
}
