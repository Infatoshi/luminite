#include "terraria/worldgen_ice_helpers.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_THIN_ICE = 162,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_P56_FLOOR_PAD = 50,
    TR_P56_TOP_PAD = 10
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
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

static int watery_scan_down(const tr_worldgen_sim_t *sim, int32_t i, int32_t *num)
{
    const tr_world_t *w = sim->world;
    int32_t floor_lim;
    int32_t y;

    y = *num;
    floor_lim = cs_sub(max_y(sim), TR_P56_FLOOR_PAD);
    while (1) {
        size_t id;

        if (!in_array(w, i, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, y);
        if (active_at(w, id) || w->liquid[id].amount == 0)
            break;
        y = cs_add(y, 1);
        if (y > floor_lim)
            return 2;
    }
    *num = y;
    return TR_WG_OK;
}

static int watery_scan_up(const tr_worldgen_sim_t *sim, int32_t i, int32_t *num)
{
    const tr_world_t *w = sim->world;
    int32_t y;

    y = *num;
    while (1) {
        size_t id;

        if (!in_array(w, i, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, y);
        if (w->liquid[id].amount == 0)
            break;
        y = cs_sub(y, 1);
        if (y < TR_P56_TOP_PAD)
            return 2;
    }
    *num = y;
    return TR_WG_OK;
}

static int watery_left_ok(const tr_world_t *w, int32_t num2, int32_t num,
                          int *ok)
{
    size_t id;
    size_t above;
    size_t side;

    *ok = 0;
    if (!in_array(w, num2, num) || !in_array(w, num2, cs_sub(num, 1)))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, num2, num);
    above = tr_tile_id(w, num2, cs_sub(num, 1));
    if (active_at(w, id) || w->liquid[id].amount == 0
        || w->liquid[above].amount != 0 || active_at(w, above))
        return TR_WG_OK;
    if (!in_array(w, cs_sub(num2, 1), num))
        return TR_WG_ERR_RANGE;
    side = tr_tile_id(w, cs_sub(num2, 1), num);
    if (half_at(w, side))
        return TR_WG_OK;
    *ok = 1;
    return TR_WG_OK;
}

static int watery_right_ok(const tr_world_t *w, int32_t num2, int32_t num,
                           int *ok)
{
    size_t id;
    size_t above;
    size_t side;

    *ok = 0;
    if (!in_array(w, num2, num) || !in_array(w, num2, cs_sub(num, 1)))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, num2, num);
    above = tr_tile_id(w, num2, cs_sub(num, 1));
    if (active_at(w, id) || w->liquid[id].amount == 0
        || w->liquid[above].amount != 0 || active_at(w, above))
        return TR_WG_OK;
    if (!in_array(w, cs_add(num2, 1), num))
        return TR_WG_ERR_RANGE;
    side = tr_tile_id(w, cs_add(num2, 1), num);
    if (half_at(w, side))
        return TR_WG_OK;
    *ok = 1;
    return TR_WG_OK;
}

int tr_worldgen_make_watery_ice_thing(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t t;
    int rc;
    int ok;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    /* WorldGen.cs 58897-58934 MakeWateryIceThing. 58899: liquid <= 0 ||
     * active() || (lava() && !remixWorld). */
    if (w->liquid[id].amount <= 0 || active_at(w, id)
        || tr_worldgen_tile_lava(w, id))
        return TR_WG_OK;

    num = j;
    rc = watery_scan_down(sim, i, &num);
    if (rc < 0)
        return rc;
    if (rc == 2)
        return TR_WG_OK;
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    t = (int32_t)w->tile_type[tr_tile_id(w, i, num)];
    if (t != TR_TILE_SNOW && t != TR_TILE_ICE)
        return TR_WG_OK;

    num = cs_sub(num, 1);
    rc = watery_scan_up(sim, i, &num);
    if (rc < 0)
        return rc;
    if (rc == 2)
        return TR_WG_OK;
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    if (active_at(w, tr_tile_id(w, i, num)))
        return TR_WG_OK;

    num = cs_add(num, 1);
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    if (!active_at(w, tr_tile_id(w, i, num))) {
        num2 = i;
        rc = watery_left_ok(w, num2, num, &ok);
        if (rc != TR_WG_OK)
            return rc;
        while (ok) {
            /* INTEGRATE: frame_162_inner / place_tile_162 removed. PlaceTile
             * type 162 is tr_worldgen_place_tile (WorldGen.cs 43604-43609).
             * TileFrame IcesSnow merge is worldgen_tile_core.c 61818. */
            rc = tr_worldgen_place_tile(sim, num2, num, TR_TILE_THIN_ICE, true,
                                        false, -1, 0);
            if (rc < 0)
                return rc;
            num2 = cs_sub(num2, 1);
            rc = watery_left_ok(w, num2, num, &ok);
            if (rc != TR_WG_OK)
                return rc;
        }
        for (num2 = cs_add(i, 1);; num2 = cs_add(num2, 1)) {
            rc = watery_right_ok(w, num2, num, &ok);
            if (rc != TR_WG_OK)
                return rc;
            if (!ok)
                break;
            rc = tr_worldgen_place_tile(sim, num2, num, TR_TILE_THIN_ICE, true,
                                        false, -1, 0);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}
