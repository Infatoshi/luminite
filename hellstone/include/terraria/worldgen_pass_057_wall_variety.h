/* Registered pass 57: WorldGen "Wall Variety" lambda, WorldGen.cs 10072-10111.
 * Remix, drunk, and other secret seeds are unsupported. The driver wrapper
 * uses a stack-owned flood queue. Tests may pass an explicit workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_057_WALL_VARIETY_H
#define TERRARIA_WORLDGEN_PASS_057_WALL_VARIETY_H

#include "terraria/worldgen_sim.h"

enum {
    /* ShapeFloodFill(1000). GameContent/Generation/ShapeFloodFill.cs 10-14. */
    TR_P57_FLOOD_LIMIT = 1000,
    /* Peak BFS queue. 1000 filled cells enqueue at most 4 neighbors each. */
    TR_P57_QUEUE_CAP = 16384,
    /* WorldGen.shimmerSafetyDistance. WorldGen.cs 787. */
    TR_P57_SHIMMER_SAFETY = 150,
    /* Actions.Blank().Output uses desert ShapeData slot 0. */
    TR_P57_SHAPE_SLOT = 0
};

_Static_assert(TR_P57_FLOOD_LIMIT == 1000,
               "ShapeFloodFill maximumActions is 1000");
_Static_assert(TR_P57_QUEUE_CAP >= 4 * TR_P57_FLOOD_LIMIT,
               "queue covers 4-neighbor leftover of a 1000-cell fill");
_Static_assert(TR_P57_SHIMMER_SAFETY == 150,
               "WorldGen.shimmerSafetyDistance is 150");
_Static_assert(TR_P57_SHAPE_SLOT == 0,
               "pass 57 reuses desert ShapeData slot 0");
_Static_assert((int)TR_P57_SHAPE_SLOT < (int)TR_WG20_SHAPE_SLOT_CAP,
               "shape slot is inside the desert ShapeData workspace");
_Static_assert((int)TR_P57_FLOOD_LIMIT <= (int)TR_WG20_SHAPE_POINT_CAP,
               "flood limit fits ShapeData point cap");

typedef struct tr_worldgen_wall_variety_workspace {
    int32_t qx[TR_P57_QUEUE_CAP];
    int32_t qy[TR_P57_QUEUE_CAP];
    int32_t q_head;
    int32_t q_tail;
    int32_t q_count;
} tr_worldgen_wall_variety_workspace_t;

_Static_assert(sizeof(((tr_worldgen_wall_variety_workspace_t *)0)->qx)
                   == (size_t)TR_P57_QUEUE_CAP * sizeof(int32_t),
               "flood queue X is 16384 ints");
_Static_assert(sizeof(((tr_worldgen_wall_variety_workspace_t *)0)->qy)
                   == (size_t)TR_P57_QUEUE_CAP * sizeof(int32_t),
               "flood queue Y is 16384 ints");

int tr_worldgen_pass_057_wall_variety(
    tr_worldgen_sim_t *sim, tr_worldgen_wall_variety_workspace_t *workspace);

/* Driver-shaped entry. Stack-owns the flood queue for this call. */
int tr_worldgen_pass_057_wall_variety_entry(tr_worldgen_sim_t *sim);

#endif
