/* Exact port of Projectile.VanillaAI aiStyle 101 (attached laser segments).
 * Oracle: Projectile.cs 25389-25433; SetDefaults type 591 at 5998-6007.
 *
 * Supported types: 591 (MinecartMechLaser, Player.CastSuperCartLaser via
 * Mount.cs 3971) and 536 (Medusa ray, attached to its 535 head).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style101_supported_type(int32_t type)
{
    return type == 591 || type == 536;
}

static int32_t sign_f(float v)
{
    /* Math.Sign(float). */
    return v > 0.0f ? 1 : (v < 0.0f ? -1 : 0);
}

int tr_projectile_ai_style_101(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num829 = 20.0f;
    int32_t num830;
    const tr_tick_player_t *target;
    const tr_tick_player_t *own;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 101 has no sim");
    if (!tr_projectile_style101_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 101 type=%d Projectile.cs 25389",
                                (int)proj->type);
    /* Projectile.cs 25390-25392: MathHelper.Lerp(0, 255, localAI[0] / 20). */
    proj->local_ai[0] += 1.0f;
    proj->alpha = (int32_t)(0.0f + (255.0f - 0.0f) * (proj->local_ai[0] / num829));
    num830 = (int32_t)proj->ai[0];
    if (proj->type == 536) {
        /* Projectile.cs 25420-25426 (num832 == 0, num831 == 535). */
        const tr_tick_projectile_t *head;

        if (proj->local_ai[0] >= num829 || num830 < 0 || num830 > 1000
            || num830 >= TR_TICK_SIM_PROJECTILE_CAP || !sim->projectiles[num830].active
            || sim->projectiles[num830].type != 535)
            return tr_projectile_kill(sim, proj);
        head = &sim->projectiles[num830];
        /* Center = head.Center - velocity (Entity.Center setter, integer halves). */
        proj->position.x = (head->position.x + (float)(head->width / 2) - proj->velocity.x)
            - (float)(proj->width / 2);
        proj->position.y = (head->position.y + (float)(head->height / 2) - proj->velocity.y)
            - (float)(proj->height / 2);
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            + (float)3.14159265358979323846 / 2.0f;
        return TR_TICK_OK;
    }
    /* Projectile.cs 25406-25419 (num832 == 1). */
    if (proj->local_ai[0] >= num829 || num830 < 0 || num830 > 255 || num830 >= sim->player_count
        || !sim->players[num830].active || sim->players[num830].dead)
        return tr_projectile_kill(sim, proj);
    if (proj->owner < 0 || proj->owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_101 owner=%d Projectile.cs 25413",
                                (int)proj->owner);
    target = &sim->players[num830];
    own = &sim->players[proj->owner];
    proj->position.x -= proj->velocity.x;
    proj->position.y -= proj->velocity.y;
    proj->position.x += own->position.x - own->old_position.x;
    proj->position.y += own->position.y - own->old_position.y;
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + (float)3.14159265358979323846 / 2.0f;
    if (sign_f(proj->velocity.x) != sign_f(target->velocity.x) && target->velocity.x != 0.0f)
        return tr_projectile_kill(sim, proj);
    /* Projectile.cs 25432. */
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + (float)3.14159265358979323846 / 2.0f;
    return TR_TICK_OK;
}
