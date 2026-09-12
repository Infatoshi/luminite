/* Exact port of Projectile.VanillaAI aiStyle 112.
 * Oracle: Projectile.cs 26323-26541. Census: TruffleSpore 590,
 * RainbowCrystalExplosion 644, DandelionSeed 836.
 *
 * Lighting.AddLight and PlotTileLine CastLight are presentation.
 * Dust.NewDust screen-culls before its own RNG; culled writes land on
 * Main.dust[6000]. SoundEngine is skipped under Main.dedServ.
 * Type 644 Kill / localAI[1]==30 Damage stay fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include <math.h>
#include <string.h>

static const int32_t k_style112_types[] = { 590, 644, 836 };

int tr_projectile_style112_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style112_types) / sizeof(k_style112_types[0]); i++) {
        if (k_style112_types[i] == type)
            return 1;
    }
    return 0;
}

static double k_pi(void)
{
    return 3.14159265358979323846;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec2_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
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

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, float radians)
{
    /* Vector2.RotatedBy. FNA Vector2.cs. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos((double)radians);
    s = (float)sin((double)radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static int dust_dummy_mul_vel_nogravity(tr_tick_sim_t *sim, float mul, uint32_t site)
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u",
                                (unsigned)site);
    v->u.vec2.x *= mul;
    v->u.vec2.y *= mul;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs %u",
                                (unsigned)site);
    v->b = 1;
    return TR_TICK_OK;
}

static int style836(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int32_t idx;
    const tr_tick_player_t *pl;
    tr_tick_vec2_t pcenter;
    tr_tick_vec2_t center;
    int flag49;
    int32_t num882;
    int flag50;
    float num883;
    float num884;

    /* Projectile.cs 26325-26333. */
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        for (n = 0; n < 3; n++) {
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Dust.NewDust on-screen Projectile.cs 26328");
            }
            rc = dust_dummy_mul_vel_nogravity(sim, 0.3f, 26330u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 26335-26338. */
    proj->frame_counter++;
    if (proj->frame_counter >= 6) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= 4)
            proj->frame = 0;
    }

    /* Projectile.cs 26341-26384. */
    idx = tr_f32_to_i32(proj->ai[1]);
    if (idx < 0 || idx >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 112 type 836 player index Projectile.cs 26341");
    pl = &sim->players[idx];
    pcenter = entity_center(pl->position, pl->width, pl->height);
    center = entity_center(proj->position, proj->width, proj->height);
    flag49 = pl->active && !pl->dead && vec2_dist(pcenter, center) < 800.0f;
    /* Main.WindForVisuals is windSpeedCurrent. Main.cs 2753. */
    num882 = (sim->world.wind_speed_current > 0.0f) ? 1 : -1;
    proj->sprite_direction = num882;
    proj->direction = (pcenter.x > center.x) ? 1 : -1;
    flag50 = num882 != proj->direction;
    num883 = 2.5f;
    num884 = 2.0f;
    if (flag50) {
        num883 = 1.5f;
        num884 = 1.0f;
    }
    if (flag49) {
        if (!flag50) {
            proj->velocity.x += 0.05f * (float)proj->direction
                * (0.6f + fabsf(sim->world.wind_speed_current));
            if (proj->velocity.x > num883)
                proj->velocity.x -= 0.1f;
            if (proj->velocity.x < 0.0f - num883)
                proj->velocity.x += 0.1f;
        }
        if (pl->position.y >= center.y || flag50) {
            proj->velocity.y += 0.05f;
            if (proj->velocity.y > num883)
                proj->velocity.y -= 0.1f;
        } else if (pl->position.y < center.y) {
            proj->velocity.y -= 0.1f;
            if (proj->velocity.y < 0.0f - num884)
                proj->velocity.y += 0.2f;
        }
    } else {
        proj->velocity.y += 0.2f;
        if (proj->velocity.y < 0.0f - num884)
            proj->velocity.y += 0.2f;
        if (proj->velocity.y > num884)
            proj->velocity.y -= 0.2f;
    }
    proj->rotation = proj->velocity.x * 0.125f;
    return TR_TICK_OK;
}

static int style590(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num886;
    int32_t num887;
    float arg;

    /* Projectile.cs 26388-26399. */
    proj->frame_counter++;
    if (proj->frame_counter >= 4) {
        num886 = 0;
        num887 = 3;
        if (proj->ai[2] == 1.0f) {
            num886 = 3;
            num887 = 6;
        }
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= num887)
            proj->frame = num886;
    }

    /* Projectile.cs 26401-26405. */
    if (proj->alpha > 0)
        proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 26407-26418. Lighting skipped under dedServ. The
     * Next(28, 42) draw still runs when alpha == 0. */
    if (proj->alpha == 0)
        (void)tr_rng_next_range(&sim->main_rand, 28, 42, 26408u);

    /* Projectile.cs 26420-26424. (float)Math.Sin((float)Math.PI * 2f * ai0 / 180). */
    arg = (float)k_pi() * 2.0f * proj->ai[0] / 180.0f;
    proj->velocity.x = 0.0f;
    proj->velocity.y = (float)sin((double)arg) * 0.15f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 180.0f)
        proj->ai[0] = 0.0f;
    return TR_TICK_OK;
}

static int style644(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num893;
    int n;
    int rc;

    /* Projectile.cs 26429-26438. hslToRgb and PlotTileLine are lighting. */
    num893 = tr_f32_to_i32(proj->ai[1]);
    if (num893 < 0 || num893 >= 1000
        || num893 >= TR_TICK_SIM_PROJECTILE_CAP
        || (!sim->projectiles[num893].active
            && sim->projectiles[num893].type != 643)) {
        proj->ai[1] = -1.0f;
    }

    /* Projectile.cs 26439-26442. */
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = (float)tr_rng_next_double(&sim->main_rand, 26440u) * 0.8f
            + 0.8f;
        proj->direction = (tr_rng_next_max(&sim->main_rand, 2, 26441u) > 0) ? 1 : -1;
    }

    /* Projectile.cs 26444. */
    proj->rotation = proj->local_ai[1] / 40.0f * (float)k_pi() * 2.0f
        * (float)proj->direction;

    /* Projectile.cs 26445-26449. */
    if (proj->alpha > 0)
        proj->alpha -= 8;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 26451-26452 lighting skipped. 26454-26513 dust. */
    {
        float opacity = 1.0f - (float)proj->alpha / 255.0f;
        float scale = opacity * proj->local_ai[0];
        tr_tick_vec2_t pos;
        pos = entity_center(proj->position, proj->width, proj->height);
        for (n = 0; n < 2; n++) {
            if (tr_rng_next_max(&sim->main_rand, 10, 26455u) == 0) {
                tr_tick_vec2_t v;
                tr_ck_value_t *slot = NULL;
                tr_ck_value_t *fv;
                if (dust_on_screen(sim, pos)) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented Dust.NewDust on-screen Projectile.cs 26457");
                }
                v.x = 0.0f;
                v.y = 1.0f;
                v = vec_rotated_by(v, (float)n * (float)k_pi());
                v = vec_rotated_by(v, proj->rotation);
                rc = dust_dummy_slot(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot) {
                    fv = ck_obj_field(slot, "noGravity");
                    if (fv && fv->kind == TR_CK_KIND_BOOL)
                        fv->b = 1;
                    fv = ck_obj_field(slot, "noLight");
                    if (fv && fv->kind == TR_CK_KIND_BOOL)
                        fv->b = 1;
                    fv = ck_obj_field(slot, "scale");
                    if (fv && fv->kind == TR_CK_KIND_F32)
                        fv->u.f32 = scale;
                    fv = ck_obj_field(slot, "position");
                    if (fv && fv->kind == TR_CK_KIND_VEC2) {
                        fv->u.vec2.x = pos.x;
                        fv->u.vec2.y = pos.y;
                    }
                    fv = ck_obj_field(slot, "velocity");
                    if (fv && fv->kind == TR_CK_KIND_VEC2) {
                        fv->u.vec2.x = v.x * 2.5f;
                        fv->u.vec2.y = v.y * 2.5f;
                    }
                }
            }
        }
        for (n = 0; n < 2; n++) {
            if (tr_rng_next_max(&sim->main_rand, 10, 26467u) == 0) {
                tr_tick_vec2_t v;
                tr_ck_value_t *slot = NULL;
                tr_ck_value_t *fv;
                if (dust_on_screen(sim, pos)) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented Dust.NewDust on-screen Projectile.cs 26469");
                }
                v.x = 0.0f;
                v.y = 1.0f;
                v = vec_rotated_by(v, (float)n * (float)k_pi());
                rc = dust_dummy_slot(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot) {
                    fv = ck_obj_field(slot, "noGravity");
                    if (fv && fv->kind == TR_CK_KIND_BOOL)
                        fv->b = 1;
                    fv = ck_obj_field(slot, "noLight");
                    if (fv && fv->kind == TR_CK_KIND_BOOL)
                        fv->b = 1;
                    fv = ck_obj_field(slot, "scale");
                    if (fv && fv->kind == TR_CK_KIND_F32)
                        fv->u.f32 = scale;
                    fv = ck_obj_field(slot, "position");
                    if (fv && fv->kind == TR_CK_KIND_VEC2) {
                        fv->u.vec2.x = pos.x;
                        fv->u.vec2.y = pos.y;
                    }
                    fv = ck_obj_field(slot, "velocity");
                    if (fv && fv->kind == TR_CK_KIND_VEC2) {
                        fv->u.vec2.x = v.x * 2.5f;
                        fv->u.vec2.y = v.y * 2.5f;
                    }
                }
            }
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 10, 26478u) == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 112 type 644 extra dust Projectile.cs 26478");
    }

    /* Projectile.cs 26515-26519. Opacity getter is 1f - (float)alpha / 255f. */
    {
        float opacity = 1.0f - (float)proj->alpha / 255.0f;
        proj->scale = opacity / 2.0f * proj->local_ai[0];
    }
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] >= 60.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=644 Projectile.cs 26519");
    }
    if (proj->local_ai[1] == 30.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DoRainbowCrystalStaffExplosion Projectile.cs 26522");
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_112(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 112 has no sim");
    if (!tr_projectile_style112_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 112 type=%d Projectile.cs 26323",
                                (int)proj->type);
    }

    if (proj->type == 836) {
        rc = style836(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 590) {
        rc = style590(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type != 644)
        return TR_TICK_OK;
    return style644(sim, proj);
}
