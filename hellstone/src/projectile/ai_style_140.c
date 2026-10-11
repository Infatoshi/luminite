/* Exact port of Projectile.AI_140_MonkStaffT1 for Sky Dragon's Fury 707.
 * Oracle: Projectile.cs 28654 dispatch, body 49803-50023. Type 697 (Sleepy
 * Octopod) stays fail-closed. Lighting and sound are presentation.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/world/dust_update.h"

#include <math.h>

int tr_projectile_style140_supported_type(int32_t type)
{
    return type == 707;
}

static float nf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

int tr_projectile_ai_style_140(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const float pi = 3.14159274f;
    float num = 50.0f, num2 = 2.0f, num3 = 20.0f, num4 = -pi / 4.0f;
    tr_tick_player_t *pl;
    tr_tick_vec2_t vector;
    float v2x = 0.0f, v2y = 0.0f, num12 = 1.0f, num14, base, cx, cy, v4x, v4y, v5x, v5y, v6x,
          v6y, c, s;
    int32_t num11, j;
    int flag2;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_140 has no sim");
    if (!tr_projectile_style140_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_140 type=%d Projectile.cs 49803",
                                (int)proj->type);
    pl = &sim->players[proj->owner];
    rc = tr_projectile_held_point(sim, pl, &vector);
    if (rc != TR_TICK_OK)
        return rc;
    if (pl->dead)
        return tr_projectile_kill(sim, proj);

    /* Projectile.cs 49879-49953. */
    /* Lighting.AddLight(player.Center, 0.75, 0.9, 1.15). Projectile.cs 49888. */
    rc = tr_light_add_center(sim, pl->position.x, pl->position.y, pl->width, pl->height, 0.75f, 0.9f, 1.15f);
    if (rc != TR_TICK_OK)
        return rc;
    num11 = proj->velocity.x > 0.0f ? 1 : proj->velocity.x < 0.0f ? -1 : 0;
    proj->velocity.x = (float)num11;
    proj->velocity.y = 0.0f;
    if (proj->ai[0] == 0.0f) {
        proj->rotation = (float)atan2((double)(0.0f - pl->grav_dir), (double)num11) + num4 + pi;
        if (proj->velocity.x < 0.0f)
            proj->rotation -= pi / 2.0f;
    }
    proj->alpha -= 128;
    if (proj->alpha < 0)
        proj->alpha = 0;
    proj->ai[0] += num12;
    proj->rotation += pi * 2.0f * num2 / num * (float)num11;
    flag2 = proj->ai[0] == (float)(int32_t)(num / 2.0f);
    if (proj->ai[0] >= num || (flag2 && !pl->control_use_item)) {
        /* Kill() does not return; the rest of AI_140 still runs. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        pl->reuse_delay = 2;
    } else if (flag2) {
        tr_tick_vec2_t mw = tr_projectile_mouse_world(sim, pl);
        float dx = mw.x - (pl->position.x + (float)(pl->width / 2));
        float dy = mw.y - (pl->position.y + (float)(pl->height / 2));
        /* Vector2.Normalize. FNA Vector2.cs 712. */
        float nx = dx * (1.0f / (float)sqrt((double)(dx * dx + dy * dy)));
        int32_t num13 = nx > 0.0f ? 1 : -1;

        (void)dy;
        if ((float)num13 != proj->velocity.x) {
            rc = tr_player_change_dir(sim, pl, num13);
            if (rc != TR_TICK_OK)
                return rc;
            proj->velocity.x = (float)num13;
            proj->velocity.y = 0.0f;
            proj->net_update = 1;
            proj->rotation -= pi;
        }
    }
    num14 = proj->rotation - pi / 4.0f * (float)num11;
    base = num14 + (num11 == -1 ? pi : 0.0f);
    c = (float)cos((double)base);
    s = (float)sin((double)base);
    v2x = c * (proj->ai[0] / num) * num3;
    v2y = s * (proj->ai[0] / num) * num3;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    v4x = cx + c * 30.0f;
    v4y = cy + s * 30.0f;
    v5x = (float)cos((double)num14);
    v5y = (float)sin((double)num14);
    {
        double r = (double)(pi / 2.0f * (float)proj->sprite_direction);
        float rc2 = (float)cos(r), rs2 = (float)sin(r);

        v6x = 0.0f + (v5x * rc2 - v5y * rs2);
        v6y = 0.0f + (v5x * rs2 + v5y * rc2);
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 49975u) == 0) {
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f, vx = 0.0f, vy = 0.0f, dx, dy, inv;

        rc = tr_npc_dust_new(sim, v4x - 5.0f, v4y - 5.0f, 10, 10, 31, pl->velocity.x,
                             pl->velocity.y, 150, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        /* DirectionTo(dust.position). Entity.cs 181. */
        dx = px - cx;
        dy = py - cy;
        inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx * inv * 0.1f + vx * 0.1f,
                                  dy * inv * 0.1f + vy * 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (j = 0; j < 4; j++) {
        float num15 = 1.0f, num16 = 1.0f;

        if (j == 1)
            num16 = -1.0f;
        else if (j == 2) {
            num16 = 1.25f;
            num15 = 0.5f;
        } else if (j == 3) {
            num16 = -1.25f;
            num15 = 0.5f;
        }
        if (tr_rng_next_max(&sim->main_rand, 6, 49999u) != 0) {
            int32_t ds = 6000;
            float m;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, 0, 0, 226, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            m = 60.0f + nf(sim, 50001u) * 20.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + v5x * m * num16,
                                      cy + v5y * m * num16);
            if (rc != TR_TICK_OK)
                return rc;
            m = 4.0f + 4.0f * nf(sim, 50002u);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v6x * m * num16 * num15,
                                      v6y * m * num16 * num15);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
            if (ds >= 0 && ds < 6000)
                tr_world_dust_custom_set(sim, ds, TR_DUST_CUSTOM_PROJ); /* customData = this */
            if (tr_rng_next_max(&sim->main_rand, 4, 50008u) == 0) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 50015-50022. Size / 2f is a 0.5 multiply. */
    proj->position.x = vector.x - (float)proj->width * 0.5f;
    proj->position.y = vector.y - (float)proj->height * 0.5f;
    proj->position.x += v2x;
    proj->position.y += v2y;
    proj->sprite_direction = proj->direction;
    proj->time_left = 2;
    rc = tr_player_change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    pl->item_animation = 2;
    pl->item_time = 2;
    pl->item_time_max = 3;
    pl->item_rotation = tr_projectile_wrap_angle(proj->rotation);
    return TR_TICK_OK;
}
