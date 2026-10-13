/* NPC buff block inside UpdateNPC.
 * Oracle: NPC.cs AddBuff 73387, DelBuff 73461, BuffApplyVFX 74322,
 * BuffApplyDOTs 74680, BuffClearExpiredBuffs 74967, BuffSetFlags 75016,
 * BuffFlagsReset 75119. Dedicated-server netMode 0.
 *
 * Lane npc-buff-residues owns the remaining AddBuff/DelBuff/DOT/VFX arms
 * a fixture can reach: on-screen Dust.NewDust, realLife DOT routing,
 * javelined / tentacleSpiked / bloodButchered / celled / dryadBane /
 * soulDrain DOTs, and the per-buff VFX RNG including shimmer. Invalid
 * AddBuff/DelBuff indexes and netMode 2 NetMessage stays fail-closed.
 *
 * Overlap: Dust.NewDust follows dash.c / Dust.cs 144-273. CombatText
 * RNG follows projectile ai_style_052.c (schema-skipped). InstantKill
 * StrikeNPC lives in combat.c. Gore.NewGore type 331 follows combat.c.
 */

#include "terraria/world/dust_update.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/item/item.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum {
    TR_NPC_MAX_BUFFS = 20,
    TR_NPC_BUFF_ID_COUNT = 355
};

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

enum {
    TR_NPC_BUFF_DUST_DUMMY = 6000,
    TR_NPC_BUFF_GORE_DUMMY = 600
};

static int collections_sec(void)
{
    return TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
}

static tr_ck_value_t *collections_array(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_value_t *arr;
    int sec;

    if (!sim->ck || !name)
        return NULL;
    sec = collections_sec();
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    arr = ck_named(&sim->ck->bin_section[sec], name);
    if (!arr)
        return NULL;
    if (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        return NULL;
    return arr;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_offscreen(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    /* Dust.NewDust Dust.cs 144-165. Screen cull before any NewDust RNG. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
}

static tr_ck_value_t *dust_slot(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_value_t *dusts;

    dusts = collections_array(sim, "Main.dust");
    if (!dusts || !dusts->u.seq.items)
        return NULL;
    if (index < 0 || index >= dusts->n)
        return NULL;
    return &dusts->u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_slot_at(tr_tick_sim_t *sim, int32_t index, tr_ck_value_t **out)
{
    *out = dust_slot(sim, index);
    return TR_TICK_OK;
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

static void dust_mul_velocity(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= scale;
        f->u.vec2.y *= scale;
    }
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

static void dust_mul_velocity_x(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2)
        f->u.vec2.x *= scale;
}

static void dust_add_velocity(tr_ck_value_t *slot, float dx, float dy)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x += dx;
        f->u.vec2.y += dy;
    }
}

static void dust_add_i32(tr_ck_value_t *slot, const char *name, int32_t dv)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 += dv;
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

static void dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                           uint8_t a)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "color");
    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static void dust_set_rect(tr_ck_value_t *slot, const char *name, int32_t x,
                          int32_t y, int32_t w, int32_t h)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, name);
    if (f && f->kind == TR_CK_KIND_RECT) {
        f->u.rect.x = x;
        f->u.rect.y = y;
        f->u.rect.w = w;
        f->u.rect.h = h;
    }
}

static void dust_set_pos(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "position");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void dust_set_vel(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;

    if (!slot)
        return;
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static int dust_type_fire_like(int32_t type)
{
    /* Dust.cs 236. */
    return type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          float px, float py, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                          uint8_t ca, float scale)
{
    /* Dust.NewDust Dust.cs 197-272. */
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;
    tr_ck_value_t *vel;
    tr_ck_value_t *scf;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    dust_set_f32(dust, "fadeIn", 0.0f);
    dust_set_bool(dust, "active", 1);
    dust_set_i32(dust, "type", type);
    dust_set_bool(dust, "noGravity", 0);
    dust_set_color(dust, cr, cg, cb, ca);
    dust_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, 212u);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, 213u);
    dust_set_pos(dust, px + (float)fx + 4.0f, py + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 214u) * 0.1f + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 215u) * 0.1f + speed_y;
    dust_set_vel(dust, vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, 217u);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    dust_set_rect(dust, "frame", fx, fy, 8, 8);
    dust_set_bool(dust, "noLightEmittence", 0);
    dust_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 231u) * 0.01f;
    sc *= scale;
    dust_set_f32(dust, "scale", sc);
    dust_set_bool(dust, "noLight", 0);
    dust_set_bool(dust, "firstFrame", 1);
    dust_set_i32(dust, "dustIndex", index);
    vel = ck_obj_field(dust, "velocity");
    if (dust_type_fire_like(type)) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, 237u) * 0.1f;
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y = vy;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 127 || type == 187) {
        scf = ck_obj_field(dust, "scale");
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        dust_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41 && vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = 0.0f;
        vel->u.vec2.y = 0.0f;
    }
    if (type == 80)
        dust_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust type %d WetCollision Dust.cs 265",
                                (int)type);
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        /* Dust.NewDustDirect Dust.cs 125-126. */
        if (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y) {
            vel->u.vec2.x = 0.0f;
            vel->u.vec2.y = 0.0f;
        }
    }
    /* The tree pool is still the live copy; mirror the filled slot into
     * sim->dust[] for the typed readers and the store write-back. */
    return tr_world_dust_typed_sync_slot(sim, index);
}

static int dust_new(tr_tick_sim_t *sim, float px, float py, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                    float scale, int32_t *out_index)
{
    /* Dust.NewDust Dust.cs 144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_index)
        *out_index = TR_NPC_BUFF_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (dust_offscreen(sim, px, py))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_NPC_BUFF_DUST_DUMMY; i++) {
        dust = dust_slot(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, 174u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, 178u) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, 182u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, 186u) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, 190u) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_slot(sim, dust, i, px, py, width, height, type, speed_x,
                            speed_y, alpha, cr, cg, cb, ca, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_index)
            *out_index = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int vfx_new_dust(tr_tick_sim_t *sim, float px, float py, int32_t width,
                        int32_t height, int32_t type, float speed_x, float speed_y,
                        int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                        uint8_t ca, float scale, tr_ck_value_t **slot)
{
    int32_t idx = TR_NPC_BUFF_DUST_DUMMY;
    int rc;

    rc = dust_new(sim, px, py, width, height, type, speed_x, speed_y, alpha,
                  cr, cg, cb, ca, scale, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_slot_at(sim, idx, slot);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void next_vector2_unit(tr_tick_sim_t *sim, uint32_t site,
                              float *out_x, float *out_y)
{
    /* Utils.NextVector2Unit. Utils.cs 762. rotationRange = (float)Math.PI * 2f. */
    float angle = ((float)3.14159265358979323846 * 2.0f) * rng_next_float(sim, site);

    *out_x = (float)cos((double)angle);
    *out_y = (float)sin((double)angle);
}

static void next_vector2_circular(tr_tick_sim_t *sim, float half_w, float half_h,
                                  uint32_t site, float *out_x, float *out_y)
{
    /* Utils.NextVector2Circular. Utils.cs 763. */
    float ux;
    float uy;
    float mag;

    next_vector2_unit(sim, site, &ux, &uy);
    mag = rng_next_float(sim, site);
    *out_x = ux * half_w * mag;
    *out_y = uy * half_h * mag;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 189-193. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));

    *out_x = x * inv;
    *out_y = y * inv;
}

static void ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f)
        return;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else if (f->kind == TR_CK_KIND_I8)
        f->i8v = (int8_t)v;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_index)
{
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    int32_t tx;
    int32_t ty;
    float orig_vx;
    float orig_vy;

    /* Gore.NewGore Gore.cs 1092-1260. Type 331 (love struck). ChildSafety.Disabled
     * defaults true. SpecialAI[331] is 0. */
    if (out_index)
        *out_index = TR_NPC_BUFF_GORE_DUMMY;
    if (tr_tick_cosmetic_server(sim) || sim->world.game_paused
        || sim->world.world_gen_gen)
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    if (type != 331)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Gore.NewGore type=%d Gore.cs 1153",
                                (int)type);
    arr = collections_array(sim, "Main.gore");
    if (!arr || !arr->u.seq.items)
        return TR_TICK_OK;
    num = TR_NPC_BUFF_GORE_DUMMY;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active = ck_obj_field(&arr->u.seq.items[i], "active");

        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_index)
        *out_index = num;
    if (num == TR_NPC_BUFF_GORE_DUMMY)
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
    orig_vx = vx;
    orig_vy = vy;
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    (void)orig_vx;
    (void)orig_vy;
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (sim->world.gore_gore_time == 0) {
        ck_set_bool(obj, "sticky", 0);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    ck_set_i32(obj, "realType", 0);
    ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
    tx = (int32_t)(x / 16.0f);
    ty = (int32_t)(y / 16.0f);
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
        || ty >= sim->world.max_tiles_y)
        ck_set_bool(obj, "active", 0);
    return TR_TICK_OK;
}

static int spawn_black_lightning_small(tr_tick_sim_t *sim)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_BlackLightningSmall ParticleOrchestrator.cs
     * 1263-1266. NextFloat and Next(1,3) run, then Main.instance.LoadProjectile
     * 916 NREs on the dedicated-server oracle (ParticleOrchestrator.cs 1269)
     * so the per-particle loop never draws. */
    (void)(rng_next_float(sim, 1265u) * ((float)3.14159265358979323846 * 2.0f));
    (void)tr_rng_next_range(&sim->main_rand, 1, 3, 1266u);
    return TR_TICK_OK;
}

static int vfx_scythe_particles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    float mx;
    float my;
    int32_t hx;
    int32_t hy;

    /* NPC.cs 74328-74332. Argument RNG for ParticleOrchestraSettings then
     * Spawn_BlackLightningSmall. */
    next_vector2_circular(sim, 1.0f, 1.0f, 74330u, &mx, &my);
    (void)mx;
    (void)my;
    hx = tr_f32_to_i32(npc->position.x);
    hy = tr_f32_to_i32(npc->position.y);
    (void)((float)hx + rng_next_float(sim, 74331u) * (float)npc->width);
    (void)((float)hy + rng_next_float(sim, 74331u) * (float)npc->height);
    return spawn_black_lightning_small(sim);
}

static void vfx_unoffset(tr_tick_npc_t *npc)
{
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
}

static int32_t count_stick_projs(tr_tick_sim_t *sim, int32_t proj_type,
                                 int32_t who)
{
    int32_t n = 0;
    int32_t i;
    int32_t nproj;

    nproj = sim->projectile_count;
    if (nproj > TR_TICK_SIM_PROJECTILE_CAP)
        nproj = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < 1000 && i < nproj; i++) {
        const tr_tick_projectile_t *proj = &sim->projectiles[i];

        if (proj->active && proj->type == proj_type && proj->ai[0] == 1.0f
            && proj->ai[1] == (float)who)
            n++;
    }
    return n;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs 2661-2673. */
    return tr_npc_expert_mode(sim);
}

static int combat_text_dot_rng(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42-98. netMode 2 returns 100 with no
     * RNG. netMode 0 runs the two Next draws; combatText is schema-skipped. */
    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    xmin = -tr_f64_to_i32((double)npc->width * 0.5);
    xmax = tr_f64_to_i32((double)npc->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)npc->height * 0.5);
    ymax = tr_f64_to_i32((double)npc->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static int strike_dot_kill(tr_tick_sim_t *sim, int32_t slot)
{
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;

    /* StrikeNPCNoInteraction(9999, 0f, 0) InstantKill. NPC.cs 65569 / 74936. */
    memset(&hit, 0, sizeof(hit));
    hit.instant_kill = 1;
    return tr_npc_strike_npc_hit(sim, slot, &hit, 0, 1, &dealt);
}

static int dot_apply_loss(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t amount)
{
    int32_t idx;
    tr_tick_npc_t *hurt;
    int rc;

    /* Shared regen-loss body. NPC.cs 74922-74939 / 74946-74963. */
    idx = npc->who_am_i;
    if (npc->real_life >= 0)
        idx = npc->real_life;
    if (idx < 0 || idx >= TR_TICK_SIM_NPC_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC DOT realLife %d NPC.cs 74947",
                                (int)idx);
    }
    hurt = &sim->npcs[idx];
    if (!hurt->immortal)
        hurt->life -= amount;
    rc = combat_text_dot_rng(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    if (hurt->life > 0 || hurt->immortal)
        return TR_TICK_OK;
    hurt->life = 1;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = strike_dot_kill(sim, idx);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DOT NetMessage 28 NPC.cs 74938");
    }
    return TR_TICK_OK;
}

static int buff_id_ok(int32_t type)
{
    return type >= 0 && type < TR_NPC_BUFF_ID_COUNT;
}

int tr_npc_del_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t buff_index)
{
    int32_t i;
    int32_t j;

    /* NPC.DelBuff NPC.cs 73461-73478. */
    if (!npc)
        return TR_TICK_ERR_ARG;
    if (buff_index < 0 || buff_index >= TR_NPC_MAX_BUFFS)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DelBuff index %d NPC.cs 73461",
                                (int)buff_index);
    npc->buff_time[buff_index] = 0;
    npc->buff_type[buff_index] = 0;
    for (i = 0; i < TR_NPC_MAX_BUFFS - 1; i++) {
        if (npc->buff_time[i] == 0 || npc->buff_type[i] == 0) {
            for (j = i + 1; j < TR_NPC_MAX_BUFFS; j++) {
                npc->buff_time[j - 1] = npc->buff_time[j];
                npc->buff_type[j - 1] = npc->buff_type[j];
                npc->buff_time[j] = 0;
                npc->buff_type[j] = 0;
            }
        }
    }
    if (sim && sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DelBuff NetMessage 54 NPC.cs 73476");
    }
    return TR_TICK_OK;
}

int tr_npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type,
                    int32_t time, int quiet)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t j;
    int32_t k;
    int rc;

    /* NPC.AddBuff NPC.cs 73387-73437. */
    if (!sim || !npc)
        return TR_TICK_ERR_ARG;
    if (!buff_id_ok(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AddBuff type %d NPC.cs 73387",
                                (int)type);
    }
    if (npc->buff_immune[type])
        return TR_TICK_OK;
    if (!quiet) {
        if (sim->world.net_mode == 1 || sim->world.net_mode == 2) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AddBuff NetMessage NPC.cs 73393");
        }
    }

    num = -1;
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] == type) {
            /* BuffLoader.ReApply is a no-op without ModBuff. NPC.cs 73402. */
            if (npc->buff_time[i] < time)
                npc->buff_time[i] = time;
            return TR_TICK_OK;
        }
    }

    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_NPC_MAX_BUFFS; j++) {
            if (!buff_id_ok(npc->buff_type[j])) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AddBuff buffType %d NPC.cs 73415",
                                        (int)npc->buff_type[j]);
            }
            if (!sim->world.debuff[npc->buff_type[j]]) {
                num2 = j;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (k = num2; k < TR_NPC_MAX_BUFFS; k++) {
            if (npc->buff_type[k] == 0) {
                num = k;
                break;
            }
        }
        if (num == -1) {
            rc = tr_npc_del_buff(sim, npc, num2);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    npc->buff_type[num] = type;
    npc->buff_time[num] = time;
    return TR_TICK_OK;
}

void tr_npc_buff_flags_reset(tr_tick_npc_t *npc)
{
    /* UpdateNPC_BuffFlagsReset NPC.cs 75119-75151. */
    npc->life_regen = 0;
    npc->soul_drain = 0;
    npc->poisoned = 0;
    npc->venom = 0;
    npc->shadow_flame = 0;
    npc->on_fire = 0;
    npc->midas = 0;
    npc->ichor = 0;
    npc->on_frost_burn = 0;
    npc->on_frost_burn2 = 0;
    npc->on_fire2 = 0;
    npc->on_fire3 = 0;
    npc->confused = 0;
    npc->love_struck = 0;
    npc->dryad_ward = 0;
    npc->stinky = 0;
    npc->dripping = 0;
    npc->dripping_slime = 0;
    npc->dripping_sparkle_slime = 0;
    npc->daybreak = 0;
    npc->javelined = 0;
    npc->tentacle_spiked = 0;
    npc->blood_butchered = 0;
    npc->celled = 0;
    npc->dryad_bane = 0;
    npc->betsys_curse = 0;
    npc->oiled = 0;
    npc->marked_by_scythe_whip = 0;
    npc->shimmering = 0;
    npc->life_regen_expected_loss_per_second = -1;
}

int tr_npc_buff_set_flags(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int lower_buff_time)
{
    int32_t i;
    int32_t type;
    int rc;

    /* UpdateNPC_BuffSetFlags NPC.cs 75016-75116. */
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] <= 0 || npc->buff_time[i] <= 0)
            continue;
        if (lower_buff_time)
            npc->buff_time[i]--;
        type = npc->buff_type[i];
        if (type == 20)
            npc->poisoned = 1;
        if (type == 70)
            npc->venom = 1;
        if (type == 24)
            npc->on_fire = 1;
        if (type == 72)
            npc->midas = 1;
        if (type == 69)
            npc->ichor = 1;
        if (type == 31)
            npc->confused = 1;
        if (type == 39)
            npc->on_fire2 = 1;
        if (type == 44)
            npc->on_frost_burn = 1;
        if (type == 103)
            npc->dripping = 1;
        if (type == 137)
            npc->dripping_slime = 1;
        if (type == 320)
            npc->dripping_sparkle_slime = 1;
        if (type == 119)
            npc->love_struck = 1;
        if (type == 120)
            npc->stinky = 1;
        if (type == 151)
            npc->soul_drain = 1;
        if (type == 153)
            npc->shadow_flame = 1;
        if (type == 165)
            npc->dryad_ward = 1;
        if (type == 169)
            npc->javelined = 1;
        if (type == 337)
            npc->tentacle_spiked = 1;
        if (type == 344)
            npc->blood_butchered = 1;
        if (type == 183)
            npc->celled = 1;
        if (type == 186)
            npc->dryad_bane = 1;
        if (type == 189)
            npc->daybreak = 1;
        if (type == 203)
            npc->betsys_curse = 1;
        if (type == 204)
            npc->oiled = 1;
        if (type == 310)
            npc->marked_by_scythe_whip = 1;
        if (type == 323)
            npc->on_fire3 = 1;
        if (type == 324)
            npc->on_frost_burn2 = 1;
        if (type == 353) {
            if (npc->buff_immune[353]) {
                rc = tr_npc_del_buff(sim, npc, i);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                npc->shimmering = 1;
            }
        }
        /* BuffLoader.Update is a no-op without ModBuff. NPC.cs 75115. */
    }
    return TR_TICK_OK;
}

int tr_npc_buff_clear_expired(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int rc;

    /* UpdateNPC_BuffClearExpiredBuffs NPC.cs 74967-74978. Named
     * BuffDecrementTimers in the lane brief: countdown lives in SetFlags. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    for (i = 0; i < TR_NPC_MAX_BUFFS; i++) {
        if (npc->buff_type[i] > 0 && npc->buff_time[i] <= 0) {
            rc = tr_npc_del_buff(sim, npc, i);
            if (rc != TR_TICK_OK)
                return rc;
            if (sim->world.net_mode == 2) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ClearExpired NetMessage 54 NPC.cs 74975");
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_buff_apply_dots(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t i;
    int32_t n;
    int32_t nproj;
    int32_t num11;
    float num12;
    int rc;

    /* UpdateNPC_BuffApplyDOTs NPC.cs 74680-74965. Lane npc-buff-dots. */
    if (npc->dont_take_damage)
        return TR_TICK_OK;

    num = npc->life_regen_expected_loss_per_second;
    if (npc->poisoned) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 12;
    }
    if (npc->on_fire) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 8;
    }
    if (npc->on_fire3) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 30;
        if (num < 5)
            num = 5;
    }
    if (npc->on_frost_burn) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 16;
        if (num < 2)
            num = 2;
    }
    if (npc->on_frost_burn2) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 50;
        if (num < 10)
            num = 10;
    }
    if (npc->on_fire2) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 48;
        if (num < 10)
            num = 10;
    }
    if (npc->venom) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 60;
        if (num < 15)
            num = 15;
    }
    if (npc->shadow_flame) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 30;
        if (num < 5)
            num = 5;
    }
    if (npc->oiled && (npc->on_fire || npc->on_fire2 || npc->on_fire3
                       || npc->on_frost_burn || npc->on_frost_burn2
                       || npc->shadow_flame)) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 50;
        if (num < 10)
            num = 10;
    }
    if (npc->javelined) {
        /* NPC.cs 74763-74777. */
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = count_stick_projs(sim, 598, npc->who_am_i);
        npc->life_regen -= n * 2 * 3;
        if (num < n * 3 / 1)
            num = n * 3 / 1;
    }
    if (npc->tentacle_spiked) {
        /* NPC.cs 74779-74793. */
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = count_stick_projs(sim, 971, npc->who_am_i);
        npc->life_regen -= n * 2 * 3;
        if (num < n * 3 / 1)
            num = n * 3 / 1;
    }
    if (npc->blood_butchered) {
        /* NPC.cs 74795-74809. */
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = count_stick_projs(sim, 975, npc->who_am_i);
        npc->life_regen -= n * 2 * 4;
        if (num < n * 4 / 1)
            num = n * 4 / 1;
    }
    if (npc->daybreak) {
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = 0;
        nproj = sim->projectile_count;
        if (nproj > TR_TICK_SIM_PROJECTILE_CAP)
            nproj = TR_TICK_SIM_PROJECTILE_CAP;
        for (i = 0; i < 1000 && i < nproj; i++) {
            const tr_tick_projectile_t *proj = &sim->projectiles[i];

            if (proj->active && proj->type == 636 && proj->ai[0] == 1.0f
                && proj->ai[1] == (float)npc->who_am_i)
                n++;
        }
        if (n == 0)
            n = 1;
        npc->life_regen -= n * 2 * 100;
        if (num < n * 100 / 4)
            num = n * 100 / 4;
    }
    if (npc->celled) {
        /* NPC.cs 74830-74843. */
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        n = count_stick_projs(sim, 614, npc->who_am_i);
        npc->life_regen -= n * 2 * 20;
        if (num < n * 20)
            num = n * 20 / 2;
    }
    if (npc->dryad_bane) {
        /* NPC.cs 74845-74891. */
        num11 = 4;
        num12 = 1.0f;
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        if (sim->world.npc_downed_boss1)
            num12 += 0.1f;
        if (sim->world.npc_downed_boss2)
            num12 += 0.1f;
        if (sim->world.npc_downed_boss3)
            num12 += 0.1f;
        if (sim->world.npc_downed_queen_bee)
            num12 += 0.1f;
        if (sim->world.hard_mode)
            num12 += 0.4f;
        if (sim->world.npc_downed_mech_boss1)
            num12 += 0.15f;
        if (sim->world.npc_downed_mech_boss2)
            num12 += 0.15f;
        if (sim->world.npc_downed_mech_boss3)
            num12 += 0.15f;
        if (sim->world.npc_downed_plant_boss)
            num12 += 0.15f;
        if (sim->world.npc_downed_golem_boss)
            num12 += 0.15f;
        if (sim->world.npc_downed_ancient_cultist)
            num12 += 0.15f;
        if (expert_mode(sim)) /* NPC.cs 74884-74885. */
            num12 *= tr_npc_town_damage_multiplier(sim);
        num11 = tr_f32_to_i32((float)num11 * num12);
        npc->life_regen -= 2 * num11;
        if (num < num11)
            num = num11 / 3;
    }
    if (npc->soul_drain && npc->real_life == -1) {
        /* NPC.cs 74893-74900. */
        if (npc->life_regen > 0)
            npc->life_regen = 0;
        npc->life_regen -= 50;
        if (num < 5)
            num = 5;
    }
    /* NPCLoader.UpdateLifeRegen is a no-op without ModNPC. NPC.cs 74902. */
    if (npc->life_regen <= -240 && num < 2)
        num = 2;

    npc->life_regen_count += npc->life_regen;
    while (npc->life_regen_count >= 120) {
        npc->life_regen_count -= 120;
        if (!npc->immortal) {
            if (npc->life < npc->life_max)
                npc->life++;
            if (npc->life > npc->life_max)
                npc->life = npc->life_max;
        }
    }

    if (num > 0) {
        while (npc->life_regen_count <= -120 * num) {
            npc->life_regen_count += 120 * num;
            rc = dot_apply_loss(sim, npc, num);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    while (npc->life_regen_count <= -120) {
        npc->life_regen_count += 120;
        rc = dot_apply_loss(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int npc_shimmer_effect(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* netMode 0: Item.ShimmerEffect(Center); otherwise a net message. */
    if (sim->world.net_mode != 0)
        return TR_TICK_OK;
    return tr_item_shimmer_effect(sim, npc->position.x + (float)(npc->width / 2),
                                  npc->position.y + (float)(npc->height / 2));
}

static void npc_shimmer_vanish(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    sim->world.npc_no_spawn_cycle = 1;
    npc->active = 0;
    if (sim->world.net_mode == 2) {
        npc->net_skip = -1;
        npc->life = 0;
    }
}

static int npc_get_shimmered(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.GetShimmered. NPC.cs 74621-74678 (critters lane). */
    int32_t to_npc = tr_npc_sets_shimmer_transform_to_npc(npc->type);
    int32_t to_item = tr_npc_sets_shimmer_transform_to_item(npc->type);
    int rc;
    if (npc->spawned_from_statue) {
        rc = npc_shimmer_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc_shimmer_vanish(sim, npc);
    } else if (to_npc >= 0) {
        rc = tr_npc_transform(sim, npc, to_npc);
        if (rc != TR_TICK_OK)
            return rc;
        return npc_shimmer_effect(sim, npc);
    } else if (to_item >= 0) {
        int32_t slot = -1;
        tr_tick_item_t *it;
        rc = tr_item_new_item(sim, (int32_t)npc->position.x, (int32_t)npc->position.y, npc->width,
                              npc->height, to_item, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "GetShimmered NewItem NPC.cs 74645");
        it = &sim->items[slot];
        it->stack = 1;
        it->shimmer_time = 1.0f;
        it->shimmered = 1;
        it->shimmer_wet = 1;
        it->wet = 1;
        it->velocity.x *= 0.1f;
        it->velocity.y *= 0.1f;
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
        rc = npc_shimmer_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc_shimmer_vanish(sim, npc);
    } else if (tr_npc_sets_shimmer_town_transform(npc->type)) {
        /* A town NPC starts its shimmer state. NPC.cs 74667-74677. */
        int32_t k;

        npc->ai[0] = 25.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
        npc->shimmer_transparency = 0.89f;
        for (k = 0; k < 20; k++) {
            if (npc->buff_type[k] == 353)
                return tr_npc_del_buff(sim, npc, k);
        }
    }
    return TR_TICK_OK;
}

/* Lighting.AddLight((int)(position.X / 16f), (int)(position.Y / 16f + 1f), r, g, b)
 * for the burning debuffs, on the netOffset position. */
static int vfx_light(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float r, float g, float b)
{
    return tr_light_add(sim, (int32_t)(npc->position.x / 16.0f),
                        (int32_t)(npc->position.y / 16.0f + 1.0f), r, g, b);
}

int tr_npc_buff_apply_vfx(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *gore;
    int rc;
    int32_t gore_i;
    float nx;
    float ny;
    float vx;
    float vy;
    float scale;
    float px;
    float py;

    /* UpdateNPC_BuffApplyVFX NPC.cs 74322-74618. */
    if (!npc->can_display_buffs)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;

    if (npc->marked_by_scythe_whip) {
        /* NPC.cs 74328-74332. */
        if (tr_rng_next_max(&sim->main_rand, 3, 74328u) == 0) {
            rc = vfx_scythe_particles(sim, npc);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
        }
    }
    if (npc->poisoned) {
        /* NPC.cs 74335-74338. */
        if (tr_rng_next_max(&sim->main_rand, 30, 74335u) == 0) {
            rc = vfx_new_dust(sim, npc->position.x, npc->position.y, npc->width,
                              npc->height, 46, 0.0f, 0.0f, 120, 0, 0, 0, 0, 0.2f,
                              &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "fadeIn", 1.9f);
        }
    }
    if (npc->venom) {
        /* NPC.cs 74341-74344. */
        if (tr_rng_next_max(&sim->main_rand, 10, 74341u) == 0) {
            rc = vfx_new_dust(sim, npc->position.x, npc->position.y, npc->width,
                              npc->height, 171, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.5f,
                              &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_set_f32(slot, "fadeIn", 1.5f);
        }
    }
    if (npc->shadow_flame) {
        /* NPC.cs 74347-74356. */
        if (tr_rng_next_max(&sim->main_rand, 5, 74347u) < 4) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 27,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              180, 0, 0, 0, 0, 1.95f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 0.75f);
            dust_mul_velocity_x(slot, 0.75f);
            dust_add_velocity_y(slot, -1.0f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74353u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
    }
    if (npc->on_fire) {
        /* NPC.cs 74359-74371. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74360u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 6,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74365u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
        rc = vfx_light(sim, npc, 1.0f, 0.3f, 0.1f); /* NPC.cs 74371 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->on_fire3) {
        /* NPC.cs 74374-74388. customData = 0 goes to the dust_update shadow. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74375u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 6,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74381u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
            tr_world_dust_custom_set_obj(sim, slot, TR_DUST_CUSTOM_INT0); /* NPC.cs 74385 */
        }
        rc = vfx_light(sim, npc, 1.0f, 0.3f, 0.1f); /* NPC.cs 74388 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->daybreak) {
        /* NPC.cs 74391-74403. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74392u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 158,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 2.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74397u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
        rc = vfx_light(sim, npc, 1.0f, 0.3f, 0.1f); /* NPC.cs 74403 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->betsys_curse) {
        /* NPC.cs 74406-74418. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74407u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 55,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 2.8f);
            dust_add_velocity_y(slot, -1.5f);
            dust_set_bool(slot, "noGravity", 0);
            dust_set_f32(slot, "scale", 0.9f);
            dust_set_color(slot, 0, 0, 180, 255);
            dust_mul_velocity(slot, 0.2f);
        }
        rc = vfx_light(sim, npc, 0.6f, 0.1f, 0.9f); /* NPC.cs 74418 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->oiled) {
        /* NPC.cs 74421-74439. */
        if (tr_rng_next_max(&sim->main_rand, 3, 74421u) != 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 74427u) == 0) {
                rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                                  npc->width + 4, npc->height + 2, 4, 0.0f, 0.0f,
                                  175, 0, 0, 0, 250, 1.4f, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74429u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74432u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 0.2f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            }
        }
    }
    if (npc->dryad_ward && npc->velocity.x != 0.0f) {
        /* NPC.cs 74442-74447. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74442u) == 0) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f,
                              npc->position.y + (float)npc->height - 2.0f,
                              npc->width + 4, 4, 163,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 1.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_set_bool(slot, "noLight", 1);
            dust_mul_velocity(slot, 0.0f);
        }
    }
    if (npc->dryad_bane) {
        /* NPC.cs 74449-74454. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74449u) == 0) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y,
                              npc->width + 4, npc->height, 163,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 1.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            nx = rng_next_float(sim, 74452u) * 4.0f - 2.0f;
            {
                tr_ck_value_t *vel = slot ? ck_obj_field(slot, "velocity") : NULL;

                if (vel && vel->kind == TR_CK_KIND_VEC2) {
                    vel->u.vec2.x *= nx;
                    vel->u.vec2.y *= 0.0f;
                }
            }
            dust_set_bool(slot, "noLight", 1);
        }
    }
    if (npc->love_struck) {
        /* NPC.cs 74456-74464. */
        if (tr_rng_next_max(&sim->main_rand, 5, 74456u) == 0) {
            nx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 74457u);
            ny = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 74457u);
            vec2_normalize(nx, ny, &nx, &ny);
            nx *= 0.66f;
            px = npc->position.x
                + (float)tr_rng_next_max(&sim->main_rand, npc->width + 1, 74460u);
            py = npc->position.y
                + (float)tr_rng_next_max(&sim->main_rand, npc->height + 1, 74460u);
            scale = (float)tr_rng_next_range(&sim->main_rand, 3, 6, 74460u);
            vx = nx * scale * 0.33f;
            vy = ny * scale * 0.33f;
            scale = (float)tr_rng_next_range(&sim->main_rand, 40, 121, 74460u)
                * 0.01f;
            rc = gore_new(sim, px, py, vx, vy, 331, scale, &gore_i);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            gore = NULL;
            {
                tr_ck_value_t *gores = collections_array(sim, "Main.gore");

                if (gores && gores->u.seq.items && gore_i >= 0
                    && gore_i < gores->n)
                    gore = &gores->u.seq.items[gore_i];
            }
            ck_set_bool(gore, "sticky", 0);
            if (gore) {
                tr_ck_value_t *vel = ck_obj_field(gore, "velocity");

                if (vel && vel->kind == TR_CK_KIND_VEC2) {
                    vel->u.vec2.x *= 0.4f;
                    vel->u.vec2.y = vel->u.vec2.y * 0.4f - 0.6f;
                }
            }
        }
    }
    if (npc->stinky) {
        /* NPC.cs 74466-74475. */
        if (tr_rng_next_max(&sim->main_rand, 5, 74466u) == 0) {
            nx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 74467u);
            ny = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 74467u);
            vec2_normalize(nx, ny, &nx, &ny);
            nx *= 0.66f;
            if (ny < 0.0f)
                ny = -ny;
            scale = (float)tr_rng_next_range(&sim->main_rand, 3, 5, 74471u);
            vx = nx * scale * 0.25f;
            vy = ny * scale * 0.25f;
            rc = vfx_new_dust(sim, npc->position.x, npc->position.y, npc->width,
                              npc->height, 188, vx, vy * 0.5f, 100, 0, 0, 0, 0,
                              1.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_mul_velocity(slot, 0.1f);
            dust_add_velocity_y(slot, -0.5f);
        }
    }
    if (npc->dripping) {
        /* NPC.cs 74477-74508. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74477u) != 0) {
            px = npc->position.x - 2.0f;
            py = npc->position.y - 2.0f;
            if (tr_rng_next_max(&sim->main_rand, 2, 74481u) == 0) {
                rc = vfx_new_dust(sim, px, py, npc->width + 4, npc->height + 2,
                                  211, 0.0f, 0.0f, 50, 0, 0, 0, 0, 0.8f, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74483u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74486u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 0.2f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            } else {
                rc = vfx_new_dust(sim, px, py, npc->width + 8, npc->height + 8,
                                  211, 0.0f, 0.0f, 50, 0, 0, 0, 0, 1.1f, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74496u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74499u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_set_bool(slot, "noGravity", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 1.0f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            }
        }
    }
    if (npc->dripping_slime) {
        /* NPC.cs 74510-74528. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74510u) != 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 74516u) == 0) {
                rc = vfx_new_dust(sim, npc->position.x - 2.0f,
                                  npc->position.y - 2.0f, npc->width + 4,
                                  npc->height + 2, 4, 0.0f, 0.0f, 175, 0, 80,
                                  255, 100, 1.4f, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74518u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74521u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 0.2f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            }
        }
    }
    if (npc->dripping_sparkle_slime) {
        /* NPC.cs 74531-74548. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74531u) != 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 74536u) == 0) {
                rc = vfx_new_dust(sim, npc->position.x - 2.0f,
                                  npc->position.y - 2.0f, npc->width + 4,
                                  npc->height + 2, 243, 0.0f, 0.0f, 150, 0, 0, 0,
                                  0, 1.0f, &slot);
                if (rc != TR_TICK_OK) {
                    vfx_unoffset(npc);
                    return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, 74538u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                if (tr_rng_next_max(&sim->main_rand, 2, 74541u) == 0)
                    dust_add_i32(slot, "alpha", 25);
                dust_set_bool(slot, "noLight", 1);
                dust_mul_velocity(slot, 0.2f);
                dust_add_velocity_y(slot, 0.2f);
                dust_add_velocity(slot, npc->velocity.x, npc->velocity.y);
            }
        }
    }
    if (npc->on_frost_burn) {
        /* NPC.cs 74551-74563. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74552u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 135,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74557u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
        rc = vfx_light(sim, npc, 0.1f, 0.6f, 1.0f); /* NPC.cs 74563 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->on_frost_burn2) {
        /* NPC.cs 74566-74578. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74567u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 135,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74572u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
        rc = vfx_light(sim, npc, 0.1f, 0.6f, 1.0f); /* NPC.cs 74578 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }
    if (npc->on_fire2) {
        /* NPC.cs 74581-74593. */
        if (tr_rng_next_max(&sim->main_rand, 4, 74582u) < 3) {
            rc = vfx_new_dust(sim, npc->position.x - 2.0f, npc->position.y - 2.0f,
                              npc->width + 4, npc->height + 4, 75,
                              npc->velocity.x * 0.4f, npc->velocity.y * 0.4f,
                              100, 0, 0, 0, 0, 3.5f, &slot);
            if (rc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return rc;
            }
            dust_set_bool(slot, "noGravity", 1);
            dust_mul_velocity(slot, 1.8f);
            dust_add_velocity_y(slot, -0.5f);
            if (tr_rng_next_max(&sim->main_rand, 4, 74587u) == 0) {
                dust_set_bool(slot, "noGravity", 0);
                dust_mul_scale(slot, 0.5f);
            }
        }
        rc = vfx_light(sim, npc, 1.0f, 0.3f, 0.1f); /* NPC.cs 74593 */
        if (rc != TR_TICK_OK) {
            vfx_unoffset(npc);
            return rc;
        }
    }

    npc->net_shimmer = 0;
    if (npc->shimmering) {
        /* NPC.cs 74597-74603. */
        npc->shimmer_transparency += 0.01f;
        if (sim->world.net_mode != 1
            && (double)npc->shimmer_transparency > 0.9) {
            int grc = npc_get_shimmered(sim, npc);
            if (grc != TR_TICK_OK) {
                vfx_unoffset(npc);
                return grc;
            }
        }
        if (npc->shimmer_transparency > 1.0f)
            npc->shimmer_transparency = 1.0f;
    } else if (npc->shimmer_transparency > 0.0f) {
        /* NPC.cs 74605-74616. */
        if (npc->just_hit)
            npc->shimmer_transparency -= 0.1f;
        if (npc->buff_immune[353])
            npc->shimmer_transparency -= 0.015f;
        else
            npc->shimmer_transparency -= 0.001f;
        if (npc->shimmer_transparency < 0.0f)
            npc->shimmer_transparency = 0.0f;
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
