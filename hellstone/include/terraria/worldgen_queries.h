#ifndef TERRARIA_WORLDGEN_QUERIES_H
#define TERRARIA_WORLDGEN_QUERIES_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * Shared worldgen queries. Oracle:
 *   WorldGen.beachDistance = 380
 *   WorldGen.oceanLevel => (Main.worldSurface + Main.rockLayer) / 2.0 + 40.0
 *   WorldGen.oceanDepths:6132
 */
enum { TR_WORLDGEN_BEACH_DISTANCE = 380 };

double tr_worldgen_ocean_level(double world_surface, double rock_layer);

/* 1 if (x, y) is an ocean-depth column. 0 if not, or if sim is NULL. */
int tr_worldgen_ocean_depths(const tr_worldgen_sim_t *sim, int32_t x, int32_t y);

#endif
