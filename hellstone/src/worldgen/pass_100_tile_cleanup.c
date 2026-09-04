/* Registered pass 100: WorldGen "Tile Cleanup" lambda, WorldGen.cs 13132-13489.
 * Helpers: KillTile 46207, CanKillTile 45087, SolidTile, Chest.FindChest 711,
 * TileID.Sets.SlowlyDiesInWater / Conversion.Sandstone / HardenedSand /
 * BasicChest / Platforms / Boulders. */

#include "terraria/worldgen_pass_100_tile_cleanup.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_pass_015_support.h"

enum {
    TR_LIQUID_HONEY = 2,
    TR_TILE_HEART = 12,
    TR_TILE_SHADOW_ORB = 31,
    TR_TILE_P100_ALTAR = 26,
    TR_TILE_POT = 28,
    TR_TILE_DART_TRAP = 137,
    TR_TILE_THIN_ICE = 162,
    TR_TILE_LIHZAHRD_BRICK = 226,
    TR_TILE_WOODEN_SPIKE = 232,
    TR_TILE_P100_LIHZAHRD_ALTAR = 237,
    TR_TILE_ROLLING_CACTUS = 484,
    TR_TILE_P100_HARDENED_SAND = 397,
    TR_TILE_AMBER_HEART = 639,
    TR_TILE_WATER_DRIP = 373,
    TR_TILE_LAVA_DRIP = 374,
    TR_TILE_HONEY_DRIP = 375,
    TR_TILE_SAND_DRIP = 461,
    TR_WALL_HIVE = 86,
    TR_WALL_CRIMSTONE = 83,
    TR_P100_PAD = 40,
    SITE_P100_EMPTY = 10000,
    SITE_P100_UP_LEN = 10001,
    SITE_P100_UP_CHANCE = 10002,
    SITE_P100_DOWN_LEN = 10003,
    SITE_P100_DOWN_CHANCE = 10004,
    SITE_P100_SAND = 10005
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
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
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 13225 and 13437 read drunkWorldGen. Remix and the other
     * secret seeds are not exercised by the standard fixture. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static uint32_t slope_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT;
}

static int half_brick_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

/* Tile.topSlope: slope is 1 or 2. Tile.cs 342-348. */
static int top_slope_at(const tr_world_t *w, size_t id)
{
    uint32_t b = slope_at(w, id);

    return b == 1u || b == 2u;
}

/* Tile.leftSlope: slope is 2 or 4. Tile.cs 368-374. */
static int left_slope_at(const tr_world_t *w, size_t id)
{
    uint32_t b = slope_at(w, id);

    return b == 2u || b == 4u;
}

/* Tile.rightSlope: slope is 1 or 3. Tile.cs 381-387. */
static int right_slope_at(const tr_world_t *w, size_t id)
{
    uint32_t b = slope_at(w, id);

    return b == 1u || b == 3u;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t sl)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits |= (sl & 7u) << TR_STATE_SLOPE_SHIFT;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static uint8_t liquid_type_at(const tr_world_t *w, size_t id)
{
    return (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static int tile_shimmer(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == (uint8_t)TR_LIQUID_SHIMMER;
}

static int tile_lava(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == (uint8_t)TR_LIQUID_LAVA;
}

static int tile_honey(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == (uint8_t)TR_LIQUID_HONEY;
}

static int sets_at(int32_t type, int (*fn)(int32_t), int *out)
{
    if (type < 0 || type >= TR_TILE_SETS_COUNT)
        return TR_WG_ERR_RANGE;
    *out = fn(type);
    return TR_WG_OK;
}

static int tile_solid_of(const tr_worldgen_sim_t *sim, int32_t type, int *out)
{
    if (type < 0 || type >= sim->tile_solid_len)
        return TR_WG_ERR_RANGE;
    *out = sim->tile_solid[type] != 0;
    return TR_WG_OK;
}

static int tile_solid_top_of(const tr_worldgen_sim_t *sim, int32_t type,
                             int *out)
{
    if (type < 0 || type >= sim->tile_solid_top_len)
        return TR_WG_ERR_RANGE;
    *out = sim->tile_solid_top[type] != 0;
    return TR_WG_OK;
}

static int need_tile(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

/* WorldGen.CanKillTile(i, j). WorldGen.cs 45087-45186. */
static int can_kill_tile(const tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                         int *ok)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int rc;

    *ok = 0;
    if (i < 0 || j < 0 || i >= sim->identity.max_tiles_x
        || j >= sim->identity.max_tiles_y)
        return TR_WG_OK;
    rc = need_tile(w, i, j);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    if (j >= 1) {
        size_t above;
        int32_t atype;
        int16_t fx;
        int16_t fy;
        int is_trunk;
        int is_chest;
        int is_dresser;

        rc = need_tile(w, i, cs_sub(j, 1));
        if (rc != TR_WG_OK)
            return rc;
        above = tr_tile_id(w, i, cs_sub(j, 1));
        if (active_at(w, above)) {
            atype = (int32_t)w->tile_type[above];
            fx = w->state[above].frame_x;
            fy = w->state[above].frame_y;
            rc = sets_at(atype, tr_tile_sets_is_atree_trunk, &is_trunk);
            if (rc != TR_WG_OK)
                return rc;
            if (is_trunk && atype != type
                && (fx != 66 || fy < 0 || fy > 44)
                && (fx != 88 || fy < 66 || fy > 110)
                && fy < 198)
                return TR_WG_OK;
            rc = sets_at(atype, tr_tile_sets_basic_chest, &is_chest);
            if (rc != TR_WG_OK)
                return rc;
            rc = sets_at(atype, tr_tile_sets_basic_dresser, &is_dresser);
            if (rc != TR_WG_OK)
                return rc;
            switch (atype) {
            case 323:
                if (type != atype && (fx == 66 || fx == 220))
                    return TR_WG_OK;
                break;
            case 21:
            case 26:
            case 72:
            case 77:
            case 88:
            case 467:
            case 488:
                if (type != atype)
                    return TR_WG_OK;
                break;
            default:
                if ((is_dresser || is_chest) && type != atype)
                    return TR_WG_OK;
                break;
            }
            if (atype == 80 && type != atype) {
                int32_t num = (int32_t)fx / 18;

                if ((uint32_t)num <= 1u || (uint32_t)(num - 4) <= 1u)
                    return TR_WG_OK;
            }
        }
    }
    {
        int is_boulder;
        int cur_chest;
        int cur_dresser;

        rc = sets_at(type, tr_tile_sets_boulders, &is_boulder);
        if (rc != TR_WG_OK)
            return rc;
        if (is_boulder)
            return TR_WG_ERR_UNIMPLEMENTED;
        if (type == 10 || type == 235)
            return TR_WG_ERR_UNIMPLEMENTED;
        rc = sets_at(type, tr_tile_sets_basic_chest, &cur_chest);
        if (rc != TR_WG_OK)
            return rc;
        if (cur_chest)
            return TR_WG_ERR_UNIMPLEMENTED;
        rc = sets_at(type, tr_tile_sets_basic_dresser, &cur_dresser);
        if (rc != TR_WG_OK)
            return rc;
        if (cur_dresser)
            return TR_WG_ERR_UNIMPLEMENTED;
    }
    *ok = 1;
    return TR_WG_OK;
}

/* Chest.FindChest. Chest.cs 711-718. */
static int find_chest(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      int32_t *index)
{
    int32_t i;
    const tr_worldgen_buried_chest_workspace_t *ws = sim->chests;

    for (i = 0; i < TR_WG_CHEST_CAP; i++) {
        if (ws->chests[i].occupied && ws->chests[i].x == x
            && ws->chests[i].y == y) {
            *index = i;
            return TR_WG_OK;
        }
    }
    *index = -1;
    return TR_WG_OK;
}

static void write_framed(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                         int16_t fx, int16_t fy)
{
    size_t id = tr_tile_id(w, x, y);

    set_active(w, id, 1);
    set_slope(w, id, 0);
    set_half(w, id, 0);
    w->tile_type[id] = type;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}

/*
 * WorldGen.cs 13273-13280, 13309-13316, 13373-13380, 13415-13422: the
 * decompiled oracle indexes X with the 0..1 loop counter, not world X.
 */
static int fix_loop_index_support(tr_worldgen_sim_t *sim, int32_t loop_i,
                                  int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t yy = cs_add(y, 2);
    size_t id;
    int solid;
    int solid_top;
    int rc;

    rc = need_tile(w, loop_i, yy);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, loop_i, yy);
    if (!active_at(w, id)) {
        set_active(w, id, 1);
        rc = tile_solid_of(sim, (int32_t)w->tile_type[id], &solid);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_solid_top_of(sim, (int32_t)w->tile_type[id], &solid_top);
        if (rc != TR_WG_OK)
            return rc;
        if (!solid || solid_top)
            w->tile_type[id] = 0;
    }
    set_slope(w, id, 0);
    set_half(w, id, 0);
    return TR_WG_OK;
}

static int crimson_style(const tr_worldgen_sim_t *sim, uint16_t wall)
{
    if (sim->identity.drunk)
        return wall == (uint16_t)TR_WALL_CRIMSTONE ? 1 : 0;
    return sim->crimson ? 1 : 0;
}

int tr_worldgen_pass_100_tile_cleanup(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num64;
    int32_t x_hi;
    int32_t y_hi;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    x_hi = cs_sub(max_x, TR_P100_PAD);
    y_hi = cs_sub(max_y, TR_P100_PAD);

    /* WorldGen.cs 13134: for (int num64 = 40; num64 < Main.maxTilesX - 40) */
    for (num64 = TR_P100_PAD; num64 < x_hi; num64 = cs_add(num64, 1)) {
        int32_t num65;

        /* WorldGen.cs 13136: for (int num65 = 40; num65 < Main.maxTilesY - 40) */
        for (num65 = TR_P100_PAD; num65 < y_hi; num65 = cs_add(num65, 1)) {
            size_t id;
            int32_t type;
            int dies;
            int solid;
            int32_t roll;

            rc = need_tile(w, num64, num65);
            if (rc != TR_WG_OK)
                return rc;
            id = tr_tile_id(w, num64, num65);
            type = (int32_t)w->tile_type[id];

            /* WorldGen.cs 13137-13139: topSlope against a neighboring halfBrick. */
            if (active_at(w, id) && top_slope_at(w, id)) {
                int match = 0;

                if (left_slope_at(w, id)) {
                    int32_t xr = cs_add(num64, 1);

                    rc = need_tile(w, xr, num65);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (half_brick_at(w, tr_tile_id(w, xr, num65)))
                        match = 1;
                }
                if (!match && right_slope_at(w, id)) {
                    int32_t xl = cs_sub(num64, 1);

                    rc = need_tile(w, xl, num65);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (half_brick_at(w, tr_tile_id(w, xl, num65)))
                        match = 1;
                }
                if (match) {
                    set_slope(w, id, 0);
                    set_half(w, id, 1);
                }
            }

            /* WorldGen.cs 13142-13143: water-logged SlowlyDiesInWater KillTile. */
            if (active_at(w, id) && w->liquid[id].amount > 0) {
                rc = sets_at(type, tr_tile_sets_slowly_dies_in_water, &dies);
                if (rc != TR_WG_OK)
                    return rc;
                if (dies) {
                    rc = tr_worldgen_kill_tile_basic(sim, num64, num65);
                    if (rc < 0)
                        return rc;
                    id = tr_tile_id(w, num64, num65);
                    type = (int32_t)w->tile_type[id];
                }
            }

            /* WorldGen.cs 13145-13199: hanging water/lava/honey/sand drips. */
            if (!active_at(w, id) && w->liquid[id].amount == 0) {
                rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P100_EMPTY,
                                       &roll);
                if (rc != TR_WG_OK)
                    return rc;
                if (roll != 0) {
                    solid = tr_worldgen_solid_tile(sim, num64, cs_sub(num65, 1),
                                                   0);
                    if (solid < 0)
                        return TR_WG_ERR_INVAL;
                    if (solid) {
                        int32_t num66;
                        int32_t num67;
                        int32_t num69;

                        rc = next_range_or_throw(&sim->gen_rand, 15, 21,
                                                 SITE_P100_UP_LEN, &num66);
                        if (rc != TR_WG_OK)
                            return rc;
                        for (num67 = cs_sub(num65, 2);
                             num67 >= cs_sub(num65, num66);
                             num67 = cs_sub(num67, 1)) {
                            size_t uid;
                            int32_t max_value3;
                            int32_t chance;

                            rc = need_tile(w, num64, num67);
                            if (rc != TR_WG_OK)
                                return rc;
                            uid = tr_tile_id(w, num64, num67);
                            if (w->liquid[uid].amount >= 128
                                && !tile_shimmer(w, uid)) {
                                int32_t num68 = TR_TILE_WATER_DRIP;

                                if (tile_lava(w, uid))
                                    num68 = TR_TILE_LAVA_DRIP;
                                else if (tile_honey(w, uid))
                                    num68 = TR_TILE_HONEY_DRIP;
                                max_value3 = cs_sub(num65, num67);
                                rc = next_max_or_throw(&sim->gen_rand,
                                                       max_value3,
                                                       SITE_P100_UP_CHANCE,
                                                       &chance);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (chance <= 1) {
                                    if (w->wall_type[id] == (uint16_t)TR_WALL_HIVE)
                                        num68 = TR_TILE_HONEY_DRIP;
                                    w->tile_type[id] = (uint16_t)num68;
                                    w->state[id].frame_x = 0;
                                    w->state[id].frame_y = 0;
                                    set_active(w, id, 1);
                                    break;
                                }
                            }
                        }

                        if (!active_at(w, id)) {
                            rc = next_range_or_throw(&sim->gen_rand, 3, 11,
                                                     SITE_P100_DOWN_LEN,
                                                     &num66);
                            if (rc != TR_WG_OK)
                                return rc;
                            for (num69 = cs_add(num65, 1);
                                 num69 <= cs_add(num65, num66);
                                 num69 = cs_add(num69, 1)) {
                                size_t did;
                                int32_t num71;
                                int32_t chance;

                                rc = need_tile(w, num64, num69);
                                if (rc != TR_WG_OK)
                                    return rc;
                                did = tr_tile_id(w, num64, num69);
                                if (w->liquid[did].amount >= 200
                                    && !tile_shimmer(w, did)) {
                                    int32_t num70 = TR_TILE_WATER_DRIP;

                                    if (tile_lava(w, did))
                                        num70 = TR_TILE_LAVA_DRIP;
                                    else if (tile_honey(w, did))
                                        num70 = TR_TILE_HONEY_DRIP;
                                    num71 = cs_sub(num69, num65);
                                    rc = next_max_or_throw(&sim->gen_rand,
                                                           cs_mul(num71, 3),
                                                           SITE_P100_DOWN_CHANCE,
                                                           &chance);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (chance <= 1) {
                                        w->tile_type[id] = (uint16_t)num70;
                                        w->state[id].frame_x = 0;
                                        w->state[id].frame_y = 0;
                                        set_active(w, id, 1);
                                        break;
                                    }
                                }
                            }
                        }

                        if (!active_at(w, id)) {
                            rc = next_max_or_throw(&sim->gen_rand, 4,
                                                   SITE_P100_SAND, &roll);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (roll == 0) {
                                int32_t above_y = cs_sub(num65, 1);
                                size_t tid;
                                int32_t ttype;
                                int is_sandstone;
                                int is_hard;

                                rc = need_tile(w, num64, above_y);
                                if (rc != TR_WG_OK)
                                    return rc;
                                tid = tr_tile_id(w, num64, above_y);
                                ttype = (int32_t)w->tile_type[tid];
                                rc = sets_at(ttype,
                                             tr_tile_sets_conversion_sandstone,
                                             &is_sandstone);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = sets_at(ttype,
                                             tr_tile_sets_conversion_hardened_sand,
                                             &is_hard);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (is_sandstone || is_hard) {
                                    w->tile_type[id] = (uint16_t)TR_TILE_SAND_DRIP;
                                    w->state[id].frame_x = 0;
                                    w->state[id].frame_y = 0;
                                    set_active(w, id, 1);
                                }
                            }
                        }
                    }
                }
            }

            type = (int32_t)w->tile_type[id];

            /* WorldGen.cs 13202-13215: dart trap neighbor, then thin ice. */
            if (type == TR_TILE_DART_TRAP) {
                int32_t num72 = (int32_t)w->state[id].frame_y / 18;

                if (num72 <= 2 || num72 == 5) {
                    int32_t num73 = -1;
                    size_t nid;

                    if (w->state[id].frame_x >= 18)
                        num73 = 1;
                    rc = need_tile(w, cs_add(num64, num73), num65);
                    if (rc != TR_WG_OK)
                        return rc;
                    nid = tr_tile_id(w, cs_add(num64, num73), num65);
                    if (half_brick_at(w, nid) || slope_at(w, nid) != 0)
                        set_active(w, nid, 0);
                }
            } else if (type == TR_TILE_THIN_ICE) {
                int32_t below_y = cs_add(num65, 1);
                size_t bid;
                int can;

                rc = need_tile(w, num64, below_y);
                if (rc != TR_WG_OK)
                    return rc;
                bid = tr_tile_id(w, num64, below_y);
                if (w->liquid[bid].amount == 0) {
                    rc = can_kill_tile(sim, num64, num65, &can);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (can)
                        set_active(w, id, 0);
                }
            }

            /* WorldGen.cs 13217-13218: wall 13/14 clears liquid amount. */
            if (w->wall_type[id] == 13u || w->wall_type[id] == 14u)
                w->liquid[id].amount = 0;

            /* WorldGen.cs 13220-13246: shadow orb / crimson heart 2x2. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_SHADOW_ORB) {
                int32_t num74 = (int32_t)w->state[id].frame_x / 18;
                int32_t num75 = 0;
                int32_t num76 = num64;
                int32_t num77;
                int32_t num78 = 0;
                int32_t num79 = num65;
                int32_t num80;

                num75 += num74 / 2;
                num75 = crimson_style(sim, w->wall_type[id]);
                num74 %= 2;
                num76 = cs_sub(num76, num74);
                num77 = (int32_t)w->state[id].frame_y / 18;
                num78 += num77 / 2;
                num77 %= 2;
                num79 = cs_sub(num79, num77);
                for (num80 = 0; num80 < 2; num80 = cs_add(num80, 1)) {
                    int32_t num81;

                    for (num81 = 0; num81 < 2; num81 = cs_add(num81, 1)) {
                        int32_t num82 = cs_add(num76, num80);
                        int32_t num83 = cs_add(num79, num81);
                        int16_t fx;
                        int16_t fy;

                        rc = need_tile(w, num82, num83);
                        if (rc != TR_WG_OK)
                            return rc;
                        fx = (int16_t)(cs_add(cs_mul(num80, 18),
                                              cs_mul(36, num75)));
                        fy = (int16_t)(cs_add(cs_mul(num81, 18),
                                              cs_mul(36, num78)));
                        write_framed(w, num82, num83,
                                     (uint16_t)TR_TILE_SHADOW_ORB, fx, fy);
                    }
                }
            }

            /* WorldGen.cs 13248-13282: crystal heart 2x2 plus loop-index support. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_HEART) {
                int32_t num84 = (int32_t)w->state[id].frame_x / 18;
                int32_t num85 = 0;
                int32_t num86 = num64;
                int32_t num87;
                int32_t num88 = 0;
                int32_t num89 = num65;
                int32_t num90;

                num85 += num84 / 2;
                num84 %= 2;
                num86 = cs_sub(num86, num84);
                num87 = (int32_t)w->state[id].frame_y / 18;
                num88 += num87 / 2;
                num87 %= 2;
                num89 = cs_sub(num89, num87);
                for (num90 = 0; num90 < 2; num90 = cs_add(num90, 1)) {
                    int32_t num91;

                    for (num91 = 0; num91 < 2; num91 = cs_add(num91, 1)) {
                        int32_t num92 = cs_add(num86, num90);
                        int32_t num93 = cs_add(num89, num91);
                        int16_t fx;
                        int16_t fy;

                        rc = need_tile(w, num92, num93);
                        if (rc != TR_WG_OK)
                            return rc;
                        fx = (int16_t)(cs_add(cs_mul(num90, 18),
                                              cs_mul(36, num85)));
                        fy = (int16_t)(cs_add(cs_mul(num91, 18),
                                              cs_mul(36, num88)));
                        write_framed(w, num92, num93, (uint16_t)TR_TILE_HEART,
                                     fx, fy);
                    }
                    rc = fix_loop_index_support(sim, num90, num65);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            /* WorldGen.cs 13284-13318: amber heart 639, same 2x2 rewrite. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_AMBER_HEART) {
                int32_t num94 = (int32_t)w->state[id].frame_x / 18;
                int32_t num95 = 0;
                int32_t num96 = num64;
                int32_t num97;
                int32_t num98 = 0;
                int32_t num99 = num65;
                int32_t num100;

                num95 += num94 / 2;
                num94 %= 2;
                num96 = cs_sub(num96, num94);
                num97 = (int32_t)w->state[id].frame_y / 18;
                num98 += num97 / 2;
                num97 %= 2;
                num99 = cs_sub(num99, num97);
                for (num100 = 0; num100 < 2; num100 = cs_add(num100, 1)) {
                    int32_t num101;

                    for (num101 = 0; num101 < 2; num101 = cs_add(num101, 1)) {
                        int32_t num102 = cs_add(num96, num100);
                        int32_t num103 = cs_add(num99, num101);
                        int16_t fx;
                        int16_t fy;

                        rc = need_tile(w, num102, num103);
                        if (rc != TR_WG_OK)
                            return rc;
                        fx = (int16_t)(cs_add(cs_mul(num100, 18),
                                              cs_mul(36, num95)));
                        fy = (int16_t)(cs_add(cs_mul(num101, 18),
                                              cs_mul(36, num98)));
                        write_framed(w, num102, num103,
                                     (uint16_t)TR_TILE_AMBER_HEART, fx, fy);
                    }
                    rc = fix_loop_index_support(sim, num100, num65);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            /* WorldGen.cs 13320-13382: BasicChest 2x2 plus loot-style remap. */
            {
                int is_chest;

                rc = sets_at((int32_t)w->tile_type[id], tr_tile_sets_basic_chest,
                             &is_chest);
                if (rc != TR_WG_OK)
                    return rc;
                if (is_chest) {
                    int32_t num104 = (int32_t)w->state[id].frame_x / 18;
                    int32_t num105 = 0;
                    uint16_t type2 = 21;
                    int32_t num106 = num64;
                    int32_t num107 = cs_sub(num65,
                                            (int32_t)w->state[id].frame_y / 18);
                    int32_t num108;
                    int32_t num109;

                    if (w->tile_type[id] == 467u)
                        type2 = 467;
                    if (is_chest)
                        type2 = w->tile_type[id];
                    while (num104 >= 2) {
                        num105 = cs_add(num105, 1);
                        num104 = cs_sub(num104, 2);
                    }
                    num106 = cs_sub(num106, num104);
                    rc = find_chest(sim, num106, num107, &num108);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (num108 != -1) {
                        int32_t item0 = sim->chests->chests[num108].item[0].type;

                        switch (item0) {
                        case 1156:
                            num105 = 23;
                            break;
                        case 1571:
                            num105 = 24;
                            break;
                        case 1569:
                            num105 = 25;
                            break;
                        case 1260:
                            num105 = 26;
                            break;
                        case 1572:
                            num105 = 27;
                            break;
                        default:
                            break;
                        }
                    }
                    for (num109 = 0; num109 < 2; num109 = cs_add(num109, 1)) {
                        int32_t num110;

                        for (num110 = 0; num110 < 2; num110 = cs_add(num110, 1)) {
                            int32_t num111 = cs_add(num106, num109);
                            int32_t num112 = cs_add(num107, num110);
                            int16_t fx;
                            int16_t fy;

                            rc = need_tile(w, num111, num112);
                            if (rc != TR_WG_OK)
                                return rc;
                            fx = (int16_t)(cs_add(cs_mul(num109, 18),
                                                  cs_mul(36, num105)));
                            fy = (int16_t)cs_mul(num110, 18);
                            write_framed(w, num111, num112, type2, fx, fy);
                        }
                        rc = fix_loop_index_support(sim, num109, num65);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }

            /* WorldGen.cs 13384-13424: pot 28 2x2 plus loop-index support. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_POT) {
                int32_t num113 = (int32_t)w->state[id].frame_x / 18;
                int32_t num114 = 0;
                int32_t num115 = num64;
                int32_t num116;
                int32_t num117 = 0;
                int32_t num118 = num65;
                int32_t num119;

                while (num113 >= 2) {
                    num114 = cs_add(num114, 1);
                    num113 = cs_sub(num113, 2);
                }
                num115 = cs_sub(num115, num113);
                num116 = (int32_t)w->state[id].frame_y / 18;
                while (num116 >= 2) {
                    num117 = cs_add(num117, 1);
                    num116 = cs_sub(num116, 2);
                }
                num118 = cs_sub(num118, num116);
                for (num119 = 0; num119 < 2; num119 = cs_add(num119, 1)) {
                    int32_t num120;

                    for (num120 = 0; num120 < 2; num120 = cs_add(num120, 1)) {
                        int32_t num121 = cs_add(num115, num119);
                        int32_t num122 = cs_add(num118, num120);
                        int16_t fx;
                        int16_t fy;

                        rc = need_tile(w, num121, num122);
                        if (rc != TR_WG_OK)
                            return rc;
                        fx = (int16_t)(cs_add(cs_mul(num119, 18),
                                              cs_mul(36, num114)));
                        fy = (int16_t)(cs_add(cs_mul(num120, 18),
                                              cs_mul(36, num117)));
                        write_framed(w, num121, num122, (uint16_t)TR_TILE_POT,
                                     fx, fy);
                    }
                    rc = fix_loop_index_support(sim, num119, num65);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            /* WorldGen.cs 13426-13478: demon/crimson altar 3x2 plus supports. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_P100_ALTAR) {
                int32_t num123 = (int32_t)w->state[id].frame_x / 18;
                int32_t num124 = 0;
                int32_t num125 = num64;
                int32_t num126 = cs_sub(num65,
                                        (int32_t)w->state[id].frame_y / 18);
                int32_t num127;
                int32_t num131;

                while (num123 >= 3) {
                    num124 = cs_add(num124, 1);
                    num123 = cs_sub(num123, 3);
                }
                num125 = cs_sub(num125, num123);
                num124 = crimson_style(sim, w->wall_type[id]);
                for (num127 = 0; num127 < 3; num127 = cs_add(num127, 1)) {
                    int32_t num128;
                    int32_t fx;
                    int32_t fy;
                    int32_t support_x;
                    int32_t support_y;
                    size_t sid;
                    int32_t stype;
                    int solid_s;
                    int solid_top_s;
                    int is_plat;
                    int is_boulder;
                    int32_t pot_y;
                    size_t pid;

                    for (num128 = 0; num128 < 2; num128 = cs_add(num128, 1)) {
                        int32_t num129 = cs_add(num125, num127);
                        int32_t num130 = cs_add(num126, num128);

                        rc = need_tile(w, num129, num130);
                        if (rc != TR_WG_OK)
                            return rc;
                        fx = cs_add(cs_mul(num127, 18), cs_mul(54, num124));
                        fy = cs_mul(num128, 18);
                        write_framed(w, num129, num130,
                                     (uint16_t)TR_TILE_P100_ALTAR,
                                     (int16_t)fx, (int16_t)fy);
                    }

                    support_x = cs_add(num125, num127);
                    support_y = cs_add(num126, 2);
                    rc = need_tile(w, support_x, support_y);
                    if (rc != TR_WG_OK)
                        return rc;
                    sid = tr_tile_id(w, support_x, support_y);
                    stype = (int32_t)w->tile_type[sid];
                    rc = tile_solid_of(sim, stype, &solid_s);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_solid_top_of(sim, stype, &solid_top_s);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, sid) || !solid_s || solid_top_s) {
                        set_active(w, sid, 1);
                        rc = sets_at(stype, tr_tile_sets_platforms, &is_plat);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!is_plat) {
                            if (stype == TR_TILE_ROLLING_CACTUS) {
                                w->tile_type[sid] =
                                    (uint16_t)TR_TILE_P100_HARDENED_SAND;
                            } else {
                                rc = sets_at(stype, tr_tile_sets_boulders,
                                             &is_boulder);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = tile_solid_of(sim,
                                                   (int32_t)w->tile_type[sid],
                                                   &solid_s);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = tile_solid_top_of(sim,
                                                       (int32_t)w->tile_type[sid],
                                                       &solid_top_s);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (is_boulder || !solid_s || solid_top_s)
                                    w->tile_type[sid] = 0;
                            }
                        }
                    }
                    set_slope(w, sid, 0);
                    set_half(w, sid, 0);

                    pot_y = cs_add(num126, 3);
                    rc = need_tile(w, support_x, pot_y);
                    if (rc != TR_WG_OK)
                        return rc;
                    pid = tr_tile_id(w, support_x, pot_y);
                    if (w->tile_type[pid] == (uint16_t)TR_TILE_POT
                        && ((int32_t)w->state[pid].frame_y % 36) >= 18) {
                        w->tile_type[pid] = 0;
                        set_active(w, pid, 0);
                    }
                }

                for (num131 = 0; num131 < 3; num131 = cs_add(num131, 1)) {
                    int32_t ly = cs_add(num126, num131);
                    int32_t left_x = cs_sub(num125, 1);
                    int32_t right_x = cs_add(num125, 3);
                    size_t lid;
                    size_t rid;

                    rc = need_tile(w, left_x, ly);
                    if (rc != TR_WG_OK)
                        return rc;
                    lid = tr_tile_id(w, left_x, ly);
                    if ((w->tile_type[lid] == (uint16_t)TR_TILE_POT
                         || w->tile_type[lid] == (uint16_t)TR_TILE_HEART
                         || w->tile_type[lid] == (uint16_t)TR_TILE_AMBER_HEART)
                        && ((int32_t)w->state[lid].frame_x % 36) < 18) {
                        w->tile_type[lid] = 0;
                        set_active(w, lid, 0);
                    }

                    rc = need_tile(w, right_x, ly);
                    if (rc != TR_WG_OK)
                        return rc;
                    rid = tr_tile_id(w, right_x, ly);
                    /* WorldGen.cs 13474: third type check reads num125-1. */
                    if ((w->tile_type[rid] == (uint16_t)TR_TILE_POT
                         || w->tile_type[rid] == (uint16_t)TR_TILE_HEART
                         || w->tile_type[lid] == (uint16_t)TR_TILE_AMBER_HEART)
                        && ((int32_t)w->state[rid].frame_x % 36) >= 18) {
                        w->tile_type[rid] = 0;
                        set_active(w, rid, 0);
                    }
                }
            }

            /* WorldGen.cs 13481-13482: lihzahrd altar over wooden spike. */
            if (w->tile_type[id] == (uint16_t)TR_TILE_P100_LIHZAHRD_ALTAR) {
                int32_t below_y = cs_add(num65, 1);
                size_t bid;

                rc = need_tile(w, num64, below_y);
                if (rc != TR_WG_OK)
                    return rc;
                bid = tr_tile_id(w, num64, below_y);
                if (w->tile_type[bid] == (uint16_t)TR_TILE_WOODEN_SPIKE)
                    w->tile_type[bid] = (uint16_t)TR_TILE_LIHZAHRD_BRICK;
            }

            /* WorldGen.cs 13484-13485: lihzahrd wall clears liquid. */
            if (w->wall_type[id] == 87u)
                w->liquid[id].amount = 0;
        }
    }

    return TR_WG_OK;
}
