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
#include "terraria/player/player.h"
#include "terraria/npc/combat.h"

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
    return tr_ck_obj_field_fast(obj, name);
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
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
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

static float rnf(tr_tick_sim_t *sim)
{
    return (float)tr_rng_next_double(&sim->main_rand, 26480u);
}

static int clone_scaled(tr_tick_sim_t *sim, int32_t src, float scale_mul, float fade_mul)
{
    /* Dust.CloneDust then scale / fadeIn multipliers and a white colour. */
    int32_t cl = src;
    tr_ck_value_t *o, *v;
    int rc = tr_npc_dust_clone(sim, src, &cl);

    if (rc != TR_TICK_OK)
        return rc;
    o = tr_npc_dust_obj(sim, cl);
    if (!o)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "CloneDust Main.dust[%d]", (int)cl);
    v = ck_obj_field(o, "scale");
    if (v && v->kind == TR_CK_KIND_F32)
        v->u.f32 *= scale_mul;
    v = ck_obj_field(o, "fadeIn");
    if (v && v->kind == TR_CK_KIND_F32)
        v->u.f32 *= fade_mul;
    return tr_npc_dust_set_color(sim, cl, "color", 255, 255, 255, 255);
}

static int rainbow_explosion(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.DoRainbowCrystalStaffExplosion. Projectile.cs (DoRainbowCrystalStaffExplosion). */
    tr_tick_vec2_t sp;
    tr_tick_vec2_t c = entity_center(proj->position, proj->width, proj->height);
    float num, num2;
    uint8_t cr, cg, cb;
    int pass;
    int rc;
    double a = tr_rng_next_double(&sim->main_rand, 1u) * 3.1415927410125732;
    double b = tr_rng_next_double(&sim->main_rand, 1u) * 3.1415927410125732;

    {
        /* RotatedByRandom keeps the double angle. Utils.cs 966, 988. */
        float c0 = (float)cos(a - b), s0 = (float)sin(a - b);

        sp.x = 0.0f * c0 - -3.0f * s0;
        sp.y = 0.0f * s0 + -3.0f * c0;
    }
    num = (float)tr_rng_next_range(&sim->main_rand, 7, 13, 2u);
    tr_projectile_hsl_full_sat_half_lum(proj->ai[0], &cr, &cg, &cb);
    for (pass = 0; pass < 2; pass++) {
        for (num2 = 0.0f; num2 < num; num2 += 1.0f) {
            int32_t ds = 6000;
            tr_tick_vec2_t v;
            float k;

            rc = tr_npc_dust_new(sim, c.x, c.y, 0, 0, 267, 0.0f, 0.0f, 0, cr, cg, cb, 255, 1.0f,
                                 &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
            if (rc != TR_TICK_OK)
                return rc;
            v = vec_rotated_by(sp, (float)k_pi() * 2.0f * num2 / num);
            k = 0.8f + rnf(sim) * 0.4f;
            v.x = v.x * 2.1f * k;
            v.y = v.y * 2.0f * k;
            if (pass == 1) {
                float k2 = rnf(sim) * 0.8f;

                v.x *= k2;
                v.y *= k2;
            }
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v.x, v.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", pass == 0 ? 2.0f : rnf(sim) * 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", rnf(sim) * 2.0f);
            if (rc == TR_TICK_OK && ds != 6000)
                rc = clone_scaled(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int rainbow_damage(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Resize to 60 around Center, penetrate = maxPenetrate = -1, Damage(),
     * restore penetrate and size. Projectile.cs 26523-26538 / 51866-51881. */
    int32_t w = proj->width, h = proj->height, pen = proj->penetrate;
    int rc;

    tr_projectile_resize(proj, 60, 60);
    proj->penetrate = -1;
    proj->max_penetrate = -1;
    rc = tr_projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    proj->penetrate = pen;
    tr_projectile_resize(proj, w, h);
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
        tr_tick_vec2_t pos = entity_center(proj->position, proj->width, proj->height);
        uint8_t cr, cg, cb;

        tr_projectile_hsl_full_sat_half_lum(proj->ai[0], &cr, &cg, &cb);
        for (n = 0; n < 4; n++) {
            /* n 0-1: rotated by rotation (26454-26464); n 2-3: not (26466-26476). */
            int32_t m = n & 1;
            tr_tick_vec2_t v;
            int32_t ds = 6000;

            if (tr_rng_next_max(&sim->main_rand, 10, n < 2 ? 26455u : 26467u) != 0)
                continue;
            v.x = 0.0f;
            v.y = 1.0f;
            v = vec_rotated_by(v, (float)m * (float)k_pi());
            if (n < 2)
                v = vec_rotated_by(v, proj->rotation);
            rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 267, 0.0f, 0.0f, 225, cr, cg, cb, 255,
                                 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", opacity * proj->local_ai[0]);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v.x * 2.5f, v.y * 2.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 10, 26478u) == 0) {
            /* Projectile.cs 26478-26512. */
            float num896 = 1.0f + rnf(sim) * 2.0f;
            float fade = 1.0f + rnf(sim);
            float num897 = 1.0f + rnf(sim);
            float rx = (1.0f - -1.0f) * (float)tr_rng_next_double(&sim->main_rand, 26482u) + -1.0f;
            float ry = (1.0f - -1.0f) * (float)tr_rng_next_double(&sim->main_rand, 26482u) + -1.0f;
            float mul, vx, vy;
            int32_t tx, ty;

            if (!(rx == 0.0f && ry == 0.0f)) {
                float inv = 1.0f / (float)sqrt((double)(rx * rx + ry * ry));

                rx *= inv;
                ry *= inv;
            }
            mul = 20.0f + rnf(sim) * 100.0f;
            vx = pos.x + rx * mul;
            vy = pos.y + ry * mul;
            tx = (int32_t)(vx / 16.0f);
            ty = (int32_t)(vy / 16.0f);
            if (tx >= 0 && ty >= 0 && tx < sim->world.max_tiles_x && ty < sim->world.max_tiles_y
                && !tr_player_worldgen_solid_tile(sim, tx, ty)) {
                int32_t ds = 6000;
                float k;

                rc = tr_npc_dust_new(sim, vx, vy, 0, 0, 267, 0.0f, 0.0f, 127, cr, cg, cb, 255,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
                k = rnf(sim) * 0.9f + 1.6f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", -0.0f * num896 * k,
                                          -1.0f * num896 * k);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", num897);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK && ds != 6000)
                    rc = clone_scaled(sim, ds, 0.65f, 0.65f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 26515-26519. */
    {
        float opacity = 1.0f - (float)proj->alpha / 255.0f;
        proj->scale = opacity / 2.0f * proj->local_ai[0];
    }
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] >= 60.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[1] == 30.0f) {
        /* Projectile.cs 26520-26541. */
        rc = rainbow_explosion(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.my_player == proj->owner) {
            proj->friendly = 1;
            rc = rainbow_damage(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->friendly = 0;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_112_kill644(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 51864-51882. */
    int rc = rainbow_explosion(sim, proj);

    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.my_player == proj->owner) {
        proj->friendly = 1;
        return rainbow_damage(sim, proj);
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
