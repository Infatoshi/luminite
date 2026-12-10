/* Exact port of Projectile.VanillaAI aiStyle 97 (Money Trough / flying
 * piggy bank 525). Oracle: Projectile.cs 25281-25351. Kill has no type-525
 * visual arm (50708-57042).
 */

#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"

#include <math.h>

int tr_projectile_style097_supported_type(int32_t type)
{
    return type == 525;
}

int tr_projectile_ai_style_097(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_tick_player_t *pl;
    float num824 = 4.0f;
    float fc;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_097 has no sim");
    if (!tr_projectile_style097_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_097 type=%d Projectile.cs 25281",
                                (int)proj->type);
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_097 owner Projectile.cs 25336");

    /* Projectile.cs 25282-25311: ping-pong frames 0-4-0, four ticks each. */
    proj->frame_counter++;
    fc = (float)proj->frame_counter;
    if (fc < num824 * 1.0f)
        proj->frame = 0;
    else if (fc < num824 * 2.0f)
        proj->frame = 1;
    else if (fc < num824 * 3.0f)
        proj->frame = 2;
    else if (fc < num824 * 4.0f)
        proj->frame = 3;
    else if (fc < num824 * 5.0f)
        proj->frame = 4;
    else if (fc < num824 * 6.0f)
        proj->frame = 3;
    else if (fc < num824 * 7.0f)
        proj->frame = 2;
    else if (fc < num824 * 8.0f)
        proj->frame = 1;
    else {
        proj->frame_counter = 0;
        proj->frame = 0;
    }

    /* Main.CurrentFrameFlags.HadAnActiveInteractibleProjectile = true
     * (Projectile.cs 25313); Player.UpdateNearbyInteractibleProjectilesList
     * reads it. */
    sim->had_active_interactible_projectile = 1;

    /* Projectile.cs 25314-25323: one trough per owner, the older one dies. */
    if (proj->owner == sim->world.my_player) {
        int32_t me = (int32_t)(proj - sim->projectiles), k;

        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *o = &sim->projectiles[k];

            if (k == me || !o->active || o->owner != proj->owner || o->type != proj->type)
                continue;
            rc = tr_projectile_kill(sim, proj->time_left >= o->time_left ? o : proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 25325-25341. */
        if ((double)(float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                         + proj->velocity.y * proj->velocity.y))
            < 0.1) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            proj->ai[0] = 1.0f;
            proj->ai[1] = 45.0f;
            return TR_TICK_OK;
        }
        proj->velocity.x *= 0.94f;
        proj->velocity.y *= 0.94f;
        proj->direction = proj->velocity.x < 0.0f ? -1 : 1;
        proj->sprite_direction = proj->direction;
        return TR_TICK_OK;
    }

    /* Projectile.cs 25343-25350: bob around the owner. */
    pl = &sim->players[proj->owner];
    proj->direction = (pl->position.x + (float)(pl->width / 2)
                       < proj->position.x + (float)(proj->width / 2))
                          ? -1
                          : 1;
    proj->sprite_direction = proj->direction;
    proj->ai[1] += 1.0f;
    if (proj->ai[1] > 0.0f)
        proj->velocity.y -= 0.005f;
    else
        proj->velocity.y += 0.005f;
    if (proj->ai[1] >= 90.0f)
        proj->ai[1] *= -1.0f;
    return TR_TICK_OK;
}
