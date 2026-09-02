/* WorldGen.PlaceOasis, WorldGen.cs 5919-6107.
 * There is no OasisBiome type under GameContent/Biomes; the Oasis GenPass
 * lambda (WorldGen.cs 9759-9776) calls PlaceOasis directly. Remix, drunk,
 * notTheBees, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_OASIS_HELPERS_H
#define TERRARIA_WORLDGEN_OASIS_HELPERS_H

#include "terraria/worldgen_sim.h"

enum {
    /* GenVars.maxOasis, GenVars.cs 151. */
    TR_OASIS_MAX = 20,
    /* GenVars.oasisHeight, GenVars.cs 155. */
    TR_OASIS_HEIGHT = 20,
    TR_OASIS_TILE_SAND = 53,
    TR_OASIS_TILE_SANDSTONE_BRICK = 151,
    TR_OASIS_TILE_HARDENED_SAND = 397
};

_Static_assert(TR_OASIS_MAX == 20, "GenVars.maxOasis is 20");
_Static_assert(TR_OASIS_HEIGHT == 20, "GenVars.oasisHeight is 20");

/*
 * Caller-owned oasisPosition / oasisWidth stand-in. Those GenVars arrays are
 * schema-invariant and not bound on sim. Load/teardown may fill this. Pass
 * execution only reads and writes these slots. INTEGRATE: replace with
 * sim->oasis_position_x/y and sim->oasis_width once schema_map.json moves
 * GenVars.oasisPosition / oasisWidth off invariant.
 */
typedef struct tr_worldgen_oasis_workspace {
    int32_t position_x[TR_OASIS_MAX];
    int32_t position_y[TR_OASIS_MAX];
    int32_t width[TR_OASIS_MAX];
} tr_worldgen_oasis_workspace_t;

_Static_assert(sizeof(((tr_worldgen_oasis_workspace_t *)0)->position_x)
                   == (size_t)TR_OASIS_MAX * sizeof(int32_t),
               "oasisPosition X is a fixed 20-int array");
_Static_assert(sizeof(((tr_worldgen_oasis_workspace_t *)0)->width)
                   == (size_t)TR_OASIS_MAX * sizeof(int32_t),
               "oasisWidth is a fixed 20-int array");

/*
 * WorldGen.PlaceOasis. *placed is 1 if the oracle returned true.
 * Writes GenVars.numOasis via sim->num_oasis and the workspace arrays.
 */
int tr_worldgen_place_oasis(tr_worldgen_sim_t *sim,
                            tr_worldgen_oasis_workspace_t *workspace,
                            int32_t x, int32_t y, int *placed);

#endif
