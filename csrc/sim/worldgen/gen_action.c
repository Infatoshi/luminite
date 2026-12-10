#include "terraria/gen_action.h"

#include <stdio.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_BLOTCH_DISCARD = 2010,
    SITE_BLOTCH_CHANCE = 2011,
    SITE_BLOTCH_X0 = 2012,
    SITE_BLOTCH_X1 = 2013,
    SITE_BLOTCH_Y0 = 2014,
    SITE_BLOTCH_Y1 = 2015,
    SITE_DITHER = 2016,
    SITE_VINES = 2017,
    SITE_GRASS = 2018,
    SITE_RUNNER = 2019
};

#define TR_STATE_WALL_COLOR_MASK UINT32_C(0x00001f00)
#define TR_STATE_WALL_FRAME_X_MASK UINT32_C(0x001e0000)
#define TR_STATE_WALL_FRAME_Y_MASK UINT32_C(0x00e00000)
#define TR_STATE_WIRE_MASK UINT32_C(0xf0000000)
#define TR_STATE_KEEP_SET_TILE \
    (TR_STATE_ACTUATED | TR_STATE_ACTUATOR | TR_STATE_WIRE_MASK \
     | TR_STATE_FRAME_NUMBER_MASK | UINT32_C(0x00018000))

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
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int32_t i32_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int fail_node(const tr_gen_action_node_t *n)
{
    if (n->return_false_on_failure)
        return 0;
    return 1;
}

static int append_node(tr_gen_action_t *a, tr_gen_action_node_t **out)
{
    tr_gen_action_node_t *n;
    int32_t idx;

    if (a == NULL || out == NULL)
        return TR_WG_ERR_INVAL;
    if (a->count < 0 || a->count > TR_GEN_ACTION_NODE_CAP)
        return TR_WG_ERR_INVAL;
    if (a->count >= TR_GEN_ACTION_NODE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = a->count;
    n = &a->nodes[idx];
    memset(n, 0, sizeof(*n));
    n->return_false_on_failure = 1;
    n->output_slot = -1;
    n->next = -1;
    n->shape_slot = -1;
    if (idx > 0)
        a->nodes[idx - 1].next = idx;
    if (a->count == 0)
        a->root = 0;
    a->count++;
    *out = n;
    return idx;
}

void tr_gen_action_init(tr_gen_action_t *a)
{
    if (a == NULL)
        return;
    memset(a, 0, sizeof(*a));
    a->root = -1;
}

int tr_gen_action_set_tile(tr_gen_action_t *a, uint16_t type, int set_self_frames,
                           int set_neighbor_frames)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SET_TILE;
    n->type = type;
    n->flag_a = set_self_frames ? 1u : 0u;
    n->flag_b = set_neighbor_frames ? 1u : 0u;
    return idx;
}

int tr_gen_action_clear(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_CLEAR;
    return idx;
}

int tr_gen_action_clear_tile(tr_gen_action_t *a, int frame_neighbors)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_CLEAR_TILE;
    n->flag_a = frame_neighbors ? 1u : 0u;
    return idx;
}

int tr_gen_action_place_wall(tr_gen_action_t *a, uint16_t type, int neighbors)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_PLACE_WALL;
    n->type = type;
    n->flag_a = neighbors ? 1u : 0u;
    return idx;
}

int tr_gen_action_smooth(tr_gen_action_t *a, int apply_to_neighbors)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SMOOTH;
    n->flag_a = apply_to_neighbors ? 1u : 0u;
    return idx;
}

int tr_gen_action_blotches_default(tr_gen_action_t *a)
{
    return tr_gen_action_blotches(a, 2, 0.3);
}

int tr_gen_action_blotches(tr_gen_action_t *a, int32_t scale, double chance)
{
    return tr_gen_action_blotches_sides(a, scale, scale, scale, scale, chance);
}

int tr_gen_action_blotches_xy(tr_gen_action_t *a, int32_t x_scale, int32_t y_scale,
                              double chance)
{
    return tr_gen_action_blotches_sides(a, x_scale, y_scale, x_scale, y_scale,
                                        chance);
}

int tr_gen_action_blotches_sides(tr_gen_action_t *a, int32_t left, int32_t up,
                                 int32_t right, int32_t down, double chance)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_BLOTCHES;
    n->a = left;
    n->b = up;
    n->c = right;
    n->d = down;
    n->chance = chance;
    return idx;
}

int tr_gen_action_is_solid(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_IS_SOLID;
    return idx;
}

int tr_gen_action_skip_walls(tr_gen_action_t *a, const uint16_t *types, int32_t n)
{
    tr_gen_action_node_t *node;
    int idx;
    int32_t i;

    if (types == NULL || n <= 0)
        return TR_WG_ERR_INVAL;
    if (n > TR_GEN_ACTION_TYPE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = append_node(a, &node);
    if (idx < 0)
        return idx;
    node->kind = (uint8_t)TR_GEN_ACTION_SKIP_WALLS;
    node->ntypes = n;
    for (i = 0; i < n; i++)
        node->types[i] = types[i];
    return idx;
}

int tr_gen_action_skip_wall(tr_gen_action_t *a, uint16_t type)
{
    uint16_t t = type;

    return tr_gen_action_skip_walls(a, &t, 1);
}

int tr_gen_action_expand(tr_gen_action_t *a, int32_t expansion)
{
    return tr_gen_action_expand_xy(a, expansion, expansion);
}

int tr_gen_action_expand_xy(tr_gen_action_t *a, int32_t x_expansion,
                            int32_t y_expansion)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_EXPAND;
    n->a = x_expansion;
    n->b = y_expansion;
    return idx;
}

int tr_gen_action_offset(tr_gen_action_t *a, int32_t x, int32_t y)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_OFFSET;
    n->a = x;
    n->b = y;
    return idx;
}

int tr_gen_action_only_tiles(tr_gen_action_t *a, const uint16_t *types, int32_t n)
{
    tr_gen_action_node_t *node;
    int idx;
    int32_t i;

    if (types == NULL || n <= 0)
        return TR_WG_ERR_INVAL;
    if (n > TR_GEN_ACTION_TYPE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = append_node(a, &node);
    if (idx < 0)
        return idx;
    node->kind = (uint8_t)TR_GEN_ACTION_ONLY_TILES;
    node->ntypes = n;
    for (i = 0; i < n; i++)
        node->types[i] = types[i];
    return idx;
}

int tr_gen_action_only_tile(tr_gen_action_t *a, uint16_t type)
{
    uint16_t t = type;

    return tr_gen_action_only_tiles(a, &t, 1);
}

int tr_gen_action_not_in_shape(tr_gen_action_t *a, int32_t shape_slot)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_NOT_IN_SHAPE;
    n->shape_slot = shape_slot;
    return idx;
}

int tr_gen_action_dither(tr_gen_action_t *a, double failure_chance)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_DITHER;
    n->chance = failure_chance;
    return idx;
}

int tr_gen_action_dither_default(tr_gen_action_t *a)
{
    return tr_gen_action_dither(a, 0.5);
}

int tr_gen_action_set_tile_keep_wall(tr_gen_action_t *a, uint16_t type,
                                     int set_self_frames,
                                     int set_neighbor_frames)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SET_TILE_KEEP_WALL;
    n->type = type;
    n->flag_a = set_self_frames ? 1u : 0u;
    n->flag_b = set_neighbor_frames ? 1u : 0u;
    return idx;
}

int tr_gen_action_set_frames(tr_gen_action_t *a, int frame_neighbors)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SET_FRAMES;
    n->flag_a = frame_neighbors ? 1u : 0u;
    return idx;
}

int tr_gen_action_clear_wall(tr_gen_action_t *a, int frame_neighbors)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_CLEAR_WALL;
    n->flag_a = frame_neighbors ? 1u : 0u;
    return idx;
}

int tr_gen_action_clear_metadata(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_CLEAR_METADATA;
    return idx;
}

int tr_gen_action_only_walls(tr_gen_action_t *a, const uint16_t *types, int32_t n)
{
    tr_gen_action_node_t *node;
    int idx;
    int32_t i;

    if (types == NULL || n <= 0)
        return TR_WG_ERR_INVAL;
    if (n > TR_GEN_ACTION_TYPE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = append_node(a, &node);
    if (idx < 0)
        return idx;
    node->kind = (uint8_t)TR_GEN_ACTION_ONLY_WALLS;
    node->ntypes = n;
    for (i = 0; i < n; i++)
        node->types[i] = types[i];
    return idx;
}

int tr_gen_action_only_wall(tr_gen_action_t *a, uint16_t type)
{
    uint16_t t = type;

    return tr_gen_action_only_walls(a, &t, 1);
}

int tr_gen_action_skip_tiles(tr_gen_action_t *a, const uint16_t *types, int32_t n)
{
    tr_gen_action_node_t *node;
    int idx;
    int32_t i;

    if (types == NULL || n <= 0)
        return TR_WG_ERR_INVAL;
    if (n > TR_GEN_ACTION_TYPE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = append_node(a, &node);
    if (idx < 0)
        return idx;
    node->kind = (uint8_t)TR_GEN_ACTION_SKIP_TILES;
    node->ntypes = n;
    for (i = 0; i < n; i++)
        node->types[i] = types[i];
    return idx;
}

int tr_gen_action_is_empty(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_IS_EMPTY;
    return idx;
}

int tr_gen_action_place_tile(tr_gen_action_t *a, uint16_t type, int32_t style)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_PLACE_TILE;
    n->type = type;
    n->a = style;
    return idx;
}

int tr_gen_action_set_slope(tr_gen_action_t *a, int32_t slope)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SET_SLOPE;
    n->a = slope;
    return idx;
}

int tr_gen_action_stalagtite(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_STALAGTITE;
    return idx;
}

int tr_gen_action_vines(tr_gen_action_t *a, int32_t min_length,
                        int32_t max_length, uint16_t vine_id)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_VINES;
    n->a = min_length;
    n->b = max_length;
    n->type = vine_id;
    return idx;
}

int tr_gen_action_output_last(tr_gen_action_t *a, int32_t slot)
{
    if (a == NULL || a->count <= 0)
        return TR_WG_ERR_INVAL;
    a->nodes[a->count - 1].output_slot = slot;
    return TR_WG_OK;
}

int tr_gen_action_set_liquid(tr_gen_action_t *a, int32_t type, uint8_t value)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SET_LIQUID;
    n->a = type;
    n->b = (int32_t)value;
    return idx;
}

int tr_gen_action_remove_wall(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_REMOVE_WALL;
    return idx;
}

int tr_gen_action_has_liquid(tr_gen_action_t *a, int32_t liquid_level,
                             int32_t liquid_type)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_HAS_LIQUID;
    n->a = liquid_level;
    n->b = liquid_type;
    return idx;
}

int tr_gen_action_rectangle_mask(tr_gen_action_t *a, int32_t x_min, int32_t x_max,
                                 int32_t y_min, int32_t y_max)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_RECTANGLE_MASK;
    n->a = x_min;
    n->b = x_max;
    n->c = y_min;
    n->d = y_max;
    return idx;
}

int tr_gen_action_scanner(tr_gen_action_t *a, int32_t *count)
{
    tr_gen_action_node_t *n;
    int idx;

    if (count == NULL)
        return TR_WG_ERR_INVAL;
    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_SCANNER;
    n->counter = count;
    return idx;
}

int tr_gen_action_tile_scanner(tr_gen_action_t *a, const uint16_t *types,
                               int32_t n, int32_t *counts)
{
    tr_gen_action_node_t *node;
    int idx;
    int32_t i;

    if (types == NULL || counts == NULL || n <= 0)
        return TR_WG_ERR_INVAL;
    if (n > TR_GEN_ACTION_TYPE_CAP)
        return TR_WG_ERR_OVERFLOW;
    idx = append_node(a, &node);
    if (idx < 0)
        return idx;
    node->kind = (uint8_t)TR_GEN_ACTION_TILE_SCANNER;
    node->ntypes = n;
    node->scan_counts = counts;
    for (i = 0; i < n; i++)
        node->types[i] = types[i];
    return idx;
}

int tr_gen_action_grass(tr_gen_action_t *a)
{
    tr_gen_action_node_t *n;
    int idx;

    idx = append_node(a, &n);
    if (idx < 0)
        return idx;
    n->kind = (uint8_t)TR_GEN_ACTION_GRASS;
    return idx;
}

static int output_rel(tr_worldgen_sim_t *sim, int32_t slot, int32_t origin_x,
                      int32_t origin_y, int32_t x, int32_t y)
{
    int32_t rx;
    int32_t ry;

    if (slot < 0)
        return TR_WG_OK;
    rx = (int32_t)((uint32_t)x - (uint32_t)origin_x);
    ry = (int32_t)((uint32_t)y - (uint32_t)origin_y);
    return tr_shape_data_add(sim, slot, rx, ry);
}

static int apply_node(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                      int32_t idx, int32_t ox, int32_t oy, int32_t x, int32_t y);

static int unit_apply(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                      const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                      int32_t x, int32_t y)
{
    int rc;

    rc = output_rel(sim, n->output_slot, ox, oy, x, y);
    if (rc != TR_WG_OK)
        return rc;
    if (n->next < 0)
        return 1;
    return apply_node(sim, a, n->next, ox, oy, x, y);
}

static int tile_clear_keep_wiring_actuator(tr_world_t *w, size_t id)
{
    uint32_t keep;

    keep = w->state[id].bits & TR_STATE_KEEP_SET_TILE;
    w->tile_type[id] = 0;
    w->wall_type[id] = 0;
    w->liquid[id].amount = 0;
    w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & TR_LIQUID_SKIP);
    w->visibility[id] = (uint8_t)(w->visibility[id] & TR_VIS_RESERVED_MASK);
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits = keep;
    return TR_WG_OK;
}

static int world_clear_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int frame_neighbors)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, i32_add(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, i32_add(x, -1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, i32_add(y, 1), 0);
    if (rc < 0)
        return rc;
    return tr_worldgen_tile_frame(sim, x, i32_add(y, -1), 0);
}

static int apply_set_tile(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                          const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                          int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    rc = tile_clear_keep_wiring_actuator(w, id);
    if (rc != TR_WG_OK)
        return rc;
    w->tile_type[id] = n->type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    if (n->flag_a) {
        rc = tr_world_utils_tile_frame(sim, x, y, n->flag_b ? 1 : 0);
        if (rc < 0)
            return rc;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_clear(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                       const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                       int32_t x, int32_t y)
{
    tr_world_t *w;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    tr_tile_clear(w, tr_tile_id(w, x, y));
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_clear_tile(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                            int32_t x, int32_t y)
{
    int rc;

    rc = world_clear_tile(sim, x, y, n->flag_a ? 1 : 0);
    if (rc < 0)
        return rc;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_place_wall(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                            int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->wall_type[id] = n->type;
    rc = tr_worldgen_square_wall_frame(sim, x, y, true);
    if (rc < 0)
        return rc;
    if (n->flag_a) {
        rc = tr_worldgen_square_wall_frame(sim, i32_add(x, 1), y, true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, i32_add(x, -1), y, true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, x, i32_add(y, -1), true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, x, i32_add(y, 1), true);
        if (rc < 0)
            return rc;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_smooth(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                        const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                        int32_t x, int32_t y)
{
    int rc;

    rc = tr_worldgen_smooth_slope(sim, x, y, n->flag_a ? 1 : 0);
    if (rc < 0)
        return rc;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_expand(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                        const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                        int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    int flag;
    int rc;

    flag = 0;
    for (i = -n->a; i <= n->a; i++) {
        for (j = -n->b; j <= n->b; j++) {
            rc = unit_apply(sim, a, n, ox, oy, i32_add(x, i), i32_add(y, j));
            if (rc < 0)
                return rc;
            if (rc == 0)
                flag = 1;
        }
    }
    return flag ? 0 : 1;
}

static int apply_blotches(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                          const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                          int32_t x, int32_t y)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int flag;
    int rc;

    (void)tr_rng_next_double(&sim->gen_rand, SITE_BLOTCH_DISCARD);
    if (tr_rng_next_double(&sim->gen_rand, SITE_BLOTCH_CHANCE) < n->chance) {
        flag = 0;
        num = tr_rng_next_range(&sim->gen_rand, 1 - n->a, 1, SITE_BLOTCH_X0);
        num2 = tr_rng_next_range(&sim->gen_rand, 0, n->c, SITE_BLOTCH_X1);
        num3 = tr_rng_next_range(&sim->gen_rand, 1 - n->b, 1, SITE_BLOTCH_Y0);
        num4 = tr_rng_next_range(&sim->gen_rand, 0, n->d, SITE_BLOTCH_Y1);
        for (i = num; i <= num2; i++) {
            for (j = num3; j <= num4; j++) {
                rc = unit_apply(sim, a, n, ox, oy, i32_add(x, i), i32_add(y, j));
                if (rc < 0)
                    return rc;
                if (rc == 0)
                    flag = 1;
            }
        }
        return flag ? 0 : 1;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_is_solid(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                          const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                          int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int sloped;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return fail_node(n);
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y);
    if (sloped < 0)
        return sloped;
    if (sloped)
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_skip_walls(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                            int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    for (i = 0; i < n->ntypes; i++) {
        if (w->wall_type[id] == n->types[i])
            return fail_node(n);
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_only_tiles(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                            int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return fail_node(n);
    for (i = 0; i < n->ntypes; i++) {
        if (w->tile_type[id] == n->types[i])
            return unit_apply(sim, a, n, ox, oy, x, y);
    }
    return fail_node(n);
}

static int apply_not_in_shape(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                              const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                              int32_t x, int32_t y)
{
    int present;
    int rc;
    int32_t rx;
    int32_t ry;

    rx = (int32_t)((uint32_t)x - (uint32_t)ox);
    ry = (int32_t)((uint32_t)y - (uint32_t)oy);
    rc = tr_shape_data_contains(sim, n->shape_slot, rx, ry, &present);
    if (rc != TR_WG_OK)
        return rc;
    if (present)
        return fail_node(n);
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_offset(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                        const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                        int32_t x, int32_t y)
{
    return unit_apply(sim, a, n, ox, oy, i32_add(x, n->a), i32_add(y, n->b));
}

static int apply_dither(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                        const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                        int32_t x, int32_t y)
{
    /* Modifiers.Dither. Apply when NextDouble() >= failureChance. */
    if (tr_rng_next_double(&sim->gen_rand, SITE_DITHER) >= n->chance)
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_set_tile_keep_wall(tr_worldgen_sim_t *sim,
                                    const tr_gen_action_t *a,
                                    const tr_gen_action_node_t *n, int32_t ox,
                                    int32_t oy, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    uint16_t wall;
    uint32_t wall_frames;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    wall = w->wall_type[id];
    wall_frames = w->state[id].bits
        & (TR_STATE_WALL_FRAME_X_MASK | TR_STATE_WALL_FRAME_Y_MASK);
    rc = tile_clear_keep_wiring_actuator(w, id);
    if (rc != TR_WG_OK)
        return rc;
    w->tile_type[id] = n->type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    if (wall > 0) {
        w->wall_type[id] = wall;
        w->state[id].bits |= wall_frames;
    }
    if (n->flag_a) {
        rc = tr_world_utils_tile_frame(sim, x, y, n->flag_b ? 1 : 0);
        if (rc < 0)
            return rc;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_set_frames(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    int rc;

    rc = tr_world_utils_tile_frame(sim, x, y, n->flag_a ? 1 : 0);
    if (rc < 0)
        return rc;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_clear_wall(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    tr_world_t *w;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    w->wall_type[tr_tile_id(w, x, y)] = 0;
    if (n->flag_a) {
        rc = tr_worldgen_square_wall_frame(sim, i32_add(x, 1), y, true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, i32_add(x, -1), y, true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, x, i32_add(y, 1), true);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_wall_frame(sim, x, i32_add(y, -1), true);
        if (rc < 0)
            return rc;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_clear_metadata(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                                const tr_gen_action_node_t *n, int32_t ox,
                                int32_t oy, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    uint16_t type;
    uint16_t wall;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    type = w->tile_type[id];
    wall = w->wall_type[id];
    w->liquid[id].amount = 0;
    w->liquid[id].flags = 0;
    w->visibility[id] = 0;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits = 0;
    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_only_walls(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    for (i = 0; i < n->ntypes; i++) {
        if (w->wall_type[id] == n->types[i])
            return unit_apply(sim, a, n, ox, oy, x, y);
    }
    return fail_node(n);
}

static int apply_skip_tiles(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return unit_apply(sim, a, n, ox, oy, x, y);
    for (i = 0; i < n->ntypes; i++) {
        if (w->tile_type[id] == n->types[i])
            return fail_node(n);
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_is_empty(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                          const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                          int32_t x, int32_t y)
{
    const tr_world_t *w;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    if ((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_place_tile_action(tr_worldgen_sim_t *sim,
                                   const tr_gen_action_t *a,
                                   const tr_gen_action_node_t *n, int32_t ox,
                                   int32_t oy, int32_t x, int32_t y)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, x, y, (int32_t)n->type, true, false, -1,
                                n->a);
    if (rc < 0)
        return rc;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_set_slope(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                           const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                           int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int pound;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    pound = tr_worldgen_can_pound_tile(sim, x, y);
    if (pound < 0)
        return pound;
    if (pound) {
        id = tr_tile_id(w, x, y);
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
        w->state[id].bits |= ((uint32_t)n->a & 7u) << TR_STATE_SLOPE_SHIFT;
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_stalagtite(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    int rc;

    rc = tr_worldgen_place_tight(sim, x, y);
    if (rc < 0)
        return rc;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_vines(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                       const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                       int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t num;
    int32_t i;
    size_t id;

    w = sim->world;
    num = tr_rng_next_range(&sim->gen_rand, n->a, n->b + 1, SITE_VINES);
    for (i = 0; i < num; i++) {
        if (!in_array(w, x, y + i))
            break;
        id = tr_tile_id(w, x, y + i);
        if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
            break;
        w->tile_type[id] = n->type;
        w->state[id].bits |= TR_STATE_ACTIVE;
    }
    if (i > 0)
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_set_liquid(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    uint8_t type_bits;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    type_bits = (uint8_t)(n->a & (int32_t)TR_LIQUID_TYPE_MASK);
    w->liquid[id].flags = (uint8_t)((w->liquid[id].flags & ~TR_LIQUID_TYPE_MASK)
                                    | type_bits);
    w->liquid[id].amount = (uint8_t)n->b;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_remove_wall(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                             const tr_gen_action_node_t *n, int32_t ox,
                             int32_t oy, int32_t x, int32_t y)
{
    tr_world_t *w;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    w->wall_type[tr_tile_id(w, x, y)] = 0;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_has_liquid(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                            const tr_gen_action_node_t *n, int32_t ox,
                            int32_t oy, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t ltype;
    int32_t level;
    int32_t have_type;
    int32_t have_amt;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    have_type = (int32_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    have_amt = (int32_t)w->liquid[id].amount;
    ltype = n->b;
    level = n->a;
    if ((ltype == -1 || ltype == have_type)
        && ((level == -1 && have_amt != 0) || level == have_amt))
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_rectangle_mask(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                                const tr_gen_action_node_t *n, int32_t ox,
                                int32_t oy, int32_t x, int32_t y)
{
    if (x >= i32_add(n->a, ox) && x <= i32_add(n->b, ox)
        && y >= i32_add(n->c, oy) && y <= i32_add(n->d, oy))
        return unit_apply(sim, a, n, ox, oy, x, y);
    return fail_node(n);
}

static int apply_scanner(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                         const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                         int32_t x, int32_t y)
{
    if (n->counter == NULL)
        return TR_WG_ERR_INVAL;
    *n->counter = i32_add(*n->counter, 1);
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_tile_scanner(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                              const tr_gen_action_node_t *n, int32_t ox,
                              int32_t oy, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t i;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    if (n->scan_counts == NULL)
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
        for (i = 0; i < n->ntypes; i++) {
            if (w->tile_type[id] == n->types[i]) {
                n->scan_counts[i] = i32_add(n->scan_counts[i], 1);
                break;
            }
        }
    }
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_grass(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                       const tr_gen_action_node_t *n, int32_t ox, int32_t oy,
                       int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t pick;
    int placed;
    static const uint16_t k_grass[2] = { 3, 73 };

    w = sim->world;
    if (!in_array(w, x, y) || !in_array(w, x, y - 1))
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
        return 0;
    id = tr_tile_id(w, x, y - 1);
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
        return 0;
    pick = tr_rng_next_max(&sim->gen_rand, 2, SITE_GRASS);
    placed = tr_worldgen_place_tile(sim, x, y, (int32_t)k_grass[pick], true,
                                    false, -1, 0);
    if (placed < 0)
        return placed;
    return unit_apply(sim, a, n, ox, oy, x, y);
}

static int apply_node(tr_worldgen_sim_t *sim, const tr_gen_action_t *a,
                      int32_t idx, int32_t ox, int32_t oy, int32_t x, int32_t y)
{
    const tr_gen_action_node_t *n;

    if (idx < 0 || idx >= a->count)
        return TR_WG_ERR_INVAL;
    n = &a->nodes[idx];
    switch (n->kind) {
    case TR_GEN_ACTION_SET_TILE:
        return apply_set_tile(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_CLEAR:
        return apply_clear(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_CLEAR_TILE:
        return apply_clear_tile(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_PLACE_WALL:
        return apply_place_wall(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SMOOTH:
        return apply_smooth(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_BLOTCHES:
        return apply_blotches(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_IS_SOLID:
        return apply_is_solid(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SKIP_WALLS:
        return apply_skip_walls(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_EXPAND:
        return apply_expand(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_OFFSET:
        return apply_offset(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_ONLY_TILES:
        return apply_only_tiles(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_NOT_IN_SHAPE:
        return apply_not_in_shape(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_DITHER:
        return apply_dither(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SET_TILE_KEEP_WALL:
        return apply_set_tile_keep_wall(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SET_FRAMES:
        return apply_set_frames(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_CLEAR_WALL:
        return apply_clear_wall(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_CLEAR_METADATA:
        return apply_clear_metadata(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_ONLY_WALLS:
        return apply_only_walls(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SKIP_TILES:
        return apply_skip_tiles(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_IS_EMPTY:
        return apply_is_empty(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_PLACE_TILE:
        return apply_place_tile_action(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SET_SLOPE:
        return apply_set_slope(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_STALAGTITE:
        return apply_stalagtite(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_VINES:
        return apply_vines(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SET_LIQUID:
        return apply_set_liquid(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_REMOVE_WALL:
        return apply_remove_wall(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_HAS_LIQUID:
        return apply_has_liquid(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_RECTANGLE_MASK:
        return apply_rectangle_mask(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_SCANNER:
        return apply_scanner(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_TILE_SCANNER:
        return apply_tile_scanner(sim, a, n, ox, oy, x, y);
    case TR_GEN_ACTION_GRASS:
        return apply_grass(sim, a, n, ox, oy, x, y);
    default:
        fprintf(stderr, "UNIMP gen_action kind=%d x=%d y=%d\n", (int)n->kind,
                (int)x, (int)y);
        fflush(stderr);
        return TR_WG_ERR_UNIMPLEMENTED;
    }
}

int tr_gen_action_apply(tr_worldgen_sim_t *sim, const tr_gen_action_t *action,
                        int32_t origin_x, int32_t origin_y, int32_t x, int32_t y)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (action == NULL || action->count <= 0 || action->root < 0)
        return TR_WG_ERR_INVAL;
    return apply_node(sim, action, action->root, origin_x, origin_y, x, y);
}
