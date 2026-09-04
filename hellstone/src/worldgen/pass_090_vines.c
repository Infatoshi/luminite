/* Registered pass 90: WorldGen "Vines" lambda, WorldGen.cs 12396-12592.
 * Helpers: GrowMoreVines 30982-31009, CountNearBlocksTypes 51405-51437,
 * Tile.CopyPaintAndCoating Tile.cs 739-744, KillTile 46207. */

#include "terraria/worldgen_pass_090_vines.h"

#include <stdint.h>

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"

enum {
    TR_TILE_GRASS = 2,
    TR_TILE_CORRUPT_GRASS = 23,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_MUSHROOM_GRASS = 70,
    TR_TILE_HAY = 192,
    TR_TILE_CRIMSON_GRASS = 199,
    TR_TILE_BEE_HIVE = 444,
    TR_TILE_ASH_GRASS = 633,
    TR_TILE_VINE = 52,
    TR_TILE_JUNGLE_VINE = 62,
    TR_TILE_CRIMSON_VINE = 205,
    TR_TILE_FLOWER_VINE = 382,
    TR_TILE_MUSHROOM_VINE = 528,
    TR_TILE_CORRUPT_VINE = 636,
    TR_TILE_ASH_VINE = 638,
    TR_P90_X_PAD = 5,
    TR_P90_Y_PAD = 5,
    SITE_P90_HAY = 9000,
    SITE_P90_GRASS_LEN_CHANCE = 9001,
    SITE_P90_GRASS_LEN = 9002,
    SITE_P90_HIVE = 9003,
    SITE_P90_JUNGLE_LEN_CHANCE = 9004,
    SITE_P90_JUNGLE_LEN = 9005,
    SITE_P90_MUSH_PRE = 9006,
    SITE_P90_MUSH_LEN_CHANCE = 9007,
    SITE_P90_MUSH_LEN = 9008,
    SITE_P90_CORRUPT_LEN_CHANCE = 9009,
    SITE_P90_CORRUPT_LEN = 9010,
    SITE_P90_CRIMSON_LEN_CHANCE = 9011,
    SITE_P90_CRIMSON_LEN = 9012,
    SITE_P90_ASH_LEN_CHANCE = 9013,
    SITE_P90_ASH_LEN = 9014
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

/* Utils.Clamp<int>: compare to max first, then min. */
static int32_t cs_clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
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
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 12403-12404 remixWorldGen changes the grass-vine Y limit
     * and 12424 draws an extra Next(5). WorldGen.cs 12444 notTheBees hive. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

/* Tile.bottomSlope: slope() is 3 or 4. Tile.cs 355-361. */
static int bottom_slope(const tr_world_t *w, size_t id)
{
    uint32_t sl;

    sl = (w->state[id].bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT;
    return sl == 3u || sl == 4u;
}

static int living_wood_wall(uint16_t wall)
{
    return wall == 68u || wall == 65u || wall == 66u || wall == 63u;
}

/* Tile.CopyPaintAndCoating. Tile.cs 739-744. */
static void copy_paint_and_coating(tr_world_t *w, size_t dst, size_t src)
{
    uint32_t db = w->state[dst].bits;
    uint32_t sb = w->state[src].bits;

    db = (db & ~TR_STATE_TILE_COLOR_MASK) | (sb & TR_STATE_TILE_COLOR_MASK);
    w->state[dst].bits = db;
    w->visibility[dst] = (uint8_t)((w->visibility[dst]
        & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT))
        | (w->visibility[src]
           & (uint8_t)(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT)));
}

static void bind_hit_query(tr_collision_query_t *cq, const tr_worldgen_sim_t *sim)
{
    tr_collision_query_init(cq, sim->world);
    cq->max_tiles_x = sim->identity.max_tiles_x;
    cq->max_tiles_y = sim->identity.max_tiles_y;
    cq->tile_solid = sim->tile_solid;
    cq->tile_solid_len = sim->tile_solid_len;
    cq->tile_solid_top = sim->tile_solid_top;
    cq->tile_solid_top_len = sim->tile_solid_top_len;
}

/* WorldGen.cs 30982-31009 GrowMoreVines. 1 allow, 0 deny, negative error. */
static int more_vines(tr_worldgen_sim_t *sim, tr_collision_query_t *hit_q,
                      int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t num = 4;
    int32_t num2 = 6;
    int32_t num3 = 10;
    int32_t num4 = 60;
    int32_t num5 = 0;
    int32_t i;
    int32_t j;
    size_t id0;

    if (!tr_worldgen_in_world_sim(sim, x, y, 30))
        return 0;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id0 = tr_tile_id(w, x, y);
    if (w->tile_type[id0] == (uint16_t)TR_TILE_MUSHROOM_VINE)
        num4 /= 5;

    for (i = cs_sub(x, num); i <= cs_add(x, num); i = cs_add(i, 1)) {
        for (j = cs_sub(y, num2); j <= cs_add(y, num3); j = cs_add(j, 1)) {
            size_t id;
            int32_t t;

            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            t = (int32_t)w->tile_type[id];
            if (t < 0 || t >= TR_TILE_SETS_COUNT)
                return TR_WG_ERR_UNIMPLEMENTED;
            if (!tr_tile_sets_is_vine(t))
                continue;
            num5 = cs_add(num5, 1);
            if (j > y) {
                int hit;

                hit = tr_collision_can_hit_line(hit_q,
                    (float)cs_mul(x, 16), (float)cs_mul(y, 16), 1, 1,
                    (float)cs_mul(i, 16), (float)cs_mul(j, 16), 1, 1);
                if (hit) {
                    int32_t dy = cs_sub(j, y);

                    if (w->tile_type[id] != (uint16_t)TR_TILE_MUSHROOM_VINE)
                        num5 = cs_add(num5, cs_mul(dy, 2));
                    else
                        num5 = cs_add(num5, cs_mul(dy, 20));
                }
            }
            if (num5 > num4)
                return 0;
        }
    }
    return 1;
}

/* WorldGen.cs 51405-51437 CountNearBlocksTypes with one type. */
static int near_blocks(const tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                       int32_t radius, int32_t cap, int32_t tiletype)
{
    const tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t value = cs_sub(i, radius);
    int32_t value2 = cs_add(i, radius);
    int32_t value3 = cs_sub(j, radius);
    int32_t value4 = cs_add(j, radius);
    int32_t num;
    int32_t num2 = 0;
    int32_t k;
    int32_t l;

    num = cs_clamp_i32(value, 0, cs_sub(max_x, 1));
    value2 = cs_clamp_i32(value2, 0, cs_sub(max_x, 1));
    value3 = cs_clamp_i32(value3, 0, cs_sub(max_y, 1));
    value4 = cs_clamp_i32(value4, 0, cs_sub(max_y, 1));
    for (k = num; k <= value2; k = cs_add(k, 1)) {
        for (l = value3; l <= value4; l = cs_add(l, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, k, l))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id))
                continue;
            if ((int32_t)w->tile_type[id] != tiletype)
                continue;
            num2 = cs_add(num2, 1);
            if (cap <= 0 || num2 < cap)
                continue;
            return num2;
        }
    }
    return num2;
}

static int hive_cell_ok(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int *ok)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t t;
    int32_t wall;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    t = (int32_t)w->tile_type[id];
    wall = (int32_t)w->wall_type[id];
    if (active_at(w, id)) {
        if (t < 0 || t >= TR_TILE_SETS_COUNT)
            return TR_WG_ERR_UNIMPLEMENTED;
        if (!tr_tile_sets_main_tile_cut(t) || t == TR_TILE_BEE_HIVE) {
            *ok = 0;
            return TR_WG_OK;
        }
    }
    if (w->liquid[id].amount > 0)
        *ok = 0;
    else {
        if (wall < 0 || wall >= TR_WALL_SETS_COUNT)
            return TR_WG_ERR_UNIMPLEMENTED;
        if (tr_wall_sets_main_wall_house(wall))
            *ok = 0;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 12486-12524 jungle 2x2 hive (type 444). 1 placed, 0 skipped. */
static int try_bee_hive(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int flag6 = 1;
    int32_t num244;
    int32_t num245;
    int32_t num246;
    int32_t num247;
    int32_t near;
    int rc;

    for (num244 = x; num244 < cs_add(x, 2); num244 = cs_add(num244, 1)) {
        for (num245 = cs_add(y, 1); num245 < cs_add(y, 3);
             num245 = cs_add(num245, 1)) {
            rc = hive_cell_ok(sim, num244, num245, &flag6);
            if (rc != TR_WG_OK)
                return rc;
            if (!flag6)
                break;
        }
        if (!flag6)
            break;
    }

    if (flag6) {
        near = near_blocks(sim, x, y, 20, 1, TR_TILE_BEE_HIVE);
        if (near < 0)
            return near;
        if (near > 0)
            flag6 = 0;
    }

    if (!flag6)
        return 0;

    for (num246 = x; num246 < cs_add(x, 2); num246 = cs_add(num246, 1)) {
        for (num247 = cs_add(y, 1); num247 < cs_add(y, 3);
             num247 = cs_add(num247, 1)) {
            rc = tr_worldgen_kill_tile_basic(sim, num246, num247);
            if (rc < 0)
                return rc;
        }
    }

    for (num246 = x; num246 < cs_add(x, 2); num246 = cs_add(num246, 1)) {
        for (num247 = cs_add(y, 1); num247 < cs_add(y, 3);
             num247 = cs_add(num247, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, num246, num247))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num246, num247);
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)TR_TILE_BEE_HIVE;
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(cs_sub(num246, x), 18));
            w->state[id].frame_y = tr_i32_to_i16(
                cs_mul(cs_sub(cs_sub(num247, y), 1), 18));
        }
    }
    return 1;
}

static int hang_vine(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int copy_paint)
{
    size_t id;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = type;
    if (copy_paint) {
        size_t src;

        if (!tr_worldgen_tile_in_array(w, x, cs_sub(y, 1)))
            return TR_WG_ERR_RANGE;
        src = tr_tile_id(w, x, cs_sub(y, 1));
        copy_paint_and_coating(w, id, src);
    }
    return TR_WG_OK;
}

static int roll_len(tr_worldgen_sim_t *sim, uint32_t chance_site,
                    uint32_t len_site, int32_t *num234)
{
    if (tr_rng_next_max(&sim->gen_rand, 5, chance_site) < 3)
        *num234 = tr_rng_next_range(&sim->gen_rand, 1, 10, len_site);
    return TR_WG_OK;
}

int tr_worldgen_pass_090_vines(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    tr_collision_query_t hit_q;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t surface;
    int32_t num233;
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

    rc = conv_i32(sim->main_world_surface, &surface);
    if (rc != TR_WG_OK)
        return rc;

    tr_wg_rng_scope("Vines");

    x_hi = cs_sub(max_x, TR_P90_X_PAD);
    y_hi = cs_sub(max_y, TR_P90_Y_PAD);
    bind_hit_query(&hit_q, sim);

    /* WorldGen.cs 12398: for (num233 = 5; num233 < Main.maxTilesX - 5). */
    for (num233 = TR_P90_X_PAD; num233 < x_hi; num233 = cs_add(num233, 1)) {
        int32_t num234 = 0;
        uint16_t type3 = (uint16_t)TR_TILE_VINE;
        int32_t num235 = surface;
        int32_t num236;
        int32_t num237;
        int32_t num250;
        int32_t num251;
        int32_t num252;
        int32_t num253;

        /* WorldGen.cs 12406-12430 grass / hay vines (types 52 / 382). */
        for (num236 = 0; num236 < num235; num236 = cs_add(num236, 1)) {
            size_t id;
            int host;

            if (!tr_worldgen_tile_in_array(w, num233, num236))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num236);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num236, type3, 1);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num236);
            } else {
                num234 = 0;
            }

            host = 0;
            if (active_at(w, id) && !bottom_slope(w, id)) {
                if (w->tile_type[id] == (uint16_t)TR_TILE_GRASS)
                    host = 1;
                else if (w->tile_type[id] == (uint16_t)TR_TILE_HAY
                         && tr_rng_next_max(&sim->gen_rand, 4, SITE_P90_HAY)
                            == 0)
                    host = 1;
            }
            if (host) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num236);
                if (allow < 0)
                    return allow;
                if (allow) {
                    size_t id_down;

                    type3 = (uint16_t)TR_TILE_VINE;
                    if (living_wood_wall(w->wall_type[id]))
                        type3 = (uint16_t)TR_TILE_FLOWER_VINE;
                    else {
                        if (!tr_worldgen_tile_in_array(w, num233,
                                                       cs_add(num236, 1)))
                            return TR_WG_ERR_RANGE;
                        id_down = tr_tile_id(w, num233, cs_add(num236, 1));
                        if (living_wood_wall(w->wall_type[id_down]))
                            type3 = (uint16_t)TR_TILE_FLOWER_VINE;
                    }
                    rc = roll_len(sim, SITE_P90_GRASS_LEN_CHANCE,
                                  SITE_P90_GRASS_LEN, &num234);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        /* WorldGen.cs 12432-12530 jungle vines (type 62) and hive 444. */
        num234 = 0;
        for (num237 = TR_P90_Y_PAD; num237 < y_hi; num237 = cs_add(num237, 1)) {
            size_t id;
            int placed_hive = 0;

            if (!tr_worldgen_tile_in_array(w, num233, num237))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num237);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num237,
                               (uint16_t)TR_TILE_JUNGLE_VINE, 0);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num237);
            } else {
                num234 = 0;
            }

            if (active_at(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_GRASS
                && !bottom_slope(w, id)) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num237);
                if (allow < 0)
                    return allow;
                if (allow) {
                    /* notTheBees hive path is fail-closed above. */
                    if (num233 < cs_sub(max_x, 1)
                        && num237 < cs_sub(max_y, 2)) {
                        size_t id_r;

                        if (!tr_worldgen_tile_in_array(w, cs_add(num233, 1),
                                                       num237))
                            return TR_WG_ERR_RANGE;
                        id_r = tr_tile_id(w, cs_add(num233, 1), num237);
                        if (active_at(w, id_r)
                            && w->tile_type[id_r]
                               == (uint16_t)TR_TILE_JUNGLE_GRASS
                            && !bottom_slope(w, id_r)
                            && tr_rng_next_max(&sim->gen_rand, 40,
                                               SITE_P90_HIVE) == 0) {
                            rc = try_bee_hive(sim, num233, num237);
                            if (rc < 0)
                                return rc;
                            if (rc == 1)
                                placed_hive = 1;
                        }
                    }
                    if (!placed_hive) {
                        rc = roll_len(sim, SITE_P90_JUNGLE_LEN_CHANCE,
                                      SITE_P90_JUNGLE_LEN, &num234);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        }

        /* WorldGen.cs 12532-12545 mushroom vines (type 528). */
        num234 = 0;
        for (num250 = 0; num250 < max_y; num250 = cs_add(num250, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, num233, num250))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num250);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num250,
                               (uint16_t)TR_TILE_MUSHROOM_VINE, 0);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num250);
            } else {
                num234 = 0;
            }

            if (active_at(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_MUSHROOM_GRASS
                && tr_rng_next_max(&sim->gen_rand, 5, SITE_P90_MUSH_PRE) == 0
                && !bottom_slope(w, id)) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num250);
                if (allow < 0)
                    return allow;
                if (allow) {
                    rc = roll_len(sim, SITE_P90_MUSH_LEN_CHANCE,
                                  SITE_P90_MUSH_LEN, &num234);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        /* WorldGen.cs 12547-12560 corrupt vines (type 636). */
        num234 = 0;
        for (num251 = 0; num251 < max_y; num251 = cs_add(num251, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, num233, num251))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num251);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num251,
                               (uint16_t)TR_TILE_CORRUPT_VINE, 0);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num251);
            } else {
                num234 = 0;
            }

            if (active_at(w, id) && !bottom_slope(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_CORRUPT_GRASS) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num251);
                if (allow < 0)
                    return allow;
                if (allow) {
                    rc = roll_len(sim, SITE_P90_CORRUPT_LEN_CHANCE,
                                  SITE_P90_CORRUPT_LEN, &num234);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        /* WorldGen.cs 12562-12575 crimson vines (type 205). */
        num234 = 0;
        for (num252 = 0; num252 < max_y; num252 = cs_add(num252, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, num233, num252))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num252);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num252,
                               (uint16_t)TR_TILE_CRIMSON_VINE, 0);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num252);
            } else {
                num234 = 0;
            }

            if (active_at(w, id) && !bottom_slope(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_CRIMSON_GRASS) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num252);
                if (allow < 0)
                    return allow;
                if (allow) {
                    rc = roll_len(sim, SITE_P90_CRIMSON_LEN_CHANCE,
                                  SITE_P90_CRIMSON_LEN, &num234);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        /* WorldGen.cs 12577-12590 ash-grass vines (type 638). */
        num234 = 0;
        for (num253 = 0; num253 < max_y; num253 = cs_add(num253, 1)) {
            size_t id;

            if (!tr_worldgen_tile_in_array(w, num233, num253))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num233, num253);
            if (num234 > 0 && !active_at(w, id)) {
                rc = hang_vine(w, num233, num253, (uint16_t)TR_TILE_ASH_VINE,
                               0);
                if (rc != TR_WG_OK)
                    return rc;
                num234 = cs_sub(num234, 1);
                id = tr_tile_id(w, num233, num253);
            } else {
                num234 = 0;
            }

            if (active_at(w, id) && !bottom_slope(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_ASH_GRASS) {
                int allow;

                allow = more_vines(sim, &hit_q, num233, num253);
                if (allow < 0)
                    return allow;
                if (allow) {
                    rc = roll_len(sim, SITE_P90_ASH_LEN_CHANCE,
                                  SITE_P90_ASH_LEN, &num234);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    return TR_WG_OK;
}
