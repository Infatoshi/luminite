#include "terraria/worldgen_temple.h"

#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"
#include "terraria/wall_frame.h"

enum {
    SITE_TMPL_ROOMS = 4700,
    SITE_TMPL_DIR = 4701,
    SITE_TMPL_NUM9 = 4702,
    SITE_TMPL_W = 4703,
    SITE_TMPL_H = 4704,
    SITE_TMPL_LAST_W = 4705,
    SITE_TMPL_LAST_H = 4706,
    SITE_TMPL_LAST_Y = 4707,
    SITE_TMPL_TURN_Y = 4708,
    SITE_TMPL_TURN_X = 4709,
    SITE_TMPL_AHEAD_X = 4710,
    SITE_TMPL_AHEAD_Y = 4711,
    SITE_TMPL_BUMP = 4712,
    SITE_TMPL_HOLLOW_L = 4713,
    SITE_TMPL_HOLLOW_R = 4714,
    SITE_TMPL_HOLLOW_T = 4715,
    SITE_TMPL_HOLLOW_B = 4716,
    SITE_TMPL_WIGGLE = 4717,
    SITE_TMPL_WIGGLE_D = 4718,
    SITE_TMPL_PATH_X = 4719,
    SITE_TMPL_PATH_Y = 4720,
    SITE_TMPL_LAST_PX = 4721,
    SITE_TMPL_LAST_PY = 4722,
    SITE_TMPL_LINK_CHANCE = 4723,
    SITE_TMPL_LINK_X = 4724,
    SITE_TMPL_LINK_Y = 4725,
    SITE_TMPL_MID_X = 4726,
    SITE_TMPL_MID_Y = 4727,
    SITE_TMPL_ENTRY_H = 4728,
    SITE_TMPL_ENTRY_LEN = 4729,
    SITE_TMPL_DOOR_VAR = 4730,
    SITE_TMPL_ALTAR_X = 4731,
    SITE_TMPL_ALTAR_Y = 4732,
    SITE_TMPL_ALTAR_FX = 4733,
    SITE_TMPL_ALTAR_FY = 4734,
    SITE_TMPL_SPIKE_N = 4735,
    SITE_TMPL_SPIKE_ROOM = 4736,
    SITE_TMPL_SPIKE_X = 4737,
    SITE_TMPL_SPIKE_Y = 4738,
    SITE_TMPL_SPIKE_AXIS = 4739,
    SITE_TMPL_SPIKE_DIR = 4740,
    SITE_TMPL_SPIKE_PHASE = 4741,
    SITE_TMPL_SPIKE_RAD = 4742,
    SITE_TMPL_PATH_LEN = 4743,
    SITE_TMPL_PATH_RAD = 4744,
    SITE_TMPL_SITE_Y = 4745,
    SITE_TMPL_SITE_D = 4746,
    SITE_TF_FRAME_NUMBER = 5720
};

typedef struct {
    int reframe_count;
    int merge_up;
    int merge_down;
    int merge_left;
    int merge_right;
} tr_temple_frame_ctx_t;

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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_ok(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      size_t *id)
{
    if (!in_array(sim->world, x, y))
        return TR_WG_ERR_RANGE;
    if (x >= max_x(sim) || y >= max_y(sim))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(sim->world, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int actuated_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATED) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && !actuated_at(w, id);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static void clear_block_paint(tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(w, id, c);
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

static int rect_intersects(tr_rect_i32_t a, tr_rect_i32_t b)
{
    int32_t a_r;
    int32_t a_b;
    int32_t b_r;
    int32_t b_b;

    a_r = cs_add(a.x, a.width);
    a_b = cs_add(a.y, a.height);
    b_r = cs_add(b.x, b.width);
    b_b = cs_add(b.y, b.height);
    return b.x < a_r && a.x < b_r && b.y < a_b && a.y < b_b;
}

static int write_brick(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = tile_id_ok(sim, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(sim->world, id, 1);
    sim->world->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_BRICK;
    sim->world->liquid[id].amount = 0;
    set_slope(sim->world, id, 0);
    set_half(sim->world, id, 0);
    return TR_WG_OK;
}

static int hollow_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = tile_id_ok(sim, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(sim->world, id, 0);
    sim->world->wall_type[id] = (uint16_t)TR_WALL_LIHZAHRD;
    return TR_WG_OK;
}

/* WorldGen.cs 21004 templeCleaner. */
int tr_worldgen_temple_cleaner(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    size_t nid;
    int32_t num = 0;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = tile_id_ok(sim, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, cs_add(x, 1), y, &nid);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, nid) && w->tile_type[nid] == (uint16_t)TR_TILE_LIHZAHRD_BRICK)
        num = cs_add(num, 1);
    rc = tile_id_ok(sim, cs_sub(x, 1), y, &nid);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, nid) && w->tile_type[nid] == (uint16_t)TR_TILE_LIHZAHRD_BRICK)
        num = cs_add(num, 1);
    rc = tile_id_ok(sim, x, cs_add(y, 1), &nid);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, nid) && w->tile_type[nid] == (uint16_t)TR_TILE_LIHZAHRD_BRICK)
        num = cs_add(num, 1);
    rc = tile_id_ok(sim, x, cs_sub(y, 1), &nid);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, nid) && w->tile_type[nid] == (uint16_t)TR_TILE_LIHZAHRD_BRICK)
        num = cs_add(num, 1);
    if (active_at(w, id) && w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_BRICK) {
        if (num <= 1) {
            set_active(w, id, 0);
            w->wall_type[id] = (uint16_t)TR_WALL_LIHZAHRD;
        }
    } else if (!active_at(w, id) && num == 3) {
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_BRICK;
        w->liquid[id].amount = 0;
        set_slope(w, id, 0);
        set_half(w, id, 0);
    }
    return TR_WG_OK;
}

/* WorldGen.cs 21034 templePather. */
int tr_worldgen_temple_pather(tr_worldgen_sim_t *sim, tr_vec2d_t temple_path,
                              int32_t dest_x, int32_t dest_y,
                              tr_vec2d_t *out_path)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out_path == NULL)
        return TR_WG_ERR_INVAL;
    rc = conv_i32(temple_path.x, &num);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(temple_path.y, &num2);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 5, 20, SITE_TMPL_PATH_LEN, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 2, 5, SITE_TMPL_PATH_RAD, &num4);
    if (rc != TR_WG_OK)
        return rc;
    while (num3 > 0 && (num != dest_x || num2 != dest_y)) {
        int32_t i;
        int32_t j;

        num3 = cs_sub(num3, 1);
        if (num > dest_x)
            num = cs_sub(num, 1);
        if (num < dest_x)
            num = cs_add(num, 1);
        if (num2 > dest_y)
            num2 = cs_sub(num2, 1);
        if (num2 < dest_y)
            num2 = cs_add(num2, 1);
        for (i = cs_sub(num, num4); i < cs_add(num, num4); i = cs_add(i, 1)) {
            for (j = cs_sub(num2, num4); j < cs_add(num2, num4);
                 j = cs_add(j, 1)) {
                rc = hollow_wall(sim, i, j);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    out_path->x = (double)num;
    out_path->y = (double)num2;
    return TR_WG_OK;
}

/* WorldGen.cs 21065 outerTempled. Non-short-circuit & on active and type. */
int tr_worldgen_outer_templed(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t i;
    int32_t j;
    int rc;
    int act;
    int is_brick;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = tile_id_ok(sim, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    act = active_at(w, id);
    is_brick = w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_BRICK;
    if ((act & is_brick) || w->wall_type[id] == (uint16_t)TR_WALL_LIHZAHRD)
        return TR_WG_OK;
    num = 6;
    for (i = cs_sub(x, num); i <= cs_add(x, num); i = cs_add(i, 1)) {
        for (j = cs_sub(y, num); j <= cs_add(y, num); j = cs_add(j, 1)) {
            size_t nid;

            rc = tile_id_ok(sim, i, j, &nid);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, nid)
                && w->wall_type[nid] == (uint16_t)TR_WALL_LIHZAHRD) {
                rc = write_brick(sim, x, y);
                return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int temple_place_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t style)
{
    tr_world_t *w;
    size_t up;
    size_t here;
    size_t down;
    size_t above;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t draw;
    int solid;
    int rc;

    /* INTEGRATE: replace with tr_worldgen_place_tile type 10 / PlaceDoor.
     * WorldGen.cs 19794 and 43277. */
    w = sim->world;
    num = style / 36;
    num2 = style % 36;
    num3 = cs_mul(54, num);
    num4 = cs_mul(54, num2);
    rc = tile_id_ok(sim, i, cs_sub(j, 2), &above);
    if (rc != TR_WG_OK)
        return rc;
    solid = tr_worldgen_solid_tile(sim, i, cs_add(j, 2), 0);
    if (solid < 0)
        return solid;
    if (!(nactive_at(w, above)
          && tr_worldgen_tbl_solid((int32_t)w->tile_type[above]) && solid))
        return 0;
    rc = tile_id_ok(sim, i, cs_sub(j, 1), &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, j, &here);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, cs_add(j, 1), &down);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, up, 1);
    w->tile_type[up] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[up].frame_y = tr_i32_to_i16(num4);
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_TMPL_DOOR_VAR, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[up].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    set_active(w, here, 1);
    w->tile_type[here] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[here].frame_y = tr_i32_to_i16(cs_add(num4, 18));
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_TMPL_DOOR_VAR, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[here].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    set_active(w, down, 1);
    w->tile_type[down] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[down].frame_y = tr_i32_to_i16(cs_add(num4, 36));
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_TMPL_DOOR_VAR, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[down].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    return 1;
}

static int temple_tile_frame(tr_worldgen_sim_t *sim, tr_temple_frame_ctx_t *ctx,
                             int32_t i, int32_t j, int reset_frame);

static int temple_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame)
{
    tr_temple_frame_ctx_t ctx;
    int rc;

    memset(&ctx, 0, sizeof(ctx));
    rc = temple_tile_frame(sim, &ctx, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, cs_sub(i, 1), j, 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, i, cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, i, cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = temple_tile_frame(sim, &ctx, cs_add(i, 1), j, 0);
    if (rc < 0)
        return rc;
    return temple_tile_frame(sim, &ctx, cs_add(i, 1), cs_add(j, 1), 0);
}

/* INTEGRATE: TileID.Sets.ResetsHalfBrickPlacementAttempt default true,
 * listed grass ids false. Type 10 and 237 are true. WorldGen.cs 42988. */
static void temple_reset_half_brick_placement(tr_world_t *w, size_t id)
{
    if (active_at(w, id)
        && tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return;
    set_half(w, id, 0);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = 0;
}

static int temple_place_tile_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int32_t style)
{
    tr_world_t *w;
    size_t id;
    size_t t;
    int solid_num;
    int rc;
    int placed;

    /* INTEGRATE: replace with tr_worldgen_place_tile type 10. WorldGen.cs:43257. */
    w = sim->world;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return 0;
    rc = tile_id_ok(sim, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->gen && active_at(w, id) && w->tile_type[id] == 488u)
        return 0;
    solid_num = tr_worldgen_tile_solid(sim, TR_TILE_CLOSED_DOOR);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(TR_TILE_CLOSED_DOOR);
    if (!( !active_at(w, id) || !solid_num))
        return 0;
    temple_reset_half_brick_placement(w, id);
    rc = tile_id_ok(sim, i, cs_sub(j, 1), &t);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, t)) {
        rc = tile_id_ok(sim, i, cs_sub(j, 2), &t);
        if (rc != TR_WG_OK)
            return rc;
        if (!active_at(w, t)) {
            rc = tile_id_ok(sim, i, cs_sub(j, 3), &t);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, t)
                && tr_worldgen_tbl_solid((int32_t)w->tile_type[t])) {
                placed = temple_place_door(sim, i, cs_sub(j, 1), style);
                if (placed < 0)
                    return placed;
                rc = temple_square_tile_frame(sim, i, j, 1);
                if (rc < 0)
                    return rc;
                goto placed_end;
            }
        }
    }
    rc = tile_id_ok(sim, i, cs_add(j, 1), &t);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, t))
        return 0;
    rc = tile_id_ok(sim, i, cs_add(j, 2), &t);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, t))
        return 0;
    rc = tile_id_ok(sim, i, cs_add(j, 3), &t);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, t) || !tr_worldgen_tbl_solid((int32_t)w->tile_type[t]))
        return 0;
    placed = temple_place_door(sim, i, cs_add(j, 1), style);
    if (placed < 0)
        return placed;
    rc = temple_square_tile_frame(sim, i, j, 1);
    if (rc < 0)
        return rc;
placed_end:
    if (active_at(w, id)) {
        rc = temple_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        return 1;
    }
    return 0;
}

static int temple_place_3x2_237(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t num;
    int flag2 = 1;
    int st;
    int rc;

    /* INTEGRATE: replace with tr_worldgen_place_3x2 type 237.
     * WorldGen.cs 37033 default SolidTile2 branch. */
    w = sim->world;
    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5 || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    num = cs_sub(y, 1);
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = num; j < cs_add(y, 1); j = cs_add(j, 1)) {
            size_t id;

            rc = tile_id_ok(sim, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag2 = 0;
        }
        st = tr_worldgen_solid_tile2(sim, i, cs_add(y, 1));
        if (st < 0)
            return st;
        if (!st)
            flag2 = 0;
    }
    if (!flag2)
        return TR_WG_OK;
    {
        size_t id;

        rc = tile_id_ok(sim, cs_sub(x, 1), cs_sub(y, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 0;
        rc = tile_id_ok(sim, x, cs_sub(y, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 18;
        w->state[id].frame_y = 0;
        rc = tile_id_ok(sim, cs_add(x, 1), cs_sub(y, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 36;
        w->state[id].frame_y = 0;
        rc = tile_id_ok(sim, cs_sub(x, 1), y, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 18;
        rc = tile_id_ok(sim, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 18;
        w->state[id].frame_y = 18;
        rc = tile_id_ok(sim, cs_add(x, 1), y, &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
        w->state[id].frame_x = 36;
        w->state[id].frame_y = 18;
    }
    return TR_WG_OK;
}

static int temple_place_tile_237(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int solid_num;
    int rc;

    /* INTEGRATE: replace with tr_worldgen_place_tile type 237. WorldGen.cs:43291. */
    w = sim->world;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return 0;
    rc = tile_id_ok(sim, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->gen && active_at(w, id) && w->tile_type[id] == 488u)
        return 0;
    solid_num = tr_worldgen_tile_solid(sim, TR_TILE_LIHZAHRD_ALTAR);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(TR_TILE_LIHZAHRD_ALTAR);
    if (!( !active_at(w, id) || !solid_num))
        return 0;
    temple_reset_half_brick_placement(w, id);
    rc = temple_place_3x2_237(sim, i, j);
    if (rc < 0)
        return rc;
    if (active_at(w, id)) {
        rc = temple_square_tile_frame(sim, i, j, 1);
        if (rc < 0)
            return rc;
        return 1;
    }
    return 0;
}

static int temple_check_door_closed(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t frame_y;
    int32_t num;
    int32_t type;
    int flag = 0;
    int solid;
    int rc;
    size_t t0;
    size_t t1;
    size_t t2;
    size_t t3;
    size_t t4;

    /* INTEGRATE: replace with TileFrame case 10 CheckDoorClosed.
     * WorldGen.cs 64754. */
    w = sim->world;
    rc = tile_id_ok(sim, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->destroy_object)
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    frame_y = (int32_t)w->state[id].frame_y;
    num = cs_sub(j, (frame_y % 54) / 18);
    rc = tile_id_ok(sim, i, cs_sub(num, 1), &t0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, num, &t1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, cs_add(num, 1), &t2);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, cs_add(num, 2), &t3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_ok(sim, i, cs_add(num, 3), &t4);
    if (rc != TR_WG_OK)
        return rc;
    solid = tr_worldgen_solid_tile(sim, i, cs_sub(num, 1), 0);
    if (solid < 0)
        return solid;
    if (!solid)
        flag = 1;
    solid = tr_worldgen_solid_tile(sim, i, cs_add(num, 3), 0);
    if (solid < 0)
        return solid;
    if (!solid)
        flag = 1;
    if (!active_at(w, t1) || (int32_t)w->tile_type[t1] != type)
        flag = 1;
    if (!active_at(w, t2) || (int32_t)w->tile_type[t2] != type)
        flag = 1;
    if (!active_at(w, t3) || (int32_t)w->tile_type[t3] != type)
        flag = 1;
    if (flag)
        return TR_WG_ERR_UNIMPLEMENTED;
    (void)t0;
    (void)t4;
    return TR_WG_OK;
}

static int temple_check_3x2_237(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int flag = 0;
    int st;
    int rc;

    /* INTEGRATE: replace with TileFrame case 237 Check3x2. WorldGen.cs 34331. */
    w = sim->world;
    if (sim->destroy_object)
        return TR_WG_OK;
    rc = tile_id_ok(sim, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    num4 = (int32_t)w->state[id].frame_y % 36;
    num = cs_sub(j, num4 / 18);
    num5 = (int32_t)w->state[id].frame_x / 18;
    num6 = 0;
    while (num5 > 2) {
        num5 = cs_sub(num5, 3);
        num6 = cs_add(num6, 1);
    }
    num5 = cs_sub(i, num5);
    num7 = cs_mul(num6, 54);
    num8 = cs_add(num, 2);
    for (k = num5; k < cs_add(num5, 3); k = cs_add(k, 1)) {
        for (l = num; l < num8; l = cs_add(l, 1)) {
            size_t tid;
            int32_t want_x;
            int32_t want_y;

            rc = tile_id_ok(sim, k, l, &tid);
            if (rc != TR_WG_OK)
                return rc;
            want_x = cs_add(cs_mul(cs_sub(k, num5), 18), num7);
            want_y = cs_add(cs_mul(cs_sub(l, num), 18),
                            cs_mul((int32_t)w->state[id].frame_y / 36, 36));
            if (!active_at(w, tid)
                || w->tile_type[tid] != (uint16_t)TR_TILE_LIHZAHRD_ALTAR
                || (int32_t)w->state[tid].frame_x != want_x
                || (int32_t)w->state[tid].frame_y != want_y)
                flag = 1;
        }
        st = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
        if (st < 0)
            return st;
        if (!st)
            flag = 1;
    }
    if (flag)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static void var3(int32_t n, int32_t *rx, int32_t *ry, int32_t x0, int32_t y0,
                 int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (n == 0) {
        *rx = x0;
        *ry = y0;
    } else if (n == 1) {
        *rx = x1;
        *ry = y1;
    } else {
        *rx = x2;
        *ry = y2;
    }
}

static int is_mud(int32_t type)
{
    return type == 59;
}

static int is_grass_special(int32_t type)
{
    return type == 70 || type == 60 || type == 661 || type == 662;
}

static int is_platform(int32_t type)
{
    switch (type) {
    case 19:
    case 427:
    case 435:
    case 436:
    case 437:
    case 438:
    case 439:
        return 1;
    default:
        return 0;
    }
}

static void merge_lookfor(int32_t my_type, int32_t lookfor, int32_t *v)
{
    if (*v == lookfor)
        *v = my_type;
}

static void merge_eight_val(int32_t my_type, int32_t lookfor, int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor(my_type, lookfor, up);
    merge_lookfor(my_type, lookfor, down);
    merge_lookfor(my_type, lookfor, left);
    merge_lookfor(my_type, lookfor, right);
    merge_lookfor(my_type, lookfor, up_left);
    merge_lookfor(my_type, lookfor, up_right);
    merge_lookfor(my_type, lookfor, down_left);
    merge_lookfor(my_type, lookfor, down_right);
}

static void merge_lookfor_brick(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_worldgen_tbl_brick(*v))
        *v = my_type;
}

static void merge_eight_brick(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_lookfor_brick(my_type, up);
    merge_lookfor_brick(my_type, down);
    merge_lookfor_brick(my_type, left);
    merge_lookfor_brick(my_type, right);
    merge_lookfor_brick(my_type, up_left);
    merge_lookfor_brick(my_type, up_right);
    merge_lookfor_brick(my_type, down_left);
    merge_lookfor_brick(my_type, down_right);
}

static void merge_lookfor_mud_neg2(int32_t *v)
{
    if (*v > -1 && is_mud(*v))
        *v = -2;
}

static void merge_eight_mud_neg2(int32_t *up, int32_t *down, int32_t *left,
                                 int32_t *right, int32_t *up_left,
                                 int32_t *up_right, int32_t *down_left,
                                 int32_t *down_right)
{
    merge_lookfor_mud_neg2(up);
    merge_lookfor_mud_neg2(down);
    merge_lookfor_mud_neg2(left);
    merge_lookfor_mud_neg2(right);
    merge_lookfor_mud_neg2(up_left);
    merge_lookfor_mud_neg2(up_right);
    merge_lookfor_mud_neg2(down_left);
    merge_lookfor_mud_neg2(down_right);
}

static void merge_lookfor_tile_merge(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_merges(my_type, *v))
        *v = my_type;
}

static void merge_eight_tile_merge(int32_t my_type, int32_t *up, int32_t *down,
                                   int32_t *left, int32_t *right,
                                   int32_t *up_left, int32_t *up_right,
                                   int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_tile_merge(my_type, up);
    merge_lookfor_tile_merge(my_type, down);
    merge_lookfor_tile_merge(my_type, left);
    merge_lookfor_tile_merge(my_type, right);
    merge_lookfor_tile_merge(my_type, up_left);
    merge_lookfor_tile_merge(my_type, up_right);
    merge_lookfor_tile_merge(my_type, down_left);
    merge_lookfor_tile_merge(my_type, down_right);
}

static void merge_weird_nonsolid(const tr_worldgen_sim_t *sim, int32_t my_type,
                                 int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tr_worldgen_tile_solid(sim, *v);
    if (solid < 0) {
        if (sim->tile_solid == NULL)
            solid = tr_worldgen_tbl_solid(*v);
        else
            return;
    }
    if (!solid)
        *v = -1;
}

static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my_type,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(sim, my_type, up);
    merge_weird_nonsolid(sim, my_type, down);
    merge_weird_nonsolid(sim, my_type, left);
    merge_weird_nonsolid(sim, my_type, right);
    merge_weird_nonsolid(sim, my_type, up_left);
    merge_weird_nonsolid(sim, my_type, up_right);
    merge_weird_nonsolid(sim, my_type, down_left);
    merge_weird_nonsolid(sim, my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static void dirt_merge_frames(tr_temple_frame_ctx_t *ctx, int32_t num, int32_t n,
                              int32_t up, int32_t down, int32_t left,
                              int32_t right, int32_t up_left, int32_t up_right,
                              int32_t down_left, int32_t down_right,
                              int32_t *rx, int32_t *ry)
{
    if (up != -1 && down != -1 && left != -1 && right != -1) {
        if (up == -2 && down == num && left == num && right == num) {
            var3(n, rx, ry, 144, 108, 162, 108, 180, 108);
            ctx->merge_up = 1;
        } else if (up == num && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 90, 162, 90, 180, 90);
            ctx->merge_down = 1;
        } else if (up == num && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 162, 126, 162, 144, 162, 162);
            ctx->merge_left = 1;
        } else if (up == num && down == num && left == num && right == -2) {
            var3(n, rx, ry, 144, 126, 144, 144, 144, 162);
            ctx->merge_right = 1;
        } else if (up == -2 && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
            ctx->merge_up = 1;
            ctx->merge_left = 1;
        } else if (up == -2 && down == num && left == num && right == -2) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
            ctx->merge_up = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
            ctx->merge_down = 1;
            ctx->merge_left = 1;
        } else if (up == num && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
            ctx->merge_down = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 180, 126, 180, 144, 180, 162);
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 180, 162, 180, 180, 180);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
        } else if (up == -2 && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 90, 198, 108, 198, 126);
            ctx->merge_up = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 144, 198, 162, 198, 180);
            ctx->merge_down = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 216, 144, 216, 162, 216, 180);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 216, 90, 216, 108, 216, 126);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_left = 1;
        } else if (up == -2 && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == num && left == num && right == num) {
            if (up_left == -2)
                var3(n, rx, ry, 18, 108, 18, 144, 18, 180);
            if (up_right == -2)
                var3(n, rx, ry, 0, 108, 0, 144, 0, 180);
            if (down_left == -2)
                var3(n, rx, ry, 18, 90, 18, 126, 18, 162);
            if (down_right == -2)
                var3(n, rx, ry, 0, 90, 0, 126, 0, 162);
        }
        return;
    }
    if (up == -1 && down == -2 && left == num && right == num) {
        var3(n, rx, ry, 234, 0, 252, 0, 270, 0);
        ctx->merge_down = 1;
    } else if (up == -2 && down == -1 && left == num && right == num) {
        var3(n, rx, ry, 234, 18, 252, 18, 270, 18);
        ctx->merge_up = 1;
    } else if (up == num && down == num && left == -1 && right == -2) {
        var3(n, rx, ry, 234, 36, 252, 36, 270, 36);
        ctx->merge_right = 1;
    } else if (up == num && down == num && left == -2 && right == -1) {
        var3(n, rx, ry, 234, 54, 252, 54, 270, 54);
        ctx->merge_left = 1;
    }
    if (up != -1 && down != -1 && left == -1 && right == num) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
            ctx->merge_up = 1;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
            ctx->merge_down = 1;
        }
    } else if (up != -1 && down != -1 && left == num && right == -1) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
            ctx->merge_up = 1;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
            ctx->merge_down = 1;
        }
    } else if (up == -1 && down == num && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
            ctx->merge_left = 1;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
            ctx->merge_right = 1;
        }
    } else if (up == num && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
            ctx->merge_left = 1;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
            ctx->merge_right = 1;
        }
    } else if (up != -1 && down != -1 && left == -1 && right == -1) {
        if (up == -2 && down == -2) {
            var3(n, rx, ry, 108, 216, 108, 234, 108, 252);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
        } else if (up == -2) {
            var3(n, rx, ry, 126, 144, 126, 162, 126, 180);
            ctx->merge_up = 1;
        } else if (down == -2) {
            var3(n, rx, ry, 126, 90, 126, 108, 126, 126);
            ctx->merge_down = 1;
        }
    } else if (up == -1 && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == -2) {
            var3(n, rx, ry, 162, 198, 180, 198, 198, 198);
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (left == -2) {
            var3(n, rx, ry, 0, 252, 18, 252, 36, 252);
            ctx->merge_left = 1;
        } else if (right == -2) {
            var3(n, rx, ry, 54, 252, 72, 252, 90, 252);
            ctx->merge_right = 1;
        }
    } else if (up == -2 && down == -1 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 144, 108, 162, 108, 180);
        ctx->merge_up = 1;
    } else if (up == -1 && down == -2 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 90, 108, 108, 108, 126);
        ctx->merge_down = 1;
    } else if (up == -1 && down == -1 && left == -2 && right == -1) {
        var3(n, rx, ry, 0, 234, 18, 234, 36, 234);
        ctx->merge_left = 1;
    } else if (up == -1 && down == -1 && left == -1 && right == -2) {
        var3(n, rx, ry, 54, 234, 72, 234, 90, 234);
        ctx->merge_right = 1;
    }
}

static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                           int32_t left, int32_t right, int32_t up_left,
                           int32_t up_right, int32_t down_left,
                           int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num)
            var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
        else if (down_left != num && down_right != num)
            var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
        else if (up_left != num && down_left != num)
            var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
        else if (up_right != num && down_right != num)
            var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
        else
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    } else if (up != num && down == num && left == num && right == num) {
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    } else if (up == num && down != num && left == num && right == num) {
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    } else if (up == num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    } else if (up == num && down == num && left == num && right != num) {
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    } else if (up != num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    } else if (up != num && down == num && left == num && right != num) {
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    } else if (up == num && down != num && left != num && right == num) {
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    } else if (up == num && down != num && left == num && right != num) {
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    } else if (up == num && down == num && left != num && right != num) {
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    } else if (up != num && down != num && left == num && right == num) {
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    } else if (up != num && down == num && left != num && right != num) {
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    } else if (up == num && down != num && left != num && right != num) {
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    } else if (up != num && down != num && left != num && right == num) {
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    } else if (up != num && down != num && left == num && right != num) {
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    } else if (up != num && down != num && left != num && right != num) {
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
    }
}

static int neighbor_type(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id)) {
        *out = -1;
        return TR_WG_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = 1;
    *out = type;
    return TR_WG_OK;
}

static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return slope_at(w, tr_tile_id(w, x, y));
}

static int half_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return half_at(w, tr_tile_id(w, x, y));
}

static int invis_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return (w->visibility[tr_tile_id(w, x, y)] & TR_VIS_TILE_INVISIBLE) != 0;
}

static int maybe_reframe(tr_worldgen_sim_t *sim, tr_temple_frame_ctx_t *ctx,
                         int32_t i, int32_t j, int16_t old_x, int16_t old_y,
                         int16_t new_x, int16_t new_y)
{
    int rc;
    int mu;
    int md;
    int ml;
    int mr;

    if (!((new_x != old_x && new_y != old_y && old_x >= 0 && old_y >= 0)))
        return TR_WG_OK;
    ctx->reframe_count++;
    if (ctx->reframe_count < 25) {
        mu = ctx->merge_up;
        md = ctx->merge_down;
        ml = ctx->merge_left;
        mr = ctx->merge_right;
        rc = temple_tile_frame(sim, ctx, cs_sub(i, 1), j, 0);
        if (rc < 0)
            return rc;
        rc = temple_tile_frame(sim, ctx, cs_add(i, 1), j, 0);
        if (rc < 0)
            return rc;
        rc = temple_tile_frame(sim, ctx, i, cs_sub(j, 1), 0);
        if (rc < 0)
            return rc;
        rc = temple_tile_frame(sim, ctx, i, cs_add(j, 1), 0);
        if (rc < 0)
            return rc;
        ctx->merge_up = mu;
        ctx->merge_down = md;
        ctx->merge_left = ml;
        ctx->merge_right = mr;
    }
    ctx->reframe_count--;
    return TR_WG_OK;
}

static int frame_merge_tile(tr_worldgen_sim_t *sim, tr_temple_frame_ctx_t *ctx,
                            int32_t i, int32_t j, int reset_frame, int32_t num)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t up;
    int32_t down;
    int32_t left;
    int32_t right;
    int32_t up_left;
    int32_t up_right;
    int32_t down_left;
    int32_t down_right;
    int32_t sl;
    int32_t n;
    int32_t rx = -1;
    int32_t ry = -1;
    int16_t old_x;
    int16_t old_y;
    int flag = 0;
    int center_invis;
    int rc;

    /* INTEGRATE: add `|| type == 226` to is_supported_frame_center and the
     * case 225/226 TileMergeAttempt(-2, Mud) branch in worldgen_tile_core.c.
     * WorldGen.cs TileFrame generic merge plus 61785. */
    rc = tile_id_ok(sim, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;
    rc = neighbor_type(w, i, cs_sub(j, 1), &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i, cs_add(j, 1), &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_sub(j, 1), &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_sub(j, 1), &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_add(j, 1), &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_add(j, 1), &down_right);
    if (rc != TR_WG_OK)
        return rc;
    sl = slope_xy(w, cs_sub(i, 1), j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, cs_add(i, 1), j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, cs_sub(j, 1));
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, cs_add(j, 1));
    if (sl == 1 || sl == 2)
        down = -1;
    sl = slope_at(w, id);
    if (sl == 2) {
        up = -1;
        left = -1;
    }
    if (sl == 1) {
        up = -1;
        right = -1;
    }
    if (sl == 4) {
        down = -1;
        left = -1;
    }
    if (sl == 3) {
        down = -1;
        right = -1;
    }
    if ((sl == 1 || sl == 2) && down > -1 && !is_platform(down))
        down = num;
    if (up > -1 && (slope_xy(w, i, cs_sub(j, 1)) == 1
                    || slope_xy(w, i, cs_sub(j, 1)) == 2)
        && !is_platform(up))
        up = num;
    if ((sl == 3 || sl == 4) && up > -1 && !is_platform(up))
        up = num;
    if (down > -1 && (slope_xy(w, i, cs_add(j, 1)) == 3
                      || slope_xy(w, i, cs_add(j, 1)) == 4)
        && !is_platform(down))
        down = num;
    if (half_xy(w, i, cs_sub(j, 1)) && up > -1 && !is_platform(up))
        up = num;
    if (half_xy(w, cs_sub(i, 1), j) && left > -1) {
        if (half_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] != num)
            left = -1;
    }
    if (half_xy(w, cs_add(i, 1), j) && right > -1) {
        if (half_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] != num)
            right = -1;
    }
    if (half_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, cs_add(j, 1)))
        down = -1;
    if (tr_worldgen_tbl_brick(num)
        && num != 60 && num != 70 && num != 661 && num != 662 && num != 633)
        merge_eight_brick(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);
    if (num == TR_TILE_LIHZAHRD_BRICK)
        merge_eight_mud_neg2(&up, &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
    ctx->merge_up = 0;
    ctx->merge_down = 0;
    ctx->merge_left = 0;
    ctx->merge_right = 0;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_TF_FRAME_NUMBER);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }
    center_invis = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    if (up > -1 && invis_xy(w, i, cs_sub(j, 1)) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, cs_add(j, 1)) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, cs_sub(i, 1), j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, cs_add(i, 1), j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, cs_sub(i, 1), cs_sub(j, 1)) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, cs_add(i, 1), cs_sub(j, 1)) != center_invis)
        up_right = -1;
    if (down_left > -1 && invis_xy(w, cs_sub(i, 1), cs_add(j, 1)) != center_invis)
        down_left = -1;
    if (down_right > -1
        && invis_xy(w, cs_add(i, 1), cs_add(j, 1)) != center_invis)
        down_right = -1;
    if (is_grass_special(num)) {
        int32_t num32 = 59;

        flag = 1;
        merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                          &up_right, &down_left, &down_right);
        (void)num32;
        merge_eight_val(-2, 59, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
    }
    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    if (rx < 0 && ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        drop_non_num(num, &up);
        drop_non_num(num, &down);
        drop_non_num(num, &left);
        drop_non_num(num, &right);
        dirt_merge_frames(ctx, num, n, up, down, left, right, up_left, up_right,
                          down_left, down_right, &rx, &ry);
    }
    if (rx < 0 || ry < 0) {
        if (!flag) {
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        generic_frames(num, n, up, down, left, right, up_left, up_right,
                       down_left, down_right, &rx, &ry);
    }
    if (rx <= -1 || ry <= -1) {
        if (n <= 0) {
            rx = 18;
            ry = 18;
        } else if (n == 1) {
            rx = 36;
            ry = 18;
        }
        if (n >= 2) {
            rx = 54;
            ry = 18;
        }
    }
    if (rx < 0 || ry < 0) {
        rx = 18;
        ry = 18;
    }
    w->state[id].frame_x = (int16_t)rx;
    w->state[id].frame_y = (int16_t)ry;
    return maybe_reframe(sim, ctx, i, j, old_x, old_y, (int16_t)rx, (int16_t)ry);
}

static int temple_tile_frame(tr_worldgen_sim_t *sim, tr_temple_frame_ctx_t *ctx,
                             int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!(i > 5 && j > 5 && i < max_x(sim) - 5 && j < max_y(sim) - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        clear_block_paint(w, id);
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if (!active_at(w, id))
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(num))
        num = 1;
    if (num == TR_TILE_CLOSED_DOOR)
        return temple_check_door_closed(sim, i, j);
    if (num == TR_TILE_LIHZAHRD_ALTAR)
        return temple_check_3x2_237(sim, i, j);
    if (num == TR_TILE_LIHZAHRD_BRICK || num == TR_TILE_JUNGLE_GRASS_TEMPLE)
        return frame_merge_tile(sim, ctx, i, j, reset_frame, num);
    if (tr_worldgen_tbl_frame_important(num))
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return frame_merge_tile(sim, ctx, i, j, reset_frame, num);
    return rc;
}

/* WorldGen.cs 21087 makeTemple. */
int tr_worldgen_make_temple(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            tr_worldgen_temple_workspace_t *workspace)
{
    tr_world_t *w;
    double num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t i;
    int32_t k;
    int32_t scaled;
    int rc;
    tr_vec2d_t temple_path;
    tr_vec2d_t vector2d;
    int32_t num50;
    int32_t num51;
    int32_t num52;
    int32_t num53;
    int32_t num63;
    int32_t num64;
    int32_t num65;
    int32_t num66;
    int32_t num69;
    int32_t num70;
    int32_t num71;
    int32_t num88;
    double num99;
    int32_t num100;
    int flag3;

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
    memset(workspace, 0, sizeof(*workspace));
    num = (double)max_x(sim) / 4200.0;
    rc = conv_i32(num * 10.0, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    {
        int32_t scaled_hi;

        rc = conv_i32(num * 16.0, &scaled_hi);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, scaled, scaled_hi, SITE_TMPL_ROOMS,
                                 &num2);
        if (rc != TR_WG_OK)
            return rc;
    }
    /* WorldGen.cs 21092-21097: drunkWorldGen else if getGoodWorldGen, both *3. */
    if (sim->identity.drunk || sim->identity.for_the_worthy)
        num2 = cs_mul(num2, 3);
    if (num2 < 0 || num2 > TR_TEMPLE_ROOM_CAP)
        return TR_WG_ERR_OVERFLOW;
    num3 = 1;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_DIR, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    if (scaled == 0)
        num3 = -1;
    num4 = num3;
    num5 = x;
    num6 = y;
    num7 = x;
    num8 = y;
    rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_TMPL_NUM9, &num9);
    if (rc != TR_WG_OK)
        return rc;
    num10 = 0;
    for (i = 0; i < num2; i = cs_add(i, 1)) {
        int32_t num11;
        int32_t num12;
        int32_t num13;
        int32_t num14;
        int32_t num15;
        int32_t num16;
        int flag;
        tr_rect_i32_t rectangle;

        num10 = cs_add(num10, 1);
        num11 = num3;
        num12 = num7;
        num13 = num8;
        flag = 1;
        num14 = 0;
        num15 = 0;
        num16 = -10;
        rectangle.x = cs_sub(num12, num14 / 2);
        rectangle.y = cs_sub(num13, num15 / 2);
        rectangle.width = num14;
        rectangle.height = num15;
        while (flag) {
            int32_t j;

            num12 = num7;
            num13 = num8;
            rc = next_range_or_throw(&sim->gen_rand, 25, 50, SITE_TMPL_W, &num14);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 20, 35, SITE_TMPL_H, &num15);
            if (rc != TR_WG_OK)
                return rc;
            if (num15 > num14)
                num15 = num14;
            if (i == cs_sub(num2, 1)) {
                rc = next_range_or_throw(&sim->gen_rand, 55, 65, SITE_TMPL_LAST_W,
                                         &num14);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 45, 50, SITE_TMPL_LAST_H,
                                         &num15);
                if (rc != TR_WG_OK)
                    return rc;
                if (num15 > num14)
                    num15 = num14;
                rc = conv_i32((double)num14 * 1.6, &num14);
                if (rc != TR_WG_OK)
                    return rc;
                rc = conv_i32((double)num15 * 1.35, &num15);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 5, 10, SITE_TMPL_LAST_Y,
                                         &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num13 = cs_add(num13, scaled);
            }
            if (num10 > num9) {
                rc = next_range_or_throw(&sim->gen_rand, cs_add(num15, 1),
                                         cs_add(num15, 3), SITE_TMPL_TURN_Y,
                                         &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num13 = cs_add(num13, cs_add(scaled, num16));
                rc = next_range_or_throw(&sim->gen_rand, -5, 6, SITE_TMPL_TURN_X,
                                         &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num12 = cs_add(num12, scaled);
                num11 = cs_mul(num3, -1);
            } else {
                rc = next_range_or_throw(&sim->gen_rand, cs_add(num14, 1),
                                         cs_add(num14, 3), SITE_TMPL_AHEAD_X,
                                         &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num12 = cs_add(num12, cs_mul(cs_add(scaled, num16), num11));
                rc = next_range_or_throw(&sim->gen_rand, -5, 6, SITE_TMPL_AHEAD_Y,
                                         &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num13 = cs_add(num13, scaled);
            }
            flag = 0;
            rectangle.x = cs_sub(num12, num14 / 2);
            rectangle.y = cs_sub(num13, num15 / 2);
            rectangle.width = num14;
            rectangle.height = num15;
            for (j = 0; j < i; j = cs_add(j, 1)) {
                if (rect_intersects(rectangle, workspace->rooms[j]))
                    flag = 1;
                rc = next_max_or_throw(&sim->gen_rand, 100, SITE_TMPL_BUMP,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0)
                    num16 = cs_add(num16, 1);
            }
        }
        if (num10 > num9) {
            num9 = cs_add(num9, 1);
            num10 = 1;
        }
        workspace->rooms[i] = rectangle;
        num3 = num11;
        num7 = num12;
        num8 = num13;
    }

    for (k = 0; k < num2; k = cs_add(k, 1)) {
        int32_t l;

        for (l = 0; l < 2; l = cs_add(l, 1)) {
            int32_t m;

            for (m = 0; m < num2; m = cs_add(m, 1)) {
                int32_t n;

                for (n = 0; n < 2; n = cs_add(n, 1)) {
                    int32_t num17;
                    int32_t num18;
                    int32_t num19;
                    int32_t num20;
                    int32_t y2;
                    int32_t num21;

                    num17 = workspace->rooms[k].x;
                    if (l == 1)
                        num17 = cs_add(num17,
                                       cs_sub(workspace->rooms[k].width, 1));
                    num18 = workspace->rooms[k].y;
                    num19 = cs_add(num18, workspace->rooms[k].height);
                    num20 = workspace->rooms[m].x;
                    if (n == 1)
                        num20 = cs_add(num20,
                                       cs_sub(workspace->rooms[m].width, 1));
                    y2 = workspace->rooms[m].y;
                    num21 = cs_add(y2, workspace->rooms[m].height);
                    while (num17 != num20 || num18 != y2 || num19 != num21) {
                        int32_t num22;
                        int32_t num23;

                        if (num17 < num20)
                            num17 = cs_add(num17, 1);
                        if (num17 > num20)
                            num17 = cs_sub(num17, 1);
                        if (num18 < y2)
                            num18 = cs_add(num18, 1);
                        if (num18 > y2)
                            num18 = cs_sub(num18, 1);
                        if (num19 < num21)
                            num19 = cs_add(num19, 1);
                        if (num19 > num21)
                            num19 = cs_sub(num19, 1);
                        num22 = num17;
                        for (num23 = num18; num23 < num19; num23 = cs_add(num23, 1)) {
                            rc = write_brick(sim, num22, num23);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                }
            }
        }
    }

    for (k = 0; k < num2; k = cs_add(k, 1)) {
        int32_t num25;
        int32_t num26;
        int32_t x2;
        int32_t num27;
        int32_t y3;
        int32_t num28;
        int32_t num29;
        int32_t num30;
        int32_t num31;
        int32_t num32;
        int32_t num33;
        int32_t num34;
        int32_t num35;
        int32_t num36;
        int32_t num37;
        int32_t num38;

        for (num25 = workspace->rooms[k].x;
             num25 < cs_add(workspace->rooms[k].x, workspace->rooms[k].width);
             num25 = cs_add(num25, 1)) {
            for (num26 = workspace->rooms[k].y;
                 num26 < cs_add(workspace->rooms[k].y, workspace->rooms[k].height);
                 num26 = cs_add(num26, 1)) {
                rc = write_brick(sim, num25, num26);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        x2 = workspace->rooms[k].x;
        num27 = cs_add(x2, workspace->rooms[k].width);
        y3 = workspace->rooms[k].y;
        num28 = cs_add(y3, workspace->rooms[k].height);
        rc = next_range_or_throw(&sim->gen_rand, 3, 8, SITE_TMPL_HOLLOW_L, &scaled);
        if (rc != TR_WG_OK)
            return rc;
        x2 = cs_add(x2, scaled);
        rc = next_range_or_throw(&sim->gen_rand, 3, 8, SITE_TMPL_HOLLOW_R, &scaled);
        if (rc != TR_WG_OK)
            return rc;
        num27 = cs_sub(num27, scaled);
        rc = next_range_or_throw(&sim->gen_rand, 3, 8, SITE_TMPL_HOLLOW_T, &scaled);
        if (rc != TR_WG_OK)
            return rc;
        y3 = cs_add(y3, scaled);
        rc = next_range_or_throw(&sim->gen_rand, 3, 8, SITE_TMPL_HOLLOW_B, &scaled);
        if (rc != TR_WG_OK)
            return rc;
        num28 = cs_sub(num28, scaled);
        num29 = x2;
        num30 = num27;
        num31 = y3;
        num32 = num28;
        num33 = (x2 + num27) / 2;
        num34 = (y3 + num28) / 2;
        for (num35 = x2; num35 < num27; num35 = cs_add(num35, 1)) {
            for (num36 = y3; num36 < num28; num36 = cs_add(num36, 1)) {
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num31 = cs_add(num31, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num32 = cs_add(num32, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num29 = cs_add(num29, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num30 = cs_add(num30, scaled);
                }
                if (num29 < x2)
                    num29 = x2;
                if (num30 > num27)
                    num30 = num27;
                if (num31 < y3)
                    num31 = y3;
                if (num32 > num28)
                    num32 = num28;
                if (num29 > num33)
                    num29 = num33;
                if (num30 < num33)
                    num30 = num33;
                if (num31 > num34)
                    num31 = num34;
                if (num32 < num34)
                    num32 = num34;
                if (num35 >= num29 && num35 < num30 && num36 >= num31
                    && num36 <= num32) {
                    rc = hollow_wall(sim, num35, num36);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        for (num37 = num28; num37 > y3; num37 = cs_sub(num37, 1)) {
            for (num38 = num27; num38 > x2; num38 = cs_sub(num38, 1)) {
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num31 = cs_add(num31, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num32 = cs_add(num32, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num29 = cs_add(num29, scaled);
                }
                rc = next_max_or_throw(&sim->gen_rand, 20, SITE_TMPL_WIGGLE,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0) {
                    rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                             SITE_TMPL_WIGGLE_D, &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    num30 = cs_add(num30, scaled);
                }
                if (num29 < x2)
                    num29 = x2;
                if (num30 > num27)
                    num30 = num27;
                if (num31 < y3)
                    num31 = y3;
                if (num32 > num28)
                    num32 = num28;
                if (num29 > num33)
                    num29 = num33;
                if (num30 < num33)
                    num30 = num33;
                if (num31 > num34)
                    num31 = num34;
                if (num32 < num34)
                    num32 = num34;
                if (num38 >= num29 && num38 < num30 && num37 >= num31
                    && num37 <= num32) {
                    rc = hollow_wall(sim, num38, num37);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    temple_path.x = (double)num5;
    temple_path.y = (double)num6;
    for (k = 0; k < num2; k = cs_add(k, 1)) {
        tr_rect_i32_t rectangle2;
        int flag2;
        int32_t num40;
        int32_t num41;

        rectangle2 = workspace->rooms[k];
        rectangle2.x = cs_add(rectangle2.x, 8);
        rectangle2.y = cs_add(rectangle2.y, 8);
        rectangle2.width = cs_sub(rectangle2.width, 16);
        rectangle2.height = cs_sub(rectangle2.height, 16);
        flag2 = 1;
        while (flag2) {
            rc = next_range_or_throw(&sim->gen_rand, rectangle2.x,
                                     cs_add(rectangle2.x, rectangle2.width),
                                     SITE_TMPL_PATH_X, &num40);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, rectangle2.y,
                                     cs_add(rectangle2.y, rectangle2.height),
                                     SITE_TMPL_PATH_Y, &num41);
            if (rc != TR_WG_OK)
                return rc;
            if (k == cs_sub(num2, 1)) {
                rc = next_range_or_throw(&sim->gen_rand, -10, 10,
                                         SITE_TMPL_LAST_PX, &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num40 = cs_add(cs_add(rectangle2.x, rectangle2.width / 2),
                               scaled);
                rc = next_range_or_throw(&sim->gen_rand, -10, 10,
                                         SITE_TMPL_LAST_PY, &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                num41 = cs_add(cs_add(rectangle2.y, rectangle2.height / 2),
                               scaled);
            }
            rc = tr_worldgen_temple_pather(sim, temple_path, num40, num41,
                                           &temple_path);
            if (rc != TR_WG_OK)
                return rc;
            if (temple_path.x == (double)num40 && temple_path.y == (double)num41)
                flag2 = 0;
        }
        if (k >= cs_sub(num2, 1))
            continue;
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_TMPL_LINK_CHANCE, &scaled);
        if (rc != TR_WG_OK)
            return rc;
        if (scaled != 0) {
            int32_t num42;
            int32_t x3;
            int32_t y4;
            int32_t num43;
            int32_t num44;

            num42 = cs_add(k, 1);
            if (workspace->rooms[num42].y
                >= cs_add(workspace->rooms[k].y, workspace->rooms[k].height)) {
                rectangle2.x = workspace->rooms[num42].x;
                if (k == 0) {
                    if (num3 > 0) {
                        rc = conv_i32((double)workspace->rooms[num42].width
                                          * 0.8,
                                      &scaled);
                        if (rc != TR_WG_OK)
                            return rc;
                        rectangle2.x = cs_add(rectangle2.x, scaled);
                    } else {
                        rc = conv_i32((double)workspace->rooms[num42].width
                                          * 0.2,
                                      &scaled);
                        if (rc != TR_WG_OK)
                            return rc;
                        rectangle2.x = cs_add(rectangle2.x, scaled);
                    }
                } else if (workspace->rooms[num42].x < workspace->rooms[k].x) {
                    rc = conv_i32((double)workspace->rooms[num42].width * 0.2,
                                  &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    rectangle2.x = cs_add(rectangle2.x, scaled);
                } else {
                    rc = conv_i32((double)workspace->rooms[num42].width * 0.8,
                                  &scaled);
                    if (rc != TR_WG_OK)
                        return rc;
                    rectangle2.x = cs_add(rectangle2.x, scaled);
                }
                rectangle2.y = workspace->rooms[num42].y;
            } else {
                rectangle2.x = (workspace->rooms[k].x
                                + workspace->rooms[k].width / 2
                                + workspace->rooms[num42].x
                                + workspace->rooms[num42].width / 2)
                    / 2;
                rc = conv_i32((double)workspace->rooms[num42].y
                                  + (double)workspace->rooms[num42].height * 0.8,
                              &rectangle2.y);
                if (rc != TR_WG_OK)
                    return rc;
            }
            x3 = rectangle2.x;
            y4 = rectangle2.y;
            flag2 = 1;
            while (flag2) {
                rc = next_range_or_throw(&sim->gen_rand, cs_sub(x3, 6),
                                         cs_add(x3, 7), SITE_TMPL_LINK_X,
                                         &num43);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, cs_sub(y4, 6),
                                         cs_add(y4, 7), SITE_TMPL_LINK_Y,
                                         &num44);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_temple_pather(sim, temple_path, num43, num44,
                                               &temple_path);
                if (rc != TR_WG_OK)
                    return rc;
                if (temple_path.x == (double)num43
                    && temple_path.y == (double)num44)
                    flag2 = 0;
            }
            continue;
        }
        {
            int32_t num45;
            int32_t num46;
            int32_t num47;
            int32_t num48;
            int32_t num49;

            num45 = cs_add(k, 1);
            num46 = (workspace->rooms[k].x + workspace->rooms[k].width / 2
                     + workspace->rooms[num45].x
                     + workspace->rooms[num45].width / 2)
                / 2;
            num47 = (workspace->rooms[k].y + workspace->rooms[k].height / 2
                     + workspace->rooms[num45].y
                     + workspace->rooms[num45].height / 2)
                / 2;
            flag2 = 1;
            while (flag2) {
                rc = next_range_or_throw(&sim->gen_rand, cs_sub(num46, 6),
                                         cs_add(num46, 7), SITE_TMPL_MID_X,
                                         &num48);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, cs_sub(num47, 6),
                                         cs_add(num47, 7), SITE_TMPL_MID_Y,
                                         &num49);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_temple_pather(sim, temple_path, num48, num49,
                                               &temple_path);
                if (rc != TR_WG_OK)
                    return rc;
                if (temple_path.x == (double)num48
                    && temple_path.y == (double)num49)
                    flag2 = 0;
            }
        }
    }

    num50 = cs_sub(max_x(sim), 20);
    num51 = 20;
    num52 = cs_sub(max_y(sim), 20);
    num53 = 20;
    for (k = 0; k < num2; k = cs_add(k, 1)) {
        if (workspace->rooms[k].x < num50)
            num50 = workspace->rooms[k].x;
        if (cs_add(workspace->rooms[k].x, workspace->rooms[k].width) > num51)
            num51 = cs_add(workspace->rooms[k].x, workspace->rooms[k].width);
        if (workspace->rooms[k].y < num52)
            num52 = workspace->rooms[k].y;
        if (cs_add(workspace->rooms[k].y, workspace->rooms[k].height) > num53)
            num53 = cs_add(workspace->rooms[k].y, workspace->rooms[k].height);
    }
    num50 = cs_sub(num50, 10);
    num51 = cs_add(num51, 10);
    num52 = cs_sub(num52, 10);
    num53 = cs_add(num53, 10);
    {
        int32_t num55;
        int32_t num56;
        int32_t num57;
        int32_t num58;
        int32_t num59;
        int32_t num60;
        int32_t num61;
        int32_t num62;

        for (num55 = num50; num55 < num51; num55 = cs_add(num55, 1)) {
            for (num56 = num52; num56 < num53; num56 = cs_add(num56, 1)) {
                rc = tr_worldgen_outer_templed(sim, num55, num56);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num57 = num51; num57 >= num50; num57 = cs_sub(num57, 1)) {
            for (num58 = num52; num58 < num53 / 2; num58 = cs_add(num58, 1)) {
                rc = tr_worldgen_outer_templed(sim, num57, num58);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num59 = num52; num59 < num53; num59 = cs_add(num59, 1)) {
            for (num60 = num50; num60 < num51; num60 = cs_add(num60, 1)) {
                rc = tr_worldgen_outer_templed(sim, num60, num59);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num61 = num53; num61 >= num52; num61 = cs_sub(num61, 1)) {
            for (num62 = num50; num62 < num51; num62 = cs_add(num62, 1)) {
                rc = tr_worldgen_outer_templed(sim, num62, num61);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    num63 = num6;
    num3 = -num4;
    vector2d.x = (double)num5;
    vector2d.y = (double)num6;
    rc = next_range_or_throw(&sim->gen_rand, 2, 5, SITE_TMPL_ENTRY_H, &num64);
    if (rc != TR_WG_OK)
        return rc;
    flag3 = 1;
    num65 = 0;
    rc = next_range_or_throw(&sim->gen_rand, 9, 14, SITE_TMPL_ENTRY_LEN, &num66);
    if (rc != TR_WG_OK)
        return rc;
    while (flag3) {
        int32_t num67;
        int32_t num68;
        int32_t y_end;

        num65 = cs_add(num65, 1);
        if (num65 >= num66) {
            num65 = 0;
            vector2d.y -= 1.0;
        }
        vector2d.x += (double)num3;
        rc = conv_i32(vector2d.x, &num67);
        if (rc != TR_WG_OK)
            return rc;
        flag3 = 0;
        rc = conv_i32(vector2d.y, &num68);
        if (rc != TR_WG_OK)
            return rc;
        num68 = cs_sub(num68, num64);
        rc = conv_i32(vector2d.y + (double)num64, &y_end);
        if (rc != TR_WG_OK)
            return rc;
        for (; (double)num68 < vector2d.y + (double)num64;
             num68 = cs_add(num68, 1)) {
            size_t id;

            rc = tile_id_ok(sim, num67, num68, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->wall_type[id] == (uint16_t)TR_WALL_LIHZAHRD
                || (active_at(w, id)
                    && w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_BRICK))
                flag3 = 1;
            if (active_at(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_BRICK) {
                if (num68 > num63)
                    num63 = num68;
                rc = hollow_wall(sim, num67, num68);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        (void)y_end;
    }

    num63 = cs_add(num63, 2);
    num69 = num5;
    num70 = num6;
    while (1) {
        size_t id;

        rc = tile_id_ok(sim, num69, num70, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            break;
        num70 = cs_add(num70, 1);
        if (num70 >= num63) {
            num70 = num63;
            rc = tile_id_ok(sim, num69, num70, &id);
            if (rc != TR_WG_OK)
                return rc;
            tr_tile_clear(w, id);
            set_active(w, id, 1);
            w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_BRICK;
            break;
        }
    }
    num70 = cs_sub(num70, 4);
    num71 = num70;
    while (1) {
        size_t id;
        int keep;

        rc = tile_id_ok(sim, num69, num71, &id);
        if (rc != TR_WG_OK)
            return rc;
        keep = (active_at(w, id)
                && w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_BRICK)
            || w->wall_type[id] == (uint16_t)TR_WALL_LIHZAHRD;
        if (!keep)
            break;
        num71 = cs_sub(num71, 1);
    }
    num71 = cs_add(num71, 2);
    {
        int32_t num72;
        int32_t num73;
        int32_t num74;
        int32_t num75;
        int32_t num76;
        int32_t num77;
        int32_t num78;
        int32_t num79;

        for (num72 = cs_sub(num69, 1); num72 <= cs_add(num69, 1);
             num72 = cs_add(num72, 1)) {
            for (num73 = num71; num73 <= num70; num73 = cs_add(num73, 1)) {
                rc = write_brick(sim, num72, num73);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num74 = cs_sub(num69, 4); num74 <= cs_add(num69, 4);
             num74 = cs_add(num74, 1)) {
            for (num75 = cs_sub(num70, 1); num75 < cs_add(num70, 3);
                 num75 = cs_add(num75, 1)) {
                rc = hollow_wall(sim, num74, num75);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num76 = cs_sub(num69, 1); num76 <= cs_add(num69, 1);
             num76 = cs_add(num76, 1)) {
            for (num77 = cs_sub(num70, 5); num77 <= cs_add(num70, 8);
                 num77 = cs_add(num77, 1)) {
                rc = write_brick(sim, num76, num77);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num78 = cs_sub(num69, 3); num78 <= cs_add(num69, 3);
             num78 = cs_add(num78, 1)) {
            for (num79 = cs_sub(num70, 2); num79 < cs_add(num70, 3);
                 num79 = cs_add(num79, 1)) {
                if (num79 >= num70 || num78 < cs_sub(num5, 1)
                    || num78 > cs_add(num5, 1)) {
                    rc = hollow_wall(sim, num78, num79);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    rc = temple_place_tile_door(sim, num69, num70, 11);
    if (rc < 0)
        return rc;
    {
        int32_t num80;
        int32_t num81;
        int32_t num82;
        int32_t num83;
        int32_t num84;
        int32_t num85;

        for (num80 = num50; num80 < num51; num80 = cs_add(num80, 1)) {
            for (num81 = num52; num81 < num53; num81 = cs_add(num81, 1)) {
                rc = tr_worldgen_temple_cleaner(sim, num80, num81);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num82 = num53; num82 >= num52; num82 = cs_sub(num82, 1)) {
            for (num83 = num51; num83 >= num50; num83 = cs_sub(num83, 1)) {
                rc = tr_worldgen_temple_cleaner(sim, num83, num82);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        for (num84 = num50; num84 < num51; num84 = cs_add(num84, 1)) {
            for (num85 = num52; num85 < num53; num85 = cs_add(num85, 1)) {
                int flag4 = 1;
                int32_t num86;
                int32_t num87;

                for (num86 = cs_sub(num84, 1); num86 <= cs_add(num84, 1);
                     num86 = cs_add(num86, 1)) {
                    for (num87 = cs_sub(num85, 1); num87 <= cs_add(num85, 1);
                         num87 = cs_add(num87, 1)) {
                        size_t nid;

                        rc = tile_id_ok(sim, num86, num87, &nid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if ((!active_at(w, nid)
                             || w->tile_type[nid]
                                    != (uint16_t)TR_TILE_LIHZAHRD_BRICK)
                            && w->wall_type[nid] != (uint16_t)TR_WALL_LIHZAHRD) {
                            flag4 = 0;
                            break;
                        }
                    }
                    if (!flag4)
                        break;
                }
                if (flag4) {
                    size_t id;

                    rc = tile_id_ok(sim, num84, num85, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->wall_type[id] = (uint16_t)TR_WALL_LIHZAHRD;
                }
            }
        }
    }

    num88 = 0;
    {
        tr_rect_i32_t rectangle3;
        int32_t num89;
        int32_t num90;

        rectangle3 = workspace->rooms[cs_sub(num2, 1)];
        num89 = rectangle3.width / 2;
        num90 = rectangle3.height / 2;
        while (1) {
            int32_t num91;
            int32_t num92;
            size_t id;

            num88 = cs_add(num88, 1);
            rc = next_max_or_throw(&sim->gen_rand, 30, SITE_TMPL_ALTAR_X, &scaled);
            if (rc != TR_WG_OK)
                return rc;
            num91 = cs_sub(cs_add(cs_add(rectangle3.x, num89), 15), scaled);
            rc = next_max_or_throw(&sim->gen_rand, 30, SITE_TMPL_ALTAR_Y, &scaled);
            if (rc != TR_WG_OK)
                return rc;
            num92 = cs_sub(cs_add(cs_add(rectangle3.y, num90), 15), scaled);
            rc = temple_place_tile_237(sim, num91, num92);
            if (rc < 0)
                return rc;
            rc = tile_id_ok(sim, num91, num92, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == (uint16_t)TR_TILE_LIHZAHRD_ALTAR) {
                workspace->l_altar_x = cs_sub(num91,
                                              (int32_t)w->state[id].frame_x / 18);
                workspace->l_altar_y = cs_sub(num92,
                                              (int32_t)w->state[id].frame_y / 18);
                break;
            }
            if (num88 < 1000)
                continue;
            num91 = cs_add(rectangle3.x, num89);
            num92 = cs_add(rectangle3.y, num90);
            rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_TMPL_ALTAR_FX,
                                     &scaled);
            if (rc != TR_WG_OK)
                return rc;
            num91 = cs_add(num91, scaled);
            rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_TMPL_ALTAR_FY,
                                     &scaled);
            if (rc != TR_WG_OK)
                return rc;
            num92 = cs_add(num92, scaled);
            while (1) {
                rc = tile_id_ok(sim, num91, num92, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    break;
                num92 = cs_add(num92, 1);
            }
            rc = write_brick(sim, cs_sub(num91, 1), num92);
            if (rc != TR_WG_OK)
                return rc;
            rc = write_brick(sim, num91, num92);
            if (rc != TR_WG_OK)
                return rc;
            rc = write_brick(sim, cs_add(num91, 1), num92);
            if (rc != TR_WG_OK)
                return rc;
            num92 = cs_sub(num92, 2);
            num91 = cs_sub(num91, 1);
            {
                int32_t num93;
                int32_t num94;

                for (num93 = -1; num93 <= 3; num93 = cs_add(num93, 1)) {
                    for (num94 = -1; num94 <= 1; num94 = cs_add(num94, 1)) {
                        int32_t ax;
                        int32_t ay;

                        ax = cs_add(num91, num93);
                        ay = cs_add(num92, num94);
                        rc = tile_id_ok(sim, ax, ay, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        set_active(w, id, 0);
                    }
                }
            }
            workspace->l_altar_x = num91;
            workspace->l_altar_y = num92;
            {
                int32_t num95;
                int32_t num96;
                int32_t num97;
                int32_t num98;

                for (num95 = 0; num95 <= 2; num95 = cs_add(num95, 1)) {
                    for (num96 = 0; num96 <= 1; num96 = cs_add(num96, 1)) {
                        int32_t ax;
                        int32_t ay;

                        ax = cs_add(num91, num95);
                        ay = cs_add(num92, num96);
                        rc = tile_id_ok(sim, ax, ay, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        set_active(w, id, 1);
                        w->tile_type[id] = (uint16_t)TR_TILE_LIHZAHRD_ALTAR;
                        w->state[id].frame_x = tr_i32_to_i16(cs_mul(num95, 18));
                        w->state[id].frame_y = tr_i32_to_i16(cs_mul(num96, 18));
                    }
                }
                for (num97 = 0; num97 <= 2; num97 = cs_add(num97, 1)) {
                    for (num98 = 0; num98 <= 1; num98 = cs_add(num98, 1)) {
                        rc = temple_square_tile_frame(sim, cs_add(num91, num97),
                                                      cs_add(num92, num98), 1);
                        if (rc < 0)
                            return rc;
                    }
                }
            }
            break;
        }
    }

    num99 = (double)num2 * 1.1;
    rc = next_range_or_throw(&sim->gen_rand, -25, 26, SITE_TMPL_SPIKE_N, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    num99 *= 1.0 + (double)scaled * 0.01;
    /* WorldGen.cs 21650-21651. */
    if (sim->identity.drunk)
        num99 *= 1.5;
    num100 = 0;
    while (num99 > 0.0) {
        int32_t num101;
        int32_t num102;
        int32_t num103;
        size_t id;

        num100 = cs_add(num100, 1);
        rc = next_max_or_throw(&sim->gen_rand, num2, SITE_TMPL_SPIKE_ROOM, &num101);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, workspace->rooms[num101].x,
                                 cs_add(workspace->rooms[num101].x,
                                        workspace->rooms[num101].width),
                                 SITE_TMPL_SPIKE_X, &num102);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, workspace->rooms[num101].y,
                                 cs_add(workspace->rooms[num101].y,
                                        workspace->rooms[num101].height),
                                 SITE_TMPL_SPIKE_Y, &num103);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_ok(sim, num102, num103, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] == (uint16_t)TR_WALL_LIHZAHRD && !active_at(w, id)) {
            int flag5 = 0;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_SPIKE_AXIS,
                                   &scaled);
            if (rc != TR_WG_OK)
                return rc;
            if (scaled == 0) {
                int32_t num104 = 1;
                int32_t num105;
                int32_t num106;
                int flag6 = 1;
                int32_t num107;
                int32_t num108;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_SPIKE_DIR,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0)
                    num104 = -1;
                while (1) {
                    rc = tile_id_ok(sim, num102, num103, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, id))
                        break;
                    num103 = cs_add(num103, num104);
                }
                num103 = cs_sub(num103, num104);
                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_SPIKE_PHASE,
                                       &num105);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 3, 10, SITE_TMPL_SPIKE_RAD,
                                         &num106);
                if (rc != TR_WG_OK)
                    return rc;
                for (num107 = cs_sub(num102, num106);
                     num107 < cs_add(num102, num106); num107 = cs_add(num107, 1)) {
                    for (num108 = cs_sub(num103, num106);
                         num108 < cs_add(num103, num106);
                         num108 = cs_add(num108, 1)) {
                        size_t nid;

                        rc = tile_id_ok(sim, num107, num108, &nid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, nid)
                            && (w->tile_type[nid] == (uint16_t)TR_TILE_CLOSED_DOOR
                                || w->tile_type[nid]
                                       == (uint16_t)TR_TILE_LIHZAHRD_ALTAR)) {
                            flag6 = 0;
                            break;
                        }
                    }
                    if (!flag6)
                        break;
                }
                if (flag6) {
                    for (num107 = cs_sub(num102, num106);
                         num107 < cs_add(num102, num106);
                         num107 = cs_add(num107, 1)) {
                        for (num108 = cs_sub(num103, num106);
                             num108 < cs_add(num103, num106);
                             num108 = cs_add(num108, 1)) {
                            int solid;
                            int solid2;
                            size_t nid;
                            size_t aid;

                            solid = tr_worldgen_solid_tile(sim, num107, num108, 0);
                            if (solid < 0)
                                return solid;
                            rc = tile_id_ok(sim, num107, num108, &nid);
                            if (rc != TR_WG_OK)
                                return rc;
                            solid2 = tr_worldgen_solid_tile(sim, num107,
                                                            cs_sub(num108, num104),
                                                            0);
                            if (solid2 < 0)
                                return solid2;
                            if (!solid
                                || w->tile_type[nid]
                                       == (uint16_t)TR_TILE_WOODEN_SPIKE
                                || solid2)
                                continue;
                            w->tile_type[nid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                            flag5 = 1;
                            if (num105 == 0) {
                                rc = tile_id_ok(sim, num107, cs_sub(num108, 1),
                                                &aid);
                                if (rc != TR_WG_OK)
                                    return rc;
                                w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                set_active(w, aid, 1);
                                /* WorldGen.cs 21693-21696. */
                                if (sim->identity.drunk) {
                                    rc = tile_id_ok(sim, num107,
                                                    cs_sub(num108, 2), &aid);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                    set_active(w, aid, 1);
                                }
                            } else {
                                rc = tile_id_ok(sim, num107, cs_add(num108, 1),
                                                &aid);
                                if (rc != TR_WG_OK)
                                    return rc;
                                w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                set_active(w, aid, 1);
                                /* WorldGen.cs 21701-21704. */
                                if (sim->identity.drunk) {
                                    rc = tile_id_ok(sim, num107,
                                                    cs_add(num108, 2), &aid);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                    set_active(w, aid, 1);
                                }
                            }
                            num105 = cs_add(num105, 1);
                            if (num105 > 1)
                                num105 = 0;
                        }
                    }
                }
                if (flag5) {
                    num100 = 0;
                    num99 -= 1.0;
                }
            } else {
                int32_t num111 = 1;
                int32_t num112;
                int32_t num113;
                int flag7 = 1;
                int32_t num114;
                int32_t num115;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_SPIKE_DIR,
                                       &scaled);
                if (rc != TR_WG_OK)
                    return rc;
                if (scaled == 0)
                    num111 = -1;
                while (1) {
                    rc = tile_id_ok(sim, num102, num103, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, id))
                        break;
                    num102 = cs_add(num102, num111);
                }
                num102 = cs_sub(num102, num111);
                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_TMPL_SPIKE_PHASE,
                                       &num112);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 3, 10, SITE_TMPL_SPIKE_RAD,
                                         &num113);
                if (rc != TR_WG_OK)
                    return rc;
                for (num114 = cs_sub(num102, num113);
                     num114 < cs_add(num102, num113); num114 = cs_add(num114, 1)) {
                    for (num115 = cs_sub(num103, num113);
                         num115 < cs_add(num103, num113);
                         num115 = cs_add(num115, 1)) {
                        size_t nid;

                        rc = tile_id_ok(sim, num114, num115, &nid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, nid)
                            && w->tile_type[nid] == (uint16_t)TR_TILE_CLOSED_DOOR) {
                            flag7 = 0;
                            break;
                        }
                    }
                    if (!flag7)
                        break;
                }
                if (flag7) {
                    for (num114 = cs_sub(num102, num113);
                         num114 < cs_add(num102, num113);
                         num114 = cs_add(num114, 1)) {
                        for (num115 = cs_sub(num103, num113);
                             num115 < cs_add(num103, num113);
                             num115 = cs_add(num115, 1)) {
                            int solid;
                            int solid2;
                            size_t nid;
                            size_t aid;

                            solid = tr_worldgen_solid_tile(sim, num114, num115, 0);
                            if (solid < 0)
                                return solid;
                            rc = tile_id_ok(sim, num114, num115, &nid);
                            if (rc != TR_WG_OK)
                                return rc;
                            solid2 = tr_worldgen_solid_tile(sim,
                                                            cs_sub(num114, num111),
                                                            num115, 0);
                            if (solid2 < 0)
                                return solid2;
                            if (!solid
                                || w->tile_type[nid]
                                       == (uint16_t)TR_TILE_WOODEN_SPIKE
                                || solid2)
                                continue;
                            w->tile_type[nid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                            flag5 = 1;
                            if (num112 == 0) {
                                rc = tile_id_ok(sim, cs_sub(num114, 1), num115,
                                                &aid);
                                if (rc != TR_WG_OK)
                                    return rc;
                                w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                set_active(w, aid, 1);
                                /* WorldGen.cs 21751-21754. */
                                if (sim->identity.drunk) {
                                    rc = tile_id_ok(sim, cs_sub(num114, 2),
                                                    num115, &aid);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                    set_active(w, aid, 1);
                                }
                            } else {
                                rc = tile_id_ok(sim, cs_add(num114, 1), num115,
                                                &aid);
                                if (rc != TR_WG_OK)
                                    return rc;
                                w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                set_active(w, aid, 1);
                                /* WorldGen.cs 21759-21762: oracle writes
                                 * num116-2 on both drunk extras. */
                                if (sim->identity.drunk) {
                                    rc = tile_id_ok(sim, cs_sub(num114, 2),
                                                    num115, &aid);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    w->tile_type[aid] = (uint16_t)TR_TILE_WOODEN_SPIKE;
                                    set_active(w, aid, 1);
                                }
                            }
                            num112 = cs_add(num112, 1);
                            if (num112 > 1)
                                num112 = 0;
                        }
                    }
                }
                if (flag5) {
                    num100 = 0;
                    num99 -= 1.0;
                }
            }
        }
        if (num100 > 1000) {
            num100 = 0;
            num99 -= 1.0;
        }
    }

    workspace->t_left = num50;
    workspace->t_right = num51;
    workspace->t_top = num52;
    workspace->t_bottom = num53;
    workspace->t_rooms = num2;
    return TR_WG_OK;
}
