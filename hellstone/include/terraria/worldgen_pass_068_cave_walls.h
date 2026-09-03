/* Registered pass 68: WorldGen "Cave Walls" lambda.
 * Oracle:
 *   WorldGen.cs:10740-10850 (AddGenerationPass "Cave Walls")
 *   WorldGen.cs:92-140      (Spread.Wall)
 *   WorldGen.cs:142-230     (Spread.Wall2)
 *   WorldGen.cs:4943-5018   (countTiles, nextCount)
 */

#ifndef TERRARIA_WORLDGEN_PASS_068_CAVE_WALLS_H
#define TERRARIA_WORLDGEN_PASS_068_CAVE_WALLS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_spider_caves_helpers.h"

enum {
    TR_P68_MAX_TILE_COUNT = 1500,
    TR_P68_MAX_WALL_OUT = 5000,
    TR_P68_X_PAD = 200,
    TR_P68_Y_BOTTOM_PAD = 220,
    TR_P68_RETRY_CAP1 = 500,
    TR_P68_RETRY_CAP2 = 1000,
    TR_P68_WALL_MUD_UNSAFE = 15,
    TR_P68_WALL_JUNGLE_UNSAFE = 64,
    TR_P68_WALL_LAVA = 244
};

typedef tr_worldgen_spider_caves_workspace_t tr_worldgen_cave_walls_workspace_t;

/* WorldGen.Spread.Wall. WorldGen.cs:92-140. */
int tr_worldgen_spread_wall(tr_worldgen_sim_t *sim,
                            tr_worldgen_cave_walls_workspace_t *ws,
                            int32_t x, int32_t y, int32_t wall_type);

/* WorldGen.Spread.Wall2. WorldGen.cs:142-230. */
int tr_worldgen_spread_wall2(tr_worldgen_sim_t *sim,
                             tr_worldgen_cave_walls_workspace_t *ws,
                             int32_t x, int32_t y, int32_t wall_type);

/* Registered pass 68: WorldGen "Cave Walls" lambda. WorldGen.cs:10740-10850. */
int tr_worldgen_pass_068_cave_walls(
    tr_worldgen_sim_t *sim, tr_worldgen_cave_walls_workspace_t *workspace);

#endif
