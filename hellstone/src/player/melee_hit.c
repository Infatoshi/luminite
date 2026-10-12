/* Remaining melee arms of Player.ItemCheck.
 * Oracle: Player.cs GetMeleeHitbox 37613-37711, EmitUseVisuals 37312,
 * ProcessHitAgainstNPC parry 36903, StatusToNPC 4622, OnHit 4905,
 * ApplyNPCOnHitEffects 37031, addDPS 44598, ClearBuff 3873, NPC.AddBuff 73387,
 * Item.NPCtoBanner Item.cs 1897. Dedicated-server netMode 0: Dust screen-culls
 * before RNG; Gore.NewGore runs; sound is culled under Main.dedServ.
 */

#include "terraria/light.h"
#include "terraria/player/melee_hit.h"

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_DAMAGE_CLASS_MELEE = 2,
    TR_DAMAGE_CLASS_MELEE_NO_SPEED = 3,
    TR_DATETIME_KIND_LOCAL = 2,
    TR_GORE_TIME = 600
};

/* .NET DateTime ticks for 2026-08-26 00:00:00. Calendar_date of every
 * tick fixture. Kind Local. Player.addDPS Player.cs 44598. */
static const int64_t k_calendar_ticks = 639232992000000000LL;

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static int item_type_ok(int32_t type)
{
    return type > 0 && (uint32_t)type < (uint32_t)TR_ITEM_DEFAULTS_COUNT;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int ck_set_color(tr_ck_value_t *obj, const char *name,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

/* Slot the last NewDust here returned; 6000 (the shared dummy) after an
 * off-screen-only site. */
static int32_t s_dust_cur = 6000;

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (s_dust_cur < 0 || s_dust_cur >= arr->n
        || arr->u.seq.items[s_dust_cur].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[%d] not an object", (int)s_dust_cur);
    *slot_out = &arr->u.seq.items[s_dust_cur];
    return TR_TICK_OK;
}

static int dust_dummy_no_gravity_scale_vel(tr_tick_sim_t *sim, float vel_mul,
                                           float vel_y_add, float vel_xy_mul)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    /* Culled NewDust returns 6000; later field writes still land. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Player.cs:37538");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Player.cs:37539");
    v->u.vec2.x *= vel_mul * vel_xy_mul;
    v->u.vec2.y *= vel_mul * vel_xy_mul;
    v->u.vec2.y += vel_y_add;
    return TR_TICK_OK;
}

static int dust_dummy_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (ck_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Player.cs:37312");
    return TR_TICK_OK;
}

static int dust_dummy_mul_vel(tr_tick_sim_t *sim, float s)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Player.cs:37312");
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return TR_TICK_OK;
}

static int dust_dummy_div_vel_xy(tr_tick_sim_t *sim, float s)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Player.cs:37351");
    v->u.vec2.x /= s;
    v->u.vec2.y /= s;
    return TR_TICK_OK;
}

static int dust_dummy_add_vel(tr_tick_sim_t *sim, float dx, float dy)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Player.cs:37555");
    v->u.vec2.x += dx;
    v->u.vec2.y += dy;
    return TR_TICK_OK;
}

static int dust_dummy_set_pos(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *slot;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (ck_set_vec2(slot, "position", x, y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Dust.cs:101");
    return TR_TICK_OK;
}

static int dust_dummy_set_fadein(tr_tick_sim_t *sim, float v)
{
    tr_ck_value_t *slot;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (ck_set_f32(slot, "fadeIn", v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].fadeIn Player.cs:37523");
    return TR_TICK_OK;
}

static int dust_dummy_mul_scale(tr_tick_sim_t *sim, float s)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Player.cs:37576");
    v->u.f32 *= s;
    return TR_TICK_OK;
}

static int dust_dummy_set_color(tr_tick_sim_t *sim, uint8_t r, uint8_t g,
                                uint8_t b, uint8_t a)
{
    tr_ck_value_t *slot;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (ck_set_color(slot, "color", r, g, b, a) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].color Player.cs:37414");
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1163. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_slot)
        *out_slot = 600;
    if (tr_tick_cosmetic_server(sim)) /* Gore.cs 1094; abort tapes, oracle 0123 */
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs 1092");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs 1092");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;

        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (type == 11 || type == 12 || type == 13 || type == 16 || type == 17
        || type == 61 || type == 62 || type == 63 || type == 99
        || type == 220 || type == 221 || type == 222)
        ck_set_bool(obj, "sticky", 0);
    else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", TR_GORE_TIME);
    }
    if (type == 16 || type == 17) {
        ck_set_i32(obj, "alpha", 100);
        ck_set_f32(obj, "scale", 0.7f);
        ck_set_f32(obj, "light", 1.0f);
    }
    tr_tick_gore_slot_load(sim, num);
    return TR_TICK_OK;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;

    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t vec2_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return vec2(a.x + b.x, a.y + b.y);
}

static tr_tick_vec2_t vec2_sub(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return vec2(a.x - b.x, a.y - b.y);
}

static tr_tick_vec2_t vec2_scale(tr_tick_vec2_t a, float s)
{
    return vec2(a.x * s, a.y * s);
}

static float vec2_length(tr_tick_vec2_t a)
{
    return sqrtf(a.x * a.x + a.y * a.y);
}

static tr_tick_vec2_t vec2_rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Utils.RotatedBy Utils.cs 966. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    tr_tick_vec2_t o;

    o.x = v.x * c - v.y * s;
    o.y = v.x * s + v.y * c;
    return o;
}

static tr_tick_vec2_t to_rotation_vector2(float angle)
{
    /* Utils.ToRotationVector2 Utils.cs 964: double Math.Cos/Sin, then
     * (float); cosf/sinf can differ by an ulp. */
    return vec2((float)cos((double)angle), (float)sin((double)angle));
}

static tr_tick_vec2_t vec2_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs 200-202. *= 1/sqrt, not /= len. */
    float inv;
    float sum;

    sum = v.x * v.x + v.y * v.y;
    inv = 1.0f / (float)sqrt((double)sum);
    v.x *= inv;
    v.y *= inv;
    return v;
}

static tr_tick_vec2_t vec2_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    float len;

    /* Utils.SafeNormalize Utils.cs 1046. */
    if (v.x == 0.0f && v.y == 0.0f)
        return def;
    if (v.x != v.x || v.y != v.y)
        return def;
    len = vec2_length(v);
    if (len == 0.0f)
        return def;
    return vec2_normalize(v);
}

static float vec2_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return vec2_length(vec2_sub(a, b));
}

static float vec2_dot(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x * b.x + a.y * b.y;
}

static tr_tick_vec2_t rotated_relative_point(const tr_tick_player_t *p,
                                            tr_tick_vec2_t pos)
{
    /* Player.RotatedRelativePoint Player.cs 2941. fullRotation 0, not
     * sleeping/sitting, gfxOffY 0 is the identity. */
    if (p->full_rotation == 0.0f && !p->sleeping.is_sleeping
        && !p->sitting.is_sitting) {
        pos.y += p->gfx_off_y;
        return pos;
    }
    pos.y += p->gfx_off_y;
    return pos;
}

static void get_point_on_swung_item_path(const tr_tick_player_t *p,
                                         float sprite_w, float sprite_h,
                                         float norm, float item_scale,
                                         tr_tick_vec2_t *location,
                                         tr_tick_vec2_t *outward)
{
    /* GetPointOnSwungItemPath Player.cs 37301. Vector2 * float rounds
     * per multiply: ((outward * num) * norm) * itemScale. */
    float num;
    float num2;

    num = sqrtf(sprite_w * sprite_w + sprite_h * sprite_h);
    num2 = (p->direction == 1 ? 1.0f : 0.0f) * (pi_f() / 2.0f);
    if (p->grav_dir == -1.0f)
        num2 += (pi_f() / 2.0f) * (float)p->direction;
    *outward = vec2_rotated_by(to_rotation_vector2(p->item_rotation),
                               (double)(3.926991f + num2));
    *location = rotated_relative_point(p,
        vec2_add(p->item_location,
                 vec2_scale(vec2_scale(vec2_scale(*outward, num), norm), item_scale)));
}

static tr_tick_vec2_t closest_point_on_line(tr_tick_vec2_t p, tr_tick_vec2_t a,
                                            tr_tick_vec2_t b)
{
    /* Utils.ClosestPointOnLine Utils.cs 1055. */
    tr_tick_vec2_t value;
    tr_tick_vec2_t vector;
    float num;
    float num2;

    value = vec2_sub(p, a);
    vector = vec2_sub(b, a);
    num = vector.x * vector.x + vector.y * vector.y;
    if (num == 0.0f)
        return a;
    num2 = vec2_dot(value, vector) / num;
    if (num2 < 0.0f)
        return a;
    if (num2 > 1.0f)
        return b;
    return vec2_add(a, vec2_scale(vector, num2));
}

static int vec2_between(tr_tick_vec2_t vec, tr_tick_vec2_t lo, tr_tick_vec2_t hi)
{
    /* Utils.Between Utils.cs 1005. */
    if (vec.x >= lo.x && vec.x <= hi.x && vec.y >= lo.y)
        return vec.y <= hi.y ? 1 : 0;
    return 0;
}

static float line_rect_distance(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                                tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Utils.LineRectangleDistance Utils.cs 384. */
    tr_tick_vec2_t tl;
    tr_tick_vec2_t tr;
    tr_tick_vec2_t bl;
    tr_tick_vec2_t br;
    float d0;
    float d1;
    float d2;
    float d3;
    float m0;
    float m1;

    tl = vec2((float)rx, (float)ry);
    tr = vec2((float)(rx + rw), (float)ry);
    bl = vec2((float)rx, (float)(ry + rh));
    br = vec2((float)(rx + rw), (float)(ry + rh));
    if (vec2_between(a, tl, br) || vec2_between(b, tl, br))
        return 0.0f;
    d0 = vec2_dist(tl, closest_point_on_line(tl, a, b));
    d1 = vec2_dist(tr, closest_point_on_line(tr, a, b));
    d2 = vec2_dist(bl, closest_point_on_line(bl, a, b));
    d3 = vec2_dist(br, closest_point_on_line(br, a, b));
    m0 = d0 < d1 ? d0 : d1;
    m1 = d2 < d3 ? d2 : d3;
    return m0 < m1 ? m0 : m1;
}

static tr_tick_vec2_t npc_center(const tr_tick_npc_t *n)
{
    return vec2(n->position.x + (float)(n->width / 2),
                n->position.y + (float)(n->height / 2));
}

static tr_tick_vec2_t player_mounted_center(const tr_tick_player_t *p)
{
    /* Player.MountedCenter Player.cs 2304. HeightOffsetHitboxCenter 0. */
    return vec2(p->position.x + (float)(p->width / 2), p->position.y + 21.0f);
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *p)
{
    return vec2(p->position.x + (float)(p->width / 2),
                p->position.y + (float)(p->height / 2));
}

static tr_tick_vec2_t closest_point_in_rect(int32_t x, int32_t y, int32_t w,
                                            int32_t h, tr_tick_vec2_t p)
{
    /* Utils.ClosestPointInRect Utils.cs 901. */
    if (p.x < (float)x)
        p.x = (float)x;
    if (p.x > (float)(x + w))
        p.x = (float)(x + w);
    if (p.y < (float)y)
        p.y = (float)y;
    if (p.y > (float)(y + h))
        p.y = (float)(y + h);
    return p;
}

static int npc_can_be_chased(const tr_tick_npc_t *n)
{
    /* NPC.CanBeChasedBy NPC.cs 73489. */
    if (n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
        && !n->friendly)
        return n->immortal ? 0 : 1;
    return 0;
}

static int npc_hittable_on_hit(const tr_tick_npc_t *n)
{
    /* NPC.HittableForOnHitRewards NPC.cs 73497. */
    if (tr_npc_sets_counts_as_critter(n->type) || n->immortal)
        return 0;
    return 1;
}

static int spawn_proj(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                      int32_t type, int32_t damage, float knock_back,
                      int32_t owner, float ai0, float ai1, int32_t *out_slot,
                      const tr_tick_item_t *from_item)
{
    int rc;
    tr_tick_projectile_t *pr;

    rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, knock_back, owner,
                           ai0, ai1, 0.0f, out_slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* ApplyStatsFromSource item branch. Projectile.TML.cs 126-137. */
    if (from_item && *out_slot >= 0 && *out_slot < TR_TICK_SIM_PROJECTILE_CAP) {
        pr = &sim->projectiles[*out_slot];
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
            pr->crit += tr_player_weapon_crit(sim, &sim->players[owner], from_item);
            pr->armor_penetration += tr_player_weapon_armor_pen(sim, &sim->players[owner],
                                                                from_item);
        }
        if (from_item->damage >= 0)
            pr->original_damage = from_item->damage;
        sim->proj_original_crit[*out_slot] += from_item->crit;
        sim->proj_original_armor_pen[*out_slot] += from_item->armor_penetration;
    }
    return TR_TICK_OK;
}

static int bee_type(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t *out)
{
    /* Player.beeType Player.cs 10131. */
    if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
        p->make_strong_bee = 1;
        *out = 566;
        return TR_TICK_OK;
    }
    p->make_strong_bee = 0;
    *out = 181;
    return TR_TICK_OK;
}

static int bee_damage(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dmg,
                      int32_t *out)
{
    /* Player.beeDamage Player.cs 10142. */
    if (p->make_strong_bee) {
        *out = dmg + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
        return TR_TICK_OK;
    }
    *out = dmg + tr_rng_next_max(&sim->main_rand, 2, 10147u);
    return TR_TICK_OK;
}

static float bee_kb(const tr_tick_player_t *p, float kb)
{
    /* Player.beeKB Player.cs 10150. */
    if (p->make_strong_bee)
        return 0.5f + kb * 1.1f;
    return kb;
}

static int32_t round_even_to_i32(double x)
{
    double fl;
    double frac;
    int32_t n;

    if (x < 0.0)
        return -round_even_to_i32(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    if ((n & 1) == 0)
        return n;
    return n + 1;
}

static uint8_t clamp_u8_from_i32(int32_t v)
{
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static double hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb Main.cs 41270. */
    if (c < 0.0)
        c += 1.0;
    if (c > 1.0)
        c -= 1.0;
    if (6.0 * c < 1.0)
        return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0)
        return t2;
    if (3.0 * c < 2.0)
        return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

static void hsl_to_rgb(float hue, float sat, float lum, uint8_t *r, uint8_t *g,
                       uint8_t *b)
{
    /* Main.hslToRgb Main.cs 41242. */
    double num;
    double num2;
    double t;
    double c;
    double c2;
    double num3;

    if (sat == 0.0f) {
        *r = clamp_u8_from_i32(round_even_to_i32((double)lum * 255.0));
        *g = *r;
        *b = *r;
        return;
    }
    num = (double)hue;
    if (!((double)lum < 0.5))
        num2 = (double)(lum + sat - lum * sat);
    else
        num2 = (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    c = num + 1.0 / 3.0;
    c2 = num;
    num3 = num - 1.0 / 3.0;
    c = hue2rgb(c, t, num2);
    c2 = hue2rgb(c2, t, num2);
    num3 = hue2rgb(num3, t, num2);
    *r = clamp_u8_from_i32(round_even_to_i32(c * 255.0));
    *g = clamp_u8_from_i32(round_even_to_i32(c2 * 255.0));
    *b = clamp_u8_from_i32(round_even_to_i32(num3 * 255.0));
}

static int solve_quadratic(float a, float b, float c, float *r1, float *r2)
{
    /* Utils.SolveQuadratic Utils.cs 287. */
    float num;

    num = b * b - 4.0f * a * c;
    *r1 = 0.0f;
    *r2 = 0.0f;
    if (num > 0.0f) {
        *r1 = (0.0f - b + sqrtf(num)) / (2.0f * a);
        *r2 = (0.0f - b - sqrtf(num)) / (2.0f * a);
        return 1;
    }
    if (num < 0.0f)
        return 0;
    *r1 = *r2 = (0.0f - b + sqrtf(num)) / (2.0f * a);
    return 1;
}

static int chase_results(tr_tick_vec2_t chaser, float speed, tr_tick_vec2_t runner,
                         tr_tick_vec2_t runner_vel, int *happens, float *time,
                         tr_tick_vec2_t *chaser_vel)
{
    /* Utils.GetChaseResults Utils.cs 235. */
    tr_tick_vec2_t value;
    float num;
    float num2;
    float a;
    float b;
    float c;
    float t3;
    float t4;
    tr_tick_vec2_t intercept;

    *happens = 0;
    *time = 0.0f;
    *chaser_vel = vec2(0.0f, 0.0f);
    if (chaser.x == runner.x && chaser.y == runner.y) {
        *happens = 1;
        *time = 0.0f;
        *chaser_vel = vec2(0.0f, 0.0f);
        return TR_TICK_OK;
    }
    if (speed <= 0.0f)
        return TR_TICK_OK;
    value = vec2_sub(chaser, runner);
    num = vec2_length(value);
    num2 = vec2_length(runner_vel);
    if (num2 == 0.0f) {
        *time = num / speed;
        intercept = runner;
    } else {
        a = speed * speed - num2 * num2;
        b = 2.0f * vec2_dot(value, runner_vel);
        c = (0.0f - num) * num;
        if (!solve_quadratic(a, b, c, &t3, &t4))
            return TR_TICK_OK;
        if (t3 < 0.0f && t4 < 0.0f)
            return TR_TICK_OK;
        if (t3 > 0.0f && t4 > 0.0f)
            *time = t3 < t4 ? t3 : t4;
        else
            *time = t3 > t4 ? t3 : t4;
        intercept = vec2_add(runner, vec2_scale(runner_vel, *time));
    }
    *chaser_vel = vec2_scale(vec2_sub(intercept, chaser), 1.0f / *time);
    *happens = 1;
    return TR_TICK_OK;
}

static int heal_effect_rng(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.HealEffect Player.cs 3173 then CombatText.NewText CombatText.cs
     * 42-68. combatText is schema-skipped; the two Next draws still run. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    xmin = -tr_f64_to_i32((double)p->width * 0.5);
    xmax = tr_f64_to_i32((double)p->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)p->height * 0.5);
    ymax = tr_f64_to_i32((double)p->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static int kill_oldest_javelin(tr_tick_sim_t *sim, int32_t protected_idx,
                               int32_t proj_type, int32_t npc_who)
{
    /* Projectile.KillOldestJavelin Projectile.cs 11948. Buffer length 5. */
    int32_t n;
    int32_t i;
    int32_t found[5];
    int32_t times[5];

    n = 0;
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        tr_tick_projectile_t *pr;

        if (i == protected_idx)
            continue;
        pr = &sim->projectiles[i];
        if (!pr->active)
            continue;
        if (pr->owner != sim->world.my_player)
            continue;
        if (pr->type != proj_type)
            continue;
        if (pr->ai[0] != 1.0f)
            continue;
        if (pr->ai[1] != (float)npc_who)
            continue;
        found[n] = i;
        times[n] = pr->time_left;
        n++;
        if (n >= 5)
            break;
    }
    if (n < 5)
        return TR_TICK_OK;
    (void)found;
    (void)times;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED KillOldestJavelin Projectile.cs:11968");
}

int tr_player_item_counts_as_melee(const tr_tick_item_t *it)
{
    int32_t dc;

    /* Item.melee -> CountsAsClass(DamageClass.Melee). Item.cs 734.
     * Melee Type 2; MeleeNoSpeed Type 3 inherits Melee effects. */
    if (!it || !item_type_ok(it->type))
        return 0;
    dc = tr_item_defaults_damage_class_type_id((uint32_t)it->type);
    return (dc == TR_DAMAGE_CLASS_MELEE
            || dc == TR_DAMAGE_CLASS_MELEE_NO_SPEED) ? 1 : 0;
}

static float melee_item_scale(const tr_tick_player_t *p, const tr_tick_item_t *it)
{
    /* Player.GetAdjustedItemScale Player.cs 35518 / ApplyMeleeScale 35527. */
    float scale;

    scale = it->scale;
    if (tr_player_item_counts_as_melee(it) && p->melee_scale_glove)
        scale *= 1.1f;
    return scale;
}

static void player_clear_buff(tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    /* Player.ClearBuff Player.cs 3873. DelBuff lives in debuffs.c. */
    if (type == 0)
        return;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == type)
            tr_player_del_buff(p, i);
    }
}

int tr_player_melee_use_style_3_hitbox(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it, int *dont_attack,
                                       int32_t *x, int32_t *y, int32_t *w,
                                       int32_t *h)
{
    /* ItemCheck_GetMeleeHitbox useStyle 3 Player.cs 37665. */
    (void)sim;
    if ((double)p->item_animation > (double)p->item_animation_max * 0.666) {
        *dont_attack = 1;
        return TR_TICK_OK;
    }
    if (p->direction == -1)
        *x -= tr_f64_to_i32((double)(*w) * 1.4 - (double)(*w));
    *w = tr_f64_to_i32((double)(*w) * 1.4);
    *y += tr_f64_to_i32((double)(*h) * 0.6);
    *h = tr_f64_to_i32((double)(*h) * 0.6);
    if (it->type == 946 || it->type == 4707) {
        *h += 14;
        *w -= 10;
        if (p->direction == -1)
            *x += 10;
    }
    return TR_TICK_OK;
}

int tr_player_melee_volcano_hit_flag(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tr_tick_item_t *it, int32_t rx,
                                     int32_t ry, int32_t rw, int32_t rh,
                                     const tr_tick_npc_t *n, int *flag)
{
    tr_tick_vec2_t loc;
    tr_tick_vec2_t loc2;
    tr_tick_vec2_t outward;
    float scale;
    float dist;
    int flag2;
    int32_t nx;
    int32_t ny;

    /* ProcessHitAgainstNPC type 121 Player.cs 36865. */
    (void)sim;
    if (it->type != 121)
        return TR_TICK_OK;
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    scale = melee_item_scale(p, it);
    get_point_on_swung_item_path(p, 70.0f, 70.0f, 0.0f, scale, &loc, &outward);
    get_point_on_swung_item_path(p, 70.0f, 70.0f, 0.9f, scale, &loc2, &outward);
    dist = line_rect_distance(nx, ny, n->width, n->height, loc, loc2);
    flag2 = dist <= 16.0f ? 1 : 0;
    if (!p->spawn_volcano_explosion)
        *flag = (*flag || flag2) ? 1 : 0;
    else
        *flag = flag2;
    (void)rx;
    (void)ry;
    (void)rw;
    (void)rh;
    return TR_TICK_OK;
}

static int emit_dust_rect(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t rx,
                          int32_t ry, int32_t rw, int32_t rh, int32_t type, int mode,
                          int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                          float scale)
{
    /* Dust.NewDust(itemRectangle, type, speed, alpha, color, scale) through
     * the shared port; the dust_dummy_* writes that follow go to the slot it
     * returns. mode: 0 (direction * 2, 0), 1 (velocity * 0.2 + direction * 3,
     * velocity.Y * 0.2), 2 (0, 0), 3 (velocity). */
    float sx = 0.0f;
    float sy = 0.0f;

    switch (mode) {
    case 0:
        sx = (float)(p->direction * 2);
        break;
    case 1:
        sx = p->velocity.x * 0.2f + (float)(p->direction * 3);
        sy = p->velocity.y * 0.2f;
        break;
    case 3:
        sx = p->velocity.x;
        sy = p->velocity.y;
        break;
    default:
        break;
    }
    s_dust_cur = 6000;
    return tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, type, sx, sy, alpha, cr, cg, cb,
                           ca, scale, &s_dust_cur);
}

int tr_player_melee_emit_use_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tr_tick_item_t *it, int32_t rx,
                                     int32_t ry, int32_t rw, int32_t rh)
{
    int melee;
    int rc;
    int32_t i;
    float scale;

    /* ItemCheck_EmitUseVisuals Player.cs 37312. Dust.NewDust screen-culls
     * before RNG (Dust.cs 161). Culled writes land on Main.dust[6000]. */
    if (it->type == 989 && tr_rng_next_max(&sim->main_rand, 5, 37314u) == 0) {
        int32_t r989 = tr_rng_next_max(&sim->main_rand, 3, 37316u);
        int32_t t989 = r989 == 0 ? 15 : (r989 == 1 ? 57 : 58);
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, t989, 0, 150, 0, 0, 0, 0, 1.3f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 2880 && tr_rng_next_max(&sim->main_rand, 2, 37332u) == 0) {
        /* Utils.SelectRandom(Main.rand, 226, 229). */
        int32_t t2880 = tr_rng_next_max(&sim->main_rand, 2, 37333u) == 0 ? 226 : 229;
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, t2880, 0, 150, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((it->type == 44 || it->type == 45 || it->type == 103 || it->type == 104)
        && tr_rng_next_max(&sim->main_rand, 15, 37339u) == 0) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 14, 0, 150, 0, 0, 0, 0, 1.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 46 && tr_rng_next_max(&sim->main_rand, 15, 37342u) == 0) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 14, 0, 150, 0, 0, 0, 0, 1.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 273 || it->type == 675) {
        if (tr_rng_next_max(&sim->main_rand, 5, 37346u) == 0) {
            rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 14, 0, 150, 0, 0, 0, 0, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 27, 1, 100, 0, 0, 0, 0, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_div_vel_xy(sim, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 723 && tr_rng_next_max(&sim->main_rand, 2, 37355u) == 0) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 64, 2, 150, 0, 0, 0, 0, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 65) {
        if (tr_rng_next_max(&sim->main_rand, 5, 37361u) == 0) {
            int32_t d = 6000;

            /* Player.cs 37366. */
            rc = tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 58, 0.0f, 0.0f, 150,
                                 0, 0, 0, 0, 1.2f, &d);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 10, 37364u) == 0) {
            int32_t gt;
            int32_t slot;

            gt = tr_rng_next_range(&sim->main_rand, 16, 18, 37365u);
            rc = gore_new(sim, (float)rx, (float)ry, 0.0f, 0.0f, gt, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (it->type == 3065) {
        int32_t d = 6000;

        /* Player.cs 37373-37374. */
        rc = tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 58, 0.0f, 0.0f, 150,
                             0, 0, 0, 0, 1.2f, &d);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_velocity(sim, d, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 37371u) == 0) {
            int32_t slot;
            tr_ck_field_t *f;
            tr_ck_value_t *obj;
            tr_ck_value_t *vel;
            float cx;
            float cy;

            /* Rectangle.Center is integer X+Width/2. Player.cs 37372. */
            cx = (float)(rx + rw / 2);
            cy = (float)(ry + rh / 2);
            rc = gore_new(sim, cx, cy, 0.0f, 0.0f, 16, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->ck) {
                f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
                if (f && f->value.kind == TR_CK_KIND_ARRAY
                    && slot < f->value.n) {
                    obj = &f->value.u.seq.items[slot];
                    vel = ck_obj_field(obj, "velocity");
                    if (vel && vel->kind == TR_CK_KIND_VEC2) {
                        vel->u.vec2.x *= 0.5f;
                        vel->u.vec2.y *= 0.5f;
                        vel->u.vec2.x += (float)p->direction;
                    }
                }
            }
            tr_tick_gore_slot_load(sim, slot);
        }
    }
    if (it->type == 190) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 40, 1, 0, 0, 0, 0, 0, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (it->type == 213 || it->type == 5295) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 3, 1, 0, 0, 0, 0, 0, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 121) {
        scale = melee_item_scale(p, it);
        for (i = 0; i < 2; i++) {
            double nf;
            tr_tick_vec2_t loc;
            tr_tick_vec2_t outward;
            tr_tick_vec2_t vel;

            nf = tr_rng_next_double(&sim->main_rand, 37389u);
            get_point_on_swung_item_path(p, 70.0f, 70.0f,
                                         0.2f + 0.8f * (float)nf, scale,
                                         &loc, &outward);
            vel = vec2_rotated_by(outward,
                                  (double)(pi_f() / 2.0f)
                                  * (double)p->direction
                                  * (double)p->grav_dir);
            vel = vec2_scale(vel, 4.0f);
            {
                /* Dust.NewDustPerfect(location, 6, vector * 4, 100, default,
                 * 2.5).noGravity Player.cs:37391 (Dust.cs 98: NewDust at a
                 * zero-size box, then position and velocity). */
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, loc.x, loc.y, 0, 0, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                                     2.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", loc.x, loc.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (it->type == 122 || it->type == 217) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 6, 1, 100, 0, 0, 0, 0, 1.9f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 155) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 172, 1, 100, 0, 0, 0, 0, 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 676 && tr_rng_next_max(&sim->main_rand, 3, 37406u) == 0) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 67, 1, 90, 0, 0, 0, 0, 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 3063) {
        double nf;
        uint8_t cr;
        uint8_t cg;
        uint8_t cb;

        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 66, 2, 150, 0, 0, 0, 0, 0.85f);
        if (rc != TR_TICK_OK)
            return rc;
        nf = tr_rng_next_double(&sim->main_rand, 37414u);
        hsl_to_rgb((float)nf, 1.0f, 0.5f, &cr, &cg, &cb);
        rc = dust_dummy_set_color(sim, cr, cg, cb, 255);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_div_vel_xy(sim, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 3823) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 6, 1, 100, 0, 0, 0, 0, 0.7f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_fadein(sim, 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 724 && tr_rng_next_max(&sim->main_rand, 5, 37426u) == 0) {
        rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 67, 1, 90, 0, 0, 0, 0, 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type >= 795 && it->type <= 802) {
        scale = melee_item_scale(p, it);
        for (i = 0; i < 2; i++) {
            double nf;
            tr_tick_vec2_t loc;
            tr_tick_vec2_t outward;
            tr_tick_vec2_t vel;

            nf = tr_rng_next_double(&sim->main_rand, 37434u);
            get_point_on_swung_item_path(p, 60.0f, 60.0f,
                                         0.2f + 0.8f * (float)nf, scale,
                                         &loc, &outward);
            vel = vec2_rotated_by(outward,
                                  (double)(pi_f() / 2.0f)
                                  * (double)p->direction
                                  * (double)p->grav_dir);
            {
                /* Dust.NewDustPerfect(location2, 5, vector2 * 2, 100, default,
                 * 0.7 + NextFloat * 0.6) Player.cs:37436 (Dust.cs 98: NewDust
                 * at a zero-size box, then position and velocity). */
                int32_t ds = 6000;
                float dscale = 0.7f
                    + (float)tr_rng_next_double(&sim->main_rand, 37436u) * 0.6f;
                tr_tick_vec2_t dvel = vec2_scale(vel, 2.0f);

                rc = tr_npc_dust_new(sim, loc.x, loc.y, 0, 0, 5, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                                     dscale, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", loc.x, loc.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvel.x, dvel.y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 20, 37437u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 115, 1, 140, 0, 0, 0, 0, 0.7f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_set_pos(sim, loc.x, loc.y);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_set_fadein(sim, 1.2f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_mul_vel(sim, 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_add_vel(sim, vel.x * 5.0f, vel.y * 5.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (it->type == 367) {
        if (tr_rng_next_max(&sim->main_rand, 3, 37450u) == 0) {
            rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 57, 1, 100, 0, 0, 0, 0, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_div_vel_xy(sim, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_add_vel(sim, (float)(p->direction * 2), 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 37458u) == 0) {
            rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 43, 2, 254, 0, 0, 0, 0, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_mul_vel(sim, 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    {
        /* 4258/4259/198-203/3764-3769 Lighting.AddLight. Player.cs 37475-37516. */
        int32_t t = it->type;
        if (t == 4258 || t == 4259 || (t >= 198 && t <= 203) || (t >= 3764 && t <= 3769)) {
            float n16 = 0.5f, n17 = 0.5f, n18 = 0.5f;
            if (t == 198 || t == 3764) {
                n16 *= 0.1f; n17 *= 0.5f; n18 *= 1.2f;
            } else if (t == 199 || t == 3765) {
                n16 *= 1.0f; n17 *= 0.2f; n18 *= 0.1f;
            } else if (t == 200 || t == 3766) {
                n16 *= 0.1f; n17 *= 1.0f; n18 *= 0.2f;
            } else if (t == 201 || t == 3767) {
                n16 *= 0.8f; n17 *= 0.1f; n18 *= 1.0f;
            } else if (t == 202 || t == 3768) {
                n16 *= 0.8f; n17 *= 0.9f; n18 *= 1.0f;
            } else if (t == 203 || t == 3769) {
                n16 *= 0.8f; n17 *= 0.8f; n18 *= 0.0f;
            } else if (t == 4258 || t == 4259) {
                n16 *= 0.9f; n17 *= 0.5f; n18 *= 0.0f;
            }
            rc = tr_light_add(sim, (int32_t)((p->item_location.x + 6.0f + p->velocity.x) / 16.0f),
                              (int32_t)((p->item_location.y - 14.0f) / 16.0f), n16, n17, n18);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    melee = tr_player_item_counts_as_melee(it);
    if (p->frost_burn && melee && !it->no_melee && !it->no_use_graphic) {
        /* Player.cs 37511. Next always; Dust culled then dummy writes. */
        if (tr_rng_next_max(&sim->main_rand, 2, 37511u) == 0) {
            rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 135, 1, 100, 0, 0, 0, 0, 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (melee && !it->no_melee && !it->no_use_graphic && p->melee_enchant > 0) {
        if (p->melee_enchant == 1) {
            if (tr_rng_next_max(&sim->main_rand, 3, 37520u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 171, 2, 100, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_set_fadein(sim, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_mul_vel(sim, 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 2) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37528u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 75, 1, 100, 0, 0, 0, 0, 2.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 3) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37536u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 6, 1, 100, 0, 0, 0, 0, 2.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_no_gravity_scale_vel(sim, 0.7f, -0.5f, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 4) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37545u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 57, 1, 100, 0, 0, 0, 0, 1.1f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_div_vel_xy(sim, 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 5) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37553u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 169, 2, 100, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_add_vel(sim, (float)p->direction, 0.2f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 6) {
            if (tr_rng_next_max(&sim->main_rand, 2, 37561u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 135, 2, 100, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_add_vel(sim, (float)p->direction, 0.2f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (p->melee_enchant == 7) {
            if (tr_rng_next_max(&sim->main_rand, 20, 37569u) == 0) {
                int32_t rxv;
                int32_t ryv;
                int32_t rsc;

                int32_t t_ench7 = tr_rng_next_range(&sim->main_rand, 139, 143, 37570u);
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, t_ench7, 3, 0, 0, 0, 0, 0, 1.2f);
                if (rc != TR_TICK_OK)
                    return rc;
                {
                    tr_ck_value_t *dslot;
                    tr_ck_value_t *v;

                    rc = dust_dummy_slot(sim, &dslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rxv = tr_rng_next_range(&sim->main_rand, -50, 51, 37572u);
                    ryv = tr_rng_next_range(&sim->main_rand, -50, 51, 37573u);
                    if (dslot) {
                        v = ck_obj_field(dslot, "velocity");
                        if (!v || v->kind != TR_CK_KIND_VEC2)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                    "Main.dust[6000].velocity Player.cs:37572");
                        v->u.vec2.x *= 1.0f + (float)rxv * 0.01f;
                        v->u.vec2.y *= 1.0f + (float)ryv * 0.01f;
                    }
                }
                rxv = tr_rng_next_range(&sim->main_rand, -50, 51, 37574u);
                ryv = tr_rng_next_range(&sim->main_rand, -50, 51, 37575u);
                rc = dust_dummy_add_vel(sim, (float)rxv * 0.05f,
                                        (float)ryv * 0.05f);
                if (rc != TR_TICK_OK)
                    return rc;
                rsc = tr_rng_next_range(&sim->main_rand, -30, 31, 37576u);
                rc = dust_dummy_mul_scale(sim, 1.0f + (float)rsc * 0.01f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 40, 37579u) == 0) {
                int32_t gt;
                int32_t slot;
                int32_t rxv;
                int32_t ryv;
                int32_t rsc;
                tr_ck_field_t *f;
                tr_ck_value_t *obj;
                tr_ck_value_t *vel;
                tr_ck_value_t *sc;

                gt = tr_rng_next_range(&sim->main_rand, 276, 283, 37580u);
                rc = gore_new(sim, (float)rx, (float)ry, p->velocity.x,
                              p->velocity.y, gt, 1.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (sim->ck) {
                    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
                    if (f && f->value.kind == TR_CK_KIND_ARRAY
                        && slot < f->value.n) {
                        obj = &f->value.u.seq.items[slot];
                        vel = ck_obj_field(obj, "velocity");
                        sc = ck_obj_field(obj, "scale");
                        rxv = tr_rng_next_range(&sim->main_rand, -50, 51, 37582u);
                        if (vel && vel->kind == TR_CK_KIND_VEC2)
                            vel->u.vec2.x *= 1.0f + (float)rxv * 0.01f;
                        ryv = tr_rng_next_range(&sim->main_rand, -50, 51, 37583u);
                        if (vel && vel->kind == TR_CK_KIND_VEC2)
                            vel->u.vec2.y *= 1.0f + (float)ryv * 0.01f;
                        rsc = tr_rng_next_range(&sim->main_rand, -20, 21, 37584u);
                        if (sc && sc->kind == TR_CK_KIND_F32)
                            sc->u.f32 *= 1.0f + (float)rsc * 0.01f;
                        rxv = tr_rng_next_range(&sim->main_rand, -50, 51, 37585u);
                        ryv = tr_rng_next_range(&sim->main_rand, -50, 51, 37586u);
                        if (vel && vel->kind == TR_CK_KIND_VEC2) {
                            vel->u.vec2.x += (float)rxv * 0.05f;
                            vel->u.vec2.y += (float)ryv * 0.05f;
                        }
                    }
                    tr_tick_gore_slot_load(sim, slot);
                } else {
                    (void)tr_rng_next_range(&sim->main_rand, -50, 51, 37582u);
                    (void)tr_rng_next_range(&sim->main_rand, -50, 51, 37583u);
                    (void)tr_rng_next_range(&sim->main_rand, -20, 21, 37584u);
                    (void)tr_rng_next_range(&sim->main_rand, -50, 51, 37585u);
                    (void)tr_rng_next_range(&sim->main_rand, -50, 51, 37586u);
                }
            }
        } else if (p->melee_enchant == 8) {
            if (tr_rng_next_max(&sim->main_rand, 4, 37589u) == 0) {
                rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 46, 2, 100, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_nogravity(sim);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_set_fadein(sim, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy_mul_vel(sim, 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (p->magma_stone && melee && !it->no_melee && !it->no_use_graphic) {
        if (tr_rng_next_max(&sim->main_rand, 3, 37597u) != 0) {
            rc = emit_dust_rect(sim, p, rx, ry, rw, rh, 6, 1, 100, 0, 0, 0, 0, 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_no_gravity_scale_vel(sim, 1.0f, 0.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_melee_apply_parry(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, float *scaling_bonus)
{
    /* ProcessHitAgainstNPC parryDamageBuff Player.cs 36903. */
    (void)sim;
    if (!p->parry_damage_buff)
        return TR_TICK_OK;
    if (!tr_player_item_counts_as_melee(it))
        return TR_TICK_OK;
    *scaling_bonus += 4.0f;
    p->parry_damage_buff = 0;
    player_clear_buff(p, 198);
    return TR_TICK_OK;
}

int tr_player_melee_status_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t item_type, int32_t npc_index)
{
    tr_tick_npc_t *n;
    int32_t roll;
    int rc;

    /* Player.StatusToNPC Player.cs 4622. */
    if (npc_index < 0 || npc_index >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "StatusToNPC npc index Player.cs:4622");
    n = &sim->npcs[npc_index];
    if (p->melee_enchant > 0) {
        if (p->melee_enchant == 1) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 4624u);
            rc = tr_npc_add_buff(sim, n, 70, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 2) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 4627u);
            rc = tr_npc_add_buff(sim, n, 39, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 3) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 4630u);
            rc = tr_npc_add_buff(sim, n, 24, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 5) {
            roll = tr_rng_next_range(&sim->main_rand, 10, 20, 4633u);
            rc = tr_npc_add_buff(sim, n, 69, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 6) {
            roll = tr_rng_next_range(&sim->main_rand, 1, 4, 4636u);
            rc = tr_npc_add_buff(sim, n, 31, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 8) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 4639u);
            rc = tr_npc_add_buff(sim, n, 20, 60 * roll, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->melee_enchant == 4) {
            rc = tr_npc_add_buff(sim, n, 72, 120, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->frost_burn) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 15, 4646u);
        rc = tr_npc_add_buff(sim, n, 324, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->magma_stone) {
        if (tr_rng_next_max(&sim->main_rand, 4, 4649u) == 0)
            rc = tr_npc_add_buff(sim, n, 323, 360, 0);
        else if (tr_rng_next_max(&sim->main_rand, 2, 4651u) == 0)
            rc = tr_npc_add_buff(sim, n, 323, 240, 0);
        else
            rc = tr_npc_add_buff(sim, n, 323, 120, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (item_type == 3211) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 10, 4658u);
        rc = tr_npc_add_buff(sim, n, 69, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (item_type == 5129) {
        rc = tr_npc_add_buff(sim, n, 120, 300, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    switch (item_type) {
    case 121:
        if (tr_rng_next_max(&sim->main_rand, 2, 4665u) == 0) {
            rc = tr_npc_add_buff(sim, n, 24, 180, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 3823:
        if (tr_rng_next_max(&sim->main_rand, 4, 4669u) == 0) {
            rc = tr_npc_add_buff(sim, n, 323, 300, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 5382:
        if (tr_rng_next_max(&sim->main_rand, 3, 4673u) == 0) {
            rc = tr_npc_add_buff(sim, n, 323, 300, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 122:
        if (tr_rng_next_max(&sim->main_rand, 10, 4677u) == 0) {
            rc = tr_npc_add_buff(sim, n, 24, 180, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 190:
        if (tr_rng_next_max(&sim->main_rand, 4, 4681u) == 0) {
            rc = tr_npc_add_buff(sim, n, 20, 420, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 217:
        if (tr_rng_next_max(&sim->main_rand, 5, 4685u) == 0) {
            rc = tr_npc_add_buff(sim, n, 24, 180, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 1123:
        if (tr_rng_next_max(&sim->main_rand, 10, 4689u) != 0) {
            rc = tr_npc_add_buff(sim, n, 31, 120, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    default:
        break;
    }
    return TR_TICK_OK;
}

int tr_player_melee_on_hit(tr_tick_sim_t *sim, tr_tick_player_t *p, float x,
                           float y, tr_tick_npc_t *npc)
{
    int flag;
    int rc;
    int32_t i;
    int32_t slot;

    /* Player.OnHit Player.cs 4905 / OnHit_Inner Player.cs 4914-5005. Star
     * Cloak lives in Hurt (Player.cs 31822), not OnHit; it is not reached
     * here. */
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    flag = 0;
    if (npc->type == 488 || npc->spawned_from_statue)
        flag = 1;
    if (p->titanium_storm_cooldown > 0)
        flag = 1;
    /* Main.BigBossProgressBar.TryTracking is presentation. */
    if (p->on_hit_titanium_storm && !flag) {
        p->titanium_storm_cooldown = 10;
        rc = tr_player_add_buff(sim, p, 306, 600, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->owned_projectile_counts[908] < 7) {
            tr_tick_vec2_t c;

            p->owned_projectile_counts[908]++;
            c = player_center(p);
            rc = spawn_proj(sim, c.x, c.y, 0.0f, 0.0f, 908, 50, 15.0f,
                            p->who_am_i, 0.0f, 0.0f, &slot, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->on_hit_dodge && p->shadow_dodge_timer == 0) {
        rc = tr_player_add_buff(sim, p, 59, 1800, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->on_hit_regen) {
        rc = tr_player_add_buff(sim, p, 58, 300, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->stardust_minion) {
        for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
            tr_tick_projectile_t *pr;
            tr_tick_vec2_t vector;
            float len;

            pr = &sim->projectiles[i];
            if (!pr->active)
                continue;
            if (pr->owner != p->who_am_i)
                continue;
            if (pr->type != 613)
                continue;
            if (pr->local_ai[1] > 0.0f)
                continue;
            if (tr_rng_next_max(&sim->main_rand, 2, 4941u) != 0)
                continue;
            vector = vec2_sub(vec2(x, y),
                              vec2(pr->position.x + (float)(pr->width / 2),
                                   pr->position.y + (float)(pr->height / 2)));
            len = vec2_length(vector);
            if (len > 0.0f) {
                /* FNA Vector2.Normalize multiplies by 1 / Length. */
                vector.x *= 1.0f / len;
                vector.y *= 1.0f / len;
            }
            vector = vec2_scale(vector, 20.0f);
            rc = spawn_proj(sim,
                            pr->position.x + (float)(pr->width / 2),
                            pr->position.y + (float)(pr->height / 2),
                            vector.x, vector.y, 614, pr->damage / 3, 0.0f,
                            pr->owner, 0.0f, (float)npc->who_am_i, &slot, NULL);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                /* Projectile.InheritSource(projectile) is an EntitySource_Parent:
                 * ApplyStatsFromSource stacks the parent's crit / armor pen
                 * (Projectile.TML.cs 145-159). */
                int32_t pk = (int32_t)(pr - sim->projectiles);

                sim->projectiles[slot].crit += pr->crit;
                sim->projectiles[slot].armor_penetration += pr->armor_penetration;
                sim->proj_original_crit[slot] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[slot] += sim->proj_original_armor_pen[pk];
            }
            pr->local_ai[1] = (float)(30
                + tr_rng_next_max(&sim->main_rand, 4, 4948u) * 10);
        }
    }
    if (p->on_hit_petal && p->petal_timer == 0) {
        int32_t num;
        float num2;
        float y2;
        float num3;
        float num4;
        float num5;
        int32_t rx;
        int32_t ry;

        p->petal_timer = 20;
        num = p->direction;
        num2 = sim->world.screen_position.x;
        if (num < 0)
            num2 += (float)sim->world.screen_width;
        y2 = sim->world.screen_position.y;
        y2 += (float)tr_rng_next_max(&sim->main_rand, sim->world.screen_height,
                                     4962u);
        num3 = x - num2;
        num4 = y - y2;
        rx = tr_rng_next_range(&sim->main_rand, -50, 51, 4966u);
        ry = tr_rng_next_range(&sim->main_rand, -50, 51, 4967u);
        num3 += (float)rx * 0.1f;
        num4 += (float)ry * 0.1f;
        num5 = sqrtf(num3 * num3 + num4 * num4);
        num5 = 24.0f / num5;
        num3 *= num5;
        num4 *= num5;
        rc = spawn_proj(sim, num2, y2, num3, num4, 221, 36, 0.0f, p->who_am_i,
                        0.0f, 0.0f, &slot, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!p->crystal_leaf || p->petal_timer != 0)
        return TR_TICK_OK;
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        tr_tick_projectile_t *pr;
        float num6;
        tr_tick_vec2_t vector3;
        float num7;
        float num8;
        float num9;
        int32_t num10;
        float num11;
        int happens;
        float itime;
        tr_tick_vec2_t cvel;
        tr_tick_vec2_t pcenter;

        pr = &sim->projectiles[i];
        if (pr->owner != p->who_am_i || pr->type != 226)
            continue;
        p->petal_timer = 50;
        num6 = 12.0f;
        vector3 = vec2(pr->position.x + (float)p->width * 0.5f,
                       pr->position.y + (float)p->height * 0.5f);
        num7 = x - vector3.x;
        num8 = y - vector3.y;
        num9 = sqrtf(num7 * num7 + num8 * num8);
        num10 = 180;
        num11 = num6 * (float)num10;
        if (num9 >= num11)
            continue;
        num9 = num6 / num9;
        num7 *= num9;
        num8 *= num9;
        pcenter = vec2(pr->position.x + (float)(pr->width / 2),
                       pr->position.y + (float)(pr->height / 2));
        rc = chase_results(pcenter, num6 * (float)num10, npc_center(npc),
                           npc->velocity, &happens, &itime, &cvel);
        if (rc != TR_TICK_OK)
            return rc;
        if (happens && itime <= 180.0f) {
            tr_tick_vec2_t vector4;

            vector4 = vec2_scale(cvel, 1.0f / (float)num10);
            num7 = vector4.x;
            num8 = vector4.y;
        }
        rc = spawn_proj(sim, pcenter.x - 4.0f, pcenter.y, num7, num8, 227,
                        sim->world.player_crystal_leaf_damage,
                        (float)sim->world.player_crystal_leaf_kb, p->who_am_i,
                        0.0f, 0.0f, &slot, NULL);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    }
    return TR_TICK_OK;
}

/* Projectile.StatusNPC enchant prefix. Both javelins spawn melee = true
 * (Projectile.cs 8606-8615 for 971, 8692-8703 for 975) with noEnchantments
 * still at its default, so the (melee || whip) && owner.meleeEnchant > 0 &&
 * !noEnchantments gate reduces to the owner's meleeEnchant. */
static int status_npc_enchant_prefix(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     tr_tick_npc_t *n)
{
    int32_t roll;
    int rc;

    /* Projectile.cs 9429-9457. */
    if (p->melee_enchant == 1) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 10, 9433u);
        rc = tr_npc_add_buff(sim, n, 70, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 2) {
        roll = tr_rng_next_range(&sim->main_rand, 3, 7, 9436u);
        rc = tr_npc_add_buff(sim, n, 39, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 3) {
        roll = tr_rng_next_range(&sim->main_rand, 3, 7, 9439u);
        rc = tr_npc_add_buff(sim, n, 24, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 5) {
        roll = tr_rng_next_range(&sim->main_rand, 10, 20, 9442u);
        rc = tr_npc_add_buff(sim, n, 69, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 6) {
        roll = tr_rng_next_range(&sim->main_rand, 1, 4, 9445u);
        rc = tr_npc_add_buff(sim, n, 31, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 8) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 10, 9448u);
        rc = tr_npc_add_buff(sim, n, 20, 60 * roll, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->melee_enchant == 4) {
        rc = tr_npc_add_buff(sim, n, 72, 120, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* meleeEnchant 7 has no StatusNPC arm (Projectile.cs 9430-9457). */
    return TR_TICK_OK;
}

static int tentacle_try_spike(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it, tr_tick_npc_t *n,
                              int32_t damage, float knock_back)
{
    tr_tick_vec2_t v;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t mc;
    tr_tick_vec2_t nc;
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;

    /* TentacleSpike_TrySpiking Player.cs 36756. */
    (void)it;
    if (!p->spawn_tentacle_spikes)
        return TR_TICK_OK;
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    if (!npc_can_be_chased(n))
        return TR_TICK_OK;
    mc = player_mounted_center(p);
    nc = npc_center(n);
    v = vec2_safe_normalize(vec2_sub(nc, mc), vec2(0.0f, 0.0f));
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    vector = vec2_add(closest_point_in_rect(nx, ny, n->width, n->height, mc), v);
    vector2 = vec2_scale(vec2_sub(nc, vector), 0.8f);
    rc = spawn_proj(sim, vector.x, vector.y, vector2.x, vector2.y, 971,
                    damage, knock_back, p->who_am_i, 1.0f, (float)n->who_am_i,
                    &slot, it);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.StatusNPC Player.cs 36764 / 9519. */
    rc = status_npc_enchant_prefix(sim, p, n);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_add_buff(sim, n, 337, 540, 0);
    if (rc != TR_TICK_OK)
        return rc;
    rc = kill_oldest_javelin(sim, slot, 971, n->who_am_i);
    if (rc != TR_TICK_OK)
        return rc;
    p->spawn_tentacle_spikes = 0;
    return TR_TICK_OK;
}

static int blood_try_butcher(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             const tr_tick_item_t *it, tr_tick_npc_t *n,
                             int32_t damage, float knock_back)
{
    tr_tick_vec2_t v;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t mc;
    tr_tick_vec2_t nc;
    double nd;
    int32_t nx;
    int32_t ny;
    int32_t slot;
    int rc;

    /* BloodButcherer_TryButchering Player.cs 36770. */
    (void)it;
    if (!p->spawn_blood_butcherer)
        return TR_TICK_OK;
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    if (!npc_can_be_chased(n))
        return TR_TICK_OK;
    mc = player_mounted_center(p);
    nc = npc_center(n);
    v = vec2_safe_normalize(vec2_sub(nc, mc), vec2(0.0f, 0.0f));
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    vector = vec2_add(closest_point_in_rect(nx, ny, n->width, n->height, mc), v);
    spinning = vec2_scale(vec2_sub(nc, vector), 0.8f);
    nd = tr_rng_next_double(&sim->main_rand, 755u);
    /* NextFloatDirection * PI * 0.25f is float, then RotatedBy(double).
     * Utils.cs 755 / Player.cs 36777. */
    {
        float dir;
        float ang;

        dir = (float)nd * 2.0f - 1.0f;
        ang = dir * pi_f() * 0.25f;
        spinning = vec2_rotated_by(spinning, (double)ang);
    }
    rc = spawn_proj(sim, vector.x, vector.y, spinning.x, spinning.y, 975,
                    damage, knock_back, p->who_am_i, 1.0f, (float)n->who_am_i,
                    &slot, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = status_npc_enchant_prefix(sim, p, n);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.StatusNPC type 975 Player.cs 9522. */
    rc = tr_npc_add_buff(sim, n, 344, 540, 0);
    if (rc != TR_TICK_OK)
        return rc;
    rc = kill_oldest_javelin(sim, slot, 975, n->who_am_i);
    if (rc != TR_TICK_OK)
        return rc;
    p->spawn_blood_butcherer = 0;
    return TR_TICK_OK;
}

static int volcano_try_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             const tr_tick_item_t *it, tr_tick_npc_t *n,
                             int32_t damage, float knock_back)
{
    tr_tick_vec2_t c;
    int32_t slot;
    int rc;

    /* Volcano_TrySpawningVolcano Player.cs 36746. */
    (void)it;
    if (!p->spawn_volcano_explosion)
        return TR_TICK_OK;
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    if (!npc_hittable_on_hit(n))
        return TR_TICK_OK;
    c = npc_center(n);
    rc = spawn_proj(sim, c.x, c.y, 0.0f, -1.0f * p->grav_dir, 978, damage,
                    knock_back, p->who_am_i, 0.0f, 2.0f, &slot, it);
    if (rc != TR_TICK_OK)
        return rc;
    p->spawn_volcano_explosion = 0;
    return TR_TICK_OK;
}

static int batbat_try_leech(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_npc_t *n)
{
    int rc;

    /* BatBat_TryLifeLeeching Player.cs 36785. */
    if (!p->batbat_can_heal)
        return TR_TICK_OK;
    if (p->stat_life >= p->stat_life_max2)
        return TR_TICK_OK;
    if (!npc_hittable_on_hit(n))
        return TR_TICK_OK;
    p->batbat_can_heal = 0;
    p->stat_life += 1;
    if (sim->world.my_player == p->who_am_i) {
        rc = heal_effect_rng(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->stat_life > p->stat_life_max2)
        p->stat_life = p->stat_life_max2;
    return TR_TICK_OK;
}

int tr_player_melee_apply_npc_on_hit_effects(tr_tick_sim_t *sim,
                                             tr_tick_player_t *p,
                                             const tr_tick_item_t *it,
                                             int32_t rx, int32_t ry, int32_t rw,
                                             int32_t rh, int32_t damage,
                                             float knock_back, int32_t npc_index,
                                             int32_t dmg_randomized,
                                             int32_t dmg_done)
{
    tr_tick_npc_t *n;
    int flag;
    int rc;
    int32_t slot;

    /* ApplyNPCOnHitEffects Player.cs 37031. Magma/Frost/Flask fire are
     * StatusToNPC; Spectre lifesteal is the projectile Damage path. */
    if (npc_index < 0 || npc_index >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "ApplyNPCOnHitEffects npc index Player.cs:37031");
    n = &sim->npcs[npc_index];
    flag = n->immortal ? 0 : 1;
    if (it->type == 3211) {
        tr_tick_vec2_t vector;
        tr_tick_vec2_t vector2;
        float len;
        int32_t dmg;
        int32_t vx;
        int32_t vy;
        int32_t px;
        int32_t py;

        /* C argument order is undefined; evaluate X then Y. Player.cs 37034. */
        vx = p->direction * 100
            + tr_rng_next_range(&sim->main_rand, -25, 26, 37034u);
        vy = tr_rng_next_range(&sim->main_rand, -75, 76, 37034u);
        vector = vec2((float)vx, (float)vy);
        len = vec2_length(vector);
        if (len != 0.0f)
            vector = vec2_normalize(vector);
        vector = vec2_scale(vector,
                            (float)tr_rng_next_range(&sim->main_rand, 30, 41, 37036u)
                            * 0.1f);
        px = rx + tr_rng_next_max(&sim->main_rand, rw, 37037u);
        py = ry + tr_rng_next_max(&sim->main_rand, rh, 37037u);
        vector2 = vec2((float)px, (float)py);
        {
            tr_tick_vec2_t nc;

            nc = npc_center(n);
            vector2 = vec2_scale(vec2_add(vector2, vec2_scale(nc, 2.0f)),
                                 1.0f / 3.0f);
        }
        dmg = tr_f64_to_i32((double)damage * 0.5);
        rc = spawn_proj(sim, vector2.x, vector2.y, vector.x, vector.y, 524, dmg,
                        knock_back * 0.7f, p->who_am_i, 0.0f, 0.0f, &slot, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->beetle_offense && flag) {
        p->beetle_counter += (float)dmg_done;
        p->beetle_countdown = 0;
    }
    if (p->melee_enchant == 7) {
        tr_tick_vec2_t c;

        c = npc_center(n);
        rc = spawn_proj(sim, c.x, c.y, n->velocity.x, n->velocity.y, 289, 0,
                        0.0f, p->who_am_i, 0.0f, 0.0f, &slot, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 3106)
        p->stealth = 1.0f;
    if (it->type == 5094) {
        rc = tentacle_try_spike(sim, p, it, n, damage, knock_back);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 795) {
        rc = blood_try_butcher(sim, p, it, n, damage, knock_back);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 121) {
        rc = volcano_try_spawn(sim, p, it, n,
                               tr_f32_to_i32((float)damage * 0.75f), knock_back);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 5097) {
        rc = batbat_try_leech(sim, p, n);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 1123 && flag) {
        int32_t num;
        int32_t i;
        int32_t bt;
        int32_t bd;

        num = tr_rng_next_range(&sim->main_rand, 1, 4, 37069u);
        if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 3, 37070u) == 0)
            num++;
        for (i = 0; i < num; i++) {
            float num2;
            float num3;

            num2 = (float)(p->direction * 2)
                + (float)tr_rng_next_range(&sim->main_rand, -35, 36, 37074u) * 0.02f;
            num3 = (float)tr_rng_next_range(&sim->main_rand, -35, 36, 37075u) * 0.02f;
            num2 *= 0.2f;
            num3 *= 0.2f;
            rc = bee_type(sim, p, &bt);
            if (rc != TR_TICK_OK)
                return rc;
            rc = bee_damage(sim, p, dmg_randomized / 3, &bd);
            if (rc != TR_TICK_OK)
                return rc;
            rc = spawn_proj(sim, (float)(rx + rw / 2), (float)(ry + rh / 2),
                            num2, num3, bt, bd, bee_kb(p, 0.0f), p->who_am_i,
                            0.0f, 0.0f, &slot, it);
            if (rc != TR_TICK_OK)
                return rc;
            /* Projectile.melee is a TML DamageType write; unbound. */
        }
    }
    if (it->type == 155 && flag && p->spawn_muramasa_cut) {
        int32_t num5;
        int32_t j;
        int32_t nx;
        int32_t ny;
        int32_t hx;
        int32_t hy;
        int32_t hw;
        int32_t hh;

        p->spawn_muramasa_cut = 0;
        num5 = tr_rng_next_range(&sim->main_rand, 1, 4, 37085u);
        num5 = 1;
        nx = tr_f32_to_i32(n->position.x);
        ny = tr_f32_to_i32(n->position.y);
        hx = nx - 30;
        hy = ny - 16 - 8;
        hw = n->width + 60;
        hh = n->height + 32;
        for (j = 0; j < num5; j++) {
            double nd0;
            double nd1;
            tr_tick_vec2_t vector3;
            tr_tick_vec2_t vector4;
            tr_tick_vec2_t spinning;
            double ndf;
            float num6;
            int32_t num7;
            int32_t num8;
            int32_t num9;
            int32_t num10;
            int32_t k;

            nd0 = tr_rng_next_double(&sim->main_rand, 761u);
            nd1 = tr_rng_next_double(&sim->main_rand, 761u);
            vector3 = vec2((float)hx + (float)nd0 * (float)hw,
                           (float)hy + (float)nd1 * (float)hh);
            vector4 = vec2((float)hx + (float)hw * 0.5f,
                           (float)hy + (float)hh * 0.5f);
            spinning = vec2_safe_normalize(vec2_sub(vector4, vector3),
                                           vec2((float)p->direction, p->grav_dir));
            spinning = vec2_scale(spinning, 8.0f);
            (void)tr_rng_next_double(&sim->main_rand, 37095u);
            /* Left-to-right: Next(2) then NextFloat. Player.cs 37096. */
            num6 = (float)(tr_rng_next_max(&sim->main_rand, 2, 37096u) * 2 - 1);
            ndf = tr_rng_next_double(&sim->main_rand, 37096u);
            num6 *= (pi_f() / 5.0f + pi_f() * 4.0f / 5.0f * (float)ndf);
            num6 *= 0.5f;
            spinning = vec2_rotated_by(spinning, 0.7853981852531433);
            num7 = 3;
            num8 = 10 * num7;
            num9 = 5;
            num10 = num9 * num7;
            vector3 = vector4;
            for (k = 0; k < num10; k++) {
                vector3 = vec2_sub(vector3, spinning);
                spinning = vec2_rotated_by(spinning,
                                           (double)((0.0f - num6) / (float)num8));
            }
            vector3 = vec2_add(vector3, vec2_scale(n->velocity, (float)num9));
            rc = spawn_proj(sim, vector3.x, vector3.y, spinning.x, spinning.y,
                            977, tr_f32_to_i32((float)dmg_randomized * 0.5f),
                            0.0f, p->who_am_i, num6, 0.0f, &slot, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (n->value > 0.0f && p->has_lucky_coin
        && tr_rng_next_max(&sim->main_rand, 5, 37114u) == 0) {
        int32_t type;
        int32_t num11;
        int32_t nx;
        int32_t ny;

        type = 71;
        if (tr_rng_next_max(&sim->main_rand, 10, 37116u) == 0)
            type = 72;
        if (tr_rng_next_max(&sim->main_rand, 100, 37119u) == 0)
            type = 73;
        nx = tr_f32_to_i32(n->position.x);
        ny = tr_f32_to_i32(n->position.y);
        rc = tr_item_new_item(sim, nx, ny, n->width, n->height, type, 1, 0,
                              &num11);
        if (rc != TR_TICK_OK)
            return rc;
        if (num11 >= 0 && num11 < TR_TICK_SIM_ITEM_CAP) {
            tr_tick_item_t *itw;

            itw = &sim->items[num11];
            itw->stack = tr_rng_next_range(&sim->main_rand, 1, 11, 37123u);
            itw->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -20, 1,
                                                       37124u)
                * 0.2f;
            itw->velocity.x = (float)tr_rng_next_range(&sim->main_rand, 10, 31,
                                                       37125u)
                * 0.2f * (float)p->direction;
            itw->time_left_in_which_the_item_cannot_be_taken_by_enemies = 60;
        }
    }
    (void)damage;
    return TR_TICK_OK;
}

int tr_player_melee_npc_to_banner(tr_tick_sim_t *sim, const tr_tick_npc_t *n,
                                  int32_t *banner_out)
{
    int32_t banner;

    /* Item.NPCtoBanner(NPC.BannerID) Item.cs 1897 / NPC.cs 1895. */
    (void)sim;
    if (n->net_id >= -10)
        banner = n->net_id;
    else
        banner = n->type;
    *banner_out = tr_item_npc_to_banner(banner);
    return TR_TICK_OK;
}

int tr_player_melee_add_dps(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_npc_t *n, int32_t dmg_done)
{
    int hide;

    /* Player.cs 37008 / addDPS 44598. DateTime.Now is calendar_date. */
    (void)sim;
    if (!p->acc_dream_catcher)
        return TR_TICK_OK;
    hide = 0;
    if (n->type >= 0)
        hide = tr_npc_defaults_HideStrikeDamage(n->type);
    if (hide)
        return TR_TICK_OK;
    if (p->dps_started) {
        p->dps_last_hit.ticks = k_calendar_ticks;
        p->dps_last_hit.kind = TR_DATETIME_KIND_LOCAL;
        p->dps_damage += dmg_done;
        p->dps_end.ticks = k_calendar_ticks;
        p->dps_end.kind = TR_DATETIME_KIND_LOCAL;
    } else {
        p->dps_started = 1;
        p->dps_start.ticks = k_calendar_ticks;
        p->dps_start.kind = TR_DATETIME_KIND_LOCAL;
        p->dps_end.ticks = k_calendar_ticks;
        p->dps_end.kind = TR_DATETIME_KIND_LOCAL;
        p->dps_last_hit.ticks = k_calendar_ticks;
        p->dps_last_hit.kind = TR_DATETIME_KIND_LOCAL;
        p->dps_damage = dmg_done;
    }
    return TR_TICK_OK;
}

void tr_player_melee_hit_sim_reset(void)
{
    /* Per-load state (tr_player_sim_reset). */
    s_dust_cur = 6000;
}
