/* Exact port of Projectile.VanillaAI aiStyle 12 (ProjAIStyleID.WaterStream).
 * Oracle: Projectile.cs 18223-18311 inline body.
 * Census ai_styles.json projectile style=12 types 22 (Water Stream),
 * 280 (Golden Shower), 288 (Venom Stream). Other style-12 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165).
 * Writes after a culled NewDust still land on Main.dust[6000]. Sound is
 * skipped under Main.dedServ. Tile Kill and timeLeft live in the Update
 * shell (HandleMovement default OnTileCollide).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style12_types[] = { 22, 280, 288 };

int tr_projectile_style12_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style12_types) / sizeof(k_style12_types[0]); i++) {
        if (k_style12_types[i] == type)
            return 1;
    }
    return 0;
}

/* Stream dust, Projectile.cs 18240-18261 (280/288: type 170, scale 1 trail,
 * 0.5 extra) and 18283-18305 (22: type 172, scale 1.2 trail, 0.75 extra).
 * Real Dust.NewDust (critters lane); culled calls land on Main.dust[6000]. */
static int stream_dust_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int32_t pad, int32_t dtype, float scale, float vel_mul)
{
    int n;
    float pad_f = (float)pad;

    for (n = 0; n < 3; n++) {
        float ox = proj->velocity.x / 3.0f * (float)n;
        float oy = proj->velocity.y / 3.0f * (float)n;
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x + pad_f, proj->position.y + pad_f,
                                 proj->width - pad * 2, proj->height - pad * 2, dtype,
                                 0.0f, 0.0f, 100, 0, 0, 0, 0, scale, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, vel_mul, vel_mul);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                          proj->velocity.y * 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_position(sim, ds, -ox, -oy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int stream_dust_extra(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int32_t pad, int32_t dtype, float scale, float vel_mul)
{
    float pad_f = (float)pad;
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, proj->position.x + pad_f, proj->position.y + pad_f,
                             proj->width - pad * 2, proj->height - pad * 2, dtype,
                             0.0f, 0.0f, 100, 0, 0, 0, 0, scale, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, vel_mul, vel_mul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                      proj->velocity.y * 0.5f);
    return rc;
}

int tr_projectile_ai_style_012(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float num129;
    float num130;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 12 has no sim");
    if (!tr_projectile_style12_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 12 type=%d Projectile.cs 18223",
                                (int)proj->type);
    }

    /* Projectile.cs 18225-18228. Sound skipped under Main.dedServ. */
    if (proj->type == 288 && proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    if (proj->type == 280 || proj->type == 288) {
        /* Projectile.cs 18230-18267. */
        proj->scale -= 0.002f;
        if (proj->scale <= 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 288)
            proj->ai[0] = 4.0f;
        if (proj->ai[0] > 3.0f) {
            proj->velocity.y += 0.075f;
            rc = stream_dust_trail(sim, proj, 14, 170, 1.0f, 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 8, 18254u) == 0) {
                rc = stream_dust_extra(sim, proj, 16, 170, 0.5f, 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            proj->ai[0] += 1.0f;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 18270-18310. Type 22 Water Stream. */
    num129 = 0.02f;
    num130 = 0.2f;
    if (proj->type == 22) {
        num129 = 0.01f;
        num130 = 0.15f;
    }
    proj->scale -= num129;
    if (proj->scale <= 0.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] > 3.0f) {
        proj->velocity.y += num130;
        /* for (num131 = 0; num131 < 1; num131++). Projectile.cs 18283. */
        rc = stream_dust_trail(sim, proj, 6, 172, 1.2f, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 18298u) == 0) {
            rc = stream_dust_extra(sim, proj, 6, 172, 0.75f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->ai[0] += 1.0f;
    }
    return TR_TICK_OK;
}
