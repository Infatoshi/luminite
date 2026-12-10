#include "terraria/worldgen_pass_043_living_trees.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_P43_CENTER = 200,
    SITE_P43_COUNT = 4300,
    SITE_P43_ZERO_GATE = 4301,
    SITE_P43_X = 4302,
    SITE_P43_TENTH_X = 4303,
    SITE_P43_PATCH_COUNT = 4304,
    SITE_P43_PATCH_DRUNK = 4305,
    SITE_P43_PATCH_REMIX = 4306,
    SITE_P43_PATCH_STEP = 4307
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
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
    if (sim->tile_solid == NULL || sim->tile_solid_len <= TR_TILE_LEAF_BLOCK)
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int blocked_type(uint16_t type)
{
    switch (type) {
    case 41:
    case 43:
    case 44:
    case 189:
    case 196:
    case 460:
    case 481:
    case 482:
    case 483:
        return 1;
    default:
        return 0;
    }
}

static int scan_blocked(const tr_worldgen_sim_t *sim, int32_t cx, int32_t cy,
                        int *blocked)
{
    const tr_world_t *w = sim->world;
    int32_t x;
    int32_t y;

    *blocked = 0;
    for (x = cs_sub(cx, 50); x < cs_add(cx, 50); x = cs_add(x, 1)) {
        for (y = cs_sub(cy, 50); y < cs_add(cy, 50); y = cs_add(y, 1)) {
            size_t id;

            if (!in_array(w, x, y))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, x, y);
            if (tile_active(w, id) && blocked_type(w->tile_type[id])) {
                *blocked = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int mcave_blocked(const tr_worldgen_sim_t *sim, int32_t x, int *blocked)
{
    int32_t i;

    *blocked = 0;
    if (sim->num_mcaves < 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_mcaves > 0 && sim->m_cave_x == NULL)
        return TR_WG_ERR_INVAL;
    for (i = 0; i < sim->num_mcaves; i = cs_add(i, 1)) {
        int32_t mx = sim->m_cave_x[i];

        if (x > cs_sub(mx, 50) && x < cs_add(mx, 50)) {
            *blocked = 1;
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 9241-9367 Living Trees lambda. */
int tr_worldgen_pass_043_living_trees(
    tr_worldgen_sim_t *sim, tr_worldgen_living_tree_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t num669;
    int32_t num671;
    int32_t scaled;
    int32_t num672;
    double num670;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    num669 = TR_P43_CENTER;
    num670 = (double)max_x / 4200.0;
    rc = conv_i32(2.0 * num670, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 0, cs_add(scaled, 1),
                             SITE_P43_COUNT, &num671);
    if (rc != TR_WG_OK)
        return rc;
    if (num671 == 0
        && tr_rng_next_max(&sim->gen_rand, 2, SITE_P43_ZERO_GATE) == 0)
        num671 = cs_add(num671, 1);
    /* WorldGen.cs 9248-9253: drunk/tenth/remix add extra trees. */
    if (sim->identity.drunk) {
        int32_t extra;

        rc = conv_i32(2.0 * num670, &extra);
        if (rc != TR_WG_OK)
            return rc;
        num671 = cs_add(num671, extra);
    } else if (sim->identity.tenth_anniversary) {
        int32_t extra;

        rc = conv_i32(3.0 * num670, &extra);
        if (rc != TR_WG_OK)
            return rc;
        num671 = cs_add(num671, extra);
    }

    for (num672 = 0; num672 < num671; num672 = cs_add(num672, 1)) {
        int flag41 = 0;
        int32_t num673 = 0;

        while (!flag41) {
            int32_t num674;
            int32_t num675;
            int32_t beach_hi;
            int32_t mid;
            int32_t lo;
            int32_t hi;

            num673 = cs_add(num673, 1);
            if (num673 > max_x / 2)
                flag41 = 1;
            beach_hi = cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE);
            /* WorldGen.cs 9263-9265: beach Next is always drawn, then
             * tenth overwrites with a second Next. */
            rc = next_range_or_throw(&sim->gen_rand,
                                     TR_WORLDGEN_BEACH_DISTANCE, beach_hi,
                                     SITE_P43_X, &num674);
            if (rc != TR_WG_OK)
                return rc;
            if (sim->identity.tenth_anniversary && !sim->identity.remix) {
                int32_t tlo;
                int32_t thi;

                rc = conv_i32((double)max_x * 0.15, &tlo);
                if (rc != TR_WG_OK)
                    return rc;
                rc = conv_i32((double)max_x * 0.85f, &thi);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, tlo, thi,
                                         SITE_P43_TENTH_X, &num674);
            }
            if (rc != TR_WG_OK)
                return rc;
            mid = max_x / 2;
            lo = cs_sub(mid, num669);
            hi = cs_add(mid, num669);
            if (num674 <= lo || num674 >= hi) {
                num675 = 0;
                while (in_array(w, num674, num675)
                       && !tile_active(w, tr_tile_id(w, num674, num675))
                       && (double)num675 < sim->main_world_surface)
                    num675 = cs_add(num675, 1);
                if (!in_array(w, num674, num675))
                    return TR_WG_CS_EXCEPTION;
                if (w->tile_type[tr_tile_id(w, num674, num675)] == 0u) {
                    num675 = cs_sub(num675, 1);
                    if (num675 > 150) {
                        int flag42 = 1;
                        int blocked = 0;

                        rc = scan_blocked(sim, num674, num675, &blocked);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (blocked)
                            flag42 = 0;
                        if (flag42) {
                            rc = mcave_blocked(sim, num674, &blocked);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (blocked)
                                flag42 = 0;
                        }
                        if (flag42) {
                            int grown = 0;

                            rc = tr_worldgen_grow_living_tree(
                                sim, workspace, num674, num675, 0, &grown);
                            if (rc != TR_WG_OK)
                                return rc;
                            flag41 = grown;
                            if (flag41) {
                                int32_t num679;

                                for (num679 = -1; num679 <= 1;
                                     num679 = cs_add(num679, 1)) {
                                    int32_t num680;
                                    int32_t num681;
                                    int32_t num682;

                                    if (num679 == 0)
                                        continue;
                                    num680 = num674;
                                    num681 = tr_rng_next_max(&sim->gen_rand, 4,
                                                             SITE_P43_PATCH_COUNT);
                                    /* WorldGen.cs 9310-9311. */
                                    if (sim->identity.drunk
                                        || sim->identity.tenth_anniversary) {
                                        int32_t extra_p;

                                        rc = next_range_or_throw(
                                            &sim->gen_rand, 2, 5,
                                            SITE_P43_PATCH_DRUNK, &extra_p);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        num681 = cs_add(num681, extra_p);
                                    }
                                    (void)SITE_P43_PATCH_REMIX;
                                    for (num682 = 0; num682 < num681;
                                         num682 = cs_add(num682, 1)) {
                                        int32_t step;
                                        int32_t num683;
                                        int grown2;

                                        rc = next_range_or_throw(
                                            &sim->gen_rand, 13, 31,
                                            SITE_P43_PATCH_STEP, &step);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        num680 = cs_add(
                                            num680, (int32_t)((uint32_t)step
                                                              * (uint32_t)num679));
                                        if (num680 <= lo || num680 >= hi) {
                                            num683 = num675;
                                            if (!in_array(w, num680, num683))
                                                return TR_WG_CS_EXCEPTION;
                                            if (tile_active(
                                                    w, tr_tile_id(w, num680,
                                                                  num683))) {
                                                while (in_array(w, num680, num683)
                                                       && tile_active(
                                                           w, tr_tile_id(
                                                                  w, num680,
                                                                  num683)))
                                                    num683 = cs_sub(num683, 1);
                                            } else {
                                                while (in_array(w, num680, num683)
                                                       && !tile_active(
                                                           w, tr_tile_id(
                                                                  w, num680,
                                                                  num683)))
                                                    num683 = cs_add(num683, 1);
                                                num683 = cs_sub(num683, 1);
                                            }
                                            if (!in_array(w, num680, num683))
                                                return TR_WG_CS_EXCEPTION;
                                            flag42 = 1;
                                            rc = scan_blocked(sim, num674,
                                                              num675, &blocked);
                                            if (rc != TR_WG_OK)
                                                return rc;
                                            if (blocked)
                                                flag42 = 0;
                                            if (flag42) {
                                                rc = tr_worldgen_grow_living_tree(
                                                    sim, workspace, num680,
                                                    num683, 1, &grown2);
                                                if (rc != TR_WG_OK)
                                                    return rc;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    sim->tile_solid[TR_TILE_LEAF_BLOCK] = 0;
    return TR_WG_OK;
}
