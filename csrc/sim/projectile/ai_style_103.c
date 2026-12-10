/* Exact port of Projectile.VanillaAI aiStyle 103 (stardust marks).
 * Oracle: Projectile.cs 25641-25662. Type 540, the Stardust Pillar's
 * constellation mark; the last mark spawns the NPC in localAI[0]
 * (critters lane). No Kill visual body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"

int tr_projectile_style103_supported_type(int32_t type)
{
    return type == 540;
}

int tr_projectile_ai_style_103(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style103_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_103 type=%d Projectile.cs 25641",
                                (int)proj->type);
    proj->scale = proj->ai[1];
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 30.0f) {
        proj->alpha += 25;
        if (proj->alpha >= 250)
            return tr_projectile_kill(sim, proj);
        return TR_TICK_OK;
    }
    if (!(proj->ai[0] >= 0.0f))
        return TR_TICK_OK;
    proj->alpha -= 25;
    if (proj->alpha < 0) {
        proj->alpha = 0;
        if (proj->local_ai[1] == 0.0f && sim->world.net_mode != 1 && proj->local_ai[0] != 0.0f) {
            int32_t slot = -1;
            proj->local_ai[1] = 1.0f;
            return tr_npc_new(sim, (int32_t)(proj->position.x + (float)(proj->width / 2)),
                              (int32_t)(proj->position.y + (float)proj->height),
                              (int32_t)proj->local_ai[0], 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        }
    }
    return TR_TICK_OK;
}
