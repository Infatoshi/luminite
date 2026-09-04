#include "terraria/world_utils.h"

#include <string.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

int tr_world_utils_gen(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                       const tr_gen_shape_t *shape, const tr_gen_action_t *action)
{
    return tr_gen_shape_perform(sim, shape, action, origin_x, origin_y);
}

int tr_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x + 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x - 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y + 1u), 1);
    if (rc < 0)
        return rc;
    return tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y - 1u), 1);
}

void tr_gen_search_init(tr_gen_search_t *s)
{
    if (s == NULL)
        return;
    memset(s, 0, sizeof(*s));
}

static int32_t wu_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t wu_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int cond_check_validity(tr_worldgen_sim_t *sim, const tr_gen_search_t *s,
                               int32_t x, int32_t y, int *ok)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;
    int solid;

    *ok = 0;
    w = sim->world;
    if (s->cond == TR_GEN_COND_IS_SOLID) {
        if (!tr_worldgen_in_world_sim(sim, x, y, 10))
            return TR_WG_OK;
        if (!tr_worldgen_tile_in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, x, y);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            return TR_WG_OK;
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
        if (solid < 0)
            return solid;
        *ok = solid ? 1 : 0;
        return TR_WG_OK;
    }
    if (s->cond == TR_GEN_COND_IS_TILE) {
        if (!tr_worldgen_tile_in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, x, y);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            return TR_WG_OK;
        for (i = 0; i < s->ntypes; i++) {
            if (w->tile_type[id] == s->tile_types[i]) {
                *ok = 1;
                return TR_WG_OK;
            }
        }
        return TR_WG_OK;
    }
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int cond_is_valid(tr_worldgen_sim_t *sim, const tr_gen_search_t *s,
                         int32_t x, int32_t y, int *valid)
{
    int32_t i;
    int32_t j;
    int ok;
    int rc;

    *valid = 0;
    if (s->area == TR_GEN_AREA_NONE) {
        rc = cond_check_validity(sim, s, x, y, &ok);
        if (rc != TR_WG_OK)
            return rc;
        *valid = ok ^ s->invert;
        return TR_WG_OK;
    }
    if (s->area == TR_GEN_AREA_AND) {
        for (i = x; i < wu_add(x, s->area_w); i = wu_add(i, 1)) {
            for (j = y; j < wu_add(y, s->area_h); j = wu_add(j, 1)) {
                rc = cond_check_validity(sim, s, i, j, &ok);
                if (rc != TR_WG_OK)
                    return rc;
                if (!ok) {
                    *valid = s->invert;
                    return TR_WG_OK;
                }
            }
        }
        *valid = !s->invert;
        return TR_WG_OK;
    }
    if (s->area == TR_GEN_AREA_OR) {
        for (i = x; i < wu_add(x, s->area_w); i = wu_add(i, 1)) {
            for (j = y; j < wu_add(y, s->area_h); j = wu_add(j, 1)) {
                rc = cond_check_validity(sim, s, i, j, &ok);
                if (rc != TR_WG_OK)
                    return rc;
                if (ok) {
                    *valid = !s->invert;
                    return TR_WG_OK;
                }
            }
        }
        *valid = s->invert;
        return TR_WG_OK;
    }
    return TR_WG_ERR_UNIMPLEMENTED;
}

int tr_world_utils_find(tr_worldgen_sim_t *sim, int32_t origin_x,
                        int32_t origin_y, const tr_gen_search_t *search,
                        int32_t *out_x, int32_t *out_y, int *found)
{
    int32_t i;
    int32_t x;
    int32_t y;
    int valid;
    int rc;

    if (sim == NULL || sim->world == NULL || search == NULL || out_x == NULL
        || out_y == NULL || found == NULL)
        return TR_WG_ERR_INVAL;
    *found = 0;
    *out_x = 2147483647;
    *out_y = 2147483647;
    for (i = 0; i < search->max_distance; i = wu_add(i, 1)) {
        x = origin_x;
        y = origin_y;
        if (search->dir == TR_GEN_SEARCH_UP)
            y = wu_sub(origin_y, i);
        else if (search->dir == TR_GEN_SEARCH_DOWN) {
            y = wu_add(origin_y, i);
            if (y >= sim->identity.max_tiles_y)
                break;
        } else if (search->dir == TR_GEN_SEARCH_LEFT)
            x = wu_sub(origin_x, i);
        else if (search->dir == TR_GEN_SEARCH_RIGHT)
            x = wu_add(origin_x, i);
        else
            return TR_WG_ERR_INVAL;
        rc = cond_is_valid(sim, search, x, y, &valid);
        if (rc != TR_WG_OK)
            return rc;
        if (valid) {
            *out_x = x;
            *out_y = y;
            *found = 1;
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

int tr_world_utils_wire_line(tr_worldgen_sim_t *sim, int32_t start_x,
                             int32_t start_y, int32_t end_x, int32_t end_y)
{
    tr_world_t *w;
    int32_t point_y;
    int32_t point2_x;
    int32_t i;
    int32_t j;
    size_t id;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    point_y = start_y;
    point2_x = end_x;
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
    for (i = start_x; i <= end_x; i = wu_add(i, 1)) {
        if (!tr_worldgen_tile_in_array(w, i, point_y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, point_y);
        w->state[id].bits |= TR_STATE_WIRE_RED;
    }
    for (j = start_y; j <= end_y; j = wu_add(j, 1)) {
        if (!tr_worldgen_tile_in_array(w, point2_x, j))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, point2_x, j);
        w->state[id].bits |= TR_STATE_WIRE_RED;
    }
    return TR_WG_OK;
}

int tr_world_utils_clear_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors)
{
    tr_world_t *w;
    size_t id;
    int rc;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, wu_add(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, wu_sub(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, wu_add(y, 1), 0);
    if (rc < 0)
        return rc;
    return tr_worldgen_tile_frame(sim, x, wu_sub(y, 1), 0);
}
