/* Registered pass 2: WorldGen "Dunes" plus DunesBiome / Desert.SurfaceMap. */
#ifndef TERRARIA_WORLDGEN_DUNES_H
#define TERRARIA_WORLDGEN_DUNES_H

#include <stdint.h>
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_passes.h"

enum { TR_DUNES_SURFACE_MAX = 512 };

enum tr_dunes_wind {
    TR_DUNES_WIND_LEFT = 0,
    TR_DUNES_WIND_RIGHT = 1
};

typedef struct {
    int32_t x;
    int32_t width;
    int32_t top;
    int32_t bottom;
    double average;
    int16_t heights[TR_DUNES_SURFACE_MAX];
} tr_dunes_surface_map_t;

int tr_worldgen_dunes(tr_wg_pass_ctx_t *ctx);

int32_t tr_dunes_scale_value(int32_t value,
                             int32_t scale_mode,
                             int32_t world_width,
                             int32_t world_height);

int32_t tr_dunes_range_next(tr_rng_stream_t *rng,
                            int32_t minimum,
                            int32_t maximum,
                            int32_t scale_mode,
                            int32_t world_width,
                            int32_t world_height,
                            uint32_t site);

tr_point_i32_t tr_dunes_random_world_point(tr_rng_stream_t *rng,
                                           int32_t world_width,
                                           int32_t world_height,
                                           int32_t top,
                                           int32_t right,
                                           int32_t bottom,
                                           int32_t left);

tr_point_i32_t tr_dunes_vector2d_lerp_to_point(double ax, double ay,
                                               double bx, double by,
                                               double amount);

int tr_dunes_surface_map_from_area(tr_dunes_surface_map_t *map,
                                   const tr_wg_pass_ctx_t *ctx,
                                   int32_t start_x,
                                   int32_t width);

int16_t tr_dunes_surface_at(const tr_dunes_surface_map_t *map,
                            int32_t absolute_x);

int tr_dunes_biome_place(tr_wg_pass_ctx_t *ctx, tr_point_i32_t origin);

void tr_dunes_place_curved_line(tr_wg_pass_ctx_t *ctx,
                                tr_point_i32_t start,
                                tr_point_i32_t end,
                                tr_point_i32_t anchor_offset,
                                const tr_dunes_surface_map_t *surface,
                                tr_rect_i32_t area);

void tr_dunes_smooth_slope(tr_wg_pass_ctx_t *ctx,
                           int32_t x,
                           int32_t y,
                           int apply_to_neighbors);

#endif
