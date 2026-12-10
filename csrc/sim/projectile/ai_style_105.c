/* Exact port of Projectile.VanillaAI aiStyle 105 (spore minion).
 * Oracle: Projectile.cs 25690-25808 inline body. Census projectile
 * style=105: SporeTrap 567, SporeTrap2 568 (Player.SporeSac). Both types
 * share one arm. No Main.rand. Lighting.AddLight is skipped under
 * Main.dedServ. Unknown types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style105_types[] = { 567, 568 };

int tr_projectile_style105_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style105_types) / sizeof(k_style105_types[0]); i++) {
        if (k_style105_types[i] == type)
            return 1;
    }
    return 0;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

int tr_projectile_ai_style_105(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_tick_player_t *owner_player;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 105 has no sim");
    if (!tr_projectile_style105_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 105 type=%d Projectile.cs 25690",
                                (int)proj->type);
    }

    /* Projectile.cs 25691-25706. */
    {
        float num849 = 1.0f - (float)proj->alpha / 255.0f;
        num849 *= proj->scale;
        rc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                              proj->position.y + (float)(proj->height / 2),
                              0.2f * num849, 0.275f * num849, 0.075f * num849);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 90.0f)
        proj->local_ai[0] *= -1.0f;

    if (proj->local_ai[0] >= 0.0f)
        proj->scale += 0.003f;
    else
        proj->scale -= 0.003f;

    proj->rotation += 0.0025f * proj->scale;
    {
        float num850 = 1.0f;
        float num851 = 1.0f;
        if (proj->identity % 6 == 0)
            num851 *= -1.0f;

        if (proj->identity % 6 == 1)
            num850 *= -1.0f;

        if (proj->identity % 6 == 2) {
            num851 *= -1.0f;
            num850 *= -1.0f;
        }

        if (proj->identity % 6 == 3)
            num851 = 0.0f;

        if (proj->identity % 6 == 4)
            num850 = 0.0f;

        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] > 60.0f)
            proj->local_ai[1] = -180.0f;

        if (proj->local_ai[1] >= -60.0f) {
            proj->velocity.x += 0.002f * num851;
            proj->velocity.y += 0.002f * num850;
        } else {
            proj->velocity.x -= 0.002f * num851;
            proj->velocity.y -= 0.002f * num850;
        }
    }

    /* Projectile.cs 25718-25758. */
    {
        int32_t oi = proj->owner;
        if (oi < 0 || oi >= TR_TICK_SIM_PLAYER_CAP)
            oi = 0;
        owner_player = &sim->players[oi];
    }
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 5400.0f) {
        proj->damage = 0;
        proj->ai[1] = 1.0f;
        if (proj->alpha < 255) {
            proj->alpha += 5;
            if (proj->alpha > 255)
                proj->alpha = 255;
        } else if (proj->owner == sim->world.my_player) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        float dx = proj->position.x + (float)(proj->width / 2)
            - (owner_player->position.x + (float)(owner_player->width / 2));
        float dy = proj->position.y + (float)(proj->height / 2)
            - (owner_player->position.y + (float)(owner_player->height / 2));
        float num852 = (float)sqrt((double)(dx * dx + dy * dy)) / 100.0f;
        if (num852 > 4.0f)
            num852 *= 1.1f;

        if (num852 > 5.0f)
            num852 *= 1.2f;

        if (num852 > 6.0f)
            num852 *= 1.3f;

        if (num852 > 7.0f)
            num852 *= 1.4f;

        if (num852 > 8.0f)
            num852 *= 1.5f;

        if (num852 > 9.0f)
            num852 *= 1.6f;

        if (num852 > 10.0f)
            num852 *= 1.7f;

        if (!owner_player->spore_sac)
            num852 += 100.0f;

        proj->ai[0] += num852;
        if (proj->alpha > 50) {
            proj->alpha -= 10;
            if (proj->alpha < 50)
                proj->alpha = 50;
        }
    }

    /* Projectile.cs 25760-25807: nearest chaseable NPC, then home in. */
    {
        int found = 0;
        tr_tick_vec2_t target;
        float best = 340.0f;
        int32_t n = sim->npc_count;
        if (n > 200)
            n = 200;
        target.x = 0.0f;
        target.y = 0.0f;
        {
            int32_t i;
            for (i = 0; i < n; i++) {
                const tr_tick_npc_t *npc = &sim->npcs[i];
                float num855, num856, num857;
                if (!npc_can_be_chased(npc))
                    continue;
                num855 = npc->position.x + (float)(npc->width / 2);
                num856 = npc->position.y + (float)(npc->height / 2);
                num857 = fabsf(proj->position.x + (float)(proj->width / 2) - num855)
                    + fabsf(proj->position.y + (float)(proj->height / 2) - num856);
                if (num857 < best) {
                    best = num857;
                    target.x = num855;
                    target.y = num856;
                    found = 1;
                }
            }
        }

        if (found) {
            /* Vector2.Normalize then *4f, and FNA Vector2 / 41f multiplies by
             * 1f / 41f (FNA Vector2.cs). Projectile.cs 25801-25803. */
            float vx = target.x - (proj->position.x + (float)(proj->width / 2));
            float vy = target.y - (proj->position.y + (float)(proj->height / 2));
            float val = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            float inv41 = 1.0f / 41.0f;
            vx *= val;
            vy *= val;
            vx *= 4.0f;
            vy *= 4.0f;
            proj->velocity.x = (proj->velocity.x * 40.0f + vx) * inv41;
            proj->velocity.y = (proj->velocity.y * 40.0f + vy) * inv41;
        } else {
            float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                             + proj->velocity.y * proj->velocity.y));
            /* (double)velocity.Length() > 0.2 (Projectile.cs 25805). */
            if ((double)len > 0.2) {
                proj->velocity.x *= 0.98f;
                proj->velocity.y *= 0.98f;
            }
        }
    }
    return TR_TICK_OK;
}
