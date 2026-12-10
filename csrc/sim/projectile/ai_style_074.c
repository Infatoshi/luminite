/* Exact port of Projectile.VanillaAI aiStyle 74 (Magical Harp 434). The
 * body only acts once Update's 434 arm has dropped extraUpdates to 1
 * (Projectile.cs 13361-13366); 434's SetDefaults starts it at 100
 * (Projectile.cs 4765-4771). Oracle: Projectile.cs 23357-23366. Unknown
 * types fail closed. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

int tr_projectile_style74_supported_type(int32_t type)
{
    return type == 434;
}

int tr_projectile_ai_style_074(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style74_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=74 type=%d Projectile.cs 23357",
                                (int)proj->type);
    if (proj->extra_updates == 1) {
        proj->local_ai[0] *= proj->local_ai[1];
        proj->local_ai[1] -= 0.001f;
        if ((double)proj->local_ai[0] < 0.01)
            return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
