/* Exact port of Projectile.VanillaAI aiStyle 82 (Phantasmal Eye).
 * Oracle: Projectile.cs 23832-23915. Type 452, the Moon Lord hand's eye
 * (critters lane). Kill: Projectile.cs 52680-52708.
 */

#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>

int tr_projectile_style082_supported_type(int32_t type)
{
    return type == 452;
}

static int32_t find_closest(const tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h)
{
    /* Player.FindClosest. Player.cs 3342-3363. */
    int32_t result = 0, i;
    float num = -1.0f;
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        if (!p->active || p->dead)
            continue;
        d = fabsf(p->position.x + (float)(p->width / 2) - (px + (float)(w / 2)))
            + fabsf(p->position.y + (float)(p->height / 2) - (py + (float)(h / 2)));
        if (num == -1.0f || d < num) {
            num = d;
            result = i;
        }
    }
    return result;
}

static void steer_up(tr_tick_projectile_t *proj)
{
    /* velocity.X = velocity.RotatedBy(ai[1]).X; clamp; rise. */
    double r = (double)proj->ai[1];
    float c = (float)cos(r), s = (float)sin(r);
    float x = 0.0f + (proj->velocity.x * c - proj->velocity.y * s);
    proj->velocity.x = x > 6.0f ? 6.0f : (x < -6.0f ? -6.0f : x);
    proj->velocity.y -= 0.08f;
    if (proj->velocity.y > 0.0f)
        proj->velocity.y -= 0.2f;
    if (proj->velocity.y < -7.0f)
        proj->velocity.y = -7.0f;
}

int tr_projectile_ai_style_082(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style082_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_082 type=%d Projectile.cs 23832",
                                (int)proj->type);
    proj->alpha -= 40;
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (proj->ai[0] == 0.0f) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 45.0f) {
            proj->local_ai[0] = 0.0f;
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f - proj->ai[1];
            proj->net_update = 1;
        }
        steer_up(proj);
    } else if (proj->ai[0] == 1.0f) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 90.0f) {
            proj->local_ai[0] = 0.0f;
            proj->ai[0] = 2.0f;
            proj->ai[1] = (float)find_closest(sim, proj->position.x, proj->position.y,
                                              proj->width, proj->height);
            proj->net_update = 1;
        }
        steer_up(proj);
    } else if (proj->ai[0] == 2.0f) {
        int32_t t = (int32_t)proj->ai[1];
        const tr_tick_player_t *p;
        float vx, vy, len, inv, n = 0.4f;
        if (t < 0 || t >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_082 target Projectile.cs 23870");
        p = &sim->players[t];
        vx = p->position.x + (float)(p->width / 2) - (proj->position.x + (float)(proj->width / 2));
        vy = p->position.y + (float)(p->height / 2) - (proj->position.y + (float)(proj->height / 2));
        len = (float)sqrt((double)(vx * vx + vy * vy));
        if (len < 30.0f)
            return tr_projectile_kill(sim, proj);
        inv = 1.0f / len;
        vx = vx * inv * 14.0f;
        vy = vy * inv * 14.0f;
        /* Vector2.Lerp(velocity, value7, 0.6f). */
        vx = proj->velocity.x + (vx - proj->velocity.x) * 0.6f;
        vy = proj->velocity.y + (vy - proj->velocity.y) * 0.6f;
        if (vy < 6.0f)
            vy = 6.0f;
        if (proj->velocity.x < vx) {
            proj->velocity.x += n;
            if (proj->velocity.x < 0.0f && vx > 0.0f)
                proj->velocity.x += n;
        } else if (proj->velocity.x > vx) {
            proj->velocity.x -= n;
            if (proj->velocity.x > 0.0f && vx < 0.0f)
                proj->velocity.x -= n;
        }
        if (proj->velocity.y < vy) {
            proj->velocity.y += n;
            if (proj->velocity.y < 0.0f && vy > 0.0f)
                proj->velocity.y += n;
        } else if (proj->velocity.y > vy) {
            proj->velocity.y -= n;
            if (proj->velocity.y > 0.0f && vy < 0.0f)
                proj->velocity.y -= n;
        }
    }
    if (proj->alpha < 40) {
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2) - 1.0f * 5.0f,
                                 proj->position.y + (float)(proj->height / 2) - 1.0f * 5.0f, 10,
                                 10, 229, (0.0f - proj->velocity.x) / 3.0f,
                                 (0.0f - proj->velocity.y) / 3.0f, 150, 0, 0, 0, 0, 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + 3.1415927f / 2.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_082_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 52680-52708. Sound is presentation. Damage() runs at
     * the end; the caller passes it in. */
    int k, rc;
    tr_projectile_resize(proj, 144, 144);
    for (k = 0; k < 4; k++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 40; k++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 2.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             229, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        float gx = (float)(proj->width * tr_rng_next_max(&sim->main_rand, 100, 52694u)) / 100.0f;
        float gy = (float)(proj->height * tr_rng_next_max(&sim->main_rand, 100, 52694u)) / 100.0f;
        int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 52694u), gs = 600;
        struct tr_ck_value *g;
        tr_ck_value_t *v;
        float ax, ay;
        rc = tr_npc_gore_new(sim, proj->position.x + gx - 1.0f * 10.0f,
                             proj->position.y + gy - 1.0f * 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        g = tr_npc_gore_obj(sim, gs);
        v = g ? tr_ck_obj_field_fast(g, "velocity") : NULL;
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x *= 0.3f;
            v->u.vec2.y *= 0.3f;
        }
        ax = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52697u) * 0.05f;
        if (v && v->kind == TR_CK_KIND_VEC2)
            v->u.vec2.x += ax;
        ay = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52698u) * 0.05f;
        if (v && v->kind == TR_CK_KIND_VEC2)
            v->u.vec2.y += ay;
        tr_tick_gore_slot_load(sim, gs);
    }
    return TR_TICK_OK;
}

/* Projectile.VanillaAI aiStyle 83 (Phantasmal Sphere). Oracle:
 * Projectile.cs 23916-23961. Type 454 (critters lane). Kill: Projectile.cs
 * 52710-52745. */
int tr_projectile_style083_supported_type(int32_t type)
{
    return type == 454;
}

int tr_projectile_ai_style_083(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int k;
    if (!tr_projectile_style083_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_083 type=%d Projectile.cs 23916",
                                (int)proj->type);
    if (proj->alpha > 200)
        proj->alpha = 200;
    proj->alpha -= 5;
    if (proj->alpha < 0)
        proj->alpha = 0;
    proj->scale = 1.0f - (float)proj->alpha / 255.0f;
    if (proj->ai[0] >= 0.0f)
        proj->ai[0] += 1.0f;
    if (proj->ai[0] == -1.0f) {
        proj->frame = 1;
        proj->extra_updates = 1;
    } else if (proj->ai[0] < 30.0f) {
        int32_t n = (int32_t)proj->ai[1];
        const tr_tick_npc_t *o;
        if (n < 0 || n >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_083 Main.npc[%d] Projectile.cs 23931",
                                    (int)n);
        o = &sim->npcs[n];
        /* FNA Vector2 / float multiplies by 1 / divider. */
        proj->position.x = o->position.x + (float)(o->width / 2)
            - (float)proj->width * (1.0f / 2.0f) - proj->velocity.x;
        proj->position.y = o->position.y + (float)(o->height / 2)
            - (float)proj->height * (1.0f / 2.0f) - proj->velocity.y;
    } else {
        proj->velocity.x *= 0.96f;
        proj->velocity.y *= 0.96f;
        if (++proj->frame_counter >= 6) {
            proj->frame_counter = 0;
            if (++proj->frame >= 2)
                proj->frame = 0;
        }
    }
    if (proj->alpha >= 40)
        return TR_TICK_OK;
    for (k = 0; k < 2; k++) {
        float r = (float)tr_rng_next_double(&sim->main_rand, 23946u) * 1.0f - 0.5f;
        float bx, by, c, s, rx, ry, rot, cx, cy;
        int32_t ds = 6000;
        int rc;
        if (r < -0.5f)
            r = -0.5f;
        if (r > 0.5f)
            r = 0.5f;
        bx = (float)(-proj->width) * 0.65f * proj->scale;
        by = 0.0f;
        c = (float)cos((double)(r * (3.1415927f * 2.0f)));
        s = (float)sin((double)(r * (3.1415927f * 2.0f)));
        rx = 0.0f + (bx * c - by * s);
        ry = 0.0f + (bx * s + by * c);
        rot = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        c = (float)cos((double)rot);
        s = (float)sin((double)rot);
        bx = 0.0f + (rx * c - ry * s);
        by = 0.0f + (rx * s + ry * c);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        rc = tr_npc_dust_new(sim, cx - 1.0f * 5.0f, cy - 1.0f * 5.0f, 10, 10, 229,
                             (0.0f - proj->velocity.x) / 3.0f, (0.0f - proj->velocity.y) / 3.0f,
                             150, 0, 0, 0, 0, 0.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + bx, cy + by);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int sphere_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t alpha, float scale,
                       int ng, uint32_t site)
{
    /* NewDust then position = (width / 2, 0).RotatedBy(2pi * NextDouble) *
     * (float)NextDouble + Center. */
    int32_t ds = 6000;
    double a;
    float c, s, m, cx, cy;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             ng < 0 ? 31 : 229, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    a = 6.2831854820251465 * tr_rng_next_double(&sim->main_rand, site);
    c = (float)cos(a);
    s = (float)sin(a);
    m = (float)tr_rng_next_double(&sim->main_rand, site);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    rc = tr_npc_dust_set_vec2(sim, ds, "position",
                              (0.0f + ((float)(proj->width / 2) * c - 0.0f * s)) * m + cx,
                              (0.0f + ((float)(proj->width / 2) * s + 0.0f * c)) * m + cy);
    if (rc == TR_TICK_OK && ng > 0) {
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
    }
    return rc;
}

int tr_projectile_ai_style_083_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Sound is presentation. Damage() is run by the caller. */
    int k, rc;
    tr_projectile_resize(proj, 208, 208);
    for (k = 0; k < 7; k++) {
        rc = sphere_dust(sim, proj, 100, 1.5f, -1, 52717u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 60; k++) {
        rc = sphere_dust(sim, proj, 0, 2.5f, 1, 52722u);
        if (rc == TR_TICK_OK)
            rc = sphere_dust(sim, proj, 100, 1.5f, 1, 52727u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 3; k++) {
        float gx = (float)(proj->width * tr_rng_next_max(&sim->main_rand, 100, 52734u)) / 100.0f;
        float gy = (float)(proj->height * tr_rng_next_max(&sim->main_rand, 100, 52734u)) / 100.0f;
        int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 52734u), gs = 600;
        struct tr_ck_value *g;
        tr_ck_value_t *v;
        float ax, ay;
        rc = tr_npc_gore_new(sim, proj->position.x + gx - 1.0f * 10.0f,
                             proj->position.y + gy - 1.0f * 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        g = tr_npc_gore_obj(sim, gs);
        v = g ? tr_ck_obj_field_fast(g, "velocity") : NULL;
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x *= 0.3f;
            v->u.vec2.y *= 0.3f;
        }
        ax = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52737u) * 0.05f;
        if (v && v->kind == TR_CK_KIND_VEC2)
            v->u.vec2.x += ax;
        ay = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52738u) * 0.05f;
        if (v && v->kind == TR_CK_KIND_VEC2)
            v->u.vec2.y += ay;
        tr_tick_gore_slot_load(sim, gs);
    }
    return TR_TICK_OK;
}

/* Projectile.VanillaAI aiStyle 85 (Moon Leech tongue). Oracle:
 * Projectile.cs aiStyle 85 (critters lane). Type 456. No Kill visual arm. */
int tr_projectile_style085_supported_type(int32_t type)
{
    return type == 456;
}

int tr_projectile_ai_style_085(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num748, num749;
    const tr_tick_npc_t *head;
    tr_tick_player_t *pl;
    float hx, hy, px, py, cx, cy, vx, vy, len;

    if (!tr_projectile_style085_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_085 type=%d Projectile.cs aiStyle 85",
                                (int)proj->type);
    proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;
    num748 = (int32_t)fabsf(proj->ai[0]) - 1;
    num749 = (int32_t)proj->ai[1];
    if (num748 < 0 || num748 >= 200 || !sim->npcs[num748].active || sim->npcs[num748].type != 396)
        return tr_projectile_kill(sim, proj);
    head = &sim->npcs[num748];
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 330.0f && proj->ai[0] > 0.0f && sim->world.net_mode != 1) {
        proj->ai[0] *= -1.0f;
        proj->net_update = 1;
    }
    if (num749 < 0 || num749 >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_085 player index");
    pl = &sim->players[num749];
    if (sim->world.net_mode != 1 && proj->ai[0] > 0.0f && (!pl->active || pl->dead)) {
        proj->ai[0] *= -1.0f;
        proj->net_update = 1;
    }
    hx = head->position.x + (float)(head->width / 2);
    hy = head->position.y + (float)(head->height / 2);
    px = pl->position.x + (float)(pl->width / 2);
    py = pl->position.y + (float)(pl->height / 2);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    proj->rotation = (float)atan2((double)(hy - py + 216.0f), (double)(hx - px + 0.0f))
        + 3.1415927f / 2.0f;
    if (proj->ai[0] > 0.0f) {
        vx = px - cx;
        vy = py - cy;
    } else {
        vx = hx - cx + 0.0f;
        vy = hy - cy + 216.0f;
    }
    len = (float)sqrt((double)(vx * vx + vy * vy));
    if (vx != 0.0f || vy != 0.0f) {
        float inv = 1.0f / len, m = len < 16.0f ? len : 16.0f;
        proj->velocity.x = vx * inv * m;
        proj->velocity.y = vy * inv * m;
    } else {
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
    }
    if (proj->ai[0] > 0.0f) {
        if (len < 20.0f && proj->local_ai[1] == 0.0f) {
            int32_t t = tr_npc_expert_mode(sim) ? 960 : 840;
            proj->local_ai[1] = 1.0f;
            if (!pl->creative_god_mode) {
                int rc = tr_player_add_buff(sim, pl, 145, t, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (len < 20.0f) {
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
