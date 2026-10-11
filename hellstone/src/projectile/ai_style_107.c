/* Exact port of Projectile.VanillaAI aiStyle 107 (homing spheres).
 * Oracle: Projectile.cs 25834-25932. Type 575, the Flow Invader's nebula
 * sphere (critters lane). Type 596 fails closed. Lighting is presentation.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

int tr_projectile_style107_supported_type(int32_t type)
{
    return type == 575;
}

int tr_projectile_ai_style_107(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num858 = 10.0f, num859 = 5.0f, num860 = 40.0f;
    int32_t num866;

    if (!tr_projectile_style107_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_107 type=%d Projectile.cs 25856",
                                (int)proj->type);
    /* Projectile.cs 25838-25854. */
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
    {
        /* Projectile.cs 25854. */
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.5f, 0.1f, 0.3f);
        if (lrc != TR_TICK_OK)
            return lrc;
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
