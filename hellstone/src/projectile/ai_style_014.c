/* Exact port of Projectile.VanillaAI aiStyle 14 (ProjAIStyleID.GroundProjectile).
 * Oracle: Projectile.cs 18420-18853 inline body, OnTileCollide 15022-15089.
 * Census ai_styles.json projectile style=14.
 *
 * Supported types: 24 (Spiky Ball), 50 (Glowstick). Other GroundProjectile
 * types fail closed. Dust, lighting, and sound are presentation; dedServ
 * plus the Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

static const int32_t k_style14_types[] = { 24, 50 };

int tr_projectile_style14_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style14_types) / sizeof(k_style14_types[0]); i++) {
        if (k_style14_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_014(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 14 has no sim");
    if (!tr_projectile_style14_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 14 type=%d Projectile.cs 18420",
                                (int)proj->type);
    }

    /* Projectile.cs 18421-18550: type 870/473/352/346/196/53/277. Types 24
     * and 50 take none of those arms. */

    /* Projectile.cs 18552-18686: type 261/277/378/483/538. Types 24 and 50
     * fall through to the default gravity/friction arm. */

    /* Projectile.cs 18687-18703. Default ground-projectile gravity. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 5.0f) {
        proj->ai[0] = 5.0f;
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if ((double)proj->velocity.x > -0.01
                && (double)proj->velocity.x < 0.01) {
                proj->velocity.x = 0.0f;
                proj->net_update = 1;
            }
        }
        proj->velocity.y += 0.2f;
    }
    proj->rotation += proj->velocity.x * 0.1f;

    /* Projectile.cs 18705-18849: type 538/450/480/326-328/400-402 dust and
     * extra motion. Types 24 and 50 skip them. */

    /* Projectile.cs 18851-18852. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_014_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 14 collide has no sim");
    if (!tr_projectile_style14_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 14 type=%d Projectile.cs 15022",
                                (int)proj->type);
    }

    /* Projectile.cs 15023-15055: type 928/261/326-328/400-402/870. Types 24
     * and 50 skip them. */

    /* Projectile.cs 15056-15088. */
    if (proj->type == 50) {
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.2f;
        if (proj->velocity.y != last.y && (double)last.y > 1.5)
            proj->velocity.y = last.y * -0.2f;
    } else if (proj->type == 24) {
        /* Default bounce at Projectile.cs 15082-15088 (not 50/185/277/480/450). */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.5f;
        if (proj->velocity.y != last.y && last.y > 1.0f)
            proj->velocity.y = last.y * -0.5f;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 14 type=%d Projectile.cs 15022",
                                (int)proj->type);
    }
    return TR_TICK_OK;
}
