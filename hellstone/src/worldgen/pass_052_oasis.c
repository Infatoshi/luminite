#include "terraria/worldgen_pass_052_oasis.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_P52_BEACH_PAD = 300,
    TR_P52_Y_MIN = 100,
    TR_P52_SCALE = 2100,
    SITE_P52_COUNT = 5200,
    SITE_P52_X = 5201,
    SITE_P52_Y = 5202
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_OASIS_TILE_HARDENED_SAND
        || sim->tile_solid_top_len <= TR_OASIS_TILE_HARDENED_SAND)
        return TR_WG_ERR_RANGE;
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with checkpoint_bind apply_specials for
 * GenVars.oasisPosition (Point[maxOasis]) and GenVars.oasisWidth (int[maxOasis]).
 * Copies the baseline arrays so slot tails survive a single oasis write.
 */
static int load_oasis_from_checkpoint(tr_worldgen_sim_t *sim,
                                      tr_worldgen_oasis_workspace_t *ws)
{
    const tr_ck_section_t *sec;
    int32_t i;
    int found_pos;
    int found_width;

    if (!sim->has_checkpoint)
        return TR_WG_OK;
    sec = &sim->checkpoint.bin_section[1];
    found_pos = 0;
    found_width = 0;
    for (i = 0; i < sec->field_count; i = cs_add(i, 1)) {
        const tr_ck_field_t *f = &sec->fields[i];
        int32_t k;

        if (f->name == NULL)
            continue;
        if (strcmp(f->name, "GenVars.oasisPosition") == 0) {
            found_pos = cs_add(found_pos, 1);
            if (found_pos != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY)
                return TR_WG_ERR_INVAL;
            if (f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_POINT)
                    return TR_WG_ERR_INVAL;
                ws->position_x[k] = f->value.u.seq.items[k].u.point.x;
                ws->position_y[k] = f->value.u.seq.items[k].u.point.y;
            }
        }
        if (strcmp(f->name, "GenVars.oasisWidth") == 0) {
            found_width = cs_add(found_width, 1);
            if (found_width != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY)
                return TR_WG_ERR_INVAL;
            if (f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_I32)
                    return TR_WG_ERR_INVAL;
                ws->width[k] = f->value.u.seq.items[k].u.i32;
            }
        }
    }
    if (found_pos != 1 || found_width != 1)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

/*
 * Stand-in bind: publish workspace writes into the loaded checkpoint so the
 * invariant matcher compares native oasisPosition / oasisWidth against b053.
 * INTEGRATE: replace with schema bindings and drop this copy.
 */
static int publish_oasis_to_checkpoint(tr_worldgen_sim_t *sim,
                                       const tr_worldgen_oasis_workspace_t *ws)
{
    tr_ck_section_t *sec;
    int32_t i;
    int found_pos;
    int found_width;

    if (!sim->has_checkpoint)
        return TR_WG_OK;
    sec = &sim->checkpoint.bin_section[1];
    found_pos = 0;
    found_width = 0;
    for (i = 0; i < sec->field_count; i = cs_add(i, 1)) {
        tr_ck_field_t *f = &sec->fields[i];
        int32_t k;

        if (f->name == NULL)
            continue;
        if (strcmp(f->name, "GenVars.oasisPosition") == 0) {
            found_pos = cs_add(found_pos, 1);
            if (found_pos != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY || f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_POINT)
                    return TR_WG_ERR_INVAL;
                f->value.u.seq.items[k].u.point.x = ws->position_x[k];
                f->value.u.seq.items[k].u.point.y = ws->position_y[k];
            }
        }
        if (strcmp(f->name, "GenVars.oasisWidth") == 0) {
            found_width = cs_add(found_width, 1);
            if (found_width != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY || f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_I32)
                    return TR_WG_ERR_INVAL;
                f->value.u.seq.items[k].u.i32 = ws->width[k];
            }
        }
    }
    if (found_pos != 1 || found_width != 1)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

int tr_worldgen_pass_052_oasis(tr_worldgen_sim_t *sim,
                               tr_worldgen_oasis_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t num599;
    int32_t extra;
    int32_t num600;
    int32_t surf_i;
    int rc;

    /* WorldGen.cs 9759-9776 Oasis lambda. progress.Set is skipped. */
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    memset(workspace, 0, sizeof(*workspace));
    rc = load_oasis_from_checkpoint(sim, workspace);
    if (rc != TR_WG_OK)
        return rc;

    /*
     * WorldGen.cs 9760: if (!notTheBees). Secret seeds already failed
     * closed above, so the standard path always enters the body.
     */
    num599 = max_x / TR_P52_SCALE;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P52_COUNT, &extra);
    if (rc != TR_WG_OK)
        return rc;
    num599 = cs_add(num599, extra);
    rc = conv_i32(sim->main_world_surface, &surf_i);
    if (rc != TR_WG_OK)
        return rc;

    for (num600 = 0; num600 < num599; num600 = cs_add(num600, 1)) {
        int32_t num601;
        int32_t num602;

        num601 = cs_add(TR_WORLDGEN_BEACH_DISTANCE, TR_P52_BEACH_PAD);
        num602 = cs_mul(max_x, 2);
        while (num602 > 0) {
            int32_t x13;
            int32_t y12;
            int placed;

            num602 = cs_sub(num602, 1);
            rc = next_range_or_throw(&sim->gen_rand, num601,
                                     cs_sub(max_x, num601), SITE_P52_X, &x13);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, TR_P52_Y_MIN, surf_i,
                                     SITE_P52_Y, &y12);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_place_oasis(sim, workspace, x13, y12, &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (placed)
                num602 = -1;
        }
    }

    rc = publish_oasis_to_checkpoint(sim, workspace);
    if (rc != TR_WG_OK)
        return rc;
    return TR_WG_OK;
}
