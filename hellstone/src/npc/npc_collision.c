/* NPC.UpdateCollision, liquid entry, and Collision.StepConveyorBelt.
 * Oracle: NPC.cs 75460-76117, Collision.cs 1235-1320 / 2782-2925. */

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

enum {
    TR_NPC_MAX_BUFFS = 20,
    TR_BUFF_ON_FIRE = 24,
    TR_BUFF_SHIMMER = 353
};

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint8_t tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static int tile_left_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint8_t s = tile_slope(w, x, y);
    return s == 2 || s == 4;
}

static int tile_right_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint8_t s = tile_slope(w, x, y);
    return s == 1 || s == 3;
}

static int i32_sign(int32_t v)
{
    if (v > 0) return 1;
    if (v < 0) return -1;
    return 0;
}

static int vec2_between(tr_vec2_t v, tr_vec2_t min, tr_vec2_t max)
{
    /* Utils.Between. Utils.cs 1005-1010. */
    return v.x >= min.x && v.x <= max.x && v.y >= min.y && v.y <= max.y;
}

static tr_vec2_t closest_point_on_line(tr_vec2_t p, tr_vec2_t a, tr_vec2_t b)
{
    /* Utils.ClosestPointOnLine. Utils.cs 1055-1068. */
    tr_vec2_t value;
    tr_vec2_t vector;
    tr_vec2_t out;
    float num;
    float num2;

    value.x = p.x - a.x;
    value.y = p.y - a.y;
    vector.x = b.x - a.x;
    vector.y = b.y - a.y;
    num = vector.x * vector.x + vector.y * vector.y;
    if (num == 0.0f)
        return a;
    num2 = (value.x * vector.x + value.y * vector.y) / num;
    if (num2 < 0.0f)
        return a;
    if (num2 > 1.0f)
        return b;
    out.x = a.x + vector.x * num2;
    out.y = a.y + vector.y * num2;
    return out;
}

static int rectangle_line_collision(tr_vec2_t tl, tr_vec2_t br, tr_vec2_t ls,
                                    tr_vec2_t le)
{
    /* Utils.RectangleLineCollision. Utils.cs 1070-1089. The loop tests
     * array[0] on every iteration; that is the oracle. */
    tr_vec2_t p;
    tr_vec2_t vector;
    tr_vec2_t arr[4];
    int i;

    if (vec2_between(ls, tl, br) || vec2_between(le, tl, br))
        return 1;
    p.x = br.x;
    p.y = tl.y;
    vector.x = tl.x;
    vector.y = br.y;
    arr[0] = closest_point_on_line(tl, ls, le);
    arr[1] = closest_point_on_line(p, ls, le);
    arr[2] = closest_point_on_line(vector, ls, le);
    arr[3] = closest_point_on_line(br, ls, le);
    for (i = 0; i < 4; i++) {
        if (vec2_between(arr[0], tl, vector))
            return 1;
    }
    return 0;
}

static int aabb_aabb(tr_vec2_t p1, tr_vec2_t d1, tr_vec2_t p2, tr_vec2_t d2)
{
    /* Collision.CheckAABBvAABBCollision. Collision.cs 153-159. */
    return p1.x < p2.x + d2.x && p1.y < p2.y + d2.y
        && p1.x + d1.x > p2.x && p1.y + d1.y > p2.y;
}

static tr_vec2_t vec2_rotated_by(tr_vec2_t v, float radians)
{
    /* Utils.RotatedBy center default. Utils.cs 966-974. */
    float c = cosf(radians);
    float s = sinf(radians);
    tr_vec2_t r;
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static int aabb_line_width(tr_vec2_t obj_pos, tr_vec2_t obj_dim,
                           tr_vec2_t line_start, tr_vec2_t line_end,
                           float line_width)
{
    /* Collision.CheckAABBvLineCollision width overload. Collision.cs 224-310. */
    float num = line_width * 0.5f;
    tr_vec2_t position = line_start;
    tr_vec2_t dimensions;
    tr_vec2_t vector;
    tr_vec2_t spinningpoint;
    tr_vec2_t spinningpoint2;
    tr_vec2_t spinningpoint3;
    tr_vec2_t vector2;
    tr_vec2_t array[4];
    tr_vec2_t vector3;
    tr_vec2_t vector4;
    tr_vec2_t vector5;
    tr_vec2_t vector6;
    float num2;
    float num3;
    float collision_point;
    int result;
    int i;
    int j;

    dimensions.x = line_end.x - line_start.x;
    dimensions.y = line_end.y - line_start.y;
    if (dimensions.x > 0.0f) {
        dimensions.x += line_width;
        position.x -= num;
    } else {
        position.x += dimensions.x - num;
        dimensions.x = 0.0f - dimensions.x + line_width;
    }
    if (dimensions.y > 0.0f) {
        dimensions.y += line_width;
        position.y -= num;
    } else {
        position.y += dimensions.y - num;
        dimensions.y = 0.0f - dimensions.y + line_width;
    }
    if (!aabb_aabb(obj_pos, obj_dim, position, dimensions))
        return 0;

    vector.x = obj_pos.x - line_start.x;
    vector.y = obj_pos.y - line_start.y;
    spinningpoint.x = vector.x + obj_dim.x;
    spinningpoint.y = vector.y + obj_dim.y;
    spinningpoint2.x = vector.x;
    spinningpoint2.y = spinningpoint.y;
    spinningpoint3.x = spinningpoint.x;
    spinningpoint3.y = vector.y;
    vector2.x = line_end.x - line_start.x;
    vector2.y = line_end.y - line_start.y;
    num2 = sqrtf(vector2.x * vector2.x + vector2.y * vector2.y);
    num3 = (float)atan2((double)vector2.y, (double)vector2.x);
    array[0] = vec2_rotated_by(vector, 0.0f - num3);
    array[1] = vec2_rotated_by(spinningpoint3, 0.0f - num3);
    array[2] = vec2_rotated_by(spinningpoint, 0.0f - num3);
    array[3] = vec2_rotated_by(spinningpoint2, 0.0f - num3);
    collision_point = num2;
    result = 0;
    for (i = 0; i < 4; i++) {
        if (fabsf(array[i].y) < num && array[i].x < collision_point
            && array[i].x >= 0.0f) {
            collision_point = array[i].x;
            result = 1;
        }
    }
    vector3.x = 0.0f;
    vector3.y = num;
    vector4.x = num2;
    vector4.y = num;
    vector5.x = 0.0f;
    vector5.y = 0.0f - num;
    vector6.x = num2;
    vector6.y = 0.0f - num;
    for (j = 0; j < 4; j++) {
        int num4 = (j + 1) % 4;
        tr_vec2_t vector7;
        tr_vec2_t vector8;
        tr_vec2_t vector9;
        tr_vec2_t vector10;
        float num5;
        float num6;
        float num7;
        float num8;
        float num9;

        vector7.x = vector4.x - vector3.x;
        vector7.y = vector4.y - vector3.y;
        vector8.x = array[num4].x - array[j].x;
        vector8.y = array[num4].y - array[j].y;
        num5 = vector7.x * vector8.y - vector7.y * vector8.x;
        if (num5 != 0.0f) {
            vector9.x = array[j].x - vector3.x;
            vector9.y = array[j].y - vector3.y;
            num6 = (vector9.x * vector8.y - vector9.y * vector8.x) / num5;
            if (num6 >= 0.0f && num6 <= 1.0f) {
                num7 = (vector9.x * vector7.y - vector9.y * vector7.x) / num5;
                if (num7 >= 0.0f && num7 <= 1.0f) {
                    result = 1;
                    num8 = vector3.x + num6 * vector7.x;
                    if (num8 < collision_point)
                        collision_point = num8;
                }
            }
        }
        vector7.x = vector6.x - vector5.x;
        vector7.y = vector6.y - vector5.y;
        num5 = vector7.x * vector8.y - vector7.y * vector8.x;
        if (num5 == 0.0f)
            continue;
        vector10.x = array[j].x - vector5.x;
        vector10.y = array[j].y - vector5.y;
        num8 = (vector10.x * vector8.y - vector10.y * vector8.x) / num5;
        if (num8 >= 0.0f && num8 <= 1.0f) {
            num9 = (vector10.x * vector7.y - vector10.y * vector7.x) / num5;
            if (num9 >= 0.0f && num9 <= 1.0f) {
                result = 1;
                num6 = vector5.x + num8 * vector7.x;
                if (num6 < collision_point)
                    collision_point = num6;
            }
        }
    }
    (void)collision_point;
    return result;
}

static int aabb_line2(tr_vec2_t pos, tr_vec2_t dim, tr_vec2_t ls, tr_vec2_t le)
{
    /* Collision.CheckAABBvLineCollision2. Collision.cs 215-222. */
    tr_vec2_t br;
    br.x = pos.x + dim.x;
    br.y = pos.y + dim.y;
    if (!rectangle_line_collision(pos, br, ls, le))
        return aabb_line_width(pos, dim, ls, le, 0.0001f);
    return 1;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static void dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t v)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void dust_mul_velocity_x(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        f->u.vec2.x *= scale;
}

static void dust_add_velocity_y(tr_ck_value_t *slot, float dy)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        f->u.vec2.y += dy;
}

static void dust_mul_scale(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 *= scale;
}

static void dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "color");
    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = 255;
    }
}

/* Main.dust[idx] (6000 is the shared dummy). */
static int dust_slot_at(tr_tick_sim_t *sim, int32_t idx, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if ((dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST) || idx < 0
        || idx >= dusts->n || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d]", (int)idx);
    *out = &dusts->u.seq.items[idx];
    return TR_TICK_OK;
}

/* Dust.dustWater Dust.cs 375-404 (no modded water styles). */
static int32_t dust_water(const tr_tick_sim_t *sim)
{
    switch (sim->world.water_style) {
    case 2: return 98;
    case 3: return 99;
    case 4: return 100;
    case 5: return 101;
    case 6: return 102;
    case 7: return 103;
    case 8: return 104;
    case 9: return 105;
    case 10: return 123;
    case 12: return 288;
    default: return 33;
    }
}

static int splash_dust_writes(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              int lava, int leaving)
{
    tr_ck_value_t *slot;
    int rc;
    int32_t i, n, dtype, idx;
    int shimmer;
    int honey;
    float px = npc->position.x - 6.0f;
    float py = npc->position.y + (float)(npc->height / 2) - 8.0f;

    /* Collision_WaterCollision splash. NPC.cs 75926-75996 / 76007-76077:
     * Dust.NewDust(pos, width + 12, 24, type) then field writes on
     * Main.dust[idx] (6000 when culled). PlaySound is presentation. */
    shimmer = npc->shimmer_wet ? 1 : 0;
    honey = npc->honey_wet ? 1 : 0;
    if (leaving)
        lava = npc->lava_wet ? 1 : 0;
    if (!lava && (shimmer || !honey)
        && (npc->type == 617 || npc->type == 616 || npc->type == 625))
        return TR_TICK_OK;
    if (lava) {
        dtype = 35;
        n = 10;
    } else if (shimmer) {
        dtype = 308;
        n = 30;
    } else if (honey) {
        dtype = 152;
        n = 10;
    } else {
        dtype = dust_water(sim);
        n = 30;
    }
    for (i = 0; i < n; i++) {
        idx = 6000;
        rc = tr_npc_dust_new(sim, px, py, npc->width + 12, 24, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot_at(sim, idx, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!lava && shimmer) {
            dust_add_velocity_y(slot, -4.0f);
            dust_mul_velocity_x(slot, 2.5f);
            dust_set_f32(slot, "scale", 0.8f);
            dust_set_bool(slot, "noGravity", 1);
            switch (tr_rng_next_max(&sim->main_rand, 6, 75937u)) {
            case 0: dust_set_color(slot, 255, 255, 210); break;
            case 1: dust_set_color(slot, 190, 245, 255); break;
            case 2: dust_set_color(slot, 255, 150, 255); break;
            default: dust_set_color(slot, 190, 175, 255); break;
            }
        } else if (!lava && honey) {
            dust_add_velocity_y(slot, -1.0f);
            dust_mul_velocity_x(slot, 2.5f);
            dust_set_f32(slot, "scale", 1.3f);
            dust_set_i32(slot, "alpha", 100);
            dust_set_bool(slot, "noGravity", 1);
        } else if (!lava) {
            dust_add_velocity_y(slot, -4.0f);
            dust_mul_velocity_x(slot, 2.5f);
            dust_mul_scale(slot, 0.8f);
            dust_set_i32(slot, "alpha", 100);
            dust_set_bool(slot, "noGravity", 1);
        } else {
            dust_add_velocity_y(slot, -1.5f);
            dust_mul_velocity_x(slot, 2.5f);
            dust_set_f32(slot, "scale", 1.3f);
            dust_set_i32(slot, "alpha", 100);
            dust_set_bool(slot, "noGravity", 1);
        }
        /* The tree pool is still the live copy; mirror the mutated slot
         * into sim->dust[] for the typed readers and the store write-back. */
        rc = tr_world_dust_typed_sync_slot(sim, idx);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int lava_strike(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t dealt = 0;
    tr_npc_hit_info_t hit;
    float damage;
    float defense;

    /* Collision_LavaCollision. NPC.cs 76092-76102. */
    npc->immune[255] = 30;
    if (sim->world.remix_world && !npc->friendly) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented remix lava AddBuff NPC.cs 76095");
    }
    rc = tr_npc_add_buff(sim, npc, TR_BUFF_ON_FIRE, 420, 0);
    if (rc != TR_TICK_OK)
        return rc;
    /* StrikeNPCNoInteraction(50, 0, 0). NPC.cs 76099 / 65569.
     * GetIncomingStrikeModifiers ignoreArmorDebuffs, no variation. */
    defense = (float)npc->defense;
    if (defense < 0.0f)
        defense = 0.0f;
    damage = 50.0f - defense * 0.5f;
    if (damage < 1.0f)
        damage = 1.0f;
    damage *= npc->taken_damage_multiplier;
    memset(&hit, 0, sizeof(hit));
    hit.source_damage = 50;
    hit.damage = (int32_t)damage;
    if (hit.damage < 1)
        hit.damage = 1;
    hit.crit = 0;
    hit.knockback = 0.0f;
    hit.hit_direction = 0;
    hit.instant_kill = 0;
    hit.hide_combat_text = 0;
    rc = tr_npc_strike_npc_hit(sim, npc->who_am_i, &hit, 0, 1, &dealt);
    (void)dealt;
    return rc;
}

/* Collision.WalkDownSlope. Collision.cs 1235-1320. */
static void walk_down_slope(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float gravity)
{
    tr_world_t *w;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t i;
    int32_t j;
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t width = npc->width;
    int32_t height = npc->height;

    if (npc->velocity.y != gravity)
        return;

    w = &sim->ck->world;
    value = tr_f32_to_i32(npc->position.x / 16.0f);
    value2 = tr_f32_to_i32((npc->position.x + (float)width) / 16.0f);
    value3 = tr_f32_to_i32((npc->position.y + (float)height + 4.0f) / 16.0f);
    value = clamp_i32(value, 0, sim->world.max_tiles_x - 1);
    value2 = clamp_i32(value2, 0, sim->world.max_tiles_x - 1);
    value3 = clamp_i32(value3, 0, sim->world.max_tiles_y - 3);
    num = (float)((value3 + 3) * 16);
    num2 = -1;
    num3 = -1;
    num4 = 1;
    if (npc->velocity.x < 0.0f)
        num4 = 2;

    for (i = value; i <= value2; i++) {
        for (j = value3; j <= value3 + 1; j++) {
            int32_t type;
            int32_t num5;
            if (!tile_nactive(w, i, j))
                continue;
            type = (int32_t)tile_type_at(w, i, j);
            if (!tr_worldgen_tbl_solid(type) && !tr_worldgen_tbl_solid_top(type))
                continue;
            num5 = j * 16;
            if (tile_half(w, i, j))
                num5 += 8;
            if (!rect_intersects(i * 16, j * 16 - 17, 16, 16,
                                 tr_f32_to_i32(npc->position.x),
                                 tr_f32_to_i32(npc->position.y),
                                 width, height))
                continue;
            if (!((float)num5 <= num))
                continue;
            if (num == (float)num5) {
                if (tile_slope(w, i, j) == 0)
                    continue;
                if (num2 != -1 && num3 != -1 && tile_in(w, num2, num3)
                    && tile_slope(w, num2, num3) != 0) {
                    if ((int32_t)tile_slope(w, i, j) == num4) {
                        num = (float)num5;
                        num2 = i;
                        num3 = j;
                    }
                } else {
                    num = (float)num5;
                    num2 = i;
                    num3 = j;
                }
            } else {
                num = (float)num5;
                num2 = i;
                num3 = j;
            }
        }
    }

    if (num2 != -1 && num3 != -1 && tile_in(w, num2, num3)
        && tile_slope(w, num2, num3) > 0) {
        int32_t num8 = (int32_t)tile_slope(w, num2, num3);
        float vx = (float)(num2 * 16);
        float vy = (float)(num3 * 16);
        if (num8 == 2) {
            float num9 = vx + 16.0f - (npc->position.x + (float)width);
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x < 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        } else if (num8 == 1) {
            float num9 = npc->position.x - vx;
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x > 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        }
    }
}

static const tr_tick_player_t *fall_target(const tr_tick_sim_t *sim,
                                           const tr_tick_npc_t *npc)
{
    int32_t ti = npc->target;

    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    return &sim->players[ti];
}

static int decide_fall_through(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* Collision_DecideFallThroughPlatforms. NPC.cs 75790-75893, in order.
     * Type 620 at the end overrides everything before it. */
    int32_t type = npc->type;
    int32_t as = npc->ai_style;
    float bottom = npc->position.y + (float)npc->height;
    int result = 0;

    if (type == 2 || type == -43 || type == 190 || type == 191 || type == 192
        || type == 193 || type == 194 || type == 317 || type == 318 || type == 133)
        result = 1;
    if (as == 10 || as == 5 || as == 40 || as == 44 || type == 467
        || type == 477 || as == 22 || as == 49 || as == 14 || type == 173)
        result = 1;
    if (type == 469 && npc->ai[2] == 1.0f)
        result = 1;
    if (as == 3 && npc->direction_y == 1)
        result = 1;
    if (type == 210 || type == 211)
        result = 1;
    if (type == 50 && npc->target >= 0
        && fall_target(sim, npc)->position.y > bottom)
        result = 1;
    if (type == 657 && npc->target >= 0
        && fall_target(sim, npc)->position.y > bottom)
        result = 1;
    if (as == 26 && npc->target >= 0) {
        const tr_tick_player_t *pl = fall_target(sim, npc);

        if (pl->position.y + (float)pl->height - npc->velocity.y > bottom)
            result = 1;
    }
    if (type == 247 || type == 248)
        result = 1;
    if (type == 245 && npc->target >= 0
        && fall_target(sim, npc)->position.y > bottom)
        result = 1;
    if (type >= 542 && type <= 545)
        result = 1;
    if (as == 107 && npc->direction_y == 1)
        result = 1;
    if (type == 418)
        result = 1;
    if (as == 87 && fall_target(sim, npc)->position.y > bottom)
        result = 1;
    if (type == 405 || type == 406 || type == 490 || type == 301)
        result = 1;
    if (as == 7) {
        int flag = 0;

        if (npc->town_npc && (!sim->world.day_time || sim->world.invasion_type > 0
                              || sim->world.eclipse)) {
            flag = 1;
        } else {
            int32_t num2 = tr_f32_to_i32(bottom) / 16;

            if (npc->home_tile_y - num2 > 16)
                result = 1;
        }
        if (flag && (bottom - 8.0f) / 16.0f < (float)(npc->home_tile_y - 1))
            result = 1;
    }
    if (type == 620)
        result = (npc->target >= 0
                  && fall_target(sim, npc)->position.y > bottom) ? 1 : 0;
    return result;
}

static int water_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           tr_collision_ctx_t *ctx, int lava)
{
    int flag;
    int rc;
    int32_t i;
    tr_vec2_t pos;
    /* Collision_WaterCollision. NPC.cs 75896-76082. */
    if (npc->type == 72 || npc->ai_style == 21 || npc->ai_style == 67
        || npc->type == 376 || npc->type == 579 || npc->type == 541
        || (npc->ai_style == 7 && npc->ai[0] == 25.0f)) {
        /* Never wet; a wet one still runs the leave-water arm below
         * (NPC.cs 75898-75902, 75998-76012). */
        flag = 0;
        npc->wet_count = 0;
        lava = 0;
    } else {
        pos.x = npc->position.x;
        pos.y = npc->position.y;
        flag = tr_collision_wet_collision(ctx, pos, npc->width, npc->height);
        if (ctx->honey)
            npc->honey_wet = 1;
        if (ctx->shimmer) {
            npc->shimmer_wet = 1;
            rc = tr_npc_add_buff(sim, npc, TR_BUFF_SHIMMER, 100, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->ai_style == 116)
        npc->wet_count = 10;
    if (flag) {
        if (npc->on_fire && !npc->lava_wet && sim->world.net_mode != 1) {
            /* DelBuff of buffType 24 (onFire). onFire3 is not this arm.
             * NPC.cs 75919-75923. */
            for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
                if (npc->buff_type[i] == TR_BUFF_ON_FIRE) {
                    rc = tr_npc_del_buff(sim, npc, i);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (!npc->wet && npc->wet_count == 0) {
            npc->wet_count = 10;
            rc = splash_dust_writes(sim, npc, lava, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->wet = 1;
    } else if (npc->wet) {
        npc->velocity.x *= 0.5f;
        npc->wet = 0;
        if (npc->type == 620) {
            /* NPC.cs 76004-76005: GetTargetData().Center.Y < Center.Y. An
             * invalid target is default(NPCAimedTarget), centre (0, 0)
             * (NPC.cs 983-991; NPCAimedTarget.Center is Size / 2f) (critters lane). */
            float ty = 0.0f;
            int32_t ti = npc->target;
            if (ti >= 0 && ti < 255 && ti < TR_TICK_SIM_PLAYER_CAP && sim->players[ti].active
                && !sim->players[ti].dead && !sim->players[ti].ghost) {
                ty = sim->players[ti].position.y + (float)sim->players[ti].height / 2.0f;
            } else if (tr_npc_sets_uses_new_targetting(npc->type) && ti >= 300 && ti < 500
                       && ti - 300 < TR_TICK_SIM_NPC_CAP && sim->npcs[ti - 300].active) {
                const tr_tick_npc_t *o = &sim->npcs[ti - 300];
                ty = o->position.y + (float)o->height / 2.0f;
            }
            if (ty < npc->position.y + (float)(npc->height / 2))
                npc->velocity.y -= 8.0f;
        }
        if (npc->wet_count == 0) {
            npc->wet_count = 10;
            rc = splash_dust_writes(sim, npc, lava, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int lava_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          tr_collision_ctx_t *ctx, int *lava_out)
{
    tr_vec2_t pos;
    int flag;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    flag = tr_collision_lava_collision(ctx, pos, npc->width, npc->height);
    if (npc->type == 441)
        flag = 0;
    if (flag) {
        npc->lava_wet = 1;
        if (!npc->lava_immune && !npc->dont_take_damage && sim->world.net_mode != 1
            && npc->immune[255] == 0) {
            *lava_out = flag;
            return lava_strike(sim, npc);
        }
    }
    *lava_out = flag;
    return TR_TICK_OK;
}

static void move_while_dry(tr_tick_npc_t *npc, const tr_collision_ctx_t *ctx)
{
    /* Collision_MoveWhileDry. NPC.cs 75506-75520. */
    if (ctx->up)
        npc->velocity.y = 0.01f;
    if (npc->old_velocity.x != npc->velocity.x)
        npc->collide_x = 1;
    if (npc->old_velocity.y != npc->velocity.y)
        npc->collide_y = 1;
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += npc->velocity.x;
    npc->position.y += npc->velocity.y;
}

static void move_while_wet(tr_tick_npc_t *npc, const tr_collision_ctx_t *ctx,
                           tr_vec2_t old_dry, float slowdown)
{
    tr_vec2_t vector;
    /* Collision_MoveWhileWet. NPC.cs 75661-75680. */
    if (ctx->up)
        npc->velocity.y = 0.01f;
    vector.x = npc->velocity.x * slowdown;
    vector.y = npc->velocity.y * slowdown;
    if (npc->velocity.x != old_dry.x) {
        vector.x = npc->velocity.x;
        npc->collide_x = 1;
    }
    if (npc->velocity.y != old_dry.y) {
        vector.y = npc->velocity.y;
        npc->collide_y = 1;
    }
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
}

void tr_npc_tile_collision_params(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  tr_vec2_t *cpos, int32_t *cwidth, int32_t *cheight)
{
    /* NPC.GetTileCollisionParameters. NPC.cs 75682-75746. */
    int32_t self = (int32_t)(npc - sim->npcs);
    int32_t i;

    cpos->x = npc->position.x;
    cpos->y = npc->position.y;
    *cwidth = npc->width;
    *cheight = npc->height;
    if (npc->type == 594) {
        int32_t num = tr_f32_to_i32(44.0f + 20.0f * npc->ai[1]);
        cpos->y += (float)num;
        *cheight += num;
        cpos->x += (float)(*cwidth / 2);
        *cwidth = tr_f32_to_i32(6.0f + 26.0f * npc->ai[1]);
        cpos->x -= (float)(*cwidth / 2);
    }
    if (npc->type == 686) {
        cpos->y += 64.0f;
        *cheight += 64;
        cpos->x += (float)(*cwidth / 2);
        *cwidth = 32;
        cpos->x -= (float)(*cwidth / 2);
    }
    if (npc->type == 243)
        *cheight = 90;
    if (npc->type == 290 || npc->type == 482)
        *cheight = 40;
    if (npc->type == 351 || npc->type == 343 || npc->type == 348 || npc->type == 349)
        *cheight = 40;
    if (npc->type == 391 || npc->type == 415) {
        int32_t rider = npc->type == 391 ? 390 : 416;
        for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *o = &sim->npcs[i];
            if (o->active && o->type == rider && o->ai[0] == (float)self) {
                *cheight = 62;
                break;
            }
        }
    }
    if (npc->type == 576 || npc->type == 577) {
        cpos->x += 32.0f;
        *cwidth -= 64;
    }
    if (*cheight != npc->height)
        cpos->y += (float)(npc->height - *cheight);
}

static int move_slopes_and_stair(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 tr_collision_ctx_t *ctx, int fall, float gravity)
{
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec4_t v4;
    tr_vec2_t vector;
    int32_t cwidth;
    int32_t cheight;
    /* Collision_MoveSlopesAndStairFall. NPC.cs 75536-75589.
     * aiStyle 7 town stair logic is skipped for style 1. */
    if (fall)
        npc->stair_fall = 1;
    if (npc->ai_style == 7) {
        int32_t num;
        int32_t num2;
        int32_t num3 = 16;
        int flag = 0;
        int32_t num4;
        /* Collision_MoveSlopesAndStairFall aiStyle 7. NPC.cs 75541-75568. */
        num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        num2 = tr_f32_to_i32(npc->position.y) / 16;
        if (tr_worldgen_in_world(num, num2, 0, sim->world.max_tiles_x,
                                 sim->world.max_tiles_y)) {
            if (tile_active(&sim->ck->world, num, num2)
                && tr_worldgen_tbl_solid((int32_t)tile_type_at(&sim->ck->world, num, num2)))
                flag = 1;
            if (!npc->town_npc)
                flag = 0;
            if (!sim->world.day_time || sim->world.eclipse) {
                flag = 1;
            } else {
                num4 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
                if (npc->home_tile_y - num4 > num3)
                    flag = 1;
            }
            if (flag) {
                if ((npc->position.y + (float)npc->height - 8.0f) / 16.0f
                    < (float)npc->home_tile_y)
                    npc->stair_fall = 1;
                else
                    npc->stair_fall = 0;
            }
        }
    }
    tr_npc_tile_collision_params(sim, npc, &cpos, &cwidth, &cheight);
    vector.x = npc->position.x - cpos.x;
    vector.y = npc->position.y - cpos.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    v4 = tr_collision_slope_collision(ctx, cpos, vel, cwidth, cheight, gravity,
                                      npc->stair_fall ? 1 : 0);
    sim->world.collision_stair = ctx->stair ? 1u : 0u;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1u : 0u;
    sim->world.collision_sloping = ctx->sloping ? 1u : 0u;
    if (ctx->stair_fall)
        npc->stair_fall = 1;
    else if (!fall)
        npc->stair_fall = 0;
    if (ctx->stair && fabsf(v4.y - npc->position.y) > 8.0f) {
        npc->gfx_off_y -= v4.y - npc->position.y;
        npc->step_speed = 2.0f;
    }
    npc->position.x = v4.x;
    npc->position.y = v4.y;
    npc->velocity.x = v4.z;
    npc->velocity.y = v4.w;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
    return TR_TICK_OK;
}

/* Collision.up / Collision.down are statics every TileCollision call writes
 * (Collision.cs:1595-1596); the last writer in a tick is what the state log
 * sees. NPC.UpdateCollision's calls write them like the player's. */
static void store_collision_up_down(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1u : 0u;
    sim->world.collision_down = ctx->down ? 1u : 0u;
}

enum { TR_NPC_EDGE_CAP = 64 };

/* Per-sim pool 25 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */

static tr_ck_value_t *conveyor_list(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

/* Collision.StepConveyorBelt. Collision.cs 2823. Hitbox.Inflate copies a
 * value Rectangle. GetEntityEdgeTiles with left=false, right=false fills
 * the cache even when no belt is present. gravDir is 1f for NPCs. */
static int step_conveyor_belt(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num, num2, num3, num4, num5, num6, i, n;
    int32_t acc;
    int32_t acc2;
    int flag;
    tr_ck_value_t *list;
    tr_ck_value_t *g_npc_edge_pts;
    tr_world_t *w;
    tr_collision_ctx_t ctx;
    tr_vec2_t line_start;
    tr_vec2_t line_start2;
    tr_vec2_t line_end;
    tr_vec2_t line_end2;
    tr_vec2_t vector;
    tr_vec2_t aabb_pos;
    tr_vec2_t aabb_dim;
    tr_vec2_t vel;
    tr_vec2_t pos;
    float grav_dir = 1.0f;

    num = tr_f32_to_i32(npc->position.x);
    num2 = tr_f32_to_i32(npc->position.y);
    num3 = tr_f32_to_i32(npc->position.x + (float)npc->width);
    num4 = tr_f32_to_i32(npc->position.y + (float)npc->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    n = 0;
    g_npc_edge_pts = tr_tick_sim_pool(sim, 25, sizeof(tr_ck_value_t) * TR_NPC_EDGE_CAP);
    if (!g_npc_edge_pts)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "edge tiles pool");
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_NPC_EDGE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented GetEntityEdgeTiles overflow Collision.cs 2782");
        }
        g_npc_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_npc_edge_pts[n].n = 0;
        g_npc_edge_pts[n].u.point.x = i;
        g_npc_edge_pts[n].u.point.y = num2;
        n++;
        g_npc_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_npc_edge_pts[n].n = 0;
        g_npc_edge_pts[n].u.point.x = i;
        g_npc_edge_pts[n].u.point.y = num2 + num6;
        n++;
    }
    list = conveyor_list(sim);
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Collision._cacheForConveyorBelts");
    }
    list->n = n;
    list->u.seq.items = g_npc_edge_pts;
    sim->world.collision_cache_for_conveyor_belts = n;

    acc = 0;
    acc2 = 0;
    flag = 0;
    vector.x = 0.0001f;
    vector.y = 0.0001f;
    aabb_pos.x = npc->position.x - vector.x;
    aabb_pos.y = npc->position.y - vector.y;
    aabb_dim.x = (float)npc->width + vector.x * 2.0f;
    aabb_dim.y = (float)npc->height + vector.y * 2.0f;
    memset(&line_start, 0, sizeof(line_start));
    memset(&line_start2, 0, sizeof(line_start2));
    memset(&line_end, 0, sizeof(line_end));
    memset(&line_end2, 0, sizeof(line_end2));

    w = &sim->ck->world;
    for (i = 0; i < n; i++) {
        int32_t tx = g_npc_edge_pts[i].u.point.x;
        int32_t ty = g_npc_edge_pts[i].u.point.y;
        size_t id;
        uint16_t type;
        int32_t num4d;
        int32_t num5d;
        uint8_t slope;

        if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
            continue;
        id = tr_tile_id(w, tx, ty);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            continue;
        if ((w->state[id].bits & TR_STATE_ACTUATED) != 0)
            continue;
        type = w->tile_type[id];
        num4d = tr_tile_sets_conveyor_direction((int32_t)type);
        if (num4d == 0)
            continue;

        line_start.x = (float)(tx * 16);
        line_start2.x = line_start.x;
        line_end.x = (float)(tx * 16 + 16);
        line_end2.x = line_end.x;
        slope = tile_slope(w, tx, ty);
        switch (slope) {
        case 1:
            line_start2.y = (float)(ty * 16);
            line_end2.y = (float)(ty * 16 + 16);
            line_end.y = line_end2.y;
            line_start.y = line_end2.y;
            break;
        case 2:
            line_end2.y = (float)(ty * 16);
            line_start2.y = (float)(ty * 16 + 16);
            line_end.y = line_start2.y;
            line_start.y = line_start2.y;
            break;
        case 3:
            line_end.y = (float)(ty * 16);
            line_start2.y = line_end.y;
            line_end2.y = line_end.y;
            line_start.y = (float)(ty * 16 + 16);
            break;
        case 4:
            line_start.y = (float)(ty * 16);
            line_start2.y = line_start.y;
            line_end2.y = line_start.y;
            line_end.y = (float)(ty * 16 + 16);
            break;
        default:
            if (tile_half(w, tx, ty)) {
                line_start2.y = (float)(ty * 16 + 8);
                line_end2.y = line_start2.y;
            } else {
                line_start2.y = (float)(ty * 16);
                line_end2.y = line_start2.y;
            }
            line_start.y = (float)(ty * 16 + 16);
            line_end.y = line_start.y;
            break;
        }

        num5d = 0;
        if (!tr_tile_sets_platforms((int32_t)type)
            && aabb_line2(aabb_pos, aabb_dim, line_start, line_end))
            num5d--;
        if (aabb_line2(aabb_pos, aabb_dim, line_start2, line_end2))
            num5d++;
        if (num5d != 0) {
            flag = 1;
            acc += num4d * num5d * (int32_t)grav_dir;
            if (tile_left_slope(w, tx, ty))
                acc2 += (int32_t)grav_dir * -num4d;
            if (tile_right_slope(w, tx, ty))
                acc2 -= (int32_t)grav_dir * -num4d;
        }
    }

    if (flag && acc != 0) {
        float nx;
        float ny;
        float len;

        acc = i32_sign(acc);
        acc2 = i32_sign(acc2);
        nx = (float)acc * grav_dir;
        ny = (float)acc2;
        len = sqrtf(nx * nx + ny * ny);
        if (len != 0.0f) {
            /* Vector2.Normalize(...) * 2.5f (Collision.cs 2919): FNA
             * multiplies by 1 / Length. */
            nx = nx * (1.0f / len) * 2.5f;
            ny = ny * (1.0f / len) * 2.5f;
        }
        fill_ctx(sim, &ctx);
        pos.x = npc->position.x;
        pos.y = npc->position.y;
        vel.x = nx;
        vel.y = ny;
        vel = tr_collision_tile_collision(&ctx, pos, vel, npc->width, npc->height,
                                          0, 0, (int32_t)grav_dir);
        npc->position.x += vel.x;
        npc->position.y += vel.y;
        pos.x = npc->position.x;
        pos.y = npc->position.y;
        vel.x = 0.0f;
        vel.y = 2.5f * grav_dir;
        vel = tr_collision_tile_collision(&ctx, pos, vel, npc->width, npc->height,
                                          0, 0, (int32_t)grav_dir);
        npc->position.x += vel.x;
        npc->position.y += vel.y;
        store_collision_up_down(sim, &ctx);
    }
    return TR_TICK_OK;
}

/* Collision_MoveSnailOnSlopes. NPC.cs 75591-75607. */
static int move_snail_on_slopes(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                tr_collision_ctx_t *ctx, float gravity)
{
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec4_t vector;

    pos.x = npc->position.x;
    pos.y = npc->position.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    vector = tr_collision_slope_collision(ctx, pos, vel, npc->width, npc->height,
                                          gravity, 0);
    sim->world.collision_stair = ctx->stair ? 1u : 0u;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1u : 0u;
    sim->world.collision_sloping = ctx->sloping ? 1u : 0u;
    if (npc->position.x != vector.x || npc->position.y != vector.y) {
        if (npc->ai[2] == 0.0f && npc->velocity.y > 0.0f
            && ((npc->direction < 0 && npc->rotation == 1.57f
                 && npc->sprite_direction == 1)
                || (npc->direction > 0 && npc->rotation == 4.71f
                    && npc->sprite_direction == -1)))
            npc->direction *= -npc->direction;
        npc->ai[2] = 2.0f;
        npc->direction_y = 1;
        npc->rotation = 0.0f;
    }
    npc->position.x = vector.x;
    npc->position.y = vector.y;
    npc->velocity.x = vector.z;
    npc->velocity.y = vector.w;
    (void)sim;
    return TR_TICK_OK;
}

int tr_npc_update_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float gravity)
{
    tr_collision_ctx_t ctx;
    int lava = 0;
    int fall;
    int rc;
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec2_t old_dry;
    int32_t cwidth;
    int32_t cheight;

    if (!sim || !npc || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "collision has no sim");

    fill_ctx(sim, &ctx);
    walk_down_slope(sim, npc, gravity);
    rc = lava_collision(sim, npc, &ctx, &lava);
    if (rc != TR_TICK_OK) return rc;
    rc = water_collision(sim, npc, &ctx, lava);
    if (rc != TR_TICK_OK) return rc;
    /* WetCollision writes Collision.honey / Collision.shimmer. Collision.cs 1139.
     * The never-wet types skip the call (NPC.cs 75898-75902), leaving the
     * statics as they were (critters lane). */
    if (!(npc->type == 72 || npc->ai_style == 21 || npc->ai_style == 67 || npc->type == 376
          || npc->type == 579 || npc->type == 541 || (npc->ai_style == 7 && npc->ai[0] == 25.0f))) {
        sim->world.collision_honey = ctx.honey ? 1u : 0u;
        sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    }
    if (!npc->wet) {
        npc->lava_wet = 0;
        npc->honey_wet = 0;
        npc->shimmer_wet = 0;
    }
    if (npc->wet_count > 0)
        npc->wet_count = (uint8_t)(npc->wet_count - 1u);

    fall = decide_fall_through(sim, npc);
    npc->old_velocity = npc->velocity;
    npc->collide_x = 0;
    npc->collide_y = 0;
    /* FishTransformationDuringRain. NPC.cs 75747-75788 (critters lane):
     * walking goldfish and their gold kin become swimmers in water and walk
     * again when dry in the rain. Transform keeps direction and velocity. */
    if (sim->world.net_mode != 1) {
        int32_t to = -1;
        int to_water = 0;
        if (npc->type == 230 && npc->wet) {
            to = 55;
            to_water = 1;
        } else if (npc->type == 55 && !npc->wet && sim->world.raining) {
            to = 230;
        } else if (npc->type == 593 && npc->wet) {
            to = 592;
            to_water = 1;
        } else if (npc->type == 592 && !npc->wet && sim->world.raining) {
            to = 593;
        }
        if (to >= 0) {
            int32_t dir = npc->direction;
            tr_tick_vec2_t v = npc->velocity;
            rc = tr_npc_transform(sim, npc, to);
            if (rc != TR_TICK_OK)
                return rc;
            npc->direction = dir;
            npc->velocity = v;
            if (to_water) {
                npc->wet = 1;
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y = 0.0f;
            } else {
                /* UpdateHomeTileState(homeless, x, homeTileY). NPC.cs 39928-39937:
                 * the household status and NetMessage are netMode 2 only. */
                npc->home_tile_x = (int32_t)(npc->position.x / 16.0f) + 10 * npc->direction;
            }
        }
    }
    tr_npc_tile_collision_params(sim, npc, &cpos, &cwidth, &cheight);
    old_dry.x = npc->velocity.x;
    old_dry.y = npc->velocity.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    if (npc->type == 72) {
        /* Collision_MoveBlazingWheel. NPC.cs 75651-75659. */
        tr_vec2_t box;
        int32_t num = 12;
        int32_t num2 = 12;
        box.x = npc->position.x + (float)(npc->width / 2);
        box.y = npc->position.y + (float)(npc->height / 2);
        box.x -= (float)(num / 2);
        box.y -= (float)(num2 / 2);
        vel = tr_collision_no_slope_collision(&ctx, box, vel, num, num2, 1, 1);
    } else if (npc->type >= 542 && npc->type <= 545) {
        /* Collision_MoveSandshark. NPC.cs 75614-75618. */
        if (!sim->world.remix_world)
            vel = tr_collision_advanced_tile_collision(&ctx, cpos, vel, cwidth,
                                                       cheight, fall, fall, 1,
                tr_tile_sets_for_advanced_collision_for_sandshark);
    } else {
        /* Collision_MoveNormal. NPC.cs 75609-75612. */
        vel = tr_collision_tile_collision(&ctx, cpos, vel, cwidth, cheight, fall, fall, 1);
    }
    store_collision_up_down(sim, &ctx);
    npc->velocity.x = vel.x;
    npc->velocity.y = vel.y;
    /* Collision_MoveSolarSroller. NPC.cs 75620-75637 (critters lane). */
    if (npc->type == 417 && npc->ai[0] == 6.0f
        && (npc->velocity.x != npc->old_velocity.x || npc->velocity.y != npc->old_velocity.y)) {
        npc->ai[2] -= 1.0f;
        npc->ai[3] = 1.0f;
        if (npc->ai[2] > 0.0f) {
            if (npc->velocity.x != 0.0f && npc->velocity.x != npc->old_velocity.x) {
                npc->velocity.x = (0.0f - npc->old_velocity.x) * 0.9f;
                npc->direction *= -1;
            }
            if (npc->velocity.y != 0.0f && npc->velocity.y != npc->old_velocity.y)
                npc->velocity.y = (0.0f - npc->old_velocity.y) * 0.9f;
        }
    }
    /* Collision_MoveStardustCell. NPC.cs 75639-75649. */
    if (npc->type == 405 || npc->type == 406) {
        if (npc->velocity.x != npc->old_velocity.x
            || npc->velocity.y != npc->old_velocity.y) {
            if (npc->velocity.x != 0.0f && npc->velocity.x != npc->old_velocity.x)
                npc->velocity.x = (0.0f - npc->old_velocity.x) * 0.8f;
            if (npc->velocity.y != 0.0f && npc->velocity.y != npc->old_velocity.y)
                npc->velocity.y = (0.0f - npc->old_velocity.y) * 0.8f;
        }
    }
    if (npc->wet) {
        float slow;
        if (npc->shimmer_wet)
            slow = npc->shimmer_movement_speed;
        else if (npc->honey_wet)
            slow = npc->honey_movement_speed;
        else if (npc->lava_wet)
            slow = npc->lava_movement_speed;
        else
            slow = npc->water_movement_speed;
        move_while_wet(npc, &ctx, old_dry, slow);
    } else {
        move_while_dry(npc, &ctx);
    }
    store_collision_up_down(sim, &ctx);
    if (npc->ai_style == 67) {
        rc = move_snail_on_slopes(sim, npc, &ctx, gravity);
        store_collision_up_down(sim, &ctx);
        if (rc != TR_TICK_OK) return rc;
        return TR_TICK_OK;
    }
    if (npc->type == 72 || npc->type == 247 || npc->type == 248
        || (npc->type >= 542 && npc->type <= 545)
        || (tr_npc_sets_belongs_to_invasion_old_ones_army(npc->type) && npc->no_gravity)) {
        return TR_TICK_OK;
    }
    rc = move_slopes_and_stair(sim, npc, &ctx, fall, gravity);
    store_collision_up_down(sim, &ctx);
    if (rc != TR_TICK_OK) return rc;
    if (npc->town_npc) {
        rc = step_conveyor_belt(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}
