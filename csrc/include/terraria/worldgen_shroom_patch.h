#ifndef TERRARIA_WORLDGEN_SHROOM_PATCH_H
#define TERRARIA_WORLDGEN_SHROOM_PATCH_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * WorldGen.ShroomPatch. Standard scope rejects remix before any gen
 * draw or tile write. getGoodWorldGen scales the patch 1.5x. Each walk
 * step drains lava, clears the inner cap, writes type 59 / wall 80,
 * then calls the landed TileRunner owner twice. Placement, SpreadGrass,
 * cleanup, and pass registration are not in this owner.
 *
 * 0 ran. Negative is fail-closed.
 */
int tr_worldgen_shroom_patch(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
