#include "terraria/worldgen_underworld_helpers.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/checkpoint.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_ASH = 57,
    TR_TILE_OBSIDIAN = 56,
    TR_TILE_ASH_GRASS = 633,
    TR_TILE_ASH_TREE = 634,
    TR_TILE_TORCH = 4,
    TR_TILE_PLATFORM = 19,
    TR_TILE_CLOSED_DOOR = 10,
    TR_LIQUID_HONEY = 2,
    SITE_UW_TREE_H = 29100,
    SITE_UW_TREE_FRAME = 29101,
    SITE_UW_TREE_KIND = 29102,
    SITE_UW_TREE_RETRY = 29103,
    SITE_UW_TREE_BR = 29104,
    SITE_UW_TREE_BR2 = 29105,
    SITE_UW_TREE_ROOT = 29106,
    SITE_UW_TREE_L = 29107,
    SITE_UW_TREE_R = 29108,
    SITE_UW_TREE_BASE = 29109,
    SITE_UW_TREE_TOP = 29110,
    SITE_UW_HELL_BRICK = 29120,
    SITE_UW_HELL_BRICK2 = 29121,
    SITE_UW_HELL_STEP = 29122,
    SITE_UW_HELL_EXTRA = 29123,
    SITE_UW_TORCH_X = 29124,
    SITE_UW_TORCH_Y = 29125,
    SITE_UW_FURN_X = 29126,
    SITE_UW_FURN_Y = 29127,
    SITE_UW_FURN_STYLE = 29128,
    SITE_UW_FURN_DIR = 29129,
    SITE_UW_PIC_X = 29130,
    SITE_UW_PIC_Y = 29131,
    SITE_UW_PIC_KIND = 29132,
    SITE_UW_BAN_X = 29133,
    SITE_UW_BAN_Y = 29134,
    SITE_UW_BAN_KIND = 29135,
    SITE_UW_BAN_STYLE = 29136,
    SITE_UW_DRUNK_SIDE = 29137,
    SITE_UW_DRUNK_X = 29138,
    SITE_UW_HF_W = 29140,
    SITE_UW_HF_ROOM = 29141,
    SITE_UW_HF_Y = 29142,
    SITE_UW_HF_FLAG = 29143,
    SITE_UW_HF_DOOR = 29144,
    SITE_UW_HF_PLAT = 29145,
    SITE_UW_DOOR_FRAME = 29146,
    SITE_UW_FRAME = 29150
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

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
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
    uint32_t bits = w->state[id].bits;

    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static void set_liquid_type(tr_liquid_t *liq, uint8_t t)
{
    uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);

    liq->flags = (uint8_t)(rest | (uint8_t)(t & TR_LIQUID_TYPE_MASK));
}

static void liquid_lava(tr_liquid_t *liq, int on)
{
    if (on) {
        uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
        liq->flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_LAVA);
    } else {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~UINT8_C(1));
    }
}

static int tile_lava(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == TR_LIQUID_LAVA;
}

static int tile_honey(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == TR_LIQUID_HONEY;
}

static int tile_shimmer(const tr_world_t *w, size_t id)
{
    return liquid_type_at(w, id) == TR_LIQUID_SHIMMER;
}

static int is_solid_type(const tr_worldgen_sim_t *sim, int32_t type)
{
    int v;

    if (type < 0)
        return 0;
    v = tr_worldgen_tile_solid(sim, type);
    if (v < 0)
        return tr_worldgen_tbl_solid(type);
    return v;
}

static int is_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= sim->tile_solid_top_len)
        return tr_worldgen_tbl_solid_top(type);
    return sim->tile_solid_top[type] != 0;
}

static int nactive_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return nactive_at(w, tr_tile_id(w, x, y));
}

static int active_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return active_at(w, tr_tile_id(w, x, y));
}

static int can_fall_through(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (w->liquid[id].amount != 0)
        return 0;
    if (!nactive_at(w, id))
        return 1;
    type = (int32_t)w->tile_type[id];
    if (!is_solid_type(sim, type))
        return 1;
    if (is_solid_top(sim, type))
        return 1;
    return 0;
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

/* WorldGen.cs 20086 / 20315 / 20420: after the center Next, drunk/remix
 * replace x with an edge roll. Next(2)==0 is left [50, num). */
static int maybe_drunk_hell_x(tr_worldgen_sim_t *sim, int32_t num, int32_t *x)
{
    int32_t roll;
    int32_t lo;
    int32_t hi;
    int rc;

    if (!sim->identity.drunk && !sim->identity.remix)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_UW_DRUNK_SIDE, &roll);
    if (rc != TR_WG_OK)
        return rc;
    if (roll == 0) {
        lo = 50;
        hi = num;
    } else {
        lo = cs_sub(max_x(sim), num);
        hi = cs_sub(max_x(sim), 50);
    }
    if (lo > hi)
        return TR_WG_ERR_RANGE;
    return next_range_or_throw(&sim->gen_rand, lo, hi, SITE_UW_DRUNK_X, x);
}

static int is_tree_trunk(int32_t type)
{
    switch (type) {
    case 5:
    case 72:
    case 583:
    case 584:
    case 585:
    case 586:
    case 587:
    case 588:
    case 589:
    case 596:
    case 616:
    case 634:
        return 1;
    default:
        return 0;
    }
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

static int is_beam(int32_t type)
{
    return type == 124 || type == 561 || type == 574 || type == 575
        || type == 576 || type == 577 || type == 578;
}

static int is_no_attach(int32_t type)
{
    switch (type) {
    case 3:
    case 4:
    case 10:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 27:
    case 50:
    case 86:
    case 87:
    case 88:
    case 89:
    case 90:
    case 91:
    case 92:
    case 93:
    case 94:
    case 95:
    case 96:
    case 97:
    case 98:
    case 99:
    case 101:
    case 102:
    case 110:
    case 114:
        return 1;
    default:
        return 0;
    }
}

static int is_tile_table(int32_t type)
{
    switch (type) {
    case 14:
    case 18:
    case 19:
    case 87:
    case 88:
    case 101:
    case 114:
    case 469:
        return 1;
    default:
        return 0;
    }
}

static int is_obsidian_kill(int32_t type)
{
    /* Main.tileObsidianKill. Liquid.cs 998/1041. */
    return tr_tile_sets_main_tile_obsidian_kill(type);
}


static int is_container(int32_t type)
{
    return type == 21 || type == 467 || type == 88;
}


static void tiles_ignore_water(tr_worldgen_sim_t *sim, int ignore)
{
    /* Liquid.cs 45-50. */
    if (sim->tile_solid_len > 546) {
        sim->tile_solid[138] = ignore ? 0 : 1;
        sim->tile_solid[484] = ignore ? 0 : 1;
        sim->tile_solid[546] = ignore ? 0 : 1;
    }
}

static int shimmer_pos(const tr_worldgen_sim_t *sim, double *ox, double *oy)
{
    if (sim == NULL || ox == NULL || oy == NULL)
        return TR_WG_ERR_INVAL;
    *ox = sim->shimmer_position.x;
    *oy = sim->shimmer_position.y;
    return TR_WG_OK;
}

static int shimmer_remove_water(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 22077-22093. */
    tr_world_t *w = sim->world;
    double sx;
    double sy;
    int32_t num = 150;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;
    int32_t j;
    int rc;

    if (!sim->generating_world)
        return TR_WG_OK;
    rc = shimmer_pos(sim, &sx, &sy);
    if (rc != TR_WG_OK)
        return rc;
    num2 = cs_sub(tr_f64_to_i32(sx), num);
    num3 = cs_add(tr_f64_to_i32(sx), num);
    num4 = cs_sub(tr_f64_to_i32(sy), num);
    num5 = cs_add(tr_f64_to_i32(sy), num / 2);
    for (i = num4; i <= num5; i = cs_add(i, 1)) {
        for (j = num2; j <= num3; j = cs_add(j, 1)) {
            double dx;
            double dy;
            int32_t dist;

            if (!tr_worldgen_in_world_sim(sim, j, i, 0))
                continue;
            dx = (double)(j - tr_f64_to_i32(sx));
            if (dx < 0.0)
                dx = -dx;
            dy = (double)(i - tr_f64_to_i32(sy));
            if (dy < 0.0)
                dy = -dy;
            dist = tr_f64_to_i32(sqrt(dx * dx + dy * dy));
            if (dist < num && !tile_shimmer(w, tr_tile_id(w, j, i)))
                w->liquid[tr_tile_id(w, j, i)].amount = 0;
        }
    }
    return TR_WG_OK;
}

static int square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int reset_frame);
static int resets_half_brick_placement_attempt(int32_t num);

static int place_merge_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int32_t merge_tile)
{
    /* Liquid.cs 1022/1084: PlaceTile then SquareTileFrame. PlaceTile also
     * SquareTileFrame. Each center TileFrame(resetFrame=true) draws
     * genRand.Next(0, 3) (WorldGen.cs 61535) when skip-framing is off.
     * Types 56/57 now route through tr_worldgen_tile_frame. */
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    /* WorldGen.PlaceTile 42988-42991 then SquareTileFrame. Old frames -1 skip
     * the 64381 cardinal reframe (right then down). Zeroing to 0,0 matches
     * C# so lava-contact AddWater order matches b030 Main.liquid. */
    if (resets_half_brick_placement_attempt(merge_tile)
        && (!active_at(w, id)
            || !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))) {
        set_half(w, id, 0);
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    set_active(w, id, 1);
    w->tile_type[id] = (uint16_t)merge_tile;
    rc = square_tile_frame(sim, x, y, 1);
    if (rc != TR_WG_OK)
        return rc;
    return square_tile_frame(sim, x, y, 1);
}

static int liquid_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int this_type);

static int lava_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* Liquid.cs 1160-1171. */
    int32_t i;
    int32_t j;

    if (!sim->identity.remix && sim->generating_world) {
        int found = 0;
        int32_t a;
        int32_t b;

        for (a = cs_sub(x, 3); a <= cs_add(x, 3); a = cs_add(a, 1)) {
            for (b = cs_sub(y, 3); b <= cs_add(y, 3); b = cs_add(b, 1)) {
                if (tr_worldgen_in_world_sim(sim, a, b, 0)
                    && (sim->world->wall_type[tr_tile_id(sim->world, a, b)]
                            == 187u
                        || sim->world->wall_type[tr_tile_id(sim->world, a, b)]
                            == 216u))
                    found = 1;
            }
        }
        if (found) {
            for (i = cs_sub(x, 3); i <= cs_add(x, 3); i = cs_add(i, 1)) {
                for (j = cs_sub(y, 3); j <= cs_add(y, 3); j = cs_add(j, 1)) {
                    if (in_array(sim->world, i, j))
                        liquid_lava(&sim->world->liquid[tr_tile_id(sim->world, i, j)],
                                    1);
                }
            }
        }
    }
    return liquid_check(sim, x, y, 1);
}

static int honey_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    return liquid_check(sim, x, y, 2);
}

static int shimmer_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    return liquid_check(sim, x, y, 3);
}

static void get_liquid_merge_types(int this_type, int *merge_tile, int *merge_type,
                                   int water_n, int lava_n, int honey_n,
                                   int shimmer_n)
{
    /* Liquid.cs 1091-1158. */
    *merge_tile = 56;
    *merge_type = this_type;
    if (this_type != 0 && water_n) {
        if (this_type == 1)
            *merge_tile = 56;
        else if (this_type == 2)
            *merge_tile = 229;
        else if (this_type == 3)
            *merge_tile = 659;
        *merge_type = 0;
    }
    if (this_type != 1 && lava_n) {
        if (this_type == 0)
            *merge_tile = 56;
        else if (this_type == 2)
            *merge_tile = 230;
        else if (this_type == 3)
            *merge_tile = 659;
        *merge_type = 1;
    }
    if (this_type != 2 && honey_n) {
        if (this_type == 0)
            *merge_tile = 229;
        else if (this_type == 1)
            *merge_tile = 230;
        else if (this_type == 3)
            *merge_tile = 659;
        *merge_type = 2;
    }
    if (this_type != 3 && shimmer_n) {
        *merge_tile = 659;
        *merge_type = 3;
    }
}

static int liquid_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int this_type)
{
    /* Liquid.cs 961-1088. */
    tr_world_t *w = sim->world;
    size_t id_l;
    size_t id_r;
    size_t id_u;
    size_t id_d;
    size_t id;
    int32_t st;
    int rc;

    st = tr_worldgen_solid_tile(sim, x, y, 0);
    if (st < 0)
        return st;
    if (st)
        return TR_WG_OK;
    if (!in_array(w, cs_sub(x, 1), y) || !in_array(w, cs_add(x, 1), y)
        || !in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_ERR_RANGE;
    id_l = tr_tile_id(w, cs_sub(x, 1), y);
    id_r = tr_tile_id(w, cs_add(x, 1), y);
    id_u = tr_tile_id(w, x, cs_sub(y, 1));
    id_d = tr_tile_id(w, x, cs_add(y, 1));
    id = tr_tile_id(w, x, y);
    if ((w->liquid[id_l].amount > 0 && liquid_type_at(w, id_l) != this_type)
        || (w->liquid[id_r].amount > 0 && liquid_type_at(w, id_r) != this_type)
        || (w->liquid[id_u].amount > 0 && liquid_type_at(w, id_u) != this_type)) {
        int num = 0;
        int merge_tile;
        int merge_type;
        int water_n;
        int lava_n;
        int honey_n;
        int shimmer_n;

        if (liquid_type_at(w, id_l) != this_type) {
            num += (int)w->liquid[id_l].amount;
            w->liquid[id_l].amount = 0;
        }
        if (liquid_type_at(w, id_r) != this_type) {
            num += (int)w->liquid[id_r].amount;
            w->liquid[id_r].amount = 0;
        }
        if (liquid_type_at(w, id_u) != this_type) {
            num += (int)w->liquid[id_u].amount;
            w->liquid[id_u].amount = 0;
        }
        water_n = liquid_type_at(w, id_l) == 0 || liquid_type_at(w, id_r) == 0
            || liquid_type_at(w, id_u) == 0;
        lava_n = tile_lava(w, id_l) || tile_lava(w, id_r) || tile_lava(w, id_u);
        honey_n = tile_honey(w, id_l) || tile_honey(w, id_r) || tile_honey(w, id_u);
        shimmer_n = tile_shimmer(w, id_l) || tile_shimmer(w, id_r)
            || tile_shimmer(w, id_u);
        get_liquid_merge_types(this_type, &merge_tile, &merge_type, water_n,
                               lava_n, honey_n, shimmer_n);
        if (num < 24 || merge_type == this_type)
            return TR_WG_OK;
        if (active_at(w, id) && is_obsidian_kill((int32_t)w->tile_type[id])) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
        if (!active_at(w, id)) {
            w->liquid[id].amount = 0;
            if (this_type == 1)
                liquid_lava(&w->liquid[id], 0);
            else if (this_type == 2)
                set_liquid_type(&w->liquid[id], 0);
            else if (this_type == 3)
                set_liquid_type(&w->liquid[id], 0);
            rc = place_merge_tile(sim, x, y, merge_tile);
            if (rc != TR_WG_OK)
                return rc;
        }
        return TR_WG_OK;
    }
    if (w->liquid[id_d].amount <= 0 || liquid_type_at(w, id_d) == this_type)
        return TR_WG_OK;
    {
        int flag = 0;
        int merge_tile;
        int merge_type;

        if (active_at(w, id) && is_container((int32_t)w->tile_type[id])
            && !is_container((int32_t)w->tile_type[id_d]))
            flag = 1;
        if (this_type != 0 && active_at(w, id_d)
            && tr_tile_sets_main_tile_cut((int32_t)w->tile_type[id_d])) {
            /* Liquid.cs 1036-1037. */
            rc = tr_worldgen_kill_tile_basic(sim, x, cs_add(y, 1));
            if (rc < 0)
                return rc;
        } else if (active_at(w, id_d) && is_obsidian_kill((int32_t)w->tile_type[id_d])) {
            rc = tr_worldgen_kill_tile_basic(sim, x, cs_add(y, 1));
            if (rc < 0)
                return rc;
        }
        if (!(!active_at(w, id_d) || flag))
            return TR_WG_OK;
        if (w->liquid[id].amount < 24) {
            w->liquid[id].amount = 0;
            set_liquid_type(&w->liquid[id], 0);
            return TR_WG_OK;
        }
        get_liquid_merge_types(this_type, &merge_tile, &merge_type,
                               liquid_type_at(w, id_d) == 0, tile_lava(w, id_d),
                               tile_honey(w, id_d), tile_shimmer(w, id_d));
        w->liquid[id].amount = 0;
        if (this_type == 1)
            liquid_lava(&w->liquid[id], 0);
        else
            set_liquid_type(&w->liquid[id], 0);
        w->liquid[id_d].amount = 0;
        rc = place_merge_tile(sim, x, cs_add(y, 1), merge_tile);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int attempt_move_lava(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int has_lava)
{
    tr_world_t *w = sim->world;

    if (!in_array(w, cs_sub(x, 1), y) || !in_array(w, cs_add(x, 1), y)
        || !in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_ERR_RANGE;
    if (w->liquid[tr_tile_id(w, cs_sub(x, 1), y)].amount > 0
        && tile_lava(w, tr_tile_id(w, cs_sub(x, 1), y)) != has_lava)
        return lava_check(sim, has_lava ? x : cs_sub(x, 1), y);
    if (w->liquid[tr_tile_id(w, cs_add(x, 1), y)].amount > 0
        && tile_lava(w, tr_tile_id(w, cs_add(x, 1), y)) != has_lava)
        return lava_check(sim, has_lava ? x : cs_add(x, 1), y);
    if (w->liquid[tr_tile_id(w, x, cs_sub(y, 1))].amount > 0
        && tile_lava(w, tr_tile_id(w, x, cs_sub(y, 1))) != has_lava)
        return lava_check(sim, x, has_lava ? y : cs_sub(y, 1));
    if (w->liquid[tr_tile_id(w, x, cs_add(y, 1))].amount > 0
        && tile_lava(w, tr_tile_id(w, x, cs_add(y, 1))) != has_lava)
        return lava_check(sim, x, has_lava ? y : cs_add(y, 1));
    return TR_WG_OK;
}

static int attempt_move_honey(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int has_honey)
{
    tr_world_t *w = sim->world;

    if (!in_array(w, cs_sub(x, 1), y) || !in_array(w, cs_add(x, 1), y)
        || !in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_ERR_RANGE;
    if (w->liquid[tr_tile_id(w, cs_sub(x, 1), y)].amount > 0
        && tile_honey(w, tr_tile_id(w, cs_sub(x, 1), y)) != has_honey)
        return honey_check(sim, has_honey ? x : cs_sub(x, 1), y);
    if (w->liquid[tr_tile_id(w, cs_add(x, 1), y)].amount > 0
        && tile_honey(w, tr_tile_id(w, cs_add(x, 1), y)) != has_honey)
        return honey_check(sim, has_honey ? x : cs_add(x, 1), y);
    if (w->liquid[tr_tile_id(w, x, cs_sub(y, 1))].amount > 0
        && tile_honey(w, tr_tile_id(w, x, cs_sub(y, 1))) != has_honey)
        return honey_check(sim, x, has_honey ? y : cs_sub(y, 1));
    if (w->liquid[tr_tile_id(w, x, cs_add(y, 1))].amount > 0
        && tile_honey(w, tr_tile_id(w, x, cs_add(y, 1))) != has_honey)
        return honey_check(sim, x, has_honey ? y : cs_add(y, 1));
    return TR_WG_OK;
}

static int attempt_move_shimmer(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int has_shimmer)
{
    tr_world_t *w = sim->world;

    if (!in_array(w, cs_sub(x, 1), y) || !in_array(w, cs_add(x, 1), y)
        || !in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_ERR_RANGE;
    if (w->liquid[tr_tile_id(w, cs_sub(x, 1), y)].amount > 0
        && tile_shimmer(w, tr_tile_id(w, cs_sub(x, 1), y)) != has_shimmer)
        return shimmer_check(sim, has_shimmer ? x : cs_sub(x, 1), y);
    if (w->liquid[tr_tile_id(w, cs_add(x, 1), y)].amount > 0
        && tile_shimmer(w, tr_tile_id(w, cs_add(x, 1), y)) != has_shimmer)
        return shimmer_check(sim, has_shimmer ? x : cs_add(x, 1), y);
    if (w->liquid[tr_tile_id(w, x, cs_sub(y, 1))].amount > 0
        && tile_shimmer(w, tr_tile_id(w, x, cs_sub(y, 1))) != has_shimmer)
        return shimmer_check(sim, x, has_shimmer ? y : cs_sub(y, 1));
    if (w->liquid[tr_tile_id(w, x, cs_add(y, 1))].amount > 0
        && tile_shimmer(w, tr_tile_id(w, x, cs_add(y, 1))) != has_shimmer)
        return shimmer_check(sim, x, has_shimmer ? y : cs_add(y, 1));
    return TR_WG_OK;
}

static int settle_water_at(tr_worldgen_sim_t *sim, int32_t origin_x,
                           int32_t origin_y)
{
    /* Liquid.cs 111-224. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num2;
    int has_lava;
    int has_honey;
    int has_shimmer;
    int num3;
    uint8_t b;
    int flag3;
    int rc;

    if (!in_array(w, origin_x, origin_y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, origin_x, origin_y);
    tiles_ignore_water(sim, 1);
    if (w->liquid[id].amount == 0) {
        tiles_ignore_water(sim, 0);
        return TR_WG_OK;
    }
    num = origin_x;
    num2 = origin_y;
    has_lava = tile_lava(w, id);
    has_honey = tile_honey(w, id);
    has_shimmer = tile_shimmer(w, id);
    num3 = (int)w->liquid[id].amount;
    b = (uint8_t)liquid_type_at(w, id);
    w->liquid[id].amount = 0;
    flag3 = 1;
    while (1) {
        int flag4 = 0;
        int num4;
        int num5;
        int num6;
        int num7;
        int flag5;
        int flag6;
        int flag7;

        while (num2 < cs_sub(max_y(sim), 5)
               && in_array(w, num, cs_add(num2, 1))
               && w->liquid[tr_tile_id(w, num, cs_add(num2, 1))].amount == 0
               && can_fall_through(sim, num, cs_add(num2, 1))) {
            num2 = cs_add(num2, 1);
            flag4 = 1;
            flag3 = 0;
        }
        if (sim->gen && flag4 && !has_honey && !has_shimmer) {
            if (num2 > sim->water_line)
                b = 1;
        }
        num4 = -1;
        num5 = 0;
        num6 = -1;
        num7 = 0;
        flag5 = 0;
        flag6 = 0;
        flag7 = 0;
        while (1) {
            int32_t tx = cs_add(num, cs_mul(num5, num4));
            size_t tid;
            size_t tid2;
            size_t tid3;

            if (!in_array(w, tx, num2))
                return TR_WG_ERR_RANGE;
            tid = tr_tile_id(w, tx, num2);
            if (w->liquid[tid].amount == 0) {
                num6 = num4;
                num7 = num5;
            }
            if (num4 == -1 && tx < 5)
                flag6 = 1;
            else if (num4 == 1 && tx > cs_sub(max_x(sim), 5))
                flag5 = 1;
            if (!in_array(w, tx, cs_add(num2, 1)))
                return TR_WG_ERR_RANGE;
            tid2 = tr_tile_id(w, tx, cs_add(num2, 1));
            if (w->liquid[tid2].amount != 0 && w->liquid[tid2].amount != 255
                && liquid_type_at(w, tid2) == (int)b) {
                int num8 = 255 - (int)w->liquid[tid2].amount;

                if (num8 > num3)
                    num8 = num3;
                w->liquid[tid2].amount = (uint8_t)((int)w->liquid[tid2].amount + num8);
                num3 -= num8;
                if (num3 == 0)
                    break;
            }
            if (num2 < cs_sub(max_y(sim), 5)
                && w->liquid[tid2].amount == 0
                && can_fall_through(sim, tx, cs_add(num2, 1))) {
                flag7 = 1;
                break;
            }
            {
                int32_t nx = cs_add(num, cs_mul(cs_add(num5, 1), num4));

                if (!in_array(w, nx, num2))
                    return TR_WG_ERR_RANGE;
                tid3 = tr_tile_id(w, nx, num2);
                if ((w->liquid[tid3].amount != 0 && (!flag3 || num4 != 1))
                    || (nactive_at(w, tid3)
                        && is_solid_type(sim, (int32_t)w->tile_type[tid3])
                        && !is_solid_top(sim, (int32_t)w->tile_type[tid3]))) {
                    if (num4 == 1)
                        flag5 = 1;
                    else
                        flag6 = 1;
                }
            }
            if (flag6 && flag5)
                break;
            if (flag5) {
                num4 = -1;
                num5 = cs_add(num5, 1);
            } else if (flag6) {
                if (num4 == 1)
                    num5 = cs_add(num5, 1);
                num4 = 1;
            } else {
                if (num4 == 1)
                    num5 = cs_add(num5, 1);
                num4 = -num4;
            }
        }
        num = cs_add(num, cs_mul(num7, num6));
        if (num3 == 0 || !flag7)
            break;
        num2 = cs_add(num2, 1);
    }
    if (!in_array(w, num, num2))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, num, num2);
    w->liquid[id].amount = (uint8_t)num3;
    set_liquid_type(&w->liquid[id], b);
    if (w->liquid[id].amount > 0) {
        rc = attempt_move_lava(sim, num, num2, has_lava);
        if (rc != TR_WG_OK)
            return rc;
        rc = attempt_move_honey(sim, num, num2, has_honey);
        if (rc != TR_WG_OK)
            return rc;
        rc = attempt_move_shimmer(sim, num, num2, has_shimmer);
        if (rc != TR_WG_OK)
            return rc;
    }
    tiles_ignore_water(sim, 0);
    return TR_WG_OK;
}

int tr_worldgen_underworld_quick_water(tr_worldgen_sim_t *sim, int32_t verbose,
                                       int32_t min_y, int32_t maxy)
{
    /* Liquid.cs 79-109. */
    tr_wg_rng_scope("QuickWater");
    int32_t num;
    int32_t i;
    int rc;

    (void)verbose;
    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->gen) {
        rc = shimmer_remove_water(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (sim->tile_solid_len > 379)
        sim->tile_solid[379] = 1;
    tiles_ignore_water(sim, 1);
    if (min_y == -1)
        min_y = 3;
    if (maxy == -1)
        maxy = cs_sub(max_y(sim), 3);
    for (num = maxy; num >= min_y; num = cs_sub(num, 1)) {
        for (i = 4; i < cs_sub(max_x(sim), 4); i = cs_add(i, 1)) {
            if (!in_array(sim->world, i, num))
                return TR_WG_ERR_RANGE;
            if (sim->world->liquid[tr_tile_id(sim->world, i, num)].amount != 0) {
                rc = settle_water_at(sim, i, num);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    tiles_ignore_water(sim, 0);
    if (sim->gen) {
        rc = shimmer_remove_water(sim);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}


static int frame_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame);

static int check_tree_ash(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

int tr_worldgen_underworld_try_ash_tree(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y)
{
    /* WorldGen.cs 18547 case 634. Owner:
     * tr_worldgen_try_growing_tree_by_type / GrowTreeWithSettings 18589. */
    tr_wg_rng_scope("TryGrowingTreeByType");
    int grown = 0;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    return tr_worldgen_try_growing_tree_by_type(sim, 634, x, y, &grown);
}

static int platform_proper_top(int16_t frame_x)
{
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int top_edge_attach(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t sl;

    if (!in_array(w, i, j))
        return 1;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    if (!(is_solid_type(sim, type) || is_solid_top(sim, type)))
        return 0;
    sl = slope_at(w, id);
    if ((sl == 1 || sl == 2)
        && !(is_platform(type) && platform_proper_top(w->state[id].frame_x)))
        return 0;
    if (half_at(w, id) || actuated_at(w, id))
        return 0;
    return 1;
}

static int frame_platform(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    /* WorldGen.cs 60625-60767. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num4 = -1;
    int32_t num5 = -1;
    int32_t rx = 90;

    if (!in_array(w, i, j) || !in_array(w, cs_sub(i, 1), j)
        || !in_array(w, cs_add(i, 1), j)
        || !in_array(w, cs_sub(i, 1), cs_add(j, 1))
        || !in_array(w, cs_add(i, 1), cs_add(j, 1))
        || !in_array(w, cs_sub(i, 1), cs_sub(j, 1))
        || !in_array(w, cs_add(i, 1), cs_sub(j, 1)))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    num = (int32_t)w->tile_type[id];
    if (active_at(w, tr_tile_id(w, cs_sub(i, 1), j))) {
        uint16_t t = w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)];

        num5 = is_platform((int32_t)t) ? num : (int32_t)t;
    }
    if (active_at(w, tr_tile_id(w, cs_add(i, 1), j))) {
        uint16_t t = w->tile_type[tr_tile_id(w, cs_add(i, 1), j)];

        num4 = is_platform((int32_t)t) ? num : (int32_t)t;
    }
    if (num4 >= 0 && !is_solid_type(sim, num4))
        num4 = -1;
    if (num5 >= 0 && !is_solid_type(sim, num5))
        num5 = -1;
    if (num5 == num
        && half_at(w, tr_tile_id(w, cs_sub(i, 1), j)) != half_at(w, id))
        num5 = -1;
    if (num4 == num
        && half_at(w, tr_tile_id(w, cs_add(i, 1), j)) != half_at(w, id))
        num4 = -1;
    if (num5 != -1 && num5 != num && half_at(w, id))
        num5 = -1;
    if (num4 != -1 && num4 != num && half_at(w, id))
        num4 = -1;
    if (num5 == -1 && active_at(w, tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1)))
        && w->tile_type[tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1))] == (uint16_t)num
        && slope_at(w, tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1))) == 1)
        num5 = num;
    if (num4 == -1 && active_at(w, tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1)))
        && w->tile_type[tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1))] == (uint16_t)num
        && slope_at(w, tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1))) == 2)
        num4 = num;
    if (num5 == num && slope_at(w, tr_tile_id(w, cs_sub(i, 1), j)) == 2
        && num4 != num)
        num4 = -1;
    if (num4 == num && slope_at(w, tr_tile_id(w, cs_add(i, 1), j)) == 1
        && num5 != num)
        num5 = -1;
    if (slope_at(w, id) == 0) {
        if (num5 == num && num4 == num)
            rx = 0;
        else if (num5 == num && num4 == -1)
            rx = 18;
        else if (num5 == -1 && num4 == num)
            rx = 36;
        else if (num5 != num && num4 == num)
            rx = 54;
        else if (num5 == num && num4 != num)
            rx = 72;
        else if (num5 != num && num5 != -1 && num4 == -1)
            rx = 108;
        else if (num5 == -1 && num4 != num && num4 != -1)
            rx = 126;
        else
            rx = 90;
    }
    w->state[id].frame_x = (int16_t)rx;
    return TR_WG_OK;
}

static int check_torch(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 64477-64539. */
    tr_world_t *w = sim->world;
    size_t id;
    int16_t num = 0;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t tree = -1;
    int32_t tree2 = -1;
    int32_t tree3 = -1;
    int32_t tree4 = -1;
    int rc;

    if (!in_array(w, cs_sub(x, 1), cs_sub(y, 1))
        || !in_array(w, cs_add(x, 1), cs_add(y, 1)))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x >= 66)
        num = 66;
    if (active_xy(w, x, cs_add(y, 1))
        && ((is_platform((int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))])
             && top_edge_attach(sim, x, cs_add(y, 1)))
            || (!half_at(w, tr_tile_id(w, x, cs_add(y, 1)))
                && slope_at(w, tr_tile_id(w, x, cs_add(y, 1))) != 1
                && slope_at(w, tr_tile_id(w, x, cs_add(y, 1))) != 2)))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))];
    if (active_xy(w, cs_sub(x, 1), y)
        && (slope_at(w, tr_tile_id(w, cs_sub(x, 1), y)) == 0
            || (slope_at(w, tr_tile_id(w, cs_sub(x, 1), y)) % 2) != 1))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), y)];
    if (active_xy(w, cs_add(x, 1), y)
        && (slope_at(w, tr_tile_id(w, cs_add(x, 1), y)) == 0
            || (slope_at(w, tr_tile_id(w, cs_add(x, 1), y)) % 2) != 0))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), y)];
    if (active_xy(w, cs_sub(x, 1), cs_add(y, 1)))
        tree = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), cs_add(y, 1))];
    if (active_xy(w, cs_add(x, 1), cs_add(y, 1)))
        tree2 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), cs_add(y, 1))];
    if (active_xy(w, cs_sub(x, 1), cs_sub(y, 1)))
        tree3 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), cs_sub(y, 1))];
    if (active_xy(w, cs_add(x, 1), cs_sub(y, 1)))
        tree4 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), cs_sub(y, 1))];
    if (num2 >= 0 && is_solid_type(sim, num2)
        && (!is_no_attach(num2) || is_platform(num2)))
        w->state[id].frame_x = num;
    else if ((num3 >= 0 && is_solid_type(sim, num3) && !is_no_attach(num3))
             || (num3 >= 0 && is_beam(num3))
             || (is_tree_trunk(num3) && is_tree_trunk(tree3)
                 && is_tree_trunk(tree)))
        w->state[id].frame_x = (int16_t)(22 + num);
    else if ((num4 >= 0 && is_solid_type(sim, num4) && !is_no_attach(num4))
             || (num4 >= 0 && is_beam(num4))
             || (is_tree_trunk(num4) && is_tree_trunk(tree4)
                 && is_tree_trunk(tree2)))
        w->state[id].frame_x = (int16_t)(44 + num);
    else if (w->wall_type[id] > 0)
        w->state[id].frame_x = num;
    else {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static void set_tree_frame_num(tr_world_t *w, size_t id, int32_t fn, int16_t x0,
                               int16_t y0, int16_t y1, int16_t y2)
{
    if (fn == 0) {
        w->state[id].frame_x = x0;
        w->state[id].frame_y = y0;
    } else if (fn == 1) {
        w->state[id].frame_x = x0;
        w->state[id].frame_y = y1;
    } else {
        w->state[id].frame_x = x0;
        w->state[id].frame_y = y2;
    }
}

static int check_tree_ash(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 39165-39472, AshTreeGroundTest. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int flag;
    int flag2;
    int flag3;
    int32_t fn;
    int rc;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (in_array(w, cs_sub(x, 1), y) && active_xy(w, cs_sub(x, 1), y))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), y)];
    if (in_array(w, cs_add(x, 1), y) && active_xy(w, cs_add(x, 1), y))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), y)];
    if (in_array(w, x, cs_sub(y, 1)) && active_xy(w, x, cs_sub(y, 1)))
        num = (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))];
    if (in_array(w, x, cs_add(y, 1)) && active_xy(w, x, cs_add(y, 1)))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))];
    flag = num4 == TR_TILE_ASH_GRASS;
    flag2 = num3 == type;
    flag3 = num2 == type;
    if (!flag && num4 != type
        && ((frame_x == 0 && frame_y <= 130) || (frame_x == 22 && frame_y <= 130)
            || (frame_x == 44 && frame_y <= 130))) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc < 0)
            return rc;
    }
    if (w->state[id].frame_x >= 22 && w->state[id].frame_x <= 44
        && w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (!(w->state[id].frame_x == 22 && flag3)
                   && !(w->state[id].frame_x == 44 && flag2)) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
    } else if ((w->state[id].frame_x == 88 && w->state[id].frame_y >= 0
                && w->state[id].frame_y <= 44)
               || (w->state[id].frame_x == 66 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 130)
               || (w->state[id].frame_x == 110 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 110)
               || (w->state[id].frame_x == 132 && w->state[id].frame_y >= 0
                   && w->state[id].frame_y <= 176)) {
        if (flag3 && flag2)
            set_tree_frame_num(w, id, fn, 110, 66, 88, 110);
        else if (flag3)
            set_tree_frame_num(w, id, fn, 88, 0, 22, 44);
        else if (flag2)
            set_tree_frame_num(w, id, fn, 66, 66, 88, 110);
        else
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
    }
    if (w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176
        && (w->state[id].frame_x == 0 || w->state[id].frame_x == 66
            || w->state[id].frame_x == 88)) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
        if (!flag3 && !flag2)
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
        else if (!flag3)
            set_tree_frame_num(w, id, fn, 0, 132, 154, 176);
        else if (!flag2)
            set_tree_frame_num(w, id, fn, 66, 132, 154, 176);
        else
            set_tree_frame_num(w, id, fn, 88, 132, 154, 176);
    }
    {
        int16_t fx = w->state[id].frame_x;
        int16_t fy = w->state[id].frame_y;

        if ((fx == 66 && (fy == 0 || fy == 22 || fy == 44))
            || (fx == 44 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag2) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if ((fx == 88 && (fy == 66 || fy == 88 || fy == 110))
                   || (fx == 66 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag3) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if (num4 == -1) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (num != type && fy < 198
                   && ((fx != 22 && fx != 44) || fy < 132)) {
            if (flag3 || flag2) {
                if (num4 == type) {
                    if (flag3 && flag2)
                        set_tree_frame_num(w, id, fn, 132, 132, 154, 176);
                    else if (flag3)
                        set_tree_frame_num(w, id, fn, 132, 0, 22, 44);
                    else if (flag2)
                        set_tree_frame_num(w, id, fn, 132, 66, 88, 110);
                } else if (flag3 && flag2) {
                    set_tree_frame_num(w, id, fn, 154, 132, 154, 176);
                } else if (flag3) {
                    set_tree_frame_num(w, id, fn, 154, 0, 22, 44);
                } else if (flag2) {
                    set_tree_frame_num(w, id, fn, 154, 66, 88, 110);
                }
            } else {
                set_tree_frame_num(w, id, fn, 110, 0, 22, 44);
            }
        }
    }
    if ((w->state[id].frame_x != (int16_t)frame_x
         && w->state[id].frame_y != (int16_t)frame_y)
        && frame_x >= 0 && frame_y >= 0) {
        rc = frame_cell(sim, cs_sub(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, cs_add(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_sub(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_add(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int frame_cell_owned(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int reset_frame, int32_t type)
{
    tr_wg_rng_scope("TileFrame");
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    (void)reset_frame;
    id = tr_tile_id(w, i, j);
    /* WorldGen.cs 60259: skip before inactive reset and AddWater. */
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important(type))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        set_half(w, id, 0);
        {
            tr_tile_color_cache_t c = {0, 0, 0};

            tr_worldgen_use_block_colors(w, id, c);
        }
        set_slope(w, id, 0);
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
    type = (int32_t)w->tile_type[id];
    if (is_platform(type))
        return frame_platform(sim, i, j);
    if (type == TR_TILE_TORCH)
        return check_torch(sim, i, j);
    if (type == TR_TILE_ASH_TREE)
        return check_tree_ash(sim, i, j);
    return TR_WG_OK;
}

static int frame_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int rc;

    if (!(i > 5 && j > 5 && i < cs_sub(max_x(sim), 5)
          && j < cs_sub(max_y(sim), 5)))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    type = (int32_t)w->tile_type[id];
    /* HellFort still owns platform / torch / ash-tree Check*. Every other
     * SquareTileFrame cell is WorldGen.TileFrame (WorldGen.cs 59381-59389
     * and 60252-60277), including plants 61 (PlantCheck 59641) and hanging
     * moss 184. Do not run the skip/inactive/AddWater prefix first:
     * TileFrame already does, and a second AddWater on a liquid cell
     * over-kills later frames. */
    if (is_platform(type) || type == TR_TILE_TORCH || type == TR_TILE_ASH_TREE)
        return frame_cell_owned(sim, i, j, reset_frame, type);
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return TR_WG_OK;
    return rc;
}

static int square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int reset_frame)
{
    tr_wg_rng_scope("SquareTileFrame");
    int rc;

    rc = frame_cell(sim, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, cs_sub(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, i, cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, i, j, reset_frame);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, i, cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = frame_cell(sim, cs_add(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    return frame_cell(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

static int solid_tile2(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int v = tr_worldgen_solid_tile2(sim, x, y);

    if (v < 0)
        return 0;
    return v;
}

static void write_cell(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                       int16_t fx, int16_t fy)
{
    size_t id = tr_tile_id(w, x, y);

    set_active(w, id, 1);
    w->tile_type[id] = type;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}


static int place_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t style)
{
    /* WorldGen.cs 19794-19821. */
    tr_world_t *w = sim->world;
    int32_t num = style / 36;
    int32_t num2 = style % 36;
    int32_t num3 = 54 * num;
    int32_t num4 = 54 * num2;
    int32_t f0;
    int32_t f1;
    int32_t f2;
    int rc;

    if (!in_array(w, i, cs_sub(j, 2)) || !in_array(w, i, cs_add(j, 2)))
        return TR_WG_OK;
    if (!(nactive_xy(w, i, cs_sub(j, 2))
          && is_solid_type(sim,
                           (int32_t)w->tile_type[tr_tile_id(w, i, cs_sub(j, 2))])
          && tr_worldgen_solid_tile(sim, i, cs_add(j, 2), 0) > 0))
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_DOOR_FRAME, &f0);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_DOOR_FRAME, &f1);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_DOOR_FRAME, &f2);
    if (rc != TR_WG_OK)
        return rc;
    write_cell(w, i, cs_sub(j, 1), 10, (int16_t)(num3 + f0 * 18), (int16_t)num4);
    write_cell(w, i, j, 10, (int16_t)(num3 + f1 * 18), (int16_t)(num4 + 18));
    write_cell(w, i, cs_add(j, 1), 10, (int16_t)(num3 + f2 * 18),
               (int16_t)(num4 + 36));
    return TR_WG_OK;
}

static int place_3x2(tr_worldgen_sim_t *sim,
                     tr_worldgen_underworld_workspace_t *ws, int32_t x,
                     int32_t y, uint16_t type, int32_t style)
{
    /* WorldGen.cs 37033-37139. */
    tr_world_t *w = sim->world;
    int flag2 = 1;
    int32_t i;
    int32_t j;
    int16_t num2;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5 || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag2 = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag2 = 0;
    }
    if (type == 88) {
        int32_t cidx = -1;
        int crc;

        /* Chest.CreateChest. Owner: tr_worldgen_create_chest. */
        crc = tr_worldgen_create_chest(ws, cs_sub(x, 1), cs_sub(y, 1), -1,
                                       &cidx);
        if (crc != TR_WG_OK)
            return crc;
        if (cidx == -1)
            flag2 = 0;
    }
    if (!flag2)
        return TR_WG_OK;
    num2 = (int16_t)(54 * style);
    write_cell(w, cs_sub(x, 1), cs_sub(y, 1), type, num2, 0);
    write_cell(w, x, cs_sub(y, 1), type, (int16_t)(num2 + 18), 0);
    write_cell(w, cs_add(x, 1), cs_sub(y, 1), type, (int16_t)(num2 + 36), 0);
    write_cell(w, cs_sub(x, 1), y, type, num2, 18);
    write_cell(w, x, y, type, (int16_t)(num2 + 18), 18);
    write_cell(w, cs_add(x, 1), y, type, (int16_t)(num2 + 36), 18);
    return TR_WG_OK;
}

static int place_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    /* WorldGen.cs 31737-31760. bitwise & is both-sides. */
    tr_world_t *w = sim->world;
    int st;
    int up;
    int16_t num;

    if (!in_array(w, x, y) || !in_array(w, x, cs_sub(y, 1))
        || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    st = solid_tile2(sim, x, cs_add(y, 1));
    up = !active_at(w, tr_tile_id(w, x, cs_sub(y, 1)));
    if (!(st & up))
        return TR_WG_OK;
    num = (int16_t)(style * 40);
    write_cell(w, x, cs_sub(y, 1), type, 0, num);
    write_cell(w, x, y, type, 0, (int16_t)(num + 18));
    return TR_WG_OK;
}

static int place_2x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;

    if (!in_array(w, x, y) || !in_array(w, cs_add(x, 1), y)
        || !in_array(w, x, cs_add(y, 1))
        || !in_array(w, cs_add(x, 1), cs_add(y, 1)))
        return TR_WG_OK;
    if (solid_tile2(sim, x, cs_add(y, 1)) && solid_tile2(sim, cs_add(x, 1), cs_add(y, 1))
        && !active_at(w, tr_tile_id(w, x, y))
        && !active_at(w, tr_tile_id(w, cs_add(x, 1), y))) {
        write_cell(w, x, y, type, (int16_t)(36 * style), 0);
        write_cell(w, cs_add(x, 1), y, type, (int16_t)(36 * style + 18), 0);
    }
    return TR_WG_OK;
}

static int place_on_table_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t type, int32_t style)
{
    /* WorldGen.cs 30790-30820. */
    tr_world_t *w = sim->world;
    int flag = 0;

    if (!in_array(w, x, y) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    if (!active_at(w, tr_tile_id(w, x, y))
        && nactive_xy(w, x, cs_add(y, 1))
        && is_tile_table((int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))]))
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    set_active(w, tr_tile_id(w, x, y), 1);
    w->tile_type[tr_tile_id(w, x, y)] = (uint16_t)type;
    if (type == 33) {
        w->state[tr_tile_id(w, x, y)].frame_x = 0;
        w->state[tr_tile_id(w, x, y)].frame_y = (int16_t)(style * 22);
    } else {
        w->state[tr_tile_id(w, x, y)].frame_x = (int16_t)(style * 18);
        w->state[tr_tile_id(w, x, y)].frame_y = 0;
    }
    return TR_WG_OK;
}

static int place_1x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                      int32_t style)
{
    /* WorldGen.cs 28491-28518. */
    tr_world_t *w = sim->world;
    int32_t num = style * 18;
    int32_t num2 = 3;
    int flag = 1;
    int32_t i;
    int32_t j;

    if (type == 92)
        num2 = 6;
    for (i = cs_sub(y, cs_sub(num2, 1)); i < cs_add(y, 1); i = cs_add(i, 1)) {
        if (!in_array(w, x, i) || active_at(w, tr_tile_id(w, x, i)))
            flag = 0;
        if (type == 93 && in_array(w, x, i)
            && w->liquid[tr_tile_id(w, x, i)].amount > 0)
            flag = 0;
    }
    if (flag && solid_tile2(sim, x, cs_add(y, 1))) {
        for (j = 0; j < num2; j = cs_add(j, 1))
            write_cell(w, x, cs_add(cs_sub(y, cs_sub(num2, 1)), j), type, 0,
                       (int16_t)(j * 18 + num2 * num));
    }
    return TR_WG_OK;
}

static int place_2x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                      int32_t style)
{
    /* WorldGen.cs 28867-28916. */
    tr_world_t *w = sim->world;
    int32_t num = style * 36;
    int32_t num2 = 0;
    int32_t num3 = 3;
    int flag = 1;
    int32_t i;
    int32_t j;

    if (type == 105) {
        int32_t num4 = style / 55;

        num -= 1980 * num4;
        num2 += 54 * num4;
    }
    if (type == 104)
        num3 = 5;
    for (i = cs_sub(y, cs_sub(num3, 1)); i < cs_add(y, 1); i = cs_add(i, 1)) {
        if (!in_array(w, x, i) || !in_array(w, cs_add(x, 1), i))
            return TR_WG_OK;
        if (active_at(w, tr_tile_id(w, x, i))
            || active_at(w, tr_tile_id(w, cs_add(x, 1), i)))
            flag = 0;
    }
    if (flag && solid_tile2(sim, x, cs_add(y, 1))
        && solid_tile2(sim, cs_add(x, 1), cs_add(y, 1))) {
        for (j = 0; j < num3; j = cs_add(j, 1)) {
            write_cell(w, x, cs_add(cs_sub(y, cs_sub(num3, 1)), j), type,
                       (int16_t)num, (int16_t)(num2 + j * 18));
            write_cell(w, cs_add(x, 1), cs_add(cs_sub(y, cs_sub(num3, 1)), j),
                       type, (int16_t)(num + 18), (int16_t)(num2 + j * 18));
        }
    }
    return TR_WG_OK;
}

static int place_1x2_top(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int16_t num;

    if (!in_array(w, x, y) || !in_array(w, x, cs_sub(y, 1))
        || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    if (nactive_xy(w, x, cs_sub(y, 1))
        && is_solid_type(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))])
        && !is_solid_top(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))])
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 1)))) {
        num = (int16_t)(style * 36);
        write_cell(w, x, y, type, 0, num);
        write_cell(w, x, cs_add(y, 1), type, 0, (int16_t)(num + 18));
    }
    return TR_WG_OK;
}

static int place_2x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t k;
    int32_t l;
    int num;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5 || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 1); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                return TR_WG_OK;
        }
        if (!nactive_xy(w, i, cs_add(y, 1))
            || (!solid_tile2(sim, i, cs_add(y, 1))
                && !is_tile_table(
                    (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(y, 1))])))
            return TR_WG_OK;
    }
    x = cs_sub(x, 1);
    y = cs_sub(y, 1);
    num = 36;
    for (k = 0; k < 2; k = cs_add(k, 1)) {
        for (l = 0; l < 2; l = cs_add(l, 1))
            write_cell(w, cs_add(x, k), cs_add(y, l), type, (int16_t)(k * 18),
                       (int16_t)(style * num + l * 18));
    }
    return TR_WG_OK;
}

static int place_3x4(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t k;
    int num;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5 || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 3); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num = style * 54;
    for (k = -3; k <= 0; k = cs_add(k, 1)) {
        int16_t fy = (int16_t)((3 + k) * 18);

        write_cell(w, cs_sub(x, 1), cs_add(y, k), type, (int16_t)num, fy);
        write_cell(w, x, cs_add(y, k), type, (int16_t)(num + 18), fy);
        write_cell(w, cs_add(x, 1), cs_add(y, k), type, (int16_t)(num + 36), fy);
    }
    return TR_WG_OK;
}

static int place_4x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t direction, int32_t style)
{
    /* WorldGen.cs 35659-35720. */
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int16_t num = 0;
    int32_t num2;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5 || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 3); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag = 0;
    }
    if (direction == 1)
        num = 72;
    num2 = 36 * style;
    if (!flag)
        return TR_WG_OK;
    write_cell(w, cs_sub(x, 1), cs_sub(y, 1), type, num, (int16_t)num2);
    write_cell(w, x, cs_sub(y, 1), type, (int16_t)(18 + num), (int16_t)num2);
    write_cell(w, cs_add(x, 1), cs_sub(y, 1), type, (int16_t)(36 + num),
               (int16_t)num2);
    write_cell(w, cs_add(x, 2), cs_sub(y, 1), type, (int16_t)(54 + num),
               (int16_t)num2);
    write_cell(w, cs_sub(x, 1), y, type, num, (int16_t)(num2 + 18));
    write_cell(w, x, y, type, (int16_t)(18 + num), (int16_t)(num2 + 18));
    write_cell(w, cs_add(x, 1), y, type, (int16_t)(36 + num),
               (int16_t)(num2 + 18));
    write_cell(w, cs_add(x, 2), y, type, (int16_t)(54 + num),
               (int16_t)(num2 + 18));
    return TR_WG_OK;
}

static int place_chand(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                       int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t num2;
    int32_t num3;

    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;

        for (j = y; j < cs_add(y, 3); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
    }
    if (!in_array(w, x, cs_sub(y, 1)) || !nactive_xy(w, x, cs_sub(y, 1))
        || !is_solid_type(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))])
        || is_solid_top(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))]))
        flag = 0;
    if (!flag)
        return TR_WG_OK;
    num2 = style / 36 * 18 * 6;
    num3 = style * 18 * 3;
    write_cell(w, cs_sub(x, 1), y, type, (int16_t)num2, (int16_t)num3);
    write_cell(w, x, y, type, (int16_t)(num2 + 18), (int16_t)num3);
    write_cell(w, cs_add(x, 1), y, type, (int16_t)(num2 + 36), (int16_t)num3);
    write_cell(w, cs_sub(x, 1), cs_add(y, 1), type, (int16_t)num2,
               (int16_t)(num3 + 18));
    write_cell(w, x, cs_add(y, 1), type, (int16_t)(num2 + 18),
               (int16_t)(num3 + 18));
    write_cell(w, cs_add(x, 1), cs_add(y, 1), type, (int16_t)(num2 + 36),
               (int16_t)(num3 + 18));
    write_cell(w, cs_sub(x, 1), cs_add(y, 2), type, (int16_t)num2,
               (int16_t)(num3 + 36));
    write_cell(w, x, cs_add(y, 2), type, (int16_t)(num2 + 18),
               (int16_t)(num3 + 36));
    write_cell(w, cs_add(x, 1), cs_add(y, 2), type, (int16_t)(num2 + 36),
               (int16_t)(num3 + 36));
    return TR_WG_OK;
}

static int place_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                        int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style * 18;
    int32_t num2 = 0;

    if (style >= 90) {
        num -= 1620;
        num2 += 54;
    }
    if (!in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 2)))
        return TR_WG_OK;
    if (nactive_xy(w, x, cs_sub(y, 1))
        && is_solid_type(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))])
        && !is_solid_top(sim, (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))])
        && !active_at(w, tr_tile_id(w, x, y))
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 1)))
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 2)))) {
        write_cell(w, x, y, type, (int16_t)num, (int16_t)num2);
        write_cell(w, x, cs_add(y, 1), type, (int16_t)num, (int16_t)(num2 + 18));
        write_cell(w, x, cs_add(y, 2), type, (int16_t)num, (int16_t)(num2 + 36));
    }
    return TR_WG_OK;
}

static int place_3x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(x, 1);
    int32_t num2 = cs_sub(y, 1);
    int flag = 1;
    int32_t i;
    int32_t num3 = 0;
    int32_t num4;
    int32_t num5;

    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        int32_t j;

        for (j = num2; j < cs_add(num2, 3); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j))
                || w->wall_type[tr_tile_id(w, i, j)] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    while (style > 35) {
        num3 = cs_add(num3, 1);
        style -= 36;
    }
    num4 = style * 54;
    num5 = num3 * 54;
    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        int32_t l;

        for (l = num2; l < cs_add(num2, 3); l = cs_add(l, 1))
            write_cell(w, i, l, type, (int16_t)(num4 + 18 * (i - num)),
                       (int16_t)(num5 + 18 * (l - num2)));
    }
    return TR_WG_OK;
}

static int place_2x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(y, 1);
    int flag = 1;
    int32_t i;
    int32_t num2;
    int32_t num3 = 0;

    for (i = x; i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;

        for (j = num; j < cs_add(num, 3); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j))
                || w->wall_type[tr_tile_id(w, i, j)] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num2 = style * 36;
    for (i = x; i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t l;

        for (l = num; l < cs_add(num, 3); l = cs_add(l, 1))
            write_cell(w, i, l, type, (int16_t)(num2 + 18 * (i - x)),
                       (int16_t)(num3 + 18 * (l - num)));
    }
    return TR_WG_OK;
}

static int place_3x2_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(x, 1);
    int flag = 1;
    int32_t i;
    int32_t num2 = 0;
    int32_t num3;

    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        int32_t j;

        for (j = y; j < cs_add(y, 2); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j))
                || w->wall_type[tr_tile_id(w, i, j)] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num3 = style * 36;
    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        int32_t l;

        for (l = y; l < cs_add(y, 2); l = cs_add(l, 1))
            write_cell(w, i, l, type, (int16_t)(num2 + 18 * (i - num)),
                       (int16_t)(num3 + 18 * (l - y)));
    }
    return TR_WG_OK;
}

static int place_6x4_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(x, 2);
    int32_t num2 = cs_sub(y, 2);
    int flag = 1;
    int32_t i;
    int32_t num3 = 27;
    int32_t num4;
    int32_t num5;

    for (i = num; i < cs_add(num, 6); i = cs_add(i, 1)) {
        int32_t j;

        for (j = num2; j < cs_add(num2, 4); j = cs_add(j, 1)) {
            if (!in_array(w, i, j) || active_at(w, tr_tile_id(w, i, j))
                || w->wall_type[tr_tile_id(w, i, j)] == 0)
                flag = 0;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num4 = style / num3 * 108;
    num5 = style % num3 * 72;
    for (i = num; i < cs_add(num, 6); i = cs_add(i, 1)) {
        int32_t l;

        for (l = num2; l < cs_add(num2, 4); l = cs_add(l, 1))
            write_cell(w, i, l, type, (int16_t)(num4 + 18 * (i - num)),
                       (int16_t)(num5 + 18 * (l - num2)));
    }
    return TR_WG_OK;
}

/*
 * TileID.Sets.ResetsHalfBrickPlacementAttempt. Default true; listed ids
 * false. Same table as worldgen_tile_core.c PlaceTile.
 */
static int resets_half_brick_placement_attempt(int32_t num)
{
    switch (num) {
    case 2:
    case 23:
    case 60:
    case 70:
    case 109:
    case 179:
    case 180:
    case 181:
    case 182:
    case 183:
    case 199:
    case 381:
    case 477:
    case 492:
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 534:
    case 535:
    case 536:
    case 537:
    case 539:
    case 540:
    case 625:
    case 626:
    case 627:
    case 628:
    case 633:
    case 661:
    case 662:
        return 0;
    default:
        return 1;
    }
}

static int place_tile(tr_worldgen_sim_t *sim,
                      tr_worldgen_underworld_workspace_t *ws, int32_t i,
                      int32_t j, int32_t type, int mute, int forced, int32_t plr,
                      int32_t style)
{
    /* WorldGen.cs 42857-43654, types used by Underworld/HellFort. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = type;
    int rc;
    int result = 0;

    (void)mute;
    (void)plr;
    if (sim->gen && in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    if (!(forced || !active_at(w, id) || !is_solid_type(sim, num)))
        return TR_WG_OK;
    if (w->liquid[id].amount > 0
        || (w->liquid[id].flags & TR_LIQUID_CHECKING) != 0) {
        if (num == 4 && style != 8 && style != 11 && style != 17)
            return TR_WG_OK;
    }
    /* WorldGen.cs 42988-42991. Failed furniture/torch PlaceTile on a
     * deactivated HellFort interior still zeros frames. Remaining
     * b030 mismatches after RNG exact (draw 12510440 HellFort Next(3)
     * fix) were eight inactive cells at e.g. 1065,1046 with native
     * frame_x=-1 vs oracle 0. */
    if (resets_half_brick_placement_attempt(num)
        && (!active_at(w, id)
            || !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))) {
        set_half(w, id, 0);
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    switch (num) {
    case 4: {
        /* WorldGen.cs 43237-43255. */
        int ok = 0;
        size_t idl;
        size_t idr;
        size_t idd;

        if (!in_array(w, cs_sub(i, 1), j) || !in_array(w, cs_add(i, 1), j)
            || !in_array(w, i, cs_add(j, 1)))
            return TR_WG_OK;
        idl = tr_tile_id(w, cs_sub(i, 1), j);
        idr = tr_tile_id(w, cs_add(i, 1), j);
        idd = tr_tile_id(w, i, cs_add(j, 1));
        if (w->wall_type[id] > 0)
            ok = 1;
        if (active_at(w, idl)
            && (slope_at(w, idl) == 0 || (slope_at(w, idl) % 2) != 1)
            && ((is_solid_type(sim, (int32_t)w->tile_type[idl])
                 && !is_solid_top(sim, (int32_t)w->tile_type[idl])
                 && (int32_t)w->tile_type[idl] != 387
                 && (int32_t)w->tile_type[idl] != 388
                 && (int32_t)w->tile_type[idl] != 10)
                || is_beam((int32_t)w->tile_type[idl])))
            ok = 1;
        if (active_at(w, idr)
            && (slope_at(w, idr) == 0 || (slope_at(w, idr) % 2) != 0)
            && ((is_solid_type(sim, (int32_t)w->tile_type[idr])
                 && !is_solid_top(sim, (int32_t)w->tile_type[idr])
                 && (int32_t)w->tile_type[idr] != 387
                 && (int32_t)w->tile_type[idr] != 388
                 && (int32_t)w->tile_type[idr] != 10)
                || is_beam((int32_t)w->tile_type[idr])))
            ok = 1;
        if (active_at(w, idd) && is_solid_type(sim, (int32_t)w->tile_type[idd])
            && ((is_platform((int32_t)w->tile_type[idd])
                 && top_edge_attach(sim, i, cs_add(j, 1)))
                || ((!is_solid_top(sim, (int32_t)w->tile_type[idd])
                     || ((int32_t)w->tile_type[idd] == 380
                         && slope_at(w, idd) == 0))
                    && (int32_t)w->tile_type[idd] != 387
                    && (int32_t)w->tile_type[idd] != 388
                    && (int32_t)w->tile_type[idd] != 10 && !half_at(w, idd)
                    && slope_at(w, idd) == 0)))
            ok = 1;
        if (ok) {
            set_active(w, id, 1);
            w->tile_type[id] = (uint16_t)num;
            w->state[id].frame_y = (int16_t)(22 * style);
            rc = square_tile_frame(sim, i, j, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        break;
    }
    case 10:
        if (!active_xy(w, i, cs_sub(j, 1)) && !active_xy(w, i, cs_sub(j, 2))
            && active_xy(w, i, cs_sub(j, 3))
            && is_solid_type(
                sim, (int32_t)w->tile_type[tr_tile_id(w, i, cs_sub(j, 3))])) {
            rc = place_door(sim, i, cs_sub(j, 1), style);
            if (rc != TR_WG_OK)
                return rc;
            rc = square_tile_frame(sim, i, j, 1);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            if (active_xy(w, i, cs_add(j, 1)) || active_xy(w, i, cs_add(j, 2))
                || !active_xy(w, i, cs_add(j, 3))
                || !is_solid_type(
                    sim, (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(j, 3))]))
                return TR_WG_OK;
            rc = place_door(sim, i, cs_add(j, 1), style);
            if (rc != TR_WG_OK)
                return rc;
            rc = square_tile_frame(sim, i, j, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        break;
    case 14:
    case 87:
    case 88:
    case 89:
        rc = place_3x2(sim, ws, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 15:
        rc = place_1x2(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 18:
        rc = place_2x1(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 19:
        w->state[id].frame_y = (int16_t)(18 * style);
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)num;
        break;
    case 33:
        rc = place_on_table_1x1(sim, i, j, num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 34:
        rc = place_chand(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 42:
        rc = place_1x2_top(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 79:
    case 90:
        rc = place_4x2(sim, i, j, (uint16_t)num, 1, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 91:
        rc = place_banner(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 93:
        rc = place_1x_x(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 100:
        rc = place_2x2(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 101:
        rc = place_3x4(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 104:
    case 105:
        rc = place_2x_x(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 240:
        rc = place_3x3_wall(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 242:
        rc = place_6x4_wall(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 245:
        rc = place_2x3_wall(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    case 246:
        rc = place_3x2_wall(sim, i, j, (uint16_t)num, style);
        if (rc != TR_WG_OK)
            return rc;
        break;
    default:
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)num;
        break;
    }
    if (active_at(w, id)) {
        rc = square_tile_frame(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
        result = 1;
    }
    (void)result;
    return TR_WG_OK;
}

static int hell_fort(tr_worldgen_sim_t *sim,
                     tr_worldgen_underworld_workspace_t *ws, int32_t i,
                     int32_t j, uint16_t tile_type, uint8_t wall_type)
{
    /* WorldGen.cs 20493-20869. */
    tr_wg_rng_scope("HellFort");
    int32_t array[5];
    int32_t array2[5];
    int32_t array3[10];
    int32_t array4[10];
    int array5[5][10];
    int32_t num = 8;
    int32_t num2 = 20;
    int32_t k;
    int32_t num3;
    int flag = 0;
    int flag2 = 0;
    int32_t num4 = 3;
    int32_t num5 = 3;
    int32_t l;
    int32_t m;
    int32_t num16;
    int32_t num17;
    int32_t num18;
    int32_t num20;
    int32_t style = 19;
    int32_t style2 = 13;
    int32_t num24;
    int32_t num27;
    int32_t num33;
    int32_t num37;
    int32_t num41;
    int rc;
    int32_t draw;
    int underworld = cs_sub(max_y(sim), 200);

    memset(array5, 0, sizeof(array5));
    /* WorldGen.cs 20501-20504: drunk halves the min span and doubles max. */
    if (sim->identity.drunk) {
        num /= 2;
        num2 *= 2;
    }
    rc = next_range_or_throw(&sim->gen_rand, num / 2, num2 / 2, SITE_UW_HF_W,
                             &draw);
    if (rc != TR_WG_OK)
        return rc;
    array[2] = cs_sub(i, draw);
    rc = next_range_or_throw(&sim->gen_rand, num / 2, num2 / 2, SITE_UW_HF_W,
                             &draw);
    if (rc != TR_WG_OK)
        return rc;
    array2[2] = cs_add(i, draw);
    array[3] = array2[2];
    rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_W, &draw);
    if (rc != TR_WG_OK)
        return rc;
    array2[3] = cs_add(array[3], draw);
    array[4] = array2[3];
    rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_W, &draw);
    if (rc != TR_WG_OK)
        return rc;
    array2[4] = cs_add(array[4], draw);
    array2[1] = array[2];
    rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_W, &draw);
    if (rc != TR_WG_OK)
        return rc;
    array[1] = cs_sub(array2[1], draw);
    array2[0] = array[1];
    rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_W, &draw);
    if (rc != TR_WG_OK)
        return rc;
    array[0] = cs_sub(array2[0], draw);
    num = 6;
    num2 = 12;
    rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    array3[3] = cs_sub(j, draw);
    array4[3] = j;
    for (k = 4; k < 10; k = cs_add(k, 1)) {
        array3[k] = array4[k - 1];
        rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        array4[k] = cs_add(array3[k], draw);
    }
    for (num3 = 2; num3 >= 0; num3 = cs_sub(num3, 1)) {
        array4[num3] = array3[num3 + 1];
        rc = next_range_or_throw(&sim->gen_rand, num, num2, SITE_UW_HF_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        array3[num3] = cs_sub(array4[num3], draw);
    }
    for (l = 0; l < 2; l = cs_add(l, 1)) {
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_HF_FLAG, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0 || sim->identity.drunk) {
            int32_t num6;
            int32_t num7 = 1;
            int32_t num8;
            int32_t num9;

            flag = 1;
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num6);
            if (rc != TR_WG_OK)
                return rc;
            if (num6 < num4)
                num4 = num6;
            if (num6 > num5)
                num5 = num6;
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_UW_HF_FLAG, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0 || sim->identity.drunk) {
                array5[0][num6] = 1;
                array5[1][num6] = 1;
                num7 = 0;
            } else {
                array5[1][num6] = 1;
            }
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_UW_HF_FLAG, &num8);
            if (rc != TR_WG_OK)
                return rc;
            if (num8 == 0)
                num8 = -1;
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num9);
            if (rc != TR_WG_OK)
                return rc;
            while (num9 > 0 && num6 >= 0 && num6 < 10) {
                array5[num7][num6] = 1;
                num6 = cs_add(num6, num8);
            }
        }
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_HF_FLAG, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0 || sim->identity.drunk) {
            int32_t num10;
            int32_t num11 = 3;
            int32_t num12;
            int32_t num13;

            flag2 = 1;
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num10);
            if (rc != TR_WG_OK)
                return rc;
            if (num10 < num4)
                num4 = num10;
            if (num10 > num5)
                num5 = num10;
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_UW_HF_FLAG, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0 || sim->identity.drunk) {
                array5[3][num10] = 1;
                array5[4][num10] = 1;
                num11 = 4;
            } else {
                array5[3][num10] = 1;
            }
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_UW_HF_FLAG, &num12);
            if (rc != TR_WG_OK)
                return rc;
            if (num12 == 0)
                num12 = -1;
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num13);
            if (rc != TR_WG_OK)
                return rc;
            while (num13 > 0 && num10 >= 0 && num10 < 10) {
                array5[num11][num10] = 1;
                num10 = cs_add(num10, num12);
            }
        }
    }
    for (m = 0; m < 5; m = cs_add(m, 1)) {
        int32_t num14 = array[m];
        int flag3 = 0;
        int32_t n;

        if (num14 < 10 || num14 > cs_sub(max_x(sim), 10)) {
            flag3 = 1;
        } else {
            for (n = underworld; n < max_y(sim); n = cs_add(n, 1)) {
                if (!in_array(sim->world, num14, n))
                    return TR_WG_ERR_RANGE;
                if (sim->world->wall_type[tr_tile_id(sim->world, num14, n)] > 0)
                    flag3 = 1;
            }
        }
        if (flag3) {
            int32_t num15;

            for (num15 = 0; num15 < 10; num15 = cs_add(num15, 1))
                array5[m][num15] = 0;
        }
    }
    rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num16);
    if (rc != TR_WG_OK)
        return rc;
    if (num16 < num4)
        num4 = num16;
    rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num16);
    if (rc != TR_WG_OK)
        return rc;
    if (num16 > num5)
        num5 = num16;
    if (!flag && !flag2) {
        while (cs_sub(num5, num4) < 5) {
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num16);
            if (rc != TR_WG_OK)
                return rc;
            if (num16 < num4)
                num4 = num16;
            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_ROOM, &num16);
            if (rc != TR_WG_OK)
                return rc;
            if (num16 > num5)
                num5 = num16;
        }
    }
    for (num17 = num4; num17 <= num5; num17 = cs_add(num17, 1))
        array5[2][num17] = 1;
    for (num18 = 0; num18 < 5; num18 = cs_add(num18, 1)) {
        int32_t num19;

        for (num19 = 0; num19 < 10; num19 = cs_add(num19, 1)) {
            if (array5[num18][num19]
                && (array3[num19] < underworld
                    || array4[num19] > cs_sub(max_y(sim), 20)))
                array5[num18][num19] = 0;
        }
    }
    for (num20 = 0; num20 < 5; num20 = cs_add(num20, 1)) {
        int32_t num21;

        for (num21 = 0; num21 < 10; num21 = cs_add(num21, 1)) {
            int32_t num22;

            if (!array5[num20][num21])
                continue;
            for (num22 = array[num20]; num22 <= array2[num20];
                 num22 = cs_add(num22, 1)) {
                int32_t num23;

                for (num23 = array3[num21]; num23 <= array4[num21];
                     num23 = cs_add(num23, 1)) {
                    size_t id;

                    if (num22 < 10)
                        break;
                    if (num22 > cs_sub(max_x(sim), 10))
                        break;
                    if (!in_array(sim->world, num22, num23))
                        return TR_WG_ERR_RANGE;
                    id = tr_tile_id(sim->world, num22, num23);
                    sim->world->liquid[id].amount = 0;
                    if (num22 == array[num20] || num22 == array2[num20]
                        || num23 == array3[num21] || num23 == array4[num21]) {
                        set_active(sim->world, id, 1);
                        sim->world->tile_type[id] = tile_type;
                        set_half(sim->world, id, 0);
                        set_slope(sim->world, id, 0);
                    } else {
                        sim->world->wall_type[id] = wall_type;
                        set_active(sim->world, id, 0);
                    }
                }
            }
        }
    }
    for (num24 = 0; num24 < 4; num24 = cs_add(num24, 1)) {
        int array6[10];
        int flag4 = 0;
        int32_t num25;

        memset(array6, 0, sizeof(array6));
        for (num25 = 0; num25 < 10; num25 = cs_add(num25, 1)) {
            if (array5[num24][num25] && array5[num24 + 1][num25]) {
                array6[num25] = 1;
                flag4 = 1;
            }
        }
        while (flag4) {
            int32_t num26;

            rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_DOOR, &num26);
            if (rc != TR_WG_OK)
                return rc;
            if (array6[num26]) {
                size_t id0;
                size_t id1;
                size_t id2;

                flag4 = 0;
                if (!in_array(sim->world, array2[num24], cs_sub(array4[num26], 1)))
                    return TR_WG_ERR_RANGE;
                id0 = tr_tile_id(sim->world, array2[num24],
                                 cs_sub(array4[num26], 1));
                id1 = tr_tile_id(sim->world, array2[num24],
                                 cs_sub(array4[num26], 2));
                id2 = tr_tile_id(sim->world, array2[num24],
                                 cs_sub(array4[num26], 3));
                set_active(sim->world, id0, 0);
                set_active(sim->world, id1, 0);
                set_active(sim->world, id2, 0);
                sim->world->wall_type[id0] = wall_type;
                sim->world->wall_type[id1] = wall_type;
                sim->world->wall_type[id2] = wall_type;
                rc = place_tile(sim, ws, array2[num24], cs_sub(array4[num26], 1),
                                10, 1, 0, -1, style);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    for (num27 = 0; num27 < 5; num27 = cs_add(num27, 1)) {
        int32_t num28;

        for (num28 = 0; num28 < 10; num28 = cs_add(num28, 1)) {
            if (!array5[num27][num28])
                continue;
            if (num28 > 0 && array5[num27][num28 - 1]) {
                int32_t num29;
                int32_t num30;
                int32_t num31 = 0;
                int32_t num32;

                rc = next_range_or_throw(&sim->gen_rand, cs_add(array[num27], 2),
                                         cs_sub(array2[num27], 1), SITE_UW_HF_PLAT,
                                         &num29);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, cs_add(array[num27], 2),
                                         cs_sub(array2[num27], 1), SITE_UW_HF_PLAT,
                                         &num30);
                if (rc != TR_WG_OK)
                    return rc;
                while (cs_sub(num30, num29) < 2 || cs_sub(num30, num29) > 5) {
                    rc = next_range_or_throw(&sim->gen_rand,
                                             cs_add(array[num27], 2),
                                             cs_sub(array2[num27], 1),
                                             SITE_UW_HF_PLAT, &num29);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand,
                                             cs_add(array[num27], 2),
                                             cs_sub(array2[num27], 1),
                                             SITE_UW_HF_PLAT, &num30);
                    if (rc != TR_WG_OK)
                        return rc;
                    num31 = cs_add(num31, 1);
                    if (num31 > 10000)
                        break;
                }
                if (num31 > 10000)
                    break;
                for (num32 = num29; num32 <= num30 && num32 >= 20
                     && num32 <= cs_sub(max_x(sim), 20);
                     num32 = cs_add(num32, 1)) {
                    size_t id;

                    if (!in_array(sim->world, num32, array3[num28]))
                        return TR_WG_ERR_RANGE;
                    id = tr_tile_id(sim->world, num32, array3[num28]);
                    set_active(sim->world, id, 0);
                    rc = place_tile(sim, ws, num32, array3[num28], 19, 1, 1, -1,
                                    style2);
                    if (rc != TR_WG_OK)
                        return rc;
                    sim->world->wall_type[tr_tile_id(sim->world, num32,
                                                     array3[num28])] = wall_type;
                }
            }
            /* WorldGen.cs 20732: Next(3) is after array5[num27+1,num28], so a
             * missing neighbor must not draw. Draw 12510440 was the first
             * extra Next(3) here. */
            if (num27 < 4 && array5[num27 + 1][num28]) {
                size_t id0;
                size_t id1;
                size_t id2;

                rc = next_max_or_throw(&sim->gen_rand, 3, SITE_UW_HF_FLAG,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw != 0)
                    continue;
                if (!in_array(sim->world, array2[num27], cs_sub(array4[num28], 1)))
                    return TR_WG_ERR_RANGE;
                id0 = tr_tile_id(sim->world, array2[num27],
                                 cs_sub(array4[num28], 1));
                id1 = tr_tile_id(sim->world, array2[num27],
                                 cs_sub(array4[num28], 2));
                id2 = tr_tile_id(sim->world, array2[num27],
                                 cs_sub(array4[num28], 3));
                set_active(sim->world, id0, 0);
                set_active(sim->world, id1, 0);
                set_active(sim->world, id2, 0);
                sim->world->wall_type[id0] = wall_type;
                sim->world->wall_type[id1] = wall_type;
                sim->world->wall_type[id2] = wall_type;
                rc = place_tile(sim, ws, array2[num27], cs_sub(array4[num28], 1),
                                10, 1, 0, -1, style);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    {
        int flag5 = 0;

        for (num33 = 0; num33 < 5; num33 = cs_add(num33, 1)) {
            int array7[10];
            int32_t num34;
            int flag6;
            int32_t num35;

            memset(array7, 0, sizeof(array7));
            for (num34 = 0; num34 < 10; num34 = cs_add(num34, 1)) {
                if (array5[num33][num34]) {
                    flag5 = 1;
                    array7[num34] = 1;
                }
            }
            if (!flag5)
                continue;
            flag6 = 0;
            for (num35 = 0; num35 < 10; num35 = cs_add(num35, 1)) {
                if (array7[num35]) {
                    int32_t ax = cs_sub(array[num33], 1);
                    int32_t ay = cs_sub(array4[num35], 1);

                    if (!in_array(sim->world, ax, ay)
                        || !in_array(sim->world, ax, cs_sub(ay, 2)))
                        return TR_WG_ERR_RANGE;
                    if (!active_xy(sim->world, ax, ay)
                        && !active_xy(sim->world, ax, cs_sub(ay, 1))
                        && !active_xy(sim->world, ax, cs_sub(ay, 2))
                        && sim->world->liquid[tr_tile_id(sim->world, ax, ay)].amount
                            == 0
                        && sim->world
                                ->liquid[tr_tile_id(sim->world, ax,
                                                    cs_sub(ay, 1))]
                                .amount
                            == 0
                        && sim->world
                                ->liquid[tr_tile_id(sim->world, ax,
                                                    cs_sub(ay, 2))]
                                .amount
                            == 0)
                        flag6 = 1;
                    else
                        array7[num35] = 0;
                }
            }
            while (flag6) {
                int32_t num36;

                rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_DOOR, &num36);
                if (rc != TR_WG_OK)
                    return rc;
                if (array7[num36]) {
                    size_t id0;
                    size_t id1;
                    size_t id2;

                    flag6 = 0;
                    id0 = tr_tile_id(sim->world, array[num33],
                                     cs_sub(array4[num36], 1));
                    id1 = tr_tile_id(sim->world, array[num33],
                                     cs_sub(array4[num36], 2));
                    id2 = tr_tile_id(sim->world, array[num33],
                                     cs_sub(array4[num36], 3));
                    set_active(sim->world, id0, 0);
                    set_active(sim->world, id1, 0);
                    set_active(sim->world, id2, 0);
                    rc = place_tile(sim, ws, array[num33],
                                    cs_sub(array4[num36], 1), 10, 1, 0, -1,
                                    style);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            break;
        }
    }
    {
        int flag7 = 0;

        for (num37 = 4; num37 >= 0; num37 = cs_sub(num37, 1)) {
            int array8[10];
            int32_t num38;
            int flag8;
            int32_t num39;

            memset(array8, 0, sizeof(array8));
            for (num38 = 0; num38 < 10; num38 = cs_add(num38, 1)) {
                if (array5[num37][num38]) {
                    flag7 = 1;
                    array8[num38] = 1;
                }
            }
            if (flag7) {
                flag8 = 0;
                for (num39 = 0; num39 < 10; num39 = cs_add(num39, 1)) {
                    if (array8[num39]) {
                        if (num37 < 20 || num37 > cs_sub(max_x(sim), 20))
                            break;
                        {
                            int32_t bx = cs_add(array2[num37], 1);
                            int32_t by = cs_sub(array4[num39], 1);

                            if (!in_array(sim->world, bx, by)
                                || !in_array(sim->world, bx, cs_sub(by, 2)))
                                return TR_WG_ERR_RANGE;
                            if (!active_xy(sim->world, bx, by)
                                && !active_xy(sim->world, bx, cs_sub(by, 1))
                                && !active_xy(sim->world, bx, cs_sub(by, 2))
                                && sim->world
                                        ->liquid[tr_tile_id(sim->world, bx, by)]
                                        .amount
                                    == 0
                                && sim->world
                                        ->liquid[tr_tile_id(sim->world, bx,
                                                            cs_sub(by, 1))]
                                        .amount
                                    == 0
                                && sim->world
                                        ->liquid[tr_tile_id(sim->world, bx,
                                                            cs_sub(by, 2))]
                                        .amount
                                    == 0)
                                flag8 = 1;
                            else
                                array8[num39] = 0;
                        }
                    }
                }
                while (flag8) {
                    int32_t num40;

                    rc = next_max_or_throw(&sim->gen_rand, 10, SITE_UW_HF_DOOR,
                                           &num40);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (array8[num40]) {
                        size_t id0;
                        size_t id1;
                        size_t id2;

                        flag8 = 0;
                        id0 = tr_tile_id(sim->world, array2[num37],
                                         cs_sub(array4[num40], 1));
                        id1 = tr_tile_id(sim->world, array2[num37],
                                         cs_sub(array4[num40], 2));
                        id2 = tr_tile_id(sim->world, array2[num37],
                                         cs_sub(array4[num40], 3));
                        set_active(sim->world, id0, 0);
                        set_active(sim->world, id1, 0);
                        set_active(sim->world, id2, 0);
                        rc = place_tile(sim, ws, array2[num37],
                                        cs_sub(array4[num40], 1), 10, 1, 0, -1,
                                        style);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                break;
            }
        }
    }
    {
        int flag9 = 0;

        for (num41 = 0; num41 < 10; num41 = cs_add(num41, 1)) {
            int array9[10];
            int32_t num42;
            int flag10;

            memset(array9, 0, sizeof(array9));
            for (num42 = 0; num42 < 5; num42 = cs_add(num42, 1)) {
                if (array5[num42][num41]) {
                    flag9 = 1;
                    array9[num42] = 1;
                }
            }
            if (!flag9)
                continue;
            flag10 = 1;
            while (flag10) {
                int32_t num43;
                int32_t num44;
                int32_t num45;
                int32_t num46 = 0;
                int32_t num47;

                rc = next_max_or_throw(&sim->gen_rand, 5, SITE_UW_HF_PLAT, &num43);
                if (rc != TR_WG_OK)
                    return rc;
                if (!array9[num43])
                    continue;
                rc = next_range_or_throw(&sim->gen_rand, cs_add(array[num43], 2),
                                         cs_sub(array2[num43], 1), SITE_UW_HF_PLAT,
                                         &num44);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, cs_add(array[num43], 2),
                                         cs_sub(array2[num43], 1), SITE_UW_HF_PLAT,
                                         &num45);
                if (rc != TR_WG_OK)
                    return rc;
                while (cs_sub(num45, num44) < 2 || cs_sub(num45, num44) > 5) {
                    rc = next_range_or_throw(&sim->gen_rand,
                                             cs_add(array[num43], 2),
                                             cs_sub(array2[num43], 1),
                                             SITE_UW_HF_PLAT, &num44);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand,
                                             cs_add(array[num43], 2),
                                             cs_sub(array2[num43], 1),
                                             SITE_UW_HF_PLAT, &num45);
                    if (rc != TR_WG_OK)
                        return rc;
                    num46 = cs_add(num46, 1);
                    if (num46 > 10000)
                        break;
                }
                if (num46 > 10000)
                    break;
                for (num47 = num44; num47 <= num45 && num47 >= 10
                     && num47 <= cs_sub(max_x(sim), 10);
                     num47 = cs_add(num47, 1)) {
                    if (!in_array(sim->world, num47, cs_sub(array3[num41], 1)))
                        return TR_WG_ERR_RANGE;
                    if (active_xy(sim->world, num47, cs_sub(array3[num41], 1))
                        || sim->world
                                ->liquid[tr_tile_id(sim->world, num47,
                                                    cs_sub(array3[num41], 1))]
                                .amount
                            > 0)
                        flag10 = 0;
                }
                if (flag10) {
                    int32_t num48;

                    for (num48 = num44; num48 <= num45 && num48 >= 10
                         && num48 <= cs_sub(max_x(sim), 10);
                         num48 = cs_add(num48, 1)) {
                        size_t id;

                        if (!in_array(sim->world, num48, array3[num41]))
                            return TR_WG_ERR_RANGE;
                        id = tr_tile_id(sim->world, num48, array3[num41]);
                        set_active(sim->world, id, 0);
                        rc = place_tile(sim, ws, num48, array3[num41], 19, 1, 1,
                                        -1, style2);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                flag10 = 0;
            }
            break;
        }
    }
    return TR_WG_OK;
}

static int near_picture(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;

    for (i = cs_sub(x, 4); i <= cs_add(x, 3); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 3); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            if (in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j)))
                return 1;
        }
    }
    return 0;
}

static int near_picture2(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    uint16_t wall;

    if (!in_array(w, x, y))
        return 0;
    wall = w->wall_type[tr_tile_id(w, x, y)];
    if (wall != 7 && wall != 8 && wall != 9) {
        for (i = cs_sub(x, 8); i <= cs_add(x, 8); i = cs_add(i, 1)) {
            for (j = cs_sub(y, 5); j <= cs_add(y, 5); j = cs_add(j, 1)) {
                if (in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))) {
                    uint16_t t = w->tile_type[tr_tile_id(w, i, j)];

                    if (t == 240 || t == 241 || t == 242)
                        return 1;
                }
            }
        }
    } else {
        for (i = cs_sub(x, 15); i <= cs_add(x, 15); i = cs_add(i, 1)) {
            for (j = cs_sub(y, 10); j <= cs_add(y, 10); j = cs_add(j, 1)) {
                if (in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))) {
                    uint16_t t = w->tile_type[tr_tile_id(w, i, j)];

                    if (t == 240 || t == 241 || t == 242)
                        return 1;
                }
            }
        }
    }
    return 0;
}

static int rand_hell_picture(tr_rng_stream_t *rng, int32_t *tile, int32_t *style)
{
    int32_t num;
    int32_t num2 = 0;
    int rc;

    rc = next_max_or_throw(rng, 4, SITE_UW_PIC_KIND, &num);
    if (rc != TR_WG_OK)
        return rc;
    if (num == 1) {
        rc = next_max_or_throw(rng, 4, SITE_UW_PIC_KIND, &num);
        if (rc != TR_WG_OK)
            return rc;
    }
    switch (num) {
    case 0:
        num = 240;
        rc = next_max_or_throw(rng, 5, SITE_UW_PIC_KIND, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (num2 == 0)
            num2 = 27;
        else if (num2 == 1)
            num2 = 29;
        else if (num2 == 2)
            num2 = 30;
        else if (num2 == 3)
            num2 = 31;
        else
            num2 = 32;
        break;
    case 1:
        num = 242;
        num2 = 14;
        break;
    case 2:
        num = 245;
        rc = next_max_or_throw(rng, 3, SITE_UW_PIC_KIND, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (num2 == 0)
            num2 = 1;
        else if (num2 == 1)
            num2 = 2;
        else
            num2 = 4;
        break;
    default:
        num = 246;
        rc = next_max_or_throw(rng, 3, SITE_UW_PIC_KIND, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (num2 == 0)
            num2 = 0;
        else if (num2 == 1)
            num2 = 16;
        else
            num2 = 17;
        break;
    }
    *tile = num;
    *style = num2;
    return TR_WG_OK;
}

int tr_worldgen_underworld_add_hell_houses(
    tr_worldgen_sim_t *sim, tr_worldgen_underworld_workspace_t *workspace)
{
    /* WorldGen.cs 20009-20491. */
    tr_wg_rng_scope("AddHellHouses");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t num;
    int32_t i;
    int32_t j;
    int32_t m;
    int32_t num23;
    int32_t num35;
    float num4;
    double num9;
    int32_t array_s[3];
    int rc;
    int32_t draw;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    if (workspace == NULL)
        workspace = sim->chests;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    rng = &sim->gen_rand;
    num = tr_f64_to_i32((double)max_x(sim) * 0.25);
    for (i = 100; i < cs_sub(max_x(sim), 100); i = cs_add(i, 1)) {
        int32_t num2;
        uint16_t num3;
        uint8_t wall_type = 13;

        /* WorldGen.cs 20013: drunk/remix place on the edges; standard in
         * the center band. */
        if (sim->identity.drunk || sim->identity.remix) {
            if (i > num && i < cs_sub(max_x(sim), num))
                continue;
        } else if (i < num || i > cs_sub(max_x(sim), num)) {
            continue;
        }
        num2 = cs_sub(max_y(sim), 40);
        while (1) {
            if (!in_array(w, i, num2))
                return TR_WG_ERR_RANGE;
            if (!(active_xy(w, i, num2)
                  || w->liquid[tr_tile_id(w, i, num2)].amount > 0))
                break;
            num2 = cs_sub(num2, 1);
        }
        if (!in_array(w, i, cs_add(num2, 1)))
            return TR_WG_ERR_RANGE;
        if (active_xy(w, i, cs_add(num2, 1))) {
            rc = next_range_or_throw(rng, 75, 77, SITE_UW_HELL_BRICK, &draw);
            if (rc != TR_WG_OK)
                return rc;
            num3 = (uint16_t)draw;
            rc = next_max_or_throw(rng, 5, SITE_UW_HELL_BRICK2, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw > 0)
                num3 = 75;
            if (num3 == 75)
                wall_type = 14;
            /* WorldGen.cs 20030-20031: getGoodWorldGen forces hellstone brick. */
            if (sim->identity.for_the_worthy)
                num3 = 76;
            rc = hell_fort(sim, workspace, i, num2, num3, wall_type);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 30, 130, SITE_UW_HELL_STEP, &draw);
            if (rc != TR_WG_OK)
                return rc;
            i = cs_add(i, draw);
            rc = next_max_or_throw(rng, 10, SITE_UW_HELL_EXTRA, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = next_range_or_throw(rng, 0, 200, SITE_UW_HELL_EXTRA, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                i = cs_add(i, draw);
            }
        }
    }
    num4 = (float)(max_x(sim) / 4200);
    for (j = 0; (float)j < 200.0f * num4; j = cs_add(j, 1)) {
        int32_t num5 = 0;
        int flag = 0;

        while (!flag) {
            int32_t num6;
            int32_t num7;

            num5 = cs_add(num5, 1);
            rc = next_range_or_throw(rng,
                                     tr_f64_to_i32((double)max_x(sim) * 0.2),
                                     tr_f64_to_i32((double)max_x(sim) * 0.8),
                                     SITE_UW_TORCH_X, &num6);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, cs_sub(max_y(sim), 300),
                                     cs_sub(max_y(sim), 20), SITE_UW_TORCH_Y,
                                     &num7);
            if (rc != TR_WG_OK)
                return rc;
            if (!in_array(w, num6, num7) || !in_array(w, cs_add(num6, 1), num7)
                || !in_array(w, cs_sub(num6, 1), num7))
                return TR_WG_ERR_RANGE;
            if (active_xy(w, num6, num7)
                && (w->tile_type[tr_tile_id(w, num6, num7)] == 75u
                    || w->tile_type[tr_tile_id(w, num6, num7)] == 76u)) {
                int32_t num8 = 0;

                if (w->wall_type[tr_tile_id(w, cs_sub(num6, 1), num7)] > 0)
                    num8 = -1;
                else if (w->wall_type[tr_tile_id(w, cs_add(num6, 1), num7)] > 0)
                    num8 = 1;
                if (!active_xy(w, cs_add(num6, num8), num7)
                    && !active_xy(w, cs_add(num6, num8), cs_add(num7, 1))) {
                    int flag2 = 0;
                    int32_t k;
                    int32_t l;

                    for (k = cs_sub(num6, 8); k < cs_add(num6, 8);
                         k = cs_add(k, 1)) {
                        for (l = cs_sub(num7, 8); l < cs_add(num7, 8);
                             l = cs_add(l, 1)) {
                            if (in_array(w, k, l) && active_xy(w, k, l)
                                && w->tile_type[tr_tile_id(w, k, l)] == 4u) {
                                flag2 = 1;
                                break;
                            }
                        }
                    }
                    if (!flag2) {
                        rc = place_tile(sim, workspace, cs_add(num6, num8), num7,
                                        4, 1, 1, -1, 7);
                        if (rc != TR_WG_OK)
                            return rc;
                        flag = 1;
                    }
                }
            }
            if (num5 > 1000)
                flag = 1;
        }
    }
    num9 = 4200000.0 / (double)max_x(sim);
    for (m = 0; (double)m < num9; m = cs_add(m, 1)) {
        int32_t num10 = 0;
        int32_t num11;
        int32_t n;
        int32_t num12;
        int32_t num13;
        int32_t num14;
        int32_t num15;
        int32_t num16;
        int32_t num17 = 0;
        int32_t num18 = 0;
        int32_t num19;
        int32_t style = 16;
        int32_t style2 = 13;
        int32_t style3 = 14;
        int32_t style4 = 49;
        int32_t style5 = 4;
        int32_t style6 = 8;
        int32_t style7 = 15;
        int32_t style8 = 9;
        int32_t style9 = 10;
        int32_t style10 = 17;
        int32_t style11 = 25;
        int32_t style12 = 25;
        int32_t style13 = 23;
        int32_t style14 = 25;

        rc = next_range_or_throw(rng, num, cs_sub(max_x(sim), num), SITE_UW_FURN_X,
                                 &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, cs_sub(max_y(sim), 250),
                                 cs_sub(max_y(sim), 20), SITE_UW_FURN_Y, &n);
        if (rc != TR_WG_OK)
            return rc;
        while ((in_array(w, num11, n)
                && w->wall_type[tr_tile_id(w, num11, n)] != 13
                && w->wall_type[tr_tile_id(w, num11, n)] != 14)
               || (in_array(w, num11, n) && active_xy(w, num11, n))) {
            rc = next_range_or_throw(rng, num, cs_sub(max_x(sim), num),
                                     SITE_UW_FURN_X, &num11);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, cs_sub(max_y(sim), 250),
                                     cs_sub(max_y(sim), 20), SITE_UW_FURN_Y, &n);
            if (rc != TR_WG_OK)
                return rc;
            rc = maybe_drunk_hell_x(sim, num, &num11);
            if (rc != TR_WG_OK)
                return rc;
            num10 = cs_add(num10, 1);
            if (num10 > 100000)
                break;
        }
        if (num10 > 100000 || !in_array(w, num11, n)
            || (w->wall_type[tr_tile_id(w, num11, n)] != 13
                && w->wall_type[tr_tile_id(w, num11, n)] != 14)
            || active_xy(w, num11, n))
            continue;
        while (!tr_worldgen_solid_tile(sim, num11, n, 0) && n < cs_sub(max_y(sim), 20))
            n = cs_add(n, 1);
        n = cs_sub(n, 1);
        num12 = num11;
        num13 = num11;
        while (!active_xy(w, num12, n) && tr_worldgen_solid_tile(sim, num12, cs_add(n, 1), 0) > 0)
            num12 = cs_sub(num12, 1);
        num12 = cs_add(num12, 1);
        for (; !active_xy(w, num13, n)
             && tr_worldgen_solid_tile(sim, num13, cs_add(n, 1), 0) > 0;
             num13 = cs_add(num13, 1)) {
        }
        num13 = cs_sub(num13, 1);
        num14 = cs_sub(num13, num12);
        num15 = (num13 + num12) / 2;
        if (!in_array(w, num15, n))
            continue;
        if (active_xy(w, num15, n)
            || (w->wall_type[tr_tile_id(w, num15, n)] != 13
                && w->wall_type[tr_tile_id(w, num15, n)] != 14)
            || tr_worldgen_solid_tile(sim, num15, cs_add(n, 1), 0) <= 0)
            continue;
        rc = next_max_or_throw(rng, 13, SITE_UW_FURN_STYLE, &num16);
        if (rc != TR_WG_OK)
            return rc;
        if (num16 == 0) {
            num17 = 5;
            num18 = 4;
        } else if (num16 == 1) {
            num17 = 4;
            num18 = 3;
        } else if (num16 == 2) {
            num17 = 3;
            num18 = 5;
        } else if (num16 == 3) {
            num17 = 4;
            num18 = 6;
        } else if (num16 == 4) {
            num17 = 3;
            num18 = 3;
        } else if (num16 == 5) {
            num17 = 5;
            num18 = 3;
        } else if (num16 == 6 || num16 == 7 || num16 == 8) {
            num17 = 5;
            num18 = 4;
        } else if (num16 == 9) {
            num17 = 3;
            num18 = 5;
        } else if (num16 == 10) {
            num17 = 5;
            num18 = 3;
        } else if (num16 == 11) {
            num17 = 2;
            num18 = 4;
        } else {
            num17 = 3;
            num18 = 3;
        }
        for (num19 = cs_sub(num15, num17); num19 <= cs_add(num15, num17);
             num19 = cs_add(num19, 1)) {
            int32_t num20;

            for (num20 = cs_sub(n, num18); num20 <= n; num20 = cs_add(num20, 1)) {
                if (in_array(w, num19, num20) && active_xy(w, num19, num20)) {
                    num16 = -1;
                    break;
                }
            }
        }
        if ((double)num14 < (double)num17 * 1.75)
            num16 = -1;
        switch (num16) {
        case 0: {
            int32_t num22;

            rc = place_tile(sim, workspace, num15, n, 14, 1, 0, -1, style2);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_max_or_throw(rng, 6, SITE_UW_FURN_DIR, &num22);
            if (rc != TR_WG_OK)
                return rc;
            if (num22 < 3) {
                rc = place_tile(sim, workspace, cs_add(num15, num22),
                                cs_sub(n, 2), 33, 1, 0, -1, style12);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (!active_xy(w, num15, n))
                break;
            if (!active_xy(w, cs_sub(num15, 2), n)) {
                rc = place_tile(sim, workspace, cs_sub(num15, 2), n, 15, 1, 0,
                                -1, style);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_xy(w, cs_sub(num15, 2), n)) {
                    w->state[tr_tile_id(w, cs_sub(num15, 2), n)].frame_x
                        = (int16_t)(w->state[tr_tile_id(w, cs_sub(num15, 2), n)]
                                        .frame_x
                                    + 18);
                    w->state[tr_tile_id(w, cs_sub(num15, 2), cs_sub(n, 1))]
                        .frame_x
                        = (int16_t)(w->state[tr_tile_id(w, cs_sub(num15, 2),
                                                        cs_sub(n, 1))]
                                        .frame_x
                                    + 18);
                }
            }
            if (!active_xy(w, cs_add(num15, 2), n)) {
                rc = place_tile(sim, workspace, cs_add(num15, 2), n, 15, 1, 0,
                                -1, style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            break;
        }
        case 1: {
            int32_t num21;

            rc = place_tile(sim, workspace, num15, n, 18, 1, 0, -1, style3);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_max_or_throw(rng, 4, SITE_UW_FURN_DIR, &num21);
            if (rc != TR_WG_OK)
                return rc;
            if (num21 < 2) {
                rc = place_tile(sim, workspace, cs_add(num15, num21),
                                cs_sub(n, 1), 33, 1, 0, -1, style12);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (!active_xy(w, num15, n))
                break;
            rc = next_max_or_throw(rng, 2, SITE_UW_FURN_DIR, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                if (!active_xy(w, cs_sub(num15, 1), n)) {
                    rc = place_tile(sim, workspace, cs_sub(num15, 1), n, 15, 1,
                                    0, -1, style);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_xy(w, cs_sub(num15, 1), n)) {
                        w->state[tr_tile_id(w, cs_sub(num15, 1), n)].frame_x
                            = (int16_t)(w->state[tr_tile_id(w, cs_sub(num15, 1), n)]
                                            .frame_x
                                        + 18);
                        w->state[tr_tile_id(w, cs_sub(num15, 1), cs_sub(n, 1))]
                            .frame_x
                            = (int16_t)(w->state[tr_tile_id(w, cs_sub(num15, 1),
                                                            cs_sub(n, 1))]
                                            .frame_x
                                        + 18);
                    }
                }
            } else if (!active_xy(w, cs_add(num15, 2), n)) {
                rc = place_tile(sim, workspace, cs_add(num15, 2), n, 15, 1, 0,
                                -1, style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            break;
        }
        case 2:
            rc = place_tile(sim, workspace, num15, n, 105, 1, 0, -1, style4);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 3:
            rc = place_tile(sim, workspace, num15, n, 101, 1, 0, -1, style5);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 4:
            rc = next_max_or_throw(rng, 2, SITE_UW_FURN_DIR, &draw);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_tile(sim, workspace, num15, n, 15, 1, 0, -1, style);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                w->state[tr_tile_id(w, num15, n)].frame_x
                    = (int16_t)(w->state[tr_tile_id(w, num15, n)].frame_x + 18);
                w->state[tr_tile_id(w, num15, cs_sub(n, 1))].frame_x
                    = (int16_t)(w->state[tr_tile_id(w, num15, cs_sub(n, 1))]
                                    .frame_x
                                + 18);
            }
            break;
        case 5:
            rc = next_max_or_throw(rng, 2, SITE_UW_FURN_DIR, &draw);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_4x2(sim, num15, n, 79, draw == 0 ? 1 : -1, style6);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 6:
            rc = place_tile(sim, workspace, num15, n, 87, 1, 0, -1, style7);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 7:
            rc = place_tile(sim, workspace, num15, n, 88, 1, 0, -1, style8);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 8:
            rc = place_tile(sim, workspace, num15, n, 89, 1, 0, -1, style9);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 9:
            rc = place_tile(sim, workspace, num15, n, 104, 1, 0, -1, style10);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 10:
            rc = next_max_or_throw(rng, 2, SITE_UW_FURN_DIR, &draw);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_4x2(sim, num15, n, 90, draw == 0 ? 1 : -1, style14);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 11:
            rc = place_tile(sim, workspace, num15, n, 93, 1, 0, -1, style13);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 12:
            rc = place_tile(sim, workspace, num15, n, 100, 1, 0, -1, style11);
            if (rc != TR_WG_OK)
                return rc;
            break;
        default:
            break;
        }
    }
    num9 = 420000.0 / (double)max_x(sim);
    for (num23 = 0; (double)num23 < num9; num23 = cs_add(num23, 1)) {
        int32_t num24 = 0;
        int32_t num25;
        int32_t num26;
        int32_t num27;
        int32_t num28;
        int32_t num29;
        int32_t num30;
        int32_t num31;
        int32_t num32;
        int32_t num33;
        int32_t num34;

        rc = next_range_or_throw(rng, num, cs_sub(max_x(sim), num), SITE_UW_PIC_X,
                                 &num25);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, cs_sub(max_y(sim), 250),
                                 cs_sub(max_y(sim), 20), SITE_UW_PIC_Y, &num26);
        if (rc != TR_WG_OK)
            return rc;
        while ((in_array(w, num25, num26)
                && w->wall_type[tr_tile_id(w, num25, num26)] != 13
                && w->wall_type[tr_tile_id(w, num25, num26)] != 14)
               || (in_array(w, num25, num26) && active_xy(w, num25, num26))) {
            rc = next_range_or_throw(rng, num, cs_sub(max_x(sim), num),
                                     SITE_UW_PIC_X, &num25);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, cs_sub(max_y(sim), 250),
                                     cs_sub(max_y(sim), 20), SITE_UW_PIC_Y,
                                     &num26);
            if (rc != TR_WG_OK)
                return rc;
            rc = maybe_drunk_hell_x(sim, num, &num25);
            if (rc != TR_WG_OK)
                return rc;
            num24 = cs_add(num24, 1);
            if (num24 > 100000)
                break;
        }
        if (num24 > 100000)
            continue;
        num27 = num25;
        num28 = num25;
        num29 = num26;
        num30 = num26;
        for (num32 = 0; num32 < 2; num32 = cs_add(num32, 1)) {
            num27 = num25;
            num28 = num25;
            while (!active_xy(w, num27, num26)
                   && (w->wall_type[tr_tile_id(w, num27, num26)] == 13
                       || w->wall_type[tr_tile_id(w, num27, num26)] == 14))
                num27 = cs_sub(num27, 1);
            num27 = cs_add(num27, 1);
            for (; !active_xy(w, num28, num26)
                 && (w->wall_type[tr_tile_id(w, num28, num26)] == 13
                     || w->wall_type[tr_tile_id(w, num28, num26)] == 14);
                 num28 = cs_add(num28, 1)) {
            }
            num28 = cs_sub(num28, 1);
            num25 = (num27 + num28) / 2;
            num29 = num26;
            num30 = num26;
            while (!active_xy(w, num25, num29)
                   && (w->wall_type[tr_tile_id(w, num25, num29)] == 13
                       || w->wall_type[tr_tile_id(w, num25, num29)] == 14))
                num29 = cs_sub(num29, 1);
            num29 = cs_add(num29, 1);
            for (; !active_xy(w, num25, num30)
                 && (w->wall_type[tr_tile_id(w, num25, num30)] == 13
                     || w->wall_type[tr_tile_id(w, num25, num30)] == 14);
                 num30 = cs_add(num30, 1)) {
            }
            num30 = cs_sub(num30, 1);
            num26 = (num29 + num30) / 2;
        }
        num27 = num25;
        num28 = num25;
        while (!active_xy(w, num27, num26) && !active_xy(w, num27, cs_sub(num26, 1))
               && !active_xy(w, num27, cs_add(num26, 1)))
            num27 = cs_sub(num27, 1);
        num27 = cs_add(num27, 1);
        for (; !active_xy(w, num28, num26) && !active_xy(w, num28, cs_sub(num26, 1))
             && !active_xy(w, num28, cs_add(num26, 1));
             num28 = cs_add(num28, 1)) {
        }
        num28 = cs_sub(num28, 1);
        num29 = num26;
        num30 = num26;
        while (!active_xy(w, num25, num29) && !active_xy(w, cs_sub(num25, 1), num29)
               && !active_xy(w, cs_add(num25, 1), num29))
            num29 = cs_sub(num29, 1);
        num29 = cs_add(num29, 1);
        for (; !active_xy(w, num25, num30)
             && !active_xy(w, cs_sub(num25, 1), num30)
             && !active_xy(w, cs_add(num25, 1), num30);
             num30 = cs_add(num30, 1)) {
        }
        num30 = cs_sub(num30, 1);
        num25 = (num27 + num28) / 2;
        num26 = (num29 + num30) / 2;
        num33 = cs_sub(num28, num27);
        num31 = cs_sub(num30, num29);
        if (num33 <= 7 || num31 <= 5)
            continue;
        num34 = 0;
        if (near_picture2(w, num25, num26))
            num34 = -1;
        if (num34 == 0) {
            int32_t pt;
            int32_t ps;

            rc = rand_hell_picture(rng, &pt, &ps);
            if (rc != TR_WG_OK)
                return rc;
            if (!near_picture(w, num25, num26)) {
                rc = place_tile(sim, workspace, num25, num26, pt, 1, 0, -1, ps);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    rc = next_range_or_throw(rng, 16, 22, SITE_UW_BAN_STYLE, &array_s[0]);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, 16, 22, SITE_UW_BAN_STYLE, &array_s[1]);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, 16, 22, SITE_UW_BAN_STYLE, &array_s[2]);
    if (rc != TR_WG_OK)
        return rc;
    while (array_s[1] == array_s[0]) {
        rc = next_range_or_throw(rng, 16, 22, SITE_UW_BAN_STYLE, &array_s[1]);
        if (rc != TR_WG_OK)
            return rc;
    }
    while (array_s[2] == array_s[0] || array_s[2] == array_s[1]) {
        rc = next_range_or_throw(rng, 16, 22, SITE_UW_BAN_STYLE, &array_s[2]);
        if (rc != TR_WG_OK)
            return rc;
    }
    num9 = 420000.0 / (double)max_x(sim);
    for (num35 = 0; (double)num35 < num9; num35 = cs_add(num35, 1)) {
        int32_t num36 = 0;
        int32_t num37;
        int32_t num38;
        int32_t num39;
        int32_t num40;
        int32_t num41;
        int32_t style15 = 32;
        int32_t style16 = 32;

        do {
            rc = next_range_or_throw(rng, num, cs_sub(max_x(sim), num),
                                     SITE_UW_BAN_X, &num37);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, cs_sub(max_y(sim), 250),
                                     cs_sub(max_y(sim), 20), SITE_UW_BAN_Y,
                                     &num38);
            if (rc != TR_WG_OK)
                return rc;
            rc = maybe_drunk_hell_x(sim, num, &num37);
            if (rc != TR_WG_OK)
                return rc;
            num36 = cs_add(num36, 1);
        } while (num36 <= 100000
                 && ((in_array(w, num37, num38)
                      && w->wall_type[tr_tile_id(w, num37, num38)] != 13
                      && w->wall_type[tr_tile_id(w, num37, num38)] != 14)
                     || (in_array(w, num37, num38)
                         && active_xy(w, num37, num38))));
        if (num36 > 100000)
            continue;
        while (!tr_worldgen_solid_tile(sim, num37, num38, 0) && num38 > 10)
            num38 = cs_sub(num38, 1);
        num38 = cs_add(num38, 1);
        if (!in_array(w, num37, num38))
            continue;
        if (w->wall_type[tr_tile_id(w, num37, num38)] != 13
            && w->wall_type[tr_tile_id(w, num37, num38)] != 14)
            continue;
        rc = next_max_or_throw(rng, 3, SITE_UW_BAN_KIND, &num39);
        if (rc != TR_WG_OK)
            return rc;
        if (num39 == 1) {
            num40 = 3;
            num41 = 3;
        } else if (num39 == 2) {
            num40 = 1;
            num41 = 2;
        } else {
            num40 = 1;
            num41 = 3;
        }
        {
            int32_t num42;

            for (num42 = cs_sub(num37, 1); num42 <= cs_add(num37, num40);
                 num42 = cs_add(num42, 1)) {
                int32_t num43;

                for (num43 = num38; num43 <= cs_add(num38, num41);
                     num43 = cs_add(num43, 1)) {
                    size_t tid;

                    if (!in_array(w, num37, num38))
                        continue;
                    tid = tr_tile_id(w, num37, num38);
                    if (num42 < num37 || num42 == cs_add(num37, num40)) {
                        if (active_at(w, tid)) {
                            switch (w->tile_type[tid]) {
                            case 10:
                            case 11:
                            case 34:
                            case 42:
                            case 91:
                                num39 = -1;
                                break;
                            default:
                                break;
                            }
                        }
                    } else if (active_at(w, tid)) {
                        num39 = -1;
                    }
                }
            }
        }
        switch (num39) {
        case 0: {
            int32_t pick;

            rc = next_max_or_throw(rng, 3, SITE_UW_BAN_STYLE, &pick);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_tile(sim, workspace, num37, num38, 91, 1, 0, -1,
                            array_s[pick]);
            if (rc != TR_WG_OK)
                return rc;
            break;
        }
        case 1:
            rc = place_tile(sim, workspace, num37, num38, 34, 1, 0, -1, style15);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 2:
            rc = place_tile(sim, workspace, num37, num38, 42, 1, 0, -1, style16);
            if (rc != TR_WG_OK)
                return rc;
            break;
        default:
            break;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_underworld_liquid_check(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y, int this_type)
{
    return liquid_check(sim, x, y, this_type);
}

int tr_worldgen_underworld_lava_check(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y)
{
    return lava_check(sim, x, y);
}

int tr_worldgen_underworld_honey_check(tr_worldgen_sim_t *sim, int32_t x,
                                       int32_t y)
{
    return honey_check(sim, x, y);
}

int tr_worldgen_underworld_shimmer_check(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y)
{
    return shimmer_check(sim, x, y);
}
