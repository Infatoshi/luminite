/* Registered pass 68: WorldGen "Cave Walls" lambda.
 * Oracle:
 *   WorldGen.cs:10740-10850 (AddGenerationPass "Cave Walls")
 *   WorldGen.cs:92-140      (Spread.Wall)
 *   WorldGen.cs:142-230     (Spread.Wall2)
 *   WorldGen.cs:4943-5018   (countTiles, nextCount)
 */

#include "terraria/worldgen_pass_068_cave_walls.h"

#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    SITE_P68_X = 68000,
    SITE_P68_Y = 68001,
    SITE_P68_RETRY_X = 68002,
    SITE_P68_RETRY_Y = 68003,
    SITE_P68_WALL_CHOICE2 = 68004,
    SITE_P68_WALL_CHOICE4 = 68005,
    SITE_P68_JUNGLE_X = 68006,
    SITE_P68_JUNGLE_Y = 68007,
    SITE_P68_JUNGLE_RETRY_X = 68008,
    SITE_P68_JUNGLE_RETRY_Y = 68009
};

static inline int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static inline int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static inline int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int map_index(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                     size_t *out)
{
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    if (x < 0 || x >= max_x || y < 0 || y >= max_y)
        return TR_WG_ERR_RANGE;
    *out = (size_t)y * (size_t)max_x + (size_t)x;
    if (*out >= (size_t)TR_SPIDER_MAP_BITS)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static inline int bit_get(const uint8_t *bits, size_t idx)
{
    return (bits[idx / 8u] & (uint8_t)(1u << (idx % 8u))) != 0;
}

static inline void bit_set(uint8_t *bits, size_t idx)
{
    bits[idx / 8u] = (uint8_t)(bits[idx / 8u] | (uint8_t)(1u << (idx % 8u)));
}

static int map_has(const tr_worldgen_sim_t *sim, const uint8_t *bits, int32_t x,
                   int32_t y, int *has)
{
    size_t idx;
    int rc;

    rc = map_index(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    *has = bit_get(bits, idx);
    return TR_WG_OK;
}

static int map_add(const tr_worldgen_sim_t *sim, uint8_t *bits, int32_t x,
                   int32_t y)
{
    size_t idx;
    int rc;

    rc = map_index(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    bit_set(bits, idx);
    return TR_WG_OK;
}

static void map_clear(uint8_t *bits, const tr_worldgen_sim_t *sim)
{
    size_t n;

    n = ((size_t)sim->identity.max_tiles_x * (size_t)sim->identity.max_tiles_y + 7u) / 8u;
    if (n > (size_t)TR_SPIDER_MAP_BYTES)
        n = (size_t)TR_SPIDER_MAP_BYTES;
    memset(bits, 0, n);
}

/* WorldGen.Spread.Wall. WorldGen.cs:92-140. */
int tr_worldgen_spread_wall(tr_worldgen_sim_t *sim,
                            tr_worldgen_cave_walls_workspace_t *ws,
                            int32_t x, int32_t y, int32_t wall_type)
{
    tr_world_t *w;
    int32_t list_n;
    int32_t list2_n;
    int32_t head;
    uint16_t wall;
    int rc;

    if (sim == NULL || sim->world == NULL || ws == NULL)
        return TR_WG_ERR_INVAL;
    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;

    w = sim->world;
    wall = (uint16_t)wall_type;
    map_clear(ws->vis, sim);
    list2_n = 1;
    ws->list2_x[0] = x;
    ws->list2_y[0] = y;

    while (list2_n > 0) {
        int32_t i;

        if (list2_n > TR_SPIDER_BFS_QCAP)
            return TR_WG_ERR_OVERFLOW;
        for (i = 0; i < list2_n; i = cs_add(i, 1)) {
            ws->list_x[i] = ws->list2_x[i];
            ws->list_y[i] = ws->list2_y[i];
        }
        list_n = list2_n;
        list2_n = 0;
        head = 0;

        while (head < list_n) {
            int32_t px;
            int32_t py;
            size_t id;
            int solid;
            int32_t nx[4];
            int32_t ny[4];
            int k;

            px = ws->list_x[head];
            py = ws->list_y[head];
            head = cs_add(head, 1);

            if (!tr_worldgen_in_world_sim(sim, px, py, 1))
                continue;

            rc = map_add(sim, ws->vis, px, py);
            if (rc != TR_WG_OK)
                return rc;

            if (!in_array(w, px, py))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, px, py);

            solid = tr_worldgen_solid_tile(sim, px, py, 0);
            if (solid < 0)
                return solid;

            if (solid || w->wall_type[id] != 0) {
                if (active_at(w, id) && w->wall_type[id] == 0)
                    w->wall_type[id] = wall;
                continue;
            }

            w->wall_type[id] = wall;

            nx[0] = cs_sub(px, 1);
            ny[0] = py;
            nx[1] = cs_add(px, 1);
            ny[1] = py;
            nx[2] = px;
            ny[2] = cs_sub(py, 1);
            nx[3] = px;
            ny[3] = cs_add(py, 1);

            for (k = 0; k < 4; k = cs_add(k, 1)) {
                int seen = 0;

                rc = map_has(sim, ws->vis, nx[k], ny[k], &seen);
                if (rc == TR_WG_ERR_RANGE) {
                    seen = 0;
                    rc = TR_WG_OK;
                }
                if (rc != TR_WG_OK)
                    return rc;
                if (seen)
                    continue;

                if (list2_n >= TR_SPIDER_BFS_QCAP)
                    return TR_WG_ERR_OVERFLOW;
                ws->list2_x[list2_n] = nx[k];
                ws->list2_y[list2_n] = ny[k];
                list2_n = cs_add(list2_n, 1);
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.Spread.Wall2. WorldGen.cs:142-230. */
int tr_worldgen_spread_wall2(tr_worldgen_sim_t *sim,
                             tr_worldgen_cave_walls_workspace_t *ws,
                             int32_t x, int32_t y, int32_t wall_type)
{
    tr_world_t *w;
    int32_t list_n;
    int32_t list2_n;
    int32_t head;
    uint16_t num;
    int32_t num2;
    int32_t max_wall_out;
    int rc;

    if (sim == NULL || sim->world == NULL || ws == NULL)
        return TR_WG_ERR_INVAL;
    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;

    w = sim->world;
    num = (uint16_t)wall_type;
    num2 = 0;
    max_wall_out = TR_P68_MAX_WALL_OUT;
    map_clear(ws->vis, sim);
    list2_n = 1;
    ws->list2_x[0] = x;
    ws->list2_y[0] = y;

    while (list2_n > 0) {
        int32_t i;

        if (list2_n > TR_SPIDER_BFS_QCAP)
            return TR_WG_ERR_OVERFLOW;
        for (i = 0; i < list2_n; i = cs_add(i, 1)) {
            ws->list_x[i] = ws->list2_x[i];
            ws->list_y[i] = ws->list2_y[i];
        }
        list_n = list2_n;
        list2_n = 0;
        head = 0;

        while (head < list_n) {
            int32_t px;
            int32_t py;
            size_t id;
            int solid;
            int flag;
            int32_t nx[10];
            int32_t ny[10];
            int neighbor_count;
            int k;

            px = ws->list_x[head];
            py = ws->list_y[head];
            head = cs_add(head, 1);

            if (!tr_worldgen_in_world_sim(sim, px, py, 1))
                continue;

            rc = map_add(sim, ws->vis, px, py);
            if (rc != TR_WG_OK)
                return rc;

            if (!in_array(w, px, py))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, px, py);

            if (w->wall_type[id] == num
                || tr_wall_sets_cannot_be_replaced_by_wall_spread((int32_t)w->wall_type[id]))
                continue;

            solid = tr_worldgen_solid_tile(sim, px, py, 0);
            if (solid < 0)
                return solid;

            if (!solid) {
                flag = tr_wall_sets_wall_spread_stops_at_air((int32_t)num);
                if (flag && w->wall_type[id] == 0)
                    continue;

                num2 = cs_add(num2, 1);
                if (num2 >= max_wall_out)
                    continue;

                w->wall_type[id] = num;

                nx[0] = cs_sub(px, 1);
                ny[0] = py;
                nx[1] = cs_add(px, 1);
                ny[1] = py;
                nx[2] = px;
                ny[2] = cs_sub(py, 1);
                nx[3] = px;
                ny[3] = cs_add(py, 1);
                neighbor_count = 4;

                if (flag) {
                    nx[4] = cs_sub(px, 1);
                    ny[4] = cs_sub(py, 1);
                    nx[5] = cs_add(px, 1);
                    ny[5] = cs_sub(py, 1);
                    nx[6] = cs_sub(px, 1);
                    ny[6] = cs_add(py, 1);
                    nx[7] = cs_add(px, 1);
                    ny[7] = cs_add(py, 1);
                    nx[8] = cs_sub(px, 2);
                    ny[8] = py;
                    nx[9] = cs_add(px, 2);
                    ny[9] = py;
                    neighbor_count = 10;
                }

                for (k = 0; k < neighbor_count; k = cs_add(k, 1)) {
                    int seen = 0;

                    rc = map_has(sim, ws->vis, nx[k], ny[k], &seen);
                    if (rc == TR_WG_ERR_RANGE) {
                        seen = 0;
                        rc = TR_WG_OK;
                    }
                    if (rc != TR_WG_OK)
                        return rc;
                    if (seen)
                        continue;

                    if (list2_n >= TR_SPIDER_BFS_QCAP)
                        return TR_WG_ERR_OVERFLOW;
                    ws->list2_x[list2_n] = nx[k];
                    ws->list2_y[list2_n] = ny[k];
                    list2_n = cs_add(list2_n, 1);
                }
            } else if (active_at(w, id)) {
                w->wall_type[id] = num;
            }
        }
    }
    return TR_WG_OK;
}

/* Registered pass 68: WorldGen "Cave Walls" lambda. WorldGen.cs:10740-10850. */
int tr_worldgen_pass_068_cave_walls(
    tr_worldgen_sim_t *sim, tr_worldgen_cave_walls_workspace_t *workspace)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t loop1_limit;
    int32_t num463;
    int32_t mix_i;
    int32_t y_lo;
    int32_t y_hi;
    int32_t x_lo;
    int32_t x_hi;
    int32_t y3_lo;
    int32_t y3_hi;
    double num472;
    int32_t num473;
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

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs:10742 maxTileCount = 1500; */
    sim->max_tile_count = TR_P68_MAX_TILE_COUNT;

    rc = conv_i32((double)max_x * 0.04, &loop1_limit);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs:10748 (int)(Main.worldSurface + Main.rockLayer) / 2 */
    rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &mix_i);
    if (rc != TR_WG_OK)
        return rc;
    y_lo = mix_i / 2;
    y_hi = cs_sub(max_y, TR_P68_Y_BOTTOM_PAD);
    x_lo = TR_P68_X_PAD;
    x_hi = cs_sub(max_x, TR_P68_X_PAD);

    if (loop1_limit > 0) {
        if (x_lo > x_hi || y_lo > y_hi)
            return TR_WG_ERR_RANGE;
    }

    /* Loop 1: WorldGen.cs:10743-10802 */
    for (num463 = 0; num463 < loop1_limit; num463 = cs_add(num463, 1)) {
        int32_t num465;
        int32_t x7;
        int32_t y5;
        int32_t num466;

        num465 = 0;
        rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P68_X, &x7);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P68_Y, &y5);
        if (rc != TR_WG_OK)
            return rc;

        rc = tr_worldgen_count_tiles(sim, workspace, x7, y5, 0, 1, &num466);
        if (rc != TR_WG_OK)
            return rc;

        while ((num466 >= sim->max_tile_count || num466 < 10) && num465 < TR_P68_RETRY_CAP1) {
            num465 = cs_add(num465, 1);
            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P68_RETRY_X, &x7);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P68_RETRY_Y, &y5);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_count_tiles(sim, workspace, x7, y5, 0, 1, &num466);
            if (rc != TR_WG_OK)
                return rc;
        }

        if (num465 < TR_P68_RETRY_CAP1) {
            int32_t num467;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P68_WALL_CHOICE2, &num467);
            if (rc != TR_WG_OK)
                return rc;

            if ((double)sim->shroom_count > (double)sim->rock_count * 0.75) {
                num467 = 80;
            } else if (sim->ice_count > 0) {
                switch (num467) {
                case 0:
                    num467 = 40;
                    break;
                case 1:
                    num467 = 71;
                    break;
                default:
                    return TR_WG_ERR_RANGE;
                }
            } else if (sim->lava_count > 0) {
                num467 = 79;
            } else {
                rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P68_WALL_CHOICE4, &num467);
                if (rc != TR_WG_OK)
                    return rc;
                switch (num467) {
                case 0:
                    num467 = 59;
                    break;
                case 1:
                    num467 = 61;
                    break;
                case 2:
                    num467 = 170;
                    break;
                case 3:
                    num467 = 171;
                    break;
                default:
                    return TR_WG_ERR_RANGE;
                }
            }

            rc = tr_worldgen_spread_wall(sim, workspace, x7, y5, num467);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* Loop 2 (remixWorldGen only): WorldGen.cs:10804-10826 */
    /* Guarded by require_standard_secret_flags above. */

    /* Loop 3: WorldGen.cs:10828-10849 */
    sim->max_tile_count = TR_P68_MAX_TILE_COUNT;
    num472 = (double)max_x * 0.02;

    rc = conv_i32(sim->main_world_surface, &y3_lo);
    if (rc != TR_WG_OK)
        return rc;
    y3_hi = sim->lava_line;

    if (num472 > 0.0) {
        if (x_lo > x_hi || y3_lo > y3_hi)
            return TR_WG_ERR_RANGE;
    }

    for (num473 = 0; (double)num473 < num472; num473 = cs_add(num473, 1)) {
        int32_t num475;
        int32_t num476;
        int32_t num477;
        int32_t num478;
        size_t id;
        uint16_t wall;

        num475 = 0;
        rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P68_JUNGLE_X, &num476);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, y3_lo, y3_hi, SITE_P68_JUNGLE_Y, &num477);
        if (rc != TR_WG_OK)
            return rc;

        if (!in_array(w, num476, num477))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, num476, num477);
        wall = w->wall_type[id];

        num478 = 0;
        if (wall == (uint16_t)TR_P68_WALL_JUNGLE_UNSAFE) {
            rc = tr_worldgen_count_tiles(sim, workspace, num476, num477, 1, 0, &num478);
            if (rc != TR_WG_OK)
                return rc;
        }

        while ((num478 >= sim->max_tile_count || num478 < 10) && num475 < TR_P68_RETRY_CAP2) {
            num475 = cs_add(num475, 1);
            rc = next_range_or_throw(&sim->gen_rand, x_lo, x_hi, SITE_P68_JUNGLE_RETRY_X, &num476);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y3_lo, y3_hi, SITE_P68_JUNGLE_RETRY_Y, &num477);
            if (rc != TR_WG_OK)
                return rc;

            if (!in_array(w, num476, num477))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num476, num477);
            wall = w->wall_type[id];

            if (!tr_wall_sets_main_wall_house((int32_t)wall) && wall != (uint16_t)TR_P68_WALL_LAVA) {
                if (wall == (uint16_t)TR_P68_WALL_JUNGLE_UNSAFE) {
                    rc = tr_worldgen_count_tiles(sim, workspace, num476, num477, 1, 0, &num478);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    num478 = 0;
                }
            }
        }

        if (num475 < TR_P68_RETRY_CAP2) {
            rc = tr_worldgen_spread_wall2(sim, workspace, num476, num477, TR_P68_WALL_MUD_UNSAFE);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    return TR_WG_OK;
}
