/* Exact port of Projectile.VanillaAI aiStyle 110: the Nurse's heal bolt 584
 * flying to a hurt town NPC. Oracle: Projectile.cs 26284-26317 (critters
 * lane). Supported type: 584. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style110_supported_type(int32_t type)
{
    return type == 584;
}

static int heal_effect(tr_tick_sim_t *sim, const tr_tick_npc_t *n)
{
    /* NPC.HealEffect -> CombatText.NewText (NPC.cs 58731-58745, CombatText.cs
     * 42): netMode 2 returns before RNG; otherwise only the two Next draws of
     * the text position are live (Main.combatText is presentation). */
    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    (void)tr_rng_next_range(&sim->main_rand, -(int32_t)((double)n->width * 0.5),
                            (int32_t)((double)n->width * 0.5) + 1, 67u);
    (void)tr_rng_next_range(&sim->main_rand, -(int32_t)((double)n->height * 0.5),
                            (int32_t)((double)n->height * 0.5) + 1, 68u);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_110(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t ni;
    tr_tick_npc_t *t;

    if (!tr_projectile_style110_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=110 type=%d Projectile.cs 26284",
                                (int)proj->type);
    if (proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                 + proj->velocity.y * proj->velocity.y));
    ni = tr_f32_to_i32(proj->ai[0]);
    if (ni < 0 || ni >= TR_TICK_SIM_NPC_CAP || ni >= 201)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_110 ai[0] slot Projectile.cs 26289");
    t = &sim->npcs[ni];
    if (t->active && t->town_npc) {
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float dx = t->position.x + (float)(t->width / 2) - cx;
        float dy = t->position.y + (float)(t->height / 2) - cy;
        float num878 = proj->local_ai[1];
        int32_t px = tr_f32_to_i32(proj->position.x), py = tr_f32_to_i32(proj->position.y);
        int32_t tx = tr_f32_to_i32(t->position.x), ty = tr_f32_to_i32(t->position.y);
        int hit = px < tx + t->width && tx < px + proj->width && py < ty + t->height
            && ty < py + proj->height;
        if ((float)sqrt((double)(dx * dx + dy * dy)) < num878 || hit) {
            int32_t num879;
            int rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            num879 = t->life_max - t->life;
            if (num879 > 20)
                num879 = 20;
            if (num879 > 0) {
                t->life += num879;
                return heal_effect(sim, t);
            }
            return TR_TICK_OK;
        } else {
            float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            dx = dx * inv * num878;
            dy = dy * inv * num878;
            if (dy < proj->velocity.y)
                dy = proj->velocity.y;
            dy += 1.0f;
            proj->velocity.x = proj->velocity.x + (dx - proj->velocity.x) * 0.04f;
            proj->velocity.y = proj->velocity.y + (dy - proj->velocity.y) * 0.04f;
            proj->rotation += proj->velocity.x * 0.05f;
        }
        return TR_TICK_OK;
    }
    return tr_projectile_kill(sim, proj);
}
