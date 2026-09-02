/* Dungeon furniture helpers for pass 32 MakeDungeon.
 *
 * Oracle: cs/tModLoader/src/tModLoader/Terraria/WorldGen.cs
 *   MakeDungeon                 22348-23282
 *   pass 32 "Dungeon" lambda    8771-8794  (call shape: MakeDungeon(dungeonLocation, num757))
 *   MakeDungeon_Traps           23284-23302
 *   MakeDungeon_Lights          23304-23479
 *   MakeDungeon_Banners         23481-23522
 *   MakeDungeon_Pictures        23524-23761
 *   MakeDungeon_GroundFurniture 23763-24092
 *   RandBonePicture             24094-24121
 *   RandPictureTile             24367-24423
 *   nearPicture                 21963-21973
 *   nearPicture2                21975-21995
 *   DungeonStairs               24425
 *   DungeonHalls                24862
 *   DungeonRoom                 25261
 *   DungeonEnt                  25381  (Old Man NPC.NewNPC type 37 at 25766-25769)
 *   DungeonPitTrap              24757
 *   placeTrap                   4525   (MakeDungeon_Traps always passes type 0)
 *
 * Geometry owns rooms, halls, stairs, entrance, pit traps, doors, platforms,
 * and buried chests. This lane owns the spike loops, lights, traps, ground
 * furniture, pictures, banners, and Old Man placement. Geometry calls these
 * at the INTEGRATE sites named in dungeon_furniture.c.
 *
 * GenVars.dungeonX/Y, dRoomX/Y/Size, DDoor*, dungeonPlatform*, dMin/dMax, and
 * crackedType are schema-invariant today (schema_map.json GenVars block near
 * DDoorPos / crackedType / dRoomX / dungeonX). They are not bound on
 * tr_worldgen_sim_t. The caller fills this workspace. Do not add schema
 * fields.
 *
 * PlaceTile does not yet support dungeon furniture types. Frame writes are
 * inlined here. Pass execution does not heap-allocate. The caller owns this
 * workspace.
 */

#ifndef TERRARIA_WORLDGEN_DUNGEON_FURNITURE_H
#define TERRARIA_WORLDGEN_DUNGEON_FURNITURE_H

#include "terraria/worldgen_sim.h"

enum {
    TR_DF_TILE_SPIKE = 48,
    TR_DF_TILE_SWITCH = 136,
    TR_DF_TILE_LANTERN = 42,
    TR_DF_TILE_CHANDELIER = 34,
    TR_DF_TILE_BANNER = 91,
    TR_DF_TILE_PRESSURE = 135,
    TR_DF_TILE_DART = 137,
    TR_DF_TILE_PAINT_3X3 = 240,
    TR_DF_TILE_PAINT_4X3 = 241,
    TR_DF_TILE_PAINT_6X4 = 242,
    TR_DF_NPC_OLD_MAN = 37,
    TR_DF_CHEST_CAP = 1000
};

typedef struct tr_worldgen_dungeon_old_man {
    int32_t slot;
    int32_t type;
    int32_t home_tile_x;
    int32_t home_tile_y;
    int32_t width;
    int32_t height;
    int32_t pos_x;
    int32_t pos_y;
    int homeless;
    int placed;
} tr_worldgen_dungeon_old_man_t;

/*
 * Caller-owned dungeon furniture state. Geometry fills bounds, brick, wall,
 * roomWall[], crackedType, Main.dungeonX/Y, and shimmer. Lights/traps mutate
 * fail_count / fail_max / num_add. Ground/pictures/banners mutate count.
 * Old Man placement writes old_man. Pass execution only reads and writes
 * these fields.
 */
typedef struct tr_worldgen_dungeon_furniture_workspace {
    int32_t d_min_x;
    int32_t d_max_x;
    int32_t d_min_y;
    int32_t d_max_y;
    int32_t dungeon_x;
    int32_t dungeon_y;
    int32_t main_dungeon_x;
    int32_t main_dungeon_y;
    uint16_t brick_type;
    int32_t wall_type;
    int32_t room_wall[3];
    uint16_t cracked_type;
    int32_t fail_count;
    int32_t fail_max;
    int32_t num_add;
    double count;
    double shimmer_x;
    double shimmer_y;
    int32_t chest_count;
    int32_t chest_cap;
    int32_t trap_diag[2];
    tr_worldgen_dungeon_old_man_t old_man;
} tr_worldgen_dungeon_furniture_workspace_t;

_Static_assert(sizeof(((tr_worldgen_dungeon_furniture_workspace_t *)0)->room_wall)
                   == 3u * sizeof(int32_t),
               "MakeDungeon roomWall is 3 ints");
_Static_assert(TR_DF_NPC_OLD_MAN == 37, "DungeonEnt Old Man NPC type is 37");
_Static_assert(TR_DF_TILE_SPIKE == 48, "MakeDungeon spike tile is 48");

/* MakeDungeon 22526-22590. Horizontal spike runs, tile 48. */
int tr_worldgen_dungeon_spikes_horizontal(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon 22596-22650. Vertical spike runs, tile 48. */
int tr_worldgen_dungeon_spikes_vertical(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws);

/* Both spike loops in oracle order. */
int tr_worldgen_dungeon_spikes(tr_worldgen_sim_t *sim,
                               tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon_Lights. Mutates fail_count / num_add. */
int tr_worldgen_dungeon_lights(tr_worldgen_sim_t *sim,
                               tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon_Traps. placeTrap(..., type: 0). Mutates fail_count / num_add. */
int tr_worldgen_dungeon_traps(tr_worldgen_sim_t *sim,
                              tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon_GroundFurniture. Writes ws->count. */
int tr_worldgen_dungeon_ground_furniture(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon_Pictures. Reads and writes ws->count. */
int tr_worldgen_dungeon_pictures(tr_worldgen_sim_t *sim,
                                 tr_worldgen_dungeon_furniture_workspace_t *ws);

/* MakeDungeon_Banners. Reads and writes ws->count. */
int tr_worldgen_dungeon_banners(tr_worldgen_sim_t *sim,
                                tr_worldgen_dungeon_furniture_workspace_t *ws);

/*
 * MakeDungeon 23271-23281 after the dMin/dMax expand. Geometry must have
 * already expanded and clamped bounds. INTEGRATE: call from MakeDungeon
 * after that expand.
 */
int tr_worldgen_dungeon_furniture_tail(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws);

/*
 * DungeonEnt 25764-25769. Writes Main.dungeonX/Y into the workspace and
 * places NPC type 37. INTEGRATE: call from DungeonEnt after the inner
 * hollow sets Main.dungeonX/Y.
 */
int tr_worldgen_dungeon_place_old_man(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws);

#endif
