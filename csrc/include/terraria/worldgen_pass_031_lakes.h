/* Registered pass 31: WorldGen "Lakes" lambda, WorldGen.cs 8660-8769.
 * Helper SonOfLakinater is WorldGen.cs 59006-59139. Remix, drunk, tenth
 * anniversary, worthy, and other secret seeds are unsupported. Tests pass
 * an explicit workspace. The integrator wires it into sim_init. */

#ifndef TERRARIA_WORLDGEN_PASS_031_LAKES_H
#define TERRARIA_WORLDGEN_PASS_031_LAKES_H

#include "terraria/worldgen_sim.h"

typedef struct tr_worldgen_lakes_workspace {
    int32_t lake_x[TR_WG_LAKE_CAP];
} tr_worldgen_lakes_workspace_t;

int tr_worldgen_pass_031_lakes(tr_worldgen_sim_t *sim,
                               tr_worldgen_lakes_workspace_t *workspace);

#endif
