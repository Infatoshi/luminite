#include "terraria/worldgen_tunnels.h"

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_SAND = 53,
    TUNNEL_SAMPLES = 10,
    SITE_TN_X = 500,
    SITE_TN_X_TENTH = 501,
    SITE_TN_Y_OFF = 502,
    SITE_TN_X_STEP = 503,
    SITE_TN_STR = 504,
    SITE_TN_STEPS = 505
};

static int range_ok(int32_t min_inclusive, int32_t max_exclusive)
{
    return min_inclusive < max_exclusive;
}

static int in_world(const tr_world_t *world, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < world->width && y < world->height;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int run_one_runner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          double speed_x)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t strength;
    int32_t steps;

    strength = tr_rng_next_range(rng, 5, 8, SITE_TN_STR);
    steps = tr_rng_next_range(rng, 6, 9, SITE_TN_STEPS);
    if (tr_worldgen_tile_runner_early(sim, x, y, (double)strength, steps, 0,
                                      true, speed_x, -0.3, false, true, -1)
        != 0)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_worldgen_pass_tunnels(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t x_lo;
    int32_t x_hi;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->state == NULL || sim->tunnel_x == NULL)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->num_tunnels < 0 || sim->tunnel_cap <= 0)
        return TR_WG_ERR_INVAL;

    count = tr_f64_to_i32((double)max_x * 0.0015);
    if (sim->identity.remix)
        count = tr_f64_to_i32((double)count * 1.5);

    x_lo = 450;
    x_hi = max_x - 450;

    for (n = 0; n < count; n++) {
        int32_t xs[TUNNEL_SAMPLES];
        int32_t ys[TUNNEL_SAMPLES];
        int32_t x;
        int32_t y;
        int flag;
        int32_t s;
        int rc;

        if (sim->num_tunnels >= TR_WG_TUNNEL_CAP - 1)
            break;
        if (sim->num_tunnels >= sim->tunnel_cap)
            return TR_WG_ERR_OVERFLOW;
        if (!range_ok(x_lo, x_hi))
            return TR_WG_ERR_RANGE;

        x = tr_rng_next_range(rng, x_lo, x_hi, SITE_TN_X);
        if (!sim->identity.remix) {
            if (sim->identity.tenth_anniversary) {
                int32_t t_lo = tr_f64_to_i32((double)max_x * 0.2);
                int32_t t_hi = tr_f64_to_i32((double)max_x * 0.8);
                if (!range_ok(t_lo, t_hi))
                    return TR_WG_ERR_RANGE;
                x = tr_rng_next_range(rng, t_lo, t_hi, SITE_TN_X_TENTH);
            } else {
                while ((double)x > (double)max_x * 0.4
                       && (double)x < (double)max_x * 0.6) {
                    if (!range_ok(x_lo, x_hi))
                        return TR_WG_ERR_RANGE;
                    x = tr_rng_next_range(rng, x_lo, x_hi, SITE_TN_X);
                }
            }
        }

        y = 0;
        do {
            flag = 0;
            for (s = 0; s < TUNNEL_SAMPLES; s++) {
                int32_t y_off;
                int32_t x_step;

                x %= max_x;
                if (x < 0 || x >= max_x)
                    return TR_WG_ERR_RANGE;
                while (1) {
                    if (!in_world(world, x, y))
                        return TR_WG_ERR_RANGE;
                    if (tile_active(world, x, y))
                        break;
                    y++;
                }
                if (world->tile_type[tr_tile_id(world, x, y)]
                    == (uint16_t)TR_TILE_SAND)
                    flag = 1;
                y_off = tr_rng_next_range(rng, 11, 16, SITE_TN_Y_OFF);
                xs[s] = x;
                ys[s] = y - y_off;
                x_step = tr_rng_next_range(rng, 5, 11, SITE_TN_X_STEP);
                x += x_step;
            }
        } while (flag);

        rc = tr_worldgen_append_tunnel(sim, xs[5]);
        if (rc != TR_WG_OK)
            return rc;

        for (s = 0; s < TUNNEL_SAMPLES; s++) {
            rc = run_one_runner(sim, xs[s], ys[s], -2.0);
            if (rc != TR_WG_OK)
                return rc;
            rc = run_one_runner(sim, xs[s], ys[s], 2.0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
