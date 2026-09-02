#include "terraria/worldgen_oasis_helpers.h"

#include <math.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    TR_OASIS_SPACING = 350,
    TR_OASIS_WIDTH_MIN = 45,
    TR_OASIS_WIDTH_MAX = 61,
    TR_OASIS_PAD = 50,
    TR_OASIS_SCAN_EXTRA_Y = 4,
    TR_OASIS_EDGE_DROP = 5,
    TR_OASIS_EDGE_WALK = 20,
    TR_OASIS_BRIDGE_SCAN = 50,
    SITE_P52_WIDTH = 5203,
    SITE_P52_JITTER = 5204,
    SITE_P52_BRIDGE = 5205,
    SITE_P52_BRIDGE_H = 5206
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
    if (sim->tile_solid_len <= TR_OASIS_TILE_HARDENED_SAND
        || sim->tile_solid_top_len <= TR_OASIS_TILE_HARDENED_SAND)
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

/* C# Math.Abs(int) throws OverflowException on Int32.MinValue. */
static int math_abs_i32(int32_t x, int32_t *out)
{
    if (x == INT32_MIN)
        return TR_WG_ERR_OVERFLOW;
    *out = x < 0 ? -x : x;
    return TR_WG_OK;
}

static int tile_id_at(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      size_t *id)
{
    /* Main.tile indexer throws on OOB vs Main.maxTilesX/Y. Native RANGE. */
    if (x < 0 || y < 0 || x >= sim->identity.max_tiles_x
        || y >= sim->identity.max_tiles_y)
        return TR_WG_ERR_RANGE;
    if (!tr_worldgen_tile_in_array(sim->world, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(sim->world, x, y);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    /* Tile.active(): Tile.TML.VanillaRemapping.cs 26 => HasTile. */
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    /* Tile.active(bool): Tile.TML.VanillaRemapping.cs 28. */
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void slope_zero(tr_world_t *w, size_t id)
{
    /* Tile.slope(0): Tile.TML.VanillaRemapping.cs 60. */
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
}

static void half_brick_false(tr_world_t *w, size_t id)
{
    /* Tile.halfBrick(false): Tile.TML.VanillaRemapping.cs 68. */
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

/*
 * INTEGRATE: replace with tr_worldgen_tile_set_lava once tile_query owns it.
 * Tile.lava(false): Tile.TML.VanillaRemapping.cs 159 => SetIsLiquidType
 * (line 266): if LiquidType == Lava, LiquidType = Water (0). Skip/checking
 * bits stay.
 */
static void lava_false(tr_world_t *w, size_t id)
{
    uint8_t flags;
    uint8_t ltype;

    flags = w->liquid[id].flags;
    ltype = (uint8_t)(flags & TR_LIQUID_TYPE_MASK);
    if (ltype == (uint8_t)TR_LIQUID_LAVA)
        w->liquid[id].flags = (uint8_t)(flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
}

static int solid_at(const tr_worldgen_sim_t *sim, int32_t type, int *solid)
{
    int v;

    /* Main.tileSolid[type] throws IndexOutOfRange. Native RANGE. */
    v = tr_worldgen_tile_solid(sim, type);
    if (v < 0)
        return TR_WG_ERR_RANGE;
    *solid = v;
    return TR_WG_OK;
}

static int solid_top_at(const tr_worldgen_sim_t *sim, int32_t type, int *top)
{
    if (sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (type < 0 || type >= sim->tile_solid_top_len)
        return TR_WG_ERR_RANGE;
    *top = sim->tile_solid_top[type] != 0;
    return TR_WG_OK;
}

/*
 * Vector2D.Distance, ReLogic/Utilities/Vector2D.cs 106-111, plus
 * Point.ToVector2D, Utils.cs 1015. Spacing is WorldGen.cs 5931-5935.
 */
static int oasis_too_close(const tr_worldgen_oasis_workspace_t *ws,
                           int32_t num, int32_t x, int32_t y, int *too_close)
{
    int32_t j;

    *too_close = 0;
    if (num < 0 || num > TR_OASIS_MAX)
        return TR_WG_ERR_RANGE;
    for (j = 0; j < num; j = cs_add(j, 1)) {
        double dx;
        double dy;
        double dist;

        dx = (double)ws->position_x[j] - (double)x;
        dy = (double)ws->position_y[j] - (double)y;
        dist = sqrt(dx * dx + dy * dy);
        if (dist < (double)TR_OASIS_SPACING) {
            *too_close = 1;
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_place_oasis(tr_worldgen_sim_t *sim,
                            tr_worldgen_oasis_workspace_t *workspace,
                            int32_t x, int32_t y, int *placed)
{
    tr_world_t *w;
    size_t id;
    int32_t i;
    int32_t num2;
    int32_t oasis_height;
    int32_t num3;
    int32_t num4;
    int32_t k;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t m;
    int32_t num17;
    int32_t num18;
    int rc;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    /* WorldGen.PlaceOasis, WorldGen.cs 5919-6107. */
    i = y;
    rc = tile_id_at(sim, x, i, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!(!tile_active(w, id) && (int32_t)w->wall_type[id] == 0))
        return TR_WG_OK;

    /* WorldGen.cs 5923-5924. Empty body; short-circuit active then wall. */
    for (;;) {
        rc = tile_id_at(sim, x, i, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!(!tile_active(w, id) && (int32_t)w->wall_type[id] == 0
              && (double)i <= sim->main_world_surface))
            break;
        i = cs_add(i, 1);
    }

    /* WorldGen.cs 5926-5930. */
    if ((double)i > sim->main_world_surface - 10.0)
        return TR_WG_OK;
    rc = tile_id_at(sim, x, i, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id] != (uint16_t)TR_OASIS_TILE_SAND)
        return TR_WG_OK;

    {
        int too_close;

        rc = oasis_too_close(workspace, sim->num_oasis, x, i, &too_close);
        if (rc != TR_WG_OK)
            return rc;
        if (too_close)
            return TR_WG_OK;
    }

    /* WorldGen.cs 5938: genRand.Next(45, 61). */
    rc = next_range_or_throw(&sim->gen_rand, TR_OASIS_WIDTH_MIN,
                             TR_OASIS_WIDTH_MAX, SITE_P52_WIDTH, &num2);
    if (rc != TR_WG_OK)
        return rc;
    oasis_height = TR_OASIS_HEIGHT;
    num3 = cs_add(num2, TR_OASIS_PAD);
    num4 = TR_OASIS_SCAN_EXTRA_Y;
    for (k = cs_sub(x, num3); k <= cs_add(x, num3); k = cs_add(k, 1)) {
        int32_t l;
        int32_t l_hi;

        l_hi = cs_add(cs_add(i, oasis_height), num4);
        for (l = cs_sub(i, oasis_height); l <= l_hi; l = cs_add(l, 1)) {
            int32_t abs_kx;
            int32_t abs_li;
            int32_t half_h;
            int solid;

            rc = tile_id_at(sim, k, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(k, x), &abs_kx);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(l, i), &abs_li);
            if (rc != TR_WG_OK)
                return rc;
            half_h = oasis_height / 2;
            if (tile_active(w, id)) {
                rc = solid_at(sim, (int32_t)w->tile_type[id], &solid);
                if (rc != TR_WG_OK)
                    return rc;
                if (solid) {
                    if ((w->tile_type[id]
                             == (uint16_t)TR_OASIS_TILE_SANDSTONE_BRICK
                         || w->tile_type[id]
                             == (uint16_t)TR_OASIS_TILE_HARDENED_SAND)
                        && abs_kx < num2 && abs_li < half_h)
                        return TR_WG_OK;
                    if (w->tile_type[id] != (uint16_t)TR_OASIS_TILE_SAND)
                        return TR_WG_OK;
                }
            } else if ((w->liquid[id].amount > 0
                        || (int32_t)w->wall_type[id] > 0)
                       && abs_kx < num2 && abs_li < half_h) {
                return TR_WG_OK;
            }
        }

        /*
         * WorldGen.cs 5959: `k > X - num2/2 && k < X - num2/2` is never
         * true. Kept to match the oracle control flow.
         */
        {
            int32_t half_w;
            int32_t edge;

            half_w = num2 / 2;
            edge = cs_sub(x, half_w);
            if (k > edge && k < edge) {
                size_t above;
                size_t below;

                rc = tile_id_at(sim, k, cs_sub(i, 6), &above);
                if (rc != TR_WG_OK)
                    return rc;
                if (tile_active(w, above))
                    return TR_WG_OK;
                rc = tile_id_at(sim, k, cs_add(i, 1), &below);
                if (rc != TR_WG_OK)
                    return rc;
                if (!tile_active(w, below))
                    return TR_WG_OK;
            }
        }
    }

    /* WorldGen.cs 5968-5974. */
    num5 = TR_OASIS_EDGE_DROP;
    num6 = i;
    for (;;) {
        size_t left;
        size_t right;
        int left_ok;
        int right_ok;

        rc = tile_id_at(sim, cs_sub(x, num2), cs_add(i, num5), &left);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(sim, cs_add(x, num2), cs_add(i, num5), &right);
        if (rc != TR_WG_OK)
            return rc;
        left_ok = tile_active(w, left) && (int32_t)w->wall_type[left] == 0;
        right_ok = tile_active(w, right) && (int32_t)w->wall_type[right] == 0;
        if (left_ok && right_ok)
            break;
        i = cs_add(i, 1);
        if (cs_sub(i, num6) > TR_OASIS_EDGE_WALK)
            break;
    }

    /* WorldGen.cs 5976-5991. */
    num7 = num2 / 2;
    num8 = cs_sub(x, cs_mul(num2, 3));
    num9 = cs_add(x, cs_mul(num2, 3));
    num10 = cs_sub(i, cs_mul(oasis_height, 4));
    num11 = cs_add(i, cs_mul(oasis_height, 3));
    if (num8 < 0)
        num8 = 0;
    if (num9 > sim->identity.max_tiles_x)
        num9 = sim->identity.max_tiles_x;
    if (num10 < 0)
        num10 = 0;
    if (num11 > sim->identity.max_tiles_y)
        num11 = sim->identity.max_tiles_y;

    /* WorldGen.cs 5993-6029. NextDouble is drawn for every (m,n) cell. */
    for (m = num8; m < num9; m = cs_add(m, 1)) {
        int32_t n;

        for (n = num10; n < num11; n = cs_add(n, 1)) {
            int32_t abs_mx;
            int32_t abs_ni;
            double num12;
            double num13;
            double num14;
            double num15;
            double num16;
            int32_t denom;

            rc = tile_id_at(sim, m, n, &id);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(m, x), &abs_mx);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(n, i), &abs_ni);
            if (rc != TR_WG_OK)
                return rc;
            num12 = (double)abs_mx * 0.7;
            num13 = (double)abs_ni * 1.35;
            num14 = sqrt(num12 * num12 + num13 * num13);
            num15 = (double)num7
                * (0.53 + tr_rng_next_double(&sim->gen_rand, SITE_P52_JITTER)
                       * 0.04);
            denom = cs_sub(num9, x);
            num16 = (double)abs_mx / (double)denom;
            num16 = 1.0 - num16;
            num16 *= 2.3;
            num16 *= num16;
            num16 *= num16;
            if (num14 < num15) {
                if (n == cs_add(i, 1))
                    w->liquid[id].amount = (uint8_t)127;
                else if (n > cs_add(i, 1))
                    w->liquid[id].amount = (uint8_t)255;
                lava_false(w, id);
                set_active(w, id, 0);
            } else if (n < i
                       && num12 < num15 + (double)cs_mul(abs_ni, 3) * num16) {
                if (w->tile_type[id] == (uint16_t)TR_OASIS_TILE_SAND)
                    set_active(w, id, 0);
            } else if (n >= i && num12 < num15 + (double)abs_ni * num16
                       && (int32_t)w->wall_type[id] == 0) {
                int solid;
                int solid_top;

                if (tile_active(w, id)) {
                    rc = solid_at(sim, (int32_t)w->tile_type[id], &solid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (solid) {
                        rc = solid_top_at(sim, (int32_t)w->tile_type[id],
                                          &solid_top);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!solid_top) {
                            slope_zero(w, id);
                            half_brick_false(w, id);
                            continue;
                        }
                    }
                }
                set_active(w, id, 1);
                w->tile_type[id] = (uint16_t)TR_OASIS_TILE_SAND;
                slope_zero(w, id);
                half_brick_false(w, id);
            }
        }
    }

    /* WorldGen.cs 6032-6095. Second fill is unclamped. */
    num17 = TR_OASIS_BRIDGE_SCAN;
    num8 = cs_sub(x, cs_mul(num2, 2));
    num9 = cs_add(x, cs_mul(num2, 2));
    num11 = cs_add(i, cs_mul(oasis_height, 2));
    for (num18 = num8; num18 < num9; num18 = cs_add(num18, 1)) {
        int32_t num19;

        for (num19 = num11; num19 >= i; num19 = cs_sub(num19, 1)) {
            int32_t abs_x;
            int32_t abs_y;
            double num20;
            double num21;
            double num22;
            double num23;

            rc = tile_id_at(sim, num18, num19, &id);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(num18, x), &abs_x);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(num19, i), &abs_y);
            if (rc != TR_WG_OK)
                return rc;
            num20 = (double)abs_x * 0.7;
            num21 = (double)abs_y * 1.35;
            num22 = sqrt(num20 * num20 + num21 * num21);
            num23 = (double)num7 * 0.5700000000000001;
            if (num22 > num23) {
                int flag;

                flag = 0;
                if (!tile_active(w, id) && (int32_t)w->wall_type[id] == 0) {
                    int32_t num24;
                    int32_t num25;
                    int32_t num26;
                    int32_t num27;
                    int32_t scan_hi;
                    int32_t scan_lo;

                    num24 = -1;
                    num25 = -1;
                    scan_hi = cs_add(num18, num17);
                    for (num26 = num18;; num26 = cs_add(num26, 1)) {
                        size_t floor_id;
                        size_t cell_id;
                        int floor_solid;
                        int cell_solid;

                        if (num26 > scan_hi)
                            break;
                        rc = tile_id_at(sim, num26, cs_add(num19, 1),
                                        &floor_id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tile_active(w, floor_id))
                            break;
                        rc = solid_at(sim, (int32_t)w->tile_type[floor_id],
                                      &floor_solid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!floor_solid)
                            break;
                        rc = tile_id_at(sim, num26, num19, &cell_id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if ((int32_t)w->wall_type[cell_id] > 0)
                            break;
                        if (tile_active(w, cell_id)) {
                            rc = solid_at(sim, (int32_t)w->tile_type[cell_id],
                                          &cell_solid);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (cell_solid) {
                                if (w->tile_type[cell_id]
                                    == (uint16_t)TR_OASIS_TILE_SAND)
                                    flag = 1;
                                num25 = num26;
                                break;
                            }
                            break;
                        }
                    }

                    num27 = num18;
                    scan_lo = cs_sub(num18, num17);
                    while (num27 >= scan_lo) {
                        size_t floor_id;
                        size_t cell_id;
                        int floor_solid;
                        int cell_solid;

                        rc = tile_id_at(sim, num27, cs_add(num19, 1),
                                        &floor_id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tile_active(w, floor_id))
                            break;
                        rc = solid_at(sim, (int32_t)w->tile_type[floor_id],
                                      &floor_solid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!floor_solid)
                            break;
                        rc = tile_id_at(sim, num27, num19, &cell_id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if ((int32_t)w->wall_type[cell_id] > 0)
                            break;
                        if (tile_active(w, cell_id)) {
                            rc = solid_at(sim, (int32_t)w->tile_type[cell_id],
                                          &cell_solid);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (cell_solid) {
                                if (w->tile_type[cell_id]
                                    == (uint16_t)TR_OASIS_TILE_SAND)
                                    flag = 1;
                                num24 = num27;
                                break;
                            }
                            break;
                        }
                        num27 = cs_sub(num27, 1);
                    }

                    /* WorldGen.cs 6076: flag is forced true after the scans. */
                    flag = 1;
                    if (num24 > -1 && num25 > -1 && flag) {
                        int32_t num28;
                        int32_t num29;

                        num28 = 0;
                        for (num29 = cs_add(num24, 1); num29 < num25;
                             num29 = cs_add(num29, 1)) {
                            size_t span_id;
                            int32_t roll;

                            if (cs_sub(num25, num24) > 5) {
                                rc = next_max_or_throw(&sim->gen_rand, 5,
                                                       SITE_P52_BRIDGE, &roll);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (roll == 0) {
                                    rc = next_range_or_throw(&sim->gen_rand, 5,
                                                             10,
                                                             SITE_P52_BRIDGE_H,
                                                             &num28);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                }
                            }
                            rc = tile_id_at(sim, num29, num19, &span_id);
                            if (rc != TR_WG_OK)
                                return rc;
                            set_active(w, span_id, 1);
                            w->tile_type[span_id] = (uint16_t)TR_OASIS_TILE_SAND;
                            if (num28 > 0) {
                                size_t up_id;

                                num28 = cs_sub(num28, 1);
                                rc = tile_id_at(sim, num29, cs_sub(num19, 1),
                                                &up_id);
                                if (rc != TR_WG_OK)
                                    return rc;
                                set_active(w, up_id, 1);
                                w->tile_type[up_id] =
                                    (uint16_t)TR_OASIS_TILE_SAND;
                            }
                        }
                    }
                }
            }
        }
    }

    /* WorldGen.cs 6097-6101. */
    if (sim->num_oasis < TR_OASIS_MAX) {
        if (sim->num_oasis < 0)
            return TR_WG_ERR_RANGE;
        workspace->position_x[sim->num_oasis] = x;
        workspace->position_y[sim->num_oasis] = i;
        workspace->width[sim->num_oasis] = num2;
        sim->num_oasis = cs_add(sim->num_oasis, 1);
    }
    *placed = 1;
    return TR_WG_OK;
}
