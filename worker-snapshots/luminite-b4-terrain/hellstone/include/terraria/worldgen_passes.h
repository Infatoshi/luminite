/* Registered-pass interface for Terrain (pass 1) and Dunes (pass 2).
 *
 * B3 owns the checkpoint loader and GenVars / StructureMap storage. B4 owns
 * the pass driver and per-pass RNG restart. This lane fills neither. The
 * driver constructs one context, seeds both streams from the effective seed,
 * and calls the pass. */
#ifndef TERRARIA_WORLDGEN_PASSES_H
#define TERRARIA_WORLDGEN_PASSES_H

#include <stdint.h>
#include "terraria/unified_random.h"
#include "terraria/world.h"

enum {
    TR_WG_FLAG_REMIX    = 1u << 0,
    TR_WG_FLAG_DRUNK    = 1u << 1,
    TR_WG_FLAG_GET_GOOD = 1u << 2
};

enum {
    TR_WG_SCALE_NONE = 0,
    TR_WG_SCALE_WORLD_AREA = 1,
    TR_WG_SCALE_WORLD_WIDTH = 2
};

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_SAND = 53,
    TR_TILE_CLOUDS = 189,
    TR_TILE_RAIN_CLOUD = 196,
    TR_TILE_SNOW_CLOUD = 460
};

/* Frame/wire bits used by Dunes SmoothSlope. Documented in world.h. */
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)

enum {
    TR_TERRAIN_FLAT_BEACH_PADDING = 5,
    TR_DUNES_COUNT_MIN = 1,
    TR_DUNES_COUNT_MAX = 2,
    TR_SINGLE_DUNES_WIDTH_MIN = 150,
    TR_SINGLE_DUNES_WIDTH_MAX = 250
};

typedef struct {
    int32_t x;
    int32_t y;
} tr_point_i32_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} tr_rect_i32_t;

/* StructureMap.AddStructure hook. The sink inflates and stores. NULL is a
 * no-op. B3 supplies the real map. */
typedef struct tr_structure_sink tr_structure_sink_t;
struct tr_structure_sink {
    void (*add_structure)(tr_structure_sink_t *sink,
                          tr_rect_i32_t area,
                          int32_t padding);
    void *user;
};

/* Optional tile-core hook. NULL means dirt, stone, and sand are solid. */
typedef int (*tr_wg_type_solid_fn)(uint16_t type);

typedef struct {
    tr_world_t *world;
    tr_unified_random_t *gen_rand;
    tr_unified_random_t *main_rand;
    uint32_t flags;

    int32_t left_beach_end;
    int32_t right_beach_start;
    int32_t jungle_origin_x;
    int32_t snow_origin_left;
    int32_t snow_origin_right;

    double main_world_surface;
    double main_rock_layer;

    int32_t flat_beach_padding;

    int32_t dunes_count_min;
    int32_t dunes_count_max;
    int32_t dunes_count_scale;
    double chance_of_pyramid;
    double dunes_height_scale;
    int32_t single_dunes_width_min;
    int32_t single_dunes_width_max;

    int32_t num_pyr;
    int32_t pyr_capacity;
    int32_t *pyr_x;
    int32_t *pyr_y;

    double gen_world_surface;
    double gen_world_surface_low;
    double gen_world_surface_high;
    double gen_rock_layer;
    double gen_rock_layer_low;
    double gen_rock_layer_high;
    int32_t water_line;
    int32_t lava_line;

    tr_structure_sink_t *structures;
    tr_wg_type_solid_fn type_is_solid;
} tr_wg_pass_ctx_t;

static inline void tr_wg_pass_ctx_set_vanilla_pilot_config(tr_wg_pass_ctx_t *ctx)
{
    if (!ctx) {
        return;
    }
    ctx->flat_beach_padding = TR_TERRAIN_FLAT_BEACH_PADDING;
    ctx->dunes_count_min = TR_DUNES_COUNT_MIN;
    ctx->dunes_count_max = TR_DUNES_COUNT_MAX;
    ctx->dunes_count_scale = TR_WG_SCALE_WORLD_WIDTH;
    ctx->chance_of_pyramid = 0.8;
    ctx->dunes_height_scale = 1.0;
    ctx->single_dunes_width_min = TR_SINGLE_DUNES_WIDTH_MIN;
    ctx->single_dunes_width_max = TR_SINGLE_DUNES_WIDTH_MAX;
}

#endif
