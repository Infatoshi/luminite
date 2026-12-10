/* Exact port of Projectile.VanillaAI aiStyle 104 (Ancient Doom 565).
 * Oracle: Projectile.cs 25663-25694. Unknown types fail closed. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

int tr_projectile_style104_supported_type(int32_t type)
{
    return type == 565;
}

int tr_projectile_ai_style_104(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style104_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=104 type=%d Projectile.cs 25663",
                                (int)proj->type);
    if (proj->ai[0] == 1.0f) {
        proj->scale *= 0.995f;
        proj->alpha += 3;
        if (proj->alpha >= 250) {
            int rc = tr_projectile_kill(sim, proj); /* the body runs on */

            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->scale *= 1.01f;
        proj->alpha -= 7;
        if (proj->alpha < 0) {
            proj->alpha = 0;
            proj->ai[0] = 1.0f;
        }
    }
    if (++proj->frame_counter > 6) {
        proj->frame_counter = 0;
        if (++proj->frame > 3)
            proj->frame = 0;
    }
    proj->velocity.y -= 0.03f;
    proj->velocity.x *= 0.97f;
    return TR_TICK_OK;
}
