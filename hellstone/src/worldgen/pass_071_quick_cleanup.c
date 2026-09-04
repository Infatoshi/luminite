/* Registered pass 71: WorldGen "Quick Cleanup" lambda, WorldGen.cs 10870-10947.
 * Whole-world sweep to convert/clear stray sloped sand, walls, and invalid slopes.
 * Secret seeds are unsupported and fail closed. */

#include "terraria/worldgen_pass_071_quick_cleanup.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    SITE_P71_SAND = 7100
};

static inline int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t cs_sub(int32_t a, int32_t b)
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
    /* WorldGen.cs 10872-10873: notTheBees and other secret-seed branches fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static inline uint8_t tile_slope(const tr_world_t *w, size_t id)
{
    return (uint8_t)((w->state[id].bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static inline int tile_top_slope(const tr_world_t *w, size_t id)
{
    /* Tile.cs 246-253: byte b = slope(); return (b != 1) ? (b == 2) : true; */
    uint8_t b = tile_slope(w, id);
    return (b == 1 || b == 2);
}

static inline int tile_bottom_slope(const tr_world_t *w, size_t id)
{
    /* Tile.cs 255-262: byte b = slope(); return (b != 3) ? (b == 4) : true; */
    uint8_t b = tile_slope(w, id);
    return (b == 3 || b == 4);
}

static inline int tile_half_brick(const tr_world_t *w, size_t id)
{
    /* Tile.cs 465: (sTileHeader & 0x400) == 1024 */
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static inline void liquid_lava(tr_liquid_t *liq, int on)
{
    /* Tile.cs 292-298 */
    if (on) {
        uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
        liq->flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_LAVA);
    } else {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~UINT8_C(1));
    }
}

int tr_worldgen_pass_071_quick_cleanup(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10875-10876: Main.tileSolid[137] = false; Main.tileSolid[130] = false; */
    if (sim->tile_solid == NULL || sim->tile_solid_len <= 137)
        return TR_WG_ERR_INVAL;
    sim->tile_solid[137] = 0;
    sim->tile_solid[130] = 0;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10877: for (int num453 = 20; num453 < Main.maxTilesX - 20; num453++) */
    for (int32_t num453 = 20; num453 < cs_sub(max_x, 20); num453 = cs_add(num453, 1)) {
        /* WorldGen.cs 10878: for (int num454 = 20; num454 < Main.maxTilesY - 20; num454++) */
        for (int32_t num454 = 20; num454 < cs_sub(max_y, 20); num454 = cs_add(num454, 1)) {
            size_t id = tr_tile_id(w, num453, num454);

            /* Section 1: WorldGen.cs 10879-10890 */
            if ((double)num454 < sim->main_world_surface
                && tr_worldgen_ocean_depths(sim, num453, num454)
                && w->tile_type[id] == 53
                && (w->state[id].bits & TR_STATE_ACTIVE) != 0) {

                /* WorldGen.cs 10880-10881 */
                if (tile_bottom_slope(w, id)) {
                    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                }

                /* WorldGen.cs 10883-10889 */
                for (int32_t num455 = cs_add(num454, 1); ; num455 = cs_add(num455, 1)) {
                    int32_t rnd = tr_rng_next_range(&sim->gen_rand, 4, 7, SITE_P71_SAND);
                    if (num455 >= cs_add(num454, rnd))
                        break;

                    if (cs_add(num455, 2) >= max_y)
                        break;

                    size_t id_p0 = tr_tile_id(w, num453, num455);
                    if ((w->state[id_p0].bits & TR_STATE_ACTIVE) != 0
                        && (w->tile_type[id_p0] == 397 || w->tile_type[id_p0] == 53))
                        break;

                    size_t id_p1 = tr_tile_id(w, num453, cs_add(num455, 1));
                    if ((w->state[id_p1].bits & TR_STATE_ACTIVE) != 0
                        && (w->tile_type[id_p1] == 397 || w->tile_type[id_p1] == 53 || w->tile_type[id_p1] == 495))
                        break;

                    size_t id_p2 = tr_tile_id(w, num453, cs_add(num455, 2));
                    if ((w->state[id_p2].bits & TR_STATE_ACTIVE) != 0
                        && (w->tile_type[id_p2] == 397 || w->tile_type[id_p2] == 53 || w->tile_type[id_p2] == 495))
                        break;

                    w->tile_type[id_p0] = 0;
                    w->state[id_p0].bits |= TR_STATE_ACTIVE;
                    w->state[id_p0].bits &= ~TR_STATE_HALF_BLOCK;
                    w->state[id_p0].bits &= ~TR_STATE_SLOPE_MASK;
                }
            }

            /* Section 2: WorldGen.cs 10892-10905 */
            if (w->wall_type[id] == 187 || w->wall_type[id] == 216) {
                uint16_t t = w->tile_type[id];
                if (t == 59 || t == 123 || t == 224) {
                    w->tile_type[id] = 397;
                    t = 397;
                }
                if (t == 368 || t == 367) {
                    w->tile_type[id] = 397;
                }

                if ((double)num454 <= sim->main_rock_layer) {
                    w->liquid[id].amount = 0;
                } else if (w->liquid[id].amount > 0) {
                    w->liquid[id].amount = UINT8_MAX;
                    liquid_lava(&w->liquid[id], 1);
                }
            }

            /* Section 3: WorldGen.cs 10907-10924 */
            if ((double)num454 < sim->main_world_surface
                && (w->state[id].bits & TR_STATE_ACTIVE) != 0
                && w->tile_type[id] == 53) {
                int32_t num454_p1 = cs_add(num454, 1);
                size_t id_below = tr_tile_id(w, num453, num454_p1);
                if (w->wall_type[id_below] == 0
                    && !tr_worldgen_solid_tile(sim, num453, num454_p1, 0)) {
                    uint16_t num456 = 0;
                    int32_t num457 = 3;
                    for (int32_t num458 = cs_sub(num453, num457);
                         num458 <= cs_add(num453, num457);
                         num458 = cs_add(num458, 1)) {
                        for (int32_t num459 = cs_sub(num454, num457);
                             num459 <= cs_add(num454, num457);
                             num459 = cs_add(num459, 1)) {
                            size_t id_scan = tr_tile_id(w, num458, num459);
                            if (w->wall_type[id_scan] > 0) {
                                num456 = w->wall_type[id_scan];
                                break;
                            }
                        }
                    }
                    if (num456 > 0) {
                        w->wall_type[id_below] = num456;
                        if (w->wall_type[id] == 0)
                            w->wall_type[id] = num456;
                    }
                }
            }

            /* Section 4: WorldGen.cs 10926-10945 */
            uint16_t type4 = w->tile_type[id];
            if (type4 != 19 && tr_tile_can_be_cleared_during_generation((int32_t)type4)) {
                if (tile_top_slope(w, id) || tile_half_brick(w, id)) {
                    if (type4 != 225 || !tile_half_brick(w, id)) {
                        if (!tr_worldgen_solid_tile(sim, num453, cs_add(num454, 1), 0))
                            w->state[id].bits &= ~TR_STATE_ACTIVE;

                        size_t id_r = tr_tile_id(w, cs_add(num453, 1), num454);
                        size_t id_l = tr_tile_id(w, cs_sub(num453, 1), num454);
                        if (w->tile_type[id_r] == 137 || w->tile_type[id_l] == 137)
                            w->state[id].bits &= ~TR_STATE_ACTIVE;
                    }
                } else if (tile_bottom_slope(w, id)) {
                    if (!tr_worldgen_solid_tile(sim, num453, cs_sub(num454, 1), 0))
                        w->state[id].bits &= ~TR_STATE_ACTIVE;

                    size_t id_r = tr_tile_id(w, cs_add(num453, 1), num454);
                    size_t id_l = tr_tile_id(w, cs_sub(num453, 1), num454);
                    if (w->tile_type[id_r] == 137 || w->tile_type[id_l] == 137)
                        w->state[id].bits &= ~TR_STATE_ACTIVE;
                }
            }
        }
    }

    return TR_WG_OK;
}
