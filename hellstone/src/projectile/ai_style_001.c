/* Exact port of Projectile.AI_001 for wooden arrow and musket ball.
 * Oracle: Projectile.cs 38211-41241. Census ai_styles.json projectile style=1.
 *
 * Supported types: 1 (wooden arrow), 2 (flaming arrow), 14 (musket ball).
 * Other AI_001 types fail closed. Type 2 has no extra AI_001 arm; its
 * Update dust is screen-culled. Dust, lighting, and sound are presentation;
 * dedServ plus the Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style1_types[] = { 1, 2, 14 };

int tr_projectile_style1_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style1_types) / sizeof(k_style1_types[0]); i++) {
        if (k_style1_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_001(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag3;
    int flag4;
    int flag7;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_001 has no sim");
    if (!tr_projectile_style1_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_001 type=%d Projectile.cs 38211",
                                (int)proj->type);
    }

    /* Projectile.cs 38213-39514: type-specific dust/sound/kill. Types 1, 2,
     * and 14 take none of those branches. */

    /* Projectile.cs 39516-39542. Musket ball alpha fade. */
    if (proj->type == 14) {
        if (proj->alpha > 0)
            proj->alpha -= 15;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 39816-39909. Type 14 is in the flag3=false list. */
    flag3 = 1;
    flag4 = 0;
    if (proj->type == 14)
        flag3 = 0;
    if (flag3)
        proj->ai[0] += 1.0f;

    /* Projectile.cs 39911-41068: type-specific homing, dust, scale. Types 1
     * and 14 skip them and fall through to the default gravity arm. */

    /* Projectile.cs 41069-41108. Default arrow gravity. */
    if (proj->ai[0] >= 15.0f) {
        proj->ai[0] = 15.0f;
        if (flag4)
            proj->velocity.y -= 0.1f;
        else
            proj->velocity.y += 0.1f;
    }

    /* Projectile.cs 41111-41227. Default rotation. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 1.57f;

    /* Projectile.cs 41229-41240. */
    flag7 = 1;
    if (flag7) {
        if (flag4 && proj->velocity.y < -16.0f)
            proj->velocity.y = -16.0f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
    }
    return TR_TICK_OK;
}
