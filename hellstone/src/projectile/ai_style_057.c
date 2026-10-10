/* Exact port of Projectile.VanillaAI aiStyle 57 (NorthPoleSpear).
 * Oracle: Projectile.cs 21978-22010 inline body. Kill 53761-53771.
 * Census ai_styles.json projectile style=57 type 343.
 *
 * Supported type: 343 (North Pole spear). Snowflake shards (type 344) are
 * spawned through the shared NewProjectile helper; they are aiStyle 1 and
 * are not updated in this phase. Dust.NewDust is real;
 * PlaySound is skipped under Main.dedServ.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style57_supported_type(int32_t type)
{
    return type == 343;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 78. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int spawn_snowflake(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t slot;
    int32_t damage;
    float knock_back;
    float ai1;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 22007. GetProjectileSource_FromThis is EntitySource_Parent.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    damage = tr_f32_to_i32((float)proj->damage * 0.7f);
    knock_back = proj->knock_back * 0.55f;
    ai1 = (float)tr_rng_next_max(&sim->main_rand, 3, 22007u);
    rc = tr_projectile_new(sim, center_x(proj), center_y(proj), 0.0f, 0.0f,
                           344, damage, knock_back, proj->owner, 0.0f, ai1,
                           0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 57 NewProjectile slot %d Projectile.cs 22007",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_057_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t num459;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 57 Kill has no sim");
    if (!tr_projectile_style57_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 57 type=%d Projectile.cs 53761",
                                (int)proj->type);
    }

    /* Projectile.cs 53761-53771. PlaySound skipped under dedServ. */
    for (num459 = 4; num459 < 31; num459++) {
        float num460 = proj->old_velocity.x * (30.0f / (float)num459);
        float num461 = proj->old_velocity.y * (30.0f / (float)num459);
        int32_t ds;

        rc = tr_npc_dust_new(sim, proj->old_position.x - num460, proj->old_position.y - num461,
                             8, 8, 197, proj->old_velocity.x, proj->old_velocity.y, 100, 0, 0, 0,
                             0, 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_057(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num497;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 57 has no sim");
    if (!tr_projectile_style57_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 57 type=%d Projectile.cs 21979",
                                (int)proj->type);
    }

    /* Projectile.cs 21980-21988. Gravity after the ai[0] delay. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        proj->ai[0] = 30.0f;
        proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        proj->velocity.x *= 0.995f;
    }

    /* Projectile.cs 21990. 1.57f, not PiOver2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + 1.57f;
    proj->alpha -= 50;
    if (proj->alpha < 0)
        proj->alpha = 0;

    /* Projectile.cs 21995-22009. Snowflake spawn is owner-local. */
    if (proj->owner == sim->world.my_player) {
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = (float)tr_rng_next_max(&sim->main_rand, 7, 21997u);
        proj->local_ai[0] += 1.0f;
        num497 = 8;
        if (proj->local_ai[1] > 0.0f)
            num497 += tr_f32_to_i32(proj->local_ai[1]);
        if (proj->local_ai[0] >= (float)num497) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = -1.0f;
            rc = spawn_snowflake(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
