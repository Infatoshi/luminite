/* Exact port of Projectile.VanillaAI aiStyle 2 (ThrownProjectile).
 * Oracle: Projectile.cs 16721-17154. Census ai_styles.json projectile style=2.
 *
 * Supported types: 3 (Shuriken), 48 (Throwing Knife), 501 (Dr. Man Fly
 * flask). Other style-2 types
 * fail closed. Dust, lighting, and sound are presentation; dedServ plus the
 * Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style2_types[] = { 3, 48, 240, 347, 501 };

int tr_projectile_style2_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style2_types) / sizeof(k_style2_types[0]); i++) {
        if (k_style2_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_002(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num29;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_002 has no sim");
    if (!tr_projectile_style2_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_002 type=%d Projectile.cs 16721",
                                (int)proj->type);
    }

    /* Projectile.cs 16722-16723. */
    if (sim->world.wind_physics)
        proj->velocity.x += sim->world.wind_speed_current
            * sim->world.wind_physics_strength;

    /* Projectile.cs 16725-16758: type 93 dust, 968, 304 localAI. Types 3
     * and 48 take none of those branches. */

    /* Projectile.cs 16760-16763. Type 510 uses a different rotation. */
    proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
        * 0.03f * (float)proj->direction;

    /* Projectile.cs 16765-17147. Types 909, 162, 281, 240, 497, 861, 249,
     * 347, 501, 504/954/979, 69/70/621, 166, 300, 306, 304, 370/371/936
     * are not 3 or 48; they fall through to the default timer. */
    if (proj->type == 240) {
        /* Pirate cannonball. Projectile.cs 16881-16929: muzzle smoke on
         * tick 3. Sound is presentation. */
        int rc;
        int32_t k;
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 16.0f) {
            proj->velocity.y += 0.18f;
            proj->velocity.x *= 0.991f;
        }
        vx = proj->velocity.x;
        vy = proj->velocity.y;
        if (proj->ai[0] > 2.0f) {
            proj->alpha = 0;
            if (proj->ai[0] == 3.0f) {
                for (k = 0; k < 7; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 31, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 1.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.1f, vy * 0.1f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < 3; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 6, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 2.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.2f, vy * 0.2f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    ds = 6000;
                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 6, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.3f, vy * 0.3f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                {
                    int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 16919u);

                    rc = tr_npc_gore_new_smoke(sim, proj->position.x - 10.0f,
                                               proj->position.y - 10.0f, gt,
                                               vx * 1.25f, vy * 1.25f, 1.25f,
                                               vx * 0.5f, vy * 0.5f, 0.02f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 347) {
        /* Everscream ornament shard. Projectile.cs 17003-17007. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 5.0f)
            proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 501) {
        /* Dr. Man Fly's flask. Projectile.cs 17008-17013. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 18.0f) {
            proj->velocity.x *= 0.995f;
            proj->velocity.y += 0.2f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    num29 = 20;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= (float)num29) {
        proj->velocity.y += 0.4f;
        proj->velocity.x *= 0.97f;
    } else if (proj->type == 48) {
        /* Projectile.cs 17144-17146. Type 3 keeps the spin from 16763. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;
    }

    /* Projectile.cs 17149-17150. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;

    /* Projectile.cs 17152-17153: type 54 dust. Types 3 and 48 skip it. */
    return TR_TICK_OK;
}
