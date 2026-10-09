/* Exact port of Projectile.VanillaAI aiStyle 24 (ProjAIStyleID.CrystalShard).
 * Oracle: Projectile.cs 19305-19340 inline body, OnTileCollide 14638-14643,
 * Kill has no type-90/94 visual body. Census ai_styles.json projectile
 * style=24.
 *
 * Supported types: Crystal Shard 90, Crystal Storm 94. Other style-24
 * types fail closed. Dust.NewDust screen-culls before its own RNG; the
 * Next(4) before NewDust still runs. SoundEngine and ProjLight are
 * skipped under Main.dedServ. Tile collision for type 90 is skipped
 * (tileCollide=false). Type 94 bounces. Scale/timeLeft Kill uses the
 * shared Update Kill path.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style24_types[] = { 90, 94 };

int tr_projectile_style24_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style24_types) / sizeof(k_style24_types[0]); i++) {
        if (k_style24_types[i] == type)
            return 1;
    }
    return 0;
}






static int storm_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19311-19318. Next(4) always runs. NewDust type 70 is
     * presentation; off-screen culls before RNG. */
    if (tr_rng_next_max(&sim->main_rand, 4, 19311u) != 0)
        return TR_TICK_OK;
    {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             70, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_mul(sim, ds, 0.9f);
    }
    return rc;
}

static int scale_expire(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19323-19326 and 19335-19338. */
    proj->scale -= 0.05f;
    if ((double)proj->scale <= 0.2) {
        proj->scale = 0.2f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_024(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 24 has no sim");
    if (!tr_projectile_style24_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 24 type=%d Projectile.cs 19305",
                                (int)proj->type);
    }

    /* Projectile.cs 19307-19309. */
    proj->light = proj->scale * 0.5f;
    proj->rotation += proj->velocity.x * 0.2f;
    proj->ai[1] += 1.0f;

    if (proj->type == 94) {
        rc = storm_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 19320-19329. */
        proj->velocity.x *= 0.985f;
        proj->velocity.y *= 0.985f;
        if (proj->ai[1] > 130.0f) {
            rc = scale_expire(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 19332-19339. Type 90. */
    proj->velocity.x *= 0.96f;
    proj->velocity.y *= 0.96f;
    if (proj->ai[1] > 15.0f) {
        rc = scale_expire(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_024_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 24 collide has no sim");
    if (!tr_projectile_style24_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 24 type=%d Projectile.cs 14638",
                                (int)proj->type);
    }

    if (proj->type == 94) {
        /* Projectile.cs 14638-14643. 0f - v so +0 stays +0. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = 0.0f - last.x;
        if (proj->velocity.y != last.y)
            proj->velocity.y = 0.0f - last.y;
        return TR_TICK_OK;
    }

    /* Type 90 is tileCollide=false. If a fixture forces a collide, C# falls
     * through to default Kill. Projectile.cs 15123-15126. */
    proj->position.x += proj->velocity.x;
    proj->position.y += proj->velocity.y;
    rc = tr_projectile_kill(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
