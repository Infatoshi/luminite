/* Exact port of Projectile.VanillaAI aiStyle 41 (ProjAIStyleID.FlowerPetal).
 * Oracle: Projectile.cs 20745-20753 inline body. Census ai_styles.json
 * projectile style=41, type 221 Flower Petal.
 *
 * Supported type: 221. Other types fail closed. The body is the first-tick
 * localAI[0] frame pick (Main.rand.Next(3)) and rotation from velocity.X.
 * tileCollide is false and ignoreWater is true on SetDefaults; wet and
 * OnTileCollide stay in the Update shell. Dust and sound are absent here
 * and skipped under Main.dedServ on Kill.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <stddef.h>

static const int32_t k_style41_types[] = { 221 };

int tr_projectile_style41_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style41_types) / sizeof(k_style41_types[0]); i++) {
        if (k_style41_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_041(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 41 has no sim");
    if (!tr_projectile_style41_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 41 type=%d Projectile.cs 20746",
                                (int)proj->type);
    }

    /* Projectile.cs 20747-20752. */
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        proj->frame = tr_rng_next_max(&sim->main_rand, 3, 20749u);
    }
    proj->rotation += proj->velocity.x * 0.01f;
    return TR_TICK_OK;
}
