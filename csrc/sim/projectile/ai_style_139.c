/* Exact port of Projectile.VanillaAI aiStyle 139
 * (ProjAIStyleID.DD2ExplosiveTrapExplosion).
 * Oracle: Projectile.cs 28650-28653 dispatch and
 * AI_139_ExplosiveTrapExplosion at 49780-49801. Census ai_styles.json
 * projectile style=139 types 694, 695, 696.
 *
 * The body ramps alpha, latches localAI[0], advances frameCounter every
 * 3 ticks, then Kill when frame reaches Main.projFrames[type] (4 for
 * 694/695, 5 for 696). PlotTileLine / DelegateMethods.CastLightOpen is
 * Lighting.AddLight; TerraRL_Headless returns before any engine write
 * (Lighting.cs 178) and there is no RNG. Dust and sound are absent.
 * Unknown types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/tables/proj_sets.h"

static const int32_t k_style139_types[] = { 694, 695, 696 };

int tr_projectile_style139_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style139_types) / sizeof(k_style139_types[0]); i++) {
        if (k_style139_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_139(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    int32_t num2;
    int rc;

    /* Projectile.cs 49780-49801. */
    if (!tr_projectile_style139_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_139 type=%d Projectile.cs 49780",
                                (int)proj->type);
    }

    num = tr_proj_sets_main_proj_frames(proj->type);
    if (num < 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_139 projFrames=%d Projectile.cs 49782",
                                (int)num);
    }
    num2 = 3;
    proj->alpha -= 25;
    if (proj->alpha < 0)
        proj->alpha = 0;

    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    proj->frame_counter++;
    if (proj->frame_counter >= num2) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= num) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    }

    /* DelegateMethods.v3_1 = (1.3, 0.9, 0.2), Utils.PlotTileLine(Top,
     * Bottom, 2f, CastLightOpen). Projectile.cs 49799-49800. */
    {
        float tx = proj->position.x + (float)(proj->width / 2);

        return tr_cast_light_line(sim, tx, proj->position.y, tx,
                                  proj->position.y + (float)proj->height, 2.0f, 1.3f, 0.9f, 0.2f,
                                  1);
    }
}
