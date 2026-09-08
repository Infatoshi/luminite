/* Exact port of Projectile.VanillaAI aiStyle 58 (ProjAIStyleID.Present).
 * Oracle: Projectile.cs 22010-22036 inline body.
 * Census ai_styles.json projectile style=58.
 *
 * Supported types: 351 (Present). Other types fail closed. SetDefaults
 * (Projectile.cs 4125-4133) sets tileCollide false, so HandleMovement never
 * takes OnTileCollide. Wet, timeLeft, and Kill run through the Update shell.
 * Type 351 has no Kill visual or Item.NewItem arm. Dust and sound are
 * presentation; dedServ skips them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style58_supported_type(int32_t type)
{
    return type == 351;
}

int tr_projectile_ai_style_058(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 58 has no sim");
    if (!tr_projectile_style58_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle 58 type=%d Projectile.cs 22011",
                                (int)proj->type);
    }

    /* Projectile.cs 22012-22014. */
    proj->alpha -= 50;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 22016-22024. */
    if (proj->ai[0] == 0.0f) {
        proj->frame = 0;
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > 30.0f)
            proj->velocity.y += 0.1f;

        if (proj->velocity.y >= 0.0f)
            proj->ai[0] = 1.0f;
    }

    /* Projectile.cs 22026-22033. Not else-if: the same tick can run both. */
    if (proj->ai[0] == 1.0f) {
        proj->frame = 1;
        proj->velocity.y += 0.1f;
        if (proj->velocity.y > 3.0f)
            proj->velocity.y = 3.0f;

        proj->velocity.x *= 0.99f;
    }

    /* Projectile.cs 22035. 1.57f is the C# literal, not PI/2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 1.57f;
    return TR_TICK_OK;
}
