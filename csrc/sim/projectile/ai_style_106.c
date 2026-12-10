/* Exact port of Projectile.VanillaAI aiStyle 106 (spore gas).
 * Oracle: Projectile.cs 25809-25833 inline body. Census projectile
 * style=106: SporeGas 569, SporeGas2 570, SporeGas3 571. All three types
 * share one arm. Unknown types fail closed. No Main.rand. Lighting and
 * sound are skipped under Main.dedServ. Kill has no type-local visual
 * body (Projectile.cs 50708).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style106_types[] = { 569, 570, 571 };

int tr_projectile_style106_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style106_types) / sizeof(k_style106_types[0]); i++) {
        if (k_style106_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_106(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 106 has no sim");
    if (!tr_projectile_style106_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 106 type=%d Projectile.cs 25809",
                                (int)proj->type);
    }

    /* Projectile.cs 25810-25815. */
    proj->rotation += proj->velocity.x * 0.02f;
    if (proj->velocity.x < 0.0f)
        proj->rotation -= fabsf(proj->velocity.y) * 0.02f;
    else
        proj->rotation += fabsf(proj->velocity.y) * 0.02f;

    /* Projectile.cs 25816. */
    proj->velocity.x *= 0.98f;
    proj->velocity.y *= 0.98f;

    /* Projectile.cs 25817-25832. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 60.0f) {
        if (proj->alpha < 255) {
            proj->alpha += 5;
            if (proj->alpha > 255)
                proj->alpha = 255;
        } else if (proj->owner == sim->world.my_player) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->alpha > 80) {
        proj->alpha -= 30;
        if (proj->alpha < 80)
            proj->alpha = 80;
    }
    return TR_TICK_OK;
}
