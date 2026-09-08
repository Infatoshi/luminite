#include "terraria/worldgen_dungeon_furniture.h"

#include <stdint.h>
#include <string.h>

#include "terraria/worldgen_pass_032_dungeon.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"


enum {
    SITE_DF_SPIKE_X = 22536,
    SITE_DF_SPIKE_Y = 22537,
    SITE_DF_SPIKE_DIR = 22543,
    SITE_DF_SPIKE_LEN = 22551,
    SITE_DF_SPIKE_VX = 22598,
    SITE_DF_SPIKE_VY = 22599,
    SITE_DF_SPIKE_VDIR = 22603,
    SITE_DF_SPIKE_VLEN = 22611,
    SITE_DF_LIGHT_STY0 = 23307,
    SITE_DF_LIGHT_STY1 = 23308,
    SITE_DF_LIGHT_STY2 = 23316,
    SITE_DF_LIGHT_X = 23323,
    SITE_DF_LIGHT_Y = 23324,
    SITE_DF_LIGHT_CHAND = 23345,
    SITE_DF_LIGHT_SWX = 23375,
    SITE_DF_LIGHT_SWY = 23376,
    SITE_DF_LIGHT_OFF = 23404,
    SITE_DF_TRAP_X = 23288,
    SITE_DF_TRAP_Y = 23289,
    SITE_DF_TRAP_Y2 = 23291,
    SITE_DF_TRAP_DROP = 4610,
    SITE_DF_TRAP_SIDE = 4652,
    SITE_DF_TRAP_PLATE = 4679,
    SITE_DF_BAN_X = 23485,
    SITE_DF_BAN_Y = 23486,
    SITE_DF_BAN_STY = 23516,
    SITE_DF_PIC_X = 23528,
    SITE_DF_PIC_Y = 23529,
    SITE_DF_PIC_KIND = 23609,
    SITE_DF_PIC_KIND2 = 23614,
    SITE_DF_OLD_MAN_GOOD = 65245,
    SITE_DF_GF_X = 23772,
    SITE_DF_GF_Y = 23773,
    SITE_DF_GF_ROLL = 23868,
    SITE_DF_GF_REROLL = 23870,
    SITE_DF_GF_WHILE = 23873,
    SITE_DF_GF_DECO = 23987,
    SITE_DF_GF_DECO2 = 23988,
    SITE_DF_GF_CHAIR = 24010,
    SITE_DF_GF_DIR = 24049,
    SITE_DF_GF_BED = 24059,
    SITE_DF_BOOK = 30818,
    SITE_DF_BONE0 = 24096,
    SITE_DF_BONE1 = 24101,
    SITE_DF_BONE2 = 24113,
    SITE_DF_PIC0 = 24369,
    SITE_DF_PIC1 = 24374,
    SITE_DF_PIC2 = 24376,
    SITE_DF_PIC3 = 24405
};

#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK UINT32_C(0x0e000000)
#endif

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

typedef struct {
    int32_t tile_type;
    int32_t style;
} tr_df_painting_t;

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

static int32_t cs_abs_i32(int32_t x)
{
    if (x >= 0)
        return x;
    return (int32_t)(0u - (uint32_t)x);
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

static int require_workspace(const tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_DF_TILE_SPIKE
        || sim->tile_solid_top_len <= TR_DF_TILE_SPIKE)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int32_t underworld_layer(const tr_worldgen_sim_t *sim)
{
    return cs_sub(max_y(sim), 200);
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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    uint32_t bits = w->state[id].bits;

    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static void clear_slope(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_wire_red(tr_world_t *w, size_t id)
{
    w->state[id].bits |= TR_STATE_WIRE_RED;
}

static int wall_dungeon(uint16_t wall)
{
    return tr_wall_sets_main_wall_dungeon((int32_t)wall);
}

static int tile_dungeon(uint16_t type)
{
    return tr_tile_sets_main_tile_dungeon((int32_t)type);
}

static int tile_cracked(uint16_t type)
{
    return tr_tile_sets_main_tile_cracked((int32_t)type);
}

static int tile_lighted(uint16_t type)
{
    return tr_tile_sets_main_tile_lighted((int32_t)type);
}

static int tile_table(uint16_t type)
{
    return tr_tile_sets_main_tile_table((int32_t)type);
}

static int tile_solid_tbl(const tr_worldgen_sim_t *sim, int32_t type)
{
    int v;

    v = tr_worldgen_tile_solid(sim, type);
    if (v < 0)
        v = tr_worldgen_tbl_solid(type);
    return v;
}

static int tile_solid_top_tbl(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (sim->tile_solid_top != NULL && type >= 0 && type < sim->tile_solid_top_len)
        return sim->tile_solid_top[type] != 0;
    return tr_worldgen_tbl_solid_top(type);
}

static int solid_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int v;

    v = tr_worldgen_solid_tile(sim, x, y, 0);
    if (v < 0)
        return 0;
    return v;
}

static int solid_tile2(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int v;

    v = tr_worldgen_solid_tile2(sim, x, y);
    if (v < 0)
        return 0;
    return v;
}

static int can_hit(tr_worldgen_sim_t *sim, int32_t x1, int32_t y1, int32_t x2,
                   int32_t y2)
{
    tr_collision_query_t cq;

    /* Collision.CanHit reads Main.tileSolid. MakeDungeon 22379 clears
     * crackedType solidity, so the live table must be bound. */
    tr_collision_query_init(&cq, sim->world);
    cq.max_tiles_x = max_x(sim);
    cq.max_tiles_y = max_y(sim);
    cq.tile_solid = sim->tile_solid;
    cq.tile_solid_len = sim->tile_solid_len;
    cq.tile_solid_top = sim->tile_solid_top;
    cq.tile_solid_top_len = sim->tile_solid_top_len;
    return tr_collision_can_hit(&cq, (float)x1, (float)y1, 16, 16, (float)x2,
                                (float)y2, 16, 16);
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

/* Chest.CreateChest. WorldGen.Place3x2 37089-37091. Dressers occupy
 * Main.chest; the furniture workspace counter is not Main.chest. */
static int create_chest(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int *ok)
{
    int32_t index = -1;
    int rc;

    *ok = 0;
    if (sim == NULL || sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_create_chest(sim->chests, x, y, -1, &index);
    if (rc != TR_WG_OK)
        return rc;
    *ok = index >= 0;
    return TR_WG_OK;
}

static int place_chand(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                       uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int flag = 1;
    int32_t num2;
    int32_t num3;
    size_t id;
    int rc;

    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = y; j < cs_add(y, 3); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag = 0;
        }
    }
    rc = tile_id_at(w, x, cs_sub(y, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!nactive_at(w, id) || !tile_solid_tbl(sim, (int32_t)w->tile_type[id])
        || tile_solid_top_tbl(sim, (int32_t)w->tile_type[id]))
        flag = 0;
    if (!flag)
        return TR_WG_OK;
    num2 = cs_mul(cs_mul(style / 36, 18), 6);
    num3 = cs_mul(cs_mul(style, 18), 3);
    for (j = 0; j < 3; j = cs_add(j, 1)) {
        for (i = 0; i < 3; i = cs_add(i, 1)) {
            int32_t tx = cs_add(cs_sub(x, 1), i);
            int32_t ty = cs_add(y, j);

            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y = tr_i32_to_i16(cs_add(num3, cs_mul(j, 18)));
            w->state[id].frame_x = tr_i32_to_i16(cs_add(num2, cs_mul(i, 18)));
            w->tile_type[id] = type;
        }
    }
    return TR_WG_OK;
}

static int place_1x2_top(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t above;
    size_t here;
    size_t below;
    int rc;
    int16_t num;

    rc = tile_id_at(w, x, cs_sub(y, 1), &above);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, y, &here);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &below);
    if (rc != TR_WG_OK)
        return rc;
    if (nactive_at(w, above) && tile_solid_tbl(sim, (int32_t)w->tile_type[above])
        && !tile_solid_top_tbl(sim, (int32_t)w->tile_type[above])
        && !active_at(w, below)) {
        num = tr_i32_to_i16(cs_mul(style, 36));
        set_active(w, here, 1);
        w->state[here].frame_y = num;
        w->state[here].frame_x = 0;
        w->tile_type[here] = type;
        set_active(w, below, 1);
        w->state[below].frame_y = tr_i32_to_i16(cs_add((int32_t)num, 18));
        w->state[below].frame_x = 0;
        w->tile_type[below] = type;
    }
    return TR_WG_OK;
}

static int place_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_mul(style, 18);
    int32_t num2 = 0;
    size_t above;
    size_t id0;
    size_t id1;
    size_t id2;
    int rc;
    int32_t k;

    if (style >= 90) {
        num = cs_sub(num, 1620);
        num2 = cs_add(num2, 54);
    }
    rc = tile_id_at(w, x, cs_sub(y, 1), &above);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, y, &id0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &id1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 2), &id2);
    if (rc != TR_WG_OK)
        return rc;
    if (nactive_at(w, above) && tile_solid_tbl(sim, (int32_t)w->tile_type[above])
        && !tile_solid_top_tbl(sim, (int32_t)w->tile_type[above])
        && !active_at(w, id0) && !active_at(w, id1) && !active_at(w, id2)) {
        size_t ids[3];

        ids[0] = id0;
        ids[1] = id1;
        ids[2] = id2;
        for (k = 0; k < 3; k = cs_add(k, 1)) {
            set_active(w, ids[k], 1);
            w->state[ids[k]].frame_y = tr_i32_to_i16(cs_add(num2, cs_mul(k, 18)));
            w->state[ids[k]].frame_x = tr_i32_to_i16(num);
            w->tile_type[ids[k]] = type;
        }
    }
    return TR_WG_OK;
}

static int place_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (solid_tile2(sim, x, cs_add(y, 1)) && !active_at(w, id)) {
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)type;
        w->state[id].frame_y = tr_i32_to_i16(cs_mul(style, 18));
        w->state[id].frame_x = 0;
    }
    return TR_WG_OK;
}

static int place_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    size_t above;
    size_t here;
    int rc;
    int16_t num;

    rc = tile_id_at(w, x, cs_sub(y, 1), &above);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, y, &here);
    if (rc != TR_WG_OK)
        return rc;
    if (solid_tile2(sim, x, cs_add(y, 1)) && !active_at(w, above)) {
        num = tr_i32_to_i16(cs_mul(style, 40));
        set_active(w, above, 1);
        w->state[above].frame_y = num;
        w->state[above].frame_x = 0;
        w->tile_type[above] = type;
        set_active(w, here, 1);
        w->state[here].frame_y = tr_i32_to_i16(cs_add((int32_t)num, 18));
        w->state[here].frame_x = 0;
        w->tile_type[here] = type;
    }
    return TR_WG_OK;
}

static int place_2x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    size_t a;
    size_t b;
    int rc;
    int flag = 0;

    rc = tile_id_at(w, x, y, &a);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), y, &b);
    if (rc != TR_WG_OK)
        return rc;
    if (type != 29 && type != 103 && solid_tile2(sim, x, cs_add(y, 1))
        && solid_tile2(sim, cs_add(x, 1), cs_add(y, 1)) && !active_at(w, a)
        && !active_at(w, b))
        flag = 1;
    else if ((type == 29 || type == 103)) {
        size_t da;
        size_t db;

        rc = tile_id_at(w, x, cs_add(y, 1), &da);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, cs_add(x, 1), cs_add(y, 1), &db);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, da) && active_at(w, db)
            && tile_table(w->tile_type[da]) && tile_table(w->tile_type[db])
            && !active_at(w, a) && !active_at(w, b))
            flag = 1;
    }
    if (flag) {
        set_active(w, a, 1);
        w->state[a].frame_y = 0;
        w->state[a].frame_x = tr_i32_to_i16(cs_mul(36, style));
        w->tile_type[a] = type;
        set_active(w, b, 1);
        w->state[b].frame_y = 0;
        w->state[b].frame_x = tr_i32_to_i16(cs_add(cs_mul(36, style), 18));
        w->tile_type[b] = type;
    }
    return TR_WG_OK;
}

static int place_1x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_mul(style, 18);
    int32_t num2 = 3;
    int flag = 1;
    int32_t i;
    int rc;
    size_t id;

    if (type == 92)
        num2 = 6;
    for (i = cs_add(cs_sub(y, num2), 1); i < cs_add(y, 1); i = cs_add(i, 1)) {
        rc = tile_id_at(w, x, i, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            flag = 0;
        if (type == 93 && w->liquid[id].amount > 0)
            flag = 0;
    }
    if (flag && solid_tile2(sim, x, cs_add(y, 1))) {
        int32_t j;

        for (j = 0; j < num2; j = cs_add(j, 1)) {
            int32_t ty = cs_add(cs_add(cs_sub(y, num2), 1), j);

            rc = tile_id_at(w, x, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y =
                tr_i32_to_i16(cs_add(cs_mul(j, 18), cs_mul(num2, num)));
            w->state[id].frame_x = 0;
            w->tile_type[id] = type;
        }
    }
    return TR_WG_OK;
}

static int place_2x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                      uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_mul(style, 36);
    int32_t num2 = 0;
    int32_t num3 = 3;
    int flag = 1;
    int32_t i;
    int rc;
    size_t id;
    uint16_t t = type;

    if (t == 105 && style == 34) {
        t = 349;
        style = 0;
        num = 0;
    }
    if (t == 105) {
        int32_t num4 = style / 55;

        num = cs_sub(num, cs_mul(1980, num4));
        num2 = cs_add(num2, cs_mul(54, num4));
    }
    if (t == 104)
        num3 = 5;
    if (t == 207)
        num3 = 4;
    for (i = cs_add(cs_sub(y, num3), 1); i < cs_add(y, 1); i = cs_add(i, 1)) {
        rc = tile_id_at(w, x, i, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            flag = 0;
        rc = tile_id_at(w, cs_add(x, 1), i, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id))
            flag = 0;
    }
    if (flag && solid_tile2(sim, x, cs_add(y, 1))
        && solid_tile2(sim, cs_add(x, 1), cs_add(y, 1))) {
        int32_t j;

        for (j = 0; j < num3; j = cs_add(j, 1)) {
            int32_t ty = cs_add(cs_add(cs_sub(y, num3), 1), j);

            rc = tile_id_at(w, x, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y = tr_i32_to_i16(cs_add(num2, cs_mul(j, 18)));
            w->state[id].frame_x = tr_i32_to_i16(num);
            w->tile_type[id] = t;
            rc = tile_id_at(w, cs_add(x, 1), ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y = tr_i32_to_i16(cs_add(num2, cs_mul(j, 18)));
            w->state[id].frame_x = tr_i32_to_i16(cs_add(num, 18));
            w->tile_type[id] = t;
        }
    }
    return TR_WG_OK;
}

static int place_3x2(tr_worldgen_sim_t *sim,
                     tr_worldgen_dungeon_furniture_workspace_t *ws, int32_t x,
                     int32_t y, uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag2 = 1;
    int32_t i;
    int32_t j;
    int32_t num;
    int rc;
    size_t id;
    int16_t num2;

    (void)ws;
    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5
        || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    num = cs_sub(y, 1);
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = num; j < cs_add(y, 1); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag2 = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag2 = 0;
    }
    if (tr_tile_sets_basic_dresser((int32_t)type)) {
        int ok = 0;

        rc = create_chest(sim, cs_sub(x, 1), cs_sub(y, 1), &ok);
        if (rc != TR_WG_OK)
            return rc;
        if (!ok)
            flag2 = 0;
    }
    if (!flag2)
        return TR_WG_OK;
    num2 = tr_i32_to_i16(cs_mul(54, style));
    rc = tile_id_at(w, cs_sub(x, 1), cs_sub(y, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = num2;
    w->tile_type[id] = type;
    rc = tile_id_at(w, x, cs_sub(y, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = tr_i32_to_i16(cs_add((int32_t)num2, 18));
    w->tile_type[id] = type;
    rc = tile_id_at(w, cs_add(x, 1), cs_sub(y, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = tr_i32_to_i16(cs_add((int32_t)num2, 36));
    w->tile_type[id] = type;
    rc = tile_id_at(w, cs_sub(x, 1), y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 18;
    w->state[id].frame_x = num2;
    w->tile_type[id] = type;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 18;
    w->state[id].frame_x = tr_i32_to_i16(cs_add((int32_t)num2, 18));
    w->tile_type[id] = type;
    rc = tile_id_at(w, cs_add(x, 1), y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->state[id].frame_y = 18;
    w->state[id].frame_x = tr_i32_to_i16(cs_add((int32_t)num2, 36));
    w->tile_type[id] = type;
    return TR_WG_OK;
}

static int place_3x3(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t num = 0;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;
    int32_t num2;

    num = -2;
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 2); j < cs_add(y, 1); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag = 0;
        }
    }
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        if (!solid_tile2(sim, i, cs_add(y, 1))) {
            flag = 0;
            break;
        }
    }
    if (!flag)
        return TR_WG_OK;
    num2 = cs_mul(cs_mul(style, 18), 3);
    for (j = 0; j < 3; j = cs_add(j, 1)) {
        for (i = 0; i < 3; i = cs_add(i, 1)) {
            int32_t tx = cs_add(cs_sub(x, 1), i);
            int32_t ty = cs_add(cs_add(y, num), j);

            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y = tr_i32_to_i16(cs_mul(j, 18));
            w->state[id].frame_x = tr_i32_to_i16(cs_add(num2, cs_mul(i, 18)));
            w->tile_type[id] = type;
        }
    }
    return TR_WG_OK;
}

static int place_3x4(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;
    int32_t num;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5
        || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 3); j < cs_add(y, 1); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num = cs_mul(style, 54);
    for (j = -3; j <= 0; j = cs_add(j, 1)) {
        int16_t frame_y = tr_i32_to_i16(cs_mul(cs_add(3, j), 18));

        rc = tile_id_at(w, cs_sub(x, 1), cs_add(y, j), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->state[id].frame_y = frame_y;
        w->state[id].frame_x = tr_i32_to_i16(num);
        w->tile_type[id] = type;
        rc = tile_id_at(w, x, cs_add(y, j), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->state[id].frame_y = frame_y;
        w->state[id].frame_x = tr_i32_to_i16(cs_add(num, 18));
        w->tile_type[id] = type;
        rc = tile_id_at(w, cs_add(x, 1), cs_add(y, j), &id);
        if (rc != TR_WG_OK)
            return rc;
        set_active(w, id, 1);
        w->state[id].frame_y = frame_y;
        w->state[id].frame_x = tr_i32_to_i16(cs_add(num, 36));
        w->tile_type[id] = type;
    }
    return TR_WG_OK;
}

static int place_4x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t direction, int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;
    int16_t num = 0;
    int32_t num2;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5
        || y > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 3); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag = 0;
        }
        if (!solid_tile2(sim, i, cs_add(y, 1)))
            flag = 0;
    }
    if (direction == 1)
        num = 72;
    num2 = cs_mul(36, style);
    if (!flag)
        return TR_WG_OK;
    for (j = 0; j < 2; j = cs_add(j, 1)) {
        for (i = 0; i < 4; i = cs_add(i, 1)) {
            int32_t tx = cs_add(cs_sub(x, 1), i);
            int32_t ty = cs_add(cs_sub(y, 1), j);

            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_y = tr_i32_to_i16(cs_add(num2, cs_mul(j, 18)));
            w->state[id].frame_x = tr_i32_to_i16(cs_add((int32_t)num, cs_mul(i, 18)));
            w->tile_type[id] = type;
        }
    }
    return TR_WG_OK;
}

static int place_2x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t ox = x;
    int32_t oy = y;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;
    int32_t num;

    if (type == 95 || type == 126)
        oy = cs_add(oy, 1);
    if (ox < 5 || ox > cs_sub(max_x(sim), 5) || oy < 5
        || oy > cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    for (i = cs_sub(ox, 1); i < cs_add(ox, 1); i = cs_add(i, 1)) {
        for (j = cs_sub(oy, 1); j < cs_add(oy, 1); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || (type == 98 && w->liquid[id].amount > 0))
                return TR_WG_OK;
        }
        if (type == 95 || type == 126) {
            rc = tile_id_at(w, i, cs_sub(oy, 2), &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!nactive_at(w, id)
                || !tile_solid_tbl(sim, (int32_t)w->tile_type[id])
                || tile_solid_top_tbl(sim, (int32_t)w->tile_type[id]))
                return TR_WG_OK;
        } else if (type != 132) {
            rc = tile_id_at(w, i, cs_add(oy, 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!nactive_at(w, id)
                || (!solid_tile2(sim, i, cs_add(oy, 1))
                    && !tile_table(w->tile_type[id])))
                return TR_WG_OK;
        }
    }
    ox = cs_sub(ox, 1);
    oy = cs_sub(oy, 1);
    num = (type == 172) ? 38 : 36;
    for (i = 0; i < 2; i = cs_add(i, 1)) {
        for (j = 0; j < 2; j = cs_add(j, 1)) {
            rc = tile_id_at(w, cs_add(ox, i), cs_add(oy, j), &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(i, 18));
            w->state[id].frame_y =
                tr_i32_to_i16(cs_add(cs_mul(style, num), cs_mul(j, 18)));
            w->tile_type[id] = type;
        }
    }
    return TR_WG_OK;
}

static int place_on_table_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t below;
    int flag = 0;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &below);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, id) && nactive_at(w, below) && tile_table(w->tile_type[below]))
        flag = 1;
    if (type == 78 && !active_at(w, id) && nactive_at(w, below)
        && tile_solid_tbl(sim, (int32_t)w->tile_type[below]) && !half_at(w, below)
        && slope_at(w, below) == 0)
        flag = 1;
    if (flag) {
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)type;
        if (type == 33) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = tr_i32_to_i16(cs_mul(style, 22));
        } else {
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(style, 18));
            w->state[id].frame_y = 0;
        }
        if (type == 50) {
            int32_t n;

            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_DF_BOOK, &n);
            if (rc != TR_WG_OK)
                return rc;
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(18, n));
        }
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
    int32_t j;
    int rc;
    size_t id;
    int32_t num3 = 0;
    int32_t st = style;
    int32_t num4;
    int32_t num5;

    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 3); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || w->wall_type[id] == 0) {
                flag = 0;
                break;
            }
        }
    }
    if (!flag)
        return TR_WG_OK;
    while (st > 35) {
        num3 = cs_add(num3, 1);
        st = cs_sub(st, 36);
    }
    num4 = cs_mul(st, 54);
    num5 = cs_mul(num3, 54);
    for (i = num; i < cs_add(num, 3); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 3); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->tile_type[id] = type;
            w->state[id].frame_x =
                tr_i32_to_i16(cs_add(num4, cs_mul(18, cs_sub(i, num))));
            w->state[id].frame_y =
                tr_i32_to_i16(cs_add(num5, cs_mul(18, cs_sub(j, num2))));
        }
    }
    return TR_WG_OK;
}

static int place_4x3_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = cs_sub(x, 1);
    int32_t num2 = cs_sub(y, 1);
    int flag = 1;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;
    int32_t num4;

    for (i = num; i < cs_add(num, 4); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 3); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || w->wall_type[id] == 0) {
                flag = 0;
                break;
            }
        }
    }
    if (!flag)
        return TR_WG_OK;
    num4 = cs_mul(style, 54);
    for (i = num; i < cs_add(num, 4); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 3); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->tile_type[id] = type;
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(18, cs_sub(i, num)));
            w->state[id].frame_y =
                tr_i32_to_i16(cs_add(num4, cs_mul(18, cs_sub(j, num2))));
        }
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
    int32_t j;
    int rc;
    size_t id;
    int32_t num3 = 27;
    int32_t num4;
    int32_t num5;

    for (i = num; i < cs_add(num, 6); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 4); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || w->wall_type[id] == 0) {
                flag = 0;
                break;
            }
        }
    }
    if (!flag)
        return TR_WG_OK;
    num4 = cs_mul(style / num3, 108);
    num5 = cs_mul(style % num3, 72);
    for (i = num; i < cs_add(num, 6); i = cs_add(i, 1)) {
        for (j = num2; j < cs_add(num2, 4); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->tile_type[id] = type;
            w->state[id].frame_x =
                tr_i32_to_i16(cs_add(num4, cs_mul(18, cs_sub(i, num))));
            w->state[id].frame_y =
                tr_i32_to_i16(cs_add(num5, cs_mul(18, cs_sub(j, num2))));
        }
    }
    return TR_WG_OK;
}

static int switch_anchor_ok(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return 0;
    if (!nactive_at(w, id) || half_at(w, id)
        || tr_tile_sets_not_really_solid((int32_t)w->tile_type[id])
        || slope_at(w, id) != 0)
        return 0;
    if (solid_tile(sim, x, y) || tr_tile_sets_is_beam((int32_t)w->tile_type[id]))
        return 1;
    if (w->tile_type[id] == 5u) {
        size_t a;
        size_t b;

        if (tile_id_at(w, x, cs_sub(y, 1), &a) != TR_WG_OK)
            return 0;
        if (tile_id_at(w, x, cs_add(y, 1), &b) != TR_WG_OK)
            return 0;
        if (w->tile_type[a] == 5u && w->tile_type[b] == 5u)
            return 1;
    }
    return 0;
}

static int place_switch_136(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;
    int ok = 0;

    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (switch_anchor_ok(sim, cs_sub(i, 1), j)
        || switch_anchor_ok(sim, cs_add(i, 1), j))
        ok = 1;
    if (!ok) {
        size_t below;

        rc = tile_id_at(w, i, cs_add(j, 1), &below);
        if (rc != TR_WG_OK)
            return rc;
        if (nactive_at(w, below) && !half_at(w, below)
            && solid_tile(sim, i, cs_add(j, 1)) && slope_at(w, below) == 0)
            ok = 1;
    }
    if (!ok && w->wall_type[id] > 0)
        ok = 1;
    if (ok) {
        set_active(w, id, 1);
        w->tile_type[id] = TR_DF_TILE_SWITCH;
    }
    return TR_WG_OK;
}

/*
 * Inlined PlaceTile for dungeon furniture types. SquareTileFrame of
 * frame-important furniture is skipped: tile-core does not support these
 * types and C# TileFrame of frame-important tiles does not draw genRand.
 */
static int place_tile_furniture(tr_worldgen_sim_t *sim,
                                tr_worldgen_dungeon_furniture_workspace_t *ws,
                                int32_t i, int32_t j, int32_t type, int mute,
                                int forced, int32_t plr, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;
    int solid_num;

    (void)mute;
    (void)plr;
    if (sim->gen && in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    solid_num = tile_solid_tbl(sim, type);
    {
        tr_collision_query_t cq;
        tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];
        int32_t n = 0;
        int32_t k;
        int empty = 0;

        /* Collision.EmptyTile, WorldGen.cs 42884. Old Man is live. */
        tr_collision_query_init(&cq, w);
        cq.max_tiles_x = max_x(sim);
        cq.max_tiles_y = max_y(sim);
        for (k = 0; k < TR_WG_NPC_CAP && n < TR_CQ_MAX_NPCS; k++) {
            if (!sim->npcs[k].active)
                continue;
            npcs[n].active = 1;
            npcs[n].dead = 0;
            npcs[n].ghost = 0;
            npcs[n].x = (int32_t)sim->npcs[k].pos_x;
            npcs[n].y = (int32_t)sim->npcs[k].pos_y;
            npcs[n].width = sim->npcs[k].width;
            npcs[n].height = sim->npcs[k].height;
            n++;
        }
        cq.npcs = npcs;
        cq.npc_count = n;
        rc = tr_collision_empty_tile(&cq, i, j, 0, &empty);
        if (rc != TR_CQ_OK)
            return TR_WG_ERR_RANGE;
        if (!(forced || empty || !solid_num))
            return TR_WG_OK;
    }
    if (tr_tile_sets_resets_half_brick_placement_attempt(type)
        && (!active_at(w, id)
            || !tr_tile_sets_main_tile_frame_important(
                   (int32_t)w->tile_type[id]))) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    switch (type) {
    case 136:
        rc = place_switch_136(sim, i, j);
        break;
    case 137:
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)type;
        w->state[id].frame_y = tr_i32_to_i16(cs_mul(18, style));
        rc = TR_WG_OK;
        break;
    case 34:
        rc = place_chand(sim, i, j, (uint16_t)type, style);
        break;
    case 42:
        rc = place_1x2_top(sim, i, j, (uint16_t)type, style);
        break;
    case 91:
        rc = place_banner(sim, i, j, (uint16_t)type, style);
        break;
    case 135:
        rc = place_1x1(sim, i, j, type, style);
        break;
    case 15:
        rc = place_1x2(sim, i, j, (uint16_t)type, style);
        break;
    case 18:
    case 103:
        rc = place_2x1(sim, i, j, (uint16_t)type, style);
        break;
    case 93:
        rc = place_1x_x(sim, i, j, (uint16_t)type, style);
        break;
    case 104:
    case 105:
        rc = place_2x_x(sim, i, j, (uint16_t)type, style);
        break;
    case 14:
    case 86:
    case 87:
    case 88:
    case 89:
        rc = place_3x2(sim, ws, i, j, (uint16_t)type, style);
        break;
    case 354:
    case 355:
        rc = place_3x3(sim, i, j, (uint16_t)type, style);
        break;
    case 101:
        rc = place_3x4(sim, i, j, (uint16_t)type, style);
        break;
    case 79:
    case 90:
        rc = place_4x2(sim, i, j, (uint16_t)type, 1, style);
        break;
    case 100:
        rc = place_2x2(sim, i, j, (uint16_t)type, style);
        break;
    case 13:
    case 33:
    case 49:
    case 50:
        rc = place_on_table_1x1(sim, i, j, type, style);
        break;
    case 240:
        rc = place_3x3_wall(sim, i, j, (uint16_t)type, style);
        break;
    case 241:
        rc = place_4x3_wall(sim, i, j, (uint16_t)type, style);
        break;
    case 242:
        rc = place_6x4_wall(sim, i, j, (uint16_t)type, style);
        break;
    default:
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_pass_032_square_tile_frame(sim, i, j, 1);
}

static int wire_path(tr_world_t *w, int32_t *px, int32_t *py, int32_t tx,
                     int32_t ty)
{
    size_t id;
    int rc;

    rc = tile_id_at(w, *px, *py, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_wire_red(w, id);
    if (*px > tx)
        *px = cs_sub(*px, 1);
    if (*px < tx)
        *px = cs_add(*px, 1);
    rc = tile_id_at(w, *px, *py, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_wire_red(w, id);
    if (*py > ty)
        *py = cs_sub(*py, 1);
    if (*py < ty)
        *py = cs_add(*py, 1);
    rc = tile_id_at(w, *px, *py, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_wire_red(w, id);
    return TR_WG_OK;
}

static int is_tile_nearby(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t type, int32_t distance, int *found)
{
    int32_t i;
    int32_t j;
    const tr_world_t *w = sim->world;

    *found = 0;
    for (i = cs_sub(x, distance); i <= cs_add(x, distance); i = cs_add(i, 1)) {
        for (j = cs_sub(y, distance); j <= cs_add(y, distance);
             j = cs_add(j, 1)) {
            size_t id;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            if (tile_id_at(w, i, j, &id) != TR_WG_OK)
                continue;
            if (active_at(w, id) && (int32_t)w->tile_type[id] == type) {
                *found = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int place_trap_type0(tr_worldgen_sim_t *sim,
                            tr_worldgen_dungeon_furniture_workspace_t *ws,
                            int32_t x2, int32_t y2, int *placed)
{
    tr_world_t *w = sim->world;
    int32_t num = y2;
    size_t id;
    int rc;
    int nearby = 0;
    int flag = 0;
    int flag2 = 0;
    double dx;
    double dy;
    double dist2;
    int32_t num20;
    int32_t num21;
    int32_t num22;
    int32_t num23;
    int32_t num24;
    int32_t num25;
    int flag = 0;
    int flag2 = 0;
    int flag5 = 0;
    int flag6 = 0;
    int32_t num26;
    int32_t drop;
    int32_t style;
    int32_t num27;
    int32_t num28;

    *placed = 0;
    dx = (double)x2 - ws->shimmer_x;
    dy = (double)y2 - ws->shimmer_y;
    dist2 = dx * dx + dy * dy;
    if (dist2 < 100.0 * 100.0)
        return TR_WG_OK;
    /* WorldGen.cs 4536-4546, 4576-4583: lava (flag) and underworld-depth
     * (flag2 at maxTilesY-300) dart traps are rejected when type is 0.
     * MakeDungeon_Traps always type 0, so it returns before Next(3). */
    while (!solid_tile(sim, x2, num)) {
        num = cs_add(num, 1);
        if (num > cs_sub(max_y(sim), 10))
            return TR_WG_OK;
        if (num >= cs_sub(max_y(sim), 300))
            flag2 = 1;
    }
    num = cs_sub(num, 1);
    rc = is_tile_nearby(sim, x2, num, 70, 20, &nearby);
    if (rc != TR_WG_OK)
        return rc;
    if (nearby)
        return TR_WG_OK;
    rc = tile_id_at(w, x2, num, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] == 87u)
        return TR_WG_OK;
    /* WorldGen.cs 4555-4556, 4576-4583. MakeDungeon_Traps always type 0. */
    if (w->liquid[id].amount > 0 && tr_worldgen_tile_lava(w, id))
        flag = 1;
    if (!tr_worldgen_in_world_sim(sim, x2, num, 3))
        return TR_WG_OK;
    if (flag || flag2)
        return TR_WG_OK;
    {
        int32_t ax;
        int32_t ay;
        int blocked = 0;

        for (ax = cs_sub(x2, 1); ax <= cs_add(x2, 1) && !blocked;
             ax = cs_add(ax, 1)) {
            for (ay = cs_sub(num, 2); ay <= num; ay = cs_add(ay, 1)) {
                rc = tile_id_at(w, ax, ay, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (nactive_at(w, id)) {
                    blocked = 1;
                    break;
                }
            }
        }
        if (blocked)
            return TR_WG_OK;
    }
    rc = tile_id_at(w, x2, cs_add(num, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id] == 48u || w->tile_type[id] == 232u)
        return TR_WG_OK;
    num20 = x2;
    num21 = num;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_DF_TRAP_DROP, &drop);
    if (rc != TR_WG_OK)
        return rc;
    num21 = cs_sub(num21, drop);
    while (!solid_tile(sim, num20, num21)) {
        rc = tile_id_at(w, num20, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tile_cracked(w->tile_type[id]))
            break;
        num20 = cs_sub(num20, 1);
        if (num20 < 0)
            return TR_WG_OK;
    }
    num22 = num20;
    num20 = x2;
    while (!solid_tile(sim, num20, num21)) {
        rc = tile_id_at(w, num20, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tile_cracked(w->tile_type[id]))
            break;
        num20 = cs_add(num20, 1);
        if (num20 > max_x(sim))
            return TR_WG_OK;
    }
    num23 = num20;
    num24 = cs_sub(x2, num22);
    num25 = cs_sub(num23, x2);
    if (num24 > 5 && num24 < 50)
        flag5 = 1;
    if (num25 > 5 && num25 < 50)
        flag6 = 1;
    if (flag5 && !solid_tile(sim, num22, cs_add(num21, 1)))
        flag5 = 0;
    if (flag6 && !solid_tile(sim, num23, cs_add(num21, 1)))
        flag6 = 0;
    if (flag5) {
        rc = tile_id_at(w, num22, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
            flag5 = 0;
        rc = tile_id_at(w, num22, cs_add(num21, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
            flag5 = 0;
    }
    if (flag6) {
        rc = tile_id_at(w, num23, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
            flag6 = 0;
        rc = tile_id_at(w, num23, cs_add(num21, 1), &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[id] == 10u || w->tile_type[id] == 48u)
            flag6 = 0;
    }
    num26 = 0;
    if (flag5 && flag6) {
        int32_t side;

        num26 = 1;
        num20 = num22;
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_TRAP_SIDE, &side);
        if (rc != TR_WG_OK)
            return rc;
        if (side == 0) {
            num20 = num23;
            num26 = -1;
        }
    } else if (flag6) {
        num20 = num23;
        num26 = -1;
    } else {
        if (!flag5) {
            /* WorldGen.cs:4663 trapDiag[type, 0]++. MakeDungeon_Traps type 0. */
            sim->trap_diag[0][0] = cs_add(sim->trap_diag[0][0], 1);
            ws->trap_diag[0] = cs_add(ws->trap_diag[0], 1);
            return TR_WG_OK;
        }
        num20 = num22;
        num26 = 1;
    }
    rc = tile_id_at(w, num20, num21, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[id] == 190u) {
        /* WorldGen.cs:4672 trapDiag[type, 0]++. */
        sim->trap_diag[0][0] = cs_add(sim->trap_diag[0][0], 1);
        ws->trap_diag[0] = cs_add(ws->trap_diag[0], 1);
        return TR_WG_OK;
    }
    rc = tile_id_at(w, x2, num, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] > 0)
        style = 2;
    else {
        rc = next_range_or_throw(&sim->gen_rand, 2, 4, SITE_DF_TRAP_PLATE,
                                 &style);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = place_tile_furniture(sim, ws, x2, num, 135, 1, 1, -1, style);
    if (rc != TR_WG_OK)
        return rc;
    /* INTEGRATE: replace with tr_worldgen_kill_tile_basic once tile-core
     * SquareTileFrame covers dungeon brick 41/43/44. KillTile of those
     * types currently returns TR_WG_ERR_UNIMPLEMENTED from framing. */
    rc = tile_id_at(w, num20, num21, &id);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 46540-46541 KillTile: ClearBlockPaintAndCoating +
     * frameNumber(0). The standin cannot SquareTileFrame dungeon brick. */
    w->state[id].bits &= ~(TR_STATE_ACTIVE | TR_STATE_ACTUATED
                           | TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK
                           | TR_STATE_FRAME_NUMBER_MASK);
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->tile_type[id] = 0;
    rc = place_tile_furniture(sim, ws, num20, num21, 137, 1, 1, -1, 0);
    if (rc != TR_WG_OK)
        return rc;
    if (num26 == 1) {
        rc = tile_id_at(w, num20, num21, &id);
        if (rc != TR_WG_OK)
            return rc;
        w->state[id].frame_x =
            tr_i32_to_i16(cs_add((int32_t)w->state[id].frame_x, 18));
    }
    num27 = x2;
    num28 = num;
    while (num27 != num20 || num28 != num21) {
        rc = wire_path(w, &num27, &num28, num20, num21);
        if (rc != TR_WG_OK)
            return rc;
    }
    /* WorldGen.cs:4706 trapDiag[type, 1]++. */
    sim->trap_diag[0][1] = cs_add(sim->trap_diag[0][1], 1);
    ws->trap_diag[1] = cs_add(ws->trap_diag[1], 1);
    *placed = 1;
    return TR_WG_OK;
}

static int rand_bone_picture(tr_worldgen_sim_t *sim, tr_df_painting_t *out)
{
    int32_t num;
    int32_t num2 = 0;
    int rc;

    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_BONE0, &num);
    if (rc != TR_WG_OK)
        return rc;
    switch (num) {
    case 0:
        num = 240;
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_BONE1, &num2);
        if (rc != TR_WG_OK)
            return rc;
        switch (num2) {
        case 0:
            num2 = 16;
            break;
        case 1:
            num2 = 17;
            break;
        default:
            break;
        }
        break;
    case 1:
        num = 241;
        rc = next_max_or_throw(&sim->gen_rand, 9, SITE_DF_BONE2, &num2);
        if (rc != TR_WG_OK)
            return rc;
        break;
    default:
        break;
    }
    out->tile_type = num;
    out->style = num2;
    return TR_WG_OK;
}

static int rand_picture_tile(tr_worldgen_sim_t *sim, tr_df_painting_t *out)
{
    int32_t num;
    int32_t num2 = 0;
    int rc;

    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_DF_PIC0, &num);
    if (rc != TR_WG_OK)
        return rc;
    if (num <= 1) {
        num = 240;
        rc = next_max_or_throw(&sim->gen_rand, 7, SITE_DF_PIC1, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (num2 == 6) {
            rc = next_max_or_throw(&sim->gen_rand, 7, SITE_DF_PIC2, &num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        switch (num2) {
        case 0:
            num2 = 12;
            break;
        case 1:
            num2 = 13;
            break;
        case 2:
            num2 = 14;
            break;
        case 3:
            num2 = 15;
            break;
        case 4:
            num2 = 18;
            break;
        case 5:
            num2 = 19;
            break;
        case 6:
            num2 = 23;
            break;
        default:
            break;
        }
    } else if (num == 2) {
        num = 242;
        rc = next_max_or_throw(&sim->gen_rand, 17, SITE_DF_PIC3, &num2);
        if (rc != TR_WG_OK)
            return rc;
        switch (num2) {
        case 14:
            num2 = 15;
            break;
        case 15:
            num2 = 16;
            break;
        case 16:
            num2 = 30;
            break;
        default:
            break;
        }
    }
    out->tile_type = num;
    out->style = num2;
    return TR_WG_OK;
}

static int near_picture(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int *near)
{
    const tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int rc;
    size_t id;

    *near = 0;
    for (i = cs_sub(x, 4); i <= cs_add(x, 3); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 3); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)) {
                *near = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int near_picture2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int *near)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int rc;
    int32_t i;
    int32_t j;
    uint16_t wall;

    *near = 0;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    wall = w->wall_type[id];
    if (wall != 7u && wall != 8u && wall != 9u) {
        for (i = cs_sub(x, 8); i <= cs_add(x, 8); i = cs_add(i, 1)) {
            for (j = cs_sub(y, 5); j <= cs_add(y, 5); j = cs_add(j, 1)) {
                rc = tile_id_at(w, i, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id)
                    && (w->tile_type[id] == 240u || w->tile_type[id] == 241u
                        || w->tile_type[id] == 242u)) {
                    *near = 1;
                    return TR_WG_OK;
                }
            }
        }
    } else {
        for (i = cs_sub(x, 15); i <= cs_add(x, 15); i = cs_add(i, 1)) {
            for (j = cs_sub(y, 10); j <= cs_add(y, 10); j = cs_add(j, 1)) {
                rc = tile_id_at(w, i, j, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id)
                    && (w->tile_type[id] == 240u || w->tile_type[id] == 241u
                        || w->tile_type[id] == 242u)) {
                    *near = 1;
                    return TR_WG_OK;
                }
            }
        }
    }
    return TR_WG_OK;
}

static int unique_three_next7(tr_rng_stream_t *rng, int32_t out[3])
{
    int rc;

    rc = next_max_or_throw(rng, 7, SITE_DF_LIGHT_STY0, &out[0]);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_max_or_throw(rng, 7, SITE_DF_LIGHT_STY1, &out[1]);
    if (rc != TR_WG_OK)
        return rc;
    while (out[1] == out[0]) {
        rc = next_max_or_throw(rng, 7, SITE_DF_LIGHT_STY1, &out[1]);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = next_max_or_throw(rng, 7, SITE_DF_LIGHT_STY2, &out[2]);
    if (rc != TR_WG_OK)
        return rc;
    while (out[2] == out[0] || out[2] == out[1]) {
        rc = next_max_or_throw(rng, 7, SITE_DF_LIGHT_STY2, &out[2]);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int preflight(tr_worldgen_sim_t *sim,
                     tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_workspace(ws);
    if (rc != TR_WG_OK)
        return rc;
    return require_tables(sim);
}

int tr_worldgen_dungeon_spikes_horizontal(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    int32_t num13 = 0;
    int32_t num14 = 1000;
    int32_t num15 = 0;
    int32_t num16;
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num16 = max_x(sim) / 100;
    while (num15 < num16) {
        int32_t num17;
        int32_t num18;
        int32_t num19;
        size_t id;
        int32_t surf;

        num13 = cs_add(num13, 1);
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_SPIKE_X, &num17);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(sim->main_world_surface, &surf);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, cs_add(surf, 25), ws->d_max_y,
                                 SITE_DF_SPIKE_Y, &num18);
        if (rc != TR_WG_OK)
            return rc;
        num19 = num17;
        rc = tile_id_at(w, num17, num18, &id);
        if (rc != TR_WG_OK)
            return rc;
        if ((int32_t)w->wall_type[id] == ws->wall_type && !active_at(w, id)) {
            int32_t num20 = 1;
            int32_t dir;
            size_t a;
            size_t b;
            size_t c;
            size_t d;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_SPIKE_DIR, &dir);
            if (rc != TR_WG_OK)
                return rc;
            if (dir == 0)
                num20 = -1;
            for (;;) {
                rc = tile_id_at(w, num17, num18, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    break;
                num18 = cs_add(num18, num20);
            }
            rc = tile_id_at(w, cs_sub(num17, 1), num18, &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_add(num17, 1), num18, &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_sub(num17, 1), cs_sub(num18, num20), &c);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_add(num17, 1), cs_sub(num18, num20), &d);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num17, num18, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, a) && active_at(w, b)
                && w->tile_type[a] != ws->cracked_type && !active_at(w, c)
                && !active_at(w, d)) {
                int32_t num21;

                num15 = cs_add(num15, 1);
                rc = next_range_or_throw(&sim->gen_rand, 5, 13, SITE_DF_SPIKE_LEN,
                                         &num21);
                if (rc != TR_WG_OK)
                    return rc;
                for (;;) {
                    size_t left;
                    size_t here;
                    size_t down;

                    rc = tile_id_at(w, cs_sub(num17, 1), num18, &left);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, cs_add(num18, num20), &down);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, num18, &here);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, cs_sub(num18, num20), &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!(active_at(w, left)
                          && w->tile_type[left] != ws->cracked_type
                          && active_at(w, down) && active_at(w, here)
                          && !active_at(w, id) && num21 > 0))
                        break;
                    w->tile_type[here] = TR_DF_TILE_SPIKE;
                    rc = tile_id_at(w, cs_sub(num17, 1),
                                    cs_sub(num18, num20), &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num17, 1),
                                    cs_sub(num18, num20), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, a) && !active_at(w, b)) {
                        size_t s1;
                        size_t s2;

                        rc = tile_id_at(w, num17, cs_sub(num18, num20), &s1);
                        if (rc != TR_WG_OK)
                            return rc;
                        clear_slope(w, s1);
                        w->tile_type[s1] = TR_DF_TILE_SPIKE;
                        set_active(w, s1, 1);
                        rc = tile_id_at(w, num17,
                                        cs_sub(num18, cs_mul(num20, 2)), &s2);
                        if (rc != TR_WG_OK)
                            return rc;
                        clear_slope(w, s2);
                        w->tile_type[s2] = TR_DF_TILE_SPIKE;
                        set_active(w, s2, 1);
                    }
                    num17 = cs_sub(num17, 1);
                    num21 = cs_sub(num21, 1);
                }
                rc = next_range_or_throw(&sim->gen_rand, 5, 13, SITE_DF_SPIKE_LEN,
                                         &num21);
                if (rc != TR_WG_OK)
                    return rc;
                num17 = cs_add(num19, 1);
                for (;;) {
                    size_t right;
                    size_t here;
                    size_t down;

                    rc = tile_id_at(w, cs_add(num17, 1), num18, &right);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, cs_add(num18, num20), &down);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, num18, &here);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num17, cs_sub(num18, num20), &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!(active_at(w, right)
                          && w->tile_type[right] != ws->cracked_type
                          && active_at(w, down) && active_at(w, here)
                          && !active_at(w, id) && num21 > 0))
                        break;
                    w->tile_type[here] = TR_DF_TILE_SPIKE;
                    rc = tile_id_at(w, cs_sub(num17, 1),
                                    cs_sub(num18, num20), &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num17, 1),
                                    cs_sub(num18, num20), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, a) && !active_at(w, b)) {
                        size_t s1;
                        size_t s2;

                        rc = tile_id_at(w, num17, cs_sub(num18, num20), &s1);
                        if (rc != TR_WG_OK)
                            return rc;
                        clear_slope(w, s1);
                        w->tile_type[s1] = TR_DF_TILE_SPIKE;
                        set_active(w, s1, 1);
                        rc = tile_id_at(w, num17,
                                        cs_sub(num18, cs_mul(num20, 2)), &s2);
                        if (rc != TR_WG_OK)
                            return rc;
                        clear_slope(w, s2);
                        w->tile_type[s2] = TR_DF_TILE_SPIKE;
                        set_active(w, s2, 1);
                    }
                    num17 = cs_add(num17, 1);
                    num21 = cs_sub(num21, 1);
                }
            }
        }
        if (num13 > num14) {
            num13 = 0;
            num15 = cs_add(num15, 1);
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_dungeon_spikes_vertical(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    int32_t num13 = 0;
    int32_t num14 = 1000;
    int32_t num15 = 0;
    int32_t num16;
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num16 = max_x(sim) / 100;
    while (num15 < num16) {
        int32_t num22;
        int32_t num23;
        int32_t num24;
        size_t id;
        int32_t surf;

        num13 = cs_add(num13, 1);
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_SPIKE_VX, &num22);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(sim->main_world_surface, &surf);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, cs_add(surf, 25), ws->d_max_y,
                                 SITE_DF_SPIKE_VY, &num23);
        if (rc != TR_WG_OK)
            return rc;
        num24 = num23;
        rc = tile_id_at(w, num22, num23, &id);
        if (rc != TR_WG_OK)
            return rc;
        if ((int32_t)w->wall_type[id] == ws->wall_type && !active_at(w, id)) {
            int32_t num25 = 1;
            int32_t dir;
            size_t a;
            size_t b;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_SPIKE_VDIR, &dir);
            if (rc != TR_WG_OK)
                return rc;
            if (dir == 0)
                num25 = -1;
            for (;;) {
                if (!(num22 > 5 && num22 < cs_sub(max_x(sim), 5)))
                    break;
                rc = tile_id_at(w, num22, num23, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    break;
                num22 = cs_add(num22, num25);
            }
            rc = tile_id_at(w, num22, cs_sub(num23, 1), &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num22, cs_add(num23, 1), &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_sub(num22, num25), cs_sub(num23, 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            {
                size_t e;

                rc = tile_id_at(w, cs_sub(num22, num25), cs_add(num23, 1), &e);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, a) && active_at(w, b)
                    && w->tile_type[a] != ws->cracked_type && !active_at(w, id)
                    && !active_at(w, e)) {
                    int32_t num26;

                    num15 = cs_add(num15, 1);
                    rc = next_range_or_throw(&sim->gen_rand, 5, 13,
                                             SITE_DF_SPIKE_VLEN, &num26);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (;;) {
                        size_t up;
                        size_t here;
                        size_t side;
                        size_t empty;

                        rc = tile_id_at(w, num22, cs_sub(num23, 1), &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_add(num22, num25), num23, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num22, num23, &here);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_sub(num22, num25), num23, &empty);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(active_at(w, up)
                              && w->tile_type[up] != ws->cracked_type
                              && active_at(w, side) && active_at(w, here)
                              && !active_at(w, empty) && num26 > 0))
                            break;
                        w->tile_type[here] = TR_DF_TILE_SPIKE;
                        rc = tile_id_at(w, cs_sub(num22, num25),
                                        cs_sub(num23, 1), &a);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_sub(num22, num25),
                                        cs_add(num23, 1), &b);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!active_at(w, a) && !active_at(w, b)) {
                            size_t s1;
                            size_t s2;

                            rc = tile_id_at(w, cs_sub(num22, num25), num23, &s1);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[s1] = TR_DF_TILE_SPIKE;
                            set_active(w, s1, 1);
                            clear_slope(w, s1);
                            rc = tile_id_at(w, cs_sub(num22, cs_mul(num25, 2)),
                                            num23, &s2);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[s2] = TR_DF_TILE_SPIKE;
                            set_active(w, s2, 1);
                            clear_slope(w, s2);
                        }
                        num23 = cs_sub(num23, 1);
                        num26 = cs_sub(num26, 1);
                    }
                    rc = next_range_or_throw(&sim->gen_rand, 5, 13,
                                             SITE_DF_SPIKE_VLEN, &num26);
                    if (rc != TR_WG_OK)
                        return rc;
                    num23 = cs_add(num24, 1);
                    for (;;) {
                        size_t dn;
                        size_t here;
                        size_t side;
                        size_t empty;

                        rc = tile_id_at(w, num22, cs_add(num23, 1), &dn);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_add(num22, num25), num23, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num22, num23, &here);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_sub(num22, num25), num23, &empty);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(active_at(w, dn)
                              && w->tile_type[dn] != ws->cracked_type
                              && active_at(w, side) && active_at(w, here)
                              && !active_at(w, empty) && num26 > 0))
                            break;
                        w->tile_type[here] = TR_DF_TILE_SPIKE;
                        rc = tile_id_at(w, cs_sub(num22, num25),
                                        cs_sub(num23, 1), &a);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_sub(num22, num25),
                                        cs_add(num23, 1), &b);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!active_at(w, a) && !active_at(w, b)) {
                            size_t s1;
                            size_t s2;

                            rc = tile_id_at(w, cs_sub(num22, num25), num23, &s1);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[s1] = TR_DF_TILE_SPIKE;
                            set_active(w, s1, 1);
                            clear_slope(w, s1);
                            rc = tile_id_at(w, cs_sub(num22, cs_mul(num25, 2)),
                                            num23, &s2);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[s2] = TR_DF_TILE_SPIKE;
                            set_active(w, s2, 1);
                            clear_slope(w, s2);
                        }
                        num23 = cs_add(num23, 1);
                        num26 = cs_sub(num26, 1);
                    }
                }
            }
        }
        if (num13 > num14) {
            num13 = 0;
            num15 = cs_add(num15, 1);
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_dungeon_spikes(tr_worldgen_sim_t *sim,
                               tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    int rc;

    rc = tr_worldgen_dungeon_spikes_horizontal(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_dungeon_spikes_vertical(sim, ws);
}

int tr_worldgen_dungeon_lights(tr_worldgen_sim_t *sim,
                               tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    int32_t array[3];
    int32_t fail_count;
    int32_t fail_max;
    int32_t num_add;
    int32_t limit;
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = unique_three_next7(&sim->gen_rand, array);
    if (rc != TR_WG_OK)
        return rc;
    fail_count = ws->fail_count;
    fail_max = ws->fail_max;
    num_add = ws->num_add;
    limit = max_x(sim) / 150;
    while (num_add < limit) {
        int32_t num;
        int32_t num2;
        size_t id;

        fail_count = cs_add(fail_count, 1);
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_LIGHT_X, &num);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_y, ws->d_max_y,
                                 SITE_DF_LIGHT_Y, &num2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (wall_dungeon(w->wall_type[id])) {
            int32_t num3;

            for (num3 = num2; num3 > ws->d_min_y; num3 = cs_sub(num3, 1)) {
                size_t above;
                int flag = 0;
                int32_t i;
                int32_t j;
                int32_t ch;
                int flag2;
                int32_t style2;

                rc = tile_id_at(w, num, cs_sub(num3, 1), &above);
                if (rc != TR_WG_OK)
                    return rc;
                if (!(active_at(w, above)
                      && w->tile_type[above] == ws->brick_type))
                    continue;
                for (i = cs_sub(num, 15); i < cs_add(num, 15); i = cs_add(i, 1)) {
                    for (j = cs_sub(num3, 15); j < cs_add(num3, 15);
                         j = cs_add(j, 1)) {
                        if (i > 0 && i < max_x(sim) && j > 0 && j < max_y(sim)) {
                            rc = tile_id_at(w, i, j, &id);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (w->tile_type[id] == 42u
                                || w->tile_type[id] == 34u) {
                                flag = 1;
                                break;
                            }
                        }
                    }
                    if (flag)
                        break;
                }
                {
                    size_t t0, t1, t2, t3, t4;

                    rc = tile_id_at(w, cs_sub(num, 1), num3, &t0);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), num3, &t1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num, 1), cs_add(num3, 1), &t2);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), cs_add(num3, 1), &t3);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num, cs_add(num3, 2), &t4);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, t0) || active_at(w, t1) || active_at(w, t2)
                        || active_at(w, t3) || active_at(w, t4))
                        flag = 1;
                }
                if (flag)
                    break;
                flag2 = 0;
                rc = next_max_or_throw(&sim->gen_rand, 7, SITE_DF_LIGHT_CHAND,
                                       &ch);
                if (rc != TR_WG_OK)
                    return rc;
                if (!flag2 && ch == 0) {
                    int32_t style = 27;
                    int flag3 = 0;
                    int32_t k;

                    switch (ws->room_wall[0]) {
                    case 7:
                        style = 27;
                        break;
                    case 8:
                        style = 28;
                        break;
                    case 9:
                        style = 29;
                        break;
                    default:
                        break;
                    }
                    for (k = 0; k < 15; k = cs_add(k, 1)) {
                        if (solid_tile(sim, num, cs_add(num3, k))) {
                            flag3 = 1;
                            break;
                        }
                    }
                    if (!flag3) {
                        rc = place_chand(sim, num, num3, 34, style);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    rc = tile_id_at(w, num, num3, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->tile_type[id] == 34u) {
                        int32_t l;

                        flag2 = 1;
                        fail_count = 0;
                        num_add = cs_add(num_add, 1);
                        for (l = 0; l < 1000; l = cs_add(l, 1)) {
                            int32_t num4;
                            int32_t num5;
                            size_t sw;
                            size_t sw1;
                            size_t left;
                            size_t right;
                            int skip = 0;

                            rc = next_range_or_throw(&sim->gen_rand, -12, 13,
                                                     SITE_DF_LIGHT_SWX, &num4);
                            if (rc != TR_WG_OK)
                                return rc;
                            num4 = cs_add(num, num4);
                            rc = next_range_or_throw(&sim->gen_rand, 3, 21,
                                                     SITE_DF_LIGHT_SWY, &num5);
                            if (rc != TR_WG_OK)
                                return rc;
                            num5 = cs_add(num3, num5);
                            rc = tile_id_at(w, num4, num5, &sw);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tile_id_at(w, num4, cs_add(num5, 1), &sw1);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tile_id_at(w, cs_sub(num4, 1), num5, &left);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tile_id_at(w, cs_add(num4, 1), num5, &right);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (active_at(w, sw) || active_at(w, sw1)
                                || !tile_dungeon(w->tile_type[left])
                                || !tile_dungeon(w->tile_type[right])
                                || !can_hit(sim, cs_mul(num4, 16),
                                            cs_mul(num5, 16), cs_mul(num, 16),
                                            cs_add(cs_mul(num3, 16), 1)))
                                skip = 1;
                            if (!skip) {
                                int left_ok;
                                int right_ok;
                                int down_ok;

                                left_ok = solid_tile(sim, cs_sub(num4, 1), num5)
                                    && w->tile_type[left] != 10u;
                                right_ok = solid_tile(sim, cs_add(num4, 1), num5)
                                    && w->tile_type[right] != 10u;
                                down_ok = solid_tile(sim, num4, cs_add(num5, 1));
                                rc = tile_id_at(w, num4, num5, &sw);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if ((left_ok || right_ok || down_ok)
                                    && wall_dungeon(w->wall_type[sw])
                                    && (tile_dungeon(w->tile_type[left])
                                        || tile_dungeon(w->tile_type[right]))) {
                                    rc = place_tile_furniture(sim, ws, num4,
                                                              num5, 136, 1, 0,
                                                              -1, 0);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                }
                                rc = tile_id_at(w, num4, num5, &sw);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (active_at(w, sw)) {
                                    int32_t off;

                                    while (num4 != num || num5 != num3) {
                                        rc = wire_path(w, &num4, &num5, num,
                                                       num3);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                    }
                                    rc = next_max_or_throw(&sim->gen_rand, 3,
                                                           SITE_DF_LIGHT_OFF,
                                                           &off);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (off > 0) {
                                        size_t c0;
                                        size_t c1;

                                        rc = tile_id_at(w, num, num3, &c0);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        rc = tile_id_at(w, num, cs_add(num3, 1),
                                                        &c1);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        w->state[c0].frame_x = 18;
                                        w->state[c1].frame_x = 18;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }
                if (flag2)
                    break;
                style2 = array[0];
                rc = tile_id_at(w, num, num3, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if ((int32_t)w->wall_type[id] == ws->room_wall[1])
                    style2 = array[1];
                if ((int32_t)w->wall_type[id] == ws->room_wall[2])
                    style2 = array[2];
                rc = place_1x2_top(sim, num, num3, 42, style2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num, num3, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[id] != 42u)
                    break;
                flag2 = 1;
                fail_count = 0;
                num_add = cs_add(num_add, 1);
                {
                    int32_t m;

                    for (m = 0; m < 1000; m = cs_add(m, 1)) {
                        int32_t num6;
                        int32_t num7;
                        size_t sw;
                        size_t sw1;
                        size_t left;
                        size_t right;
                        int skip = 0;

                        rc = next_range_or_throw(&sim->gen_rand, -12, 13,
                                                 SITE_DF_LIGHT_SWX, &num6);
                        if (rc != TR_WG_OK)
                            return rc;
                        num6 = cs_add(num, num6);
                        rc = next_range_or_throw(&sim->gen_rand, 3, 21,
                                                 SITE_DF_LIGHT_SWY, &num7);
                        if (rc != TR_WG_OK)
                            return rc;
                        num7 = cs_add(num3, num7);
                        rc = tile_id_at(w, num6, num7, &sw);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num6, cs_add(num7, 1), &sw1);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_sub(num6, 1), num7, &left);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, cs_add(num6, 1), num7, &right);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, sw) || active_at(w, sw1)
                            || w->tile_type[left] == 48u
                            || w->tile_type[right] == 48u
                            || !can_hit(sim, cs_mul(num6, 16), cs_mul(num7, 16),
                                        cs_mul(num, 16),
                                        cs_add(cs_mul(num3, 16), 1)))
                            skip = 1;
                        if (!skip) {
                            int left_ok;
                            int right_ok;
                            int down_ok;

                            left_ok = solid_tile(sim, cs_sub(num6, 1), num7)
                                && w->tile_type[left] != 10u;
                            right_ok = solid_tile(sim, cs_add(num6, 1), num7)
                                && w->tile_type[right] != 10u;
                            down_ok = solid_tile(sim, num6, cs_add(num7, 1));
                            if (left_ok || right_ok || down_ok) {
                                rc = place_tile_furniture(sim, ws, num6, num7,
                                                          136, 1, 0, -1, 0);
                                if (rc != TR_WG_OK)
                                    return rc;
                            }
                            rc = tile_id_at(w, num6, num7, &sw);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (active_at(w, sw)) {
                                int32_t off;

                                while (num6 != num || num7 != num3) {
                                    rc = wire_path(w, &num6, &num7, num, num3);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                }
                                rc = next_max_or_throw(&sim->gen_rand, 3,
                                                       SITE_DF_LIGHT_OFF, &off);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (off > 0) {
                                    size_t c0;
                                    size_t c1;

                                    rc = tile_id_at(w, num, num3, &c0);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    rc = tile_id_at(w, num, cs_add(num3, 1),
                                                    &c1);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    w->state[c0].frame_x = 18;
                                    w->state[c1].frame_x = 18;
                                }
                                break;
                            }
                        }
                    }
                }
                break;
            }
        }
        if (fail_count > fail_max) {
            num_add = cs_add(num_add, 1);
            fail_count = 0;
        }
    }
    ws->fail_count = fail_count;
    ws->num_add = num_add;
    return TR_WG_OK;
}

int tr_worldgen_dungeon_traps(tr_worldgen_sim_t *sim,
                              tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    int32_t fail_count;
    int32_t fail_max;
    int32_t num_add;
    int32_t limit;
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    fail_count = ws->fail_count;
    fail_max = ws->fail_max;
    num_add = ws->num_add;
    limit = max_x(sim) / 500;
    while (num_add < limit) {
        int32_t num;
        int32_t num2;
        size_t id;
        int placed = 0;

        fail_count = cs_add(fail_count, 1);
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_TRAP_X, &num);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_y, ws->d_max_y,
                                 SITE_DF_TRAP_Y, &num2);
        if (rc != TR_WG_OK)
            return rc;
        while ((double)num2 < sim->main_world_surface) {
            rc = next_range_or_throw(&sim->gen_rand, ws->d_min_y, ws->d_max_y,
                                     SITE_DF_TRAP_Y2, &num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tile_id_at(w, num, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (wall_dungeon(w->wall_type[id])) {
            rc = place_trap_type0(sim, ws, num, num2, &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (placed)
                fail_count = fail_max;
        }
        if (fail_count > fail_max) {
            num_add = cs_add(num_add, 1);
            fail_count = 0;
        }
    }
    ws->fail_count = fail_count;
    ws->num_add = num_add;
    return TR_WG_OK;
}

int tr_worldgen_dungeon_banners(tr_worldgen_sim_t *sim,
                                tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    double count;
    int32_t i;
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    count = 840000.0 / (double)max_x(sim);
    ws->count = count;
    for (i = 0; (double)i < count; i = cs_add(i, 1)) {
        int32_t num;
        int32_t num2;
        size_t id;
        size_t above;
        size_t n1;
        size_t n2;
        size_t n3;
        int flag;
        int32_t j;
        int32_t k;

        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_BAN_X, &num);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_y, ws->d_max_y,
                                 SITE_DF_BAN_Y, &num2);
        if (rc != TR_WG_OK)
            return rc;
        for (;;) {
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (wall_dungeon(w->wall_type[id]) && !active_at(w, id))
                break;
            rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                     SITE_DF_BAN_X, &num);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, ws->d_min_y, ws->d_max_y,
                                     SITE_DF_BAN_Y, &num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        while (!solid_tile(sim, num, num2) && num2 > 10)
            num2 = cs_sub(num2, 1);
        num2 = cs_add(num2, 1);
        rc = tile_id_at(w, num, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, cs_sub(num2, 1), &above);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, cs_add(num2, 1), &n1);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, cs_add(num2, 2), &n2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, cs_add(num2, 3), &n3);
        if (rc != TR_WG_OK)
            return rc;
        if (!wall_dungeon(w->wall_type[id]) || w->tile_type[above] == 48u
            || active_at(w, id) || active_at(w, n1) || active_at(w, n2)
            || active_at(w, n3))
            continue;
        flag = 1;
        for (j = cs_sub(num, 1); j <= cs_add(num, 1); j = cs_add(j, 1)) {
            for (k = num2; k <= cs_add(num2, 3); k = cs_add(k, 1)) {
                rc = tile_id_at(w, j, k, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id)
                    && (w->tile_type[id] == 10u || w->tile_type[id] == 11u
                        || w->tile_type[id] == 91u))
                    flag = 0;
            }
        }
        if (flag) {
            int32_t num3 = 10;
            int32_t extra;

            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((int32_t)w->wall_type[id] == ws->room_wall[1])
                num3 = 12;
            if ((int32_t)w->wall_type[id] == ws->room_wall[2])
                num3 = 14;
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_BAN_STY, &extra);
            if (rc != TR_WG_OK)
                return rc;
            num3 = cs_add(num3, extra);
            rc = place_tile_furniture(sim, ws, num, num2, 91, 1, 0, -1, num3);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int pictures_scan_x(tr_worldgen_sim_t *sim, int32_t *num, int32_t num2,
                           int32_t *num3, int32_t *num4)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int rc;

    *num3 = *num;
    *num4 = *num;
    for (;;) {
        rc = tile_id_at(w, *num3, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) || !wall_dungeon(w->wall_type[id]))
            break;
        *num3 = cs_sub(*num3, 1);
    }
    *num3 = cs_add(*num3, 1);
    for (;;) {
        rc = tile_id_at(w, *num4, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) || !wall_dungeon(w->wall_type[id]))
            break;
        *num4 = cs_add(*num4, 1);
    }
    *num4 = cs_sub(*num4, 1);
    *num = (*num3 + *num4) / 2;
    return TR_WG_OK;
}

static int pictures_scan_y(tr_worldgen_sim_t *sim, int32_t num, int32_t *num2,
                           int32_t *num5, int32_t *num6)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int rc;

    *num5 = *num2;
    *num6 = *num2;
    for (;;) {
        rc = tile_id_at(w, num, *num5, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) || !wall_dungeon(w->wall_type[id]))
            break;
        *num5 = cs_sub(*num5, 1);
    }
    *num5 = cs_add(*num5, 1);
    for (;;) {
        rc = tile_id_at(w, num, *num6, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (active_at(w, id) || !wall_dungeon(w->wall_type[id]))
            break;
        *num6 = cs_add(*num6, 1);
    }
    *num6 = cs_sub(*num6, 1);
    *num2 = (*num5 + *num6) / 2;
    return TR_WG_OK;
}

int tr_worldgen_dungeon_pictures(tr_worldgen_sim_t *sim,
                                 tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    double count;
    int32_t i;
    int rc;
    int32_t surf;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    count = 420000.0 / (double)max_x(sim);
    ws->count = count;
    rc = conv_i32(sim->main_world_surface, &surf);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; (double)i < count; i = cs_add(i, 1)) {
        int32_t num;
        int32_t num2;
        int32_t num3;
        int32_t num4;
        int32_t num5;
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t j;
        size_t id;
        int array[3];
        int32_t num9;
        int near2 = 0;

        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_PIC_X, &num);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, surf, ws->d_max_y, SITE_DF_PIC_Y,
                                 &num2);
        if (rc != TR_WG_OK)
            return rc;
        for (;;) {
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (wall_dungeon(w->wall_type[id]) && !active_at(w, id))
                break;
            rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                     SITE_DF_PIC_X, &num);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, surf, ws->d_max_y,
                                     SITE_DF_PIC_Y, &num2);
            if (rc != TR_WG_OK)
                return rc;
        }
        for (j = 0; j < 2; j = cs_add(j, 1)) {
            rc = pictures_scan_x(sim, &num, num2, &num3, &num4);
            if (rc != TR_WG_OK)
                return rc;
            rc = pictures_scan_y(sim, num, &num2, &num5, &num6);
            if (rc != TR_WG_OK)
                return rc;
        }
        num3 = num;
        num4 = num;
        for (;;) {
            size_t a, b, c;

            rc = tile_id_at(w, num3, num2, &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num3, cs_sub(num2, 1), &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num3, cs_add(num2, 1), &c);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                break;
            num3 = cs_sub(num3, 1);
        }
        num3 = cs_add(num3, 1);
        for (;;) {
            size_t a, b, c;

            rc = tile_id_at(w, num4, num2, &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num4, cs_sub(num2, 1), &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num4, cs_add(num2, 1), &c);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                break;
            num4 = cs_add(num4, 1);
        }
        num4 = cs_sub(num4, 1);
        num5 = num2;
        num6 = num2;
        for (;;) {
            size_t a, b, c;

            rc = tile_id_at(w, num, num5, &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_sub(num, 1), num5, &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_add(num, 1), num5, &c);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                break;
            num5 = cs_sub(num5, 1);
        }
        num5 = cs_add(num5, 1);
        for (;;) {
            size_t a, b, c;

            rc = tile_id_at(w, num, num6, &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_sub(num, 1), num6, &b);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, cs_add(num, 1), num6, &c);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                break;
            num6 = cs_add(num6, 1);
        }
        num6 = cs_sub(num6, 1);
        num = (num3 + num4) / 2;
        num2 = (num5 + num6) / 2;
        num7 = cs_sub(num4, num3);
        num8 = cs_sub(num6, num5);
        if (num7 <= 7 || num8 <= 5)
            continue;
        array[0] = 1;
        array[1] = 0;
        array[2] = 0;
        if (num7 > cs_mul(num8, 3) && num7 > 21)
            array[1] = 1;
        if (num8 > cs_mul(num7, 3) && num8 > 21)
            array[2] = 1;
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_DF_PIC_KIND, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num, num2, &id);
        if (rc != TR_WG_OK)
            return rc;
        if ((int32_t)w->wall_type[id] == ws->room_wall[0])
            num9 = 0;
        while (!array[num9]) {
            rc = next_max_or_throw(&sim->gen_rand, 3, SITE_DF_PIC_KIND2, &num9);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = near_picture2(sim, num, num2, &near2);
        if (rc != TR_WG_OK)
            return rc;
        if (near2)
            num9 = -1;
        switch (num9) {
        case 0: {
            tr_df_painting_t pe;
            int nearp = 0;

            rc = rand_picture_tile(sim, &pe);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                rc = rand_bone_picture(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = near_picture(sim, num, num2, &nearp);
            if (rc != TR_WG_OK)
                return rc;
            if (!nearp) {
                rc = place_tile_furniture(sim, ws, num, num2, pe.tile_type, 1, 0,
                                          -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            break;
        }
        case 1: {
            tr_df_painting_t pe;
            int32_t num13 = num;
            int32_t num14 = num2;
            int32_t num15 = num2;
            int32_t m;

            rc = rand_picture_tile(sim, &pe);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                rc = rand_bone_picture(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (!active_at(w, id)) {
                rc = place_tile_furniture(sim, ws, num, num2, pe.tile_type, 1, 0,
                                          -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            for (m = 0; m < 2; m = cs_add(m, 1)) {
                int nearp = 0;

                num = cs_add(num, 7);
                num5 = num15;
                num6 = num15;
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num, num5, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num, 1), num5, &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), num5, &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num5 = cs_sub(num5, 1);
                }
                num5 = cs_add(num5, 1);
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num, num6, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num, 1), num6, &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), num6, &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num6 = cs_add(num6, 1);
                }
                num6 = cs_sub(num6, 1);
                num15 = (num5 + num6) / 2;
                rc = rand_picture_tile(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num, num15, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                    rc = rand_bone_picture(sim, &pe);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = near_picture(sim, num, num15, &nearp);
                if (rc != TR_WG_OK)
                    return rc;
                if (cs_abs_i32(cs_sub(num14, num15)) >= 4 || nearp)
                    break;
                rc = place_tile_furniture(sim, ws, num, num15, pe.tile_type, 1,
                                          0, -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num15 = num2;
            num = num13;
            for (m = 0; m < 2; m = cs_add(m, 1)) {
                int nearp = 0;

                num = cs_sub(num, 7);
                num5 = num15;
                num6 = num15;
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num, num5, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num, 1), num5, &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), num5, &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num5 = cs_sub(num5, 1);
                }
                num5 = cs_add(num5, 1);
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num, num6, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num, 1), num6, &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_add(num, 1), num6, &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num6 = cs_add(num6, 1);
                }
                num6 = cs_sub(num6, 1);
                num15 = (num5 + num6) / 2;
                rc = rand_picture_tile(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num, num15, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                    rc = rand_bone_picture(sim, &pe);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = near_picture(sim, num, num15, &nearp);
                if (rc != TR_WG_OK)
                    return rc;
                if (cs_abs_i32(cs_sub(num14, num15)) >= 4 || nearp)
                    break;
                rc = place_tile_furniture(sim, ws, num, num15, pe.tile_type, 1,
                                          0, -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            break;
        }
        case 2: {
            tr_df_painting_t pe;
            int32_t num10 = num2;
            int32_t num11 = num;
            int32_t num12 = num;
            int32_t k;

            rc = rand_picture_tile(sim, &pe);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                rc = rand_bone_picture(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (!active_at(w, id)) {
                rc = place_tile_furniture(sim, ws, num, num2, pe.tile_type, 1, 0,
                                          -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            for (k = 0; k < 3; k = cs_add(k, 1)) {
                int nearp = 0;

                num2 = cs_add(num2, 7);
                num3 = num12;
                num4 = num12;
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num3, num2, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num3, cs_sub(num2, 1), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num3, cs_add(num2, 1), &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num3 = cs_sub(num3, 1);
                }
                num3 = cs_add(num3, 1);
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num4, num2, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num4, cs_sub(num2, 1), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num4, cs_add(num2, 1), &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num4 = cs_add(num4, 1);
                }
                num4 = cs_sub(num4, 1);
                num12 = (num3 + num4) / 2;
                rc = rand_picture_tile(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num12, num2, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                    rc = rand_bone_picture(sim, &pe);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = near_picture(sim, num12, num2, &nearp);
                if (rc != TR_WG_OK)
                    return rc;
                if (cs_abs_i32(cs_sub(num11, num12)) >= 4 || nearp)
                    break;
                rc = place_tile_furniture(sim, ws, num12, num2, pe.tile_type, 1,
                                          0, -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num12 = num;
            num2 = num10;
            for (k = 0; k < 3; k = cs_add(k, 1)) {
                int nearp = 0;

                num2 = cs_sub(num2, 7);
                num3 = num12;
                num4 = num12;
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num3, num2, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num3, cs_sub(num2, 1), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num3, cs_add(num2, 1), &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num3 = cs_sub(num3, 1);
                }
                num3 = cs_add(num3, 1);
                for (;;) {
                    size_t a, b, c;

                    rc = tile_id_at(w, num4, num2, &a);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num4, cs_sub(num2, 1), &b);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, num4, cs_add(num2, 1), &c);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, a) || active_at(w, b) || active_at(w, c))
                        break;
                    num4 = cs_add(num4, 1);
                }
                num4 = cs_sub(num4, 1);
                num12 = (num3 + num4) / 2;
                rc = rand_picture_tile(sim, &pe);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num12, num2, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if ((int32_t)w->wall_type[id] != ws->room_wall[0]) {
                    rc = rand_bone_picture(sim, &pe);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = near_picture(sim, num12, num2, &nearp);
                if (rc != TR_WG_OK)
                    return rc;
                if (cs_abs_i32(cs_sub(num11, num12)) >= 4 || nearp)
                    break;
                rc = place_tile_furniture(sim, ws, num12, num2, pe.tile_type, 1,
                                          0, -1, pe.style);
                if (rc != TR_WG_OK)
                    return rc;
            }
            break;
        }
        default:
            break;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_dungeon_ground_furniture(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    tr_world_t *w;
    double num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int rc;
    int32_t surf;
    int32_t scaled;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num = (double)cs_mul(2000, max_x(sim)) / 4200.0;
    rc = conv_i32((double)max_x(sim) / 4200.0, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    num2 = cs_add(1, scaled);
    num3 = cs_add(1, scaled);
    ws->count = num;
    rc = conv_i32(sim->main_world_surface, &surf);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; (double)i < num; i = cs_add(i, 1)) {
        int32_t num4;
        int32_t jy;
        int32_t num5;
        int32_t k;
        int32_t num6;
        int32_t num7;
        size_t id;
        int32_t style = 13;
        int32_t style2 = 10;
        int32_t style3 = 11;
        int32_t num8 = 1;
        int32_t num9 = 46;
        int32_t style4 = 1;
        int32_t num10 = 5;
        int32_t num11 = 11;
        int32_t num12 = 5;
        int32_t num13 = 6;
        int32_t num14 = 21;
        int32_t num15 = 22;
        int32_t num16 = 24;
        int32_t num17 = 30;
        int32_t num18;
        int32_t num19 = 0;
        int32_t num20 = 0;
        int32_t l;
        int32_t m;

        if (num2 > 0 || num3 > 0)
            i = cs_sub(i, 1);
        rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                 SITE_DF_GF_X, &num4);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, cs_add(surf, 10), ws->d_max_y,
                                 SITE_DF_GF_Y, &jy);
        if (rc != TR_WG_OK)
            return rc;
        for (;;) {
            rc = tile_id_at(w, num4, jy, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (wall_dungeon(w->wall_type[id]) && !active_at(w, id))
                break;
            rc = next_range_or_throw(&sim->gen_rand, ws->d_min_x, ws->d_max_x,
                                     SITE_DF_GF_X, &num4);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, cs_add(surf, 10),
                                     ws->d_max_y, SITE_DF_GF_Y, &jy);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tile_id_at(w, num4, jy, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!wall_dungeon(w->wall_type[id]) || active_at(w, id))
            continue;
        while (!solid_tile(sim, num4, jy) && jy < underworld_layer(sim))
            jy = cs_add(jy, 1);
        jy = cs_sub(jy, 1);
        num5 = num4;
        k = num4;
        for (;;) {
            rc = tile_id_at(w, num5, jy, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || !solid_tile(sim, num5, cs_add(jy, 1)))
                break;
            num5 = cs_sub(num5, 1);
        }
        num5 = cs_add(num5, 1);
        for (;;) {
            rc = tile_id_at(w, k, jy, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || !solid_tile(sim, k, cs_add(jy, 1)))
                break;
            k = cs_add(k, 1);
        }
        k = cs_sub(k, 1);
        num6 = cs_sub(k, num5);
        num7 = (k + num5) / 2;
        rc = tile_id_at(w, num7, jy, &id);
        if (rc != TR_WG_OK)
            return rc;
        {
            size_t floor;

            rc = tile_id_at(w, num7, cs_add(jy, 1), &floor);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id) || !wall_dungeon(w->wall_type[id])
                || !solid_tile(sim, num7, cs_add(jy, 1))
                || w->tile_type[floor] == 48u)
                continue;
        }
        switch (ws->wall_type) {
        case 8:
            style = 14;
            style2 = 11;
            style3 = 12;
            num8 = 2;
            num9 = 47;
            style4 = 2;
            num10 = 6;
            num11 = 12;
            num12 = 6;
            num13 = 7;
            num14 = 22;
            num15 = 23;
            num16 = 25;
            num17 = 31;
            break;
        case 9:
            style = 15;
            style2 = 12;
            style3 = 13;
            num8 = 3;
            num9 = 48;
            style4 = 3;
            num10 = 7;
            num11 = 13;
            num12 = 7;
            num13 = 8;
            num14 = 23;
            num15 = 24;
            num16 = 26;
            num17 = 32;
            break;
        default:
            break;
        }
        rc = tile_id_at(w, num7, jy, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] >= 94u && w->wall_type[id] <= 105u) {
            style = 17;
            style2 = 14;
            style3 = 15;
            num8 = -1;
            num9 = -1;
            style4 = 5;
            num10 = -1;
            num11 = -1;
            num12 = -1;
            num13 = -1;
            num14 = -1;
            num15 = -1;
            num16 = -1;
            num17 = -1;
        }
        rc = next_max_or_throw(&sim->gen_rand, 13, SITE_DF_GF_ROLL, &num18);
        if (rc != TR_WG_OK)
            return rc;
        if ((num18 == 10 || num18 == 11 || num18 == 12)) {
            int32_t r;

            rc = next_max_or_throw(&sim->gen_rand, 4, SITE_DF_GF_REROLL, &r);
            if (rc != TR_WG_OK)
                return rc;
            if (r != 0) {
                rc = next_max_or_throw(&sim->gen_rand, 13, SITE_DF_GF_ROLL,
                                       &num18);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        while ((num18 == 2 && num9 == -1) || (num18 == 5 && num10 == -1)
               || (num18 == 6 && num11 == -1) || (num18 == 7 && num12 == -1)
               || (num18 == 8 && num13 == -1) || (num18 == 9 && num14 == -1)
               || (num18 == 10 && num15 == -1) || (num18 == 11 && num16 == -1)
               || (num18 == 12 && num17 == -1)) {
            rc = next_max_or_throw(&sim->gen_rand, 13, SITE_DF_GF_WHILE, &num18);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (num18 == 0) {
            num19 = 5;
            num20 = 4;
        }
        if (num18 == 1) {
            num19 = 4;
            num20 = 3;
        }
        if (num18 == 2) {
            num19 = 3;
            num20 = 5;
        }
        if (num18 == 3) {
            num19 = 4;
            num20 = 6;
        }
        if (num18 == 4) {
            num19 = 3;
            num20 = 3;
        }
        if (num18 == 5) {
            num19 = 5;
            num20 = 3;
        }
        if (num18 == 6) {
            num19 = 5;
            num20 = 4;
        }
        if (num18 == 7) {
            num19 = 5;
            num20 = 4;
        }
        if (num18 == 8) {
            num19 = 5;
            num20 = 4;
        }
        if (num18 == 9) {
            num19 = 5;
            num20 = 3;
        }
        if (num18 == 10) {
            num19 = 2;
            num20 = 4;
        }
        if (num18 == 11) {
            num19 = 3;
            num20 = 3;
        }
        if (num18 == 12) {
            num19 = 2;
            num20 = 5;
        }
        for (l = cs_sub(num7, num19); l <= cs_add(num7, num19); l = cs_add(l, 1)) {
            for (m = cs_sub(jy, num20); m <= jy; m = cs_add(m, 1)) {
                rc = tile_id_at(w, l, m, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id)) {
                    num18 = -1;
                    break;
                }
            }
        }
        if ((double)num6 < (double)num19 * 1.75)
            num18 = -1;
        if (num2 > 0 || num3 > 0) {
            if (num2 > 0) {
                rc = place_tile_furniture(sim, ws, num7, jy, 355, 1, 0, -1, 0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num7, jy, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[id] == 355u)
                    num2 = cs_sub(num2, 1);
            } else if (num3 > 0) {
                rc = place_tile_furniture(sim, ws, num7, jy, 354, 1, 0, -1, 0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num7, jy, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[id] == 354u)
                    num3 = cs_sub(num3, 1);
            }
            continue;
        }
        switch (num18) {
        case 0: {
            int32_t num22;

            rc = place_tile_furniture(sim, ws, num7, jy, 14, 1, 0, -1, style2);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num7, jy, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)) {
                size_t left;

                rc = tile_id_at(w, cs_sub(num7, 2), jy, &left);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, left)) {
                    rc = place_tile_furniture(sim, ws, cs_sub(num7, 2), jy, 15,
                                              1, 0, -1, style);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num7, 2), jy, &left);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, left)) {
                        size_t up;

                        w->state[left].frame_x = tr_i32_to_i16(
                            cs_add((int32_t)w->state[left].frame_x, 18));
                        rc = tile_id_at(w, cs_sub(num7, 2), cs_sub(jy, 1), &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        w->state[up].frame_x = tr_i32_to_i16(
                            cs_add((int32_t)w->state[up].frame_x, 18));
                    }
                }
                rc = tile_id_at(w, cs_add(num7, 2), jy, &left);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, left)) {
                    rc = place_tile_furniture(sim, ws, cs_add(num7, 2), jy, 15,
                                              1, 0, -1, style);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            for (num22 = cs_sub(num7, 1); num22 <= cs_add(num7, 1);
                 num22 = cs_add(num22, 1)) {
                int32_t coin;
                size_t top;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_DECO,
                                       &coin);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num22, cs_sub(jy, 2), &top);
                if (rc != TR_WG_OK)
                    return rc;
                if (coin == 0 && !active_at(w, top)) {
                    int32_t num23;
                    size_t lit;

                    rc = next_max_or_throw(&sim->gen_rand, 5, SITE_DF_GF_DECO2,
                                           &num23);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num22, 1), cs_sub(jy, 2), &lit);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (num8 != -1 && num23 <= 1 && !tile_lighted(w->tile_type[lit])) {
                        rc = place_tile_furniture(sim, ws, num22, cs_sub(jy, 2),
                                                  33, 1, 0, -1, num8);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num23 == 2 && !tile_lighted(w->tile_type[lit])) {
                        rc = place_tile_furniture(sim, ws, num22, cs_sub(jy, 2),
                                                  49, 1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num23 == 3) {
                        rc = place_tile_furniture(sim, ws, num22, cs_sub(jy, 2),
                                                  50, 1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num23 == 4) {
                        rc = place_tile_furniture(sim, ws, num22, cs_sub(jy, 2),
                                                  103, 1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
            break;
        }
        case 1: {
            int32_t coin;
            int32_t n;

            rc = place_tile_furniture(sim, ws, num7, jy, 18, 1, 0, -1, style3);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num7, jy, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id))
                break;
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_CHAIR, &coin);
            if (rc != TR_WG_OK)
                return rc;
            if (coin == 0) {
                size_t left;

                rc = tile_id_at(w, cs_sub(num7, 1), jy, &left);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, left)) {
                    rc = place_tile_furniture(sim, ws, cs_sub(num7, 1), jy, 15,
                                              1, 0, -1, style);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(num7, 1), jy, &left);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, left)) {
                        size_t up;

                        w->state[left].frame_x = tr_i32_to_i16(
                            cs_add((int32_t)w->state[left].frame_x, 18));
                        rc = tile_id_at(w, cs_sub(num7, 1), cs_sub(jy, 1), &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        w->state[up].frame_x = tr_i32_to_i16(
                            cs_add((int32_t)w->state[up].frame_x, 18));
                    }
                }
            } else {
                size_t right;

                rc = tile_id_at(w, cs_add(num7, 2), jy, &right);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, right)) {
                    rc = place_tile_furniture(sim, ws, cs_add(num7, 2), jy, 15,
                                              1, 0, -1, style);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            for (n = num7; n <= cs_add(num7, 1); n = cs_add(n, 1)) {
                int32_t coin2;
                size_t top;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_DECO,
                                       &coin2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, n, cs_sub(jy, 1), &top);
                if (rc != TR_WG_OK)
                    return rc;
                if (coin2 == 0 && !active_at(w, top)) {
                    int32_t num21;
                    size_t lit;

                    rc = next_max_or_throw(&sim->gen_rand, 5, SITE_DF_GF_DECO2,
                                           &num21);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tile_id_at(w, cs_sub(n, 1), cs_sub(jy, 1), &lit);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (num8 != -1 && num21 <= 1
                        && !tile_lighted(w->tile_type[lit])) {
                        rc = place_tile_furniture(sim, ws, n, cs_sub(jy, 1), 33,
                                                  1, 0, -1, num8);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num21 == 2 && !tile_lighted(w->tile_type[lit])) {
                        rc = place_tile_furniture(sim, ws, n, cs_sub(jy, 1), 49,
                                                  1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num21 == 3) {
                        rc = place_tile_furniture(sim, ws, n, cs_sub(jy, 1), 50,
                                                  1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    if (num21 == 4) {
                        rc = place_tile_furniture(sim, ws, n, cs_sub(jy, 1), 103,
                                                  1, 0, -1, 0);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
            break;
        }
        case 2:
            rc = place_tile_furniture(sim, ws, num7, jy, 105, 1, 0, -1, num9);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 3:
            rc = place_tile_furniture(sim, ws, num7, jy, 101, 1, 0, -1, style4);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 4: {
            int32_t coin;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_DIR, &coin);
            if (rc != TR_WG_OK)
                return rc;
            rc = place_tile_furniture(sim, ws, num7, jy, 15, 1, 0, -1, style);
            if (rc != TR_WG_OK)
                return rc;
            if (coin == 0) {
                rc = tile_id_at(w, num7, jy, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->state[id].frame_x =
                    tr_i32_to_i16(cs_add((int32_t)w->state[id].frame_x, 18));
                rc = tile_id_at(w, num7, cs_sub(jy, 1), &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->state[id].frame_x =
                    tr_i32_to_i16(cs_add((int32_t)w->state[id].frame_x, 18));
            }
            break;
        }
        case 5: {
            int32_t coin;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_BED, &coin);
            if (rc != TR_WG_OK)
                return rc;
            if (coin == 0)
                rc = place_4x2(sim, num7, jy, 79, 1, num10);
            else
                rc = place_4x2(sim, num7, jy, 79, -1, num10);
            if (rc != TR_WG_OK)
                return rc;
            break;
        }
        case 6:
            rc = place_tile_furniture(sim, ws, num7, jy, 87, 1, 0, -1, num11);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 7:
            rc = place_tile_furniture(sim, ws, num7, jy, 88, 1, 0, -1, num12);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 8:
            rc = place_tile_furniture(sim, ws, num7, jy, 89, 1, 0, -1, num13);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 9: {
            int32_t coin;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_DF_GF_BED, &coin);
            if (rc != TR_WG_OK)
                return rc;
            if (coin == 0)
                rc = place_4x2(sim, num7, jy, 90, 1, num14);
            else
                rc = place_4x2(sim, num7, jy, 90, -1, num14);
            if (rc != TR_WG_OK)
                return rc;
            break;
        }
        case 10:
            rc = place_tile_furniture(sim, ws, num7, jy, 93, 1, 0, -1, num16);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 11:
            rc = place_tile_furniture(sim, ws, num7, jy, 100, 1, 0, -1, num15);
            if (rc != TR_WG_OK)
                return rc;
            break;
        case 12:
            rc = place_tile_furniture(sim, ws, num7, jy, 104, 1, 0, -1, num17);
            if (rc != TR_WG_OK)
                return rc;
            break;
        default:
            break;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_dungeon_furniture_tail(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    int rc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    /* INTEGRATE: MakeDungeon.cs 23271-23281 after dMin/dMax expand+clamp. */
    ws->fail_count = 0;
    ws->fail_max = 1000;
    ws->num_add = 0;
    rc = tr_worldgen_dungeon_lights(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    ws->fail_count = 0;
    ws->fail_max = 1000;
    ws->num_add = 0;
    rc = tr_worldgen_dungeon_traps(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_dungeon_ground_furniture(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_dungeon_pictures(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_dungeon_banners(sim, ws);
}

int tr_worldgen_dungeon_place_old_man(
    tr_worldgen_sim_t *sim, tr_worldgen_dungeon_furniture_workspace_t *ws)
{
    int rc;
    int32_t width;
    int32_t height;
    int64_t w64;
    int64_t h64;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;
    tr_worldgen_npc_slot_t *npc;

    rc = preflight(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    /* NPC.NewNPC(EntitySource_WorldGen, Main.dungeonX * 16 + 8,
     * Main.dungeonY * 16, 37) then homeless=false, homeTileX/Y.
     * WorldGen.cs:25766-25769. NPC.cs:65240-65278. */
    /* NPC.cs 65245: Main.getGoodWorld draws Main.rand.Next(3) even if Type
     * is not remapped. */
    if (sim->identity.for_the_worthy)
        (void)tr_rng_next_max(&sim->main_rand, 3, SITE_DF_OLD_MAN_GOOD);
    w64 = tr_npc_defaults_width(TR_DF_NPC_OLD_MAN);
    h64 = tr_npc_defaults_height(TR_DF_NPC_OLD_MAN);
    if (w64 < 0 || w64 > 2147483647LL || h64 < 0 || h64 > 2147483647LL)
        return TR_WG_ERR_RANGE;
    width = (int32_t)w64;
    height = (int32_t)h64;
    ws->old_man.slot = 0;
    ws->old_man.type = TR_DF_NPC_OLD_MAN;
    ws->old_man.home_tile_x = ws->main_dungeon_x;
    ws->old_man.home_tile_y = ws->main_dungeon_y;
    ws->old_man.width = width;
    ws->old_man.height = height;
    ws->old_man.pos_x =
        cs_sub(cs_add(cs_mul(ws->main_dungeon_x, 16), 8), width / 2);
    ws->old_man.pos_y = cs_sub(cs_mul(ws->main_dungeon_y, 16), height);
    ws->old_man.homeless = 0;
    ws->old_man.placed = 1;
    npc = &sim->npcs[0];
    memset(npc, 0, sizeof(*npc));
    npc->type = TR_DF_NPC_OLD_MAN;
    npc->who_am_i = 0;
    npc->width = width;
    npc->height = height;
    npc->pos_x = (float)ws->old_man.pos_x;
    npc->pos_y = (float)ws->old_man.pos_y;
    npc->active = 1;
    /* NPC.cs:180 activeTime = 750. NewNPC:65262 timeLeft =
     * (int)((double)activeTime * 1.25). */
    npc->time_left = (int32_t)((double)750 * 1.25);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = sim->world;
    ctx.max_tiles_x = sim->identity.max_tiles_x;
    ctx.max_tiles_y = sim->identity.max_tiles_y;
    pos.x = npc->pos_x;
    pos.y = npc->pos_y;
    wet = tr_collision_wet_collision(&ctx, pos, width, height);
    if (wet < 0)
        return wet;
    npc->wet = wet ? 1u : 0u;
    npc->target = 255;
    npc->homeless = 0;
    npc->home_tile_x = ws->main_dungeon_x;
    npc->home_tile_y = ws->main_dungeon_y;
    return TR_WG_OK;
}
