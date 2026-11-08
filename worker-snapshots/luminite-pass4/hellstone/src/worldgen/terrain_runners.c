#include "terraria/worldgen_terrain_runners.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_TILE_SAND = 53,
    TR_TILE_HELLSTONE = 57,
    TR_TILE_MUD = 59,
    TR_LIQUID_LAVA = 1,
    SITE_TR_DRUNK_STR = 800,
    SITE_TR_DRUNK_STEPS = 801,
    SITE_TR_REMIX_STR = 802,
    SITE_TR_GETGOOD_STR = 803,
    SITE_TR_GETGOOD_STEPS = 804,
    SITE_TR_VEL_X = 805,
    SITE_TR_VEL_Y = 806,
    SITE_TR_LAVA = 807,
    SITE_TR_DRUNK_MOVE = 808,
    SITE_TR_DRUNK_MOVE_X = 809,
    SITE_TR_DRUNK_MOVE_Y = 810,
    SITE_TR_MANHATTAN = 811,
    SITE_TR_STONE59 = 817,
    SITE_TR_EXTRA_DRUNK = 818,
    SITE_TR_EXTRA_Y = 819,
    SITE_TR_EXTRA_X = 820,
    SITE_TR_VEL2_X = 821,
    SITE_TR_DRUNK_VEL_X = 822,
    SITE_TR_VEL2_Y = 823,
    SITE_MT_NUM = 830,
    SITE_MT_STEPS = 831,
    SITE_MT_VEL_X = 832,
    SITE_MT_VEL_Y = 833,
    SITE_MT_SHRINK = 834,
    SITE_MT_RADIUS = 835,
    SITE_MT_ACCEL_X = 836,
    SITE_MT_ACCEL_Y = 837
};

static const double k_extra_lim[] = {
    50.0, 100.0, 150.0, 200.0, 250.0, 300.0,
    400.0, 500.0, 600.0, 700.0, 800.0, 900.0
};

static int desert_contains(const tr_rect_i32_t *r, int32_t x, int32_t y)
{
    int64_t x1 = (int64_t)r->x + (int64_t)r->width;
    int64_t y1 = (int64_t)r->y + (int64_t)r->height;
    return (int64_t)x >= (int64_t)r->x && (int64_t)x < x1
        && (int64_t)y >= (int64_t)r->y && (int64_t)y < y1;
}

static void liquid_lava(tr_liquid_t *liq, int on)
{
    uint8_t t = (uint8_t)(liq->flags & TR_LIQUID_TYPE_MASK);
    uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    if (on)
        liq->flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_LAVA);
    else if (t == (uint8_t)TR_LIQUID_LAVA)
        liq->flags = rest;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active(tr_world_t *w, int32_t x, int32_t y, int on)
{
    size_t id = tid(w, x, y);
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static double manhattan(int32_t x, int32_t y, double cx, double cy)
{
    return fabs((double)x - cx) + fabs((double)y - cy);
}

int tr_worldgen_tile_runner_early(tr_worldgen_sim_t *sim,
                                  int32_t i,
                                  int32_t j,
                                  double strength,
                                  int32_t steps,
                                  int32_t type,
                                  bool add_tile,
                                  double speed_x,
                                  double speed_y,
                                  bool no_y_change,
                                  bool over_ride,
                                  int32_t ignore_tile_type)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t steps_total;
    double str_cur;
    double steps_left;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->liquid == NULL
        || sim->world->state == NULL)
        return -1;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return -1;

    /* Fail closed before RNG or mutation. Full TileRunner is BLOCKED on
     * PlaceWall / SquareWallFrame / Framing.WallFrame. */
    if (sim->mud_wall)
        return -1;
    if (type != TR_TILE_SAND && type != 0)
        return -1;

    if (sim->identity.drunk) {
        strength *= 1.0
            + (double)tr_rng_next_range(rng, -80, 81, SITE_TR_DRUNK_STR) * 0.01;
        steps = tr_f64_to_i32(
            (double)steps
            * (1.0
               + (double)tr_rng_next_range(rng, -80, 81, SITE_TR_DRUNK_STEPS)
                   * 0.01));
    } else if (sim->identity.remix) {
        strength *= 1.0
            + (double)tr_rng_next_range(rng, -50, 51, SITE_TR_REMIX_STR) * 0.01;
    } else if (sim->identity.for_the_worthy && type != TR_TILE_HELLSTONE) {
        strength *= 1.0
            + (double)tr_rng_next_range(rng, -80, 81, SITE_TR_GETGOOD_STR)
                * 0.015;
        steps += tr_rng_next_max(rng, 3, SITE_TR_GETGOOD_STEPS);
    }

    steps_total = steps;
    str_cur = strength;
    steps_left = (double)steps_total;
    pos_x = (double)i;
    pos_y = (double)j;
    vel_x = (double)tr_rng_next_range(rng, -10, 11, SITE_TR_VEL_X) * 0.1;
    vel_y = (double)tr_rng_next_range(rng, -10, 11, SITE_TR_VEL_Y) * 0.1;
    if (speed_x != 0.0 || speed_y != 0.0) {
        vel_x = speed_x;
        vel_y = speed_y;
    }

    if (sim->identity.for_the_worthy)
        (void)tr_rng_next_max(rng, 4, SITE_TR_LAVA);

    while (str_cur > 0.0 && steps_left > 0.0) {
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;
        int32_t k;
        int allow_extra;
        size_t extra_i;

        if (sim->identity.drunk
            && tr_rng_next_max(rng, 30, SITE_TR_DRUNK_MOVE) == 0) {
            pos_x += (double)tr_rng_next_range(rng, -100, 101,
                                               SITE_TR_DRUNK_MOVE_X)
                * 0.05;
            pos_y += (double)tr_rng_next_range(rng, -100, 101,
                                               SITE_TR_DRUNK_MOVE_Y)
                * 0.05;
        }

        str_cur = strength * (steps_left / (double)steps_total);
        steps_left -= 1.0;
        x0 = tr_f64_to_i32(pos_x - str_cur * 0.5);
        x1 = tr_f64_to_i32(pos_x + str_cur * 0.5);
        y0 = tr_f64_to_i32(pos_y - str_cur * 0.5);
        y1 = tr_f64_to_i32(pos_y + str_cur * 0.5);
        if (x0 < 1)
            x0 = 1;
        if (x1 > max_x - 1)
            x1 = max_x - 1;
        if (y0 < 1)
            y0 = 1;
        if (y1 > max_y - 1)
            y1 = max_y - 1;

        for (k = x0; k < x1; k++) {
            int32_t l;

            for (l = y0; l < y1; l++) {
                size_t id;
                double dist;
                int skip;

                skip = 0;
                if (ignore_tile_type >= 0 && tile_active(world, k, l)
                    && (int32_t)world->tile_type[tid(world, k, l)]
                        == ignore_tile_type)
                    skip = 1;
                else {
                    dist = manhattan(k, l, pos_x, pos_y);
                    if (!(dist
                          < strength * 0.5
                              * (1.0
                                 + (double)tr_rng_next_range(
                                       rng, -10, 11, SITE_TR_MANHATTAN)
                                     * 0.015)))
                        skip = 1;
                }
                if (skip)
                    continue;

                id = tid(world, k, l);

                if (over_ride || !tile_active(world, k, l)) {
                    uint16_t old_type = world->tile_type[id];
                    int blocked = 0;

                    blocked = tr_tile_is_stone(type) && old_type != 1u;
                    if (!tr_tile_can_be_cleared_during_generation(
                            (int32_t)old_type))
                        blocked = 1;
                    switch (old_type) {
                    case 53:
                        if (type == TR_TILE_MUD
                            && desert_contains(
                                &sim->underground_desert_location, k, l))
                            blocked = 1;
                        if (type == 40)
                            blocked = 1;
                        if ((double)l < sim->main_world_surface
                            && type != TR_TILE_MUD)
                            blocked = 1;
                        break;
                    case 45:
                    case 147:
                    case 189:
                    case 190:
                    case 196:
                    case 460:
                        blocked = 1;
                        break;
                    case 396:
                    case 397:
                        blocked = !tr_tile_is_ore(type);
                        break;
                    case 1:
                        if (type == TR_TILE_MUD
                            && (double)l
                                   < sim->main_world_surface
                                       + (double)tr_rng_next_range(
                                           rng, -50, 50, SITE_TR_STONE59))
                            blocked = 1;
                        break;
                    case 367:
                    case 368:
                        if (type == TR_TILE_MUD)
                            blocked = 1;
                        break;
                    default:
                        break;
                    }
                    if (!blocked)
                        world->tile_type[id] = (uint16_t)type;
                }

                if (add_tile) {
                    tile_set_active(world, k, l, 1);
                    world->liquid[id].amount = 0;
                    liquid_lava(&world->liquid[id], 0);
                }

                if (no_y_change && (double)l < sim->main_world_surface
                    && type != TR_TILE_MUD)
                    world->wall_type[id] = 2u;
            }
        }

        pos_x += vel_x;
        pos_y += vel_y;

        allow_extra = 1;
        if (sim->identity.drunk)
            allow_extra = tr_rng_next_max(rng, 3, SITE_TR_EXTRA_DRUNK) != 0;
        if (allow_extra && str_cur > 50.0) {
            for (extra_i = 0;
                 extra_i < sizeof(k_extra_lim) / sizeof(k_extra_lim[0]);
                 extra_i++) {
                if (!(str_cur > k_extra_lim[extra_i]))
                    break;
                pos_x += vel_x;
                pos_y += vel_y;
                steps_left -= 1.0;
                vel_y += (double)tr_rng_next_range(rng, -10, 11,
                                                   SITE_TR_EXTRA_Y)
                    * 0.05;
                vel_x += (double)tr_rng_next_range(rng, -10, 11,
                                                   SITE_TR_EXTRA_X)
                    * 0.05;
            }
        }

        vel_x += (double)tr_rng_next_range(rng, -10, 11, SITE_TR_VEL2_X)
            * 0.05;
        if (sim->identity.drunk)
            vel_x += (double)tr_rng_next_range(rng, -10, 11,
                                               SITE_TR_DRUNK_VEL_X)
                * 0.25;
        if (vel_x > 1.0)
            vel_x = 1.0;
        if (vel_x < -1.0)
            vel_x = -1.0;

        if (!no_y_change) {
            vel_y += (double)tr_rng_next_range(rng, -10, 11, SITE_TR_VEL2_Y)
                * 0.05;
            if (vel_y > 1.0)
                vel_y = 1.0;
            if (vel_y < -1.0)
                vel_y = -1.0;
        } else if (type != TR_TILE_MUD && str_cur < 3.0) {
            if (vel_y > 1.0)
                vel_y = 1.0;
            if (vel_y < -1.0)
                vel_y = -1.0;
        }
    }

    return 0;
}

void tr_worldgen_mountinater(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    double num;
    double num2;
    double num3;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->state == NULL)
        return;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return;

    num = (double)tr_rng_next_range(rng, 80, 120, SITE_MT_NUM);
    num2 = num;
    num3 = (double)tr_rng_next_range(rng, 40, 55, SITE_MT_STEPS);
    if (sim->identity.remix) {
        num2 *= 1.5;
        num3 *= 1.5;
    }

    pos_x = (double)i;
    pos_y = (double)j + num3 / 2.0;
    vel_x = (double)tr_rng_next_range(rng, -10, 11, SITE_MT_VEL_X) * 0.1;
    vel_y = (double)tr_rng_next_range(rng, -20, -10, SITE_MT_VEL_Y) * 0.1;

    while (num > 0.0 && num3 > 0.0) {
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;
        int32_t k;

        num -= (double)tr_rng_next_max(rng, 4, SITE_MT_SHRINK);
        num3 -= 1.0;
        x0 = tr_f64_to_i32(pos_x - num * 0.5);
        x1 = tr_f64_to_i32(pos_x + num * 0.5);
        y0 = tr_f64_to_i32(pos_y - num * 0.5);
        y1 = tr_f64_to_i32(pos_y + num * 0.5);
        if (x0 < 0)
            x0 = 0;
        if (x1 > max_x)
            x1 = max_x;
        if (y0 < 0)
            y0 = 0;
        if (y1 > max_y)
            y1 = max_y;

        num2 = num * (double)tr_rng_next_range(rng, 80, 120, SITE_MT_RADIUS)
            * 0.01;
        for (k = x0; k < x1; k++) {
            int32_t l;
            for (l = y0; l < y1; l++) {
                double dx = fabs((double)k - pos_x);
                double dy = fabs((double)l - pos_y);
                if (sqrt(dx * dx + dy * dy) < num2 * 0.4
                    && !tile_active(world, k, l)) {
                    tile_set_active(world, k, l, 1);
                    world->tile_type[tid(world, k, l)] = 0;
                }
            }
        }

        pos_x += vel_x;
        pos_y += vel_y;
        vel_x += (double)tr_rng_next_range(rng, -10, 11, SITE_MT_ACCEL_X)
            * 0.05;
        vel_y += (double)tr_rng_next_range(rng, -10, 11, SITE_MT_ACCEL_Y)
            * 0.05;
        if (vel_x > 0.5)
            vel_x = 0.5;
        if (vel_x < -0.5)
            vel_x = -0.5;
        if (vel_y > -0.5)
            vel_y = -0.5;
        if (vel_y < -1.5)
            vel_y = -1.5;
    }
}
