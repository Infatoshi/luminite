#ifndef TERRARIA_CAVE_HOUSE_H
#define TERRARIA_CAVE_HOUSE_H

#include <stdint.h>

#include "terraria/worldgen_passes.h"
#include "terraria/worldgen_sim.h"

/*
 * CaveHouseBiome.Place plus HouseUtils / HouseBuilder.
 * Oracle: GameContent/Biomes/CaveHouseBiome.cs and CaveHouse builders.
 */
typedef struct {
    int32_t sharpener_count;
    int32_t extractinator_count;
} tr_cave_house_context_t;

int tr_worldgen_cave_house_place(tr_worldgen_sim_t *sim,
                                 tr_cave_house_context_t *ctx,
                                 tr_point_i32_t origin, int *placed);

#endif
