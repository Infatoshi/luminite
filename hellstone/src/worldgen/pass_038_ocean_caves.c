#include "terraria/worldgen_pass_038_ocean_caves.h"

#include <stdint.h>
#include <string.h>

#include "terraria/checkpoint.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    SITE_P38_CHANCE = 3800,
    SITE_P38_X_LEFT = 3801,
    SITE_P38_X_RIGHT = 3802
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
    if (max_exclusive < 0)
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

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

/*
 * WorldGen.cs 9066-9068: for (num713 = 0; !Main.tile[num712, num713].active();
 * num713++) {}. The condition indexes Main.tile before the body. OOB is RANGE.
 */
static int scan_first_active(const tr_world_t *w, int32_t x, int32_t *out_y)
{
    int32_t y;

    y = 0;
    for (;;) {
        if (!tr_worldgen_tile_in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        if (tile_active(w, x, y)) {
            *out_y = y;
            return TR_WG_OK;
        }
        y = cs_add(y, 1);
    }
}

/*
 * INTEGRATE: replace with checkpoint_bind apply_specials for
 * GenVars.oceanCaveTreasure (Point[maxOceanCaveTreasure]).
 * Copies the baseline array once per pass so slot tails survive a single
 * oceanCave write.
 */
static int load_treasure_from_checkpoint(tr_worldgen_sim_t *sim)
{
    const tr_ck_section_t *sec;
    int32_t i;
    int32_t hits;

    if (!sim->has_checkpoint)
        return TR_WG_OK;
    sec = &sim->checkpoint.bin_section[1];
    hits = 0;
    for (i = 0; i < sec->field_count; i = cs_add(i, 1)) {
        const tr_ck_field_t *f = &sec->fields[i];
        int32_t k;

        if (f->name == NULL || strcmp(f->name, "GenVars.oceanCaveTreasure") != 0)
            continue;
        hits = cs_add(hits, 1);
        if (hits != 1)
            return TR_WG_ERR_INVAL;
        if (f->value.kind != TR_CK_KIND_ARRAY)
            return TR_WG_ERR_INVAL;
        if (f->value.n != TR_WG_OCEAN_CAVE_TREASURE_CAP)
            return TR_WG_ERR_INVAL;
        if (f->value.n > 0 && f->value.u.seq.items == NULL)
            return TR_WG_ERR_INVAL;
        for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
            if (f->value.u.seq.items[k].kind != TR_CK_KIND_POINT)
                return TR_WG_ERR_INVAL;
            sim->ocean_cave_treasure_x[k] = f->value.u.seq.items[k].u.point.x;
            sim->ocean_cave_treasure_y[k] = f->value.u.seq.items[k].u.point.y;
        }
    }
    if (hits != 1)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

int tr_worldgen_pass_038_ocean_caves(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_value11;
    int32_t num711;
    int rc;

    /* WorldGen.cs 9054-9073. */
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = load_treasure_from_checkpoint(sim);
    if (rc != TR_WG_OK)
        return rc;

    max_value11 = 3;
    if (sim->identity.remix)
        max_value11 = 2;

    for (num711 = 0; num711 < 2; num711 = cs_add(num711, 1)) {
        int32_t chance;
        int32_t num712;
        int32_t num713;

        if (!((num711 != 0 || sim->dungeon_side <= 0)
              && (num711 != 1 || sim->dungeon_side >= 0)))
            continue;
        rc = next_max_or_throw(&sim->gen_rand, max_value11, SITE_P38_CHANCE,
                               &chance);
        if (rc != TR_WG_OK)
            return rc;
        if (!(chance == 0 || sim->identity.drunk
              || sim->identity.tenth_anniversary))
            continue;
        rc = next_range_or_throw(&sim->gen_rand, 55, 95, SITE_P38_X_LEFT,
                                 &num712);
        if (rc != TR_WG_OK)
            return rc;
        if (num711 == 1) {
            rc = next_range_or_throw(&sim->gen_rand, cs_sub(max_x, 95),
                                     cs_sub(max_x, 55), SITE_P38_X_RIGHT,
                                     &num712);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = scan_first_active(w, num712, &num713);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_worldgen_ocean_cave(sim, num712, num713);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
