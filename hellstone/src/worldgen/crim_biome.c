#include "terraria/worldgen_crim_biome.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_chasm_runner.h"

enum {
    /* Crimstone 203, CrimsonUnsafe1 wall 83. */
    SITE_CS_VEL_X = 30000,
    SITE_CS_VEL_Y = 30001,
    SITE_CS_RADIUS = 30002,
    SITE_CS_RAD_JIT = 30003,
    SITE_CS_VX_NEG = 30004,
    SITE_CS_VX_POS = 30005,
    SITE_CS_VX_ZERO = 30006,
    SITE_CS_VY = 30007,
    SITE_CS_BLOB_R = 30008,
    SITE_CS_BLOB_X = 30009,
    SITE_CS_BLOB_Y = 30010,
    SITE_CS_BLOB_SX = 30011,
    SITE_CS_BLOB_SY = 30012,
    SITE_CS_VEIN_N = 30013,
    SITE_CS_VEIN_VX = 30014,
    SITE_CS_VEIN_VY = 30015,
    SITE_CS_NECK_R = 30016,
    SITE_CS_NECK_DROP = 30017,
    SITE_CS_NECK_DY = 30018,
    SITE_CS_NECK_X = 30019,
    SITE_CS_NECK_Y = 30020,
    SITE_CS_NECK_SX = 30021,
    SITE_CS_NECK_SY = 30022,
    SITE_CS_NECK_CUT = 30023,
    SITE_CS_FILL_N = 30024,
    SITE_CE_RADIUS = 30025,
    SITE_CE_VY = 30026,
    SITE_CE_RAD_JIT = 30027,
    SITE_CV_RADIUS = 30028,
    SITE_CV_LEN = 30029,
    SITE_CV_RAD_JIT = 30030,
    SITE_CV_AX = 30031,
    SITE_CV_AY = 30032,
    SITE_CH_OUTER = 30033,
    SITE_CH_INNER = 30034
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

static int require_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_workspace(const tr_worldgen_crim_workspace_t *ws)
{
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_CRIM_TILE
        || sim->tile_solid_top_len <= TR_CRIM_TILE)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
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

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_is_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int vec2d_to_point(tr_vec2d_t v, int32_t *x, int32_t *y)
{
    int rc;

    rc = conv_i32(v.x, x);
    if (rc != TR_WG_OK)
        return rc;
    return conv_i32(v.y, y);
}

static int solid_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int *solid)
{
    int v;

    v = tr_worldgen_solid_tile(sim, x, y, 0);
    if (v < 0)
        return TR_WG_ERR_INVAL;
    *solid = v;
    return TR_WG_OK;
}

/* WorldGen.CrimEnt: WorldGen.cs:55911 */
int tr_worldgen_crim_ent(tr_worldgen_sim_t *sim, tr_vec2d_t position,
                         int32_t crim_dir)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    tr_vec2d_t vel;
    double num;
    double num2;
    int32_t draw;
    int32_t steps;
    int flag;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    num = 0.0;
    rc = next_range_or_throw(rng, 6, 11, SITE_CE_RADIUS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    flag = 1;
    rc = next_range_or_throw(rng, -20, 0, SITE_CE_VY, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel.x = 2.0;
    vel.y = (double)draw * 0.01;
    vel.x *= (double)(-crim_dir);
    steps = 0;
    while (flag) {
        int32_t i;

        if (steps >= TR_CRIM_SCAN_CAP)
            return TR_WG_ERR_OVERFLOW;
        steps = cs_add(steps, 1);
        num += 1.0;
        if (num >= 20.0)
            flag = 0;
        rc = next_range_or_throw(rng, -10, 11, SITE_CE_RAD_JIT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num2 += (double)draw * 0.02;
        if (num2 < 6.0)
            num2 = 6.0;
        if (num2 > 10.0)
            num2 = 10.0;
        rc = conv_i32(position.x - num2 / 2.0, &i);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)i < position.x + num2 / 2.0; i = cs_add(i, 1)) {
            int32_t j;

            rc = conv_i32(position.y - num2 / 2.0, &j);
            if (rc != TR_WG_OK)
                return rc;
            for (; (double)j < position.y + num2 / 2.0; j = cs_add(j, 1)) {
                double num3;
                double num4;
                size_t id;

                num3 = fabs((double)i - position.x);
                num4 = fabs((double)j - position.y);
                rc = tile_id_at(w, i, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (sqrt(num3 * num3 + num4 * num4) < num2 * 0.5
                    && tile_is_active(w, id)
                    && w->tile_type[id] == (uint16_t)TR_CRIM_TILE) {
                    tile_set_active(w, id, 0);
                    flag = 1;
                    num = 0.0;
                }
            }
        }
        position.x += vel.x;
        position.y += vel.y;
    }
    return TR_WG_OK;
}

/* WorldGen.CrimVein: WorldGen.cs:55946 */
int tr_worldgen_crim_vein(tr_worldgen_sim_t *sim, tr_vec2d_t position,
                          tr_vec2d_t velocity,
                          tr_worldgen_crim_workspace_t *workspace)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    double num;
    int32_t num2;
    int32_t draw;
    int32_t steps;
    int flag;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(workspace);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    rc = next_range_or_throw(rng, 15, 26, SITE_CV_RADIUS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)draw;
    flag = 1;
    vector2d = velocity;
    vector2d2 = position;
    rc = next_range_or_throw(rng, 100, 150, SITE_CV_LEN, &num2);
    if (rc != TR_WG_OK)
        return rc;
    if (velocity.y < 0.0)
        num2 = cs_sub(num2, 25);
    steps = 0;
    while (flag) {
        int32_t i;

        if (steps >= TR_CRIM_SCAN_CAP)
            return TR_WG_ERR_OVERFLOW;
        steps = cs_add(steps, 1);
        rc = next_range_or_throw(rng, -50, 51, SITE_CV_RAD_JIT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num += (double)draw * 0.02;
        if (num < 15.0)
            num = 15.0;
        if (num > 25.0)
            num = 25.0;
        rc = conv_i32(position.x - num / 2.0, &i);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)i < position.x + num / 2.0; i = cs_add(i, 1)) {
            int32_t j;

            rc = conv_i32(position.y - num / 2.0, &j);
            if (rc != TR_WG_OK)
                return rc;
            for (; (double)j < position.y + num / 2.0; j = cs_add(j, 1)) {
                double num3;
                double num4;
                double num5;
                size_t id;

                num3 = fabs((double)i - position.x);
                num4 = fabs((double)j - position.y);
                num5 = sqrt(num3 * num3 + num4 * num4);
                rc = tile_id_at(w, i, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (num5 < num * 0.2) {
                    tile_set_active(w, id, 0);
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                } else if (num5 < num * 0.5
                           && w->wall_type[id] != (uint16_t)TR_CRIM_WALL) {
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
                    if (num5 < num * 0.4)
                        w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                }
            }
        }
        rc = next_range_or_throw(rng, -50, 51, SITE_CV_AX, &draw);
        if (rc != TR_WG_OK)
            return rc;
        velocity.x += (double)draw * 0.05;
        rc = next_range_or_throw(rng, -50, 51, SITE_CV_AY, &draw);
        if (rc != TR_WG_OK)
            return rc;
        velocity.y += (double)draw * 0.05;
        if (velocity.y < vector2d.y - 0.75)
            velocity.y = vector2d.y - 0.75;
        if (velocity.y > vector2d.y + 0.75)
            velocity.y = vector2d.y + 0.75;
        if (velocity.x < vector2d.x - 0.75)
            velocity.x = vector2d.x - 0.75;
        if (velocity.x > vector2d.x + 0.75)
            velocity.x = vector2d.x + 0.75;
        position.x += velocity.x;
        position.y += velocity.y;
        if (fabs(position.x - vector2d2.x) + fabs(position.y - vector2d2.y)
            > (double)num2)
            flag = 0;
    }
    if (sim->heart_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->heart_count >= TR_CRIM_HEART_CAP)
        return TR_WG_ERR_OVERFLOW;
    rc = vec2d_to_point(position, &workspace->heart_x[sim->heart_count],
                        &workspace->heart_y[sim->heart_count]);
    if (rc != TR_WG_OK)
        return rc;
    sim->heart_pos_x[sim->heart_count] = workspace->heart_x[sim->heart_count];
    sim->heart_pos_y[sim->heart_count] = workspace->heart_y[sim->heart_count];
    sim->heart_count = cs_add(sim->heart_count, 1);
    return TR_WG_OK;
}

/* WorldGen.CrimPlaceHearts: WorldGen.cs:55870 */
int tr_worldgen_crim_place_hearts(tr_worldgen_sim_t *sim,
                                  tr_worldgen_crim_workspace_t *workspace)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t num;
    int32_t i;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(workspace);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->heart_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->heart_count > TR_CRIM_HEART_CAP)
        return TR_WG_ERR_OVERFLOW;
    w = sim->world;
    rng = &sim->gen_rand;
    num = 16;
    for (i = 0; i < sim->heart_count; i = cs_add(i, 1)) {
        int32_t x;
        int32_t y;
        int32_t j;

        rc = next_range_or_throw(rng, 16, 21, SITE_CH_OUTER, &num);
        if (rc != TR_WG_OK)
            return rc;
        x = workspace->heart_x[i];
        y = workspace->heart_y[i];
        for (j = cs_sub(x, num / 2); j < cs_add(x, num / 2);
             j = cs_add(j, 1)) {
            int32_t k;

            for (k = cs_sub(y, num / 2); k < cs_add(y, num / 2);
                 k = cs_add(k, 1)) {
                double num2;
                double num3;
                size_t id;

                num2 = fabs((double)cs_sub(j, x));
                num3 = fabs((double)cs_sub(k, y));
                if (sqrt(num2 * num2 + num3 * num3) < (double)num * 0.4) {
                    rc = tile_id_at(w, j, k, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                }
            }
        }
    }
    for (i = 0; i < sim->heart_count; i = cs_add(i, 1)) {
        int32_t x2;
        int32_t y2;
        int32_t m;

        rc = next_range_or_throw(rng, 10, 14, SITE_CH_INNER, &num);
        if (rc != TR_WG_OK)
            return rc;
        x2 = workspace->heart_x[i];
        y2 = workspace->heart_y[i];
        for (m = cs_sub(x2, num / 2); m < cs_add(x2, num / 2);
             m = cs_add(m, 1)) {
            int32_t n;

            for (n = cs_sub(y2, num / 2); n < cs_add(y2, num / 2);
                 n = cs_add(n, 1)) {
                double num4;
                double num5;
                size_t id;

                num4 = fabs((double)cs_sub(m, x2));
                num5 = fabs((double)cs_sub(n, y2));
                if (sqrt(num4 * num4 + num5 * num5) < (double)num * 0.3) {
                    rc = tile_id_at(w, m, n, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    tile_set_active(w, id, 0);
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                }
            }
        }
    }
    for (i = 0; i < sim->heart_count; i = cs_add(i, 1)) {
        rc = tr_worldgen_add_shadow_orb(sim, workspace->heart_x[i],
                                        workspace->heart_y[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.CrimStart: WorldGen.cs:55662 */
int tr_worldgen_crim_start(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           tr_worldgen_crim_workspace_t *workspace)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    tr_vec2d_t position;
    tr_vec2d_t vector2d;
    int32_t crim_dir;
    int32_t k;
    int32_t num;
    int32_t draw;
    int32_t num3;
    int32_t n;
    int32_t num14;
    int32_t num15;
    int32_t num20;
    int32_t num21;
    int32_t num23;
    int32_t num35;
    int32_t scan;
    double num2;
    double num22;
    int flag;
    int solid;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(workspace);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    crim_dir = 1;
    k = j;
    if ((double)k > sim->main_world_surface) {
        rc = conv_i32(sim->main_world_surface, &k);
        if (rc != TR_WG_OK)
            return rc;
    }
    scan = 0;
    for (;;) {
        rc = solid_tile(sim, i, k, &solid);
        if (rc != TR_WG_OK)
            return rc;
        if (solid)
            break;
        if (scan >= TR_CRIM_SCAN_CAP)
            return TR_WG_ERR_OVERFLOW;
        scan = cs_add(scan, 1);
        k = cs_add(k, 1);
    }
    num = k;
    position.x = (double)i;
    position.y = (double)k;
    rc = next_range_or_throw(rng, -20, 21, SITE_CS_VEL_X, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vector2d.x = (double)draw * 0.1;
    rc = next_range_or_throw(rng, 20, 201, SITE_CS_VEL_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vector2d.y = (double)draw * 0.01;
    if (vector2d.x < 0.0)
        crim_dir = -1;
    rc = next_range_or_throw(rng, 15, 26, SITE_CS_RADIUS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    flag = 1;
    num3 = 0;
    scan = 0;
    while (flag) {
        int32_t l;

        if (scan >= TR_CRIM_SCAN_CAP)
            return TR_WG_ERR_OVERFLOW;
        scan = cs_add(scan, 1);
        rc = next_range_or_throw(rng, -50, 51, SITE_CS_RAD_JIT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num2 += (double)draw * 0.01;
        if (num2 < 15.0)
            num2 = 15.0;
        if (num2 > 25.0)
            num2 = 25.0;
        rc = conv_i32(position.x - num2 / 2.0, &l);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)l < position.x + num2 / 2.0; l = cs_add(l, 1)) {
            int32_t m;

            rc = conv_i32(position.y - num2 / 2.0, &m);
            if (rc != TR_WG_OK)
                return rc;
            for (; (double)m < position.y + num2 / 2.0; m = cs_add(m, 1)) {
                double manh;
                size_t id;

                rc = tile_id_at(w, l, m, &id);
                if (rc != TR_WG_OK)
                    return rc;
                manh = fabs((double)l - position.x)
                    + fabs((double)m - position.y);
                if (m > num) {
                    if (manh < num2 * 0.3) {
                        tile_set_active(w, id, 0);
                        w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                    } else if (manh < num2 * 0.8
                               && w->wall_type[id]
                                      != (uint16_t)TR_CRIM_WALL) {
                        tile_set_active(w, id, 1);
                        w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
                        if (manh < num2 * 0.6)
                            w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                    }
                } else if (manh < num2 * 0.3 && tile_is_active(w, id)) {
                    tile_set_active(w, id, 0);
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                }
            }
        }
        if (position.x > (double)cs_add(i, 50))
            num3 = -100;
        if (position.x < (double)cs_sub(i, 50))
            num3 = 100;
        if (num3 < 0) {
            rc = next_range_or_throw(rng, 20, 51, SITE_CS_VX_NEG, &draw);
            if (rc != TR_WG_OK)
                return rc;
            vector2d.x -= (double)draw * 0.01;
        } else if (num3 > 0) {
            rc = next_range_or_throw(rng, 20, 51, SITE_CS_VX_POS, &draw);
            if (rc != TR_WG_OK)
                return rc;
            vector2d.x += (double)draw * 0.01;
        } else {
            rc = next_range_or_throw(rng, -50, 51, SITE_CS_VX_ZERO, &draw);
            if (rc != TR_WG_OK)
                return rc;
            vector2d.x += (double)draw * 0.01;
        }
        rc = next_range_or_throw(rng, -50, 51, SITE_CS_VY, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d.y += (double)draw * 0.01;
        if (vector2d.y < 0.25)
            vector2d.y = 0.25;
        if (vector2d.y > 2.0)
            vector2d.y = 2.0;
        if (vector2d.x < -2.0)
            vector2d.x = -2.0;
        if (vector2d.x > 2.0)
            vector2d.x = 2.0;
        position.x += vector2d.x;
        position.y += vector2d.y;
        if (position.y > sim->main_world_surface + 100.0)
            flag = 0;
    }
    rc = next_range_or_throw(rng, 40, 55, SITE_CS_BLOB_R, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    for (n = 0; n < 50; n = cs_add(n, 1)) {
        int32_t num4;
        int32_t num5;
        int32_t num6;
        int32_t px;
        int32_t py;

        rc = conv_i32(position.x, &px);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(position.y, &py);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -20, 21, SITE_CS_BLOB_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num4 = cs_add(px, draw);
        rc = next_range_or_throw(rng, -20, 21, SITE_CS_BLOB_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num5 = cs_add(py, draw);
        rc = conv_i32((double)num4 - num2 / 2.0, &num6);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)num6 < (double)num4 + num2 / 2.0;
             num6 = cs_add(num6, 1)) {
            int32_t num7;

            rc = conv_i32((double)num5 - num2 / 2.0, &num7);
            if (rc != TR_WG_OK)
                return rc;
            for (; (double)num7 < (double)num5 + num2 / 2.0;
                 num7 = cs_add(num7, 1)) {
                double num8;
                double num9;
                double num10;
                double num11;
                double num12;
                double num13;
                size_t id;

                num8 = fabs((double)cs_sub(num6, num4));
                num9 = fabs((double)cs_sub(num7, num5));
                rc = next_range_or_throw(rng, -20, 21, SITE_CS_BLOB_SX, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num10 = 1.0 + (double)draw * 0.01;
                rc = next_range_or_throw(rng, -20, 21, SITE_CS_BLOB_SY, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num11 = 1.0 + (double)draw * 0.01;
                num12 = num8 * num10;
                num9 *= num11;
                num13 = sqrt(num12 * num12 + num9 * num9);
                rc = tile_id_at(w, num6, num7, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (num13 < num2 * 0.25) {
                    tile_set_active(w, id, 0);
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                } else if (num13 < num2 * 0.4
                           && w->wall_type[id] != (uint16_t)TR_CRIM_WALL) {
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
                    if (num13 < num2 * 0.35)
                        w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                }
            }
        }
    }
    rc = next_range_or_throw(rng, 5, 9, SITE_CS_VEIN_N, &num14);
    if (rc != TR_WG_OK)
        return rc;
    if (num14 < 0 || num14 > TR_CRIM_VEIN_CAP)
        return TR_WG_ERR_RANGE;
    for (num15 = 0; num15 < num14; num15 = cs_add(num15, 1)) {
        int32_t num16;
        int32_t num17;
        int32_t num18;
        int flag2;
        tr_vec2d_t vector2d2;

        rc = conv_i32(position.x, &num16);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(position.y, &num17);
        if (rc != TR_WG_OK)
            return rc;
        num18 = 0;
        flag2 = 1;
        rc = next_range_or_throw(rng, -20, 21, SITE_CS_VEIN_VX, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.x = (double)draw * 0.15;
        rc = next_range_or_throw(rng, 0, 21, SITE_CS_VEIN_VY, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.y = (double)draw * 0.15;
        while (flag2) {
            rc = next_range_or_throw(rng, -20, 21, SITE_CS_VEIN_VX, &draw);
            if (rc != TR_WG_OK)
                return rc;
            vector2d2.x = (double)draw * 0.15;
            rc = next_range_or_throw(rng, 0, 21, SITE_CS_VEIN_VY, &draw);
            if (rc != TR_WG_OK)
                return rc;
            vector2d2.y = (double)draw * 0.15;
            while (fabs(vector2d2.x) + fabs(vector2d2.y) < 1.5) {
                rc = next_range_or_throw(rng, -20, 21, SITE_CS_VEIN_VX, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                vector2d2.x = (double)draw * 0.15;
                rc = next_range_or_throw(rng, 0, 21, SITE_CS_VEIN_VY, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                vector2d2.y = (double)draw * 0.15;
            }
            flag2 = 0;
            {
                int32_t num19;

                for (num19 = 0; num19 < num15; num19 = cs_add(num19, 1)) {
                    /* Oracle compares vector2D (tunnel velocity), not
                     * vector2D2. WorldGen.cs:55783 */
                    if (vector2d.x > workspace->vein_vel[num19].x - 0.75
                        && vector2d.x < workspace->vein_vel[num19].x + 0.75
                        && vector2d.y > workspace->vein_vel[num19].y - 0.75
                        && vector2d.y < workspace->vein_vel[num19].y + 0.75) {
                        flag2 = 1;
                        num18 = cs_add(num18, 1);
                        break;
                    }
                }
            }
            if (num18 > 10000)
                break;
        }
        workspace->vein_vel[num15] = vector2d2;
        {
            tr_vec2d_t origin;

            origin.x = (double)num16;
            origin.y = (double)num17;
            rc = tr_worldgen_crim_vein(sim, origin, vector2d2, workspace);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    num20 = sim->identity.max_tiles_x;
    num21 = 0;
    position.x = (double)i;
    position.y = (double)num;
    rc = next_range_or_throw(rng, 25, 35, SITE_CS_NECK_R, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    rc = next_range_or_throw(rng, 0, 6, SITE_CS_NECK_DROP, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num22 = (double)draw;
    for (num23 = 0; num23 < 50; num23 = cs_add(num23, 1)) {
        int32_t num25;
        int32_t num26;
        int32_t num27;
        int32_t px;
        int32_t py;

        if (num22 > 0.0) {
            double num24;

            rc = next_range_or_throw(rng, 10, 30, SITE_CS_NECK_DY, &draw);
            if (rc != TR_WG_OK)
                return rc;
            num24 = (double)draw * 0.01;
            num22 -= num24;
            position.y -= num24;
        }
        rc = conv_i32(position.x, &px);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(position.y, &py);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -2, 3, SITE_CS_NECK_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num25 = cs_add(px, draw);
        rc = next_range_or_throw(rng, -2, 3, SITE_CS_NECK_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num26 = cs_add(py, draw);
        rc = conv_i32((double)num25 - num2 / 2.0, &num27);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)num27 < (double)num25 + num2 / 2.0;
             num27 = cs_add(num27, 1)) {
            int32_t num28;

            rc = conv_i32((double)num26 - num2 / 2.0, &num28);
            if (rc != TR_WG_OK)
                return rc;
            for (; (double)num28 < (double)num26 + num2 / 2.0;
                 num28 = cs_add(num28, 1)) {
                double num29;
                double num30;
                double num31;
                double num32;
                double num33;
                double num34;
                size_t id;

                num29 = fabs((double)cs_sub(num27, num25));
                num30 = fabs((double)cs_sub(num28, num26));
                rc = next_range_or_throw(rng, -20, 21, SITE_CS_NECK_SX, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num31 = 1.0 + (double)draw * 0.005;
                rc = next_range_or_throw(rng, -20, 21, SITE_CS_NECK_SY, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num32 = 1.0 + (double)draw * 0.005;
                num33 = num29 * num31;
                num30 *= num32;
                num34 = sqrt(num33 * num33 + num30 * num30);
                rc = tile_id_at(w, num27, num28, &id);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 90, 111, SITE_CS_NECK_CUT, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (num34 < num2 * 0.2 * ((double)draw * 0.01)) {
                    tile_set_active(w, id, 0);
                    w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                } else {
                    if (!(num34 < num2 * 0.45))
                        continue;
                    if (num27 < num20)
                        num20 = num27;
                    if (num27 > num21)
                        num21 = num27;
                    if (w->wall_type[id] != (uint16_t)TR_CRIM_WALL) {
                        tile_set_active(w, id, 1);
                        w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
                        if (num34 < num2 * 0.35)
                            w->wall_type[id] = (uint16_t)TR_CRIM_WALL;
                    }
                }
            }
        }
    }
    for (num35 = num20; num35 <= num21; num35 = cs_add(num35, 1)) {
        int32_t num36;
        int32_t num37;

        num36 = num;
        scan = 0;
        for (;;) {
            size_t id;
            int keep;

            rc = tile_id_at(w, num35, num36, &id);
            if (rc != TR_WG_OK)
                return rc;
            keep = 0;
            if (w->tile_type[id] == (uint16_t)TR_CRIM_TILE
                && tile_is_active(w, id))
                keep = 1;
            if (!keep && w->wall_type[id] == (uint16_t)TR_CRIM_WALL)
                keep = 1;
            if (!keep)
                break;
            if (scan >= TR_CRIM_SCAN_CAP)
                return TR_WG_ERR_OVERFLOW;
            scan = cs_add(scan, 1);
            num36 = cs_add(num36, 1);
        }
        rc = next_range_or_throw(rng, 15, 20, SITE_CS_FILL_N, &num37);
        if (rc != TR_WG_OK)
            return rc;
        scan = 0;
        for (;;) {
            size_t id;

            rc = tile_id_at(w, num35, num36, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_is_active(w, id))
                break;
            if (num37 <= 0)
                break;
            if (w->wall_type[id] == (uint16_t)TR_CRIM_WALL)
                break;
            num37 = cs_sub(num37, 1);
            w->tile_type[id] = (uint16_t)TR_CRIM_TILE;
            tile_set_active(w, id, 1);
            if (scan >= TR_CRIM_SCAN_CAP)
                return TR_WG_ERR_OVERFLOW;
            scan = cs_add(scan, 1);
            num36 = cs_add(num36, 1);
        }
    }
    return tr_worldgen_crim_ent(sim, position, crim_dir);
}
