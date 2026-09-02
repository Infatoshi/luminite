#include "terraria/worldgen_place_3x2.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum { TR_TILE_ID_COUNT_PLACE = 693 };

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0 || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void write_tile_frame(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int16_t fx, int16_t fy)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}

int tr_worldgen_place_3x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t num;
    int32_t mx;
    int32_t my;
    int flag2;
    int st;
    int16_t num2;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (type != (uint16_t)TR_TILE_ALTAR_3X2 && type != 77)
        return TR_WG_ERR_UNIMPLEMENTED;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    /* WorldGen.cs:37035 bounds. */
    if (x < 5 || x > cs_sub(mx, 5) || y < 5 || y > cs_sub(my, 5))
        return TR_WG_OK;

    flag2 = 1;
    num = cs_sub(y, 1);
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t below_type;

        for (j = num; j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag2 = 0;
        }
        if (!tr_worldgen_tile_in_array(w, i, cs_add(y, 1)))
            return TR_WG_ERR_RANGE;
        below_type = (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(y, 1))];
        if (below_type < 0 || below_type >= TR_TILE_ID_COUNT_PLACE)
            return TR_WG_ERR_RANGE;
        /* default branch for type 26: Boulders then SolidTile2. WorldGen.cs:37065 */
        if (type == (uint16_t)TR_TILE_ALTAR_3X2 && tr_tile_sets_boulders(below_type))
            flag2 = 0;
        st = tr_worldgen_solid_tile2(sim, i, cs_add(y, 1));
        if (st < 0)
            return st;
        if (!st)
            flag2 = 0;
    }

    if (!flag2)
        return TR_WG_OK;

    num2 = tr_i32_to_i16(cs_mul(54, style));
    if (!tr_worldgen_tile_in_array(w, cs_sub(x, 1), cs_sub(y, 1))
        || !tr_worldgen_tile_in_array(w, x, cs_sub(y, 1))
        || !tr_worldgen_tile_in_array(w, cs_add(x, 1), cs_sub(y, 1))
        || !tr_worldgen_tile_in_array(w, cs_sub(x, 1), y)
        || !tr_worldgen_tile_in_array(w, x, y)
        || !tr_worldgen_tile_in_array(w, cs_add(x, 1), y))
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs:37114-37137 two-row write. flag is false for type 26. */
    write_tile_frame(w, cs_sub(x, 1), cs_sub(y, 1), type, num2, 0);
    write_tile_frame(w, x, cs_sub(y, 1), type, tr_i32_to_i16(cs_add((int32_t)num2, 18)),
                     0);
    write_tile_frame(w, cs_add(x, 1), cs_sub(y, 1), type,
                     tr_i32_to_i16(cs_add((int32_t)num2, 36)), 0);
    write_tile_frame(w, cs_sub(x, 1), y, type, num2, 18);
    write_tile_frame(w, x, y, type, tr_i32_to_i16(cs_add((int32_t)num2, 18)), 18);
    write_tile_frame(w, cs_add(x, 1), y, type, tr_i32_to_i16(cs_add((int32_t)num2, 36)),
                     18);
    return TR_WG_OK;
}
