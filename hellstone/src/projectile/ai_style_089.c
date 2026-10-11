/* Exact port of Projectile.VanillaAI aiStyle 89 (boss summon portal).
 * Oracle: Projectile.cs 24749-24857 inline body; SetDefaults type 490 at
 * 5311-5320. Census: ai_styles.json projectile style=89 types 490 only.
 *
 * SoundEngine.PlaySound (Item123, 24768) is skipped under Main.dedServ;
 * localAI[1] still flips to 1. Kill: the shared switch drains alpha by 15
 * (Projectile.cs 39522-39528) and the second switch clears flag3
 * (39828-39831), so no ai[0] increment; no type-490 dust or gore arm.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/light.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

#define PI_F_089 3.14159265358979323846f

int tr_projectile_style89_supported_type(int32_t type)
{
    return type == 490;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs. NPC.cs 73327-73334. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int dust_ring(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 24771-24799: two dust 228 at Center + vector96 * 204
     * * num790, the second ring scaled by 0.42 / -0.75. */
    const float cx = proj->position.x + (float)(proj->width / 2);
    const float cy = proj->position.y + (float)(proj->height / 2);
    int32_t num788;

    for (num788 = 0; num788 < 2; num788++) {
        float num789 = (float)tr_rng_next_range(&sim->main_rand, 2, 4, 24773u);
        float num790 = proj->scale;
        float vx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24780u);
        float vy = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24780u);
        float len = sqrtf(vx * vx + vy * vy);
        int32_t ds = 6000;
        int rc;

        if (num788 == 1) {
            num790 *= 0.42f;
            num789 *= -0.75f;
        }
        if (len != 0.0f) {
            vx /= len;
            vy /= len;
        }
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                             proj->width, proj->height, 228, 0.0f, 0.0f, 100,
                             0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      cx + vx * 204.0f * num790,
                                      cy + vy * 204.0f * num790);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 24786u) == 0) {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vx * -num789 * 2.0f, vy * -num789 * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds, 0.5f);
        } else {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * -num789,
                                      vy * -num789);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int dust_column(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 24801-24817: one dust 228 at Center with fadeIn 2. */
    const float cx = proj->position.x + (float)(proj->width / 2);
    const float cy = proj->position.y + (float)(proj->height / 2);
    float num795 = (float)tr_rng_next_range(&sim->main_rand, 1, 3, 24802u);
    float vx = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24803u);
    float vy = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24803u);
    float len = sqrtf(vx * vx + vy * vy);
    int32_t ds = 6000;
    int rc;

    if (len != 0.0f) {
        vx /= len;
        vy /= len;
    }
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                         proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                         2.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 2, 24809u) == 0) {
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * num795 * 2.0f,
                                  vy * num795 * 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_plus(sim, ds, 0.5f);
    } else {
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * num795,
                                  vy * num795);
    }
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
    return rc;
}

int tr_projectile_ai_style_089(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const float cx = proj->position.x + (float)(proj->width / 2);
    const float cy = proj->position.y + (float)(proj->height / 2);
    int flag39;
    int rc;

    if (!tr_projectile_style89_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=89 type=%d Projectile.cs 24749",
                                (int)proj->type);
    /* Projectile.cs 24751-24761. alpha is a whole number on every path. */
    if (proj->ai[1] == -1.0f)
        proj->alpha += 12;
    else if (proj->ai[0] < 300.0f)
        proj->alpha -= 5;
    else
        proj->alpha += 12;
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (proj->alpha > 255)
        proj->alpha = 255;
    proj->scale = 1.0f - (float)proj->alpha / 255.0f;
    proj->scale *= 0.6f;
    proj->rotation += PI_F_089 / 210.0f;
    if (proj->local_ai[1] == 0.0f) {
        /* SoundID.Item123. Projectile.cs 24767-24769. Sound skipped under
         * Main.dedServ. */
        proj->local_ai[1] = 1.0f;
    }
    if (proj->alpha == 0.0f) {
        rc = dust_ring(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 60.0f) {
        /* num792/num793 (24801 area) are computed but never read. */
        rc = dust_column(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] == 300.0f && proj->ai[1] != -1.0f
        && sim->world.net_mode != 1) {
        int32_t slot = -1;
        int32_t type = any_npcs(sim, 454) ? 521 : 454;

        /* NPC.NewNPC at base.Center. Projectile.cs 24825-24829. */
        rc = tr_npc_new(sim, (int32_t)cx, (int32_t)cy, type, 0, 0.0f, 0.0f,
                        0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        proj->ai[1] = (float)slot;
    } else if (proj->ai[0] == 320.0f) {
        /* Projectile.cs 24831-24834. Kill() does not return here. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    /* Projectile.cs 24837-24850. */
    flag39 = 0;
    if (proj->ai[1] == -1.0f) {
        if (proj->alpha == 255.0f)
            flag39 = 1;
    } else {
        int ni = (int)proj->ai[1];

        if (ni < 0 || ni >= TR_TICK_SIM_NPC_CAP) {
            /* Main.npc is 200 slots; out-of-range reads inactive. */
            flag39 = 1;
        } else {
            flag39 = !(proj->ai[1] >= 0.0f) || !sim->npcs[ni].active;
            if ((flag39 || sim->npcs[ni].type != 439)
                && (flag39 || sim->npcs[ni].type != 454)
                && (flag39 || sim->npcs[ni].type != 521))
                flag39 = 1;
        }
    }
    if (flag39) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    /* Lighting.AddLight(base.Center, 1.1f, 0.9f, 0.4f). Projectile.cs 24853. */
    return tr_light_add_pos(sim, cx, cy, 1.1f, 0.9f, 0.4f);
}
