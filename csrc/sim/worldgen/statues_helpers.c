/* Statues pass helpers. Oracle PlaceTile for types 105/349 calls Place2xX
 * (WorldGen.cs:43443-43454, Place2xX 28867-28917). Type 135 calls Place1x1
 * (43502-43511, Place1x1 30672-30710). PlaceStatueTrap is WorldGen.cs:1016-1031
 * plus WorldUtils.WireLine (WorldUtils.cs:70-87) and WorldGen.PlaceWire WorldGen.cs 41837-41846. */

#include "terraria/worldgen_statues_helpers.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int require_sim(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *out)
{
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return TR_WG_ERR_RANGE;
    *out = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int place_wire(tr_world_t *w, int32_t i, int32_t j)
{
    size_t id;
    int rc;

    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if ((w->state[id].bits & TR_STATE_WIRE_RED) == 0)
        w->state[id].bits |= TR_STATE_WIRE_RED;
    return TR_WG_OK;
}

/* WorldUtils.WireLine. WorldUtils.cs:70-87. */
static int wire_line(tr_world_t *w, int32_t start_x, int32_t start_y,
                     int32_t end_x, int32_t end_y)
{
    int32_t point_y = start_y;
    int32_t point2_x = end_x;
    int32_t i;
    int32_t j;
    int rc;

    if (end_x < start_x) {
        int32_t t = end_x;
        end_x = start_x;
        start_x = t;
    }
    if (end_y < start_y) {
        int32_t t = end_y;
        end_y = start_y;
        start_y = t;
    }
    for (i = start_x; i <= end_x; i = cs_add(i, 1)) {
        rc = place_wire(w, i, point_y);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (j = start_y; j <= end_y; j = cs_add(j, 1)) {
        rc = place_wire(w, point2_x, j);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.PlaceStatueTrap. WorldGen.cs:1016-1031. */
int tr_worldgen_statues_place_statue_trap(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    for (i = -10; i <= 10; i = cs_add(i, 1)) {
        for (j = -10; j <= 10; j = cs_add(j, 1)) {
            int32_t tx = cs_add(x, i);
            int32_t ty = cs_add(y, j);
            size_t id_below;
            size_t id_here;
            int placed;

            rc = tile_id_at(w, tx, cs_add(ty, 1), &id_below);
            if (rc != TR_WG_OK)
                continue;
            rc = tile_id_at(w, tx, ty, &id_here);
            if (rc != TR_WG_OK)
                continue;
            if (active_at(w, id_here))
                continue;
            if (!tr_worldgen_solid_tile2(sim, tx, cs_add(ty, 1)))
                continue;
            if (w->tile_type[id_below] == (uint16_t)TR_TILE_THIN_ICE)
                continue;
            placed = tr_worldgen_place_tile(sim, tx, ty,
                                            TR_TILE_PRESSURE_PLATE, true,
                                            false, -1, 0);
            if (placed < 0)
                return placed;
            if (active_at(w, id_here)
                && w->tile_type[id_here] == (uint16_t)TR_TILE_PRESSURE_PLATE) {
                rc = wire_line(w, x, y, tx, ty);
                if (rc != TR_WG_OK)
                    return rc;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}
