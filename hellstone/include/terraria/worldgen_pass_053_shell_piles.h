/* Registered pass 53: WorldGen "Shell Piles" lambda, WorldGen.cs 9778-9885.
 * ShellPile is WorldGen.cs 5606-5689. GenVars.shellStart* are schema_map
 * bind+writable fields on the sim. Remix, drunk, dontStarve (MarblePileWithStatues),
 * notTheBees, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_PASS_053_SHELL_PILES_H
#define TERRARIA_WORLDGEN_PASS_053_SHELL_PILES_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_SHELL_PILE = 495,
    TR_TILE_SAND_P53 = 53,
    TR_TILE_HARDENED_SAND_P53 = 397
};

/*
 * WorldGen.ShellPile(X, Y). *placed is 1 if the oracle returned true.
 * placed may not be NULL.
 */
int tr_worldgen_shell_pile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int *placed);

int tr_worldgen_pass_053_shell_piles(tr_worldgen_sim_t *sim);

#endif
