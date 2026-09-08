/* Exact port of Projectile.VanillaAI aiStyle 77 (Electrosphere).
 * Oracle: Projectile.cs 23410-23493 inline body. Census ai_styles.json
 * projectile style=77 type 443.
 *
 * SoundEngine.GetActiveSound returns null under Main.dedServ, so localAI[0]
 * is always SlotId.Invalid.ToFloat(). Dust.NewDust screen-culls before its
 * own RNG (Dust.cs 161-165); the NextDouble / Next draws after NewDust still
 * run and dummy writes land on Main.dust[6000]. Other types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const int32_t k_style77_types[] = { 443 };

static const float k_pi = (float)3.14159265358979323846;

int tr_projectile_style77_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style77_types) / sizeof(k_style77_types[0]); i++) {
        if (k_style77_types[i] == type)
            return 1;
    }
    return 0;
}

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; later field writes still land. Dust.cs 164. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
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
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. Multiply by 1/Length. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static int style77_dust_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float num640, float num641, float num642,
                            float vel_mul, uint32_t pos_site)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *ng;
    tr_ck_value_t *vel;
    tr_ck_value_t *pos;
    tr_tick_vec2_t rot;
    float ang;
    float radius;
    float cx;
    float cy;
    float nx;
    float ny;
    int rc;

    /* Projectile.cs 23469-23474 and the 23477 / 23486 copies. Culled NewDust
     * has no RNG; NextDouble draws still run. Dummy writes land on [6000]. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot) {
        ng = ck_obj_field(slot, "noGravity");
        if (!ng || ng->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs %u",
                                    (unsigned)pos_site);
        ng->b = 1u;
        vel = ck_obj_field(slot, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u",
                                    (unsigned)pos_site);
        vel->u.vec2.x *= vel_mul;
        vel->u.vec2.y *= vel_mul;
    }
    ang = (float)tr_rng_next_double(&sim->main_rand, pos_site) * (k_pi * 2.0f);
    radius = num641 + num642 * (float)tr_rng_next_double(&sim->main_rand, pos_site)
        * num640;
    rot = to_rotation_vector2(ang);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    if (slot) {
        pos = ck_obj_field(slot, "position");
        if (!pos || pos->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs %u",
                                    (unsigned)pos_site);
        pos->u.vec2.x = rot.x * radius + cx;
        pos->u.vec2.y = rot.y * radius + cy;
        vel = ck_obj_field(slot, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u",
                                    (unsigned)pos_site);
        /* Vector2.Divide by 2f is *= (1/2f). Then + Normalize(pos-Center). */
        vel->u.vec2.x *= (1.0f / 2.0f);
        vel->u.vec2.y *= (1.0f / 2.0f);
        vec2_normalize(pos->u.vec2.x - cx, pos->u.vec2.y - cy, &nx, &ny);
        vel->u.vec2.x += nx;
        vel->u.vec2.y += ny;
    }
    return TR_TICK_OK;
}

static int style77_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        float num638)
{
    float num640;
    float num641;
    float num642;
    int rc;

    /* Projectile.cs 23465-23492. Loop bound is 1. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 23469");
    }
    num640 = 55.0f * num638;
    num641 = 11.0f * num638;
    num642 = 0.5f;
    rc = style77_dust_one(sim, proj, num640, num641, num642, 2.0f, 23473u);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 2, 23475u) == 0) {
        rc = style77_dust_one(sim, proj, num640, num641, num642, 1.2f, 23480u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 4, 23484u) == 0) {
        rc = style77_dust_one(sim, proj, num640, num641, num642, 1.2f, 23489u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_077(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num636;
    float num637;
    float ang;
    double radians;
    float c;
    float val;
    float val2;
    float num638;
    float half_w;
    float half_h;
    int32_t nw;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 77 has no sim");
    if (!tr_projectile_style77_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 77 type=%d Projectile.cs 23411",
                                (int)proj->type);
    }

    /* Projectile.cs 23412-23423. GetActiveSound is null under Main.dedServ. */
    if (!sim->world.ded_serv) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SoundEngine.GetActiveSound Projectile.cs 23412");
    }
    proj->local_ai[0] = slot_id_invalid_float();

    /* Projectile.cs 23425-23442. */
    if (proj->ai[1] == 1.0f) {
        proj->friendly = 0;
        if (proj->alpha < 255)
            proj->alpha += 51;
        if (proj->alpha >= 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    } else {
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 23444-23463. Pulse hitbox about Center using float / 2f,
     * not Projectile.Resize integer half-width. */
    num636 = 30.0f;
    num637 = num636 * 4.0f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > num637)
        proj->ai[0] = 0.0f;

    ang = k_pi * 2.0f * proj->ai[0] / num636;
    radians = (double)ang;
    c = (float)cos(radians);
    /* -UnitY.RotatedBy: Y = -cos. Utils.cs 966-974. */
    val = 0.75f + (-c) * 0.25f;
    val2 = 0.8f - (-c) * 0.2f;
    num638 = (val > val2) ? val : val2;

    half_w = (float)proj->width * (1.0f / 2.0f);
    half_h = (float)proj->height * (1.0f / 2.0f);
    proj->position.x += half_w;
    proj->position.y += half_h;
    nw = tr_f32_to_i32(80.0f * num638);
    proj->width = nw;
    proj->height = nw;
    proj->position.x -= (float)nw * (1.0f / 2.0f);
    proj->position.y -= (float)nw * (1.0f / 2.0f);

    proj->frame_counter++;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= 4)
            proj->frame = 0;
    }

    return style77_dust(sim, proj, num638);
}
