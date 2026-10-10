/* WorldGen.TileFrame falling-sand arm and SpawnFallingBlockProjectile.
 * WorldGen.cs:64377-64379, 64430-64475, 64822-64923.
 *
 * Overlap: worldgen_tile_core.c already frames Falling types and fail-closes
 * the spawn; this file is the spawn body. world-tile-frame's tile_frame.c
 * owns the same phase wrappers (those are strong; these are weak).
 * Projectile.NewProjectile is projectile_new.c. */

#include "terraria/world/tile_fall.h"

#include "terraria/projectile/projectile.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

#include <stdint.h>

enum {
    TR_TILE_SAND = 53,
    TR_TILE_PEARLSAND = 116,
    TR_TILE_SILT = 123,
    TR_TILE_TIGHT = 165,
    TR_TILE_SLUSH = 224
};

static void unpack_xy(int32_t slot, int32_t *x, int32_t *y)
{
    *x = (int32_t)((uint32_t)slot >> 16);
    *y = (int32_t)((uint32_t)slot & 0xffffu);
}

static int nactive_bits(uint32_t bits)
{
    return (bits & TR_STATE_ACTIVE) != 0
        && (bits & TR_STATE_ACTUATED) == 0;
}

static int tile_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    int solid;

    solid = tr_worldgen_tile_solid(sim, type);
    if (solid < 0)
        solid = tr_worldgen_tbl_solid(type);
    return solid;
}

/* WorldGen.cs:64893-64911 BlockBelowMakesSandFall. */
static int block_below_makes_sand_fall(const tr_worldgen_sim_t *sim,
                                       int32_t i, int32_t j)
{
    const tr_world_t *w;
    size_t id1;
    int nactive2;
    int solid;

    if (!sim || !sim->world)
        return 0;
    w = sim->world;
    if (j >= sim->identity.max_tiles_y - 1)
        return 0;
    if (!tr_worldgen_tile_in_array(w, i, j + 1))
        return 0;
    id1 = tr_tile_id(w, i, j + 1);
    if (!nactive_bits(w->state[id1].bits))
        return 1;
    if (tr_worldgen_tile_in_array(w, i, j + 2))
        nactive2 = nactive_bits(w->state[tr_tile_id(w, i, j + 2)].bits);
    else
        nactive2 = 0;
    solid = tile_solid(sim, (int32_t)w->tile_type[id1]);
    if (!nactive2
        && ((w->state[id1].bits & TR_STATE_ACTIVE) == 0 || !solid))
        return 1;
    if ((w->state[id1].bits & TR_STATE_ACTIVE) != 0
        && w->tile_type[id1] == (uint16_t)TR_TILE_TIGHT)
        return 1;
    return 0;
}

/* WorldGen.cs:64913-64921 AllowsSandfall(tile at i, j-1). */
static int allows_sandfall(const tr_world_t *w, int32_t i, int32_t j)
{
    size_t id;
    int32_t t;

    if (!w || !tr_worldgen_tile_in_array(w, i, j - 1))
        return 0;
    id = tr_tile_id(w, i, j - 1);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 1;
    t = (int32_t)w->tile_type[id];
    if (tr_tile_sets_basic_chest(t) || tr_tile_sets_basic_chest_fake(t)
        || tr_tile_sets_basic_dresser(t) || tr_tile_sets_prevents_sandfall(t))
        return 0;
    return 1;
}

/* WorldGen.cs:64822-64873 GetSandfallProjData. */
static void get_sandfall_proj_data(int32_t type, int32_t *proj_type,
                                   int32_t *dmg)
{
    *dmg = 10;
    *proj_type = 31;
    if (!tr_tile_sets_falling_block_projectile_is_null(type)) {
        *proj_type =
            tr_tile_sets_falling_block_projectile_falling_projectile_type(type);
        *dmg =
            tr_tile_sets_falling_block_projectile_falling_projectile_damage(type);
    }
}

static int falling_type_supported(int32_t type)
{
    return type == TR_TILE_SAND || type == TR_TILE_SILT
        || type == TR_TILE_SLUSH || type == TR_TILE_PEARLSAND;
}

/* Tile.ClearTile. Tile.cs:141-147. Does not clear type or frames. */
static void clear_tile(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
}

int tr_worldgen_spawn_falling_block_projectile(tr_worldgen_sim_t *sim,
                                               int32_t i, int32_t j,
                                               int32_t type)
{
    tr_tick_sim_t *tick;
    tr_world_t *w;
    size_t id;
    int32_t proj_type;
    int32_t dmg;
    int32_t slot;
    int rc;
    float px;
    float py;

    if (!sim || !sim->world)
        return TR_WG_ERR_INVAL;
    tick = tr_tick_wg_current();
    if (!tick)
        return TR_WG_ERR_UNIMPLEMENTED;

    /* WorldGen.cs:64432. Identity netMode is 0 for these fixtures. */
    if (tick->world.net_mode == 1)
        return TR_WG_OK;
    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, i, j)
        || !tr_worldgen_tile_in_array(w, i, j - 1)
        || !tr_worldgen_tile_in_array(w, i, j + 1))
        return TR_WG_OK;
    if (!block_below_makes_sand_fall(sim, i, j))
        return TR_WG_OK;
    if (!allows_sandfall(w, i, j))
        return TR_WG_OK;
    if (!falling_type_supported(type)) {
        tr_tick_sim_fail(tick, TR_TICK_ERR_UNIMPLEMENTED,
                         "UNIMPLEMENTED WorldGen.cs:64430 "
                         "SpawnFallingBlockProjectile type=%d at %d,%d",
                         (int)type, (int)i, (int)j);
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (tick->world.net_mode != 0) {
        tr_tick_sim_fail(tick, TR_TICK_ERR_UNIMPLEMENTED,
                         "UNIMPLEMENTED WorldGen.cs:64452 "
                         "SpawnFallingBlockProjectile netMode=%d at %d,%d",
                         (int)tick->world.net_mode, (int)i, (int)j);
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    get_sandfall_proj_data(type, &proj_type, &dmg);
    id = tr_tile_id(w, i, j);
    clear_tile(w, id);
    tr_tick_dirty_xy(i, j);

    /* WorldGen.cs:64446-64449. NewProjectile then ai[0] = 1f. */
    px = (float)(i * 16 + 8);
    py = (float)(j * 16 + 8);
    rc = tr_projectile_new(tick, px, py, 0.0f, 0.41f, proj_type, dmg, 0.0f,
                           tick->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return (rc == TR_TICK_ERR_UNIMPLEMENTED) ? TR_WG_ERR_UNIMPLEMENTED
                                                 : TR_WG_ERR_INVAL;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return TR_WG_ERR_INVAL;
    tick->projectiles[slot].ai[0] = 1.0f;
    rc = tr_worldgen_square_tile_frame(sim, i, j, 1);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* Overlap with world-tile-frame tile_frame.c. Weak so that copy wins. */
__attribute__((weak)) int tr_tick_phase_square_tile_frame(tr_tick_sim_t *sim,
                                                          int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    return tr_tick_square_tile_frame(sim, x, y);
}

__attribute__((weak)) int tr_tick_phase_tile_frame(tr_tick_sim_t *sim,
                                                   int32_t slot)
{
    int32_t x;
    int32_t y;

    unpack_xy(slot, &x, &y);
    return tr_tick_tile_frame(sim, x, y);
}

int tr_worldgen_cracked_brick_projectile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                         int32_t proj_type)
{
    /* WorldGen.KillTile cracked bricks WorldGen.cs 46504-46514 (netMode 0):
     * NewProjectile(i*16+8, j*16+8, 0, 0.41, 736 + style, 20). */
    tr_tick_sim_t *tick;
    int32_t slot;
    tick = tr_tick_wg_current();
    if (!tick || sim->gen)
        return TR_WG_OK; /* worldgen: projectiles are not world state */
    if (tick->world.net_mode == 1)
        return TR_WG_OK;
    if (tick->world.net_mode != 0) {
        tr_tick_sim_fail(tick, TR_TICK_ERR_UNIMPLEMENTED,
                         "UNIMPLEMENTED cracked brick projectile netMode=%d WorldGen.cs:46510",
                         (int)tick->world.net_mode);
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (tr_projectile_new(tick, (float)(i * 16 + 8), (float)(j * 16 + 8), 0.0f, 0.41f, proj_type,
                          20, 0.0f, tick->world.my_player, 0.0f, 0.0f, 0.0f, &slot)
        != TR_TICK_OK)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}
