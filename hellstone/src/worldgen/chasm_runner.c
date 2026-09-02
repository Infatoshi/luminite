#include "terraria/worldgen_chasm_runner.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_place_3x2.h"
#include "terraria/worldgen_place_wall.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_CR_VEL_X = 3100,
    SITE_CR_VEL_Y = 3101,
    SITE_CR_WIDTH = 3102,
    SITE_CR_GROW = 3103,
    SITE_CR_SHRINK = 3104,
    SITE_CR_TAIL = 3105,
    SITE_CR_SIDE_L = 3106,
    SITE_CR_SIDE_R = 3107,
    SITE_CR_MANHATTAN = 3108,
    SITE_CR_TYPE25_Y = 3109,
    SITE_CR_WALL_Y = 3110,
    SITE_CR_ORB_X = 3111,
    SITE_CR_ORB_Y = 3112,
    SITE_CR_VEL_ADJ = 3113,
    SITE_CS_VEL_X = 3120,
    SITE_CS_VEL_Y = 3121,
    SITE_CS_WIDTH = 3122,
    SITE_CS_GROW = 3123,
    SITE_CS_SHRINK = 3124,
    SITE_CS_TAIL = 3125,
    SITE_CS_MANHATTAN = 3126,
    SITE_CS_TYPE25_Y = 3127,
    SITE_CS_Y_UP = 3128,
    SITE_CS_Y_DOWN = 3129,
    SITE_CS_VEL_Y_ADJ = 3130,
    SITE_CS_VEL_X_ADJ = 3131,
    SITE_CS_ORE = 3132,
    SITE_CS_RUNNER_STR = 3133,
    SITE_CS_RUNNER_STEPS = 3134,
    SITE_CS_MANHATTAN2 = 3135,
    SITE_CS_MANHATTAN3 = 3136,
    SITE_CR_MANHATTAN2 = 3137,
    SITE_CR_MANHATTAN3 = 3138,
    TR_NEARBY_TYPE = 26,
    TR_NEARBY_DIST = 3,
    TR_SHADOW_FRAME = 36,
    TR_ALTAR_RETRY_CAP = 10000
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_sim(const tr_worldgen_sim_t *sim)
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

static int max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int manhattan_hit(tr_rng_stream_t *rng, int32_t x, int32_t y, double cx,
                         double cy, double radius, uint32_t site)
{
    double scale;

    scale = 1.0 + (double)tr_rng_next_range(rng, -10, 11, site) * 0.015;
    return fabs((double)x - cx) + fabs((double)y - cy) < radius * scale;
}

static int clamp_box_inner(const tr_worldgen_sim_t *sim, double cx, double cy,
                           double radius, int32_t *x0, int32_t *x1, int32_t *y0,
                           int32_t *y1)
{
    int rc;

    rc = conv_i32(cx - radius, x0);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cx + radius, x1);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cy - radius, y0);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cy + radius, y1);
    if (rc != TR_WG_OK)
        return rc;
    if (*x0 < 0)
        *x0 = 0;
    if (*x1 > cs_sub(max_x(sim), 1))
        *x1 = cs_sub(max_x(sim), 1);
    if (*y0 < 0)
        *y0 = 0;
    if (*y1 > max_y(sim))
        *y1 = max_y(sim);
    return TR_WG_OK;
}

static int clamp_box_outer(const tr_worldgen_sim_t *sim, double cx, double cy,
                           double radius, int32_t *x0, int32_t *x1, int32_t *y0,
                           int32_t *y1)
{
    int rc;

    rc = conv_i32(cx - radius, x0);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cx + radius, x1);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cy - radius, y0);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(cy + radius, y1);
    if (rc != TR_WG_OK)
        return rc;
    if (*x0 < 1)
        *x0 = 1;
    if (*x1 > cs_sub(max_x(sim), 1))
        *x1 = cs_sub(max_x(sim), 1);
    if (*y0 < 0)
        *y0 = 0;
    if (*y1 > max_y(sim))
        *y1 = max_y(sim);
    return TR_WG_OK;
}

/* INTEGRATE: replace with tr_worldgen_is_tile_nearby */
static int is_tile_nearby(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t distance, int *found)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t x0;
    int32_t x1;
    int32_t y0;
    int32_t y1;

    w = sim->world;
    *found = 0;
    x0 = cs_sub(x, distance);
    x1 = cs_add(x, distance);
    y0 = cs_sub(y, distance);
    y1 = cs_add(y, distance);
    for (i = x0; i <= x1; i = cs_add(i, 1)) {
        for (j = y0; j <= y1; j = cs_add(j, 1)) {
            size_t id;
            int rc;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) && (int32_t)w->tile_type[id] == type) {
                *found = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_add_shadow_orb(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int16_t num;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    /* WorldGen.cs:19977 */
    if (x < 10 || x > cs_sub(max_x(sim), 10) || y < 10
        || y > cs_sub(max_y(sim), 10))
        return TR_WG_OK;

    for (i = cs_sub(x, 1); i < cs_add(x, 1); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            size_t id;

            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_SHADOW_ORB)
                return TR_WG_OK;
        }
    }

    num = 0;
    if (sim->crimson)
        num = (int16_t)(num + (int16_t)TR_SHADOW_FRAME);

    if (!tr_worldgen_tile_in_array(w, cs_sub(x, 1), cs_sub(y, 1))
        || !tr_worldgen_tile_in_array(w, x, cs_sub(y, 1))
        || !tr_worldgen_tile_in_array(w, cs_sub(x, 1), y)
        || !tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;

    {
        size_t id;

        id = tr_tile_id(w, cs_sub(x, 1), cs_sub(y, 1));
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_SHADOW_ORB;
        w->state[id].frame_x = num;
        w->state[id].frame_y = 0;
        id = tr_tile_id(w, x, cs_sub(y, 1));
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_SHADOW_ORB;
        w->state[id].frame_x = (int16_t)(18 + num);
        w->state[id].frame_y = 0;
        id = tr_tile_id(w, cs_sub(x, 1), y);
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_SHADOW_ORB;
        w->state[id].frame_x = num;
        w->state[id].frame_y = 18;
        id = tr_tile_id(w, x, y);
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_SHADOW_ORB;
        w->state[id].frame_x = (int16_t)(18 + num);
        w->state[id].frame_y = 18;
    }
    return TR_WG_OK;
}

int tr_worldgen_chasm_runner_sideways(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j, int32_t direction,
                                      int32_t steps)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    double num;
    double num2;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    rng = &sim->gen_rand;
    num = (double)steps;
    vector2d.x = (double)i;
    vector2d.y = (double)j;
    vector2d2.x = (double)tr_rng_next_range(rng, 10, 21, SITE_CS_VEL_X) * 0.1
        * (double)direction;
    vector2d2.y = (double)tr_rng_next_range(rng, -10, 10, SITE_CS_VEL_Y) * 0.01;
    num2 = (double)(tr_rng_next_max(rng, 5, SITE_CS_WIDTH) + 7);

    while (num2 > 0.0) {
        int32_t num3;
        int32_t num4;
        int32_t num5;
        int32_t num6;
        int32_t k;
        int32_t m;
        int32_t num7;

        if (num > 0.0) {
            num2 += (double)tr_rng_next_max(rng, 3, SITE_CS_GROW);
            num2 -= (double)tr_rng_next_max(rng, 3, SITE_CS_SHRINK);
            if (num2 < 7.0)
                num2 = 7.0;
            if (num2 > 20.0)
                num2 = 20.0;
            if (num == 1.0 && num2 < 10.0)
                num2 = 10.0;
        } else {
            num2 -= (double)tr_rng_next_max(rng, 4, SITE_CS_TAIL);
        }

        if (vector2d.y > sim->main_rock_layer && num > 0.0)
            num = 0.0;

        num -= 1.0;
        rc = clamp_box_inner(sim, vector2d.x, vector2d.y, num2 * 0.5, &num3,
                             &num4, &num5, &num6);
        if (rc != TR_WG_OK)
            return rc;
        for (k = num3; k < num4; k = cs_add(k, 1)) {
            int32_t l;

            for (l = num5; l < num6; l = cs_add(l, 1)) {
                size_t id;
                uint16_t t;

                if (!manhattan_hit(rng, k, l, vector2d.x, vector2d.y, num2 * 0.5,
                                   SITE_CS_MANHATTAN))
                    continue;
                rc = tile_id_at(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                t = w->tile_type[id];
                if (t != (uint16_t)TR_TILE_SHADOW_ORB
                    && t != (uint16_t)TR_TILE_DEMONITE)
                    set_active(w, id, 0);
            }
        }

        vector2d.x += vector2d2.x;
        vector2d.y += vector2d2.y;
        vector2d2.y += (double)tr_rng_next_range(rng, -10, 10, SITE_CS_VEL_Y_ADJ)
            * 0.1;
        if (vector2d.y < (double)cs_sub(j, 20))
            vector2d2.y += (double)tr_rng_next_max(rng, 20, SITE_CS_Y_UP) * 0.01;
        if (vector2d.y > (double)cs_add(j, 20))
            vector2d2.y -= (double)tr_rng_next_max(rng, 20, SITE_CS_Y_DOWN)
                * 0.01;
        if (vector2d2.y < -0.5)
            vector2d2.y = -0.5;
        if (vector2d2.y > 0.5)
            vector2d2.y = 0.5;
        vector2d2.x += (double)tr_rng_next_range(rng, -10, 11, SITE_CS_VEL_X_ADJ)
            * 0.01;
        switch (direction) {
        case -1:
            if (vector2d2.x > -0.5)
                vector2d2.x = -0.5;
            if (vector2d2.x < -2.0)
                vector2d2.x = -2.0;
            break;
        case 1:
            if (vector2d2.x < 0.5)
                vector2d2.x = 0.5;
            if (vector2d2.x > 2.0)
                vector2d2.x = 2.0;
            break;
        default:
            break;
        }

        rc = clamp_box_outer(sim, vector2d.x, vector2d.y, num2 * 1.1, &num3,
                             &num4, &num5, &num6);
        if (rc != TR_WG_OK)
            return rc;
        for (m = num3; m < num4; m = cs_add(m, 1)) {
            int32_t n;

            for (n = num5; n < num6; n = cs_add(n, 1)) {
                size_t id;
                uint16_t t;

                if (!manhattan_hit(rng, m, n, vector2d.x, vector2d.y, num2 * 1.1,
                                   SITE_CS_MANHATTAN2))
                    continue;
                rc = tile_id_at(w, m, n, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)TR_WALL_EBONSTONE_UNSAFE)
                    continue;
                t = w->tile_type[id];
                if (t != (uint16_t)TR_TILE_EBONSTONE
                    && n > cs_add(j, tr_rng_next_range(rng, 3, 20,
                                                       SITE_CS_TYPE25_Y)))
                    set_active(w, id, 1);
                set_active(w, id, 1);
                if (t != (uint16_t)TR_TILE_SHADOW_ORB
                    && t != (uint16_t)TR_TILE_DEMONITE)
                    w->tile_type[id] = (uint16_t)TR_TILE_EBONSTONE;
                if (w->wall_type[id] == (uint16_t)TR_WALL_DIRT_UNSAFE)
                    w->wall_type[id] = 0;
            }
        }

        for (num7 = num3; num7 < num4; num7 = cs_add(num7, 1)) {
            int32_t num8;

            for (num8 = num5; num8 < num6; num8 = cs_add(num8, 1)) {
                size_t id;
                uint16_t t;

                if (!manhattan_hit(rng, num7, num8, vector2d.x, vector2d.y,
                                   num2 * 1.1, SITE_CS_MANHATTAN3))
                    continue;
                rc = tile_id_at(w, num7, num8, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->wall_type[id] == (uint16_t)TR_WALL_EBONSTONE_UNSAFE)
                    continue;
                t = w->tile_type[id];
                if (t != (uint16_t)TR_TILE_SHADOW_ORB
                    && t != (uint16_t)TR_TILE_DEMONITE)
                    w->tile_type[id] = (uint16_t)TR_TILE_EBONSTONE;
                set_active(w, id, 1);
                rc = tr_worldgen_place_wall(sim, num7, num8,
                                            TR_WALL_EBONSTONE_UNSAFE, true);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    if (tr_rng_next_max(rng, 3, SITE_CS_ORE) == 0) {
        int32_t num9;
        int32_t num10;
        int32_t str;
        int32_t st;

        rc = conv_i32(vector2d.x, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(vector2d.y, &num10);
        if (rc != TR_WG_OK)
            return rc;
        for (;;) {
            size_t id;

            rc = tile_id_at(w, num9, num10, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                break;
            num10 = cs_add(num10, 1);
        }
        str = tr_rng_next_range(rng, 2, 6, SITE_CS_RUNNER_STR);
        st = tr_rng_next_range(rng, 3, 7, SITE_CS_RUNNER_STEPS);
        rc = tr_worldgen_tile_runner(sim, num9, num10, (double)str, st,
                                     TR_TILE_DEMONITE, false, 0.0, 0.0, false,
                                     true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_chasm_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t steps, bool make_orb)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int flag;
    int flag2;
    int flag3;
    double num;
    double num3;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    int32_t num2;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    rng = &sim->gen_rand;
    flag = 0;
    flag2 = 0;
    flag3 = 0;
    if (!make_orb)
        flag2 = 1;

    num = (double)steps;
    vector2d.x = (double)i;
    vector2d.y = (double)j;
    vector2d2.x = (double)tr_rng_next_range(rng, -10, 11, SITE_CR_VEL_X) * 0.1;
    vector2d2.y = (double)tr_rng_next_max(rng, 11, SITE_CR_VEL_Y) * 0.2 + 0.5;
    num2 = 5;
    num3 = (double)(tr_rng_next_max(rng, 5, SITE_CR_WIDTH) + 7);

    while (num3 > 0.0) {
        int32_t num4;
        int32_t num5;
        int32_t num6;
        int32_t num7;
        int32_t k;
        int32_t m;
        int32_t num11;
        int32_t side_l;
        int32_t side_r;
        int32_t ix;
        int32_t iy;

        if (num > 0.0) {
            num3 += (double)tr_rng_next_max(rng, 3, SITE_CR_GROW);
            num3 -= (double)tr_rng_next_max(rng, 3, SITE_CR_SHRINK);
            if (num3 < 7.0)
                num3 = 7.0;
            if (num3 > 20.0)
                num3 = 20.0;
            if (num == 1.0 && num3 < 10.0)
                num3 = 10.0;
        } else if (vector2d.y > sim->main_world_surface + 45.0) {
            num3 -= (double)tr_rng_next_max(rng, 4, SITE_CR_TAIL);
        }

        if (vector2d.y > sim->main_rock_layer && num > 0.0)
            num = 0.0;

        num -= 1.0;
        if (!flag && vector2d.y > sim->main_world_surface + 20.0) {
            flag = 1;
            rc = conv_i32(vector2d.x, &ix);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(vector2d.y, &iy);
            if (rc != TR_WG_OK)
                return rc;
            side_l = tr_rng_next_range(rng, 20, 40, SITE_CR_SIDE_L);
            rc = tr_worldgen_chasm_runner_sideways(sim, ix, iy, -1, side_l);
            if (rc != TR_WG_OK)
                return rc;
            side_r = tr_rng_next_range(rng, 20, 40, SITE_CR_SIDE_R);
            rc = tr_worldgen_chasm_runner_sideways(sim, ix, iy, 1, side_r);
            if (rc != TR_WG_OK)
                return rc;
        }

        if (num > (double)num2) {
            rc = clamp_box_inner(sim, vector2d.x, vector2d.y, num3 * 0.5, &num4,
                                 &num5, &num6, &num7);
            if (rc != TR_WG_OK)
                return rc;
            for (k = num4; k < num5; k = cs_add(k, 1)) {
                int32_t l;

                for (l = num6; l < num7; l = cs_add(l, 1)) {
                    size_t id;
                    uint16_t t;

                    if (!manhattan_hit(rng, k, l, vector2d.x, vector2d.y,
                                       num3 * 0.5, SITE_CR_MANHATTAN))
                        continue;
                    rc = tile_id_at(w, k, l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    t = w->tile_type[id];
                    if (t != (uint16_t)TR_TILE_SHADOW_ORB
                        && t != (uint16_t)TR_TILE_DEMONITE)
                        set_active(w, id, 0);
                }
            }
        }

        if (num <= 2.0 && vector2d.y < sim->main_world_surface + 45.0)
            num = 2.0;

        if (num <= 0.0) {
            if (!flag2) {
                flag2 = 1;
                rc = conv_i32(vector2d.x, &ix);
                if (rc != TR_WG_OK)
                    return rc;
                rc = conv_i32(vector2d.y, &iy);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_add_shadow_orb(sim, ix, iy);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (!flag3) {
                int flag4;
                int32_t num8;

                flag3 = 0;
                flag4 = 0;
                num8 = 0;
                while (!flag4) {
                    int32_t num9;
                    int32_t num10;
                    int32_t lo;
                    int32_t hi;
                    int nearby;

                    rc = conv_i32(vector2d.x, &ix);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = conv_i32(vector2d.y, &iy);
                    if (rc != TR_WG_OK)
                        return rc;
                    lo = cs_sub(ix, 25);
                    hi = cs_add(ix, 25);
                    if (lo > hi)
                        return TR_WG_ERR_RANGE;
                    num9 = tr_rng_next_range(rng, lo, hi, SITE_CR_ORB_X);
                    lo = cs_sub(iy, 50);
                    hi = iy;
                    if (lo > hi)
                        return TR_WG_ERR_RANGE;
                    num10 = tr_rng_next_range(rng, lo, hi, SITE_CR_ORB_Y);
                    if (num9 < 5)
                        num9 = 5;
                    if (num9 > cs_sub(max_x(sim), 5))
                        num9 = cs_sub(max_x(sim), 5);
                    if (num10 < 5)
                        num10 = 5;
                    if (num10 > cs_sub(max_y(sim), 5))
                        num10 = cs_sub(max_y(sim), 5);
                    if ((double)num10 > sim->main_world_surface) {
                        rc = is_tile_nearby(sim, num9, num10, TR_NEARBY_TYPE,
                                            TR_NEARBY_DIST, &nearby);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!nearby) {
                            rc = tr_worldgen_place_3x2(sim, num9, num10,
                                                       (uint16_t)TR_TILE_ALTAR_3X2,
                                                       0);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                        if (!tr_worldgen_tile_in_array(w, num9, num10))
                            return TR_WG_ERR_RANGE;
                        if (w->tile_type[tr_tile_id(w, num9, num10)]
                            == (uint16_t)TR_TILE_ALTAR_3X2) {
                            flag4 = 1;
                            continue;
                        }
                        num8 = cs_add(num8, 1);
                        if (num8 >= TR_ALTAR_RETRY_CAP)
                            flag4 = 1;
                    } else {
                        flag4 = 1;
                    }
                }
            }
        }

        vector2d.x += vector2d2.x;
        vector2d.y += vector2d2.y;
        vector2d2.x += (double)tr_rng_next_range(rng, -10, 11, SITE_CR_VEL_ADJ)
            * 0.01;
        if (vector2d2.x > 0.3)
            vector2d2.x = 0.3;
        if (vector2d2.x < -0.3)
            vector2d2.x = -0.3;

        rc = clamp_box_outer(sim, vector2d.x, vector2d.y, num3 * 1.1, &num4,
                             &num5, &num6, &num7);
        if (rc != TR_WG_OK)
            return rc;
        for (m = num4; m < num5; m = cs_add(m, 1)) {
            int32_t n;

            for (n = num6; n < num7; n = cs_add(n, 1)) {
                size_t id;
                uint16_t t;

                if (!manhattan_hit(rng, m, n, vector2d.x, vector2d.y, num3 * 1.1,
                                   SITE_CR_MANHATTAN2))
                    continue;
                rc = tile_id_at(w, m, n, &id);
                if (rc != TR_WG_OK)
                    return rc;
                t = w->tile_type[id];
                if (t != (uint16_t)TR_TILE_EBONSTONE
                    && n > cs_add(j, tr_rng_next_range(rng, 3, 20,
                                                       SITE_CR_TYPE25_Y)))
                    set_active(w, id, 1);
                if (steps <= num2)
                    set_active(w, id, 1);
                if (t != (uint16_t)TR_TILE_SHADOW_ORB)
                    w->tile_type[id] = (uint16_t)TR_TILE_EBONSTONE;
            }
        }

        for (num11 = num4; num11 < num5; num11 = cs_add(num11, 1)) {
            int32_t num12;

            for (num12 = num6; num12 < num7; num12 = cs_add(num12, 1)) {
                size_t id;
                uint16_t t;

                if (!manhattan_hit(rng, num11, num12, vector2d.x, vector2d.y,
                                   num3 * 1.1, SITE_CR_MANHATTAN3))
                    continue;
                rc = tile_id_at(w, num11, num12, &id);
                if (rc != TR_WG_OK)
                    return rc;
                t = w->tile_type[id];
                if (t != (uint16_t)TR_TILE_SHADOW_ORB)
                    w->tile_type[id] = (uint16_t)TR_TILE_EBONSTONE;
                if (steps <= num2)
                    set_active(w, id, 1);
                if (num12 > cs_add(j, tr_rng_next_range(rng, 3, 20,
                                                         SITE_CR_WALL_Y)))
                    w->wall_type[id] = (uint16_t)TR_WALL_EBONSTONE_UNSAFE;
            }
        }
    }
    return TR_WG_OK;
}
