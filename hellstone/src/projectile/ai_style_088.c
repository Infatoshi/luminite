/* Exact port of Projectile.VanillaAI aiStyle 88 (cultist / vortex lightning).
 * Oracle: Projectile.cs 24468-24747. Census: CultistBossLightningOrb 465,
 * CultistBossLightningOrbArc 466, VortexLightning 580.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style88_types[] = { 465, 466, 580 };

int tr_projectile_style088_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style88_types) / sizeof(k_style88_types[0]); i++) {
        if (k_style88_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_088_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    (void)last;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 collide has no sim");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented OnTileCollide type=%d Projectile.cs 14377",
                            (int)proj->type);
}

int tr_projectile_ai_style_088_trailing_mode1(tr_tick_sim_t *sim,
                                              tr_tick_projectile_t *proj,
                                              int32_t slot)
{
    (void)slot;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 trail has no sim");
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented TrailingMode=1 Projectile.cs 13379");
}

int tr_projectile_ai_style_088(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 has no sim");
    if (!tr_projectile_style088_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 88 type=%d Projectile.cs 24468",
                                (int)proj->type);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 88 body Projectile.cs 24468");
}
