/* GraniteBiome placement path.
 * Oracle: Terraria.GameContent.Biomes.GraniteBiome (CanPlace, Place,
 * ShouldUseLava, PlaceGranite, CleanupTiles, PlaceDecorations) plus
 * StructureMap.AddStructure padding 8.
 *
 * Magma maps and SimulatePressure come from worldgen_granite_pressure.h.
 * That header is supplied by the pressure owner / integrator. Pass
 * execution does not heap-allocate. The caller owns this workspace. */

#ifndef TERRARIA_WORLDGEN_GRANITE_BIOME_H
#define TERRARIA_WORLDGEN_GRANITE_BIOME_H

#include "terraria/worldgen_granite_pressure.h"
#include "terraria/worldgen_sim.h"

enum {
    /* WorldWidth ScaledMaximum at hardened 8400 is 16. 64 is fail-closed. */
    TR_GRANITE_ORIGIN_CAP = 64,
    TR_GRANITE_CLEANUP_CAP = TR_GRANITE_MAGMA_MAP_CELLS,
    TR_GRANITE_STRUCT_PAD = 8,
    TR_GRANITE_FAST_MOD = 65440,
    TR_GRANITE_TILE = 368,
    TR_GRANITE_WALL = 180
};

_Static_assert(TR_GRANITE_ORIGIN_CAP >= 16,
               "origin list covers hardened WorldWidth ScaledMaximum");
_Static_assert((int)TR_GRANITE_CLEANUP_CAP == (int)TR_GRANITE_MAGMA_MAP_CELLS,
               "cleanup list covers the 200 by 200 magma map");
_Static_assert(TR_GRANITE_STRUCT_PAD == 8,
               "GraniteBiome.Place AddStructure padding is 8");
_Static_assert(TR_GRANITE_FAST_MOD == 65440,
               "PlaceDecorations FastRandom modifier is 65440");

/*
 * Caller-owned scratch for one Place() and for the pass-24 deferred origin
 * list. Load/teardown may fill this. Pass execution only reads and writes
 * these arrays.
 *
 * source_cells / target_cells are the two Magma[200, 200] buffers in C#
 * [x,y] order (index = x * 200 + y). Place() always starts maps.source at
 * source_cells and maps.target at target_cells, then lets SimulatePressure
 * swap the pointers.
 */
typedef struct tr_worldgen_granite_workspace {
    tr_granite_magma_t source_cells[TR_GRANITE_MAGMA_MAP_CELLS];
    tr_granite_magma_t target_cells[TR_GRANITE_MAGMA_MAP_CELLS];
    uint8_t solid_mask[TR_GRANITE_MAGMA_MAP_CELLS];
    tr_point16_t cleanup[TR_GRANITE_CLEANUP_CAP];
    int32_t origin_x[TR_GRANITE_ORIGIN_CAP];
    int32_t origin_y[TR_GRANITE_ORIGIN_CAP];
} tr_worldgen_granite_workspace_t;

_Static_assert(sizeof(((tr_worldgen_granite_workspace_t *)0)->source_cells)
                   == (size_t)TR_GRANITE_MAGMA_MAP_CELLS
                          * sizeof(tr_granite_magma_t),
               "source magma map is 200 by 200");
_Static_assert(sizeof(((tr_worldgen_granite_workspace_t *)0)->target_cells)
                   == (size_t)TR_GRANITE_MAGMA_MAP_CELLS
                          * sizeof(tr_granite_magma_t),
               "target magma map is 200 by 200");

/* GraniteBiome.CanPlace. structures is unused in the oracle. *ok is 1/0. */
int tr_worldgen_granite_can_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                  int32_t origin_y, int *ok);

/*
 * GraniteBiome.Place. origin is the unshifted CanPlace point. *placed is 1
 * if the oracle returned true. Requires workspace magma maps, solid mask,
 * and cleanup list.
 */
int tr_worldgen_granite_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                              int32_t origin_y,
                              tr_worldgen_granite_workspace_t *workspace,
                              int *placed);

#endif
