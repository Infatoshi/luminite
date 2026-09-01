#include "terraria/tile_query_fuzz.h"

#include "terraria/tile_query.h"

#include "tile_query_fuzz_platforms.inc"

_Static_assert((int)TR_TILE_QUERY_FUZZ_PLATFORM_COUNT
                   == (int)TR_TILE_ID_COUNT_QUERY,
               "Platforms length is TileID.Count");

int tr_tile_query_fuzz_is_platform(int32_t type)
{
    if (type < 0 || type >= TR_TILE_QUERY_FUZZ_PLATFORM_COUNT)
        return 0;
    return k_tile_platforms[type] != 0;
}

static int tile_in_store(const tr_world_t *w, int32_t x, int32_t y)
{
    if (w == NULL || w->tile_type == NULL || w->state == NULL)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

int tr_tile_query_fuzz_solid_tile2(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int32_t type;
    uint32_t bits;
    int32_t slope;
    int half;
    int top_slope;
    int slope_ok;

    /* C# catch IndexOutOfRange / NullReference => false. */
    if (!tile_in_store(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (!tr_worldgen_tbl_solid(type))
        return 0;
    slope = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    half = (bits & TR_STATE_HALF_BLOCK) != 0;
    top_slope = (slope == 1 || slope == 2);
    slope_ok = (tr_tile_query_fuzz_is_platform(type) && (half || top_slope))
        || (slope == 0);
    if (!slope_ok)
        return 0;
    if (half)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

int tr_tile_query_fuzz_player_los(int32_t x, int32_t y)
{
    /*
     * Oracle:
     *   Rectangle tile = (x * 16, y * 16, 16, 16);
     *   for (i = 0; i < 255; i++)
     *     if (Main.player[i].active && tile.Intersects(screenRect(player[i])))
     *       return true;
     * Dedicated-server b107 restore leaves every player inactive, so the
     * loop never hits. x and y are unused on that path.
     */
    (void)x;
    (void)y;
    return 0;
}

void tr_tile_query_fuzz_get_tile_safely(const tr_world_t *w, int32_t x, int32_t y,
                                        int32_t max_tiles_x, int32_t max_tiles_y,
                                        uint8_t *has_tile, uint16_t *type,
                                        uint16_t *wall)
{
    size_t id;

    if (has_tile == NULL || type == NULL || wall == NULL)
        return;
    *has_tile = 0;
    *type = 0;
    *wall = 0;
    if (w == NULL || w->tile_type == NULL || w->wall_type == NULL
        || w->state == NULL)
        return;
    if (!tr_worldgen_in_world(x, y, 0, max_tiles_x, max_tiles_y)) {
        /* new Tile() has TileId 0, which is cell (0, 0). */
        x = 0;
        y = 0;
    }
    if (!tile_in_store(w, x, y))
        return;
    id = tr_tile_id(w, x, y);
    *has_tile = (uint8_t)((w->state[id].bits & TR_STATE_ACTIVE) != 0);
    *type = w->tile_type[id];
    *wall = w->wall_type[id];
}
