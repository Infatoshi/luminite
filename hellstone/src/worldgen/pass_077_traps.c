/* Registered pass 77: WorldGen "Traps" lambda, WorldGen.cs 11394-11485.
 * placeTrap (WorldGen.cs 4525-4916) and PlaceSandTrap (24545-24754). */

#include "terraria/worldgen_pass_077_traps.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

enum {
    TR_TILE_DART_TRAP = 137,
    TR_TILE_BOULDER = 138,
    TR_TILE_LIFE_CRYSTAL_BOULDER = 664,
    TR_TILE_PRESSURE_PLATE = 135,
    TR_TILE_INACTIVE_STONE = 130,
    TR_TILE_EXPLOSIVE = 141,
    TR_TILE_GEYSER = 443,
    TR_P77_X_PAD = 200,
    TR_P77_Y_BOTTOM_PAD = 210,
    TR_P77_TRAP_TRIES = 1150,
    TR_P77_SAND_TRIES = 20000,
    SITE_P77_TRAP_X = 7701,
    SITE_P77_TRAP_Y = 7702,
    SITE_P77_SAND_X = 7703,
    SITE_P77_SAND_Y = 7704,
    SITE_P77_TRAP_TYPE = 7705,
    SITE_P77_DART_Y_OFF = 7706,
    SITE_P77_DART_DIR = 7707,
    SITE_P77_PLATE_STYLE = 7708,
    SITE_P77_BOULDER_DRIFT = 7709,
    SITE_P77_EXP_DEPTH = 7710,
    SITE_P77_EXP_DRIFT = 7711,
    SITE_P77_EXP_FRAME = 7712,
    SITE_P77_GEYSER_STYLE = 7713,
    SITE_P77_SAND_W = 7714,
    SITE_P77_SAND_H = 7715,
    SITE_P77_TENTH_BOULDER = 7716
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & (TR_STATE_ACTIVE | TR_STATE_ACTUATED))
        == TR_STATE_ACTIVE;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int is_top_slope(const tr_world_t *w, size_t id)
{
    int32_t sl = slope_at(w, id);

    return sl == 1 || sl == 2;
}

static int is_bottom_slope(const tr_world_t *w, size_t id)
{
    int32_t sl = slope_at(w, id);

    return sl == 3 || sl == 4;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *out)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *out = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

/* WorldGen.cs PlaceSandTrap uses Main.tileSolid, the runtime table from the
 * boundary, not the static defaults. Thin ice 162 and rolling cactus 484 are
 * solid in the static table and not solid at this pass. */
static int rt_tile_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0)
        return 0;
    if (sim->tile_solid != NULL && type < sim->tile_solid_len)
        return sim->tile_solid[type] != 0;
    return tr_worldgen_tbl_solid(type);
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

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int call_place(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                      bool mute, bool forced, int32_t style)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, x, y, type, mute, forced, -1, style);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int call_kill(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    rc = tr_worldgen_kill_tile_basic(sim, x, y);
    if (rc < 0)
        return rc;
    if (rc == TR_WG_CS_EXCEPTION)
        return rc;
    return TR_WG_OK;
}

static void set_wire_red(tr_world_t *w, size_t id)
{
    w->state[id].bits |= TR_STATE_WIRE_RED;
}

/* WorldGen.cs 4686-4704 / 4808-4826 / 4857-4875: walk and set red wire. */
static int wire_trap_run(tr_world_t *w, int32_t x0, int32_t y0, int32_t x1,
                         int32_t y1)
{
    int32_t cx = x0;
    int32_t cy = y0;
    size_t id;
    int rc;

    while (cx != x1 || cy != y1) {
        rc = tile_id_at(w, cx, cy, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        if (cx > x1)
            cx = cs_sub(cx, 1);
        if (cx < x1)
            cx = cs_add(cx, 1);
        rc = tile_id_at(w, cx, cy, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        if (cy > y1)
            cy = cs_sub(cy, 1);
        if (cy < y1)
            cy = cs_add(cy, 1);
        rc = tile_id_at(w, cx, cy, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
    }
    return TR_WG_OK;
}

/* WorldGen.cs 4494-4504 IsTileNearby. */
static int is_tile_nearby(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t distance, int *found)
{
    const tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;

    *found = 0;
    for (i = cs_sub(x, distance); i <= cs_add(x, distance); i = cs_add(i, 1)) {
        for (j = cs_sub(y, distance); j <= cs_add(y, distance);
             j = cs_add(j, 1)) {
            if (tr_worldgen_in_world_sim(sim, i, j, 0) && in_array(w, i, j)) {
                size_t id = tr_tile_id(w, i, j);

                if (active_at(w, id) && (int32_t)w->tile_type[id] == type) {
                    *found = 1;
                    return TR_WG_OK;
                }
            }
        }
    }
    return TR_WG_OK;
}

static void clear_tile_fast(tr_world_t *w, size_t id)
{
    /* Tile.ClearTile: slope 0, half false, active false, actuated false. */
    w->state[id].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK
                           | TR_STATE_ACTIVE | TR_STATE_ACTUATED);
}

/* WorldGen.cs 4525-4916 placeTrap. *placed is the oracle bool. */
static int place_trap(tr_worldgen_sim_t *sim, int32_t x2, int32_t y2,
                      int32_t trap_type, int *placed)
{
    tr_world_t *w = sim->world;
    int32_t num = y2;
    double dx;
    double dy;
    int flag = 0;
    int flag2 = 0;
    int32_t type = trap_type;
    size_t id;
    size_t id_below;
    int nearby;
    int rc;
    int32_t draw;
    int blocked;

    *placed = 0;
    dx = (double)x2 - sim->shimmer_position.x;
    dy = (double)y2 - sim->shimmer_position.y;
    if (sqrt(dx * dx + dy * dy) < 100.0)
        return TR_WG_OK;

    while (tr_worldgen_solid_tile(sim, x2, num, 0) == 0) {
        num = cs_add(num, 1);
        if (num > cs_sub(max_y(sim), 10))
            return TR_WG_OK;
        if (num >= cs_sub(max_y(sim), 300))
            flag2 = 1;
    }
    num = cs_sub(num, 1);

    rc = is_tile_nearby(sim, x2, num, 70, 20, &nearby);
    if (rc != TR_WG_OK)
        return rc;
    if (nearby)
        return TR_WG_OK;

    rc = tile_id_at(w, x2, num, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] == 87u)
        return TR_WG_OK;
    if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
        flag = 1;

    /* WorldGen.cs 4566-4574 standard (non-remix) type pick. */
    if (type == -1) {
        rc = next_max_or_throw(&sim->gen_rand, 20, SITE_P77_TRAP_TYPE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            type = 2;
        else if (num > cs_add(sim->lava_line, 30)) {
            rc = next_max_or_throw(&sim->gen_rand, 6, SITE_P77_TRAP_TYPE, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw != 0)
                type = 3;
            else {
                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P77_TRAP_TYPE,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                type = draw;
            }
        } else {
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P77_TRAP_TYPE, &draw);
            if (rc != TR_WG_OK)
                return rc;
            type = draw;
        }
    }

    if (!tr_worldgen_in_world_sim(sim, x2, num, 3))
        return TR_WG_OK;
    if (flag && type != 3)
        return TR_WG_OK;
    if (flag2 && type != 3)
        return TR_WG_OK;

    blocked = 0;
    {
        int32_t ax;
        int32_t ay;

        for (ax = cs_sub(x2, 1); ax <= cs_add(x2, 1) && !blocked;
             ax = cs_add(ax, 1)) {
            for (ay = cs_sub(num, 2); ay <= num; ay = cs_add(ay, 1)) {
                rc = tile_id_at(w, ax, ay, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (nactive_at(w, id)) {
                    blocked = 1;
                    break;
                }
            }
        }
    }
    if (blocked)
        return TR_WG_OK;

    rc = tile_id_at(w, x2, cs_add(num, 1), &id_below);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id_below] == 48u || w->tile_type[id_below] == 232u)
        return TR_WG_OK;

    if (type == 1) {
        int32_t i;
        int32_t j;

        for (i = cs_sub(x2, 3); i <= cs_add(x2, 3); i = cs_add(i, 1)) {
            for (j = cs_sub(num, 3); j <= cs_add(num, 3); j = cs_add(j, 1)) {
                rc = tile_id_at(w, i, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[id] == 147u || w->tile_type[id] == 161u)
                    type = 0;
            }
        }
    }

    switch (type) {
    case 0: {
        int32_t num20 = x2;
        int32_t num21 = num;
        int32_t num22;
        int32_t num23;
        int32_t num24;
        int32_t num25;
        int32_t num26;
        int flag5 = 0;
        int flag6 = 0;
        int32_t style;

        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P77_DART_Y_OFF, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num21 = cs_sub(num21, draw);

        while (tr_worldgen_solid_tile(sim, num20, num21, 0) == 0) {
            rc = tile_id_at(w, num20, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_tile_sets_main_tile_cracked((int32_t)w->tile_type[id]))
                break;
            num20 = cs_sub(num20, 1);
            if (num20 < 0)
                return TR_WG_OK;
        }
        num22 = num20;
        num20 = x2;
        while (tr_worldgen_solid_tile(sim, num20, num21, 0) == 0) {
            rc = tile_id_at(w, num20, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_tile_sets_main_tile_cracked((int32_t)w->tile_type[id]))
                break;
            num20 = cs_add(num20, 1);
            if (num20 > max_x(sim))
                return TR_WG_OK;
        }
        num23 = num20;
        num24 = cs_sub(x2, num22);
        num25 = cs_sub(num23, x2);
        if (num24 > 5 && num24 < 50)
            flag5 = 1;
        if (num25 > 5 && num25 < 50)
            flag6 = 1;
        if (flag5 && tr_worldgen_solid_tile(sim, num22, cs_add(num21, 1), 0) == 0)
            flag5 = 0;
        if (flag6 && tr_worldgen_solid_tile(sim, num23, cs_add(num21, 1), 0) == 0)
            flag6 = 0;
        if (flag5) {
            rc = tile_id_at(w, num22, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
                flag5 = 0;
            rc = tile_id_at(w, num22, cs_add(num21, 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
                flag5 = 0;
        }
        if (flag6) {
            rc = tile_id_at(w, num23, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
                flag6 = 0;
            rc = tile_id_at(w, num23, cs_add(num21, 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
                flag6 = 0;
        }

        num26 = 0;
        if (flag5 && flag6) {
            num26 = 1;
            num20 = num22;
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P77_DART_DIR, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                num20 = num23;
                num26 = -1;
            }
        } else if (flag6) {
            num20 = num23;
            num26 = -1;
        } else {
            if (!flag5) {
                sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
                return TR_WG_OK;
            }
            num20 = num22;
            num26 = 1;
        }

        rc = tile_id_at(w, num20, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[id] == 190u) {
            sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
            return TR_WG_OK;
        }

        rc = tile_id_at(w, x2, num, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] > 0)
            style = 2;
        else {
            rc = next_range_or_throw(&sim->gen_rand, 2, 4, SITE_P77_PLATE_STYLE,
                                     &style);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = call_place(sim, x2, num, TR_TILE_PRESSURE_PLATE, true, true, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_kill(sim, num20, num21);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, num20, num21, TR_TILE_DART_TRAP, true, true, 0);
        if (rc != TR_WG_OK)
            return rc;
        if (num26 == 1) {
            rc = tile_id_at(w, num20, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->state[id].frame_x = (int16_t)(w->state[id].frame_x + 18);
        }
        rc = wire_trap_run(w, x2, num, num20, num21);
        if (rc != TR_WG_OK)
            return rc;
        sim->trap_diag[type][1] = cs_add(sim->trap_diag[type][1], 1);
        *placed = 1;
        return TR_WG_OK;
    }
    case 1: {
        int32_t num3 = x2;
        int32_t num4 = cs_sub(num, 8);
        int flag3 = 1;
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t num9;
        int32_t boulder_type;

        rc = next_range_or_throw(&sim->gen_rand, -1, 2, SITE_P77_BOULDER_DRIFT,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        num3 = cs_add(num3, draw);

        rc = is_tile_nearby(sim, num3, num4, 138, 10, &nearby);
        if (rc != TR_WG_OK)
            return rc;
        if (nearby)
            return TR_WG_OK;
        rc = is_tile_nearby(sim, num3, num4, 664, 10, &nearby);
        if (rc != TR_WG_OK)
            return rc;
        if (nearby)
            return TR_WG_OK;
        rc = is_tile_nearby(sim, num3, num4, 665, 10, &nearby);
        if (rc != TR_WG_OK)
            return rc;
        if (nearby)
            return TR_WG_OK;

        while (flag3) {
            int flag4 = 1;
            int32_t num5 = 0;
            int32_t m;
            int32_t n;

            for (m = cs_sub(num3, 2); m <= cs_add(num3, 3); m = cs_add(m, 1)) {
                for (n = num4; n <= cs_add(num4, 3); n = cs_add(n, 1)) {
                    if (tr_worldgen_solid_tile(sim, m, n, 0) == 0)
                        flag4 = 0;
                    rc = tile_id_at(w, m, n, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, id)) {
                        if (w->tile_type[id] == 226u) {
                            sim->trap_diag[type][0]
                                = cs_add(sim->trap_diag[type][0], 1);
                            return TR_WG_OK;
                        }
                        if (w->tile_type[id] == 0u || w->tile_type[id] == 1u
                            || w->tile_type[id] == 59u)
                            num5 = cs_add(num5, 1);
                    }
                }
            }
            num4 = cs_sub(num4, 1);
            if ((double)num4 < sim->main_world_surface) {
                sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
                return TR_WG_OK;
            }
            if (flag4 && num5 > 2)
                flag3 = 0;
        }

        if (cs_sub(num, num4) <= 5 || cs_sub(num, num4) >= 40) {
            sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
            return TR_WG_OK;
        }

        for (num6 = num3; num6 <= cs_add(num3, 1); num6 = cs_add(num6, 1)) {
            for (num7 = num4; num7 <= num; num7 = cs_add(num7, 1)) {
                rc = call_kill(sim, num6, num7);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num8 = cs_sub(num3, 2); num8 <= cs_add(num3, 3);
             num8 = cs_add(num8, 1)) {
            for (num9 = cs_sub(num4, 2); num9 <= cs_add(num4, 3);
                 num9 = cs_add(num9, 1)) {
                if (tr_worldgen_solid_tile(sim, num8, num9, 0)) {
                    rc = tile_id_at(w, num8, num9, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->tile_type[id] = 1;
                }
            }
        }

        rc = is_tile_nearby(sim, num3, num4, 21, 4, &nearby);
        if (rc != TR_WG_OK)
            return rc;
        if (nearby) {
            sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
            return TR_WG_OK;
        }
        rc = is_tile_nearby(sim, num3, num4, 467, 4, &nearby);
        if (rc != TR_WG_OK)
            return rc;
        if (nearby) {
            sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
            return TR_WG_OK;
        }

        rc = call_place(sim, x2, num, TR_TILE_PRESSURE_PLATE, true, true, 7);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, num3, cs_add(num4, 2), TR_TILE_INACTIVE_STONE, true,
                        false, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, cs_add(num3, 1), cs_add(num4, 2),
                        TR_TILE_INACTIVE_STONE, true, false, 0);
        if (rc != TR_WG_OK)
            return rc;
        /* WorldGen.cs 4791-4794. */
        boulder_type = TR_TILE_BOULDER;
        if (sim->identity.tenth_anniversary || sim->identity.no_traps) {
            rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P77_TENTH_BOULDER,
                                   &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                boulder_type = TR_TILE_LIFE_CRYSTAL_BOULDER;
        }
        rc = call_place(sim, cs_add(num3, 1), cs_add(num4, 1), boulder_type,
                        true, false, 0);
        if (rc != TR_WG_OK)
            return rc;

        num4 = cs_add(num4, 2);
        rc = tile_id_at(w, num3, num4, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        rc = tile_id_at(w, cs_add(num3, 1), num4, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        num4 = cs_add(num4, 1);
        rc = call_place(sim, num3, num4, TR_TILE_INACTIVE_STONE, true, false, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, cs_add(num3, 1), num4, TR_TILE_INACTIVE_STONE, true,
                        false, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num3, num4, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        rc = tile_id_at(w, cs_add(num3, 1), num4, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        rc = call_place(sim, num3, cs_add(num4, 1), TR_TILE_INACTIVE_STONE, true,
                        false, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, cs_add(num3, 1), cs_add(num4, 1),
                        TR_TILE_INACTIVE_STONE, true, false, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num3, cs_add(num4, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);
        rc = tile_id_at(w, cs_add(num3, 1), cs_add(num4, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_wire_red(w, id);

        rc = wire_trap_run(w, x2, num, num3, num4);
        if (rc != TR_WG_OK)
            return rc;
        sim->trap_diag[type][1] = cs_add(sim->trap_diag[type][1], 1);
        *placed = 1;
        return TR_WG_OK;
    }
    case 2: {
        int32_t num12;
        int32_t num13 = x2;
        int32_t num14 = num;
        int32_t num15;
        int32_t num16;
        int32_t num17;
        int32_t plate_style;

        rc = next_range_or_throw(&sim->gen_rand, 4, 7, SITE_P77_EXP_DEPTH,
                                 &num12);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, -1, 2, SITE_P77_EXP_DRIFT,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        num13 = cs_add(num13, draw);

        for (num15 = 0; num15 < num12; num15 = cs_add(num15, 1)) {
            num14 = cs_add(num14, 1);
            if (tr_worldgen_solid_tile(sim, num13, num14, 0) == 0) {
                sim->trap_diag[type][0] = cs_add(sim->trap_diag[type][0], 1);
                return TR_WG_OK;
            }
        }
        for (num16 = cs_sub(num13, 2); num16 <= cs_add(num13, 2);
             num16 = cs_add(num16, 1)) {
            for (num17 = cs_sub(num14, 2); num17 <= cs_add(num14, 2);
                 num17 = cs_add(num17, 1)) {
                if (tr_worldgen_solid_tile(sim, num16, num17, 0) == 0)
                    return TR_WG_OK;
            }
        }

        rc = call_kill(sim, num13, num14);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num13, num14, &id);
        if (rc != TR_WG_OK)
            return rc;
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)TR_TILE_EXPLOSIVE;
        w->state[id].frame_x = 0;
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P77_EXP_FRAME, &draw);
        if (rc != TR_WG_OK)
            return rc;
        w->state[id].frame_y = (int16_t)(18 * draw);
        rc = next_range_or_throw(&sim->gen_rand, 2, 4, SITE_P77_PLATE_STYLE,
                                 &plate_style);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_place(sim, x2, num, TR_TILE_PRESSURE_PLATE, true, true,
                        plate_style);
        if (rc != TR_WG_OK)
            return rc;
        rc = wire_trap_run(w, x2, num, num13, num14);
        if (rc != TR_WG_OK)
            return rc;
        sim->trap_diag[type][1] = cs_add(sim->trap_diag[type][1], 1);
        /* WorldGen.cs 4877-4878: case 2 breaks then placeTrap returns false. */
        return TR_WG_OK;
    }
    case 3: {
        int32_t k;
        int32_t num2;
        int32_t l;

        rc = tile_id_at(w, cs_add(x2, 1), num, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            return TR_WG_OK;
        rc = tile_id_at(w, x2, num, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->liquid[id].amount > 0 && !tr_worldgen_tile_lava(w, id))
            return TR_WG_OK;
        for (k = x2; k <= cs_add(x2, 1); k = cs_add(k, 1)) {
            if (tr_worldgen_solid_tile(sim, k, cs_add(num, 1), 0) == 0)
                return TR_WG_OK;
        }
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P77_GEYSER_STYLE, &num2);
        if (rc != TR_WG_OK)
            return rc;
        for (l = 0; l < 2; l = cs_add(l, 1)) {
            rc = tile_id_at(w, cs_add(x2, l), num, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = (uint16_t)TR_TILE_GEYSER;
            w->state[id].frame_x = (int16_t)(18 * l + 36 * num2);
            w->state[id].frame_y = 0;
        }
        *placed = 1;
        return TR_WG_OK;
    }
    default:
        break;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 24545-24754 PlaceSandTrap. */
static int place_sand_trap(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int *placed)
{
    tr_world_t *w = sim->world;
    int32_t num = 6;
    int32_t num2 = 4;
    int32_t num3 = 25;
    int32_t k;
    int32_t underworld = cs_sub(max_y(sim), 200);
    size_t id;
    uint16_t type_ik;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t l;
    int32_t m;
    int32_t n;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    double num13;
    int32_t num14;
    int32_t num15;
    int32_t num16;
    int32_t num17;
    int32_t num18;
    int32_t num20;
    int32_t num22;
    int rc;

    *placed = 0;
    for (k = j; ; k = cs_add(k, 1)) {
        rc = tile_id_at(w, i, k, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) || k >= underworld)
            break;
    }

    type_ik = w->tile_type[id];
    if (!rt_tile_solid(sim, (int32_t)type_ik)
        || (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0
        || is_top_slope(w, id))
        return TR_WG_OK;
    if ((type_ik != 53u && type_ik != 397u && type_ik != 396u)
        || (w->wall_type[id] != 216u && w->wall_type[id] != 187u))
        return TR_WG_OK;

    k = cs_sub(k, 1);
    num4 = -1;
    rc = next_range_or_throw(&sim->gen_rand, 6, 12, SITE_P77_SAND_W, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 6, 14, SITE_P77_SAND_H, &num6);
    if (rc != TR_WG_OK)
        return rc;

    for (l = cs_sub(i, num3); l <= cs_add(i, num3); l = cs_add(l, 1)) {
        for (m = cs_sub(k, num3); m < cs_add(k, num3); m = cs_add(m, 1)) {
            uint16_t tt;

            rc = tile_id_at(w, l, m, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((w->state[id].bits & TR_STATE_WIRE_RED) != 0)
                return TR_WG_OK;
            tt = w->tile_type[id];
            if (tr_tile_sets_basic_chest((int32_t)tt))
                return TR_WG_OK;
            if (tr_tile_sets_paintings((int32_t)tt))
                return TR_WG_OK;
            if (tt == 10u || tt == 19u || tt == 15u || tt == 219u)
                return TR_WG_OK;
        }
    }

    for (n = cs_sub(i, 2); n <= cs_add(i, 2); n = cs_add(n, 1)) {
        for (num7 = cs_add(k, 1); num7 <= cs_add(k, 3); num7 = cs_add(num7, 1)) {
            rc = tile_id_at(w, n, num7, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id)
                || !rt_tile_solid(sim, (int32_t)w->tile_type[id]))
                return TR_WG_OK;
        }
    }

    rc = tile_id_at(w, i, cs_add(k, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id] == 162u)
        return TR_WG_OK;

    for (num8 = k; num8 > cs_sub(k, 30); num8 = cs_sub(num8, 1)) {
        rc = tile_id_at(w, i, num8, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id)) {
            if (w->tile_type[id] == 396u) {
                num4 = num8;
                break;
            }
            return TR_WG_OK;
        }
    }
    if (num4 <= -1)
        return TR_WG_OK;
    if (cs_sub(k, num4) < cs_add(num6, num2))
        return TR_WG_OK;

    num9 = 0;
    num10 = (k + num4) / 2;
    for (num11 = cs_sub(i, num5); num11 <= cs_add(i, num5);
         num11 = cs_add(num11, 1)) {
        rc = tile_id_at(w, num11, num10, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) && rt_tile_solid(sim, (int32_t)w->tile_type[id]))
            return TR_WG_OK;
        for (num12 = cs_sub(num4, num6); num12 <= num4; num12 = cs_add(num12, 1)) {
            rc = tile_id_at(w, num11, num12, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)) {
                uint16_t tt = w->tile_type[id];

                if (tr_tile_sets_ore((int32_t)tt) || tt == 404u)
                    return TR_WG_OK;
                if (rt_tile_solid(sim, (int32_t)tt))
                    num9 = cs_add(num9, 1);
            }
        }
    }

    num13 = (double)((num5 * 2 + 1) * (num6 + 1)) * 0.75;
    if ((double)num9 < num13)
        return TR_WG_OK;

    for (num14 = cs_sub(i, cs_add(num5, 1)); num14 <= cs_add(i, cs_add(num5, 1));
         num14 = cs_add(num14, 1)) {
        for (num15 = cs_sub(num4, num6); num15 <= num4; num15 = cs_add(num15, 1)) {
            int flag_solid;

            rc = tile_id_at(w, num14, num15, &id);
            if (rc != TR_WG_OK)
                return rc;
            flag_solid = active_at(w, id)
                && rt_tile_solid(sim, (int32_t)w->tile_type[id]);
            if (num15 == num4) {
                w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                if (!flag_solid) {
                    w->state[id].bits |= TR_STATE_ACTIVE;
                    w->tile_type[id] = 396;
                }
            } else if (num15 == cs_sub(num4, num6)) {
                size_t id_above;

                clear_tile_fast(w, id);
                w->state[id].bits |= TR_STATE_ACTIVE;
                rc = tile_id_at(w, num14, cs_sub(num15, 1), &id_above);
                if (rc != TR_WG_OK)
                    return rc;
                if (flag_solid && active_at(w, id_above)
                    && rt_tile_solid(sim, (int32_t)w->tile_type[id_above]))
                    w->tile_type[id] = 397;
                else
                    w->tile_type[id] = 396;
            } else if (num14 == cs_sub(i, cs_add(num5, 1))
                       || num14 == cs_add(i, cs_add(num5, 1))) {
                if (!flag_solid) {
                    clear_tile_fast(w, id);
                    w->state[id].bits |= TR_STATE_ACTIVE;
                    w->tile_type[id] = 396;
                } else {
                    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                }
            } else {
                clear_tile_fast(w, id);
                w->state[id].bits |= TR_STATE_ACTIVE;
                w->tile_type[id] = 53;
            }
        }
    }

    for (num16 = (int32_t)((double)num4 - (double)num6 * 0.666);
         (double)num16 <= (double)num4 - (double)num6 * 0.333;
         num16 = cs_add(num16, 1)) {
        size_t id_left;
        size_t id_right;

        rc = tile_id_at(w, cs_sub(i, cs_add(num5, 2)), num16, &id_left);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, cs_add(i, cs_add(num5, 2)), num16, &id_right);
        if (rc != TR_WG_OK)
            return rc;

        if ((double)num16 < (double)num4 - (double)num6 * 0.4) {
            if (is_bottom_slope(w, id_left))
                w->state[id_left].bits &= ~TR_STATE_SLOPE_MASK;
        } else if ((double)num16 > (double)num4 - (double)num6 * 0.6) {
            if (is_top_slope(w, id_left))
                w->state[id_left].bits &= ~TR_STATE_SLOPE_MASK;
            w->state[id_left].bits &= ~TR_STATE_HALF_BLOCK;
        } else {
            w->state[id_left].bits &= ~TR_STATE_HALF_BLOCK;
            w->state[id_left].bits &= ~TR_STATE_SLOPE_MASK;
        }

        if (!active_at(w, id_left)
            || !rt_tile_solid(sim, (int32_t)w->tile_type[id_left])) {
            w->state[id_left].bits |= TR_STATE_ACTIVE;
            w->tile_type[id_left] = 396;
        }
        if (!active_at(w, id_right)
            || !rt_tile_solid(sim, (int32_t)w->tile_type[id_right])) {
            w->state[id_right].bits |= TR_STATE_ACTIVE;
            w->tile_type[id_right] = 396;
        }
    }

    for (num17 = cs_sub(num4, num6); num17 <= num4; num17 = cs_add(num17, 1)) {
        size_t id1;
        size_t id2;
        size_t id3;
        size_t id4;

        rc = tile_id_at(w, cs_sub(i, cs_add(num5, 2)), num17, &id1);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, cs_sub(i, cs_add(num5, 1)), num17, &id2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, cs_add(cs_sub(i, num5), 1), num17, &id3);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, cs_add(cs_sub(i, num5), 2), num17, &id4);
        if (rc != TR_WG_OK)
            return rc;
        w->state[id1].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
        w->state[id2].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
        w->state[id3].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
        w->state[id4].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
    }

    for (num18 = cs_sub(i, cs_add(num5, 1)); num18 < cs_add(i, cs_add(num5, 1));
         num18 = cs_add(num18, 1)) {
        int32_t num19 = cs_sub(k, cs_add(num6, 1));

        rc = tile_id_at(w, num18, num19, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (is_bottom_slope(w, id))
            w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    }

    rc = call_kill(sim, cs_sub(i, 2), k);
    if (rc != TR_WG_OK)
        return rc;
    rc = call_kill(sim, cs_sub(i, 1), k);
    if (rc != TR_WG_OK)
        return rc;
    rc = call_kill(sim, cs_add(i, 1), k);
    if (rc != TR_WG_OK)
        return rc;
    rc = call_kill(sim, cs_add(i, 2), k);
    if (rc != TR_WG_OK)
        return rc;
    rc = call_place(sim, i, k, TR_TILE_PRESSURE_PLATE, true, false, 7);
    if (rc != TR_WG_OK)
        return rc;

    for (num20 = cs_sub(i, num5); num20 <= cs_add(i, num5);
         num20 = cs_add(num20, 1)) {
        int32_t num21 = k;
        double d20 = (double)num20;
        double di = (double)i;
        double dn5 = (double)num5;

        if (d20 < di - dn5 * 0.8 || d20 > di + dn5 * 0.8)
            num21 = cs_sub(k, 3);
        else if (d20 < di - dn5 * 0.6 || d20 > di + dn5 * 0.6)
            num21 = cs_sub(k, 2);
        else if (d20 < di - dn5 * 0.4 || d20 > di + dn5 * 0.4)
            num21 = cs_sub(k, 1);

        for (num22 = num4; num22 <= k; num22 = cs_add(num22, 1)) {
            rc = tile_id_at(w, num20, num22, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (num20 == i && num22 <= k)
                w->state[id].bits |= TR_STATE_WIRE_RED;
            if (active_at(w, id)
                && rt_tile_solid(sim, (int32_t)w->tile_type[id])) {
                if (num22 < cs_add(num4, cs_sub(num, 4))) {
                    w->state[id].bits |= TR_STATE_ACTUATOR;
                    w->state[id].bits |= TR_STATE_WIRE_RED;
                } else if (num22 < num21) {
                    rc = call_kill(sim, num20, num22);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    *placed = 1;
    return TR_WG_OK;
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL)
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
    /* WorldGen.cs 11395/11402-11405 secret-seed branches fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_worldgen_pass_077_traps(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_tile_x;
    int32_t max_tile_y;
    double num377;
    int32_t num378;
    int32_t num385;
    int32_t x_lo;
    int32_t x_hi;
    int32_t y_lo;
    int32_t y_hi;
    int32_t sand_x_lo;
    int32_t sand_x_hi;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_tile_x = max_x(sim);
    max_tile_y = max_y(sim);
    if (max_tile_x > w->width || max_tile_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 11400-11405: num377 = maxTilesX * 0.05; getGood * 1.5. */
    num377 = (double)max_tile_x * 0.05;
    if (sim->identity.for_the_worthy)
        num377 *= 1.5;
    x_lo = TR_P77_X_PAD;
    x_hi = cs_sub(max_tile_x, TR_P77_X_PAD);
    y_lo = (int32_t)sim->main_world_surface;
    y_hi = cs_sub(max_tile_y, TR_P77_Y_BOTTOM_PAD);

    for (num378 = 0; (double)num378 < num377; num378 = cs_add(num378, 1)) {
        int32_t num379;

        for (num379 = 0; num379 < TR_P77_TRAP_TRIES; num379 = cs_add(num379, 1)) {
            int32_t num382;
            int32_t num383;
            size_t id;
            int placed = 0;

            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P77_TRAP_X,
                                     &num382);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P77_TRAP_Y,
                                     &num383);
            if (rc != TR_WG_OK)
                return rc;
            while (tr_worldgen_ocean_depths(sim, num382, num383)) {
                rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi,
                                         SITE_P77_TRAP_X, &num382);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi,
                                         SITE_P77_TRAP_Y, &num383);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = tile_id_at(w, num382, num383, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->wall_type[id] == 0) {
                rc = place_trap(sim, num382, num383, -1, &placed);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (placed)
                break;
        }
    }

    /* WorldGen.cs 11452-11456: num377 = maxTilesX * 0.003; getGood * 1.5. */
    num377 = (double)max_tile_x * 0.003;
    if (sim->identity.for_the_worthy)
        num377 *= 1.5;
    sand_x_lo = (int32_t)((double)max_tile_x * 0.15);
    sand_x_hi = (int32_t)((double)max_tile_x * 0.85);
    y_lo = cs_add((int32_t)sim->main_world_surface, 20);

    for (num385 = 0; (double)num385 < num377; num385 = cs_add(num385, 1)) {
        int32_t num386;

        for (num386 = 0; num386 < TR_P77_SAND_TRIES; num386 = cs_add(num386, 1)) {
            int32_t num387;
            int32_t num388;
            size_t id;
            int placed = 0;

            rc = next_range_or_throw(&sim->gen_rand, sand_x_lo, sand_x_hi,
                                     SITE_P77_SAND_X, &num387);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P77_SAND_Y,
                                     &num388);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num387, num388, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->wall_type[id] == 187u) {
                rc = place_sand_trap(sim, num387, num388, &placed);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (placed)
                break;
        }
    }

    return TR_WG_OK;
}
