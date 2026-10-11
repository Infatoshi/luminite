/* Exact port of Projectile.VanillaAI aiStyle 107 (homing spheres).
 * Oracle: Projectile.cs 25834-25932. Type 575, the Flow Invader's nebula
 * sphere (with its light), and type 596, the Desert Spirit's curse orb
 * (critters lane).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"

#include <math.h>
#include <string.h>

int tr_projectile_style107_supported_type(int32_t type)
{
    return type == 575 || type == 596;
}

static void normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. */
    float val = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * val;
    *oy = y * val;
}

static int style107_596(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *stop)
{
    /* Projectile.cs 25856-25911. */
    float num861 = 0.5f;
    float k;
    int rc;
    *stop = 0;
    if (proj->time_left < 120)
        num861 = 1.1f;
    if (proj->time_left < 60)
        num861 = 1.6f;
    proj->ai[1] += 1.0f;
    for (k = 0.0f; k < 3.0f; k += 1.0f) {
        int32_t ds = 6000;
        float cx, cy, a, dx, dy, nx, ny;
        tr_tick_vec2_t r, dp;
        if (tr_rng_next_max(&sim->main_rand, 3, 25883u) != 0) {
            *stop = 1; /* return from AI: no homing this tick */
            return TR_TICK_OK;
        }
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 27, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        a = k * 6.28318548f / 3.0f + proj->ai[1];
        r = tr_rotated_by(0.0f, 1.0f, (double)a);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + r.x * 10.0f, cy + r.y * 10.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &dp.x, &dp.y);
        if (rc != TR_TICK_OK)
            return rc;
        dx = cx - dp.x; /* DirectionFrom */
        dy = cy - dp.y;
        normalize(dx, dy, &nx, &ny);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx, ny);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", num861);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->time_left < 4) {
        int32_t n;
        float cx, cy;
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 60;
        proj->height = 60;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
        proj->damage = tr_npc_expert_mode(sim) ? 22 : 30;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        for (n = 0; n < 10; n++) {
            int32_t ds = 6000;
            int32_t dt = tr_rng_next_max(&sim->main_rand, 2, 25904u) == 0 ? 27 : 6;
            tr_tick_vec2_t dp;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &dp.x, &dp.y);
            if (rc != TR_TICK_OK)
                return rc;
            if (dp.x != cx || dp.y != cy) {
                float nx, ny;
                normalize(dp.x - cx, dp.y - cy, &nx, &ny); /* DirectionTo */
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * 3.0f, ny * 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_107(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num858 = 10.0f, num859 = 5.0f, num860 = 40.0f;
    int32_t num866;

    if (!tr_projectile_style107_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_107 type=%d Projectile.cs 25856",
                                (int)proj->type);
    if (proj->type == 596)
        num859 = 7.5f;
    /* Projectile.cs 25838-25854 (575) / 25859-25871 (596). */
    if (proj->time_left > 30 && proj->alpha > 0)
        proj->alpha -= 25;
    if (proj->time_left > 30 && proj->alpha < 128) {
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        if (tr_collision_solid_collision(&ctx, pos, proj->width, proj->height))
            proj->alpha = 128;
    }
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (++proj->frame_counter > 4) {
        proj->frame_counter = 0;
        if (++proj->frame >= 4)
            proj->frame = 0;
    }
    if (proj->type == 575) {
        /* Projectile.cs 25854: Lighting.AddLight(Center, 0.5, 0.1, 0.3). */
        int lrc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                                   proj->position.y + (float)(proj->height / 2), 0.5f, 0.1f, 0.3f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 596) {
        int stop = 0;
        int rc = style107_596(sim, proj, &stop);
        if (rc != TR_TICK_OK || stop)
            return rc;
    }

    /* Projectile.cs 25914-25931. */
    num866 = (int32_t)proj->ai[0];
    if (num866 >= 0 && num866 < sim->player_count && num866 < 255
        && sim->players[num866].active && !sim->players[num866].dead) {
        const tr_tick_player_t *pl = &sim->players[num866];
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float dx = pl->position.x + (float)(pl->width / 2) - cx;
        float dy = pl->position.y + (float)(pl->height / 2) - cy;
        if ((float)sqrt((double)(dx * dx + dy * dy)) > num860) {
            float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            float vx = dx * inv, vy = dy * inv, r = 1.0f / num858;
            if (vx != vx || vy != vy) {
                vx = 0.0f;
                vy = 1.0f;
            }
            /* FNA Vector2 / float multiplies by 1 / divider. */
            proj->velocity.x = (proj->velocity.x * (num858 - 1.0f) + vx * num859) * r;
            proj->velocity.y = (proj->velocity.y * (num858 - 1.0f) + vy * num859) * r;
        }
    } else {
        if (proj->time_left > 30)
            proj->time_left = 30;
        if (proj->ai[0] != -1.0f) {
            proj->ai[0] = -1.0f;
            proj->net_update = 1;
        }
    }
    return TR_TICK_OK;
}
