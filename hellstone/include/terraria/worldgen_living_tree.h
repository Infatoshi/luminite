/* WorldGen.GrowLivingTree and passage helpers.
 * Oracle: Terraria/WorldGen.cs 16357-16754 (GrowLivingTree),
 * 17090-17269 (GrowLivingTree_HorizontalTunnel),
 * 17390-17561 (GrowLivingTree_MakePassage),
 * 17563-17732 (GrowLivingTreePassageRoom).
 *
 * Caller owns the int[1000]/int[2000] scratch. Pass execution does not
 * heap-allocate. Secret-seed modes return TR_WG_ERR_UNIMPLEMENTED.
 *
 * PlaceTile types 10, 15, 19, and 304, PlaceSmallPile 185, and TileFrame
 * of 191/192 are INTEGRATE stand-ins. Shared worldgen_tile_core.c rejects
 * those frame centers. */

#ifndef TERRARIA_WORLDGEN_LIVING_TREE_H
#define TERRARIA_WORLDGEN_LIVING_TREE_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_WG_LIVING_TREE_BRANCH_CAP = 1000,
    TR_WG_LIVING_TREE_BLOB_CAP = 2000,
    TR_TILE_LIVING_WOOD = 191,
    TR_TILE_LEAF_BLOCK = 192,
    TR_WALL_LIVING_WOOD = 244
};

_Static_assert(TR_WG_LIVING_TREE_BRANCH_CAP == 1000,
               "GrowLivingTree branch arrays are new int[1000]");
_Static_assert(TR_WG_LIVING_TREE_BLOB_CAP == 2000,
               "GrowLivingTree blob arrays are new int[2000]");
_Static_assert(TR_TILE_LIVING_WOOD == 191, "TileID.LivingWood is 191");
_Static_assert(TR_TILE_LEAF_BLOCK == 192, "TileID.LeafBlock is 192");
_Static_assert(TR_WALL_LIVING_WOOD == 244, "WallID.LivingWood is 244");

typedef struct tr_worldgen_living_tree_workspace {
    int32_t branch_x[TR_WG_LIVING_TREE_BRANCH_CAP];
    int32_t branch_y[TR_WG_LIVING_TREE_BRANCH_CAP];
    int32_t branch_dir[TR_WG_LIVING_TREE_BRANCH_CAP];
    int32_t branch_w[TR_WG_LIVING_TREE_BRANCH_CAP];
    int32_t blob_x[TR_WG_LIVING_TREE_BLOB_CAP];
    int32_t blob_y[TR_WG_LIVING_TREE_BLOB_CAP];
    uint8_t blob_leaf[TR_WG_LIVING_TREE_BLOB_CAP];
} tr_worldgen_living_tree_workspace_t;

_Static_assert(sizeof(((tr_worldgen_living_tree_workspace_t *)0)->branch_x)
                   == (size_t)TR_WG_LIVING_TREE_BRANCH_CAP * sizeof(int32_t),
               "branch_x is 1000 ints");
_Static_assert(sizeof(((tr_worldgen_living_tree_workspace_t *)0)->blob_x)
                   == (size_t)TR_WG_LIVING_TREE_BLOB_CAP * sizeof(int32_t),
               "blob_x is 2000 ints");

/*
 * WorldGen.GrowLivingTree. *grown is 1 if the oracle returned true.
 * grown may be NULL.
 */
int tr_worldgen_grow_living_tree(tr_worldgen_sim_t *sim,
                                 tr_worldgen_living_tree_workspace_t *ws,
                                 int32_t i, int32_t j, int patch, int *grown);

/* WorldGen.GrowLivingTree_MakePassage. no_secret_room is the patch flag. */
int tr_worldgen_grow_living_tree_make_passage(
    tr_worldgen_sim_t *sim, tr_worldgen_living_tree_workspace_t *ws, int32_t j,
    int32_t width, int32_t *minl, int32_t *minr, int no_secret_room);

/* WorldGen.GrowLivingTree_HorizontalTunnel. *ok is 1/0. */
int tr_worldgen_grow_living_tree_horizontal_tunnel(tr_worldgen_sim_t *sim,
                                                   int32_t i, int32_t j,
                                                   int *ok);

/* WorldGen.GrowLivingTreePassageRoom. */
int tr_worldgen_grow_living_tree_passage_room(tr_worldgen_sim_t *sim,
                                              int32_t minl, int32_t minr,
                                              int32_t y);

#endif
