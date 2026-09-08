/* Exact port of Projectile.VanillaAI aiStyle 68 (MolotovCocktail).
 * Oracle: Projectile.cs 22938-23004 inline body. OnTileCollide 15110-15115.
 * Kill: type 669 at 51682-51700, type 399 at 53566-53596.
 * Census ai_styles.json projectile style=68 types 399 and 669.
 *
 * Supported types: Molotov Cocktail 399 and type 669. Other types fail
 * closed. Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165);
 * writes after a culled call land on Main.dust[6000]. SoundEngine is
 * skipped under Main.dedServ. Type 399 Kill spawns six fire fragments
 * (400-402) through Projectile.NewProjectile.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style68_types[] = { 399, 669 };

int tr_projectile_style68_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style68_types) / sizeof(k_style68_types[0]); i++) {
        if (k_style68_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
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

static int require_culled_dust(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                               uint32_t line)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 68 Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)line);
    }
    return TR_TICK_OK;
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

static int dummy_dust_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (out)
        *out = NULL;
    if (!sim || !sim->ck)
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
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for culled NewDust Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] not an object");
    if (out)
        *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dummy_set_nogravity(tr_ck_value_t *obj)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = 1u;
    return 0;
}

static int dummy_set_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
}

static int dummy_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return 0;
}

static int dummy_get_vel(tr_ck_value_t *obj, float *x, float *y)
{
    tr_ck_value_t *v;
    if (!obj || !x || !y)
        return -1;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    *x = v->u.vec2.x;
    *y = v->u.vec2.y;
    return 0;
}

static int dummy_set_vel(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dummy_set_color(tr_ck_value_t *obj, uint8_t r, uint8_t g, uint8_t b,
                           uint8_t a)
{
    tr_ck_value_t *v;
    if (!obj)
        return 0;
    v = ck_obj_field(obj, "color");
    if (!v || v->kind != TR_CK_KIND_COLOR)
        return -1;
    v->u.color.r = r;
    v->u.color.g = g;
    v->u.color.b = b;
    v->u.color.a = a;
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* XNA Vector2.Normalize. 1 / Sqrt then multiply. */
    float len;
    float inv;
    tr_tick_vec2_t o;

    len = (float)sqrt((double)(v.x * v.x + v.y * v.y));
    inv = 1.0f / len;
    o.x = v.x * inv;
    o.y = v.y * inv;
    return o;
}

static int dummy_apply_flame_vel(tr_tick_sim_t *sim, tr_tick_vec2_t spin,
                                 int32_t direction, uint32_t line)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t n;
    float vx;
    float vy;
    float ang;
    int rc;

    rc = dummy_dust_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (dummy_get_vel(slot, &vx, &vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u",
                                (unsigned)line);
    n = vec_normalize(spin);
    vx = vx * 0.25f + n.x * 1.0f;
    vy = vy * 0.25f + n.y * 1.0f;
    ang = -(pi_f() / 2.0f) * (float)direction;
    {
        tr_tick_vec2_t r = vec_rotated_by(vec2(vx, vy), (double)ang);
        if (dummy_set_vel(slot, r.x, r.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u",
                                    (unsigned)line);
    }
    return TR_TICK_OK;
}

static int style68_alpha_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    tr_ck_value_t *slot;
    tr_tick_vec2_t spin;
    float t;
    int32_t pick;

    /* Projectile.cs 22958-22987. Culled NewDust; later writes still land. */
    if (proj->type == 399) {
        spin = vec2(4.0f, -8.0f);
        if (proj->direction == -1)
            spin.x = -4.0f;
        spin = vec_rotated_by(spin, (double)proj->rotation);
        rc = require_culled_dust(sim, proj->position, 22967u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_dust_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            if (dummy_set_scale(slot, 1.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Projectile.cs 22968");
            if (dummy_set_nogravity(slot) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity Projectile.cs 22969");
        }
        rc = dummy_apply_flame_vel(sim, spin, proj->direction, 22970u);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    if (proj->type != 669)
        return TR_TICK_OK;

    for (n = 0; n < 2; n++) {
        t = rng_next_float(sim, 22977u);
        spin = vec2(-8.0f + (8.0f - -8.0f) * t, -4.0f);
        spin = vec_rotated_by(spin, (double)proj->rotation);
        rc = require_culled_dust(sim, proj->position, 22980u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_dust_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            if (dummy_set_scale(slot, 0.8f - rng_next_float(sim, 22981u) * 0.2f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Projectile.cs 22981");
        } else {
            (void)rng_next_float(sim, 22981u);
        }
        rc = dummy_apply_flame_vel(sim, spin, proj->direction, 22982u);
        if (rc != TR_TICK_OK)
            return rc;
        /* Utils.SelectRandom<Color>(Main.rand, white, gold). Utils.cs 1441. */
        pick = tr_rng_next_max(&sim->main_rand, 2, 22984u);
        rc = dummy_dust_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            if (pick == 0) {
                if (dummy_set_color(slot, 255, 255, 255, 110) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].color Projectile.cs 22984");
            } else if (dummy_set_color(slot, 245, 200, 30, 110) != 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].color Projectile.cs 22984");
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_dummy_mul_vel(tr_tick_sim_t *sim, float s, int nogravity,
                              uint32_t line)
{
    tr_ck_value_t *slot;
    int rc;

    rc = dummy_dust_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (nogravity && dummy_set_nogravity(slot) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs %u",
                                (unsigned)line);
    if (dummy_mul_vel(slot, s) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u",
                                (unsigned)line);
    return TR_TICK_OK;
}

static int spawn_molotov_fires(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    int32_t slot;
    int32_t fire_type;
    int32_t fire_dmg;
    float num439;
    float num440;
    tr_tick_projectile_t *child;

    /* Projectile.cs 53589-53595. Main.myPlayer == owner. */
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    fire_dmg = tr_f64_to_i32((double)proj->damage * 0.5);
    for (n = 0; n < 6; n++) {
        num439 = (0.0f - proj->velocity.x)
            * (float)tr_rng_next_range(&sim->main_rand, 20, 50, 53591u) * 0.01f
            + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 53591u) * 0.4f;
        num440 = (0.0f - fabsf(proj->velocity.y))
            * (float)tr_rng_next_range(&sim->main_rand, 30, 50, 53592u) * 0.01f
            + (float)tr_rng_next_range(&sim->main_rand, -20, 5, 53592u) * 0.4f;
        fire_type = 400 + tr_rng_next_max(&sim->main_rand, 3, 53593u);
        rc = tr_projectile_new(sim, center_x(proj) + num439,
                               center_y(proj) + num440, num439, num440,
                               fire_type, fire_dmg, 0.0f, proj->owner,
                               0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "style 68 NewProjectile slot %d Projectile.cs 53593",
                                    (int)slot);
        child = &sim->projectiles[slot];
        /* ApplyStatsFromSource parent projectile. Projectile.TML.cs 145-159.
         * FindBannerToAssociateTo copies bannerIdToRespondTo. Projectile.cs 9381. */
        child->crit += proj->crit;
        child->armor_penetration += proj->armor_penetration;
        child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_068_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style 68 Kill has no sim");
    if (!tr_projectile_style68_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 68 type=%d Projectile.cs 51682",
                                (int)proj->type);
    }

    rc = require_culled_dust(sim, proj->position,
                             proj->type == 669 ? 51686u : 53570u);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type == 669) {
        /* Projectile.cs 51682-51700. Sound skipped under dedServ. */
        for (n = 0; n < 10; n++) {
            rc = kill_dummy_mul_vel(sim, 1.4f, 0, 51688u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 40; n++) {
            rc = kill_dummy_mul_vel(sim, 4.0f, 1, 51695u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = kill_dummy_mul_vel(sim, 2.0f, 0, 51698u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* type == 399. Projectile.cs 53566-53596. Sound skipped under dedServ. */
    for (n = 0; n < 5; n++) {
        /* Culled NewDust, no after-write. Projectile.cs 53570. */
    }
    for (n = 0; n < 10; n++) {
        rc = kill_dummy_mul_vel(sim, 1.4f, 0, 53576u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0; n < 20; n++) {
        rc = kill_dummy_mul_vel(sim, 5.0f, 1, 53582u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = kill_dummy_mul_vel(sim, 3.0f, 0, 53586u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return spawn_molotov_fires(sim, proj);
}

int tr_projectile_ai_style_068(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 68 has no sim");
    if (!tr_projectile_style68_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 68 type=%d Projectile.cs 22938",
                                (int)proj->type);
    }

    /* Projectile.cs 22940-23003. */
    proj->rotation += 0.25f * (float)proj->direction;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 3.0f) {
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->ai[0] >= 15.0f) {
        proj->velocity.y += 0.2f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        proj->velocity.x *= 0.99f;
    }
    if (proj->alpha == 0) {
        rc = style68_alpha_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->sprite_direction = proj->direction;
    if (proj->time_left <= 3) {
        proj->tile_collide = 0;
        proj->alpha = 255;
        tr_projectile_resize(proj, 80, 80);
        proj->knock_back = 8.0f;
    }
    if (proj->wet && proj->time_left > 3)
        proj->time_left = 3;
    return TR_TICK_OK;
}
