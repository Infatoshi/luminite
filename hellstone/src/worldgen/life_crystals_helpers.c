#include "terraria/worldgen_life_crystals_helpers.h"

#include <stdint.h>

#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"

enum { TR_TILE_ID_COUNT_HEART = 693 };

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_sim(const tr_worldgen_sim_t *sim)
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

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    uint32_t bits;

    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

/* Tile.blockType. Tile.cs 241-251. */
static int block_type_at(const tr_world_t *w, size_t id)
{
    int32_t sl;

    if (half_at(w, id))
        return 1;
    sl = slope_at(w, id);
    if (sl > 0)
        return sl + 1;
    return 0;
}

static void clear_slope_and_half(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

/* INTEGRATE: replace with tr_worldgen_tile_shimmer when tile_query owns it.
 * Tile.shimmer(): LiquidType == LiquidID.Shimmer. Tile.cs 420,
 * Tile.TML.VanillaRemapping.cs 173. */
static int tile_shimmer(const tr_world_t *w, size_t id)
{
    uint8_t ltype;

    ltype = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    return ltype == (uint8_t)TR_LIQUID_SHIMMER;
}

static int write_heart(tr_world_t *w, int32_t x, int32_t y, int16_t fx,
                       int16_t fy)
{
    size_t id;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    /* WorldGen.cs 19952-19967: active, type, frameX, frameY. */
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_LIFE_CRYSTAL;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
    return TR_WG_OK;
}

int tr_worldgen_add_life_crystal(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int *placed)
{
    /* WorldGen.cs 19917-19973. */
    tr_world_t *w;
    int32_t k;
    int32_t max_y;
    int rc;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_y = sim->identity.max_tiles_y;
    for (k = j; k < max_y; k = cs_add(k, 1)) {
        size_t id;
        int32_t type;
        int solid;
        int32_t num;
        int32_t y_top;
        int32_t x_left;
        size_t top_id;
        int empty;
        int32_t wall;
        size_t mid_id;
        size_t support_l;
        size_t support_r;

        if (!tr_worldgen_tile_in_array(w, i, k))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, k);
        /* WorldGen.cs 19920: active() && tileSolid[type], short-circuit. */
        if (!active_at(w, id))
            continue;
        type = (int32_t)w->tile_type[id];
        if (type < 0 || type >= sim->tile_solid_len
            || type >= TR_TILE_ID_COUNT_HEART)
            return TR_WG_ERR_RANGE;
        solid = tr_worldgen_tile_solid(sim, type);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        if (!solid)
            continue;

        num = cs_sub(k, 1);
        y_top = cs_sub(num, 1);
        x_left = cs_sub(i, 1);
        /* WorldGen.cs 19922: tile[i, num-1].lava() first, then [i-1, num-1]. */
        if (!tr_worldgen_tile_in_array(w, i, y_top))
            return TR_WG_ERR_RANGE;
        top_id = tr_tile_id(w, i, y_top);
        if (tr_worldgen_tile_lava(w, top_id))
            return TR_WG_OK;
        if (!tr_worldgen_tile_in_array(w, x_left, y_top))
            return TR_WG_ERR_RANGE;
        if (tr_worldgen_tile_lava(w, tr_tile_id(w, x_left, y_top)))
            return TR_WG_OK;

        /* WorldGen.cs 19925: tile[i, num-1].shimmer(). */
        if (tile_shimmer(w, top_id))
            return TR_WG_OK;

        /* WorldGen.cs 19928 EmptyTileCheck(i-1, i, num-1, num), ignoreID -1.
         * Owner: tr_worldgen_empty_tile_check, WorldGen.cs 19513-19599. */
        rc = tr_worldgen_empty_tile_check(sim, x_left, i, y_top, num, -1,
                                          &empty);
        if (rc != TR_WG_OK)
            return (rc < 0) ? rc : TR_WG_ERR_RANGE;
        if (!empty)
            return TR_WG_OK;

        /* WorldGen.cs 19931 Main.wallDungeon[tile[i, num].wall]. */
        if (!tr_worldgen_tile_in_array(w, i, num))
            return TR_WG_ERR_RANGE;
        mid_id = tr_tile_id(w, i, num);
        wall = (int32_t)w->wall_type[mid_id];
        if (wall < 0 || wall >= TR_WALL_SETS_COUNT)
            return TR_WG_ERR_RANGE;
        if (tr_wall_sets_main_wall_dungeon(wall))
            return TR_WG_OK;

        /* WorldGen.cs 19934-19940 support tiles at (i-1, num+1) and (i, num+1). */
        if (!tr_worldgen_tile_in_array(w, x_left, cs_add(num, 1)))
            return TR_WG_ERR_RANGE;
        if (!tr_worldgen_tile_in_array(w, i, cs_add(num, 1)))
            return TR_WG_ERR_RANGE;
        support_l = tr_tile_id(w, x_left, cs_add(num, 1));
        support_r = tr_tile_id(w, i, cs_add(num, 1));
        if (!nactive_at(w, support_l))
            return TR_WG_OK;
        type = (int32_t)w->tile_type[support_l];
        if (type < 0 || type >= sim->tile_solid_len
            || type >= TR_TILE_ID_COUNT_HEART)
            return TR_WG_ERR_RANGE;
        solid = tr_worldgen_tile_solid(sim, type);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        if (!solid)
            return TR_WG_OK;
        if (!nactive_at(w, support_r))
            return TR_WG_OK;
        type = (int32_t)w->tile_type[support_r];
        if (type < 0 || type >= sim->tile_solid_len
            || type >= TR_TILE_ID_COUNT_HEART)
            return TR_WG_ERR_RANGE;
        solid = tr_worldgen_tile_solid(sim, type);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        if (!solid)
            return TR_WG_OK;

        /* WorldGen.cs 19942-19950: slope(0) then halfBrick(false). */
        if (block_type_at(w, support_l) != 0)
            clear_slope_and_half(w, support_l);
        if (block_type_at(w, support_r) != 0)
            clear_slope_and_half(w, support_r);

        rc = write_heart(w, x_left, y_top, (int16_t)0, (int16_t)0);
        if (rc != TR_WG_OK)
            return rc;
        rc = write_heart(w, i, y_top, (int16_t)18, (int16_t)0);
        if (rc != TR_WG_OK)
            return rc;
        rc = write_heart(w, x_left, num, (int16_t)0, (int16_t)18);
        if (rc != TR_WG_OK)
            return rc;
        rc = write_heart(w, i, num, (int16_t)18, (int16_t)18);
        if (rc != TR_WG_OK)
            return rc;
        *placed = 1;
        return TR_WG_OK;
    }
    return TR_WG_OK;
}
