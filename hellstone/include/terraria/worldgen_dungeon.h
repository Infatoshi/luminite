/* Dungeon geometry: MakeDungeon control flow, entrance, pit traps, brick
 * and wall placement. Oracle WorldGen.cs MakeDungeon 22348-23282,
 * DungeonEnt 25381-25902, DungeonPitTrap 24757-24860, Spread.WallDungeon
 * 441-479, pass-32 lambda 8771-8794.
 *
 * Chests, furniture, lights, banners, pictures, and the Old Man spawn are
 * INTEGRATE call sites for dungeon_loot / dungeon_furniture. */

#ifndef TERRARIA_WORLDGEN_DUNGEON_H
#define TERRARIA_WORLDGEN_DUNGEON_H

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

enum {
    /* Spread.WallDungeon BFS queue. Caller owns this workspace. */
    TR_DUNGEON_WALL_QCAP = 262144,
    TR_DUNGEON_TILE_BLUE = 41,
    TR_DUNGEON_TILE_GREEN = 43,
    TR_DUNGEON_TILE_PINK = 44,
    TR_DUNGEON_WALL_BLUE = 7,
    TR_DUNGEON_WALL_GREEN = 8,
    TR_DUNGEON_WALL_PINK = 9,
    TR_DUNGEON_CRACKED_BLUE = 481,
    TR_DUNGEON_CRACKED_GREEN = 482,
    TR_DUNGEON_CRACKED_PINK = 483,
    TR_DUNGEON_SPIKE = 48,
    TR_DUNGEON_DOOR = 10,
    TR_DUNGEON_PLATFORM = 19,
    TR_DUNGEON_WALL_LAVA = 244
};

_Static_assert(TR_DUNGEON_WALL_QCAP >= 65536,
               "WallDungeon queue covers a small-world dungeon flood");

typedef struct tr_worldgen_dungeon_workspace {
    int32_t wall_qx[TR_DUNGEON_WALL_QCAP];
    int32_t wall_qy[TR_DUNGEON_WALL_QCAP];
    int32_t vis_x[TR_DUNGEON_WALL_QCAP];
    int32_t vis_y[TR_DUNGEON_WALL_QCAP];
    uint8_t vis_used[TR_DUNGEON_WALL_QCAP];
} tr_worldgen_dungeon_workspace_t;

static inline int32_t tr_dungeon_cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t tr_dungeon_cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static inline int32_t tr_dungeon_cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static inline int tr_dungeon_require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static inline int tr_dungeon_require_standard(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static inline int tr_dungeon_next_range(tr_rng_stream_t *rng,
                                        int32_t min_inclusive,
                                        int32_t max_exclusive, uint32_t site,
                                        int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static inline int tr_dungeon_next_max(tr_rng_stream_t *rng, int32_t max_exclusive,
                                      uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static inline int tr_dungeon_conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static inline int tr_dungeon_tile_id(const tr_world_t *w, int32_t x, int32_t y,
                                     size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static inline int tr_dungeon_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static inline int tr_dungeon_nactive(const tr_world_t *w, size_t id)
{
    uint32_t bits;

    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static inline void tr_dungeon_set_active(tr_world_t *w, size_t id, int active)
{
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static inline void tr_dungeon_clear_slope(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static inline void tr_dungeon_lava_false(tr_world_t *w, size_t id)
{
    uint8_t ltype;

    ltype = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    if (ltype == (uint8_t)TR_LIQUID_LAVA)
        w->liquid[id].flags = (uint8_t)(w->liquid[id].flags
                                        & (uint8_t)~TR_LIQUID_TYPE_MASK);
}

static inline int tr_dungeon_tile_dungeon(int32_t type)
{
    return tr_tile_sets_main_tile_dungeon(type);
}

static inline int tr_dungeon_wall_dungeon(int32_t wall)
{
    return tr_wall_sets_main_wall_dungeon(wall);
}

static inline int32_t tr_dungeon_last_max_x(const tr_worldgen_sim_t *sim)
{
    /* INTEGRATE: replace with WorldGen.lastMaxTilesX when that field is bound. */
    return sim->identity.max_tiles_x;
}

static inline int32_t tr_dungeon_last_max_y(const tr_worldgen_sim_t *sim)
{
    /* INTEGRATE: replace with WorldGen.lastMaxTilesY when that field is bound. */
    return sim->identity.max_tiles_y;
}

static inline int tr_dungeon_append_door(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y, int32_t pos)
{
    if (sim->num_d_doors < 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_d_doors >= TR_WG_DDOOR_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->d_door_x[sim->num_d_doors] = x;
    sim->d_door_y[sim->num_d_doors] = y;
    sim->d_door_pos[sim->num_d_doors] = pos;
    sim->num_d_doors++;
    return TR_WG_OK;
}

static inline int tr_dungeon_append_platform(tr_worldgen_sim_t *sim, int32_t x,
                                             int32_t y)
{
    if (sim->num_dungeon_platforms < 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_dungeon_platforms >= TR_WG_DPLATFORM_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->dungeon_platform_x[sim->num_dungeon_platforms] = x;
    sim->dungeon_platform_y[sim->num_dungeon_platforms] = y;
    sim->num_dungeon_platforms++;
    return TR_WG_OK;
}

/* WorldGen.DungeonEnt:25381. */
int tr_worldgen_dungeon_ent(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            uint16_t tile_type, int32_t wall_type);

/* WorldGen.DungeonPitTrap:24757. *placed is the oracle bool. */
int tr_worldgen_dungeon_pit_trap(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 uint16_t tile_type, int32_t wall_type,
                                 int *placed);

/* WorldGen.MakeDungeon:22348. Geometry through wall paint. */
int tr_worldgen_make_dungeon(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             tr_worldgen_dungeon_workspace_t *workspace);

/* Pass 32 "Dungeon" lambda WorldGen.cs:8771. */
int tr_worldgen_pass_032_dungeon(tr_worldgen_sim_t *sim,
                                 tr_worldgen_dungeon_workspace_t *workspace);

#endif
