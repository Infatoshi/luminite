#ifndef TERRARIA_GEN_ACTION_H
#define TERRARIA_GEN_ACTION_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_GEN_ACTION_NONE = 0,
    TR_GEN_ACTION_SET_TILE,
    TR_GEN_ACTION_CLEAR,
    TR_GEN_ACTION_CLEAR_TILE,
    TR_GEN_ACTION_PLACE_WALL,
    TR_GEN_ACTION_SMOOTH,
    TR_GEN_ACTION_BLOTCHES,
    TR_GEN_ACTION_IS_SOLID,
    TR_GEN_ACTION_SKIP_WALLS,
    TR_GEN_ACTION_EXPAND,
    TR_GEN_ACTION_OFFSET,
    TR_GEN_ACTION_ONLY_TILES,
    TR_GEN_ACTION_NOT_IN_SHAPE,
    TR_GEN_ACTION_DITHER,
    TR_GEN_ACTION_SET_TILE_KEEP_WALL,
    TR_GEN_ACTION_SET_FRAMES,
    TR_GEN_ACTION_CLEAR_WALL,
    TR_GEN_ACTION_CLEAR_METADATA,
    TR_GEN_ACTION_ONLY_WALLS,
    TR_GEN_ACTION_SKIP_TILES,
    TR_GEN_ACTION_IS_EMPTY,
    TR_GEN_ACTION_PLACE_TILE,
    TR_GEN_ACTION_SET_SLOPE,
    TR_GEN_ACTION_STALAGTITE,
    TR_GEN_ACTION_VINES,
    TR_GEN_ACTION_SET_LIQUID,
    TR_GEN_ACTION_REMOVE_WALL,
    TR_GEN_ACTION_HAS_LIQUID,
    TR_GEN_ACTION_RECTANGLE_MASK,
    TR_GEN_ACTION_SCANNER,
    TR_GEN_ACTION_TILE_SCANNER,
    TR_GEN_ACTION_GRASS
};

enum {
    TR_GEN_ACTION_NODE_CAP = 16,
    TR_GEN_ACTION_TYPE_CAP = 8
};

typedef struct {
    uint8_t kind;
    uint8_t return_false_on_failure;
    int32_t output_slot;
    int32_t next;
    uint16_t type;
    uint8_t flag_a;
    uint8_t flag_b;
    int32_t a;
    int32_t b;
    int32_t c;
    int32_t d;
    double chance;
    uint16_t types[TR_GEN_ACTION_TYPE_CAP];
    int32_t ntypes;
    int32_t shape_slot;
    int32_t *counter;
    int32_t *scan_counts;
} tr_gen_action_node_t;

typedef struct {
    tr_gen_action_node_t nodes[TR_GEN_ACTION_NODE_CAP];
    int32_t count;
    int32_t root;
} tr_gen_action_t;

void tr_gen_action_init(tr_gen_action_t *a);

int tr_gen_action_set_tile(tr_gen_action_t *a, uint16_t type, int set_self_frames,
                           int set_neighbor_frames);
int tr_gen_action_clear(tr_gen_action_t *a);
int tr_gen_action_clear_tile(tr_gen_action_t *a, int frame_neighbors);
int tr_gen_action_place_wall(tr_gen_action_t *a, uint16_t type, int neighbors);
int tr_gen_action_smooth(tr_gen_action_t *a, int apply_to_neighbors);
int tr_gen_action_blotches_default(tr_gen_action_t *a);
int tr_gen_action_blotches(tr_gen_action_t *a, int32_t scale, double chance);
int tr_gen_action_blotches_xy(tr_gen_action_t *a, int32_t x_scale, int32_t y_scale,
                              double chance);
int tr_gen_action_blotches_sides(tr_gen_action_t *a, int32_t left, int32_t up,
                                 int32_t right, int32_t down, double chance);
int tr_gen_action_is_solid(tr_gen_action_t *a);
int tr_gen_action_skip_walls(tr_gen_action_t *a, const uint16_t *types, int32_t n);
int tr_gen_action_skip_wall(tr_gen_action_t *a, uint16_t type);
int tr_gen_action_expand(tr_gen_action_t *a, int32_t expansion);
int tr_gen_action_expand_xy(tr_gen_action_t *a, int32_t x_expansion,
                            int32_t y_expansion);
int tr_gen_action_offset(tr_gen_action_t *a, int32_t x, int32_t y);
int tr_gen_action_only_tiles(tr_gen_action_t *a, const uint16_t *types, int32_t n);
int tr_gen_action_only_tile(tr_gen_action_t *a, uint16_t type);
int tr_gen_action_not_in_shape(tr_gen_action_t *a, int32_t shape_slot);
int tr_gen_action_dither(tr_gen_action_t *a, double failure_chance);
int tr_gen_action_dither_default(tr_gen_action_t *a);
int tr_gen_action_set_tile_keep_wall(tr_gen_action_t *a, uint16_t type,
                                     int set_self_frames,
                                     int set_neighbor_frames);
int tr_gen_action_set_frames(tr_gen_action_t *a, int frame_neighbors);
int tr_gen_action_clear_wall(tr_gen_action_t *a, int frame_neighbors);
int tr_gen_action_clear_metadata(tr_gen_action_t *a);
int tr_gen_action_only_walls(tr_gen_action_t *a, const uint16_t *types,
                             int32_t n);
int tr_gen_action_only_wall(tr_gen_action_t *a, uint16_t type);
int tr_gen_action_skip_tiles(tr_gen_action_t *a, const uint16_t *types,
                             int32_t n);
int tr_gen_action_is_empty(tr_gen_action_t *a);
int tr_gen_action_place_tile(tr_gen_action_t *a, uint16_t type, int32_t style);
int tr_gen_action_set_slope(tr_gen_action_t *a, int32_t slope);
int tr_gen_action_stalagtite(tr_gen_action_t *a);
int tr_gen_action_vines(tr_gen_action_t *a, int32_t min_length,
                        int32_t max_length, uint16_t vine_id);
int tr_gen_action_set_liquid(tr_gen_action_t *a, int32_t type, uint8_t value);
int tr_gen_action_remove_wall(tr_gen_action_t *a);
int tr_gen_action_has_liquid(tr_gen_action_t *a, int32_t liquid_level,
                             int32_t liquid_type);
int tr_gen_action_rectangle_mask(tr_gen_action_t *a, int32_t x_min, int32_t x_max,
                                 int32_t y_min, int32_t y_max);
int tr_gen_action_scanner(tr_gen_action_t *a, int32_t *count);
int tr_gen_action_tile_scanner(tr_gen_action_t *a, const uint16_t *types,
                               int32_t n, int32_t *counts);
int tr_gen_action_grass(tr_gen_action_t *a);
int tr_gen_action_output_last(tr_gen_action_t *a, int32_t slot);

/* 1 oracle true, 0 oracle false, negative native error. */
int tr_gen_action_apply(tr_worldgen_sim_t *sim, const tr_gen_action_t *action,
                        int32_t origin_x, int32_t origin_y, int32_t x, int32_t y);

#endif
