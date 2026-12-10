/* Pass-20 Full Desert surface closure.
 * Oracle: DesertDescription.CreateFromPlacement / RowHasInvalidTiles,
 * SurfaceMap.FromArea, SandMound.Place.
 * Heights live in A1 desert_surface scratch. These helpers do not allocate.
 * Do not assemble DesertBiome.Place here. */

#ifndef TERRARIA_WORLDGEN_DESERT_H
#define TERRARIA_WORLDGEN_DESERT_H

#include "terraria/worldgen_sim.h"

enum {
    TR_DESERT_TILE_SAND = 53,
    TR_DESERT_TILE_MUD = 59,
    TR_DESERT_TILE_JUNGLE_GRASS = 60,
    TR_DESERT_TILE_SNOW = 147,
    TR_DESERT_TILE_ICE = 161,
    TR_DESERT_TILE_CLOUDS = 189,
    TR_DESERT_TILE_RAIN_CLOUD = 196,
    TR_DESERT_TILE_SNOW_CLOUD = 460,
    TR_DESERT_SCAN_PADDING = 5
};

typedef struct {
    int32_t x;
    int32_t width;
    int32_t top;
    int32_t bottom;
    double average;
} tr_desert_surface_map_t;

typedef struct {
    tr_rect_i32_t combined_area;
    tr_rect_i32_t desert;
    tr_rect_i32_t hive;
    tr_vec2d_t block_scale;
    int32_t block_column_count;
    int32_t block_row_count;
    int is_valid;
    tr_desert_surface_map_t surface;
} tr_desert_description_t;

_Static_assert(TR_DESERT_SCAN_PADDING == 5, "DesertDescription SCAN_PADDING is 5");

/* SurfaceMap.FromArea. Fills A1 scratch and out stats. */
int tr_worldgen_desert_surface_map_from_area(tr_worldgen_sim_t *sim,
                                             int32_t start_x, int32_t width,
                                             tr_desert_surface_map_t *out);

/* DesertDescription.RowHasInvalidTiles. *out is 1 if the row is invalid. */
int tr_worldgen_desert_row_has_invalid_tiles(const tr_worldgen_sim_t *sim,
                                             int32_t start_x, int32_t start_y,
                                             int32_t width, int *out);

/*
 * DesertDescription.CreateFromPlacement. origin_y is unused; C# overwrites
 * Point.Y after the surface average. Invalid tiles return TR_WG_OK with
 * is_valid 0 and do not draw Next(40, 60).
 */
int tr_worldgen_desert_description_create_from_placement(tr_worldgen_sim_t *sim,
                                                         int32_t origin_x,
                                                         int32_t origin_y,
                                                         tr_desert_description_t *out);

/* SandMound.Place. Reads description.Surface from A1 scratch. */
int tr_worldgen_desert_sand_mound_place(tr_worldgen_sim_t *sim,
                                        const tr_desert_description_t *description);

#endif
