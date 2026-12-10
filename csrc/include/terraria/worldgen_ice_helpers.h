/* WorldGen.MakeWateryIceThing and PlaceTile type 162 (ThinIce).
 * Oracle: WorldGen.cs 58897-58934 and PlaceTile 42857-43653 default
 * branch plus SquareTileFrame 59379-59390.
 *
 * INTEGRATE: replace place/frame stand-ins with tr_worldgen_place_tile
 * type 162 and tr_worldgen_tile_frame once worldgen_tile_core.c adds
 * is_supported_frame_center 162 and the IcesSnow merge. */

#ifndef TERRARIA_WORLDGEN_ICE_HELPERS_H
#define TERRARIA_WORLDGEN_ICE_HELPERS_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_make_watery_ice_thing(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j);

#endif
