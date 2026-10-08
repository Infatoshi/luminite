/* Exact port of Projectile.VanillaAI aiStyle 82 (Phantasmal Eye).
 * Oracle: Projectile.cs 23832-23915. Type 452, the Moon Lord hand's eye
 * (critters lane). Kill: Projectile.cs 52680-52708.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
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
    }
    return TR_TICK_OK;
}
