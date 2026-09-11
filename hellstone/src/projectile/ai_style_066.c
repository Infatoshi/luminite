/* Exact port of Projectile.VanillaAI aiStyle 66 (Optic Staff / Deadly Sphere).
 * Oracle: Projectile.cs 22473-22935, AI_066_TryInterceptingTarget 29823-29854.
 * Census: Retanimini 387, Spazmamini 388, DeadlySphere 533.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style66_types[] = { 387, 388, 533 };

int tr_projectile_style066_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style66_types) / sizeof(k_style66_types[0]); i++) {
        if (k_style66_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_066(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 66 has no sim");
    if (!tr_projectile_style066_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 66 type=%d Projectile.cs 22473",
                                (int)proj->type);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 66 body Projectile.cs 22473");
}
