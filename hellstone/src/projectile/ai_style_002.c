/* Exact port of Projectile.VanillaAI aiStyle 2 (ThrownProjectile).
 * Oracle: Projectile.cs 16721-17154. Census ai_styles.json projectile style=2.
 *
 * Supported types: 3 (Shuriken), 48 (Throwing Knife), 501 (Dr. Man Fly
 * flask). Other style-2 types
 * fail closed. Dust, lighting, and sound are presentation; dedServ plus the
 * Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style2_types[] = { 3, 48, 501 };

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
