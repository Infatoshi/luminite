/* Exact port of Projectile.VanillaAI aiStyle 108.
 * Oracle: Projectile.cs 25934-26247. Census: VortexVortexLightning 578,
 * VortexVortexPortal 579, BloodNautilusTears 813.
 *
 * Lighting and SoundEngine are skipped under Main.dedServ. Dust.NewDust
 * screen-culls before RNG; culled writes land on Main.dust[6000]. The
 * ai[1]==1 25-dust burst, ai[0]>50 scale/NPC/lightning arms, NewProjectile
 * 580, and NPC.NewNPC 427/619 stay fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style108_types[] = { 578, 579, 813 };

int tr_projectile_style108_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style108_types) / sizeof(k_style108_types[0]); i++) {
        if (k_style108_types[i] == type)
            return 1;
    }
    return 0;
}

static double k_pi(void)
{
    return 3.14159265358979323846;
}

static double k_two_pi_f(void)
{
    /* (float)(Math.PI * 2) as double. Projectile.cs 25970. */
    return (double)((float)(k_pi() * 2.0));
}

static double k_pi_over_2_f(void)
{
    /* (float)Math.PI / 2 as double. Projectile.cs 25974. */
    return (double)((float)k_pi()) / 2.0;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988. Two NextDouble draws. */
    double rad;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians
        - tr_rng_next_double(&sim->main_rand, site) * max_radians;
    return rotated_by(p, rad);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    int32_t num;
    int32_t rx, ry, rw, rh, vx, vy;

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

static int dust_dummy_write(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                            tr_tick_vec2_t vel, float scale, int set_fade,
                            float fade, uint32_t site)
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs %u",
                                (unsigned)site);
    v->u.vec2.x = pos.x;
    v->u.vec2.y = pos.y;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u",
                                (unsigned)site);
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs %u",
                                (unsigned)site);
    v->b = 1;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs %u",
                                (unsigned)site);
    v->u.f32 = scale;
    if (set_fade) {
        v = ck_obj_field(slot, "fadeIn");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].fadeIn Projectile.cs %u",
                                    (unsigned)site);
        v->u.f32 = fade;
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

static int early_pair_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t dust_a, int32_t dust_b, uint32_t site)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t unit_y;
    tr_tick_vec2_t v;
    tr_tick_vec2_t nd_pos;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t vel;
    float scale;
    int32_t n;
    int rc;

    center = entity_center(proj->position, proj->width, proj->height);
    unit_y.x = 0.0f;
    unit_y.y = 1.0f;

    /* Projectile.cs 25969-25977 / 26014-26021. */
    if (tr_rng_next_max(&sim->main_rand, 4, site) == 0) {
        v = rotated_by_random(sim, unit_y, k_two_pi_f(), site);
        nd_pos.x = center.x - v.x * 30.0f;
        nd_pos.y = center.y - v.y * 30.0f;
        if (dust_on_screen(sim, nd_pos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust type=%d on-screen Projectile.cs %u",
                                    (int)dust_a, (unsigned)site);
        }
        n = tr_rng_next_range(&sim->main_rand, 10, 21, site);
        pos.x = center.x - v.x * (float)n;
        pos.y = center.y - v.y * (float)n;
        vel = rotated_by(v, k_pi_over_2_f());
        vel.x *= 4.0f;
        vel.y *= 4.0f;
        scale = 0.5f + (float)tr_rng_next_double(&sim->main_rand, site);
        rc = dust_dummy_write(sim, pos, vel, scale, 1, 0.5f, site);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 25979-25987 / 26024-26031. */
    if (tr_rng_next_max(&sim->main_rand, 4, site) == 0) {
        v = rotated_by_random(sim, unit_y, k_two_pi_f(), site);
        nd_pos.x = center.x - v.x * 30.0f;
        nd_pos.y = center.y - v.y * 30.0f;
        if (dust_on_screen(sim, nd_pos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust type=%d on-screen Projectile.cs %u",
                                    (int)dust_b, (unsigned)site);
        }
        pos.x = center.x - v.x * 30.0f;
        pos.y = center.y - v.y * 30.0f;
        vel = rotated_by(v, -k_pi_over_2_f());
        vel.x *= 2.0f;
        vel.y *= 2.0f;
        scale = 0.5f + (float)tr_rng_next_double(&sim->main_rand, site);
        rc = dust_dummy_write(sim, pos, vel, scale, 1, 0.5f, site);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style578_early_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector112;
    tr_tick_vec2_t vector113;
    tr_tick_vec2_t vector114;
    tr_tick_vec2_t vector115;
    tr_tick_vec2_t pos;
    float scale;
    int dir;
    int32_t n;
    int rc;

    /* Projectile.cs 25990-26011. */
    if (tr_rng_next_max(&sim->main_rand, 2, 25990u) != 0)
        return TR_TICK_OK;

    center = entity_center(proj->position, proj->width, proj->height);
    vector112 = to_rotation_vector2(proj->ai[1]);
    dir = (tr_rng_next_max(&sim->main_rand, 2, 25992u) == 0) ? 1 : -1;
    n = tr_rng_next_range(&sim->main_rand, 10, 21, 25992u);
    vector113 = rotated_by(vector112, k_pi_over_2_f());
    vector113.x *= (float)dir * (float)n;
    vector113.y *= (float)dir * (float)n;
    n = tr_rng_next_range(&sim->main_rand, -80, 81, 25993u);
    vector114.x = vector112.x * (float)n;
    vector114.y = vector112.y * (float)n;
    /* FNA Vector2 / float multiplies by 1 / divider. */
    vector115.x = (vector114.x - vector113.x) * (1.0f / 10.0f);
    vector115.y = (vector114.y - vector113.y) * (1.0f / 10.0f);
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust type=229 on-screen Projectile.cs 25997");
    }
    pos.x = center.x + vector113.x;
    pos.y = center.y + vector113.y;
    scale = 0.5f + (float)tr_rng_next_double(&sim->main_rand, 26001u);
    rc = dust_dummy_write(sim, pos, vector115, scale, 1, 0.5f, 25997u);
    if (rc != TR_TICK_OK)
        return rc;

    n = tr_rng_next_range(&sim->main_rand, 40, 121, 26003u);
    vector114.x = vector112.x * (float)n;
    vector114.y = vector112.y * (float)n;
    vector115.x = (vector114.x - vector113.x / 2.0f) * (1.0f / 10.0f);
    vector115.y = (vector114.y - vector113.y / 2.0f) * (1.0f / 10.0f);
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust type=229 on-screen Projectile.cs 26006");
    }
    pos.x = center.x + vector113.x / 2.0f;
    pos.y = center.y + vector113.y / 2.0f;
    scale = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 26010u);
    return dust_dummy_write(sim, pos, vector115, scale, 0, 0.0f, 26006u);
}

int tr_projectile_ai_style_108(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag48;
    int rc;
    int32_t num869;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector109;
    tr_tick_vec2_t pcenter;
    float opacity;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 108 has no sim");
    if (!tr_projectile_style108_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 108 type=%d Projectile.cs 25934",
                                (int)proj->type);
    }

    /* Projectile.cs 25935-25948. */
    flag48 = proj->type == 579 || proj->type == 578;
    if (flag48 && proj->ai[1] == 1.0f && sim->world.net_mode != 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 108 ai[1]==1 dust burst Projectile.cs 25936");
    }

    /* Projectile.cs 25950-25953. PlaySound skipped under Main.dedServ. */
    if (flag48 && proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    /* Projectile.cs 25955-25963. */
    if (proj->type == 578 && proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        center = entity_center(proj->position, proj->width, proj->height);
        num869 = (int32_t)player_find_closest(sim, center, 0, 0);
        if (num869 < 0 || num869 >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "aiStyle 108 FindClosest Projectile.cs 25957");
        pcenter = entity_center(sim->players[num869].position,
                                sim->players[num869].width,
                                sim->players[num869].height);
        vector109.x = pcenter.x - center.x;
        vector109.y = pcenter.y - center.y;
        if (vector109.x == 0.0f && vector109.y == 0.0f) {
            vector109.x = 0.0f;
            vector109.y = 1.0f;
        }
        proj->ai[1] = (float)atan2((double)vector109.y, (double)vector109.x);
        proj->net_update = 1;
    }

    /* Projectile.cs 25966-26034. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] <= 50.0f) {
        if (proj->type == 579) {
            rc = early_pair_dust(sim, proj, 229, 240, 25969u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 578) {
            rc = style578_early_dust(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 813) {
            rc = early_pair_dust(sim, proj, 5, 240, 26014u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 108 ai[0]>50 Projectile.cs 26035");
    }

    /* Projectile.cs 26241-26246. NextFloat still runs at alpha==255. */
    if (proj->type == 813) {
        opacity = 1.0f - (float)proj->alpha / 255.0f;
        if ((float)tr_rng_next_double(&sim->main_rand, 26241u) < opacity) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDustPerfect type 813 Projectile.cs 26242");
        }
    }
    return TR_TICK_OK;
}
