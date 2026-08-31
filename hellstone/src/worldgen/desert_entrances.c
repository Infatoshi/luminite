#include "terraria/worldgen_desert_entrances.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_desert_work.h"

enum {
    TR_DESERT_PATH_CAP = 4,
    TR_TILE_SAND = 53,
    SITE_CHAMBERS_X = 2200,
    SITE_CHAMBERS_DIR = 2201,
    SITE_CHAMBERS_COUNT = 2202,
    SITE_CHAMBERS_Y = 2203,
    SITE_CHAMBERS_XOFF = 2204,
    SITE_CHAMBERS_RAD = 2205,
    SITE_ANTHILL_COUNT = 2210,
    SITE_ANTHILL_RADIUS = 2211,
    SITE_ANTHILL_JITTER = 2212,
    SITE_LARVA_COUNT = 2220,
    SITE_LARVA_RADIUS = 2221,
    SITE_LARVA_JITTER = 2222,
    SITE_PIT_RADIUS = 2230
};

typedef struct {
    tr_vec2d_t position;
    double direction;
} tr_path_connection_t;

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
    return TR_WG_OK;
}

static int require_description(const tr_worldgen_sim_t *sim,
                               const tr_desert_description_t *description)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (description == NULL || !description->is_valid)
        return TR_WG_ERR_INVAL;
    if (sim->desert_surface_len != description->surface.width
        || sim->desert_surface_x != description->surface.x)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return (int32_t)(0u - (uint32_t)v);
    return v;
}

static int32_t i32_min(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t rect_center_x(tr_rect_i32_t r)
{
    return cs_add(r.x, r.width / 2);
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int surface_at(const tr_worldgen_sim_t *sim, int32_t x, int32_t *out)
{
    int16_t h;
    int rc;

    rc = tr_worldgen_desert_surface_at(sim, x, &h);
    if (rc != TR_WG_OK)
        return rc;
    *out = (int32_t)h;
    return TR_WG_OK;
}

static int gen(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
               const tr_gen_shape_t *shape, const tr_gen_action_t *action)
{
    int rc;

    rc = tr_world_utils_gen(sim, ox, oy, shape, action);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int add_ok(int rc)
{
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static tr_vec2d_t vec2d_lerp(tr_vec2d_t a, tr_vec2d_t b, double amount)
{
    tr_vec2d_t out;

    out.x = a.x + (b.x - a.x) * amount;
    out.y = a.y + (b.y - a.y) * amount;
    return out;
}

static void vec2d_to_point(tr_vec2d_t v, int32_t *x, int32_t *y)
{
    *x = tr_f64_to_i32(v.x);
    *y = tr_f64_to_i32(v.y);
}

static double clamp_f64(double value, double min_v, double max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    if (value != value)
        return min_v;
    return value;
}

/* PitEntrance.SmootherStep uses float-pi 3.1415927410125732, not Math.PI. */
static double pit_smoother_step(double delta)
{
    delta = clamp_f64(delta, 0.0, 1.0);
    return 1.0 - cos(delta * 3.1415927410125732) * 0.5 - 0.5;
}

static double pit_hole_radius_scale(double y_progress)
{
    if (y_progress < 0.6)
        return 1.0;
    return (1.0 - pit_smoother_step((y_progress - 0.6) / 0.4)) * 0.5 + 0.5;
}

static int chambers_place_at(tr_worldgen_sim_t *sim,
                             const tr_desert_description_t *description,
                             int32_t position_x, int32_t position_y)
{
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_path_connection_t list[TR_DESERT_PATH_CAP];
    int32_t list_n;
    int32_t origin_x;
    int32_t origin_y;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    int rc;

    rc = tr_shape_data_reset(sim, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_shape_data_reset(sim, TR_DESERT_SHAPE_SLOT_SECONDARY);
    if (rc != TR_WG_OK)
        return rc;

    origin_x = position_x;
    origin_y = cs_add(position_y, 2);
    rc = tr_gen_shape_circle_hv(&shape, 24, 12);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_blotches_default(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_SAND, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_output_last(&action, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, origin_x, origin_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    num = cs_sub(description->hive.y, position_y);
    num2 = (tr_rng_next_max(&sim->gen_rand, 2, SITE_CHAMBERS_DIR) != 0) ? 1 : -1;
    list[0].position.x = (double)cs_add(position_x, -num2 * 26);
    list[0].position.y = (double)cs_sub(position_y, 8);
    list[0].direction = (double)num2;
    list_n = 1;

    num3 = tr_rng_next_range(&sim->gen_rand, 2, 4, SITE_CHAMBERS_COUNT);
    for (i = 0; i < num3; i++) {
        int32_t num4;
        int32_t num5;
        int32_t num6;
        int32_t px;
        int32_t py;

        if (list_n >= TR_DESERT_PATH_CAP)
            return TR_WG_ERR_OVERFLOW;
        num4 = cs_add(tr_f64_to_i32((double)(i + 1) / (double)num3 * (double)num),
                      tr_rng_next_range(&sim->gen_rand, -8, 9, SITE_CHAMBERS_Y));
        num5 = num2 * tr_rng_next_range(&sim->gen_rand, 20, 41, SITE_CHAMBERS_XOFF);
        num6 = tr_rng_next_range(&sim->gen_rand, 18, 29, SITE_CHAMBERS_RAD);
        rc = tr_gen_shape_circle_hv(&shape, num6 / 2, 3);
        if (rc != TR_WG_OK)
            return rc;
        tr_gen_action_init(&action);
        rc = add_ok(tr_gen_action_offset(&action, num5, num4));
        if (rc != TR_WG_OK)
            return rc;
        rc = add_ok(tr_gen_action_blotches_default(&action));
        if (rc != TR_WG_OK)
            return rc;
        rc = add_ok(tr_gen_action_clear(&action));
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_output_last(&action, TR_DESERT_SHAPE_SLOT_SECONDARY);
        if (rc != TR_WG_OK)
            return rc;
        rc = add_ok(tr_gen_action_place_wall(&action,
                                             (uint16_t)TR_DESERT_WALL_SANDSTONE,
                                             1));
        if (rc != TR_WG_OK)
            return rc;
        rc = gen(sim, position_x, position_y, &shape, &action);
        if (rc != TR_WG_OK)
            return rc;
        px = cs_add(cs_add(num5, (num6 / 2) * -num2), position_x);
        py = cs_add(num4, position_y);
        list[list_n].position.x = (double)px;
        list[list_n].position.y = (double)py;
        list[list_n].direction = (double)(-num2);
        list_n++;
        num2 *= -1;
    }

    rc = tr_gen_shape_mod_outer_outline(&shape, TR_DESERT_SHAPE_SLOT_SECONDARY);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_expand(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_only_tile(&action, (uint16_t)TR_TILE_SAND));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&action,
                                       (uint16_t)TR_DESERT_TILE_HARDENED_SAND,
                                       0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&action,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, position_x, position_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_rectangle(&shape, 2, 4);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_is_solid(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_blotches_default(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_clear(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_expand(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&action,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_only_tile(&action, (uint16_t)TR_TILE_SAND));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&action,
                                       (uint16_t)TR_DESERT_TILE_HARDENED_SAND,
                                       0, 1));
    if (rc != TR_WG_OK)
        return rc;

    for (j = 1; j < list_n; j++) {
        tr_path_connection_t a = list[j - 1];
        tr_path_connection_t b = list[j];
        double num7 = fabs(b.position.x - a.position.x) * 1.5;
        double num8;

        for (num8 = 0.0; num8 <= 1.0; num8 += 0.02) {
            tr_vec2d_t value;
            tr_vec2d_t value2;
            tr_vec2d_t mid;
            tr_vec2d_t value3;
            tr_vec2d_t value4;
            tr_vec2d_t p;
            int32_t gx;
            int32_t gy;

            value.x = a.position.x + a.direction * num7 * num8;
            value.y = a.position.y;
            value2.x = b.position.x + b.direction * num7 * (1.0 - num8);
            value2.y = b.position.y;
            mid = vec2d_lerp(a.position, b.position, num8);
            value3 = vec2d_lerp(value, mid, num8);
            value4 = vec2d_lerp(mid, value2, num8);
            p = vec2d_lerp(value3, value4, num8);
            vec2d_to_point(p, &gx, &gy);
            rc = gen(sim, gx, gy, &shape, &action);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    rc = tr_gen_shape_rectangle_area(&shape, -29, -12, 58, 12);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_not_in_shape(&action, TR_DESERT_SHAPE_SLOT_PRIMARY));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_expand(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&action, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    return gen(sim, origin_x, origin_y, &shape, &action);
}

int tr_worldgen_desert_chambers_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description)
{
    int32_t num;
    int32_t y;
    int rc;

    rc = require_description(sim, description);
    if (rc != TR_WG_OK)
        return rc;
    num = cs_add(rect_center_x(description->desert),
                 tr_rng_next_range(&sim->gen_rand, -40, 41, SITE_CHAMBERS_X));
    rc = surface_at(sim, num, &y);
    if (rc != TR_WG_OK)
        return rc;
    return chambers_place_at(sim, description, num, y);
}

static int anthill_place_at(tr_worldgen_sim_t *sim,
                            const tr_desert_description_t *description,
                            int32_t position_x, int32_t position_y,
                            int32_t hole_radius)
{
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_gen_shape_t pair_shape;
    tr_gen_action_t pair_blotch;
    tr_gen_action_t pair_solid;
    tr_gen_shape_t pair_c;
    tr_gen_action_t pair_c_act;
    tr_gen_shape_t pair2_shape;
    tr_gen_action_t pair2_act;
    tr_gen_shape_t pair3_shape;
    tr_gen_action_t pair3_act;
    int32_t origin_x;
    int32_t origin_y;
    int32_t num;
    int32_t i;
    int32_t i_end;
    int rc;

    rc = tr_shape_data_reset(sim, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;

    origin_x = position_x;
    origin_y = cs_add(position_y, 6);
    rc = tr_gen_shape_tail(&shape, (double)(hole_radius * 2), 0.0,
                           (double)(-hole_radius) * 1.5);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_SAND, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_output_last(&action, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, origin_x, origin_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_rectangle(&pair_shape, 1, 1);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair_blotch);
    rc = add_ok(tr_gen_action_blotches_default(&pair_blotch));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_is_solid(&pair_blotch));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_clear(&pair_blotch));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&pair_blotch,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair_solid);
    rc = add_ok(tr_gen_action_is_solid(&pair_solid));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_clear(&pair_solid));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&pair_solid,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_circle_hv(&pair_c, 2, 3);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair_c_act);
    rc = add_ok(tr_gen_action_is_solid(&pair_c_act));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&pair_c_act,
                                       (uint16_t)TR_DESERT_TILE_HARDENED_SAND,
                                       0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&pair_c_act,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_circle_hv(&pair2_shape, hole_radius, 3);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair2_act);
    rc = add_ok(tr_gen_action_skip_wall(&pair2_act,
                                        (uint16_t)TR_DESERT_WALL_SANDSTONE));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&pair2_act, (uint16_t)TR_TILE_SAND, 0, 1));
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_circle_hv(&pair3_shape, cs_sub(hole_radius, 2), 3);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair3_act);
    rc = add_ok(tr_gen_action_place_wall(&pair3_act,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;

    num = position_x;
    i_end = cs_add(description->hive.y,
                   cs_add((cs_sub(position_y, description->desert.y)) * 2, 12));
    for (i = cs_sub(position_y, cs_add(hole_radius, 3)); i < i_end; i++) {
        const tr_gen_action_t *tunnel;

        tunnel = (i < position_y) ? &pair_solid : &pair_blotch;
        rc = gen(sim, num, i, &pair_shape, tunnel);
        if (rc != TR_WG_OK)
            return rc;
        rc = gen(sim, num, i, &pair_c, &pair_c_act);
        if (rc != TR_WG_OK)
            return rc;
        if (i % 3 == 0 && i >= position_y) {
            num = cs_add(num, tr_rng_next_range(&sim->gen_rand, -1, 2,
                                                SITE_ANTHILL_JITTER));
            rc = gen(sim, num, i, &pair_shape, &pair_blotch);
            if (rc != TR_WG_OK)
                return rc;
            if (i >= cs_add(position_y, 5)) {
                rc = gen(sim, num, i, &pair2_shape, &pair2_act);
                if (rc != TR_WG_OK)
                    return rc;
                rc = gen(sim, num, i, &pair3_shape, &pair3_act);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = gen(sim, num, i, &pair_c, &pair_c_act);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    rc = tr_gen_shape_circle_hv(&shape, hole_radius / 2, hole_radius / 3);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_clear_tile(&action, 0));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_expand(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&action, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, origin_x,
             cs_add(cs_sub(origin_y, tr_f64_to_i32((double)hole_radius * 1.5)),
                    3),
             &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_mod_all(&shape, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_smooth(&action, 0));
    if (rc != TR_WG_OK)
        return rc;
    return gen(sim, origin_x, origin_y, &shape, &action);
}

int tr_worldgen_desert_anthill_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description)
{
    int32_t num;
    int32_t i;
    int rc;

    rc = require_description(sim, description);
    if (rc != TR_WG_OK)
        return rc;
    num = tr_rng_next_range(&sim->gen_rand, 2, 4, SITE_ANTHILL_COUNT);
    for (i = 0; i < num; i++) {
        int32_t hole_radius;
        int32_t num2;
        int32_t y;

        hole_radius = tr_rng_next_range(&sim->gen_rand, 15, 18,
                                        SITE_ANTHILL_RADIUS);
        num2 = tr_f64_to_i32((double)(i + 1) / (double)(num + 1)
                             * (double)description->surface.width);
        num2 = cs_add(num2, description->desert.x);
        rc = surface_at(sim, num2, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = anthill_place_at(sim, description, num2, y, hole_radius);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int larva_place_at(tr_worldgen_sim_t *sim,
                          const tr_desert_description_t *description,
                          int32_t position_x, int32_t position_y,
                          int32_t hole_radius)
{
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_gen_shape_t pair_shape;
    tr_gen_action_t pair_act;
    tr_gen_shape_t pair2_shape;
    tr_gen_action_t pair2_act;
    int32_t num;
    int32_t i;
    int32_t i_end;
    int rc;

    rc = tr_shape_data_reset(sim, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_rectangle_area(&shape, -hole_radius, -hole_radius * 2,
                                     hole_radius * 2, hole_radius * 2);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_clear(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_output_last(&action, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, position_x, position_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_tail(&shape, (double)(hole_radius * 2), 0.0,
                           (double)hole_radius * 1.5);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_clear(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_output_last(&action, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, position_x, position_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_mod_all(&shape, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_offset(&action, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_expand(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_is_solid(&action));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_smooth(&action, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = gen(sim, position_x, position_y, &shape, &action);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_gen_shape_rectangle(&pair_shape, 1, 1);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair_act);
    rc = add_ok(tr_gen_action_blotches_default(&pair_act));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_is_solid(&pair_act));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_clear(&pair_act));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&pair_act,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_shape_circle_hv(&pair2_shape, 2, 3);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&pair2_act);
    rc = add_ok(tr_gen_action_is_solid(&pair2_act));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_set_tile(&pair2_act,
                                       (uint16_t)TR_DESERT_TILE_HARDENED_SAND,
                                       0, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = add_ok(tr_gen_action_place_wall(&pair2_act,
                                         (uint16_t)TR_DESERT_WALL_SANDSTONE, 1));
    if (rc != TR_WG_OK)
        return rc;

    num = position_x;
    i_end = cs_add(description->hive.y,
                   cs_add((cs_sub(position_y, description->desert.y)) * 2, 12));
    for (i = cs_add(position_y, tr_f64_to_i32((double)hole_radius * 1.5));
         i < i_end; i++) {
        rc = gen(sim, num, i, &pair_shape, &pair_act);
        if (rc != TR_WG_OK)
            return rc;
        rc = gen(sim, num, i, &pair2_shape, &pair2_act);
        if (rc != TR_WG_OK)
            return rc;
        if (i % 3 == 0) {
            num = cs_add(num, tr_rng_next_range(&sim->gen_rand, -1, 2,
                                                SITE_LARVA_JITTER));
            rc = gen(sim, num, i, &pair_shape, &pair_act);
            if (rc != TR_WG_OK)
                return rc;
            rc = gen(sim, num, i, &pair2_shape, &pair2_act);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    rc = tr_gen_shape_mod_all(&shape, TR_DESERT_SHAPE_SLOT_PRIMARY);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_action_init(&action);
    rc = add_ok(tr_gen_action_place_wall(&action, 0, 1));
    if (rc != TR_WG_OK)
        return rc;
    return gen(sim, position_x, cs_add(position_y, 2), &shape, &action);
}

int tr_worldgen_desert_larva_hole_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description)
{
    int32_t num;
    int32_t i;
    int rc;

    rc = require_description(sim, description);
    if (rc != TR_WG_OK)
        return rc;
    num = tr_rng_next_range(&sim->gen_rand, 2, 4, SITE_LARVA_COUNT);
    for (i = 0; i < num; i++) {
        int32_t hole_radius;
        int32_t num2;
        int32_t y;

        hole_radius = tr_rng_next_range(&sim->gen_rand, 13, 16, SITE_LARVA_RADIUS);
        num2 = tr_f64_to_i32((double)(i + 1) / (double)(num + 1)
                             * (double)description->surface.width);
        num2 = cs_add(num2, description->desert.x);
        rc = surface_at(sim, num2, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = larva_place_at(sim, description, num2, y, hole_radius);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int pit_place_at(tr_worldgen_sim_t *sim,
                        const tr_desert_description_t *description,
                        int32_t position_x, int32_t position_y,
                        int32_t hole_radius)
{
    tr_world_t *w;
    int32_t i;
    int32_t k;
    int32_t denom;
    int rc;

    w = sim->world;
    denom = cs_sub(description->hive.y, description->desert.y);
    for (i = cs_sub(-hole_radius, 3); i < cs_add(hole_radius, 3); i++) {
        int32_t col = cs_add(i, position_x);
        int32_t surf;
        int32_t j;
        int32_t j_end;

        rc = surface_at(sim, col, &surf);
        if (rc != TR_WG_OK)
            return rc;
        j_end = cs_add(description->hive.y, 10);
        for (j = surf; j <= j_end; j++) {
            double value;
            int32_t num;
            double num2;
            size_t id;

            if (!in_array(w, col, j))
                return TR_WG_ERR_RANGE;
            value = (double)cs_sub(j, surf) / (double)denom;
            value = clamp_f64(value, 0.0, 1.0);
            num = tr_f64_to_i32(pit_hole_radius_scale(value) * (double)hole_radius);
            id = tr_tile_id(w, col, j);
            if (i32_abs(i) < num)
                tr_tile_clear(w, id);
            else if (i32_abs(i) < cs_add(num, 3) && value > 0.35)
                tr_tile_reset_to_type(w, id, (uint16_t)TR_DESERT_TILE_HARDENED_SAND);
            num2 = fabs((double)i / (double)hole_radius);
            num2 *= num2;
            if (i32_abs(i) < cs_add(num, 3)
                && (double)cs_sub(j, position_y) > 15.0 - 3.0 * num2) {
                w->wall_type[id] = (uint16_t)TR_DESERT_WALL_SANDSTONE;
                rc = tr_worldgen_square_wall_frame(sim, col, cs_sub(j, 1), true);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_square_wall_frame(sim, col, j, true);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    hole_radius = cs_add(hole_radius, 4);
    for (k = -hole_radius; k < hole_radius; k++) {
        int32_t num3;
        int32_t l;
        int32_t col;
        int32_t surf;

        num3 = cs_sub(hole_radius, i32_abs(k));
        num3 = i32_min(10, num3 * num3);
        col = cs_add(k, position_x);
        rc = surface_at(sim, col, &surf);
        if (rc != TR_WG_OK)
            return rc;
        for (l = 0; l < num3; l++) {
            int32_t y = cs_add(l, surf);

            if (!in_array(w, col, y))
                return TR_WG_ERR_RANGE;
            tr_tile_clear(w, tr_tile_id(w, col, y));
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_desert_pit_entrance_place(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description)
{
    int32_t hole_radius;
    int32_t cx;
    int32_t cy;
    int rc;

    rc = require_description(sim, description);
    if (rc != TR_WG_OK)
        return rc;
    hole_radius = tr_rng_next_range(&sim->gen_rand, 6, 9, SITE_PIT_RADIUS);
    cx = rect_center_x(description->combined_area);
    rc = surface_at(sim, cx, &cy);
    if (rc != TR_WG_OK)
        return rc;
    return pit_place_at(sim, description, cx, cy, hole_radius);
}

int tr_worldgen_desert_entrance_place(tr_worldgen_sim_t *sim,
                                      const tr_desert_description_t *description,
                                      int32_t kind)
{
    switch (kind) {
    case TR_DESERT_ENTRANCE_CHAMBERS:
        return tr_worldgen_desert_chambers_entrance_place(sim, description);
    case TR_DESERT_ENTRANCE_ANTHILL:
        return tr_worldgen_desert_anthill_entrance_place(sim, description);
    case TR_DESERT_ENTRANCE_LARVA_HOLE:
        return tr_worldgen_desert_larva_hole_entrance_place(sim, description);
    case TR_DESERT_ENTRANCE_PIT:
        return tr_worldgen_desert_pit_entrance_place(sim, description);
    default:
        return TR_WG_ERR_INVAL;
    }
}
