/* Exact port of Projectile.VanillaAI aiStyle 108.
 * Oracle: Projectile.cs 25934-26247. Census: VortexVortexLightning 578,
 * VortexVortexPortal 579, BloodNautilusTears 813.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style108_types[] = { 578, 579, 813 };

int tr_projectile_style108_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style108_types) / sizeof(k_style108_types[0]); i++) {
        if (k_style108_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_108(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 108 has no sim");
    if (!tr_projectile_style108_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 108 type=%d Projectile.cs 25934",
                                (int)proj->type);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 108 body Projectile.cs 25934");
}
