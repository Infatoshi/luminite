/* Registered pass 101: WorldGen "Lihzahrd Altars" lambda,
 * WorldGen.cs 13490-13516. Manual 3x2 altar write (not PlaceTile/Place3x2)
 * using temple coordinates saved by pass 47. SquareTileFrame of 237 is
 * Check3x2 in worldgen_tile_core.c. */

#include "terraria/worldgen_pass_101_lihzahrd_altars.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_LIHZAHRD_BRICK = 226,
    TR_TILE_LIHZAHRD_ALTAR = 237,
    TR_P101_FRAME = 18
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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
    /* WorldGen.cs 13490-13516 has no secret-seed branch. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int in_world(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;

    return x >= 0 && y >= 0 && x < w->width && y < w->height
        && x < sim->identity.max_tiles_x && y < sim->identity.max_tiles_y;
}

int tr_worldgen_pass_101_lihzahrd_altars(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t num58;
    int32_t num59;
    int32_t num62;
    int32_t num63;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    /* WorldGen.cs 13491: progress.Set(1.0); presentation skipped. */

    /* WorldGen.cs 13492-13506: 3x2 altar tiles then brick under each column. */
    for (num58 = 0; num58 < 3; num58 = cs_add(num58, 1)) {
        for (num59 = 0; num59 < 2; num59 = cs_add(num59, 1)) {
            int32_t num60;
            int32_t num61;
            size_t id;

            num60 = cs_add(sim->l_altar_x, num58);
            num61 = cs_add(sim->l_altar_y, num59);
            if (!in_world(sim, num60, num61))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num60, num61);
            /* WorldGen.cs 13496-13499. */
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
            w->state[id].frame_x = (int16_t)cs_mul(num58, TR_P101_FRAME);
            w->state[id].frame_y = (int16_t)cs_mul(num59, TR_P101_FRAME);
        }

        {
            int32_t fx;
            int32_t fy;
            size_t id;

            /* WorldGen.cs 13502-13505. */
            fx = cs_add(sim->l_altar_x, num58);
            fy = cs_add(sim->l_altar_y, 2);
            if (!in_world(sim, fx, fy))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, fx, fy);
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
            w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
            w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_BRICK;
        }
    }

    /* WorldGen.cs 13508-13514: SquareTileFrame default resetFrame true. */
    for (num62 = 0; num62 < 3; num62 = cs_add(num62, 1)) {
        for (num63 = 0; num63 < 2; num63 = cs_add(num63, 1)) {
            int32_t i2;
            int32_t j2;

            i2 = cs_add(sim->l_altar_x, num62);
            j2 = cs_add(sim->l_altar_y, num63);
            rc = tr_worldgen_square_tile_frame(sim, i2, j2, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
