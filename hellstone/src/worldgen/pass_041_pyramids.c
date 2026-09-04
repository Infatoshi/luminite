#include "terraria/worldgen_pass_041_pyramids.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    TR_P41_EDGE = 300,
    TR_P41_MIN_SEP = 220
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int cs_abs(int32_t x, int32_t *out)
{
    if (x == (int32_t)0x80000000)
        return TR_WG_ERR_OVERFLOW;
    if (x < 0)
        *out = (int32_t)(0u - (uint32_t)x);
    else
        *out = x;
    return TR_WG_OK;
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
        || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_041_pyramids(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t num689;
    int rc;

    /* WorldGen.cs 9196-9232. tenthAnniversaryWorld Pyramid at
     * UndergroundDesertLocation.Center is fail-closed above. */
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    if (sim->num_pyr < 0)
        return TR_WG_ERR_RANGE;
    if (sim->num_pyr > 0
        && (sim->pyr_x == NULL || sim->pyr_y == NULL || sim->pyr_cap <= 0))
        return TR_WG_ERR_INVAL;
    if (sim->num_pyr > sim->pyr_cap)
        return TR_WG_ERR_OVERFLOW;
    if (sim->pyr_len >= 0 && sim->num_pyr > sim->pyr_len)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 9198-9202: extra Pyramid at desert center. */
    if (sim->identity.tenth_anniversary) {
        int32_t x15;
        int32_t j4;
        int placed0 = 0;

        x15 = cs_add(sim->underground_desert_location.x,
                     sim->underground_desert_location.width / 2);
        j4 = cs_sub(sim->underground_desert_location.y, 10);
        rc = tr_worldgen_pyramid(sim, x15, j4, &placed0);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (num689 = 0; num689 < sim->num_pyr; num689 = cs_add(num689, 1)) {
        int32_t num690;
        int32_t num691;
        int32_t num692;
        int32_t num693;
        int32_t num695;
        int left_ok;
        int right_ok;
        int placed;

        num690 = sim->pyr_x[num689];
        num691 = sim->pyr_y[num689];
        if (!(num690 > TR_P41_EDGE && num690 < cs_sub(max_x, TR_P41_EDGE)))
            continue;
        left_ok = 1;
        if (!(sim->dungeon_side >= 0)) {
            if ((double)num690
                < (double)sim->dungeon_x + (double)max_x * 0.15)
                left_ok = 0;
        }
        if (!left_ok)
            continue;
        right_ok = 1;
        if (!(sim->dungeon_side <= 0)) {
            if ((double)num690
                > (double)sim->dungeon_x - (double)max_x * 0.15)
                right_ok = 0;
        }
        if (!right_ok)
            continue;
        /* WorldGen.cs 9207: skip desert-contained PyrX/Y on tenth. */
        if (sim->identity.tenth_anniversary) {
            tr_rect_i32_t d = sim->underground_desert_location;

            if (num690 >= d.x && num690 < cs_add(d.x, d.width)
                && num691 >= d.y && num691 < cs_add(d.y, d.height))
                continue;
        }
        for (;;) {
            if (!tr_worldgen_tile_in_array(w, num690, num691))
                return TR_WG_ERR_RANGE;
            if (!(!tile_active(w, num690, num691)
                  && (double)num691 < sim->main_world_surface))
                break;
            num691 = cs_add(num691, 1);
        }
        if ((double)num691 >= sim->main_world_surface)
            continue;
        if (!tr_worldgen_tile_in_array(w, num690, num691))
            return TR_WG_ERR_RANGE;
        if (w->tile_type[tr_tile_id(w, num690, num691)] != (uint16_t)53)
            continue;
        num692 = max_x;
        for (num693 = 0; num693 < num689; num693 = cs_add(num693, 1)) {
            int32_t num694;

            rc = cs_abs(cs_sub(num690, sim->pyr_x[num693]), &num694);
            if (rc != TR_WG_OK)
                return rc;
            if (num694 < num692)
                num692 = num694;
        }
        num695 = TR_P41_MIN_SEP;
        /* drunkWorldGen halves num695; that identity is fail-closed. */
        if (num692 >= num695) {
            num691 = cs_sub(num691, 1);
            rc = tr_worldgen_pyramid(sim, num690, num691, &placed);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
