#include "terraria/worldgen_pass_064_spider_caves.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"

enum {
    TR_P64_X_PAD = 200,
    TR_P64_Y_BOTTOM_PAD = 230,
    TR_P64_RETRY_ROCK_PAD = 30,
    SITE_P64_X = 64000,
    SITE_P64_Y = 64001,
    SITE_P64_RETRY_X = 64002,
    SITE_P64_RETRY_Y = 64003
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
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 10479-10500: getGoodWorldGen triples the count,
     * notTheBees toggles tileSolid[225], remixWorldGen changes Y range. */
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

static int pass_064_entry(tr_worldgen_sim_t *sim)
{
    static tr_worldgen_spider_caves_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_pass_064_spider_caves(sim, &ws);
}

/* Snapshot-local driver bind so accept-fast can run before pass_driver.c
 * is patched. INTEGRATE: g_table[64].fn = pass_064_entry; then delete. */
static void register_pass_064(void) __attribute__((constructor));
static void register_pass_064(void)
{
    size_t n = 0;
    tr_worldgen_pass_info_t *table;

    table = (tr_worldgen_pass_info_t *)tr_worldgen_pass_table(&n);
    if (table != NULL && n > 64u)
        table[64].fn = pass_064_entry;
}

int tr_worldgen_pass_064_spider_caves(
    tr_worldgen_sim_t *sim, tr_worldgen_spider_caves_workspace_t *workspace)
{
    /* WorldGen.cs 10474-10515. */
    int32_t max_x;
    int32_t max_y;
    int32_t num513;
    int32_t num514;
    int32_t num515;
    int32_t mix_i;
    int32_t rock_i;
    int32_t y_lo;
    int32_t y_hi;
    int32_t retry_y_lo;
    int32_t x_lo;
    int32_t x_hi;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_SPIDER_THIN_ICE)
        return TR_WG_ERR_RANGE;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > sim->world->width || max_y > sim->world->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10477 maxTileCount = 3500. */
    workspace->max_tile_count = TR_SPIDER_MAX_TILE_COUNT;
    num513 = max_x / 2;
    rc = conv_i32((double)max_x * 0.005, &num514);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10489: (int)(worldSurface + rockLayer) / 2. */
    rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &mix_i);
    if (rc != TR_WG_OK)
        return rc;
    y_lo = mix_i / 2;
    y_hi = cs_sub(max_y, TR_P64_Y_BOTTOM_PAD);
    rc = conv_i32(sim->main_rock_layer, &rock_i);
    if (rc != TR_WG_OK)
        return rc;
    retry_y_lo = cs_add(rock_i, TR_P64_RETRY_ROCK_PAD);
    x_lo = TR_P64_X_PAD;
    x_hi = cs_sub(max_x, TR_P64_X_PAD);
    if (num514 > 0) {
        if (x_lo > x_hi)
            return TR_WG_ERR_RANGE;
        if (y_lo > y_hi)
            return TR_WG_ERR_RANGE;
        if (retry_y_lo > y_hi)
            return TR_WG_ERR_RANGE;
    }

    for (num515 = 0; num515 < num514; num515 = cs_add(num515, 1)) {
        int32_t num516;
        int32_t x10;
        int32_t y8;
        int32_t num517;

        /* WorldGen.cs 10486-10487 progress.Set is presentation; skipped. */
        num516 = 0;
        rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P64_X, &x10);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P64_Y, &y8);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_count_tiles(sim, workspace, x10, y8, 0, 1, &num517);
        if (rc != TR_WG_OK)
            return rc;
        while ((num517 >= 3500 || num517 < 500) && num516 < num513) {
            num516 = cs_add(num516, 1);
            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P64_RETRY_X,
                                     &x10);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, retry_y_lo, y_hi,
                                     SITE_P64_RETRY_Y, &y8);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_count_tiles(sim, workspace, x10, y8, 0, 1,
                                         &num517);
            if (rc != TR_WG_OK)
                return rc;
            if (workspace->shroom_count > 1)
                num517 = 0;
        }
        if (num516 < num513) {
            rc = tr_worldgen_spread_spider(sim, workspace, x10, y8);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 10514 Main.tileSolid[162] = true. */
    sim->tile_solid[TR_TILE_SPIDER_THIN_ICE] = 1;
    return TR_WG_OK;
}
