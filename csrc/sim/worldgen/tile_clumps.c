#include "terraria/worldgen_tile_clumps.h"

#include "terraria/tile_query.h"
#include "terraria/worldgen_tile_rules.h"

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

/* 1 match, 0 no-match, negative native error. Mirrors the && chain
 * active() && tileSolid[type] && CanBeClearedDuringGeneration[type]. */
static int tile_match(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t type;
    int solid;

    w = sim->world;
    if (w == NULL || w->tile_type == NULL || w->wall_type == NULL
        || w->liquid == NULL || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    type = (int32_t)w->tile_type[id];
    solid = tr_worldgen_tile_solid(sim, type);
    if (solid < 0)
        return TR_WG_ERR_RANGE;
    if (!solid)
        return 0;
    if (type >= TR_TILE_ID_COUNT)
        return TR_WG_ERR_RANGE;
    if (!tr_tile_can_be_cleared_during_generation(type))
        return 0;
    return 1;
}

int tr_worldgen_tile_counter_next(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t x_hi;
    int32_t y_hi;
    int match;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num < 0)
        return TR_WG_ERR_INVAL;
    /* Source: tileCounterNum >= tileCounterMax is the first || term. */
    if (sim->tile_counter_num >= TR_WG_TILE_COUNTER_CAP)
        return TR_WG_OK;
    x_hi = cs_sub(sim->identity.max_tiles_x, 5);
    y_hi = cs_sub(sim->identity.max_tiles_y, 5);
    if (x < 5 || x > x_hi || y < 5 || y > y_hi)
        return TR_WG_OK;
    match = tile_match(sim, x, y);
    if (match < 0)
        return match;
    if (!match)
        return TR_WG_OK;
    for (i = 0; i < sim->tile_counter_num; i = cs_add(i, 1)) {
        if (sim->tile_counter_x[i] == x && sim->tile_counter_y[i] == y)
            return TR_WG_OK;
    }
    rc = tr_worldgen_tile_counter_visit(sim, x, y);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_tile_counter_next(sim, cs_sub(x, 1), y);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_tile_counter_next(sim, cs_add(x, 1), y);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_tile_counter_next(sim, x, cs_sub(y, 1));
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_tile_counter_next(sim, x, cs_add(y, 1));
}

int tr_worldgen_tile_counter(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    /* Source tileCounter: tileCounterNum = 0; then tileCounterNext. */
    sim->tile_counter_num = 0;
    rc = tr_worldgen_tile_counter_next(sim, x, y);
    if (rc != TR_WG_OK)
        return rc;
    return sim->tile_counter_num;
}

int tr_worldgen_tile_counter_kill(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t i;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num < 0)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    for (i = 0; i < sim->tile_counter_num; i = cs_add(i, 1)) {
        int32_t kx;
        int32_t ky;
        size_t id;

        if (i >= TR_WG_TILE_COUNTER_CAP)
            return TR_WG_ERR_OVERFLOW;
        kx = sim->tile_counter_x[i];
        ky = sim->tile_counter_y[i];
        if (w == NULL || w->state == NULL)
            return TR_WG_ERR_INVAL;
        if (!tr_worldgen_tile_in_array(w, kx, ky))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, kx, ky);
        w->state[id].bits &= ~TR_STATE_ACTIVE;
    }
    return TR_WG_OK;
}

int tr_worldgen_scan_tile_column_and_remove_clumps(tr_worldgen_sim_t *sim,
                                                   int32_t x)
{
    int32_t num;
    int32_t y;
    int32_t i;
    int32_t y_hi;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    num = 0;
    y = 0;
    y_hi = cs_sub(sim->identity.max_tiles_y, 10);
    for (i = 10; i < y_hi; i = cs_add(i, 1)) {
        int match;

        match = tile_match(sim, x, i);
        if (match < 0)
            return match;
        if (match) {
            if (num == 0)
                y = i;
            num = cs_add(num, 1);
            continue;
        }
        if (num > 0 && num < TR_WG_TILE_COUNTER_CAP) {
            int32_t count;

            sim->small_consecutives_found =
                cs_add(sim->small_consecutives_found, 1);
            count = tr_worldgen_tile_counter(sim, x, y);
            if (count < 0)
                return count;
            if (count < TR_WG_TILE_COUNTER_CAP) {
                sim->small_consecutives_eliminated =
                    cs_add(sim->small_consecutives_eliminated, 1);
                rc = tr_worldgen_tile_counter_kill(sim);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        num = 0;
    }
    return TR_WG_OK;
}
