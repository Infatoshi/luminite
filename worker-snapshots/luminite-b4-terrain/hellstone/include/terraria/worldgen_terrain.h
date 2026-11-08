/* Registered pass 1: Terraria.GameContent.Biomes.TerrainPass. */
#ifndef TERRARIA_WORLDGEN_TERRAIN_H
#define TERRARIA_WORLDGEN_TERRAIN_H

#include <stdint.h>
#include "terraria/unified_random.h"
#include "terraria/world.h"
#include "terraria/worldgen_passes.h"

enum tr_terrain_feature {
    TR_TERRAIN_PLATEAU = 0,
    TR_TERRAIN_HILL = 1,
    TR_TERRAIN_DALE = 2,
    TR_TERRAIN_MOUNTAIN = 3,
    TR_TERRAIN_VALLEY = 4
};

/* TerrainPass.ApplyPass. Reads beach ends, flags, and gen_rand. Writes tiles,
 * Main.worldSurface / Main.rockLayer, and the GenVars surface fields on ctx. */
int tr_worldgen_terrain(tr_wg_pass_ctx_t *ctx);

double tr_terrain_surface_offset(tr_unified_random_t *rng,
                                 enum tr_terrain_feature feature,
                                 uint32_t flags);

void tr_terrain_fill_column(tr_world_t *world,
                            int32_t x,
                            double world_surface,
                            double rock_layer);

void tr_terrain_retarget_column(tr_world_t *world,
                                int32_t x,
                                double world_surface);

#endif
