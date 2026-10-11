/* Exact port of Projectile.VanillaAI aiStyle 115 (Terrarian beam 604).
 * Oracle: Projectile.cs 26724-26741. Spawned by the Terrarian yoyo (AI_099_2
 * Projectile.cs 48773-48806). No Kill visual arm.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/light.h"
#include "terraria/projectile/projectile.h"

int tr_projectile_style115_supported_type(int32_t type)
{
    return type == 604;
}

int tr_projectile_ai_style_115(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 115 has no sim");
    if (!tr_projectile_style115_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 115 type=%d Projectile.cs 26724",
                                (int)proj->type);
    rc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                          proj->position.y + (float)(proj->height / 2), 0.075f, 0.3f, 0.15f);
    if (rc != TR_TICK_OK)
        return rc;
    proj->velocity.x *= 0.985f;
    proj->velocity.y *= 0.985f;
    proj->rotation += proj->velocity.x * 0.2f;
    if (proj->velocity.x > 0.0f)
        proj->rotation += 0.08f;
    else
        proj->rotation -= 0.08f;
    proj->ai[1] += 1.0f;
    if (proj->ai[1] > 30.0f) {
        proj->alpha += 10;
        if (proj->alpha >= 255) {
            proj->alpha = 255;
            return tr_projectile_kill(sim, proj);
        }
    }
    return TR_TICK_OK;
}
