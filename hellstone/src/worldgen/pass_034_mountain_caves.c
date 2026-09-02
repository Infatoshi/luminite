#include "terraria/worldgen_pass_034_mountain_caves.h"

#include <stdint.h>

enum { SITE_P34_PASS_STEPS = 3413 };

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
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
    if (sim->m_cave_x == NULL || sim->m_cave_y == NULL || sim->m_cave_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_mcaves > sim->m_cave_cap)
        return TR_WG_ERR_RANGE;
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

int tr_worldgen_pass_034_mountain_caves(tr_worldgen_sim_t *sim)
{
    int32_t num749;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 8828-8836: for each Mount Caves site, open then cavinate. */
    for (num749 = 0; num749 < sim->num_mcaves; num749 = cs_add(num749, 1)) {
        int32_t i3;
        int32_t j5;
        int32_t steps;

        if (num749 < 0 || num749 >= sim->m_cave_cap)
            return TR_WG_ERR_RANGE;
        i3 = sim->m_cave_x[num749];
        j5 = sim->m_cave_y[num749];
        rc = tr_worldgen_cave_openater(sim, i3, j5);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, 40, 50, SITE_P34_PASS_STEPS,
                                 &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_cavinator(sim, i3, j5, steps);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
