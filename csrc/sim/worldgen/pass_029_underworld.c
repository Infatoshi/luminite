/* WorldGen.cs 8002-8221 registered pass "Underworld".
 * GrowTreeWithSettings is WorldGen.cs 18589 (tr_worldgen_try_growing_tree_by_type).
 * TileFrame 56/57 is WorldGen.cs 60252; RangeFrame is 59551. */
#include "terraria/worldgen_pass_029_underworld.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_ASH = 57,
    TR_TILE_HELLSTONE = 58,
    TR_TILE_ASH_GRASS = 633,
    TR_TILE_ASH_TREE = 634,
    SITE_P29_CEIL = 29000,
    SITE_P29_CEIL_JITTER = 29001,
    SITE_P29_CEIL_PAD = 29002,
    SITE_P29_LAVA0 = 29003,
    SITE_P29_LAVA_JITTER = 29004,
    SITE_P29_VEIN = 29005,
    SITE_P29_VEIN_X = 29006,
    SITE_P29_VEIN_Y = 29007,
    SITE_P29_VEIN_STR = 29008,
    SITE_P29_VEIN_VY = 29009,
    SITE_P29_PLAT = 29010,
    SITE_P29_PLAT_Y = 29011,
    SITE_P29_PLAT_STR = 29012,
    SITE_P29_PLAT_VY = 29013,
    SITE_P29_PLAT_SCALE = 29014,
    SITE_P29_PLAT_HALF = 29015,
    SITE_P29_PLAT_DIR = 29016,
    SITE_P29_PLAT_Y2 = 29017,
    SITE_P29_PLAT_STR2 = 29018,
    SITE_P29_PLAT_STEPS2 = 29019,
    SITE_P29_PLAT_Y3 = 29020,
    SITE_P29_PLAT_STR3 = 29021,
    SITE_P29_PLAT_STEPS3 = 29022,
    SITE_P29_HOLE = 29023,
    SITE_P29_HOLE2 = 29024,
    SITE_P29_HOLE3 = 29025,
    SITE_P29_HOLE_X = 29026,
    SITE_P29_HOLE_Y = 29027,
    SITE_P29_HOLE_STR = 29028,
    SITE_P29_HOLE_STEPS = 29029,
    SITE_P29_HOLE_VX = 29030,
    SITE_P29_HOLE_VY = 29031,
    SITE_P29_SCATTER_X = 29032,
    SITE_P29_SCATTER_Y = 29033,
    SITE_P29_SCATTER_STR = 29034,
    SITE_P29_SCATTER_STEPS = 29035,
    SITE_P29_ORE_X = 29036,
    SITE_P29_ORE_Y = 29037,
    SITE_P29_ORE_STR = 29038,
    SITE_P29_ORE_STEPS = 29039,
    SITE_P29_GRASS_Y = 29040,
    SITE_P29_TREE = 29041,
    SITE_P29_PLAT_SKIP = 29042,
    SITE_P29_PLAT_SKIP2 = 29043,
    SITE_P29_DRUNK_HOLE_X = 29044,
    SITE_P29_DRUNK_HOLE_Y = 29045,
    SITE_P29_DRUNK_HOLE_STR = 29046,
    SITE_P29_DRUNK_HOLE_STEPS = 29047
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
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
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

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void set_active(tr_world_t *w, int32_t x, int32_t y, int on)
{
    size_t id = tr_tile_id(w, x, y);

    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void liquid_lava(tr_liquid_t *liq, int on)
{
    if (on) {
        uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
        liq->flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_LAVA);
    } else {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~UINT8_C(1));
    }
}

static int neighbor_ash_open(const tr_world_t *w, int32_t x, int32_t y)
{
    /* WorldGen.cs 8187: eight-neighbor short-circuit OR of !active. */
    if (!in_world(w, cs_sub(x, 1), cs_sub(y, 1))
        || !in_world(w, x, cs_sub(y, 1))
        || !in_world(w, cs_add(x, 1), cs_sub(y, 1))
        || !in_world(w, cs_sub(x, 1), y)
        || !in_world(w, cs_add(x, 1), y)
        || !in_world(w, cs_sub(x, 1), cs_add(y, 1))
        || !in_world(w, x, cs_add(y, 1))
        || !in_world(w, cs_add(x, 1), cs_add(y, 1)))
        return -1;
    if (!tile_active(w, cs_sub(x, 1), cs_sub(y, 1)))
        return 1;
    if (!tile_active(w, x, cs_sub(y, 1)))
        return 1;
    if (!tile_active(w, cs_add(x, 1), cs_sub(y, 1)))
        return 1;
    if (!tile_active(w, cs_sub(x, 1), y))
        return 1;
    if (!tile_active(w, cs_add(x, 1), y))
        return 1;
    if (!tile_active(w, cs_sub(x, 1), cs_add(y, 1)))
        return 1;
    if (!tile_active(w, x, cs_add(y, 1)))
        return 1;
    if (!tile_active(w, cs_add(x, 1), cs_add(y, 1)))
        return 1;
    return 0;
}

static int call_tile_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            double strength, int32_t steps, int32_t type,
                            int add_tile, double speed_x, double speed_y,
                            int no_y_change)
{
    return tr_worldgen_tile_runner(sim, i, j, strength, steps, type,
                                   add_tile ? true : false, speed_x, speed_y,
                                   no_y_change ? true : false, true, -1);
}

/* WorldGen.cs 8064 / 8071: drunk or remix draws Next(3) and skips the
 * platform TileRunner in the open (0.4, 0.6) band unless that roll is 0.
 * Non-drunk never draws. Remix is fail-closed before generation. */
static int drunk_platform_allowed(tr_worldgen_sim_t *sim, int32_t x,
                                  uint32_t site, int *allow)
{
    int32_t roll;
    int32_t max_x;
    int rc;

    *allow = 1;
    if (!sim->identity.drunk && !sim->identity.remix)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 3, site, &roll);
    if (rc != TR_WG_OK)
        return rc;
    if (roll == 0)
        return TR_WG_OK;
    max_x = sim->identity.max_tiles_x;
    if ((double)x > (double)max_x * 0.4
        && (double)x < (double)max_x * 0.6)
        *allow = 0;
    return TR_WG_OK;
}

/* WorldGen.cs 8184-8190 / 8205-8209. edges_only is the 0.17/0.83 band. */
static int convert_ash_grass(tr_worldgen_sim_t *sim, int edges_only)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t num866;
    int32_t draw;
    int rc;

    w = sim->world;
    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    for (num866 = 25; num866 < cs_sub(max_x, 25); num866 = cs_add(num866, 1)) {
        int32_t num867;

        if (edges_only
            && !((double)num866 < (double)max_x * 0.17
                 || (double)num866 > (double)max_x * 0.83))
            continue;
        for (num867 = cs_sub(max_y, 300);; num867 = cs_add(num867, 1)) {
            int32_t y_hi;
            int open;
            size_t id;

            rc = next_range_or_throw(rng, -1, 2, SITE_P29_GRASS_Y, &draw);
            if (rc != TR_WG_OK)
                return rc;
            y_hi = cs_add(cs_sub(max_y, 100), draw);
            if (num867 >= y_hi)
                break;
            if (!in_world(w, num866, num867))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num866, num867);
            if (w->tile_type[id] != (uint16_t)TR_TILE_ASH)
                continue;
            if (!tile_active(w, num866, num867))
                continue;
            open = neighbor_ash_open(w, num866, num867);
            if (open < 0)
                return TR_WG_ERR_RANGE;
            if (open)
                w->tile_type[id] = (uint16_t)TR_TILE_ASH_GRASS;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 8193-8199 / 8212-8217. */
static int grow_ash_trees(tr_worldgen_sim_t *sim, int edges_only)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t num868;
    int rc;

    w = sim->world;
    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    for (num868 = 25; num868 < cs_sub(max_x, 25); num868 = cs_add(num868, 1)) {
        int32_t num869;

        if (edges_only
            && !((double)num868 < (double)max_x * 0.17
                 || (double)num868 > (double)max_x * 0.83))
            continue;
        for (num869 = cs_sub(max_y, 200); num869 < cs_sub(max_y, 50);
             num869 = cs_add(num869, 1)) {
            size_t id;
            int32_t roll;

            if (!in_world(w, num868, num869)
                || !in_world(w, num868, cs_sub(num869, 1)))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num868, num869);
            if (w->tile_type[id] != (uint16_t)TR_TILE_ASH_GRASS)
                continue;
            if (!tile_active(w, num868, num869))
                continue;
            if (tile_active(w, num868, cs_sub(num869, 1)))
                continue;
            rc = next_max_or_throw(rng, 3, SITE_P29_TREE, &roll);
            if (rc != TR_WG_OK)
                return rc;
            if (roll != 0)
                continue;
            rc = tr_worldgen_underworld_try_ash_tree(sim, num868, num869);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_029_underworld(tr_worldgen_sim_t *sim,
                                    tr_worldgen_underworld_workspace_t *workspace)
{
    tr_wg_rng_scope("Underworld");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t num838;
    int32_t num839;
    int32_t num841;
    int32_t num842;
    int32_t num844;
    int32_t num846;
    int32_t num850;
    int32_t num852;
    int32_t num853;
    int32_t ore_count;
    int rc;
    int32_t draw;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        workspace = sim->chests;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 546 || sim->tile_solid_top_len <= 546)
        return TR_WG_ERR_RANGE;

    w = sim->world;
    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 8005-8024: ash ceiling and open hell. */
    rc = next_range_or_throw(rng, 150, 190, SITE_P29_CEIL, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num838 = cs_sub(max_y, draw);
    for (num839 = 0; num839 < max_x; num839 = cs_add(num839, 1)) {
        int32_t num840;
        int32_t start_y;

        rc = next_range_or_throw(rng, -3, 4, SITE_P29_CEIL_JITTER, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num838 = cs_add(num838, draw);
        if (num838 < cs_sub(max_y, 190))
            num838 = cs_sub(max_y, 190);
        if (num838 > cs_sub(max_y, 160))
            num838 = cs_sub(max_y, 160);
        rc = next_max_or_throw(rng, 3, SITE_P29_CEIL_PAD, &draw);
        if (rc != TR_WG_OK)
            return rc;
        start_y = cs_sub(cs_sub(num838, 20), draw);
        for (num840 = start_y; num840 < max_y; num840 = cs_add(num840, 1)) {
            size_t id;

            if (!in_world(w, num839, num840))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num839, num840);
            if (num840 >= num838) {
                set_active(w, num839, num840, 0);
                liquid_lava(&w->liquid[id], 0);
                w->liquid[id].amount = 0;
            } else {
                w->tile_type[id] = (uint16_t)TR_TILE_ASH;
            }
        }
    }

    /* WorldGen.cs 8026-8041: lava fill. */
    rc = next_range_or_throw(rng, 40, 70, SITE_P29_LAVA0, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num841 = cs_sub(max_y, draw);
    for (num842 = 10; num842 < cs_sub(max_x, 10); num842 = cs_add(num842, 1)) {
        int32_t num843;

        rc = next_range_or_throw(rng, -10, 11, SITE_P29_LAVA_JITTER, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num841 = cs_add(num841, draw);
        if (num841 > cs_sub(max_y, 60))
            num841 = cs_sub(max_y, 60);
        if (num841 < cs_sub(max_y, 100))
            num841 = cs_sub(max_y, 120);
        for (num843 = num841; num843 < cs_sub(max_y, 10);
             num843 = cs_add(num843, 1)) {
            size_t id;

            if (!in_world(w, num842, num843))
                return TR_WG_ERR_RANGE;
            if (tile_active(w, num842, num843))
                continue;
            id = tr_tile_id(w, num842, num843);
            liquid_lava(&w->liquid[id], 1);
            w->liquid[id].amount = 255;
        }
    }

    /* WorldGen.cs 8043-8052: ash veins. */
    for (num844 = 0; num844 < max_x; num844 = cs_add(num844, 1)) {
        int32_t num845;
        int32_t rx;
        int32_t ry;
        int32_t str;
        int32_t vy;

        rc = next_max_or_throw(rng, 50, SITE_P29_VEIN, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw != 0)
            continue;
        num845 = cs_sub(max_y, 65);
        while (1) {
            if (!in_world(w, num844, num845))
                return TR_WG_ERR_RANGE;
            if (tile_active(w, num844, num845))
                break;
            if (num845 <= cs_sub(max_y, 135))
                break;
            num845 = cs_sub(num845, 1);
        }
        rc = next_range_or_throw(rng, 0, max_x, SITE_P29_VEIN_X, &rx);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 20, 50, SITE_P29_VEIN_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        ry = cs_add(num845, draw);
        rc = next_range_or_throw(rng, 15, 20, SITE_P29_VEIN_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 1, 3, SITE_P29_VEIN_VY, &vy);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, rx, ry, (double)str, 1000, TR_TILE_ASH, 1,
                              0.0, (double)vy, 1);
        if (rc != TR_WG_OK)
            return rc;
    }

    /* WorldGen.cs 8054: Liquid.QuickWater(-2). */
    rc = tr_worldgen_underworld_quick_water(sim, -2, -1, -1);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 8055-8088: ash platforms and holes. */
    for (num846 = 0; num846 < max_x; num846 = cs_add(num846, 1)) {
        int32_t num848;
        int32_t roll;
        double num849;
        int32_t hx;
        int32_t hy;
        int32_t str;
        int32_t steps;
        int32_t vx;
        int32_t vy;
        int allow;

        rc = next_max_or_throw(rng, 13, SITE_P29_PLAT, &roll);
        if (rc != TR_WG_OK)
            return rc;
        if (roll != 0)
            continue;
        num848 = cs_sub(max_y, 65);
        while (1) {
            size_t id;

            if (!in_world(w, num846, num848))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num846, num848);
            if (!(w->liquid[id].amount > 0 || tile_active(w, num846, num848)))
                break;
            if (num848 <= cs_sub(max_y, 140))
                break;
            num848 = cs_sub(num848, 1);
        }
        rc = drunk_platform_allowed(sim, num846, SITE_P29_PLAT_SKIP, &allow);
        if (rc != TR_WG_OK)
            return rc;
        if (allow) {
            rc = next_range_or_throw(rng, 2, 5, SITE_P29_PLAT_Y, &draw);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 5, 30, SITE_P29_PLAT_STR, &str);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 1, 3, SITE_P29_PLAT_VY, &vy);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, num846, cs_sub(num848, draw), (double)str,
                                  1000, TR_TILE_ASH, 1, 0.0, (double)vy, 1);
            if (rc != TR_WG_OK)
                return rc;
        }

        rc = next_range_or_throw(rng, 1, 3, SITE_P29_PLAT_SCALE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num849 = (double)draw;
        rc = next_max_or_throw(rng, 3, SITE_P29_PLAT_HALF, &roll);
        if (rc != TR_WG_OK)
            return rc;
        if (roll == 0)
            num849 *= 0.5;

        rc = drunk_platform_allowed(sim, num846, SITE_P29_PLAT_SKIP2, &allow);
        if (rc != TR_WG_OK)
            return rc;
        if (allow) {
            rc = next_max_or_throw(rng, 2, SITE_P29_PLAT_DIR, &roll);
            if (rc != TR_WG_OK)
                return rc;
            if (roll == 0) {
                int32_t yoff;
                int32_t s0;
                int32_t st0;

                rc = next_range_or_throw(rng, 2, 5, SITE_P29_PLAT_Y2, &yoff);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 5, 15, SITE_P29_PLAT_STR2, &s0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 10, 15, SITE_P29_PLAT_STEPS2, &st0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = call_tile_runner(sim, num846, cs_sub(num848, yoff),
                                      (double)tr_f64_to_i32((double)s0 * num849),
                                      tr_f64_to_i32((double)st0 * num849),
                                      TR_TILE_ASH, 1, 1.0, 0.3, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = next_max_or_throw(rng, 2, SITE_P29_PLAT_DIR, &roll);
            if (rc != TR_WG_OK)
                return rc;
            if (roll == 0) {
                int32_t yoff;
                int32_t s0;
                int32_t st0;

                rc = next_range_or_throw(rng, 1, 3, SITE_P29_PLAT_SCALE, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num849 = (double)draw;
                rc = next_range_or_throw(rng, 2, 5, SITE_P29_PLAT_Y3, &yoff);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 5, 15, SITE_P29_PLAT_STR3, &s0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 10, 15, SITE_P29_PLAT_STEPS3, &st0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = call_tile_runner(sim, num846, cs_sub(num848, yoff),
                                      (double)tr_f64_to_i32((double)s0 * num849),
                                      tr_f64_to_i32((double)st0 * num849),
                                      TR_TILE_ASH, 1, -1.0, 0.3, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }

        rc = next_range_or_throw(rng, -10, 10, SITE_P29_HOLE_X, &hx);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -10, 10, SITE_P29_HOLE_Y, &hy);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 5, 15, SITE_P29_HOLE_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 5, 10, SITE_P29_HOLE_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VX, &vx);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VY, &vy);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, cs_add(num846, hx), cs_add(num848, hy),
                              (double)str, steps, -2, 0, (double)vx, (double)vy,
                              0);
        if (rc != TR_WG_OK)
            return rc;

        rc = next_max_or_throw(rng, 3, SITE_P29_HOLE2, &roll);
        if (rc != TR_WG_OK)
            return rc;
        if (roll == 0) {
            rc = next_range_or_throw(rng, -10, 10, SITE_P29_HOLE_X, &hx);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -10, 10, SITE_P29_HOLE_Y, &hy);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 10, 30, SITE_P29_HOLE_STR, &str);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 10, 20, SITE_P29_HOLE_STEPS, &steps);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VX, &vx);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VY, &vy);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, cs_add(num846, hx), cs_add(num848, hy),
                                  (double)str, steps, -2, 0, (double)vx,
                                  (double)vy, 0);
            if (rc != TR_WG_OK)
                return rc;
        }

        rc = next_max_or_throw(rng, 5, SITE_P29_HOLE3, &roll);
        if (rc != TR_WG_OK)
            return rc;
        if (roll == 0) {
            rc = next_range_or_throw(rng, -15, 15, SITE_P29_HOLE_X, &hx);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -15, 10, SITE_P29_HOLE_Y, &hy);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 15, 30, SITE_P29_HOLE_STR, &str);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 5, 20, SITE_P29_HOLE_STEPS, &steps);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VX, &vx);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -1, 3, SITE_P29_HOLE_VY, &vy);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, cs_add(num846, hx), cs_add(num848, hy),
                                  (double)str, steps, -2, 0, (double)vx,
                                  (double)vy, 0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 8090-8092: scatter holes. */
    for (num850 = 0; num850 < max_x; num850 = cs_add(num850, 1)) {
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;

        rc = next_range_or_throw(rng, 20, cs_sub(max_x, 20), SITE_P29_SCATTER_X,
                                 &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, cs_sub(max_y, 180), cs_sub(max_y, 10),
                                 SITE_P29_SCATTER_Y, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 2, 7, SITE_P29_SCATTER_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 2, 7, SITE_P29_SCATTER_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, x, y, (double)str, steps, -2, 0, 0.0, 0.0, 0);
        if (rc != TR_WG_OK)
            return rc;
    }

    /* WorldGen.cs 8094-8098: drunk/remix extra hell holes. */
    if (sim->identity.drunk || sim->identity.remix) {
        int32_t num851;
        int32_t hole_lo;
        int32_t hole_hi;
        int32_t hole_n;

        hole_lo = tr_f64_to_i32((double)max_x * 0.35);
        hole_hi = tr_f64_to_i32((double)max_x * 0.65);
        if (hole_lo > hole_hi)
            return TR_WG_ERR_RANGE;
        hole_n = cs_mul(max_x, 2);
        for (num851 = 0; num851 < hole_n; num851 = cs_add(num851, 1)) {
            int32_t x;
            int32_t y;
            int32_t str;
            int32_t steps;

            rc = next_range_or_throw(rng, hole_lo, hole_hi,
                                     SITE_P29_DRUNK_HOLE_X, &x);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, cs_sub(max_y, 180),
                                     cs_sub(max_y, 10), SITE_P29_DRUNK_HOLE_Y,
                                     &y);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 5, 20, SITE_P29_DRUNK_HOLE_STR, &str);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 5, 10, SITE_P29_DRUNK_HOLE_STEPS,
                                     &steps);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, x, y, (double)str, steps, -2, 0, 0.0,
                                  0.0, 0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 8100-8110: lava rows. */
    for (num852 = 0; num852 < max_x; num852 = cs_add(num852, 1)) {
        int32_t y0 = cs_sub(max_y, 145);
        int32_t y1 = cs_sub(max_y, 144);
        size_t id;

        if (!in_world(w, num852, y0) || !in_world(w, num852, y1))
            return TR_WG_ERR_RANGE;
        if (!tile_active(w, num852, y0)) {
            id = tr_tile_id(w, num852, y0);
            w->liquid[id].amount = 255;
            liquid_lava(&w->liquid[id], 1);
        }
        if (!tile_active(w, num852, y1)) {
            id = tr_tile_id(w, num852, y1);
            w->liquid[id].amount = 255;
            liquid_lava(&w->liquid[id], 1);
        }
    }

    /* WorldGen.cs 8112-8114: hellstone. */
    ore_count = tr_f64_to_i32((double)cs_mul(max_x, max_y) * 0.0008);
    for (num853 = 0; num853 < ore_count; num853 = cs_add(num853, 1)) {
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;

        rc = next_range_or_throw(rng, 0, max_x, SITE_P29_ORE_X, &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, cs_sub(max_y, 140), max_y, SITE_P29_ORE_Y,
                                 &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 2, 7, SITE_P29_ORE_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 3, 7, SITE_P29_ORE_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, x, y, (double)str, steps, TR_TILE_HELLSTONE, 0,
                              0.0, 0.0, 0);
        if (rc != TR_WG_OK)
            return rc;
    }

    /* WorldGen.cs 8183-8200: standard ash grass and trees. Drunk skips
     * this edge-band pass and runs the full-width copy after houses. */
    if (!sim->identity.drunk) {
        rc = convert_ash_grass(sim, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = grow_ash_trees(sim, 1);
        if (rc != TR_WG_OK)
            return rc;
    }

    /* WorldGen.cs 8203: AddHellHouses(). */
    rc = tr_worldgen_underworld_add_hell_houses(sim, workspace);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 8204-8218: drunk full-width ash grass and trees. */
    if (sim->identity.drunk) {
        rc = convert_ash_grass(sim, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = grow_ash_trees(sim, 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
