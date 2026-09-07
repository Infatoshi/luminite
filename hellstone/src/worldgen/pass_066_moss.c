#include "terraria/worldgen_pass_066_moss.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_spider_caves_helpers.h"
#include "terraria/worldgen_spread_grass.h"

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static double vec2d_distance(double x0, double y0, double x1, double y1)
{
    double dx = x0 - x1;
    double dy = y0 - y1;
    return sqrt(dx * dx + dy * dy);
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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int map_index(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                     size_t *out)
{
    int32_t mh;

    if (x < 0 || y < 0 || x >= TR_SPIDER_MAP_W || y >= TR_SPIDER_MAP_H)
        return TR_WG_ERR_RANGE;
    if (x >= sim->identity.max_tiles_x || y >= sim->identity.max_tiles_y)
        return TR_WG_ERR_RANGE;
    mh = sim->identity.max_tiles_y;
    *out = (size_t)x * (size_t)mh + (size_t)y;
    if (*out >= (size_t)TR_SPIDER_MAP_BITS)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static int bit_get(const uint8_t *bits, size_t idx)
{
    return (bits[idx / 8u] & (uint8_t)(1u << (idx % 8u))) != 0;
}

static void bit_set(uint8_t *bits, size_t idx)
{
    bits[idx / 8u] = (uint8_t)(bits[idx / 8u] | (uint8_t)(1u << (idx % 8u)));
}

static void map_clear(uint8_t *bits, const tr_worldgen_sim_t *sim)
{
    size_t n = ((size_t)sim->identity.max_tiles_x * (size_t)sim->identity.max_tiles_y + 7u) / 8u;
    memset(bits, 0, n);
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

/* WorldGen.cs:5124 randMoss. */
static const uint16_t k_neon_moss_types[4] = {539, 536, 534, 625};

static void rand_moss(tr_worldgen_sim_t *sim, int just_neon)
{
    int32_t idx = tr_rng_next_max(&sim->gen_rand, 4, 5126);
    sim->neon_moss_type = k_neon_moss_types[idx];

    if (!just_neon) {
        sim->moss_type[0] = tr_rng_next_max(&sim->gen_rand, 5, 5134);
        sim->moss_type[1] = tr_rng_next_max(&sim->gen_rand, 5, 5135);
        while (sim->moss_type[1] == sim->moss_type[0]) {
            sim->moss_type[1] = tr_rng_next_max(&sim->gen_rand, 5, 5137);
        }
        sim->moss_type[2] = tr_rng_next_max(&sim->gen_rand, 5, 5140);
        while (sim->moss_type[2] == sim->moss_type[0] || sim->moss_type[2] == sim->moss_type[1]) {
            sim->moss_type[2] = tr_rng_next_max(&sim->gen_rand, 5, 5142);
        }
    }
}

/* WorldGen.cs:5224 setMoss. */
static void set_moss(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    (void)y;
    int32_t num = 0;
    double max_x = (double)sim->identity.max_tiles_x;
    if (!((double)x < max_x * 0.334)) {
        num = ((double)x < max_x * 0.667) ? 1 : 2;
    } else {
        num = 0;
    }
    sim->moss_wall = (uint16_t)(54 + sim->moss_type[num]);
    sim->moss_tile = (uint16_t)(179 + sim->moss_type[num]);
}

/* WorldGen.cs:5145 neonMossBiome. */
static int neon_moss_biome(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t max_y_bound)
{
    tr_world_t *w = sim->world;
    tr_vec2d_t v1;
    tr_vec2d_t v2;
    double num;
    double num2;
    double num3;

    v1.x = (double)i;
    v1.y = (double)j;
    v2.x = tr_rng_next_double(&sim->gen_rand, 5151) * 4.0 - 2.0;
    v2.y = tr_rng_next_double(&sim->gen_rand, 5152) * 4.0 - 2.0;
    if (v2.x == 0.0)
        v2.x = 1.0;

    while (sqrt(v2.x * v2.x + v2.y * v2.y) < 4.0) {
        v2.x *= 1.5;
        v2.y *= 1.5;
    }

    num = (double)tr_rng_next_range(&sim->gen_rand, 60, 80, 5159);
    num2 = (double)tr_rng_next_range(&sim->gen_rand, 30, 40, 5160);
    num3 = (double)sim->identity.max_tiles_x / 4200.0;
    if (sim->identity.for_the_worthy)
        num3 *= 1.5;

    num *= num3;
    num2 *= num3;
    while (num2 > 0.0) {
        num *= 0.98;
        num2 -= 1.0;
        int32_t num4 = (int32_t)(v1.x - num);
        int32_t num5 = (int32_t)(v1.x + num);
        int32_t num6 = (int32_t)(v1.y - num);
        int32_t num7 = (int32_t)(v1.y + num);
        if (num4 < 1)
            num4 = 1;
        if (num5 > sim->identity.max_tiles_x - 1)
            num5 = sim->identity.max_tiles_x - 1;
        if (num6 < 1)
            num6 = 1;
        if (num7 > sim->identity.max_tiles_y - 1)
            num7 = sim->identity.max_tiles_y - 1;

        if (sim->identity.remix) {
            if ((double)num6 < sim->main_world_surface) {
                num6 = (int32_t)sim->main_world_surface;
                if (v2.y < 5.0)
                    v2.y = 5.0;
            }
        } else if ((double)num6 < sim->main_rock_layer) {
            num6 = (int32_t)sim->main_rock_layer;
            if (v2.y < 5.0)
                v2.y = 5.0;
        }

        if (num7 > max_y_bound) {
            num7 = max_y_bound;
            if (v2.y > -5.0)
                v2.y = -5.0;
        }

        double num8 = num * (1.0 + tr_rng_next_double(&sim->gen_rand, 5208) * 0.4 - 0.2);
        for (int32_t k = num4; k < num5; k++) {
            for (int32_t l = num6; l < num7; l++) {
                double dx = fabs((double)k - v1.x);
                double dy = fabs((double)l - v1.y);
                if (sqrt(dx * dx + dy * dy) < num8 * 0.8) {
                    size_t id = tr_tile_id(w, k, l);
                    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0 && w->tile_type[id] == 1) {
                        size_t id_left = tr_tile_id(w, k - 1, l);
                        size_t id_right = tr_tile_id(w, k + 1, l);
                        size_t id_up = tr_tile_id(w, k, l - 1);
                        size_t id_down = tr_tile_id(w, k, l + 1);
                        if ((w->state[id_left].bits & TR_STATE_ACTIVE) == 0
                            || (w->state[id_right].bits & TR_STATE_ACTIVE) == 0
                            || (w->state[id_up].bits & TR_STATE_ACTIVE) == 0
                            || (w->state[id_down].bits & TR_STATE_ACTIVE) == 0) {
                            int32_t grass_spread = 0;
                            tr_worldgen_spread_grass(sim, k - 1, l, 1,
                                                     (int32_t)sim->neon_moss_type,
                                                     1, (tr_tile_color_cache_t){0, 0, 0},
                                                     &grass_spread);
                        }
                    }
                }
            }
        }

        v1.x += v2.x;
        v1.y += v2.y;
        v2.x += tr_rng_next_double(&sim->gen_rand, 5216) * 4.0 - 2.0;
        v2.y += tr_rng_next_double(&sim->gen_rand, 5217) * 4.0 - 2.0;
        if (v2.y < -10.0) v2.y = -10.0;
        else if (v2.y > 10.0) v2.y = 10.0;
        if (v2.x < -10.0) v2.x = -10.0;
        else if (v2.x > 10.0) v2.x = 10.0;
    }
    return TR_WG_OK;
}

/* WorldGen.cs:235 Spread.Moss. */
static int spread_moss(tr_worldgen_sim_t *sim,
                       tr_worldgen_moss_workspace_t *ws,
                       int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    uint16_t moss_wall = sim->moss_wall;
    uint16_t moss_tile = sim->moss_tile;
    int32_t list_n;
    int32_t list2_n;
    int32_t head;
    int rc;

    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;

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
            int32_t px = ws->list_x[head];
            int32_t py = ws->list_y[head];
            size_t id;
            int solid;
            int32_t nx[4];
            int32_t ny[4];
            int k;

            head = cs_add(head, 1);
            if (!tr_worldgen_in_world_sim(sim, px, py, 1))
                continue;

            rc = map_add(sim, ws->vis, px, py);
            if (rc != TR_WG_OK)
                return rc;

            id = tr_tile_id(w, px, py);
            solid = tr_worldgen_solid_tile(sim, px, py, 0);
            if (solid < 0)
                return solid;

            if (solid || w->wall_type[id] != 0) {
                if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                    if (w->wall_type[id] == 0)
                        w->wall_type[id] = moss_wall;
                    if (w->tile_type[id] == 1)
                        w->tile_type[id] = moss_tile;
                }
                continue;
            }

            w->wall_type[id] = moss_wall;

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

/* WorldGen.cs:10554 Pass 66 "Moss" */
int tr_worldgen_pass_066_moss(tr_worldgen_sim_t *sim,
                              tr_worldgen_moss_workspace_t *ws)
{
    tr_world_t *w;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;

    w = sim->world;
    rand_moss(sim, 0);

    /* WorldGen.cs:10558-10562: tenth doubles the moss biome count. */
    int32_t num479 = sim->identity.max_tiles_x / 2100;
    int32_t num480 = 0;
    int32_t num481 = 0;

    if (sim->identity.tenth_anniversary)
        num479 *= 2;

    /* WorldGen.cs:10562: while (num481 < num479) */
    while (num481 < num479) {
        int32_t num482 = tr_rng_next_range(&sim->gen_rand, 100, sim->identity.max_tiles_x - 100, 10563);
        if (sim->identity.tenth_anniversary) {
            /* WorldGen.cs 10571-10573: 50% chance to reroll neon moss. */
            if (tr_rng_next_max(&sim->gen_rand, 2, 10572) == 0)
                rand_moss(sim, 1);
        } else if (sim->identity.for_the_worthy) {
            /* WorldGen.cs 10575-10579: getGoodWorldGen uses 0.42..0.48. */
            while ((double)num482 > (double)sim->identity.max_tiles_x * 0.42
                   && (double)num482 < (double)sim->identity.max_tiles_x * 0.48) {
                num482 = tr_rng_next_range(&sim->gen_rand, 100,
                                           sim->identity.max_tiles_x - 100, 10580);
            }
        } else if (!sim->identity.drunk) {
            /* WorldGen.cs 10580-10584: drunk keeps the first x, including the
             * world center; else 0.38..0.62 hole. */
            while ((double)num482 > (double)sim->identity.max_tiles_x * 0.38
                   && (double)num482 < (double)sim->identity.max_tiles_x * 0.62) {
                num482 = tr_rng_next_range(&sim->gen_rand, 100,
                                           sim->identity.max_tiles_x - 100, 10580);
            }
        }
        int32_t y_min = tr_f64_to_i32(sim->main_rock_layer) + 40;
        int32_t y_max = sim->lava_line - 40;
        int32_t num483 = tr_rng_next_range(&sim->gen_rand, y_min, y_max, 10584);

        int flag27 = 0;
        int32_t num484 = 50;
        for (int32_t num485 = num482 - num484; num485 <= num482 + num484; num485++) {
            for (int32_t num486 = num483 - num484; num486 <= num483 + num484; num486++) {
                size_t id = tr_tile_id(w, num485, num486);
                if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                    int32_t type6 = (int32_t)w->tile_type[id];
                    if (type6 == 70 || type6 == 60 || type6 == 367 || type6 == 368
                        || type6 == 161 || type6 == 147 || type6 == 396 || type6 == 397
                        || tr_tile_sets_main_tile_dungeon(type6)) {
                        flag27 = 1;
                        num485 = num482 + num484 + 1;
                        break;
                    }
                }
            }
        }

        if (flag27) {
            num480++;
            if (num480 > sim->identity.max_tiles_x)
                num481++;
        } else {
            num480 = 0;
            num481++;
            int32_t max_y = sim->lava_line;
            rc = neon_moss_biome(sim, num482, num483, max_y);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs:10620: maxTileCount = 2500; */
    sim->max_tile_count = 2500;
    int32_t limit487 = (int32_t)((double)sim->identity.max_tiles_x * 0.01);
    for (int32_t num487 = 0; num487 < limit487; num487++) {
        int32_t num488 = 0;
        int32_t num489 = tr_rng_next_range(&sim->gen_rand, 200, sim->identity.max_tiles_x - 200, 10624);
        int32_t y_lo = tr_f64_to_i32(sim->main_world_surface + sim->main_rock_layer) / 2;
        int32_t num490 = tr_rng_next_range(&sim->gen_rand, y_lo, sim->water_line, 10625);

        if (!(vec2d_distance((double)num489, (double)num490, sim->shimmer_position.x, sim->shimmer_position.y) < 150.0)) {
            int32_t num491 = 0;
            rc = tr_worldgen_count_tiles(sim, ws, num489, num490, 0, 0, &num491);
            if (rc != TR_WG_OK)
                return rc;

            while ((num491 >= 2500 || num491 < 10 || sim->lava_count > 0 || sim->ice_count > 0 || sim->rock_count == 0 || sim->shroom_count > 0) && num488 < 1000) {
                num488++;
                num489 = tr_rng_next_range(&sim->gen_rand, 200, sim->identity.max_tiles_x - 200, 10638);
                int32_t retry_y_lo = tr_f64_to_i32(sim->main_rock_layer) + 30;
                int32_t retry_y_hi = sim->identity.max_tiles_y - 230;
                num490 = tr_rng_next_range(&sim->gen_rand, retry_y_lo, retry_y_hi, 10639);
                rc = tr_worldgen_count_tiles(sim, ws, num489, num490, 0, 0, &num491);
                if (rc != TR_WG_OK)
                    return rc;
            }

            if (num488 < 1000) {
                set_moss(sim, num489, num490);
                rc = spread_moss(sim, ws, num489, num490);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    /* WorldGen.cs:10651: for (int num492 = 0; num492 < Main.maxTilesX; num492++) */
    for (int32_t num492 = 0; num492 < sim->identity.max_tiles_x; num492++) {
        int32_t num493 = tr_rng_next_range(&sim->gen_rand, 50, sim->identity.max_tiles_x - 50, 10652);
        int32_t y_lo = tr_f64_to_i32(sim->main_world_surface + sim->main_rock_layer) / 2;
        int32_t num494 = tr_rng_next_range(&sim->gen_rand, y_lo, sim->lava_line, 10653);
        size_t id = tr_tile_id(w, num493, num494);
        if (!(vec2d_distance((double)num493, (double)num494, sim->shimmer_position.x, sim->shimmer_position.y) < 150.0)
            && w->tile_type[id] == 1) {
            set_moss(sim, num493, num494);
            w->tile_type[id] = sim->moss_tile;
        }
    }

    /* WorldGen.cs:10660: double num495 = (double)Main.maxTilesX * 0.05; */
    double num495 = (double)sim->identity.max_tiles_x * 0.05;
    while (num495 > 0.0) {
        int32_t num496 = tr_rng_next_range(&sim->gen_rand, 50, sim->identity.max_tiles_x - 50, 10662);
        int32_t y_lo = tr_f64_to_i32(sim->main_world_surface + sim->main_rock_layer) / 2;
        int32_t num497 = tr_rng_next_range(&sim->gen_rand, y_lo, sim->lava_line, 10663);
        size_t id = tr_tile_id(w, num496, num497);
        if (!(vec2d_distance((double)num496, (double)num497, sim->shimmer_position.x, sim->shimmer_position.y) < 150.0)
            && w->tile_type[id] == 1) {
            size_t id_left = tr_tile_id(w, num496 - 1, num497);
            size_t id_right = tr_tile_id(w, num496 + 1, num497);
            size_t id_up = tr_tile_id(w, num496, num497 - 1);
            size_t id_down = tr_tile_id(w, num496, num497 + 1);
            if ((w->state[id_left].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_right].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_up].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_down].bits & TR_STATE_ACTIVE) == 0) {
                set_moss(sim, num496, num497);
                w->tile_type[id] = sim->moss_tile;
                num495 -= 1.0;
            }
        }
    }

    /* WorldGen.cs:10671: num495 = (double)Main.maxTilesX * 0.065; */
    num495 = (double)sim->identity.max_tiles_x * 0.065;
    int32_t underworld_y = sim->identity.max_tiles_y - 200;
    while (num495 > 0.0) {
        int32_t num498 = tr_rng_next_range(&sim->gen_rand, 50, sim->identity.max_tiles_x - 50, 10676);
        int32_t num499 = tr_rng_next_range(&sim->gen_rand, sim->water_line, underworld_y, 10677);
        size_t id = tr_tile_id(w, num498, num499);
        if (w->tile_type[id] == 1) {
            size_t id_left = tr_tile_id(w, num498 - 1, num499);
            size_t id_right = tr_tile_id(w, num498 + 1, num499);
            size_t id_up = tr_tile_id(w, num498, num499 - 1);
            size_t id_down = tr_tile_id(w, num498, num499 + 1);
            if ((w->state[id_left].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_right].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_up].bits & TR_STATE_ACTIVE) == 0
                || (w->state[id_down].bits & TR_STATE_ACTIVE) == 0) {
                int32_t num500 = 25;
                int32_t num501 = 0;
                for (int32_t num502 = num498 - num500; num502 < num498 + num500; num502++) {
                    for (int32_t num503 = num499 - num500; num503 < num499 + num500; num503++) {
                        size_t check_id = tr_tile_id(w, num502, num503);
                        if (tr_worldgen_tile_lava_with_amount(w, check_id))
                            num501++;
                    }
                }
                if (num501 > 20) {
                    w->tile_type[id] = 381;
                    num495 -= 1.0;
                } else {
                    num495 -= 0.002;
                }
            }
        }
        num495 -= 0.001;
    }

    /* WorldGen.cs:10704: for (int num504 = 0; num504 < Main.maxTilesX; num504++) */
    for (int32_t num504 = 0; num504 < sim->identity.max_tiles_x; num504++) {
        for (int32_t num505 = 0; num505 < sim->identity.max_tiles_y; num505++) {
            size_t id = tr_tile_id(w, num504, num505);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                && tr_tile_sets_main_tile_moss((int32_t)w->tile_type[id])) {
                int32_t moss_tile_type = (int32_t)w->tile_type[id];
                for (int32_t num506 = 0; num506 < 4; num506++) {
                    int32_t num507 = num504;
                    int32_t num508 = num505;
                    if (num506 == 0) num507--;
                    if (num506 == 1) num507++;
                    if (num506 == 2) num508--;
                    if (num506 == 3) num508++;
                    int32_t grass_spread = 0;
                    tr_worldgen_spread_grass(sim, num507, num508, 1, moss_tile_type, 1,
                                             (tr_tile_color_cache_t){0, 0, 0}, &grass_spread);
                }
            }
        }
    }

    return TR_WG_OK;
}
