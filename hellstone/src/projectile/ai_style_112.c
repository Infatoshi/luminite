/* Exact port of Projectile.VanillaAI aiStyle 112.
 * Oracle: Projectile.cs 26323-26541. Census: TruffleSpore 590,
 * RainbowCrystalExplosion 644, DandelionSeed 836.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style112_types[] = { 590, 644, 836 };

int tr_projectile_style112_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style112_types) / sizeof(k_style112_types[0]); i++) {
        if (k_style112_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_112(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 112 has no sim");
    if (!tr_projectile_style112_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 112 type=%d Projectile.cs 26323",
                                (int)proj->type);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 112 body Projectile.cs 26323");
}
