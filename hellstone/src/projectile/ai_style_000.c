/* Exact port of Projectile.VanillaAI for aiStyle 0.
 * Oracle: Projectile.cs 16716-28822. VanillaAI is `if (aiStyle == 1) ...
 * else if (aiStyle == 195)`. There is no `aiStyle == 0` arm; the method
 * returns with no AI writes. Census / projectile_defaults.c types with
 * aiStyle 0: 0 (None), 457 (PhasicWarpEjector), 458 (PhasicWarpDisc),
 * 832 (StormTigerAttack), 874 (HallowBossDeathAurora), 924
 * (FairyQueenHymn), 925 (StardustPunch).
 *
 * Type 0 is the null projectile: SetDefaults sets active = (Type != 0)
 * (Projectile.cs 648-654). LuminiteTickScenario.RequireProjectileId
 * rejects type <= 0, so type 0 cannot spawn. Types 457/458/832/924/925
 * have no SetDefaults branch and keep the initializer (width/height 0,
 * tileCollide true, timeLeft 3600, neither friendly nor hostile). Type
 * 874 is the only named body (Projectile.cs 7823-7832): 30x30, hostile,
 * timeLeft 210, tileCollide false, ignoreWater, alpha 255, penetrate -1.
 * None of these types appear in VanillaAI, Update dust, or Kill visuals.
 * Unknown types fail closed. Dust, lighting, and sound are absent.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style0_types[] = { 0, 457, 458, 832, 874, 924, 925 };

int tr_projectile_style0_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style0_types) / sizeof(k_style0_types[0]); i++) {
        if (k_style0_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_000(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 0 has no sim");
    if (!tr_projectile_style0_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=0 type=%d Projectile.cs 16716",
                                (int)proj->type);
    }

    /* Projectile.cs 16716-28822. No aiStyle == 0 body. */
    return TR_TICK_OK;
}
