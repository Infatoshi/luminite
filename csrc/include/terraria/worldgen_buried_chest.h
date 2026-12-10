/* Chest placement helpers shared by Dungeon and later passes.
 *
 * Oracle:
 *   WorldGen.AddBuriedChest(Point, ...)  WorldGen.cs:25904
 *   WorldGen.AddBuriedChest(int, ...)    WorldGen.cs:25962-27179
 *   WorldGen.PlaceChest                  WorldGen.cs:41630-41661
 *   MakeDungeon special chests           WorldGen.cs:23017-23073
 *   MakeDungeon room chests              WorldGen.cs:23195-23253
 *   Chest.CreateChest / FindEmptyChest   Chest.cs:748-878
 *   Chest.NearOtherChests                Chest.cs:771-782
 *   Main.chest = new Chest[8000]         Main.cs:1288
 *   Chest.maxItems = 40                  Chest.cs:82
 *
 * Chest storage is the sim-owned workspace at sim->chests. Main.chest is
 * checkpoint section 3, bound as occupied/x/y/item[40] type/stack/prefix.
 *
 * Pass execution does not heap-allocate. Secret-seed modes return
 * TR_WG_ERR_UNIMPLEMENTED from AddBuriedChest and the dungeon loot
 * enumerators. PlaceChest / CreateChest have no secret-seed branches.
 */

#ifndef TERRARIA_WORLDGEN_BURIED_CHEST_H
#define TERRARIA_WORLDGEN_BURIED_CHEST_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_WG_CHEST_CAP = 8000,
    TR_WG_CHEST_ITEMS = 40,
    TR_TILE_CONTAINERS = 21,
    TR_TILE_CONTAINERS2 = 467,
    TR_TILE_ALTAR = 26,
    TR_DUNGEON_SPECIAL_CHESTS = 5
};

#ifndef TR_TILE_LIHZAHRD_ALTAR
#define TR_TILE_LIHZAHRD_ALTAR 237
#endif

_Static_assert(TR_WG_CHEST_CAP == 8000, "Main.chest length is 8000");
_Static_assert(TR_WG_CHEST_ITEMS == 40, "Chest.maxItems is 40");
_Static_assert(TR_TILE_CONTAINERS == 21, "TileID.Containers is 21");
_Static_assert(TR_TILE_CONTAINERS2 == 467, "TileID.Containers2 is 467");
_Static_assert(TR_DUNGEON_SPECIAL_CHESTS == 5,
               "MakeDungeon special chest count is 5 on standard worlds");

typedef struct tr_worldgen_chest_item {
    int32_t type;
    int32_t stack;
    int32_t prefix;
} tr_worldgen_chest_item_t;

typedef struct tr_worldgen_chest_slot {
    int32_t x;
    int32_t y;
    uint8_t occupied;
    tr_worldgen_chest_item_t item[TR_WG_CHEST_ITEMS];
} tr_worldgen_chest_slot_t;

typedef struct tr_worldgen_buried_chest_workspace {
    tr_worldgen_chest_slot_t chests[TR_WG_CHEST_CAP];
} tr_worldgen_buried_chest_workspace_t;

_Static_assert(sizeof(((tr_worldgen_chest_slot_t *)0)->item)
                   == (size_t)TR_WG_CHEST_ITEMS
                          * sizeof(tr_worldgen_chest_item_t),
               "each chest holds 40 items");
_Static_assert(sizeof(((tr_worldgen_buried_chest_workspace_t *)0)->chests)
                   == (size_t)TR_WG_CHEST_CAP
                          * sizeof(tr_worldgen_chest_slot_t),
               "workspace holds Main.chest[8000]");

typedef struct tr_worldgen_dungeon_chest_spec {
    uint16_t chest_tile_type;
    int32_t style;
    int32_t contain;
} tr_worldgen_dungeon_chest_spec_t;

void tr_worldgen_buried_chest_workspace_clear(
    tr_worldgen_buried_chest_workspace_t *ws);

/* Chest.FindEmptyChest. *index is -1 if none. */
int tr_worldgen_find_empty_chest(
    const tr_worldgen_buried_chest_workspace_t *ws, int32_t x, int32_t y,
    int32_t *index);

/* Chest.CreateChest. id -1 picks FindEmptyChest. *index is -1 on failure. */
int tr_worldgen_create_chest(tr_worldgen_buried_chest_workspace_t *ws,
                             int32_t x, int32_t y, int32_t id,
                             int32_t *index);

/* Chest.NearOtherChests. *near is 1/0. */
int tr_worldgen_near_other_chests(const tr_worldgen_sim_t *sim, int32_t x,
                                  int32_t y, int *near);

/*
 * WorldGen.PlaceChest. *index is the chest slot or -1. Only vanilla
 * Containers 21 and Containers2 467. Other types fail closed.
 */
int tr_worldgen_place_chest(tr_worldgen_sim_t *sim,
                            tr_worldgen_buried_chest_workspace_t *ws,
                            int32_t x, int32_t y, uint16_t type, int not_near,
                            int32_t style, int32_t *index);

/* WorldGen.AddBuriedChest(Point, contain, notNear, Style). */
int tr_worldgen_add_buried_chest_point(
    tr_worldgen_sim_t *sim, tr_worldgen_buried_chest_workspace_t *ws,
    int32_t x, int32_t y, int32_t contain, int not_near, int32_t style,
    int *placed);

/* WorldGen.AddBuriedChest(i, j, contain, notNear, Style, trySlope, type). */
int tr_worldgen_add_buried_chest(tr_worldgen_sim_t *sim,
                                 tr_worldgen_buried_chest_workspace_t *ws,
                                 int32_t i, int32_t j, int32_t contain,
                                 int not_near, int32_t style, int try_slope,
                                 uint16_t chest_tile_type, int *placed);

/*
 * MakeDungeon special-chest table, WorldGen.cs:23017-23070. Standard
 * worlds enumerate 5 entries. Drunk is fail-closed.
 */
int tr_worldgen_dungeon_special_chest_count(const tr_worldgen_sim_t *sim,
                                            int32_t *count);
int tr_worldgen_dungeon_special_chest_spec(
    const tr_worldgen_sim_t *sim, int32_t index,
    tr_worldgen_dungeon_chest_spec_t *out);

/*
 * MakeDungeon room-chest contain/style for one num92 value,
 * WorldGen.cs:23203-23239. Updates *num92 the way a successful placement
 * does (the default branch zeros it; case 1 is skipped by ++). Surface
 * y < worldSurface+50 forces Golden Key 327 style 0.
 */
int tr_worldgen_dungeon_room_chest_spec(const tr_worldgen_sim_t *sim,
                                        int32_t *num92, double chest_y,
                                        int32_t *contain, int32_t *style);

/* WorldGen.ImproveAllChestContents 14507-14520 / PrefixItemFromOptions
 * 14540-14558. Tenth-anniversary only. Prefix(-3) is RNG-free justCheck. */
int tr_worldgen_improve_all_chest_contents(tr_worldgen_sim_t *sim);

#endif
