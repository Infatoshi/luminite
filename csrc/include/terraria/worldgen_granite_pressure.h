/* GraniteBiome magma pressure field.
 * Oracle: Terraria.GameContent.Biomes.GraniteBiome Magma, BuildMagmaMap,
 * SimulatePressure (1.4.4.9). Vector2D.Normalize / Length and Utils.Clamp /
 * Swap. Maps are caller-owned 200 by 200 in C# [x,y] order
 * (index = x * 200 + y). No allocation, no RNG, no mutable globals. */

#ifndef TERRARIA_WORLDGEN_GRANITE_PRESSURE_H
#define TERRARIA_WORLDGEN_GRANITE_PRESSURE_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_GRANITE_MAGMA_MAP_SIZE = 200,
    TR_GRANITE_MAGMA_MAP_CELLS = 200 * 200,
    TR_GRANITE_MAGMA_ITERATIONS = 300,
    TR_GRANITE_MAGMA_VECTORS = 9
};

_Static_assert(TR_GRANITE_MAGMA_MAP_SIZE == 200,
               "GraniteBiome magma maps are Magma[200, 200]");
_Static_assert(TR_GRANITE_MAGMA_ITERATIONS == 300,
               "GraniteBiome MAX_MAGMA_ITERATIONS is 300");

/* Magma: Pressure, Resistance, IsActive. Public so biome / sim scratch can
 * store two 200 by 200 maps. is_active is 0 or 1. */
typedef struct {
    double pressure;
    double resistance;
    int is_active;
} tr_granite_magma_t;

/* Caller-owned source and target buffers. SimulatePressure swaps the
 * pointers the same way Utils.Swap swaps the C# Magma[,] references. */
typedef struct {
    tr_granite_magma_t *source;
    tr_granite_magma_t *target;
} tr_granite_magma_maps_t;

/* WorldGen.SolidTile at (world_x, world_y). Nonzero is solid. */
typedef int (*tr_granite_is_solid_fn)(void *ctx, int32_t world_x,
                                      int32_t world_y);

static inline size_t tr_granite_magma_index(int32_t x, int32_t y)
{
    return (size_t)x * (size_t)TR_GRANITE_MAGMA_MAP_SIZE + (size_t)y;
}

static inline tr_granite_magma_t *
tr_granite_magma_at(tr_granite_magma_t *map, int32_t x, int32_t y)
{
    return &map[tr_granite_magma_index(x, y)];
}

static inline const tr_granite_magma_t *
tr_granite_magma_at_c(const tr_granite_magma_t *map, int32_t x, int32_t y)
{
    return &map[tr_granite_magma_index(x, y)];
}

/* Magma.CreateEmpty(resistance). Pressure 0, inactive. */
static inline tr_granite_magma_t
tr_granite_magma_create_empty(double resistance)
{
    tr_granite_magma_t m;

    m.pressure = 0.0;
    m.resistance = resistance;
    m.is_active = 0;
    return m;
}

/* Magma.CreateFlow(pressure, resistance). Active. C# default resistance is
 * 0.0; CreateFlow(25.0) used for the two seed writes is resistance 0. */
static inline tr_granite_magma_t
tr_granite_magma_create_flow(double pressure, double resistance)
{
    tr_granite_magma_t m;

    m.pressure = pressure;
    m.resistance = resistance;
    m.is_active = 1;
    return m;
}

/* Magma.ToFlow: same pressure and resistance, active true. */
static inline tr_granite_magma_t
tr_granite_magma_to_flow(tr_granite_magma_t magma)
{
    magma.is_active = 1;
    return magma;
}

/*
 * BuildMagmaMap. Fills both maps with CreateEmpty(SolidTile ? 4 : 1).
 * origin is the C# tileOrigin after Place subtracts 100 from X and Y.
 * is_solid is queried at (origin_x + i, origin_y + j) with wrapping add.
 * 0 ran. Negative is fail-closed.
 */
int tr_worldgen_granite_build_magma_map(tr_granite_magma_maps_t *maps,
                                        int32_t origin_x, int32_t origin_y,
                                        tr_granite_is_solid_fn is_solid,
                                        void *is_solid_ctx);

/*
 * BuildMagmaMap from a 200 by 200 mask in the same [x,y] order. Nonzero is
 * solid (resistance 4.0). Zero is not solid (resistance 1.0). The mask is
 * not retained.
 */
int tr_worldgen_granite_build_magma_map_from_mask(
    tr_granite_magma_maps_t *maps, const uint8_t *solid_mask);

/*
 * SimulatePressure. 300 iterations, then the affected rectangle.
 * maps->source is the C# _sourceMagmaMap after the final Swap (PlaceGranite
 * reads that). 300 is even, so the pointer identity returns to the input.
 */
int tr_worldgen_granite_simulate_pressure(tr_granite_magma_maps_t *maps,
                                          tr_rect_i32_t *effected_map_area);

/*
 * Same body with iteration count in [0, 300]. 300 is MAX_MAGMA_ITERATIONS.
 * Used to test early expansion and swap parity. Negative or above 300 is
 * TR_WG_ERR_RANGE.
 */
int tr_worldgen_granite_simulate_pressure_n(tr_granite_magma_maps_t *maps,
                                            int32_t iterations,
                                            tr_rect_i32_t *effected_map_area);

/* _normalisedVectors[index], index in [0, 8]. */
int tr_worldgen_granite_normalised_vector(int32_t index, tr_vec2d_t *out);

/* Fills all nine _normalisedVectors entries, including the (0,0) slot. */
int tr_worldgen_granite_normalised_vectors(tr_vec2d_t out[9]);

#endif
