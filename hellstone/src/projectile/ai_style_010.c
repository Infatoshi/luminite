/* Exact port of Projectile.AI_010 for falling sand / dungeon debris.
 * Oracle: Projectile.cs 41243-41434. Census ai_styles.json projectile style=10.
 *
 * step-v1/projectile[0] does not reach AI_010: UpdateEnchantmentVisuals
 * throws first (Projectile.cs 13552). Keep the body fail-closed until a
 * fixture actually enters VanillaAI with aiStyle 10.
 */

#include "terraria/projectile/projectile_ai.h"

int tr_projectile_ai_style_010(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_010 has no sim");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_010 type=%d Projectile.cs 41243",
                            (int)proj->type);
}
