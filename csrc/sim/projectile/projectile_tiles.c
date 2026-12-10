/* Tile-affecting arms of Projectile.Update and Projectile.Kill.
 * Oracle: Projectile.CutTiles / CutTilesAt Projectile.cs 12046-12138,
 * HandleMovement KillTile 14131-14186, Kill SlopeTile 57298.
 *
 * Overlap: Item.NewItem for KillTile plant drops goes through
 * tr_tick_kill_tile -> tr_item_new_item (item_new.c). Projectile.Kill
 * owner-drop for arrows/shuriken/knives is not in 1.4.4.9 Kill; those
 * types skip the 57066 drop arm. ExplodeTiles 57089 stays fail-closed.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

int tr_projectile_tiles_kill_cut(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;
    int rc;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "CutTiles has no sim");
    w = &sim->ck->world;
    if (!w->tile_type || !w->state)
        return TR_TICK_OK;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return TR_TICK_OK;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return TR_TICK_OK;
    t = w->tile_type[tr_tile_id(w, x, y)];
    /* Cracked bricks 481-483 spawn debris projectiles 736-738 after KillTile.
     * WorldGen.cs 46458-46513. That NewProjectile arm is not in this lane. */
    if (t >= 481 && t <= 483) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HandleMovement cut cracked brick Projectile.cs 14160");
    }
    tr_tick_dirty_bind(sim);
    rc = tr_tick_kill_tile(sim, x, y);
    tr_tick_dirty_unbind();
    return rc;
}

int tr_projectile_tiles_slope(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Projectile.Kill aiStyle 10. Projectile.cs 57298. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    return tr_tick_slope_tile(sim, x, y);
}
