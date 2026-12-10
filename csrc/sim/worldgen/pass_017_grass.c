#include "terraria/worldgen_pass_017_grass.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_GRASS = 2,
    SITE_P17_X_MID = 1700,
    SITE_P17_Y_MID = 1701,
    SITE_P17_X_LOW = 1702,
    SITE_P17_Y_LOW = 1703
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

static int require_world(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->state == NULL || w->visibility == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

/* UnifiedRandom.Next throws only when min > max. Spans above INT32_MAX are
 * valid and consume two internal draws via tr_rng_next_range. */
static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

/*
 * One side of the C# && chain:
 *   Main.tile[nx, ny].active() && Main.tile[nx, ny].type == 0
 * Tilemap throws IndexOutOfRangeException on OOB, so this sets *oob.
 */
static int neighbor_dirt(const tr_world_t *w, int32_t x, int32_t y, int *oob)
{
    size_t id;

    if (!in_world(w, x, y)) {
        *oob = 1;
        return 0;
    }
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    return w->tile_type[id] == (uint16_t)TR_TILE_DIRT;
}

static int four_neighbor_dirt(const tr_world_t *w, int32_t x, int32_t y, int *oob)
{
    if (!neighbor_dirt(w, cs_sub(x, 1), y, oob))
        return 0;
    if (!neighbor_dirt(w, cs_add(x, 1), y, oob))
        return 0;
    if (!neighbor_dirt(w, x, cs_sub(y, 1), oob))
        return 0;
    if (!neighbor_dirt(w, x, cs_add(y, 1), oob))
        return 0;
    return 1;
}

static int place_candidate(tr_world_t *world, int32_t x, int32_t y)
{
    int oob = 0;
    int ok;
    size_t id;

    if (y >= world->height)
        y = cs_add(world->height, -2);
    ok = four_neighbor_dirt(world, x, y, &oob);
    if (oob)
        return TR_WG_ERR_RANGE;
    if (!ok)
        return TR_WG_OK;
    if (!in_world(world, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(world, x, y);
    world->state[id].bits |= TR_STATE_ACTIVE;
    world->tile_type[id] = (uint16_t)TR_TILE_GRASS;
    return TR_WG_OK;
}

int tr_worldgen_pass_grass(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t area;
    int32_t i;
    double count;
    int rc;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    area = cs_mul(max_x, world->height);
    count = (double)area * 0.002;

    for (i = 0; (double)i < count; i++) {
        int32_t x;
        int32_t y;
        int32_t surf_lo;
        int32_t surf_hi;

        /* C# Next(1, Main.maxTilesX - 1): subtract at this argument site. */
        rc = next_range_or_throw(rng, 1, cs_add(max_x, -1), SITE_P17_X_MID, &x);
        if (rc != TR_WG_OK)
            return rc;

        /* C# Next((int)worldSurfaceLow, (int)worldSurfaceHigh): conv.i4 on each
         * argument after the X draw, left to right. conv.i4 never throws.
         * Next throws only if min > max. Large spans stay valid. */
        surf_lo = tr_f64_to_i32(sim->gen_world_surface_low);
        surf_hi = tr_f64_to_i32(sim->gen_world_surface_high);
        rc = next_range_or_throw(rng, surf_lo, surf_hi, SITE_P17_Y_MID, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = place_candidate(world, x, y);
        if (rc != TR_WG_OK)
            return rc;

        rc = next_range_or_throw(rng, 1, cs_add(max_x, -1), SITE_P17_X_LOW, &x);
        if (rc != TR_WG_OK)
            return rc;

        /* C# re-evaluates (int)worldSurfaceLow at this argument site. */
        surf_lo = tr_f64_to_i32(sim->gen_world_surface_low);
        rc = next_range_or_throw(rng, 0, surf_lo, SITE_P17_Y_LOW, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = place_candidate(world, x, y);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
