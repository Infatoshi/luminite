#include "terraria/worldgen_place_wall.h"

#include "terraria/wall_frame.h"

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width < 2 || w->height < 2)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

/* WorldGen.PlaceWall WorldGen.cs 55445-55459 */
int tr_worldgen_place_wall(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, bool mute)
{
    tr_world_t *w;
    size_t id;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    /* True OOB before type. Oracle i<=1 never indexes a negative i. */
    if (i < 0 || j < 0 || i >= w->width || j >= w->height)
        return TR_WG_ERR_RANGE;

    /* Oracle: i<=1 || j<=1 || i>=maxTilesX-2 || j>=maxTilesY-2 return. */
    if (i <= 1 || j <= 1 || i >= w->width - 2 || j >= w->height - 2)
        return TR_WG_OK;

    if (type < 0 || type >= TR_WALL_ID_COUNT)
        return TR_WG_ERR_INVAL;

    id = tr_tile_id(w, i, j);
    if (w->wall_type[id] != 0)
        return TR_WG_OK;

    if (!mute && !sim->identity.dedicated_server)
        return TR_WG_ERR_INVAL;

    /*
     * Accepted writes cannot fail in SquareWallFrame. Legal i,j sit in
     * [2, width-3] x [2, height-3], so the 3x3 is in-world and inside
     * WallFrame's interior. type is below WallID.Count, so the center is
     * not clamped. reset_frame true draws Next(0, 3) in {0,1,2}; wall 21
     * may set 2. Neighbors keep a 2-bit frame number 0-3. Large-frame
     * lookups are 0-3. Merge mask is 0-15 plus center lookup 0-4, so
     * style is 0-19. Empty-mod WallLoader.WallFrame returns true.
     */
    w->wall_type[id] = (uint16_t)type;
    return tr_worldgen_square_wall_frame(sim, i, j, true);
}
