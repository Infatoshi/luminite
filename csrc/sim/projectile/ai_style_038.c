/* Exact port of Projectile.VanillaAI aiStyle 38 (flame trap 187: spits
 * Flames trap 188 every 6 ticks). Oracle: Projectile.cs 20494-20505.
 * Sound is skipped under dedServ. Unknown types fail closed. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

int tr_projectile_style38_supported_type(int32_t type)
{
    return type == 187;
}

int tr_projectile_ai_style_038(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!tr_projectile_style38_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=38 type=%d Projectile.cs 20494",
                                (int)proj->type);
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 6.0f) {
        int32_t slot = -1;
        int rc;

        proj->ai[0] = 0.0f;
        if (proj->owner != sim->world.my_player)
            return TR_TICK_OK;
        rc = tr_projectile_new(sim, proj->position.x, proj->position.y, proj->velocity.x,
                               proj->velocity.y, 188, proj->damage, proj->knock_back,
                               proj->owner, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
            /* EntitySource_Parent(this): ApplyStatsFromSource
             * (Projectile.TML.cs 143-159). */
            tr_tick_projectile_t *c = &sim->projectiles[slot];
            size_t pk = (size_t)(proj - sim->projectiles);

            c->banner_id_to_respond_to = proj->banner_id_to_respond_to;
            c->original_damage = c->damage;
            c->crit += proj->crit;
            c->armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[slot] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[slot] += sim->proj_original_armor_pen[pk];
        }
    }
    return TR_TICK_OK;
}
