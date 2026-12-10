/* Registered pass 49: WorldGen "Jungle Chests" lambda, WorldGen.cs 9557-9683.
 * Places jungle huts, records GenVars.JChestX/Y, sets Main.tileSolid[137] false.
 * AddBuriedChest is WorldGen.cs 25904 and is not called here; later pass
 * "Jungle Chests Placement" consumes JChestX/Y. Remix, drunk, and other
 * secret seeds are unsupported. JChest arrays are caller-owned until the
 * integrator binds them on the sim. */

#ifndef TERRARIA_WORLDGEN_PASS_049_JUNGLE_CHESTS_H
#define TERRARIA_WORLDGEN_PASS_049_JUNGLE_CHESTS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_P49_TILE_TRAP = 137
};

_Static_assert(TR_WG_JCHEST_CAP == 100, "GenVars.JChestX length is 100");

typedef struct tr_worldgen_jungle_chests_workspace {
    int32_t j_chest_x[TR_WG_JCHEST_CAP];
    int32_t j_chest_y[TR_WG_JCHEST_CAP];
} tr_worldgen_jungle_chests_workspace_t;

_Static_assert(sizeof(((tr_worldgen_jungle_chests_workspace_t *)0)->j_chest_x)
                   == (size_t)TR_WG_JCHEST_CAP * sizeof(int32_t),
               "JChestX is 100 ints");
_Static_assert(sizeof(((tr_worldgen_jungle_chests_workspace_t *)0)->j_chest_y)
                   == (size_t)TR_WG_JCHEST_CAP * sizeof(int32_t),
               "JChestY is 100 ints");

int tr_worldgen_pass_049_jungle_chests(
    tr_worldgen_sim_t *sim, tr_worldgen_jungle_chests_workspace_t *workspace);

#endif
