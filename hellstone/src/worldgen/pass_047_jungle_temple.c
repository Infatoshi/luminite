#include "terraria/worldgen_pass_047_jungle_temple.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

enum {
    SITE_P47_Y = 4745,
    SITE_P47_D = 4746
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

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0 || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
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

static int in_world(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;

    return x >= 0 && y >= 0 && x < w->width && y < w->height
        && x < sim->identity.max_tiles_x && y < sim->identity.max_tiles_y;
}

static void harvest_temple_gen_vars(tr_worldgen_sim_t *sim,
                                    const tr_worldgen_temple_workspace_t *ws)
{
    sim->t_left = ws->t_left;
    sim->t_right = ws->t_right;
    sim->t_top = ws->t_top;
    sim->t_bottom = ws->t_bottom;
    sim->t_rooms = ws->t_rooms;
    sim->l_altar_x = ws->l_altar_x;
    sim->l_altar_y = ws->l_altar_y;
}

int tr_worldgen_pass_047_jungle_temple(tr_worldgen_sim_t *sim,
                                       tr_worldgen_temple_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t num648;
    int64_t num649;
    double num650;
    int flag38;
    int rc;

    /* WorldGen.cs 9447-9520 Jungle Temple lambda. */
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
    num648 = 0;
    num649 = 0;
    num650 = 0.25;
    flag38 = 0;
    while (1) {
        int32_t num651;
        int32_t num652;
        int32_t num653;
        int32_t num654;
        size_t id;

        rc = conv_i32(sim->main_rock_layer, &num651);
        if (rc != TR_WG_OK)
            return rc;
        num652 = cs_sub(sim->identity.max_tiles_y, 500);
        if (num651 > cs_sub(num652, 1))
            num651 = cs_sub(num652, 1);
        rc = next_range_or_throw(&sim->gen_rand, num651, num652, SITE_P47_Y,
                                 &num653);
        if (rc != TR_WG_OK)
            return rc;
        {
            double mix;

            mix = (tr_rng_next_double(&sim->gen_rand, SITE_P47_D) * num650 + 0.1)
                * (double)(-sim->dungeon_side)
                + 0.5;
            rc = conv_i32(mix * (double)sim->identity.max_tiles_x, &num654);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (!in_world(sim, num654, num653))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, num654, num653);
        if (w->state[id].bits & TR_STATE_ACTIVE
            && w->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_GRASS_TEMPLE) {
            flag38 = 1;
            rc = tr_worldgen_make_temple(sim, num654, num653, workspace);
            if (rc != TR_WG_OK)
                return rc;
            break;
        }
        num649++;
        if (num649 > 2000000) {
            if (num650 == 0.35) {
                num648 = cs_add(num648, 1);
                if (num648 > 10)
                    break;
            }
            {
                double widened;

                widened = num650 + 0.05;
                num650 = widened < 0.35 ? widened : 0.35;
            }
            num649 = 0;
        }
    }
    if (!flag38) {
        int32_t x14;
        int32_t y14;

        x14 = cs_sub(sim->identity.max_tiles_x, sim->dungeon_x);
        rc = conv_i32(sim->main_rock_layer, &y14);
        if (rc != TR_WG_OK)
            return rc;
        y14 = cs_add(y14, 100);
        rc = tr_worldgen_make_temple(sim, x14, y14, workspace);
        if (rc != TR_WG_OK)
            return rc;
    }
    harvest_temple_gen_vars(sim, workspace);
    return TR_WG_OK;
}
