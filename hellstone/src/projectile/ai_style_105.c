/* Exact port of Projectile.VanillaAI aiStyle 105 (Spore Sac cloud).
 * Oracle: Projectile.cs 25690-25808 inline body, Kill 52673-52679.
 * Census ai_styles.json projectile style=105: SporeCloud 567, SporeCloud2
 * 568. Unknown types fail closed. Lighting is presentation and skipped
 * under Main.dedServ. No Main.rand in the AI body; the Kill spore-gas
 * spawn draws Main.rand three times (52674-52678).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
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

int tr_projectile_ai_style_105(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num850;
    float num851;
    tr_tick_player_t *pl;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 105 has no sim");
    if (!tr_projectile_style105_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 105 type=%d Projectile.cs 25690",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "projectile owner out of range Projectile.cs 25690");
    pl = &sim->players[proj->owner];

    /* Projectile.cs 25691-25693 (lighting is presentation). */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 90.0f)
        proj->local_ai[0] *= -1.0f;

    /* Projectile.cs 25696-25699. */
    if (proj->local_ai[0] >= 0.0f)
        proj->scale += 0.003f;
    else
        proj->scale -= 0.003f;

    /* Projectile.cs 25701. */
    proj->rotation += 0.0025f * proj->scale;

    /* Projectile.cs 25702-25716. */
    num850 = 1.0f;
    num851 = 1.0f;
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

    /* Projectile.cs 25718-25730. */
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

    /* Projectile.cs 25732-25746. */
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
        /* Projectile.cs 25748-25772. */
        float dx = (proj->position.x + (float)(proj->width / 2))
            - (pl->position.x + (float)(pl->width / 2));
        float dy = (proj->position.y + (float)(proj->height / 2))
            - (pl->position.y + (float)(pl->height / 2));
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

        if (!pl->spore_sac)
            num852 += 100.0f;

        proj->ai[0] += num852;
        if (proj->alpha > 50) {
            proj->alpha -= 10;
            if (proj->alpha < 50)
                proj->alpha = 50;
        }
    }

    {
        /* Projectile.cs 25774-25807: drift toward the nearest chaseable
         * NPC (manhattan distance < 340). NPC.CanBeChasedBy(this).
         * NPC.cs 73489. */
        int chase = 0;
        float tx = 0.0f;
        float ty = 0.0f;
        float best = 340.0f;
        int32_t i;

        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *npc = &sim->npcs[i];

            if (npc->active && npc->chaseable && npc->life_max > 5
                && !npc->dont_take_damage && !npc->friendly && !npc->immortal) {
                float nx = npc->position.x + (float)(npc->width / 2);
                float ny = npc->position.y + (float)(npc->height / 2);
                float nd = fabsf(proj->position.x + (float)(proj->width / 2) - nx)
                    + fabsf(proj->position.y + (float)(proj->height / 2) - ny);

                if (nd < best) {
                    best = nd;
                    tx = nx;
                    ty = ny;
                    chase = 1;
                }
            }
        }

        if (chase) {
            float vx = tx - (proj->position.x + (float)(proj->width / 2));
            float vy = ty - (proj->position.y + (float)(proj->height / 2));
            float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));

            vx *= inv * 4.0f;
            vy *= inv * 4.0f;
            proj->velocity.x = (proj->velocity.x * 40.0f + vx) / 41.0f;
            proj->velocity.y = (proj->velocity.y * 40.0f + vy) / 41.0f;
        } else if ((double)sqrt((double)(proj->velocity.x * proj->velocity.x
                                         + proj->velocity.y * proj->velocity.y)) > 0.2) {
            proj->velocity.x *= 0.98f;
            proj->velocity.y *= 0.98f;
        }
    }
    return TR_TICK_OK;
}
