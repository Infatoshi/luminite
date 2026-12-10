/* Tick-time WorldGen.SquareTileFrame / TileFrame / Framing.WallFrame /
 * WorldGen.SquareWallFrame. WorldGen.cs:59379-59402, 60252; Framing.cs:320.
 *
 * Merge tables, grass/dirt/stone frameX/Y, and most Check* arms live in
 * worldgen_tile_core.c. This file owns the tick-time 3x3 loop order, the
 * resetFrame / noBreak arguments, WallFrame, and the phase wrappers every
 * world and player lane calls. */

#include "terraria/world/tile_frame.h"

#include "terraria/tick_worldgen.h"

#include <stdint.h>

static void unpack_xy(int32_t slot, int32_t *x, int32_t *y)
{
    *x = (int32_t)((uint32_t)slot >> 16);
    *y = (int32_t)((uint32_t)slot & 0xffffu);
}

int tr_world_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                        int reset_frame, int no_break)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    /* WorldGen.cs:60277. Reframe passes noBreak true; SquareTileFrame and
     * these fixtures pass false. Frame-important noBreak is unported. */
    if (no_break)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED WorldGen.cs:60252 TileFrame "
                                "noBreak at %d,%d", (int)i, (int)j);
    return tr_tick_tile_frame_ex(sim, i, j, reset_frame);
}

int tr_world_square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!tr_tick_wg_is_attached(sim)) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    /* WorldGen.cs:59379-59390. Neighbors resetFrame false; center true. */
    rc = tr_world_tile_frame(sim, i - 1, j - 1, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i - 1, j, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i - 1, j + 1, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i, j - 1, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i, j, 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i, j + 1, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i + 1, j - 1, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i + 1, j, 0, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_tile_frame(sim, i + 1, j + 1, 0, 0);
out:
    if (attached_here)
        tr_tick_wg_detach(sim);
    return rc;
}

int tr_world_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                        int reset_frame)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    return tr_tick_wall_frame(sim, i, j, reset_frame);
}

int tr_world_square_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int rc;
    int attached_here = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!tr_tick_wg_is_attached(sim)) {
        rc = tr_tick_wg_attach(sim);
        if (rc != TR_TICK_OK)
            return rc;
        attached_here = 1;
    }
    /* WorldGen.cs:59392-59402. Neighbors resetFrame false; center true. */
    rc = tr_world_wall_frame(sim, i - 1, j - 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i - 1, j, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i - 1, j + 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i, j - 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i, j, 1);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i, j + 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i + 1, j - 1, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i + 1, j, 0);
    if (rc != TR_TICK_OK)
        goto out;
    rc = tr_world_wall_frame(sim, i + 1, j + 1, 0);
out:
    if (attached_here)
        tr_tick_wg_detach(sim);
    return rc;
}

int tr_tick_phase_square_tile_frame(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    return tr_world_square_tile_frame(sim, x, y);
}

int tr_tick_phase_tile_frame(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    /* Direct TileFrame from this phase uses resetFrame true. */
    return tr_world_tile_frame(sim, x, y, 1, 0);
}

int tr_tick_phase_square_wall_frame(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    return tr_world_square_wall_frame(sim, x, y);
}

int tr_tick_phase_wall_frame(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    return tr_world_wall_frame(sim, x, y, 1);
}
