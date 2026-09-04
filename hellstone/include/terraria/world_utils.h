#ifndef TERRARIA_WORLD_UTILS_H
#define TERRARIA_WORLD_UTILS_H

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/worldgen_sim.h"

/* WorldUtils.Gen. 1 oracle true, 0 oracle false, negative native error. */
int tr_world_utils_gen(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                       const tr_gen_shape_t *shape, const tr_gen_action_t *action);

/* WorldUtils.TileFrame. resetFrame is true on every call. */
int tr_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors);

enum {
    TR_GEN_SEARCH_UP = 0,
    TR_GEN_SEARCH_DOWN = 1,
    TR_GEN_SEARCH_LEFT = 2,
    TR_GEN_SEARCH_RIGHT = 3
};

enum {
    TR_GEN_COND_IS_SOLID = 1,
    TR_GEN_COND_IS_TILE = 2
};

enum {
    TR_GEN_AREA_NONE = 0,
    TR_GEN_AREA_OR = 1,
    TR_GEN_AREA_AND = 2
};

typedef struct {
    int32_t dir;
    int32_t max_distance;
    int32_t cond;
    uint16_t tile_types[8];
    int32_t ntypes;
    int32_t area;
    int32_t area_w;
    int32_t area_h;
    int invert;
} tr_gen_search_t;

void tr_gen_search_init(tr_gen_search_t *s);
int tr_world_utils_find(tr_worldgen_sim_t *sim, int32_t origin_x,
                        int32_t origin_y, const tr_gen_search_t *search,
                        int32_t *out_x, int32_t *out_y, int *found);
int tr_world_utils_wire_line(tr_worldgen_sim_t *sim, int32_t start_x,
                             int32_t start_y, int32_t end_x, int32_t end_y);
int tr_world_utils_clear_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors);

#endif
