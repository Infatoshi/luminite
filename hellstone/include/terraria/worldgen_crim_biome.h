/* Shared Crimson helpers used by Corruption when WorldGen.crimson is true
 * or drunkWorldGen. Oracle: WorldGen.cs CrimStart family.
 *
 *   CrimStart       WorldGen.cs:55662
 *   CrimPlaceHearts WorldGen.cs:55870
 *   CrimEnt         WorldGen.cs:55911
 *   CrimVein        WorldGen.cs:55946
 *
 * heartPos is Point[100] (WorldGen.cs:936). heartCount is sim->heart_count.
 * Secret-seed identity flags fail closed with TR_WG_ERR_UNIMPLEMENTED.
 * Pass execution does not heap-allocate. The caller owns this workspace.
 *
 * Oracle tile writes are direct active/type/wall stores, not PlaceTile or
 * KillTile. SolidTile is tr_worldgen_solid_tile.
 */

#ifndef TERRARIA_WORLDGEN_CRIM_BIOME_H
#define TERRARIA_WORLDGEN_CRIM_BIOME_H

#include "terraria/worldgen_sim.h"

enum {
    /* WorldGen.heartPos = new Point[100] */
    TR_CRIM_HEART_CAP = 100,
    /* genRand.Next(5, 9) vein count */
    TR_CRIM_VEIN_CAP = 8,
    TR_CRIM_TILE = 203,
    TR_CRIM_WALL = 83,
    TR_CRIM_ORB_TILE = 31,
    TR_CRIM_SCAN_CAP = 1048576
};

_Static_assert(TR_CRIM_HEART_CAP == 100, "WorldGen.heartPos length is 100");
_Static_assert(TR_CRIM_VEIN_CAP == 8, "CrimStart vein count is Next(5, 9)");
_Static_assert(TR_CRIM_TILE == 203, "Crimstone tile is 203");
_Static_assert(TR_CRIM_WALL == 83, "CrimsonUnsafe1 wall is 83");

/*
 * Caller-owned scratch for one CrimStart plus later CrimPlaceHearts.
 * vein_vel is Vector2D[] array in CrimStart. heart_x/y is heartPos until
 * the integrator binds those arrays onto tr_worldgen_sim_t.
 */
typedef struct tr_worldgen_crim_workspace {
    tr_vec2d_t vein_vel[TR_CRIM_VEIN_CAP];
    int32_t heart_x[TR_CRIM_HEART_CAP];
    int32_t heart_y[TR_CRIM_HEART_CAP];
} tr_worldgen_crim_workspace_t;

_Static_assert(sizeof(((tr_worldgen_crim_workspace_t *)0)->vein_vel)
                   == (size_t)TR_CRIM_VEIN_CAP * sizeof(tr_vec2d_t),
               "vein velocity list covers Next(5, 9)");
_Static_assert(sizeof(((tr_worldgen_crim_workspace_t *)0)->heart_x)
                   == (size_t)TR_CRIM_HEART_CAP * sizeof(int32_t),
               "heartPos X covers Point[100]");
_Static_assert(sizeof(((tr_worldgen_crim_workspace_t *)0)->heart_y)
                   == (size_t)TR_CRIM_HEART_CAP * sizeof(int32_t),
               "heartPos Y covers Point[100]");

/* WorldGen.CrimStart(i, j). 0 ran. Negative is fail-closed. */
int tr_worldgen_crim_start(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           tr_worldgen_crim_workspace_t *workspace);

/* WorldGen.CrimEnt(position, crimDir). */
int tr_worldgen_crim_ent(tr_worldgen_sim_t *sim, tr_vec2d_t position,
                         int32_t crim_dir);

/* WorldGen.CrimVein(position, velocity). Records heartPos[heartCount]. */
int tr_worldgen_crim_vein(tr_worldgen_sim_t *sim, tr_vec2d_t position,
                          tr_vec2d_t velocity,
                          tr_worldgen_crim_workspace_t *workspace);

/* WorldGen.CrimPlaceHearts. Reads heartPos[0, heartCount). */
int tr_worldgen_crim_place_hearts(tr_worldgen_sim_t *sim,
                                  tr_worldgen_crim_workspace_t *workspace);

#endif
