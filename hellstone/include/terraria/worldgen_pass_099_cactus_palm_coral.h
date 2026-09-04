/* Registered pass 99: WorldGen "Cactus, Palm Trees, & Coral" lambda,
 * WorldGen.cs 12971-13131. Helpers: GrowPalmTree 15639-15721, PlantCactus
 * 38951-38958, GrowCactus 40785-40943, PlaceOasisPlant 32883-32938,
 * PlantSeaOat 42005-42023, GrowSeaOat 42039-42047, PlaceTile 81/324.
 * Remix, drunk, and other secret seeds are unsupported. The driver wrapper
 * uses a caller-owned oasis workspace; tests may pass one explicitly. */

#ifndef TERRARIA_WORLDGEN_PASS_099_CACTUS_PALM_CORAL_H
#define TERRARIA_WORLDGEN_PASS_099_CACTUS_PALM_CORAL_H

#include "terraria/worldgen_oasis_helpers.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_099_cactus_palm_coral(
    tr_worldgen_sim_t *sim, tr_worldgen_oasis_workspace_t *workspace);

#endif
