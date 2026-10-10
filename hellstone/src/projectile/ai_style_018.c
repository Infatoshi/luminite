/* Exact port of Projectile.VanillaAI aiStyle 18 (ProjAIStyleID.Sickle).
 * Oracle: Projectile.cs 18903-18936 inline body.
 * Census ai_styles.json projectile style=18.
 *
 * Supported types: 44 (Demon Scythe hostile), 45 (Demon Scythe), 263 (Ice
 * Sickle), 274 (Death Sickle). Other sickle types fail closed. Dust is
 * presentation; Dust.NewDust screen-culls before RNG, then the caller still
 * writes Main.dust[6000].noGravity. SoundEngine is skipped under dedServ.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

static const int32_t k_style18_types[] = { 44, 45, 263, 274 };

int tr_projectile_style18_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style18_types) / sizeof(k_style18_types[0]); i++) {
        if (k_style18_types[i] == type)
            return 1;
    }
    return 0;
}

static int style18_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    /* Projectile.cs 18932-18935. Two NewDust(27, alpha 100), noGravity. */
    for (i = 0; i < 2; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 27, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_018(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 18 has no sim");
    if (!tr_projectile_style18_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 18 type=%d Projectile.cs 18903",
                                (int)proj->type);
    }

    /* Projectile.cs 18904-18907. PlaySound skipped under dedServ. */
    if (proj->ai[1] == 0.0f && proj->type == 44)
        proj->ai[1] = 1.0f;

    /* Projectile.cs 18909-18921. Ice Sickle / Death Sickle return from AI. */
    if (proj->type == 263 || proj->type == 274) {
        if (proj->type == 274 && proj->velocity.x < 0.0f)
            proj->sprite_direction = -1;
        proj->rotation += (float)proj->direction * 0.05f;
        proj->rotation += (float)proj->direction * 0.5f
            * ((float)proj->time_left / 180.0f);
        if (proj->type == 274) {
            proj->velocity.x *= 0.96f;
            proj->velocity.y *= 0.96f;
        } else {
            proj->velocity.x *= 0.95f;
            proj->velocity.y *= 0.95f;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 18923-18930. Demon Scythe delay, accel, then cap. */
    proj->rotation += (float)proj->direction * 0.8f;
    proj->ai[0] += 1.0f;
    if (!(proj->ai[0] < 30.0f)) {
        if (proj->ai[0] < 100.0f) {
            proj->velocity.x *= 1.06f;
            proj->velocity.y *= 1.06f;
        } else {
            proj->ai[0] = 200.0f;
        }
    }

    rc = style18_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
