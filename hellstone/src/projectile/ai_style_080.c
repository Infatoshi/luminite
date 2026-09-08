/* Exact port of Projectile.VanillaAI aiStyle 80 (Martian rocket).
 * Oracle: Projectile.cs 23591-23674 inline body. Census ai_styles.json
 * projectile style=80 types=[448]. Kill explosion at Projectile.cs 53313-53343.
 *
 * Supported type: Martian Rocket 448. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG (netMode is 0 so the dedicated-server
 * early return is skipped). SoundEngine.PlaySound is skipped under Main.dedServ.
 * Gore.NewGore runs at netMode 0.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style80_types[] = { 448 };

int tr_projectile_style80_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style80_types) / sizeof(k_style80_types[0]); i++) {
        if (k_style80_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static double pi_d(void)
{
    return 3.14159265358979323846;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 75-78. Integer width/height halves. */
    return vec2(pos.x + (float)(w / 2), pos.y + (float)(h / 2));
}

static float vec2_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec2_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize(Vector2). */
    float inv;
    tr_tick_vec2_t r;
    inv = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    r.x = v.x * inv;
    r.y = v.y * inv;
    return r;
}

static float vec2_to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec2_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center defaults to (0,0). */
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; caller writes still land on the dummy. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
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
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled_dust_xy(tr_tick_sim_t *sim, float x, float y, int32_t line)
{
    if (dust_pos_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 80 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static int dust_dummy_set_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    return TR_TICK_OK;
}

static int dust_dummy_set_scale(tr_tick_sim_t *sim, float s)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 = s;
    return TR_TICK_OK;
}

static int dust_dummy_set_pos(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return TR_TICK_OK;
}

static int dust_dummy_set_vel(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return TR_TICK_OK;
}

static int dust_dummy_mul_vel(tr_tick_sim_t *sim, float mul)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= mul;
    v->u.vec2.y *= mul;
    return TR_TICK_OK;
}

static int style80_arm_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 23602-23611. Eight culled NewDust writes on dummy 6000. */
    int num660;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t unit_y;
    float ang;

    center = entity_center(proj->position, proj->width, proj->height);
    rc = require_culled_dust_xy(sim, center.x, center.y, 23606);
    if (rc != TR_TICK_OK)
        return rc;
    for (num660 = 0; num660 < 8; num660++) {
        spinning = vec2(-8.0f, 0.0f);
        ang = (float)num660 * pi_f() / 4.0f;
        unit_y = vec2_rotated_by(vec2(0.0f, 1.0f), (double)ang);
        spinning.x += (-unit_y.x) * 2.0f;
        spinning.y += (-unit_y.y) * 8.0f;
        spinning = vec2_rotated_by(spinning, (double)(proj->rotation - pi_f() / 2.0f));
        rc = dust_dummy_set_scale(sim, 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_pos(sim, center.x + spinning.x, center.y + spinning.y);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_vel(sim, 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style80_homing_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 23638-23649. Four culled NewDust writes on dummy 6000. */
    int num668;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t unit_y;
    float ang;

    center = entity_center(proj->position, proj->width, proj->height);
    rc = require_culled_dust_xy(sim, center.x, center.y, 23643);
    if (rc != TR_TICK_OK)
        return rc;
    for (num668 = 0; num668 < 4; num668++) {
        spinning = vec2(-8.0f, 0.0f);
        ang = (float)num668 * pi_f() / 4.0f;
        unit_y = vec2_rotated_by(vec2(0.0f, 1.0f), (double)ang);
        spinning.x += (-unit_y.x) * 2.0f;
        spinning.y += (-unit_y.y) * 4.0f;
        spinning = vec2_rotated_by(spinning, (double)(proj->rotation - pi_f() / 2.0f));
        rc = dust_dummy_set_scale(sim, 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_pos(sim, center.x + spinning.x, center.y + spinning.y);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_vel(sim, 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style80_trail_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 23659-23665. Loop count is (int) floor of 1+ai[0]. */
    int num670;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector55;

    center = entity_center(proj->position, proj->width, proj->height);
    rc = require_culled_dust_xy(sim, center.x, center.y, 23661);
    if (rc != TR_TICK_OK)
        return rc;
    for (num670 = 0; (float)num670 < 1.0f + proj->ai[0]; num670++) {
        vector55 = vec2_rotated_by(vec2(0.0f, 1.0f), (double)proj->rotation);
        vector55.x *= 8.0f * (float)(num670 + 1);
        vector55.y *= 8.0f * (float)(num670 + 1);
        rc = dust_dummy_set_pos(sim, center.x + vector55.x, center.y + vector55.y);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_scale(sim, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 53335");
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
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int gore_patch_kill_vel(tr_tick_sim_t *sim)
{
    /* Projectile.cs 53336-53339. After NewGore: velocity *= 0.3 then jitter. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *active;
    tr_ck_value_t *vel;
    int32_t gi;
    int32_t dx;
    int32_t dy;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return TR_TICK_OK;
    for (gi = 0; gi < f->value.n && gi < 600; gi++) {
        obj = &f->value.u.seq.items[gi];
        active = ck_obj_field(obj, "active");
        if (!active || active->kind != TR_CK_KIND_BOOL || !active->b)
            continue;
        vel = ck_obj_field(obj, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            continue;
        vel->u.vec2.x *= 0.3f;
        vel->u.vec2.y *= 0.3f;
        dx = tr_rng_next_range(&sim->main_rand, -10, 11, 53338u);
        dy = tr_rng_next_range(&sim->main_rand, -10, 11, 53339u);
        vel->u.vec2.x += (float)dx * 0.05f;
        vel->u.vec2.y += (float)dy * 0.05f;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static uint8_t player_find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height)
{
    /* Player.FindClosest. Player.cs 3342-3363. */
    uint8_t result;
    int32_t i;
    float num;
    float num2;
    const tr_tick_player_t *pl;

    result = 0;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (pl->active) {
            result = (uint8_t)i;
            break;
        }
    }
    num = -1.0f;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (!pl->active || pl->dead)
            continue;
        num2 = fabsf(pl->position.x + (float)(pl->width / 2)
                     - (pos.x + (float)(width / 2)))
            + fabsf(pl->position.y + (float)(pl->height / 2)
                    - (pos.y + (float)(height / 2)));
        if (num == -1.0f || num2 < num) {
            num = num2;
            result = (uint8_t)i;
        }
    }
    return result;
}

int tr_projectile_ai_style_080_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t gt;
    float gx;
    float gy;
    int32_t nx;
    int32_t ny;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 80 Kill has no sim");
    if (!tr_projectile_style80_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 80 type=%d Projectile.cs 53313",
                                (int)proj->type);
    }

    /* Projectile.cs 53313-53342. PlaySound skipped under dedServ.
     * position = Center; width = height = 112; then recentre. */
    tr_projectile_resize(proj, 112, 112);

    /* Projectile.cs 53319-53321. Four NewDust calls, no post-writes. */
    rc = require_culled_dust_xy(sim, proj->position.x, proj->position.y, 53320);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 53323-53332. 40 pairs of dummy writes. */
    for (n = 0; n < 40; n++) {
        rc = require_culled_dust_xy(sim, proj->position.x, proj->position.y, 53324);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = require_culled_dust_xy(sim, proj->position.x, proj->position.y, 53328);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_set_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 53334-53340. Argument RNG then NewGore then jitter. */
    nx = tr_rng_next_max(&sim->main_rand, 100, 53335u);
    ny = tr_rng_next_max(&sim->main_rand, 100, 53335u);
    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 53335u);
    gx = proj->position.x + (float)(proj->width * nx) / 100.0f - 10.0f;
    gy = proj->position.y + (float)(proj->height * ny) / 100.0f - 10.0f;
    rc = gore_new(sim, gx, gy, 0.0f, 0.0f, gt, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_patch_kill_vel(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_080(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num672;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pcenter;
    float dist;
    float num659;
    float num665;
    float num666;
    double num667;
    const tr_tick_player_t *pl;
    int32_t idx;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 80 has no sim");
    if (!tr_projectile_style80_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 80 type=%d Projectile.cs 23591",
                                (int)proj->type);
    }

    /* Projectile.cs 23593-23650. */
    if (proj->ai[0] == 0.0f && proj->ai[1] > 0.0f) {
        proj->ai[1] -= 1.0f;
    } else if (proj->ai[0] == 0.0f && proj->ai[1] == 0.0f) {
        proj->ai[0] = 1.0f;
        proj->ai[1] = (float)(int)player_find_closest(sim, proj->position,
                                                      proj->width, proj->height);
        proj->net_update = 1;
        num659 = vec2_len(proj->velocity);
        {
            tr_tick_vec2_t n = vec2_normalize(proj->velocity);
            float boost = num659 + 4.0f;
            proj->velocity.x = n.x * boost;
            proj->velocity.y = n.y * boost;
        }
        rc = style80_arm_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->ai[0] == 1.0f) {
        proj->tile_collide = 1;
        proj->local_ai[1] += 1.0f;
        /* num662 = 180f, num663 = 0f, num664 = 30f. Projectile.cs 23616-23636. */
        if (proj->local_ai[1] == 180.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (proj->local_ai[1] >= 0.0f && proj->local_ai[1] < 30.0f) {
            idx = (int32_t)proj->ai[1];
            if (idx < 0 || idx >= 255)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented style 80 ai[1] player index Projectile.cs 23625");
            pl = &sim->players[idx];
            center = entity_center(proj->position, proj->width, proj->height);
            pcenter = entity_center(pl->position, pl->width, pl->height);
            num665 = vec2_to_rotation(proj->velocity);
            num666 = vec2_to_rotation(vec2(pcenter.x - center.x,
                                           pcenter.y - center.y));
            /* float subtract, then widen. Projectile.cs 23628. */
            num667 = (double)(num666 - num665);
            if (num667 > pi_d())
                num667 -= pi_d() * 2.0;
            if (num667 < -pi_d())
                num667 += pi_d() * 2.0;
            proj->velocity = vec2_rotated_by(proj->velocity,
                                             num667 * 0.20000000298023224);
        }
        if (fmodf(proj->local_ai[1], 5.0f) == 0.0f) {
            rc = style80_homing_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 23652-23657. */
    proj->rotation = vec2_to_rotation(proj->velocity) + pi_f() / 2.0f;
    proj->frame_counter += 1;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame += 1;
        if (proj->frame >= 3)
            proj->frame = 0;
    }

    rc = style80_trail_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 23667-23673. */
    center = entity_center(proj->position, proj->width, proj->height);
    for (num672 = 0; num672 < 255; num672++) {
        pl = &sim->players[num672];
        if (!pl->active || pl->dead)
            continue;
        pcenter = entity_center(pl->position, pl->width, pl->height);
        dist = vec2_len(vec2(pcenter.x - center.x, pcenter.y - center.y));
        if (dist <= 42.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    }
    return TR_TICK_OK;
}
