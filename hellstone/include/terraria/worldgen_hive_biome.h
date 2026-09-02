/* HiveBiome placement path.
 * Oracle: Terraria.GameContent.Biomes.HiveBiome (Place, CreateHiveTunnel,
 * FrameOutAllHiveContents, TooCloseToImportantLocations,
 * CreateDentForHoneyFall, CreateBlockedHoneyCube, SpotActuallyNotInHive,
 * BadSpotForHoneyFall, CreateStandForLarva) plus StructureMap.CanPlace and
 * AddProtectedStructure padding 5.
 *
 * Pass execution does not heap-allocate. The caller owns this workspace.
 *
 * TileFrame of hive 225 / honey 229 is not in worldgen_tile_core.c
 * is_supported_frame_center. INTEGRATE: add `|| type == 225 || type == 229`
 * there, plus TileMergeAttempt(-2, TileID.Sets.Mud) for case 225/226.
 * Until then this file keeps a static-path stand-in used through
 * tr_worldgen_hive_tile_frame. */

#ifndef TERRARIA_WORLDGEN_HIVE_BIOME_H
#define TERRARIA_WORLDGEN_HIVE_BIOME_H

#include "terraria/worldgen_sim.h"

enum {
    /* HiveBiome.Place int[1000] tunnel-end lists. */
    TR_HIVE_TUNNEL_CAP = 1000,
    /* GenVars.larvaX/Y length. */
    TR_HIVE_LARVA_CAP = 100,
    TR_HIVE_STRUCT_PAD = 5,
    TR_HIVE_PLACE_SCAN = 50,
    TR_HIVE_TILE = 225,
    TR_HIVE_WALL = 86,
    TR_HIVE_HONEY_TILE = 229,
    TR_HIVE_LIHZARD_TILE = 226,
    TR_HIVE_JUNGLE_GRASS = 60,
    TR_HIVE_MUD = 59
};

_Static_assert(TR_HIVE_TUNNEL_CAP == 1000,
               "HiveBiome.Place tunnel arrays are length 1000");
_Static_assert(TR_HIVE_LARVA_CAP == 100, "GenVars.larvaX length is 100");
_Static_assert(TR_HIVE_STRUCT_PAD == 5,
               "HiveBiome.Place AddProtectedStructure padding is 5");

/*
 * Caller-owned scratch for one Place() and for CreateStandForLarva.
 * Load/teardown may fill this. Pass execution only reads and writes these
 * arrays.
 */
typedef struct tr_worldgen_hive_workspace {
    int32_t tunnel_x[TR_HIVE_TUNNEL_CAP];
    int32_t tunnel_y[TR_HIVE_TUNNEL_CAP];
    int32_t larva_x[TR_HIVE_LARVA_CAP];
    int32_t larva_y[TR_HIVE_LARVA_CAP];
} tr_worldgen_hive_workspace_t;

_Static_assert(sizeof(((tr_worldgen_hive_workspace_t *)0)->tunnel_x)
                   == (size_t)TR_HIVE_TUNNEL_CAP * sizeof(int32_t),
               "tunnel X list is 1000 ints");
_Static_assert(sizeof(((tr_worldgen_hive_workspace_t *)0)->larva_x)
                   == (size_t)TR_HIVE_LARVA_CAP * sizeof(int32_t),
               "larva X list is 100 ints");

/* HiveBiome.Place. *placed is 1 if the oracle returned true. */
int tr_worldgen_hive_biome_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                 int32_t origin_y,
                                 tr_worldgen_hive_workspace_t *workspace,
                                 int *placed);

/*
 * INTEGRATE: replace with StructureMap.CanPlace. StructureMap.cs 29-52.
 * *ok is 1/0.
 */
int tr_worldgen_hive_structures_can_place(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y, int32_t width,
                                          int32_t height, int32_t padding,
                                          int *ok);

/*
 * INTEGRATE: replace with tr_worldgen_tile_frame once 225/229 are supported.
 * Mirrors WorldGen.TileFrame for hive 225, honey 229, and mud 59 when a hive
 * neighbor would recurse into 225.
 */
int tr_worldgen_hive_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                int reset_frame);

/* WorldGen.SquareTileFrame using the hive TileFrame stand-in. */
int tr_worldgen_hive_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i,
                                       int32_t j, int reset_frame);

/* WorldUtils.TileFrame using the hive TileFrame stand-in. */
int tr_worldgen_hive_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x,
                                            int32_t y, int frame_neighbors);

#endif
