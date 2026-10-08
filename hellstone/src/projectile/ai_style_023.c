/* Exact port of Projectile.VanillaAI aiStyle 23 (ProjAIStyleID.Flames).
 * Oracle: Projectile.cs 19239-19305 inline body.
 * Census ai_styles.json projectile style=23 types 101 (Flamethrower flame)
 * and 188 (Elf Melter flame). Other style-23 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165).
 * Writes after a culled NewDust still land on Main.dust[6000]. Sound and
 * lighting are skipped under Main.dedServ. Projectile velocity is not
 * decayed in this style; the dust velocity/scale multiplies are.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style23_types[] = { 101, 188 };

int tr_projectile_style23_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style23_types) / sizeof(k_style23_types[0]); i++) {
        if (k_style23_types[i] == type)
            return 1;
    }
    return 0;
}

static int spray_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      int32_t num214, float num213)
{
    /* Projectile.cs 19264-19297 (critters lane: real Dust.NewDust; culled
     * calls write and read Main.dust[6000]). */
    int32_t ds = 6000;
    int boost;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, num214, proj->velocity.x * 0.2f,
                             proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    boost = tr_rng_next_max(&sim->main_rand, 3, 19268u) != 0;
    if (!boost && num214 == 75)
        boost = tr_rng_next_max(&sim->main_rand, 3, 19268u) == 0;
    if (boost) {
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds) * 3.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                             tr_npc_dust_get_scale(sim, ds) * (proj->type == 188 ? 1.25f : 1.5f));
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds) * num213);
    if (rc == TR_TICK_OK && num214 == 75) {
        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
        if (rc == TR_TICK_OK && !tr_npc_dust_get_no_gravity(sim, ds))
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
    }
    return rc;
}

int tr_projectile_ai_style_023(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num213;
    int32_t num214;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 23 has no sim");
    if (!tr_projectile_style23_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 23 type=%d Projectile.cs 19239",
                                (int)proj->type);
    }

    /* Projectile.cs 19240-19245. */
    if (proj->type == 188) {
        if (proj->ai[0] < 8.0f)
            proj->ai[0] = 8.0f;
        proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 19247-19248. */
    if (proj->time_left > 60)
        proj->time_left = 60;

    /* Projectile.cs 19250-19302. */
    if (proj->ai[0] > 7.0f) {
        num213 = 1.0f;
        if (proj->ai[0] == 8.0f)
            num213 = 0.25f;
        else if (proj->ai[0] == 9.0f)
            num213 = 0.5f;
        else if (proj->ai[0] == 10.0f)
            num213 = 0.75f;

        proj->ai[0] += 1.0f;
        num214 = 6;
        if (proj->type == 101)
            num214 = 75;

        if (num214 == 6 || tr_rng_next_max(&sim->main_rand, 2, 19264u) == 0) {
            /* Projectile.cs 19265: for (num215 = 0; num215 < 1; num215++). */
            rc = spray_dust(sim, proj, num214, num213);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 19304. */
    proj->rotation += 0.3f * (float)proj->direction;
    return TR_TICK_OK;
}
