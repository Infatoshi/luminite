/* Water-plant Place, Check, and Grow helpers for pass 103 and PlaceTile.
 * Oracle: WorldGen.cs 42050-42813 and TileFrame 60289-60300. */

#include "terraria/worldgen_tile_core.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_TILE_LILY_PAD = 518,
    TR_TILE_CAT_TAIL = 519,
    TR_TILE_SEAWEED = 549,
    TR_TILE_BAMBOO = 571,
    TR_TILE_MUSHROOM = 71,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_MINECART = 314,
    TR_WG_CAT_TAIL_DISTANCE = 8,
    TR_WG_WATER_PLANT_EDGE = 50,
    SITE_WP_LILY_FLIP = 5743,
    SITE_WP_LILY_RARE = 5744,
    SITE_WP_LILY_VAR = 5745,
    SITE_WP_CAT_SLOPE = 5746,
    SITE_WP_GROW_BRANCH = 5747,
    SITE_WP_GROW_HEAD = 5748,
    SITE_WP_BAMBOO_LEN = 5749,
    SITE_WP_BAMBOO_DIV = 5750,
    SITE_WP_BAMBOO_DENS = 5751,
    SITE_WP_CHECK_BAMBOO = 5752,
    SITE_WP_CHECK_UW = 5753,
    SITE_WP_SEAWEED_KILL = 5754,
    SITE_WP_SEAWEED_TRY = 5755,
    SITE_WP_SEAWEED_H = 5756,
    SITE_WP_CHECK_CAT_DRY = 5757,
    SITE_WP_CHECK_CAT_DROWN = 5758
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
    return TR_WG_OK;
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_x > 0)
        return sim->identity.max_tiles_x;
    return sim->world->width;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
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

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int top_slope_at(const tr_world_t *w, size_t id)
{
    int32_t sl;

    sl = slope_at(w, id);
    return sl == 1 || sl == 2;
}

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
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

/* Tile.CopyPaintAndCoating. Tile.cs 739-744. */
static void copy_paint_and_coating(tr_world_t *w, size_t dst, size_t src)
{
    uint32_t db = w->state[dst].bits;
    uint32_t sb = w->state[src].bits;

    db = (db & ~TR_STATE_TILE_COLOR_MASK) | (sb & TR_STATE_TILE_COLOR_MASK);
    w->state[dst].bits = db;
    w->visibility[dst] = (uint8_t)((w->visibility[dst]
        & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT))
        | (w->visibility[src]
           & (uint8_t)(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT)));
}

static int table_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        s = tr_worldgen_tbl_solid(type);
    return s;
}

static int table_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (sim->tile_solid_top != NULL && type >= 0
        && type < sim->tile_solid_top_len)
        return sim->tile_solid_top[type] != 0;
    return tr_worldgen_tbl_solid_top(type);
}

static int lily_pad_style(int32_t type)
{
    /* WorldGen.cs 42691-42698 and CheckLilyPad 42754-42761. */
    if (type == 2 || type == 477)
        return 0;
    if (type == 109 || type == 116)
        return 18;
    if (type == 60)
        return 36;
    return -1;
}

static int cat_tail_style(int32_t type)
{
    /* WorldGen.cs 42324-42347 and CheckCatTail 42413-42434. */
    switch (type) {
    case 2:
    case 477:
        return 0;
    case 53:
        return 18;
    case 199:
    case 234:
    case 662:
        return 54;
    case 23:
    case 112:
    case 661:
        return 72;
    case 70:
        return 90;
    default:
        return -1;
    }
}

static int lily_wall_ok(uint16_t wall)
{
    /* WorldGen.cs 42661. */
    if (wall == 0 || wall == 15 || wall == 70)
        return 1;
    if (wall >= 63 && wall <= 68)
        return 1;
    return 0;
}

static int cat_tail_wall_ok(uint16_t wall)
{
    /* WorldGen.cs 42289. */
    if (wall == 0 || wall == 80 || wall == 81 || wall == 69)
        return 1;
    if (wall >= 63 && wall <= 68)
        return 1;
    return 0;
}

static int underwater_wall_ok(uint16_t wall)
{
    /* WorldGen.cs 42226: wall != 0 && (wall-63) > 6 && (wall-80) > 1. */
    uint32_t u = (uint32_t)wall;

    if (u == 0)
        return 1;
    if ((u - 63u) > 6u && (u - 80u) > 1u)
        return 0;
    return 1;
}

static int open_or_nonsolid(const tr_worldgen_sim_t *sim, size_t id,
                            int32_t type)
{
    /* !active || !tileSolid[type] || tileSolidTop[type] */
    if (!active_at(sim->world, id))
        return 1;
    if (!table_solid(sim, type))
        return 1;
    if (table_solid_top(sim, type))
        return 1;
    return 0;
}

/* WorldGen.cs 42050-42066 GetWaterDepth. */
static int get_water_depth(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int32_t *out)
{
    int32_t num = y;
    int32_t num2;
    int32_t my = max_y(sim);
    int st;

    while (1) {
        st = tr_worldgen_solid_tile(sim, x, num, 0);
        if (st < 0)
            return st;
        if (st)
            break;
        num = cs_add(num, 1);
        if (num > cs_sub(my, 1)) {
            *out = 0;
            return TR_WG_OK;
        }
    }
    num = cs_sub(num, 1);
    num2 = num;
    while (1) {
        if (!in_array(sim->world, x, num2))
            return TR_WG_CS_EXCEPTION;
        if (sim->world->liquid[tr_tile_id(sim->world, x, num2)].amount == 0)
            break;
        st = tr_worldgen_solid_tile(sim, x, num2, 0);
        if (st < 0)
            return st;
        if (st)
            break;
        num2 = cs_sub(num2, 1);
    }
    *out = cs_sub(num, num2);
    return TR_WG_OK;
}

/* WorldGen.cs 42068-42079 CountGrowingPlantTiles. OOB throws. */
static int count_growing_plant_tiles(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int32_t range, int32_t type,
                                     int32_t *out)
{
    const tr_world_t *w = sim->world;
    int32_t num = 0;
    int32_t i;
    int32_t j;
    int32_t y_lo;
    int32_t y_hi;

    y_lo = cs_sub(y, cs_mul(range, 3));
    y_hi = cs_add(y, cs_mul(range, 3));
    for (i = cs_sub(x, range); i <= cs_add(x, range); i = cs_add(i, 1)) {
        for (j = y_lo; j <= y_hi; j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) && (int32_t)w->tile_type[id] == type)
                num = cs_add(num, 1);
        }
    }
    *out = num;
    return TR_WG_OK;
}

/* WorldGen.cs 42203-42229 CanUnderwaterPlantGrowHere. */
static int can_underwater_plant_grow_here(tr_worldgen_sim_t *sim, uint16_t type,
                                          int32_t x, int32_t y, int ignore_self)
{
    const tr_world_t *w = sim->world;
    int32_t i;
    size_t id;
    size_t id_dn;
    uint16_t wall;

    if (!tr_worldgen_in_world_sim(sim, x, y, TR_WG_WATER_PLANT_EDGE))
        return 0;
    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!ignore_self && active_at(w, id))
        return 0;
    for (i = 0; i < 3; i = cs_add(i, 1)) {
        int32_t yy = cs_sub(y, i);
        size_t tid;

        if (!in_array(w, x, yy))
            return 0;
        tid = tr_tile_id(w, x, yy);
        if (w->liquid[tid].amount == 0 || liquid_type_at(w, tid) != 0)
            return 0;
    }
    if (!in_array(w, x, cs_add(y, 1)))
        return 0;
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    if (!nactive_at(w, id_dn))
        return 0;
    if (!tr_tile_sets_conversion_sand((int32_t)w->tile_type[id_dn])
        && w->tile_type[id_dn] != type)
        return 0;
    wall = w->wall_type[id];
    if (!underwater_wall_ok(wall))
        return 0;
    return 1;
}

/* WorldGen.cs 42185-42199 PlaceUnderwaterPlant. */
static int place_underwater_plant(tr_worldgen_sim_t *sim, uint16_t type,
                                  int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t id_dn;
    int can;
    int rc;

    can = can_underwater_plant_grow_here(sim, type, x, y, 0);
    if (can < 0)
        return can;
    if (!can)
        return TR_WG_OK;
    if (!in_array(w, x, y) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_CS_EXCEPTION;
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    set_slope(w, id_dn, 0);
    set_half(w, id_dn, 0);
    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = type;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    set_slope(w, id, 0);
    set_half(w, id, 0);
    rc = tr_worldgen_square_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 42644-42730 PlaceLilyPad. 1 placed, 0 not. */
int tr_worldgen_place_lily_pad(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w;
    int32_t num;
    int32_t mx;
    int32_t my;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t k;
    int32_t l;
    int32_t num4;
    int32_t type;
    int32_t num5;
    size_t id;
    size_t id_up;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    num = j;
    /* WorldGen.cs 42647: x < 50 || x > maxX-50. High bound is `>` not `>=`. */
    if (x < TR_WG_WATER_PLANT_EDGE || x > cs_sub(mx, TR_WG_WATER_PLANT_EDGE)
        || num < TR_WG_WATER_PLANT_EDGE
        || num > cs_sub(my, TR_WG_WATER_PLANT_EDGE))
        return 0;
    if (!in_array(w, x, num))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    if (active_at(w, id) || w->liquid[id].amount == 0
        || liquid_type_at(w, id) != 0)
        return 0;
    while (w->liquid[id].amount > 0 && num > TR_WG_WATER_PLANT_EDGE) {
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_CS_EXCEPTION;
        id = tr_tile_id(w, x, num);
    }
    num = cs_add(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_sub(num, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    id_up = tr_tile_id(w, x, cs_sub(num, 1));
    if (active_at(w, id) || active_at(w, id_up) || w->liquid[id].amount == 0
        || liquid_type_at(w, id) != 0)
        return 0;
    if (!lily_wall_ok(w->wall_type[id]))
        return 0;

    num2 = 5;
    num3 = 0;
    for (i = cs_sub(x, num2); i <= cs_add(x, num2); i = cs_add(i, 1)) {
        for (k = cs_sub(num, num2); k <= cs_add(num, num2); k = cs_add(k, 1)) {
            size_t nid;

            if (!in_array(w, i, k))
                return TR_WG_CS_EXCEPTION;
            nid = tr_tile_id(w, i, k);
            if (active_at(w, nid)
                && w->tile_type[nid] == (uint16_t)TR_TILE_LILY_PAD)
                num3 = cs_add(num3, 1);
        }
    }
    if (num3 > 3)
        return 0;

    for (l = num; ; l = cs_add(l, 1)) {
        size_t lid;
        int32_t lt;

        if (l >= cs_sub(my, TR_WG_WATER_PLANT_EDGE))
            break;
        if (!in_array(w, x, l))
            return TR_WG_CS_EXCEPTION;
        lid = tr_tile_id(w, x, l);
        lt = (int32_t)w->tile_type[lid];
        if (!open_or_nonsolid(sim, lid, lt))
            break;
        if (active_at(w, lid) && lt == TR_TILE_CAT_TAIL)
            return 0;
    }
    num4 = 12;
    if (cs_sub(l, num) > num4)
        return 0;
    if (cs_sub(l, num) < 3)
        return 0;
    if (!in_array(w, x, l))
        return TR_WG_CS_EXCEPTION;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, l)];
    num5 = lily_pad_style(type);
    if (num5 < 0)
        return 0;

    id = tr_tile_id(w, x, num);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_LILY_PAD;
    if (tr_rng_next_max(&sim->gen_rand, 2, SITE_WP_LILY_FLIP) == 0) {
        w->state[id].frame_x = (int16_t)cs_mul(18,
            tr_rng_next_max(&sim->gen_rand, 3, SITE_WP_LILY_VAR));
    } else if (tr_rng_next_max(&sim->gen_rand, 15, SITE_WP_LILY_RARE) == 0) {
        w->state[id].frame_x = (int16_t)cs_mul(18,
            tr_rng_next_max(&sim->gen_rand, 18, SITE_WP_LILY_VAR));
    } else {
        int32_t num6 = mx / 5;

        if (x < num6)
            w->state[id].frame_x = (int16_t)cs_mul(18,
                tr_rng_next_range(&sim->gen_rand, 6, 9, SITE_WP_LILY_VAR));
        else if (x < cs_mul(num6, 2))
            w->state[id].frame_x = (int16_t)cs_mul(18,
                tr_rng_next_range(&sim->gen_rand, 9, 12, SITE_WP_LILY_VAR));
        else if (x < cs_mul(num6, 3))
            w->state[id].frame_x = (int16_t)cs_mul(18,
                tr_rng_next_range(&sim->gen_rand, 3, 6, SITE_WP_LILY_VAR));
        else if (x < cs_mul(num6, 4))
            w->state[id].frame_x = (int16_t)cs_mul(18,
                tr_rng_next_range(&sim->gen_rand, 15, 18, SITE_WP_LILY_VAR));
        else
            w->state[id].frame_x = (int16_t)cs_mul(18,
                tr_rng_next_range(&sim->gen_rand, 12, 15, SITE_WP_LILY_VAR));
    }
    w->state[id].frame_y = (int16_t)num5;
    set_half(w, id, 0);
    set_slope(w, id, 0);
    rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
    if (rc < 0)
        return rc;
    return 1;
}

/* WorldGen.cs 42271-42367 PlaceCatTail. 1 placed (out set), 0 not. */
int tr_worldgen_place_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j,
                               int32_t *out_x, int32_t *out_y)
{
    tr_world_t *w;
    int32_t num;
    int32_t mx;
    int32_t my;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t k;
    int32_t l;
    int32_t num4;
    int32_t type;
    int32_t num5;
    size_t id;
    size_t id_up;
    size_t id_floor;
    int rc;

    if (out_x != NULL)
        *out_x = -1;
    if (out_y != NULL)
        *out_y = -1;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    num = j;
    if (x < TR_WG_WATER_PLANT_EDGE || x > cs_sub(mx, TR_WG_WATER_PLANT_EDGE)
        || num < TR_WG_WATER_PLANT_EDGE
        || num > cs_sub(my, TR_WG_WATER_PLANT_EDGE))
        return 0;
    if (!in_array(w, x, num))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    /* WorldGen.cs 42278: (active && type != 71) || liquid == 0 || liquidType != 0 */
    if ((active_at(w, id) && w->tile_type[id] != (uint16_t)TR_TILE_MUSHROOM)
        || w->liquid[id].amount == 0 || liquid_type_at(w, id) != 0)
        return 0;
    while (w->liquid[id].amount > 0 && num > TR_WG_WATER_PLANT_EDGE) {
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_CS_EXCEPTION;
        id = tr_tile_id(w, x, num);
    }
    num = cs_add(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_sub(num, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    id_up = tr_tile_id(w, x, cs_sub(num, 1));
    if (active_at(w, id) || active_at(w, id_up) || w->liquid[id].amount == 0
        || liquid_type_at(w, id) != 0)
        return 0;
    if (!cat_tail_wall_ok(w->wall_type[id]))
        return 0;

    num2 = 7;
    num3 = 0;
    for (i = cs_sub(x, num2); i <= cs_add(x, num2); i = cs_add(i, 1)) {
        for (k = cs_sub(num, num2); k <= cs_add(num, num2); k = cs_add(k, 1)) {
            size_t nid;

            if (!in_array(w, i, k))
                return TR_WG_CS_EXCEPTION;
            nid = tr_tile_id(w, i, k);
            if (active_at(w, nid)
                && w->tile_type[nid] == (uint16_t)TR_TILE_CAT_TAIL) {
                num3 = cs_add(num3, 1);
                break;
            }
        }
    }
    if (num3 > 3)
        return 0;

    for (l = num; ; l = cs_add(l, 1)) {
        size_t lid;
        int32_t lt;

        if (l >= cs_sub(my, TR_WG_WATER_PLANT_EDGE))
            break;
        if (!in_array(w, x, l))
            return TR_WG_CS_EXCEPTION;
        lid = tr_tile_id(w, x, l);
        lt = (int32_t)w->tile_type[lid];
        if (!open_or_nonsolid(sim, lid, lt))
            break;
        if (active_at(w, lid) && lt != TR_TILE_MUSHROOM)
            return 0;
    }
    num4 = TR_WG_CAT_TAIL_DISTANCE - 1;
    if (cs_sub(l, num) > num4)
        return 0;
    if (cs_sub(l, num) < 2)
        return 0;
    if (!in_array(w, x, l))
        return TR_WG_CS_EXCEPTION;
    id_floor = tr_tile_id(w, x, l);
    type = (int32_t)w->tile_type[id_floor];
    if (!nactive_at(w, id_floor))
        return 0;
    num5 = -1;
    switch (type) {
    case 2:
    case 477:
        num5 = 0;
        break;
    case 53:
        if (x < TR_WORLDGEN_BEACH_DISTANCE
            || x > cs_sub(mx, TR_WORLDGEN_BEACH_DISTANCE))
            return 0;
        num5 = 18;
        break;
    case 199:
    case 234:
    case 662:
        num5 = 54;
        break;
    case 23:
    case 112:
    case 661:
        num5 = 72;
        break;
    case 70:
        num5 = 90;
        break;
    default:
        break;
    }
    if (num5 < 0)
        return 0;
    /* WorldGen.cs 42352-42355: flatten topSlope under gen, else reject. */
    if (top_slope_at(w, id_floor) && sim->gen
        && tr_rng_next_max(&sim->gen_rand, 3, SITE_WP_CAT_SLOPE) != 0)
        set_slope(w, id_floor, 0);
    else if (top_slope_at(w, id_floor) || half_at(w, id_floor))
        return 0;

    num = cs_sub(l, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_add(num, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_CAT_TAIL;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = (int16_t)num5;
    set_half(w, id, 0);
    set_slope(w, id, 0);
    copy_paint_and_coating(w, id, tr_tile_id(w, x, cs_add(num, 1)));
    rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
    if (rc < 0)
        return rc;
    if (out_x != NULL)
        *out_x = x;
    if (out_y != NULL)
        *out_y = num;
    return 1;
}

/* WorldGen.cs 42551-42642 GrowCatTail. */
int tr_worldgen_grow_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t my;
    size_t id;
    size_t id_up;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    my = max_y(sim);
    num = j;
    if (!in_array(w, x, num))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    while (w->liquid[id].amount > 0 && num > TR_WG_WATER_PLANT_EDGE) {
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_CS_EXCEPTION;
        id = tr_tile_id(w, x, num);
    }
    num = cs_add(num, 1);
    for (i = num; ; i = cs_add(i, 1)) {
        size_t iid;
        int32_t it;

        if (i >= cs_sub(my, TR_WG_WATER_PLANT_EDGE))
            break;
        if (!in_array(w, x, i))
            return TR_WG_CS_EXCEPTION;
        iid = tr_tile_id(w, x, i);
        it = (int32_t)w->tile_type[iid];
        if (!open_or_nonsolid(sim, iid, it))
            break;
    }
    num = cs_sub(i, 1);
    if (!in_array(w, x, num))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    while (active_at(w, id) && w->tile_type[id] == (uint16_t)TR_TILE_CAT_TAIL) {
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_CS_EXCEPTION;
        id = tr_tile_id(w, x, num);
    }
    num = cs_add(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_sub(num, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, num);
    id_up = tr_tile_id(w, x, cs_sub(num, 1));
    if (w->state[id].frame_x == 90 && active_at(w, id_up)
        && tr_tile_sets_main_tile_cut((int32_t)w->tile_type[id_up])) {
        /* WorldGen.cs 42573. GrowCatTail KillTile is full drops. */
        rc = tr_worldgen_kill_tile(sim, x, cs_sub(num, 1));
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if (active_at(w, id_up))
        return TR_WG_OK;

    if (w->state[id].frame_x == 0) {
        w->state[id].frame_x = 18;
        rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
        if (rc < 0)
            return rc;
    } else if (w->state[id].frame_x == 18) {
        w->state[id].frame_x = (int16_t)cs_mul(18,
            tr_rng_next_range(&sim->gen_rand, 2, 5, SITE_WP_GROW_BRANCH));
        w->state[id_up].bits |= TR_STATE_ACTIVE;
        w->tile_type[id_up] = (uint16_t)TR_TILE_CAT_TAIL;
        w->state[id_up].frame_x = 90;
        w->state[id_up].frame_y = w->state[id].frame_y;
        set_half(w, id_up, 0);
        set_slope(w, id_up, 0);
        copy_paint_and_coating(w, id_up, id);
        rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
        if (rc < 0)
            return rc;
    } else if (w->state[id].frame_x == 90) {
        if (w->liquid[id_up].amount == 0) {
            int32_t up2 = cs_sub(num, 2);
            size_t id_up2;
            int wet;

            if (!in_array(w, x, up2) || !in_array(w, x, cs_add(num, 1))
                || !in_array(w, x, cs_add(num, 2)))
                return TR_WG_CS_EXCEPTION;
            id_up2 = tr_tile_id(w, x, up2);
            wet = w->liquid[id].amount > 0
                || w->liquid[tr_tile_id(w, x, cs_add(num, 1))].amount > 0
                || w->liquid[tr_tile_id(w, x, cs_add(num, 2))].amount > 0;
            if (!active_at(w, id_up2) && wet
                && tr_rng_next_max(&sim->gen_rand, 3, SITE_WP_GROW_HEAD)
                   == 0) {
                w->state[id].frame_x = 108;
                w->state[id_up].bits |= TR_STATE_ACTIVE;
                w->tile_type[id_up] = (uint16_t)TR_TILE_CAT_TAIL;
                w->state[id_up].frame_x = 90;
                w->state[id_up].frame_y = w->state[id].frame_y;
                set_half(w, id_up, 0);
                set_slope(w, id_up, 0);
                copy_paint_and_coating(w, id_up, id);
                rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
                if (rc < 0)
                    return rc;
            } else {
                int32_t num2;

                num2 = tr_rng_next_max(&sim->gen_rand, 3, SITE_WP_GROW_HEAD);
                w->state[id].frame_x = (int16_t)cs_add(126, cs_mul(num2, 18));
                w->state[id_up].bits |= TR_STATE_ACTIVE;
                w->tile_type[id_up] = (uint16_t)TR_TILE_CAT_TAIL;
                w->state[id_up].frame_x = (int16_t)cs_add(180,
                                                         cs_mul(num2, 18));
                w->state[id_up].frame_y = w->state[id].frame_y;
                set_half(w, id_up, 0);
                set_slope(w, id_up, 0);
                copy_paint_and_coating(w, id_up, id);
                rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
                if (rc < 0)
                    return rc;
            }
        } else {
            w->state[id].frame_x = 108;
            w->state[id_up].bits |= TR_STATE_ACTIVE;
            w->tile_type[id_up] = (uint16_t)TR_TILE_CAT_TAIL;
            w->state[id_up].frame_x = 90;
            w->state[id_up].frame_y = w->state[id].frame_y;
            set_half(w, id_up, 0);
            set_slope(w, id_up, 0);
            copy_paint_and_coating(w, id_up, id);
            rc = tr_worldgen_square_tile_frame(sim, x, num, 1);
            if (rc < 0)
                return rc;
        }
    }
    rc = tr_worldgen_square_tile_frame(sim, x, cs_sub(num, 1), 0);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 42081-42128 PlaceBamboo. 1 placed, 0 not. */
int tr_worldgen_place_bamboo(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t num = 2;
    int32_t num2 = 5;
    int32_t num3;
    int32_t water_depth;
    int32_t num4;
    int32_t i;
    size_t id;
    size_t id_dn;
    uint16_t t2;
    int rc;
    int st;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    /* WorldGen.cs 42083: Next(1, 21) is drawn before the wall/type rejects. */
    num3 = tr_rng_next_range(&sim->gen_rand, 1, 21, SITE_WP_BAMBOO_LEN);
    if (!in_array(w, x, y) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (w->wall_type[id] > 0 && (double)y <= sim->main_world_surface)
        return 0;
    if (active_at(w, id) && w->tile_type[id] == (uint16_t)TR_TILE_MINECART)
        return 0;
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    t2 = w->tile_type[id_dn];
    if (t2 != (uint16_t)TR_TILE_BAMBOO && t2 != (uint16_t)TR_TILE_JUNGLE_GRASS)
        return 0;
    rc = get_water_depth(sim, x, y, &water_depth);
    if (rc != TR_WG_OK)
        return rc;
    if (water_depth < num || water_depth > num2)
        return 0;
    rc = count_growing_plant_tiles(sim, x, y, 5, TR_TILE_BAMBOO, &num4);
    if (rc != TR_WG_OK)
        return rc;
    i = 1;
    if (t2 == (uint16_t)TR_TILE_BAMBOO) {
        int32_t div;

        while (1) {
            st = tr_worldgen_solid_tile(sim, x, cs_add(y, i), 0);
            if (st < 0)
                return st;
            if (st)
                break;
            i = cs_add(i, 1);
            if (i > max_y(sim))
                break;
        }
        div = tr_rng_next_range(&sim->gen_rand, 1, 21, SITE_WP_BAMBOO_DIV);
        if (cs_add(i, num4 / div) > num3)
            return 0;
    } else {
        num4 = cs_add(num4, 25);
    }
    num4 = cs_add(num4, cs_mul(i, 2));
    if (num4 > tr_rng_next_range(&sim->gen_rand, 40, 61, SITE_WP_BAMBOO_DENS))
        return 0;
    id = tr_tile_id(w, x, y);
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_BAMBOO;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    set_slope(w, id, 0);
    set_half(w, id, 0);
    rc = tr_worldgen_square_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    return 1;
}

/* WorldGen.cs 42508-42549 GrowCheckSeaweed. */
int tr_worldgen_grow_check_seaweed(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t max_value = 1;
    size_t id;
    size_t id_up;
    size_t id_up2;
    size_t id_up3;
    int rc;
    int st;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, x, y) || !in_array(w, x, cs_sub(y, 1)))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    id_up = tr_tile_id(w, x, cs_sub(y, 1));
    /* WorldGen.cs 42514: (type 549 && liquid < 200) || above.liquid < 200 */
    if ((w->tile_type[id] == (uint16_t)TR_TILE_SEAWEED
         && w->liquid[id].amount < 200)
        || w->liquid[id_up].amount < 200) {
        if (active_at(w, id) && w->tile_type[id] == (uint16_t)TR_TILE_SEAWEED
            && tr_rng_next_max(&sim->gen_rand, 2, SITE_WP_SEAWEED_KILL) == 0) {
            /* WorldGen.cs 42516. GrowCheckSeaweed KillTile is full drops. */
            rc = tr_worldgen_kill_tile(sim, x, y);
            if (rc == TR_WG_CS_EXCEPTION)
                rc = TR_WG_OK;
            if (rc < 0)
                return rc;
        }
        return TR_WG_OK;
    }
    if (!in_array(w, x, cs_sub(y, 2)) || !in_array(w, x, cs_sub(y, 3)))
        return TR_WG_CS_EXCEPTION;
    id_up2 = tr_tile_id(w, x, cs_sub(y, 2));
    id_up3 = tr_tile_id(w, x, cs_sub(y, 3));
    /* WorldGen.cs 42522: Next(maxValue=1) is always 0, still drawn. */
    if (active_at(w, id_up) || active_at(w, id_up2)
        || tr_rng_next_max(&sim->gen_rand, max_value, SITE_WP_SEAWEED_TRY) != 0
        || w->liquid[id_up2].amount != 255
        || w->liquid[id_up3].amount != 255)
        return TR_WG_OK;
    {
        int32_t num = 17;
        int32_t num2 = 4;
        int32_t num3 = 30;
        int32_t num4 = 0;
        int32_t i;
        int32_t jj;
        int32_t k;
        int32_t placed;

        for (i = cs_sub(x, num2); i <= cs_add(x, num2); i = cs_add(i, 1)) {
            for (jj = y; jj <= cs_add(y, cs_mul(num2, 3));
                 jj = cs_add(jj, 1)) {
                size_t nid;

                if (!in_array(w, i, jj))
                    return TR_WG_CS_EXCEPTION;
                nid = tr_tile_id(w, i, jj);
                if (active_at(w, nid)
                    && w->tile_type[nid] == (uint16_t)TR_TILE_SEAWEED) {
                    num4 = cs_add(num4, 1);
                    if (num4 > num3)
                        return TR_WG_OK;
                }
            }
        }
        for (k = y; ; k = cs_add(k, 1)) {
            if (k >= cs_sub(max_y(sim), TR_WG_WATER_PLANT_EDGE))
                break;
            st = tr_worldgen_solid_tile(sim, x, k, 0);
            if (st < 0)
                return st;
            if (st)
                break;
        }
        if (cs_sub(k, y) < cs_sub(num,
                tr_rng_next_max(&sim->gen_rand, 20, SITE_WP_SEAWEED_H))) {
            placed = tr_worldgen_place_tile(sim, x, cs_sub(y, 1),
                                            TR_TILE_SEAWEED, true, false, -1,
                                            0);
            if (placed < 0)
                return placed;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 42732-42813 CheckLilyPad. */
int tr_worldgen_check_lily_pad(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t num;
    int32_t my;
    int32_t type;
    int32_t num2;
    size_t id;
    size_t id_up;
    size_t id_dn;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    my = max_y(sim);
    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (liquid_type_at(w, id) != 0) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        return rc < 0 ? rc : TR_WG_OK;
    }
    num = y;
    while (1) {
        size_t nid;
        int32_t nt;

        if (num >= cs_sub(my, TR_WG_WATER_PLANT_EDGE))
            break;
        if (!in_array(w, x, num))
            return TR_WG_CS_EXCEPTION;
        nid = tr_tile_id(w, x, num);
        nt = (int32_t)w->tile_type[nid];
        if (!open_or_nonsolid(sim, nid, nt))
            break;
        num = cs_add(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_OK;
    }
    if (!in_array(w, x, num))
        return TR_WG_CS_EXCEPTION;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, num)];
    num2 = lily_pad_style(type);
    if (num2 >= 0) {
        if (num2 != (int32_t)w->state[id].frame_y)
            w->state[id].frame_y = (int16_t)num2;
        if (!in_array(w, x, cs_sub(y, 1)))
            return TR_WG_CS_EXCEPTION;
        id_up = tr_tile_id(w, x, cs_sub(y, 1));
        /* WorldGen.cs 42770-42806. */
        if (w->liquid[id_up].amount > 0 && !active_at(w, id_up)) {
            w->state[id_up].bits |= TR_STATE_ACTIVE;
            w->tile_type[id_up] = (uint16_t)TR_TILE_LILY_PAD;
            w->state[id_up].frame_x = w->state[id].frame_x;
            w->state[id_up].frame_y = w->state[id].frame_y;
            set_half(w, id_up, 0);
            set_slope(w, id_up, 0);
            w->state[id].bits &= ~TR_STATE_ACTIVE;
            w->tile_type[id] = 0;
            rc = tr_worldgen_square_tile_frame(sim, x, cs_sub(y, 1), 0);
            if (rc < 0)
                return rc;
        } else {
            /* WorldGen.cs 42784-42785: still sitting in water, keep the pad. */
            if (w->liquid[id].amount != 0)
                return TR_WG_OK;
            /* Framing.GetTileSafely(x, y+1). OOB is a dummy inactive tile. */
            if (!in_array(w, x, cs_add(y, 1))) {
                /* Dummy tile is inactive: move down is a no-op write. */
                return TR_WG_OK;
            }
            id_dn = tr_tile_id(w, x, cs_add(y, 1));
            if (!active_at(w, id_dn)) {
                w->state[id_dn].bits |= TR_STATE_ACTIVE;
                w->tile_type[id_dn] = (uint16_t)TR_TILE_LILY_PAD;
                w->state[id_dn].frame_x = w->state[id].frame_x;
                w->state[id_dn].frame_y = w->state[id].frame_y;
                set_half(w, id_dn, 0);
                set_slope(w, id_dn, 0);
                w->state[id].bits &= ~TR_STATE_ACTIVE;
                w->tile_type[id] = 0;
                rc = tr_worldgen_square_tile_frame(sim, x, cs_add(y, 1), 0);
                if (rc < 0)
                    return rc;
            } else {
                int32_t dt = (int32_t)w->tile_type[id_dn];

                if (!tr_tile_sets_platforms(dt)
                    && (!table_solid(sim, dt) || table_solid_top(sim, dt))) {
                    rc = tr_worldgen_kill_tile_basic(sim, x, y);
                    if (rc == TR_WG_CS_EXCEPTION)
                        rc = TR_WG_OK;
                    if (rc < 0)
                        return rc;
                }
            }
        }
    } else {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 42369-42506 CheckCatTail. */
int tr_worldgen_check_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t my;
    int32_t type;
    int flag;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    my = max_y(sim);
    if (!in_array(w, x, j))
        return TR_WG_OK;
    num = j;
    flag = 0;
    num2 = num;
    while (1) {
        size_t nid;
        int32_t nt;

        if (num2 >= cs_sub(my, TR_WG_WATER_PLANT_EDGE))
            break;
        if (!in_array(w, x, num2))
            return TR_WG_OK;
        nid = tr_tile_id(w, x, num2);
        nt = (int32_t)w->tile_type[nid];
        if (!open_or_nonsolid(sim, nid, nt))
            break;
        if (active_at(w, nid) && nt != TR_TILE_CAT_TAIL)
            flag = 1;
        if (!active_at(w, nid))
            break;
        num2 = cs_add(num2, 1);
        if (!in_array(w, x, num2))
            return TR_WG_OK;
    }
    num = cs_sub(num2, 1);
    if (!in_array(w, x, num))
        return TR_WG_OK;
    while (in_array(w, x, num)
           && w->liquid[tr_tile_id(w, x, num)].amount > 0
           && num > TR_WG_WATER_PLANT_EDGE) {
        size_t nid = tr_tile_id(w, x, num);

        if ((active_at(w, nid) && w->tile_type[nid] != (uint16_t)TR_TILE_CAT_TAIL)
            || liquid_type_at(w, nid) != 0)
            flag = 1;
        num = cs_sub(num, 1);
        if (!in_array(w, x, num))
            return TR_WG_OK;
    }
    num = cs_add(num, 1);
    if (!in_array(w, x, num))
        return TR_WG_OK;
    num3 = num;
    num4 = TR_WG_CAT_TAIL_DISTANCE;
    if (cs_sub(num2, num3) > num4)
        flag = 1;
    if (!in_array(w, x, num2))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, num2)];
    num5 = cat_tail_style(type);
    if (!nactive_at(w, tr_tile_id(w, x, num2)))
        flag = 1;
    if (num5 < 0)
        flag = 1;
    num = cs_sub(num2, 1);
    if (in_array(w, x, num) && !active_at(w, tr_tile_id(w, x, num))) {
        int32_t num6;

        for (num6 = num; num6 >= num3; num6 = cs_sub(num6, 1)) {
            size_t nid;

            if (!in_array(w, x, num6))
                return TR_WG_OK;
            nid = tr_tile_id(w, x, num6);
            if (active_at(w, nid)
                && w->tile_type[nid] == (uint16_t)TR_TILE_CAT_TAIL) {
                num = num6;
                break;
            }
        }
    }
    while (in_array(w, x, num) && active_at(w, tr_tile_id(w, x, num))
           && w->tile_type[tr_tile_id(w, x, num)] == (uint16_t)TR_TILE_CAT_TAIL)
        num = cs_sub(num, 1);
    num = cs_add(num, 1);
    if (in_array(w, x, cs_sub(num2, 1))
        && w->liquid[tr_tile_id(w, x, cs_sub(num2, 1))].amount < 127
        && tr_rng_next_max(&sim->gen_rand, 4, SITE_WP_CHECK_CAT_DRY) == 0)
        flag = 1;
    if (in_array(w, x, num)
        && w->state[tr_tile_id(w, x, num)].frame_x >= 180
        && w->liquid[tr_tile_id(w, x, num)].amount > 127
        && tr_rng_next_max(&sim->gen_rand, 4, SITE_WP_CHECK_CAT_DROWN) == 0)
        flag = 1;
    if (in_array(w, x, num) && in_array(w, x, cs_sub(num2, 1))
        && w->state[tr_tile_id(w, x, num)].frame_x > 18) {
        int16_t fx_stem = w->state[tr_tile_id(w, x, cs_sub(num2, 1))].frame_x;
        int16_t fx_top = w->state[tr_tile_id(w, x, num)].frame_x;

        if (fx_stem < 36 || fx_stem > 72)
            flag = 1;
        else if (fx_top < 90)
            flag = 1;
        else if (fx_top >= 108 && fx_top <= 162)
            w->state[tr_tile_id(w, x, num)].frame_x = 90;
    }
    if (num2 > cs_add(num, 4) && in_array(w, x, cs_add(num, 4))
        && in_array(w, x, cs_add(num, 3))
        && w->liquid[tr_tile_id(w, x, cs_add(num, 4))].amount == 0
        && w->tile_type[tr_tile_id(w, x, cs_add(num, 3))]
           == (uint16_t)TR_TILE_CAT_TAIL)
        flag = 1;

    if (flag) {
        int32_t num7 = num3;
        int32_t ii;

        if (num < num3)
            num7 = num;
        num7 = cs_sub(num7, 4);
        for (ii = num7; ii <= num2; ii = cs_add(ii, 1)) {
            if (in_array(w, x, ii) && active_at(w, tr_tile_id(w, x, ii))
                && w->tile_type[tr_tile_id(w, x, ii)]
                   == (uint16_t)TR_TILE_CAT_TAIL) {
                /* WorldGen.cs 42486. CheckCatTail KillTile is full drops.
                 * GetItemDrops of 519 with frameY 90 draws genRand.Next(2). */
                rc = tr_worldgen_kill_tile(sim, x, ii);
                if (rc == TR_WG_CS_EXCEPTION)
                    rc = TR_WG_OK;
                if (rc < 0)
                    return rc;
                rc = tr_worldgen_square_tile_frame(sim, x, ii, 1);
                if (rc < 0)
                    return rc;
            }
        }
    } else {
        int32_t k;

        if (!in_array(w, x, num))
            return TR_WG_OK;
        if (num5 == (int32_t)w->state[tr_tile_id(w, x, num)].frame_y)
            return TR_WG_OK;
        for (k = num; k < num2; k = cs_add(k, 1)) {
            if (in_array(w, x, k) && active_at(w, tr_tile_id(w, x, k))
                && w->tile_type[tr_tile_id(w, x, k)]
                   == (uint16_t)TR_TILE_CAT_TAIL)
                w->state[tr_tile_id(w, x, k)].frame_y = (int16_t)num5;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 42130-42183 CheckBamboo. */
int tr_worldgen_check_bamboo(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id_dn;
    size_t id_up;
    size_t id;
    int num;
    int flag;
    int32_t num2;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    if (!active_at(w, id_dn)
        || (w->tile_type[id_dn] != (uint16_t)TR_TILE_JUNGLE_GRASS
            && w->tile_type[id_dn] != (uint16_t)TR_TILE_BAMBOO)) {
        /* WorldGen.cs 42136. Full KillTile (bamboo drops) outside worldgen. */
        rc = tr_worldgen_kill_tile(sim, x, y);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, x, y, 1);
        if (rc < 0)
            return rc;
        return TR_WG_OK;
    }
    if (!in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, y))
        return TR_WG_OK;
    id_up = tr_tile_id(w, x, cs_sub(y, 1));
    id = tr_tile_id(w, x, y);
    num = active_at(w, id_up) && w->tile_type[id_up] == (uint16_t)TR_TILE_BAMBOO;
    flag = active_at(w, id_dn) && w->tile_type[id_dn] == (uint16_t)TR_TILE_BAMBOO;
    num2 = (int32_t)w->state[id].frame_x / 18;
    w->state[id].frame_y = 0;
    if (num) {
        if (flag) {
            if (num2 < 5 || num2 > 14)
                w->state[id].frame_x = (int16_t)cs_mul(
                    tr_rng_next_range(&sim->gen_rand, 5, 15,
                                      SITE_WP_CHECK_BAMBOO),
                    18);
        } else if (num2 < 1 || num2 > 4) {
            w->state[id].frame_x = (int16_t)cs_mul(
                tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_WP_CHECK_BAMBOO),
                18);
        }
    } else if (flag) {
        if (num2 < 15 || num2 > 19)
            w->state[id].frame_x = (int16_t)cs_mul(
                tr_rng_next_range(&sim->gen_rand, 15, 20,
                                  SITE_WP_CHECK_BAMBOO),
                18);
    } else if (num2 != 0) {
        w->state[id].frame_x = 0;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 42232-42269 CheckUnderwaterPlant. */
int tr_worldgen_check_underwater_plant(tr_worldgen_sim_t *sim, uint16_t type,
                                       int32_t x, int32_t y)
{
    tr_world_t *w;
    int can;
    size_t id;
    size_t id_up;
    size_t id_dn;
    int num;
    int flag;
    int32_t num2;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    can = can_underwater_plant_grow_here(sim, type, x, y, 1);
    if (can < 0)
        return can;
    if (!can) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        rc = tr_worldgen_square_tile_frame(sim, x, y, 1);
        if (rc < 0)
            return rc;
        return TR_WG_OK;
    }
    if (!in_array(w, x, y) || !in_array(w, x, cs_sub(y, 1))
        || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    id_up = tr_tile_id(w, x, cs_sub(y, 1));
    id = tr_tile_id(w, x, y);
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    num = active_at(w, id_up) && w->tile_type[id_up] == type;
    flag = active_at(w, id_dn) && w->tile_type[id_dn] == type;
    num2 = (int32_t)w->state[id].frame_x / 18;
    w->state[id].frame_y = 0;
    if (num) {
        if (1 > num2 || num2 > 7)
            w->state[id].frame_x = (int16_t)cs_mul(
                tr_rng_next_range(&sim->gen_rand, 1, 8, SITE_WP_CHECK_UW), 18);
    } else if (flag) {
        if (7 > num2 || num2 > 12)
            w->state[id].frame_x = (int16_t)cs_mul(
                tr_rng_next_range(&sim->gen_rand, 7, 13, SITE_WP_CHECK_UW),
                18);
    } else if (num2 != 0) {
        w->state[id].frame_x = 0;
    }
    return TR_WG_OK;
}

int tr_worldgen_place_underwater_plant(tr_worldgen_sim_t *sim, uint16_t type,
                                       int32_t x, int32_t y)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    return place_underwater_plant(sim, type, x, y);
}
