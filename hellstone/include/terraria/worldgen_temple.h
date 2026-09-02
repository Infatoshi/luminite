/* Jungle Temple structure helpers.
 * Oracle: WorldGen.cs templeCleaner 21004, templePather 21034,
 * outerTempled 21065, makeTemple 21087.
 * Remix, drunk, getGood, and other secret seeds are unsupported.
 * Caller owns the rectangle workspace. Pass execution does not allocate. */

#ifndef TERRARIA_WORLDGEN_TEMPLE_H
#define TERRARIA_WORLDGEN_TEMPLE_H

#include "terraria/worldgen_sim.h"

enum {
    TR_TEMPLE_ROOM_CAP = 100,
    TR_TILE_LIHZAHRD_BRICK = 226,
    TR_TILE_WOODEN_SPIKE = 232,
    TR_TILE_CLOSED_DOOR = 10,
    TR_WALL_LIHZAHRD = 87,
    TR_TILE_JUNGLE_GRASS_TEMPLE = 60
};

#ifndef TR_TILE_LIHZAHRD_ALTAR
#define TR_TILE_LIHZAHRD_ALTAR 237
#endif

_Static_assert(TR_TEMPLE_ROOM_CAP == 100,
               "makeTemple Rectangle[100] room list");

typedef struct tr_worldgen_temple_workspace {
    tr_rect_i32_t rooms[TR_TEMPLE_ROOM_CAP];
    int32_t t_left;
    int32_t t_right;
    int32_t t_top;
    int32_t t_bottom;
    int32_t t_rooms;
    int32_t l_altar_x;
    int32_t l_altar_y;
} tr_worldgen_temple_workspace_t;

_Static_assert(sizeof(((tr_worldgen_temple_workspace_t *)0)->rooms)
                   == (size_t)TR_TEMPLE_ROOM_CAP * sizeof(tr_rect_i32_t),
               "makeTemple room list is 100 rectangles");

/* WorldGen.templeCleaner. WorldGen.cs 21004. */
int tr_worldgen_temple_cleaner(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.templePather. WorldGen.cs 21034. Writes *out_path. */
int tr_worldgen_temple_pather(tr_worldgen_sim_t *sim, tr_vec2d_t temple_path,
                              int32_t dest_x, int32_t dest_y,
                              tr_vec2d_t *out_path);

/* WorldGen.outerTempled. WorldGen.cs 21065. */
int tr_worldgen_outer_templed(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.makeTemple. WorldGen.cs 21087. Requires workspace rooms[100]. */
int tr_worldgen_make_temple(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            tr_worldgen_temple_workspace_t *workspace);

#endif
