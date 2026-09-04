/* Registered pass 97: WorldGen "Larva" lambda, WorldGen.cs 12896-12922.
 * Clears a 3x3 stand from GenVars.larvaX/Y, writes hive 225 under it, then
 * PlaceTile type 231 (Place3x3 floor-anchored, WorldGen.cs 43352-43354). */

#include "terraria/worldgen_pass_097_larva.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_THIN_ICE = 162,
    TR_TILE_HIVE = 225,
    TR_TILE_HONEY = 229,
    TR_TILE_LARVA = 231,
    TR_TILE_LIHZARD = 232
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

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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
    /* WorldGen.cs 12896-12922 has no secret-seed branch. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

int tr_worldgen_pass_097_larva(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t num166;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid_len <= TR_TILE_LIHZARD)
        return TR_WG_ERR_RANGE;
    if (sim->num_larva < 0 || sim->num_larva > TR_WG_LARVA_CAP)
        return TR_WG_ERR_OVERFLOW;

    w = sim->world;
    /* WorldGen.cs 12897: Main.tileSolid[229] = true. */
    sim->tile_solid[TR_TILE_HONEY] = 1;

    /* WorldGen.cs 12899-12917. */
    for (num166 = 0; num166 < sim->num_larva; num166 = cs_add(num166, 1)) {
        int32_t num167;
        int32_t num168;
        int32_t num169;
        int32_t x_hi;
        int32_t y_hi;

        num167 = sim->larva_x[num166];
        num168 = sim->larva_y[num166];
        x_hi = cs_add(num167, 1);
        y_hi = cs_add(num168, 1);
        for (num169 = cs_sub(num167, 1); num169 <= x_hi;
             num169 = cs_add(num169, 1)) {
            int32_t num170;

            for (num170 = cs_sub(num168, 2); num170 <= y_hi;
                 num170 = cs_add(num170, 1)) {
                size_t id;

                if (!in_array(w, num169, num170))
                    return TR_WG_ERR_RANGE;
                id = tr_tile_id(w, num169, num170);
                /* WorldGen.cs 12904-12912. */
                if (num170 != y_hi) {
                    set_active(w, id, 0);
                } else {
                    set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_TILE_HIVE;
                    set_slope(w, id, 0);
                    set_half(w, id, 0);
                }
            }
        }

        /* WorldGen.cs 12916: PlaceTile(num167, num168, 231, mute: true).
         * PlaceTile 231 is Place3x3 (WorldGen.cs 43352-43354). */
        rc = tr_worldgen_place_tile(sim, num167, num168, TR_TILE_LARVA, true,
                                    false, -1, 0);
        if (rc < 0)
            return rc;
    }

    /* WorldGen.cs 12919-12920. */
    sim->tile_solid[TR_TILE_LIHZARD] = 1;
    sim->tile_solid[TR_TILE_THIN_ICE] = 1;
    return TR_WG_OK;
}
