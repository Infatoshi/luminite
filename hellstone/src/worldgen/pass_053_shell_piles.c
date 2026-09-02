#include "terraria/worldgen_pass_053_shell_piles.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_P53_LEFT_COIN = 5300,
    SITE_P53_LEFT_X5 = 5301,
    SITE_P53_LEFT_X10_COIN = 5302,
    SITE_P53_LEFT_X10 = 5303,
    SITE_P53_LEFT_X15_COIN = 5304,
    SITE_P53_LEFT_X15 = 5305,
    SITE_P53_LEFT_MAIN = 5306,
    SITE_P53_LEFT_COUNT = 5307,
    SITE_P53_LEFT_P1 = 5308,
    SITE_P53_LEFT_D1 = 5309,
    SITE_P53_LEFT_P2 = 5310,
    SITE_P53_LEFT_D2 = 5311,
    SITE_P53_LEFT_P3 = 5312,
    SITE_P53_LEFT_D3 = 5313,
    SITE_P53_LEFT_P4 = 5314,
    SITE_P53_LEFT_D4 = 5315,
    SITE_P53_LEFT_P5 = 5316,
    SITE_P53_LEFT_D5 = 5317,
    SITE_P53_RIGHT_COIN = 5318,
    SITE_P53_RIGHT_X5 = 5319,
    SITE_P53_RIGHT_X10_COIN = 5320,
    SITE_P53_RIGHT_X10 = 5321,
    SITE_P53_RIGHT_X15_COIN = 5322,
    SITE_P53_RIGHT_X15 = 5323,
    SITE_P53_RIGHT_MAIN = 5324,
    SITE_P53_RIGHT_COUNT = 5325,
    SITE_P53_RIGHT_P1 = 5326,
    SITE_P53_RIGHT_D1 = 5327,
    SITE_P53_RIGHT_P2 = 5328,
    SITE_P53_RIGHT_D2 = 5329,
    SITE_P53_RIGHT_P3 = 5330,
    SITE_P53_RIGHT_D3 = 5331,
    SITE_P53_RIGHT_P4 = 5332,
    SITE_P53_RIGHT_D4 = 5333,
    SITE_P53_RIGHT_P5 = 5334,
    SITE_P53_RIGHT_D5 = 5335,
    SITE_P53_VEL_X = 5336,
    SITE_P53_VEL_Y = 5337,
    SITE_P53_SIZE = 5338,
    SITE_P53_SIZE_BONUS = 5339,
    SITE_P53_STEPS = 5340,
    SITE_P53_RADIUS = 5341,
    SITE_P53_FILL = 5342,
    SITE_P53_STEER_X = 5343,
    SITE_P53_STEER_Y = 5344
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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
    /* WorldGen.cs 9779 MarblePileWithStatues and 9803 notTheBees skip.
     * Fail closed on every secret seed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_SHELL_PILE
        || sim->tile_solid_top_len <= TR_TILE_SHELL_PILE)
        return TR_WG_ERR_RANGE;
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
    if (max_exclusive < 0)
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

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    /* Main.tile indexer throws on OOB. Native RANGE. */
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    /* Tile.active(): Tile.TML.VanillaRemapping.cs 26 => HasTile. */
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    /* Tile.active(bool): Tile.TML.VanillaRemapping.cs 28 => HasTile. */
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    /* Tile.halfBrick setter, Tile.cs 577-583. Only the half bit. */
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    /* Tile.slope setter, Tile.cs 597-599. */
    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

/* Vector2D.Length: sqrt(x*x + y*y). ReLogic/Utilities/Vector2D.cs 57. */
static double vec_length(double x, double y)
{
    return sqrt(x * x + y * y);
}

/* Terraria.Utils.Clamp via IComparable.CompareTo for double. Utils.cs 116-124.
 * ShellPile discards the return; Vector2D fields are unchanged. */
static double utils_clamp(double value, double min, double max)
{
    if (value > max)
        return max;
    if (value < min)
        return min;
    return value;
}

static int write_pile_cell(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           uint16_t type)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 5641-5644 / 5646-5649 / 5651-5654 / 5656-5659 / 5668-5671:
     * type, active(true), halfBrick(false), slope(0). Frames stay. */
    w->tile_type[id] = type;
    set_active(w, id, 1);
    set_half(w, id, 0);
    set_slope(w, id, 0);
    if (!sim->gen) {
        /* WorldGen.cs 5664-5665, 5672-5673. Type 495 is not in
         * is_supported_frame_center; worldgen sets WorldGen.gen so this
         * branch is skipped on the standard fixture. */
        rc = tr_worldgen_square_tile_frame(sim, x, y, 1);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_shell_pile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int *placed)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    int32_t num;
    int32_t num2_i;
    int32_t num3;
    int32_t draw;
    double num2;
    int solid;
    int rc;
    size_t id;

    /* WorldGen.ShellPile, WorldGen.cs 5606-5689. */
    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    num = y;
    for (;;) {
        solid = tr_worldgen_solid_tile(sim, x, num, 0);
        if (solid < 0)
            return solid;
        if (solid)
            break;
        num = cs_add(num, 1);
        /* WorldGen.cs 5611: (double)num > Main.worldSurface. */
        if ((double)num > sim->main_world_surface) {
            *placed = 0;
            return TR_WG_OK;
        }
    }
    rc = tile_id_at(w, x, num, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id] != (uint16_t)TR_TILE_SAND_P53) {
        *placed = 0;
        return TR_WG_OK;
    }
    if (w->wall_type[id] > 0) {
        *placed = 0;
        return TR_WG_OK;
    }
    num = cs_sub(num, 1);
    vector2d.x = (double)x;
    vector2d.y = (double)num;
    vector2d2.x = 0.0;
    vector2d2.y = 0.0;
    vector2d2.x = tr_rng_next_double(rng, SITE_P53_VEL_X) * 0.6 - 0.3;
    vector2d2.y = tr_rng_next_double(rng, SITE_P53_VEL_Y) * 0.5 + 0.5;
    rc = next_range_or_throw(rng, 2, 4, SITE_P53_SIZE, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    rc = next_max_or_throw(rng, 10, SITE_P53_SIZE_BONUS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0)
        num2 += 1.0;
    rc = next_range_or_throw(rng, 3, 6, SITE_P53_STEPS, &num3);
    if (rc != TR_WG_OK)
        return rc;
    while (num3 > 0) {
        int32_t i;
        int32_t span;

        num3 = cs_sub(num3, 1);
        rc = conv_i32(num2, &num2_i);
        if (rc != TR_WG_OK)
            return rc;
        span = cs_mul(num2_i, 4);
        for (i = cs_sub(x, span); (double)i <= (double)x + num2 * 4.0;
             i = cs_add(i, 1)) {
            int32_t num4;

            num4 = cs_add(num, span);
            while ((double)num4 > (double)num - num2 * 4.0) {
                double num5;
                tr_vec2d_t vector2d3;
                int fill;

                rc = next_range_or_throw(rng, 70, 91, SITE_P53_RADIUS, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num5 = num2 * (double)draw * 0.01;
                vector2d3.x = vector2d.x - (double)i;
                vector2d3.y = vector2d.y - (double)num4;
                vector2d3.x *= 0.6;
                if (vec_length(vector2d3.x, vector2d3.y) < num5) {
                    if (num4 <= cs_add(num, 1))
                        fill = 1;
                    else {
                        rc = next_max_or_throw(rng, 6, SITE_P53_FILL, &draw);
                        if (rc != TR_WG_OK)
                            return rc;
                        fill = (draw == 0);
                    }
                    if (fill) {
                        int below_active;
                        size_t below;

                        rc = write_pile_cell(sim, i, num4,
                                             (uint16_t)TR_TILE_SHELL_PILE);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, i, cs_add(num4, 1), &below);
                        if (rc != TR_WG_OK)
                            return rc;
                        below_active = tile_active(w, below);
                        if (!below_active) {
                            rc = write_pile_cell(sim, i, cs_add(num4, 1),
                                                 (uint16_t)TR_TILE_SHELL_PILE);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tile_id_at(w, i, cs_add(num4, 2), &below);
                            if (rc != TR_WG_OK)
                                return rc;
                            below_active = tile_active(w, below);
                            if (!below_active) {
                                rc = write_pile_cell(sim, i, cs_add(num4, 2),
                                                     (uint16_t)TR_TILE_SAND_P53);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = tile_id_at(w, i, cs_add(num4, 3), &below);
                                if (rc != TR_WG_OK)
                                    return rc;
                                below_active = tile_active(w, below);
                                if (!below_active) {
                                    rc = write_pile_cell(
                                        sim, i, cs_add(num4, 3),
                                        (uint16_t)TR_TILE_HARDENED_SAND_P53);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                }
                            }
                        }
                    } else {
                        rc = tile_id_at(w, i, num4, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[id] != (uint16_t)TR_TILE_SHELL_PILE) {
                            rc = write_pile_cell(sim, i, num4,
                                                 (uint16_t)TR_TILE_SAND_P53);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                }
                num4 = cs_sub(num4, 1);
            }
        }
        vector2d.x += vector2d2.x;
        vector2d.y += vector2d2.y;
        vector2d2.x += tr_rng_next_double(rng, SITE_P53_STEER_X) * 0.2 - 0.1;
        vector2d2.y += tr_rng_next_double(rng, SITE_P53_STEER_Y) * 0.2 - 0.1;
        (void)utils_clamp(vector2d2.x, -0.3, 0.3);
        (void)utils_clamp(vector2d2.y, 0.5, 1.0);
    }
    *placed = 1;
    return TR_WG_OK;
}

static int maybe_offset_pile(tr_worldgen_sim_t *sim, int32_t x_base,
                             int32_t y, int add, int32_t lo, int32_t hi,
                             int32_t max_value, uint32_t coin_site,
                             uint32_t dist_site)
{
    int32_t coin;
    int32_t dist;
    int32_t x;
    int placed;
    int rc;

    rc = next_max_or_throw(&sim->gen_rand, max_value, coin_site, &coin);
    if (rc != TR_WG_OK)
        return rc;
    if (coin != 0)
        return TR_WG_OK;
    rc = next_range_or_throw(&sim->gen_rand, lo, hi, dist_site, &dist);
    if (rc != TR_WG_OK)
        return rc;
    if (add)
        x = cs_add(x_base, dist);
    else
        x = cs_sub(x_base, dist);
    return tr_worldgen_shell_pile(sim, x, y, &placed);
}

static int run_left_shells(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t num595;
    int32_t draw;
    int32_t max_value9;
    int placed;
    int rc;

    /* WorldGen.cs 9806-9843. Bounds re-read GenVars each iteration. */
    w = sim->world;
    for (num595 = cs_sub(sim->shell_start_x_left, 20);
         num595 <= cs_add(sim->shell_start_x_left, 20);
         num595 = cs_add(num595, 1)) {
        int32_t num596;

        for (num596 = cs_sub(sim->shell_start_y_left, 10);
             num596 <= cs_add(sim->shell_start_y_left, 10);
             num596 = cs_add(num596, 1)) {
            size_t here;
            size_t above;
            size_t left;

            rc = tile_id_at(w, num595, num596, &here);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num595, cs_sub(num596, 1), &above);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_sub(num595, 1), num596, &left);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_active(w, here)
                && w->tile_type[here] == (uint16_t)TR_TILE_SAND_P53
                && !tile_active(w, above) && w->liquid[above].amount == 0
                && !tile_active(w, left) && w->liquid[left].amount > 0) {
                sim->shell_start_x_left = num595;
                sim->shell_start_y_left = num596;
            }
        }
    }
    sim->shell_start_y_left = cs_sub(sim->shell_start_y_left, 50);
    rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P53_LEFT_X5, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->shell_start_x_left = cs_sub(sim->shell_start_x_left, draw);
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P53_LEFT_X10_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = next_max_or_throw(&sim->gen_rand, 10, SITE_P53_LEFT_X10, &draw);
        if (rc != TR_WG_OK)
            return rc;
        sim->shell_start_x_left = cs_sub(sim->shell_start_x_left, draw);
    }
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P53_LEFT_X15_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = next_max_or_throw(&sim->gen_rand, 15, SITE_P53_LEFT_X15, &draw);
        if (rc != TR_WG_OK)
            return rc;
        sim->shell_start_x_left = cs_sub(sim->shell_start_x_left, draw);
    }
    rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P53_LEFT_MAIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw != 0) {
        rc = tr_worldgen_shell_pile(sim, sim->shell_start_x_left,
                                    sim->shell_start_y_left, &placed);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = next_range_or_throw(&sim->gen_rand, 2, 4, SITE_P53_LEFT_COUNT,
                             &max_value9);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_left, sim->shell_start_y_left,
                           0, 10, 35, max_value9, SITE_P53_LEFT_P1,
                           SITE_P53_LEFT_D1);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_left, sim->shell_start_y_left,
                           0, 40, 65, max_value9, SITE_P53_LEFT_P2,
                           SITE_P53_LEFT_D2);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_left, sim->shell_start_y_left,
                           0, 70, 95, max_value9, SITE_P53_LEFT_P3,
                           SITE_P53_LEFT_D3);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_left, sim->shell_start_y_left,
                           0, 100, 125, max_value9, SITE_P53_LEFT_P4,
                           SITE_P53_LEFT_D4);
    if (rc != TR_WG_OK)
        return rc;
    return maybe_offset_pile(sim, sim->shell_start_x_left,
                             sim->shell_start_y_left, 1, 10, 25, max_value9,
                             SITE_P53_LEFT_P5, SITE_P53_LEFT_D5);
}

static int run_right_shells(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t num597;
    int32_t draw;
    int32_t max_value10;
    int placed;
    int rc;

    /* WorldGen.cs 9845-9883. The Next(2)/Next(10) and Next(3)/Next(15)
     * jitters write shellStartXLeft, not XRight. Preserve that. */
    w = sim->world;
    for (num597 = cs_sub(sim->shell_start_x_right, 20);
         num597 <= cs_add(sim->shell_start_x_right, 20);
         num597 = cs_add(num597, 1)) {
        int32_t num598;

        for (num598 = cs_sub(sim->shell_start_y_right, 10);
             num598 <= cs_add(sim->shell_start_y_right, 10);
             num598 = cs_add(num598, 1)) {
            size_t here;
            size_t above;
            size_t right;

            rc = tile_id_at(w, num597, num598, &here);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num597, cs_sub(num598, 1), &above);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_add(num597, 1), num598, &right);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_active(w, here)
                && w->tile_type[here] == (uint16_t)TR_TILE_SAND_P53
                && !tile_active(w, above) && w->liquid[above].amount == 0
                && !tile_active(w, right) && w->liquid[right].amount > 0) {
                sim->shell_start_x_right = num597;
                sim->shell_start_y_right = num598;
            }
        }
    }
    sim->shell_start_y_right = cs_sub(sim->shell_start_y_right, 50);
    rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P53_RIGHT_X5, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->shell_start_x_right = cs_add(sim->shell_start_x_right, draw);
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P53_RIGHT_X10_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = next_max_or_throw(&sim->gen_rand, 10, SITE_P53_RIGHT_X10, &draw);
        if (rc != TR_WG_OK)
            return rc;
        sim->shell_start_x_left = cs_add(sim->shell_start_x_left, draw);
    }
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P53_RIGHT_X15_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = next_max_or_throw(&sim->gen_rand, 15, SITE_P53_RIGHT_X15, &draw);
        if (rc != TR_WG_OK)
            return rc;
        sim->shell_start_x_left = cs_add(sim->shell_start_x_left, draw);
    }
    rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P53_RIGHT_MAIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw != 0) {
        rc = tr_worldgen_shell_pile(sim, sim->shell_start_x_right,
                                    sim->shell_start_y_right, &placed);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = next_range_or_throw(&sim->gen_rand, 2, 4, SITE_P53_RIGHT_COUNT,
                             &max_value10);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_right,
                           sim->shell_start_y_right, 1, 10, 35, max_value10,
                           SITE_P53_RIGHT_P1, SITE_P53_RIGHT_D1);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_right,
                           sim->shell_start_y_right, 1, 40, 65, max_value10,
                           SITE_P53_RIGHT_P2, SITE_P53_RIGHT_D2);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_right,
                           sim->shell_start_y_right, 1, 70, 95, max_value10,
                           SITE_P53_RIGHT_P3, SITE_P53_RIGHT_D3);
    if (rc != TR_WG_OK)
        return rc;
    rc = maybe_offset_pile(sim, sim->shell_start_x_right,
                           sim->shell_start_y_right, 1, 100, 125, max_value10,
                           SITE_P53_RIGHT_P4, SITE_P53_RIGHT_D4);
    if (rc != TR_WG_OK)
        return rc;
    return maybe_offset_pile(sim, sim->shell_start_x_right,
                             sim->shell_start_y_right, 0, 10, 25, max_value10,
                             SITE_P53_RIGHT_P5, SITE_P53_RIGHT_D5);
}

int tr_worldgen_pass_053_shell_piles(tr_worldgen_sim_t *sim)
{
    int32_t draw;
    int rc;

    /* WorldGen.cs 9778-9885 Shell Piles lambda. */
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->identity.max_tiles_x > sim->world->width
        || sim->identity.max_tiles_y > sim->world->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 9803-9884: if (!notTheBees). progress.Set is presentation. */
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P53_LEFT_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = run_left_shells(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P53_RIGHT_COIN, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = run_right_shells(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
