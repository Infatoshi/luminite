/* Registered pass 45: WorldGen "Altars" lambda, WorldGen.cs 9388-9431.
 * Places type-26 3x2 altars through tr_worldgen_place_3x2 (place_multitile.c).
 * Remix, drunk, and other secret seeds are unsupported. Not wired into the
 * pass table here; the integrator registers it. */

#ifndef TERRARIA_WORLDGEN_PASS_045_ALTARS_H
#define TERRARIA_WORLDGEN_PASS_045_ALTARS_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_045_altars(tr_worldgen_sim_t *sim);

#endif
