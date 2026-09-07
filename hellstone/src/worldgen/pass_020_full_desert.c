#include "terraria/worldgen_pass_020_full_desert.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/worldgen_desert_entrances.h"

enum {
    TR_P20_TILE_ROLLING_CACTUS = 484,
    SITE_P20_X_FIRST = 2250,
    SITE_P20_X_RETRY = 2251,
    SITE_P20_SPREAD = 2252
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
    /* WorldGen.cs 7339-7373 has no drunkWorldGen branch. Remix tail 7364-7374
     * remains fail-closed. */
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/* UnifiedRandom.Next throws only when maxValue < 0. Next(0) returns 0. */
static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

int tr_worldgen_pass_020_full_desert(tr_worldgen_sim_t *sim)
{
    int32_t max_x;
    int32_t num958;
    int32_t num959;
    int32_t num960;
    int32_t num961;
    int32_t num962;
    int32_t x16;
    int32_t origin_y;
    int32_t draw;
    int32_t spread;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P20_TILE_ROLLING_CACTUS)
        return TR_WG_ERR_RANGE;

    /* Main.tileSolid[484] = false; before any placement. */
    sim->tile_solid[TR_P20_TILE_ROLLING_CACTUS] = 0;

    max_x = sim->identity.max_tiles_x;
    num958 = 0;
    num959 = sim->dungeon_side;
    num960 = max_x / 2;
    rc = next_max_or_throw(&sim->gen_rand, num960, SITE_P20_X_FIRST, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num961 = draw / 8;
    num961 = cs_add(num961, num960 / 8);
    x16 = cs_add(num960, cs_mul(num961, cs_sub(0, num959)));
    num962 = 0;
    origin_y = cs_add(tr_f64_to_i32(sim->gen_world_surface_high), 25);

    for (;;) {
        rc = tr_worldgen_desert_biome_place(sim, x16, origin_y);
        if (rc < 0)
            return rc;
        if (rc != 0)
            break;

        rc = next_max_or_throw(&sim->gen_rand, num960, SITE_P20_X_RETRY, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num961 = draw / 2;
        num961 = cs_add(num961, num960 / 8);
        rc = next_max_or_throw(&sim->gen_rand, num962 / 12, SITE_P20_SPREAD,
                              &spread);
        if (rc != TR_WG_OK)
            return rc;
        num961 = cs_add(num961, spread);
        x16 = cs_add(num960, cs_mul(num961, cs_sub(0, num959)));
        num962 = cs_add(num962, 1);
        if (num962 > max_x / 4) {
            num959 = cs_mul(num959, (int32_t)-1);
            num962 = 0;
            num958 = cs_add(num958, 1);
            if (num958 >= 2)
                sim->skip_desert_tile_check = true;
        }
    }

    /* remixWorldGen sand-column tail is not in this wave. */
    return TR_WG_OK;
}
