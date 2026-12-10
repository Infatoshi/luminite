/* Registered pass 80: WorldGen "Grass Wall" lambda.
 * Oracle:
 *   WorldGen.cs:12021-12115 (AddGenerationPass "Grass Wall")
 *   WorldGen.cs:5021-5075   (countDirtTiles, nextDirtCount)
 *   WorldGen.cs:142-230     (Spread.Wall2)
 *   WorldGen.cs:55453-55520 (SpreadGrass)
 */

#ifndef TERRARIA_WORLDGEN_PASS_080_GRASS_WALL_H
#define TERRARIA_WORLDGEN_PASS_080_GRASS_WALL_H

#include <stdint.h>

#include "terraria/worldgen_pass_068_cave_walls.h"
#include "terraria/worldgen_sim.h"

enum {
    TR_P80_MAX_TILE_COUNT = 3500,
    TR_P80_HASH_CAP = 16384,
    TR_P80_WALL_DIRT = 2,
    TR_P80_WALL_MUD = 15,
    TR_P80_WALL_GRASS_UNSAFE = 63,
    TR_P80_WALL_FLOWER_UNSAFE = 65,
    TR_P80_WALL_SPIDER = 62,
    TR_P80_WALL_DIRT_UNSAFE2 = 59,
    TR_P80_TILE_GRASS = 2,
    TR_P80_TILE_DIRT = 0
};

typedef struct {
    tr_worldgen_cave_walls_workspace_t wall_ws;
    uint32_t stamp[TR_P80_HASH_CAP];
    int32_t key_x[TR_P80_HASH_CAP];
    int32_t key_y[TR_P80_HASH_CAP];
    uint32_t gen;
} tr_worldgen_grass_wall_workspace_t;

/* WorldGen.countDirtTiles. WorldGen.cs:5021-5075. */
int32_t tr_worldgen_count_dirt_tiles(tr_worldgen_sim_t *sim,
                                     tr_worldgen_grass_wall_workspace_t *ws,
                                     int32_t x, int32_t y);

/* Registered pass 80: WorldGen "Grass Wall" lambda. WorldGen.cs:12021-12115. */
int tr_worldgen_pass_080_grass_wall(
    tr_worldgen_sim_t *sim, tr_worldgen_grass_wall_workspace_t *workspace);

#endif
