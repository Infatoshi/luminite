/* WorldGen.TryGrowingTreeByType, GrowTreeWithSettings, GrowTreeSettings
 * profiles, EmptyTileCheck, GrowTree, GrowEpicTree, GrowPalmTree, CheckTree,
 * CheckPalmTree, and AddTrees.
 *
 * Oracle: Terraria/WorldGen.cs 18547-18587 (TryGrowingTreeByType),
 * 18589-18987 (GrowTreeWithSettings), 529-711 (GrowTreeSettings / Profiles),
 * 19513-19599 (EmptyTileCheck), 18035-18056 (IsTileTypeFitForTree),
 * 18473-18545 (wall and ground tests), 15731-16125 (GrowEpicTree),
 * 18059-18471 (GrowTree), 15639-15721 (GrowPalmTree),
 * 39474-39816 (CheckTree), 39118-39163 (CheckPalmTree),
 * 19441-19503 (AddTrees).
 *
 * Exact for regular (5), palm (323), ash (634), and gem trees (583-589).
 *
 * No heap during execution. Pass execution does not allocate. */

#ifndef TERRARIA_WORLDGEN_GROW_TREE_H
#define TERRARIA_WORLDGEN_GROW_TREE_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_WG_TILE_SAPLING = 20,
    TR_WG_TILE_OBSIDIAN = 56,
    TR_WG_TILE_ASH = 57,
    TR_WG_TILE_GEM_TOPAZ = 583,
    TR_WG_TILE_GEM_AMETHYST = 584,
    TR_WG_TILE_GEM_SAPPHIRE = 585,
    TR_WG_TILE_GEM_EMERALD = 586,
    TR_WG_TILE_GEM_RUBY = 587,
    TR_WG_TILE_GEM_DIAMOND = 588,
    TR_WG_TILE_GEM_AMBER = 589,
    TR_WG_TILE_GEM_SAPLING = 590,
    TR_WG_TILE_VANITY_SAKURA = 596,
    TR_WG_TILE_VANITY_WILLOW = 616,
    TR_WG_TILE_ASH_GRASS = 633,
    TR_WG_TILE_ASH_TREE = 634,
    TR_WG_TILE_VANITY_SAKURA_SAPLING = 595,
    TR_WG_TILE_VANITY_WILLOW_SAPLING = 615
};

enum {
    /* GrowTreeSettings.Profiles ground/wall delegates as closed tags. */
    TR_WG_TREE_GROUND_GEM = 1,
    TR_WG_TREE_GROUND_VANITY = 2,
    TR_WG_TREE_GROUND_ASH = 3,
    TR_WG_TREE_GROUND_REGULAR = 4,
    TR_WG_TREE_WALL_DEFAULT = 1,
    TR_WG_TREE_WALL_GEM = 2
};

typedef struct tr_worldgen_grow_tree_settings {
    uint16_t tree_tile_type;
    int32_t tree_height_min;
    int32_t tree_height_max;
    int32_t tree_top_padding_needed;
    int32_t ground_test;
    int32_t wall_test;
    uint16_t sapling_tile_type;
} tr_worldgen_grow_tree_settings_t;

extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_ruby;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_diamond;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_topaz;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_amethyst;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_sapphire;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_emerald;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_amber;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_vanity_sakura;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_vanity_willow;
extern const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_ash;

/* WorldGen.DefaultTreeWallTest / GemTreeWallTest. 1 fit, 0 not. */
int tr_worldgen_default_tree_wall_test(int32_t wall_type);
int tr_worldgen_gem_tree_wall_test(int32_t wall_type);

/* WorldGen.GemTreeGroundTest / VanityTreeGroundTest / AshTreeGroundTest / RegularTreeGroundTest. */
int tr_worldgen_gem_tree_ground_test(int32_t tile_type);
int tr_worldgen_vanity_tree_ground_test(int32_t tile_type);
int tr_worldgen_ash_tree_ground_test(int32_t tile_type);
int tr_worldgen_regular_tree_ground_test(int32_t tile_type);

/* WorldGen.IsTileTypeFitForTree. Empty-mod TileLoader.CanGrowModTree is
 * false. */
int tr_worldgen_is_tile_type_fit_for_tree(uint16_t type);

/*
 * WorldGen.EmptyTileCheck. *ok is 1 if the oracle returned true.
 * ignore_id 20 is the GrowTreeWithSettings argument.
 */
int tr_worldgen_empty_tile_check(const tr_worldgen_sim_t *sim, int32_t start_x,
                                 int32_t end_x, int32_t start_y, int32_t end_y,
                                 int32_t ignore_id, int *ok);

/*
 * WorldGen.GrowTreeWithSettings. *grown is 1 if the oracle returned true.
 * grown may be NULL. Remix/drunk/for-the-worthy/don't-starve/not-the-bees/
 * no-traps/zenith return TR_WG_ERR_UNIMPLEMENTED. Tenth anniversary is
 * ported (paint draw when !gen and vanity).
 */
int tr_worldgen_grow_tree_with_settings(
    tr_worldgen_sim_t *sim, int32_t checked_x, int32_t checked_y,
    const tr_worldgen_grow_tree_settings_t *settings, int *grown);

/*
 * WorldGen.TryGrowingTreeByType. Case 5 (GrowTree) is unimplemented.
 * Unknown type: *grown = 0 (oracle returns false).
 * Call order matches underworld_helpers.c
 * tr_worldgen_underworld_try_ash_tree: type 634, then GrowTreeWithSettings
 * with Tree_Ash.
 */
int tr_worldgen_try_growing_tree_by_type(tr_worldgen_sim_t *sim,
                                         int32_t tree_tile_type,
                                         int32_t checked_x, int32_t checked_y,
                                         int *grown);

/*
 * WorldGen.TileFrame specialization for 56 (obsidian) and 57 (ash).
 * Shared tr_worldgen_tile_frame rejects those centers until
 * worldgen_tile_core.c is_supported_frame_center lists them.
 * INTEGRATE: replace with tr_worldgen_tile_frame once that owner adds 56/57.
 */
int tr_worldgen_tile_frame_obsidian_ash(tr_worldgen_sim_t *sim, int32_t i,
                                        int32_t j, int reset_frame);

/* WorldGen.GrowEpicTree */
int tr_worldgen_grow_epic_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                               int32_t checked_y, int *grown);

/* WorldGen.GrowTree */
int tr_worldgen_grow_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                          int32_t checked_y, int *grown);

/* WorldGen.GrowPalmTree */
int tr_worldgen_grow_palm_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                               int32_t checked_y, int *grown);

/* WorldGen.CheckTree */
int tr_worldgen_check_tree(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.CheckTreeWithSettings. ground_kind is TR_WG_TREE_GROUND_*. */
int tr_worldgen_check_tree_with_settings(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y, int32_t ground_kind);

/* WorldGen.CheckPalmTree */
int tr_worldgen_check_palm_tree(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.AddTrees */
int tr_worldgen_add_trees(tr_worldgen_sim_t *sim, int underground_only);

#endif
