#include "terraria/worldgen_pass_079_spawn_point.h"

#include <stdint.h>
#include <stddef.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    SITE_P79_X_OFFSET = 7900,
    SITE_P79_X_FALLBACK = 7901,
    SITE_P79_TENTH_SIDE = 7902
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
    /* WorldGen.cs 11973-11976 and 12006-12014 secret-seed branches fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.not_the_bees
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

static inline int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_079_spawn_point(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 11968-12019: Spawn Point generation pass. */
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num310;
    int flag10;
    int32_t num311;
    int32_t num315;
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
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 11969: progress.Set(1.0); presentation skipped. */
    /* WorldGen.cs 11970-11972: */
    num310 = 5;
    flag10 = 1;
    num311 = max_x / 2;

    /* WorldGen.cs 11973-11976: beach spawn on tenthAnniversaryWorld. */
    if (sim->identity.tenth_anniversary && !sim->identity.remix) {
        int32_t num312;

        num312 = cs_add(sim->beach_borders_width, 15);
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P79_TENTH_SIDE) != 0)
            num311 = cs_sub(max_x, num312);
        else
            num311 = num312;
    }

    /* WorldGen.cs 11976-11992: */
    while (flag10) {
        int32_t offset;
        int32_t num313;
        int32_t num314;
        size_t id_above;

        /* WorldGen.cs 11977: int num313 = num311 + genRand.Next(-num310, num310 + 1); */
        rc = next_range_or_throw(&sim->gen_rand, -num310, cs_add(num310, 1),
                                 SITE_P79_X_OFFSET, &offset);
        if (rc != TR_WG_OK)
            return rc;

        num313 = cs_add(num311, offset);
        if (num313 < 0 || num313 >= max_x)
            return TR_WG_ERR_RANGE;

        /* WorldGen.cs 11978-11983: */
        for (num314 = 0; num314 < max_y; num314 = cs_add(num314, 1)) {
            if (tile_active(w, num313, num314)) {
                sim->spawn_tile_x = num313;
                sim->spawn_tile_y = num314;
                break;
            }
        }

        flag10 = 0;
        num310 = cs_add(num310, 1);

        /* WorldGen.cs 11987-11988: if ((double)Main.spawnTileY > Main.worldSurface) flag10 = true; */
        if ((double)sim->spawn_tile_y > sim->main_world_surface)
            flag10 = 1;

        /* WorldGen.cs 11990-11991: if (Main.tile[Main.spawnTileX, Main.spawnTileY - 1].liquid > 0) flag10 = true; */
        if (sim->spawn_tile_y > 0) {
            if (!tr_worldgen_tile_in_array(w, sim->spawn_tile_x, cs_sub(sim->spawn_tile_y, 1)))
                return TR_WG_ERR_RANGE;
            id_above = tr_tile_id(w, sim->spawn_tile_x, cs_sub(sim->spawn_tile_y, 1));
            if (w->liquid[id_above].amount > 0)
                flag10 = 1;
        }
    }

    /* WorldGen.cs 11993-12004: */
    num315 = 10;
    while ((double)sim->spawn_tile_y > sim->main_world_surface) {
        int32_t num316;
        int32_t num317;

        /* WorldGen.cs 11995: int num316 = genRand.Next(num311 - num315, num311 + num315); */
        rc = next_range_or_throw(&sim->gen_rand, cs_sub(num311, num315),
                                 cs_add(num311, num315), SITE_P79_X_FALLBACK,
                                 &num316);
        if (rc != TR_WG_OK)
            return rc;

        if (num316 < 0 || num316 >= max_x)
            return TR_WG_ERR_RANGE;

        /* WorldGen.cs 11996-12001: */
        for (num317 = 0; num317 < max_y; num317 = cs_add(num317, 1)) {
            if (tile_active(w, num316, num317)) {
                sim->spawn_tile_x = num316;
                sim->spawn_tile_y = num317;
                break;
            }
        }

        num315 = cs_add(num315, 1);
    }

    /* WorldGen.cs 12006-12014: if (remixWorldGen) fail-closed via require_standard_secret_flags. */
    return TR_WG_OK;
}
