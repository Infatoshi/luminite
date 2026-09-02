#include "terraria/worldgen_shimmer_biome.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P39_TILE_STONE = 1,
    TR_P39_TILE_EBONSTONE = 25,
    TR_P39_TILE_CRIMSTONE = 203,
    TR_P39_TILE_SAPLING = 590,
    TR_P39_GEM_TOPAZ = 583,
    TR_P39_GEM_AMETHYST = 584,
    TR_P39_GEM_SAPPHIRE = 585,
    TR_P39_GEM_EMERALD = 586,
    TR_P39_GEM_RUBY = 587,
    TR_P39_GEM_DIAMOND = 588,
    TR_P39_GEM_AMBER = 589,
    TR_P39_LIQUID_SURFACE = 127,
    TR_P39_LIQUID_FULL = 255,
    TR_P39_TREE_HMIN = 7,
    TR_P39_TREE_HMAX = 12,
    TR_P39_TREE_PAD = 4,
    TR_P39_TREE_TRIES = 500,
    TR_P39_TREE_SPAN = 70,
    TR_P39_INWORLD_FLUFF = 50,
    TR_P39_OPEN_LIMIT = 100,
    TR_P39_OPEN_EDGE = 50,
    SITE_SMB_SHAPE = 3910,
    SITE_SMB_JITTER = 3911,
    SITE_SMB_RAD = 3912,
    SITE_SMB_OPEN = 3913,
    SITE_SMB_YVAR = 3914,
    SITE_SMB_DIST = 3915,
    SITE_SMB_PAD = 3916,
    SITE_SMB_PILLAR = 3917,
    SITE_SMB_TIGHT = 3918,
    SITE_SMB_OPENING = 3919,
    SITE_SMB_TREE = 3920,
    SITE_GROW = 3921
};

#define TR_STATE_WALL_COLOR_MASK UINT32_C(0x00001f00)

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

static int require_sim(const tr_worldgen_sim_t *sim)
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int abs_i32(int32_t v, int32_t *out)
{
    if (v == (int32_t)0x80000000)
        return TR_WG_ERR_RANGE;
    *out = v < 0 ? (int32_t)(-(uint32_t)v) : v;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_color(tr_world_t *w, size_t id, uint8_t color)
{
    uint32_t packed;

    packed = ((uint32_t)color & 0x1fu) << TR_STATE_TILE_COLOR_SHIFT;
    w->state[id].bits = (w->state[id].bits & ~TR_STATE_TILE_COLOR_MASK) | packed;
}

static void set_wall_color(tr_world_t *w, size_t id, uint8_t color)
{
    uint32_t packed;

    packed = ((uint32_t)color & 0x1fu) << 8;
    w->state[id].bits = (w->state[id].bits & ~TR_STATE_WALL_COLOR_MASK) | packed;
}

static void set_liquid_amount(tr_world_t *w, size_t id, uint8_t amount)
{
    w->liquid[id].amount = amount;
}

static void set_shimmer(tr_world_t *w, size_t id, int on)
{
    uint8_t rest;

    rest = (uint8_t)(w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    if (on)
        w->liquid[id].flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_SHIMMER);
    else
        w->liquid[id].flags = rest;
}

static void apply_triple(tr_world_t *w, size_t id, int32_t n, int16_t x0,
                         int16_t y0, int16_t x1, int16_t y1, int16_t x2,
                         int16_t y2)
{
    if (n == 0) {
        w->state[id].frame_x = x0;
        w->state[id].frame_y = y0;
    }
    if (n == 1) {
        w->state[id].frame_x = x1;
        w->state[id].frame_y = y1;
    }
    if (n == 2) {
        w->state[id].frame_x = x2;
        w->state[id].frame_y = y2;
    }
}

static int gem_tree_ground(int32_t type)
{
    if (type < 0)
        return 0;
    if (tr_tile_sets_conversion_stone(type) || tr_tile_sets_conversion_moss(type))
        return 1;
    return 0;
}

static int is_gem_tree(int32_t type)
{
    return type >= TR_P39_GEM_TOPAZ && type <= TR_P39_GEM_AMBER;
}

static int tile_frame_one(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

static int check_tree_with_settings(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    int32_t live_x;
    int32_t live_y;
    int32_t fn;
    int flag;
    int flag2;
    int flag3;
    int rc;

    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    if (tr_worldgen_tile_in_array(w, cs_sub(x, 1), y)
        && active_at(w, tr_tile_id(w, cs_sub(x, 1), y)))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), y)];
    if (tr_worldgen_tile_in_array(w, cs_add(x, 1), y)
        && active_at(w, tr_tile_id(w, cs_add(x, 1), y)))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), y)];
    if (tr_worldgen_tile_in_array(w, x, cs_sub(y, 1))
        && active_at(w, tr_tile_id(w, x, cs_sub(y, 1))))
        num = (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))];
    if (tr_worldgen_tile_in_array(w, x, cs_add(y, 1))
        && active_at(w, tr_tile_id(w, x, cs_add(y, 1))))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))];
    flag = gem_tree_ground(num4);
    flag2 = num3 == type;
    flag3 = num2 == type;
    fn = frame_number_at(w, id);
    if (!flag && num4 != type
        && ((frame_x == 0 && frame_y <= 130) || (frame_x == 22 && frame_y <= 130)
            || (frame_x == 44 && frame_y <= 130))) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
            return rc;
    }
    live_x = (int32_t)w->state[id].frame_x;
    live_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (live_x >= 22 && live_x <= 44 && live_y >= 132 && live_y <= 176) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
                return rc;
        } else if (!((live_x == 22 && flag3) || (live_x == 44 && flag2))) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
                return rc;
        }
    } else if ((live_x == 88 && live_y >= 0 && live_y <= 44)
               || (live_x == 66 && live_y >= 66 && live_y <= 130)
               || (live_x == 110 && live_y >= 66 && live_y <= 110)
               || (live_x == 132 && live_y >= 0 && live_y <= 176)) {
        if (flag3 && flag2)
            apply_triple(w, id, fn, 110, 66, 110, 88, 110, 110);
        else if (flag3)
            apply_triple(w, id, fn, 88, 0, 88, 22, 88, 44);
        else if (flag2)
            apply_triple(w, id, fn, 66, 66, 66, 88, 66, 110);
        else
            apply_triple(w, id, fn, 0, 0, 0, 22, 0, 44);
    }
    live_x = (int32_t)w->state[id].frame_x;
    live_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (live_y >= 132 && live_y <= 176
        && (live_x == 0 || live_x == 66 || live_x == 88)) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
                return rc;
        }
        if (!flag3 && !flag2)
            apply_triple(w, id, fn, 0, 0, 0, 22, 0, 44);
        else if (!flag3)
            apply_triple(w, id, fn, 0, 132, 0, 154, 0, 176);
        else if (!flag2)
            apply_triple(w, id, fn, 66, 132, 66, 154, 66, 176);
        else
            apply_triple(w, id, fn, 88, 132, 88, 154, 88, 176);
    }
    live_x = (int32_t)w->state[id].frame_x;
    live_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if ((live_x == 66
         && (live_y == 0 || live_y == 22 || live_y == 44))
        || (live_x == 44
            && (live_y == 198 || live_y == 220 || live_y == 242))) {
        if (!flag2) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
                return rc;
        }
    } else if ((live_x == 88
                && (live_y == 66 || live_y == 88 || live_y == 110))
               || (live_x == 66
                   && (live_y == 198 || live_y == 220 || live_y == 242))) {
        if (!flag3) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
                return rc;
        }
    } else if (num4 == -1) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc != TR_WG_OK && rc != TR_WG_CS_EXCEPTION)
            return rc;
    } else if (num != type && live_y < 198
               && ((live_x != 22 && live_x != 44) || live_y < 132)) {
        if (flag3 || flag2) {
            if (num4 == type) {
                if (flag3 && flag2)
                    apply_triple(w, id, fn, 132, 132, 132, 154, 132, 176);
                else if (flag3)
                    apply_triple(w, id, fn, 132, 0, 132, 22, 132, 44);
                else if (flag2)
                    apply_triple(w, id, fn, 132, 66, 132, 88, 132, 110);
            } else if (flag3 && flag2) {
                apply_triple(w, id, fn, 154, 132, 154, 154, 154, 176);
            } else if (flag3) {
                apply_triple(w, id, fn, 154, 0, 154, 22, 154, 44);
            } else if (flag2) {
                apply_triple(w, id, fn, 154, 66, 154, 88, 154, 110);
            }
        } else {
            apply_triple(w, id, fn, 110, 0, 110, 22, 110, 44);
        }
    }
    if ((int32_t)w->state[id].frame_x != frame_x
        && (int32_t)w->state[id].frame_y != frame_y && frame_x >= 0
        && frame_y >= 0) {
        rc = tile_frame_one(sim, cs_sub(x, 1), y);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_frame_one(sim, cs_add(x, 1), y);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_frame_one(sim, x, cs_sub(y, 1));
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_frame_one(sim, x, cs_add(y, 1));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int tile_frame_one(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int32_t type;
    int rc;

    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    if (active_at(w, id) && is_gem_tree(type))
        return check_tree_with_settings(sim, x, y);
    rc = tr_worldgen_tile_frame(sim, x, y, 0);
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG_OK;
    return rc;
}

static int try_growing_tree_by_type(tr_worldgen_sim_t *sim, int32_t tree_type,
                                    int32_t x, int32_t y)
{
    int grew = 0;

    /* WorldGen.TryGrowingTreeByType 18547-18587 via grow_tree owner. */
    return tr_worldgen_try_growing_tree_by_type(sim, tree_type, x, y, &grew);
}

static int dist_int(tr_worldgen_sim_t *sim, int32_t adx, double yterm,
                    uint32_t site, int32_t *out)
{
    double ax;
    double ay;
    int32_t adx_abs;
    int rc;

    rc = abs_i32(adx, &adx_abs);
    if (rc != TR_WG_OK)
        return rc;
    ax = (double)adx_abs
        * (1.0 + tr_rng_next_double(&sim->gen_rand, site) * 0.02);
    ay = yterm * (1.0 + tr_rng_next_double(&sim->gen_rand, site) * 0.02);
    return conv_i32(sqrt(pow(ax, 2.0) + pow(ay, 2.0)), out);
}

/* WorldGen.cs 22275-22309 ShimmerMakeBiomeOpening. */
static int shimmer_make_biome_opening(tr_worldgen_sim_t *sim, int32_t direction,
                                      int32_t x, int32_t y,
                                      int32_t cave_openning_size)
{
    tr_world_t *w;
    int32_t num;
    int32_t orig_x;
    int flag;
    int32_t adx;
    int rc;

    w = sim->world;
    num = x;
    orig_x = x;
    cave_openning_size = cs_sub(cave_openning_size, 1);
    do {
        int32_t i;
        int32_t j;
        int solid;

        num = cs_add(num, direction);
        flag = 1;
        for (i = cs_add(cs_sub(y, cave_openning_size), 1); i < cs_sub(y, 1);
             i = cs_add(i, 1)) {
            size_t id;

            solid = tr_worldgen_solid_tile(sim, num, i, 0);
            if (solid < 0)
                return solid;
            if (solid)
                flag = 0;
            solid = tr_worldgen_solid_tile(sim, cs_add(num, direction), i, 0);
            if (solid < 0)
                return solid;
            if (solid)
                flag = 0;
            solid = tr_worldgen_solid_tile(sim, cs_add(num, cs_mul(direction, 2)),
                                           i, 0);
            if (solid < 0)
                return solid;
            if (solid)
                flag = 0;
            rc = tile_id_at(w, num, i, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 0);
        }
        for (j = cs_sub(y, cave_openning_size); j < y; j = cs_add(j, 1)) {
            size_t id;

            rc = tile_id_at(w, cs_sub(num, direction), j, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 0);
        }
        solid = tr_worldgen_solid_tile(sim, cs_sub(num, direction),
                                       cs_sub(cs_sub(y, cave_openning_size), 1),
                                       0);
        if (solid < 0)
            return solid;
        if (solid) {
            size_t id;

            rc = tile_id_at(w, cs_sub(num, direction),
                            cs_sub(cs_sub(y, cave_openning_size), 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            w->wall_type[id] = 0;
        }
        solid = tr_worldgen_solid_tile(sim, cs_sub(num, direction), y, 0);
        if (solid < 0)
            return solid;
        if (solid) {
            size_t id;

            rc = tile_id_at(w, cs_sub(num, direction), y, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->wall_type[id] = 0;
        }
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_OPENING) == 0) {
            int32_t dy;

            rc = next_range_or_throw(&sim->gen_rand, -1, 2, SITE_SMB_OPENING,
                                     &dy);
            if (rc != TR_WG_OK)
                return rc;
            y = cs_add(y, dy);
        }
        rc = abs_i32(cs_sub(num, orig_x), &adx);
        if (rc != TR_WG_OK)
            return rc;
    } while (!flag && num >= TR_P39_OPEN_EDGE
             && num <= cs_sub(sim->identity.max_tiles_x, TR_P39_OPEN_EDGE)
             && adx <= TR_P39_OPEN_LIMIT);
    return TR_WG_OK;
}

int tr_worldgen_shimmer_make_biome(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                   int *made)
{
    tr_world_t *w;
    int32_t num;
    double num2;
    double num3;
    double num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    int32_t num13;
    int32_t num14;
    int32_t i;
    int32_t k;
    int32_t num20;
    int32_t num21;
    int32_t tmp;
    int rc;

    if (made == NULL)
        return TR_WG_ERR_INVAL;
    *made = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;

    /* WorldGen.cs 22095-22273 ShimmerMakeBiome. */
    num = tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_SHAPE);
    num2 = 0.6;
    num3 = 1.3;
    num4 = 0.3;
    if (num == 0) {
        num2 = 0.55;
        num3 = 2.0;
    }
    num2 *= 1.05 - tr_rng_next_double(&sim->gen_rand, SITE_SMB_JITTER) * 0.1;
    num3 *= 1.05 - tr_rng_next_double(&sim->gen_rand, SITE_SMB_JITTER) * 0.1;
    num4 *= 1.0 - tr_rng_next_double(&sim->gen_rand, SITE_SMB_JITTER) * 0.1;
    rc = next_range_or_throw(&sim->gen_rand, 105, 125, SITE_SMB_RAD, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32((double)num5 * num4, &num6);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32((double)num5 * num2, &num7);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 9, 13, SITE_SMB_OPEN, &num8);
    if (rc != TR_WG_OK)
        return rc;
    num9 = cs_sub(x, num5);
    num10 = cs_add(x, num5);
    num11 = cs_sub(y, num5);
    num12 = cs_add(y, num5);
    for (i = num11; i <= num12; i = cs_add(i, 1)) {
        int32_t j;

        for (j = num9; j <= num10; j = cs_add(j, 1)) {
            size_t id;

            if (!tr_worldgen_in_world_sim(sim, j, i, TR_P39_INWORLD_FLUFF))
                return TR_WG_OK;
            rc = tile_id_at(w, j, i, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == (uint16_t)TR_P39_TILE_CRIMSTONE
                || w->tile_type[id] == (uint16_t)TR_P39_TILE_EBONSTONE)
                return TR_WG_OK;
        }
    }
    num13 = y;
    if (tr_rng_next_max(&sim->gen_rand, 4, SITE_SMB_YVAR) == 0)
        num13 = cs_sub(y, tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_YVAR));
    num14 = cs_sub(y, num8);
    if (tr_rng_next_max(&sim->gen_rand, 4, SITE_SMB_YVAR) == 0)
        num14 = cs_sub(cs_sub(y, num8),
                       tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_YVAR));
    for (k = num11; k <= num12; k = cs_add(k, 1)) {
        int32_t l;

        for (l = num9; l <= num10; l = cs_add(l, 1)) {
            size_t id;
            int32_t num15;
            int32_t adx;
            int32_t ady;
            double yterm;

            rc = tile_id_at(w, l, k, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_liquid_amount(w, id, 0);
            if (tr_rng_next_max(&sim->gen_rand, 4, SITE_SMB_YVAR) == 0)
                num13 = cs_sub(y, tr_rng_next_max(&sim->gen_rand, 2,
                                                  SITE_SMB_YVAR));
            if (tr_rng_next_max(&sim->gen_rand, 4, SITE_SMB_YVAR) == 0)
                num14 = cs_add(cs_sub(y, num8),
                               tr_rng_next_max(&sim->gen_rand, 2,
                                               SITE_SMB_YVAR));
            rc = abs_i32(cs_sub(l, x), &adx);
            if (rc != TR_WG_OK)
                return rc;
            rc = abs_i32(cs_sub(k, y), &ady);
            if (rc != TR_WG_OK)
                return rc;
            if (k <= y)
                yterm = (double)ady * 1.4;
            else
                yterm = (double)ady * 1.2;
            rc = dist_int(sim, cs_sub(l, x), yterm, SITE_SMB_DIST, &num15);
            if (rc != TR_WG_OK)
                return rc;
            if (num15 < num5) {
                int32_t pad_l;
                int32_t pad_r;

                set_color(w, id, 0);
                set_wall_color(w, id, 0);
                set_slope(w, id, 0);
                set_half(w, id, 0);
                w->tile_type[id] = (uint16_t)TR_P39_TILE_STONE;
                pad_l = tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_PAD);
                if (l > cs_add(cs_add(num9, 5), pad_l)) {
                    pad_r = tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_PAD);
                    if (l < cs_sub(cs_sub(num10, 5), pad_r))
                        set_active(w, id, 1);
                }
                if ((double)num15 < (double)num5 * 0.9)
                    w->wall_type[id] = 0;
            }
            yterm = (double)ady * num3;
            rc = dist_int(sim, cs_sub(l, x), yterm, SITE_SMB_DIST, &num15);
            if (rc != TR_WG_OK)
                return rc;
            if (k > num14 && k < num13)
                set_active(w, id, 0);
            if (k < num13) {
                int32_t thresh;

                rc = conv_i32((double)num7
                                  * (1.0
                                     + tr_rng_next_double(&sim->gen_rand,
                                                          SITE_SMB_DIST)
                                           * 0.02),
                              &thresh);
                if (rc != TR_WG_OK)
                    return rc;
                if (num15 < thresh)
                    set_active(w, id, 0);
            }
            {
                double y2;

                /* (double)(Math.Abs(k - Y) * 2) * jitter, WorldGen.cs 22165 */
                y2 = (double)cs_mul(ady, 2);
                rc = dist_int(sim, cs_sub(l, x), y2, SITE_SMB_DIST, &num15);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (k < cs_sub(y, 1))
                continue;
            {
                int32_t thresh2;

                rc = conv_i32((double)num6
                                  * (1.0
                                     + tr_rng_next_double(&sim->gen_rand,
                                                          SITE_SMB_DIST)
                                           * 0.025),
                              &thresh2);
                if (rc != TR_WG_OK)
                    return rc;
                if (num15 >= thresh2)
                    continue;
            }
            if (k <= cs_add(y, 2) || num15 != cs_sub(num6, 1)
                || tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_DIST) != 0)
                set_active(w, id, 0);
            if (k >= y) {
                if (k == y)
                    set_liquid_amount(w, id, (uint8_t)TR_P39_LIQUID_SURFACE);
                else
                    set_liquid_amount(w, id, (uint8_t)TR_P39_LIQUID_FULL);
                set_shimmer(w, id, 1);
            }
        }
    }
    if (num == 0) {
        int32_t m;
        int32_t num16;

        rc = conv_i32((double)x - (double)num5 * num4, &tmp);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, -15, 1, SITE_SMB_PILLAR, &m);
        if (rc != TR_WG_OK)
            return rc;
        num9 = cs_sub(cs_sub(tmp, m), 5);
        rc = conv_i32((double)x + (double)num5 * num4, &tmp);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, 0, 16, SITE_SMB_PILLAR, &m);
        if (rc != TR_WG_OK)
            return rc;
        num10 = cs_add(tmp, m);
        m = num9;
        num16 = 0;
        for (; m < num10;) {
            int32_t num17;
            int32_t num18;
            int32_t num19;
            int32_t n;
            int32_t step;

            num17 = cs_sub(y, 3);
            for (;;) {
                size_t sid;

                rc = tile_id_at(w, m, num17, &sid);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, sid))
                    break;
                num17 = cs_sub(num17, 1);
            }
            num17 = cs_sub(num17, 4);
            rc = next_range_or_throw(&sim->gen_rand, 5, 10, SITE_SMB_PILLAR,
                                     &num18);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 15, 21, SITE_SMB_PILLAR,
                                     &num19);
            if (rc != TR_WG_OK)
                return rc;
            n = cs_sub(m, num18);
            while (num18 > 0) {
                for (n = cs_sub(m, num18); n < cs_add(m, num18);
                     n = cs_add(n, 1)) {
                    size_t pid;

                    rc = tile_id_at(w, n, num17, &pid);
                    if (rc != TR_WG_OK)
                        return rc;
                    set_active(w, pid, 1);
                    w->tile_type[pid] = (uint16_t)TR_P39_TILE_STONE;
                }
                num16 = cs_add(num16, 1);
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_SMB_PILLAR) < num16) {
                    int32_t dm;

                    num16 = 0;
                    num18 = cs_sub(num18, 1);
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_SMB_PILLAR, &dm);
                    if (rc != TR_WG_OK)
                        return rc;
                    m = cs_add(m, dm);
                }
                if (num19 <= 0)
                    num18 = cs_sub(num18, 1);
                num19 = cs_sub(num19, 1);
                num17 = cs_add(num17, 1);
            }
            rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_SMB_TIGHT, &tmp);
            if (rc != TR_WG_OK)
                return rc;
            n = cs_sub(n, tmp);
            {
                size_t tid;
                int32_t py;

                py = cs_sub(num17, 2);
                rc = tile_id_at(w, n, py, &tid);
                if (rc != TR_WG_OK)
                    return rc;
                set_active(w, tid, 1);
                w->tile_type[tid] = (uint16_t)TR_P39_TILE_STONE;
                py = cs_sub(num17, 1);
                rc = tile_id_at(w, n, py, &tid);
                if (rc != TR_WG_OK)
                    return rc;
                set_active(w, tid, 1);
                w->tile_type[tid] = (uint16_t)TR_P39_TILE_STONE;
                rc = tile_id_at(w, n, num17, &tid);
                if (rc != TR_WG_OK)
                    return rc;
                set_active(w, tid, 1);
                w->tile_type[tid] = (uint16_t)TR_P39_TILE_STONE;
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_SMB_TIGHT) == 0) {
                    rc = tile_id_at(w, n, cs_add(num17, 1), &tid);
                    if (rc != TR_WG_OK)
                        return rc;
                    set_active(w, tid, 1);
                    w->tile_type[tid] = (uint16_t)TR_P39_TILE_STONE;
                    rc = tr_worldgen_place_tight(sim, n, cs_add(num17, 2));
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    rc = tr_worldgen_place_tight(sim, n, cs_add(num17, 1));
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            rc = next_range_or_throw(&sim->gen_rand, 9, 14, SITE_SMB_PILLAR,
                                     &step);
            if (rc != TR_WG_OK)
                return rc;
            m = cs_add(m, step);
        }
    }
    rc = shimmer_make_biome_opening(sim, -1, cs_sub(x, num5), y, num8);
    if (rc != TR_WG_OK)
        return rc;
    rc = shimmer_make_biome_opening(sim, 1, cs_add(x, num5), y, num8);
    if (rc != TR_WG_OK)
        return rc;
    num20 = 70;
    for (num21 = 0; num21 < TR_P39_TREE_TRIES; num21 = cs_add(num21, 1)) {
        int32_t num22;
        int32_t num23;
        int32_t num24;
        int32_t tree_type;
        int s0;
        int s1;

        rc = next_range_or_throw(&sim->gen_rand, cs_sub(x, num20),
                                 cs_add(x, num20), SITE_SMB_TREE, &num22);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, cs_sub(y, 2), cs_add(y, 3),
                                 SITE_SMB_TREE, &num23);
        if (rc != TR_WG_OK)
            return rc;
        num24 = tr_rng_next_max(&sim->gen_rand, 7, SITE_SMB_TREE);
        tree_type = 0;
        switch (num24) {
        case 0:
            tree_type = TR_P39_GEM_TOPAZ;
            break;
        case 1:
            tree_type = TR_P39_GEM_AMETHYST;
            break;
        case 2:
            tree_type = TR_P39_GEM_SAPPHIRE;
            break;
        case 3:
            tree_type = TR_P39_GEM_EMERALD;
            break;
        case 4:
            tree_type = TR_P39_GEM_RUBY;
            break;
        case 5:
            tree_type = TR_P39_GEM_DIAMOND;
            break;
        case 6:
            tree_type = TR_P39_GEM_AMBER;
            break;
        default:
            break;
        }
        s0 = tr_worldgen_solid_tile(sim, cs_sub(num22, 1), num23, 0);
        if (s0 < 0)
            return s0;
        s1 = tr_worldgen_solid_tile(sim, cs_add(num22, 1), num23, 0);
        if (s1 < 0)
            return s1;
        if (s0 && s1) {
            rc = try_growing_tree_by_type(sim, tree_type, num22, num23);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    *made = 1;
    return TR_WG_OK;
}
