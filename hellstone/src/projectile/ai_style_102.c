/* Exact port of Projectile.VanillaAI aiStyle 102.
 * Oracle: Projectile.cs 25436-25640. Census: StardustJellyfishSmall 539,
 * NebulaBolt 573, NebulaEye 574.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style102_types[] = { 539, 573, 574 };

int tr_projectile_style102_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style102_types) / sizeof(k_style102_types[0]); i++) {
        if (k_style102_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_102(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 102 has no sim");
    if (!tr_projectile_style102_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 102 type=%d Projectile.cs 25436",
                                (int)proj->type);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 102 body Projectile.cs 25436");
}
