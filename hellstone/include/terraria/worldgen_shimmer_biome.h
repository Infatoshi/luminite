/* Shimmer biome helpers. Oracle:
 *   WorldGen.ShimmerMakeBiome           WorldGen.cs 22095-22273
 *   WorldGen.ShimmerMakeBiomeOpening    WorldGen.cs 22275-22309
 *   WorldGen.PlaceTight                 WorldGen.cs 27943-27959
 *     (uses tr_worldgen_place_tight; do not duplicate)
 * Remix, drunk, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_SHIMMER_BIOME_H
#define TERRARIA_WORLDGEN_SHIMMER_BIOME_H

#include "terraria/worldgen_sim.h"

/* ShimmerMakeBiome. *made is 1 if the oracle returned true. */
int tr_worldgen_shimmer_make_biome(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                   int *made);

#endif
