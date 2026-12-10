/* Exact port of Projectile.VanillaAI aiStyle 89 (Moon Lord's Eye).
 * Oracle: Projectile.cs 24749-24848 inline body. Census ai_styles.json
 * projectile style=89 type=490 (hostile, alpha 255, timeLeft 600).
 *
 * Unknown types fail closed. SoundEngine and Lighting are skipped under
 * Main.dedServ. Dust.NewDust is real; the two draw orderings (Next(2, 4)
 * / Next(1, 3), the two Next(-10, 11) axes and the trailing Next(8) /
 * Next(2)) are kept. NPC.NewNPC spawns the free-eye NPC 454 / 521 at
 * ai[0] == 300; Kill at 320 or when the tracked NPC is gone.
 */

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style89_types[] = { 490 };

int tr_projectile_style089_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style89_types) / sizeof(k_style89_types[0]); i++) {
        if (k_style89_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

/* Projectile.cs 24771-24794: the alpha == 0 ring of two dusts, 228. */
static int ring_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float scale)
{
    int32_t num788;
    int rc;

    for (num788 = 0; num788 < 2; num788++) {
        float num789 = (float)tr_rng_next_range(&sim->main_rand, 2, 4, 24773u);
        float num790 = scale;
        tr_tick_vec2_t vector96;
        int32_t ds = 6000;

        if (num788 == 1) {
            num790 *= 0.42f;
            num789 *= -0.75f;
        }
        vector96.x = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24780u);
        vector96.y = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24780u);
        vector96 = vec_normalize(vector96);
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      center_x(proj) + vector96.x * 204.0f * num790,
                                      center_y(proj) + vector96.y * 204.0f * num790);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 24786u) == 0) {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vector96.x * (0.0f - num789) * 2.0f,
                                      vector96.y * (0.0f - num789) * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        else {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vector96.x * (0.0f - num789),
                                      vector96.y * (0.0f - num789));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* Projectile.cs 24798-24816: the ai[0] >= 60 center dust, 228. */
static int center_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float scale)
{
    int rc;

    /* num792 = (int)(ai[0] - 0f) / 60 and num793 = scale * 0.4f are dead
     * stores in the C# (24799-24800). */
    for (int32_t num794 = 0; num794 < 1; num794++) {
        float num795 = (float)tr_rng_next_range(&sim->main_rand, 1, 3, 24802u);
        tr_tick_vec2_t vector97;
        int32_t ds = 6000;

        vector97.x = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24803u);
        vector97.y = (float)tr_rng_next_range(&sim->main_rand, -10, 11, 24803u);
        vector97 = vec_normalize(vector97);
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", center_x(proj),
                                      center_y(proj));
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 24809u) == 0) {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vector97.x * num795 * 2.0f,
                                      vector97.y * num795 * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        else {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vector97.x * num795, vector97.y * num795);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_089(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float scale;
    int32_t n;
    int flag39;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 89 has no sim");
    if (!tr_projectile_style089_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 89 type=%d Projectile.cs 24749",
                                (int)proj->type);
    }

    /* Projectile.cs 24750-24761. */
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

    /* Projectile.cs 24762-24765. */
    scale = 1.0f - (float)proj->alpha / 255.0f;
    scale *= 0.6f;
    proj->rotation += (float)3.14159265358979323846 / 210.0f;

    if (proj->local_ai[1] == 0.0f) {
        /* Projectile.cs 24766-24768. SoundEngine.PlaySound(Item123)
         * skipped under Main.dedServ. */
        proj->local_ai[1] = 1.0f;
    }

    /* Projectile.cs 24770-24794. */
    if (proj->alpha == 0) {
        rc = ring_dust(sim, proj, scale);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24797-24816. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 60.0f) {
        rc = center_dust(sim, proj, scale);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24818-24824. Tape runs netMode 0; the free-eye spawn
     * runs on every server tick too (netMode 2), so only netMode 1 skips. */
    if (proj->ai[0] == 300.0f && proj->ai[1] != -1.0f && sim->world.net_mode != 1) {
        int32_t slot;

        /* NPC.AnyNPCs. NPC.cs 73327-73334. */
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        if (n > 200)
            n = 200;
        flag39 = 0;
        for (int32_t i = 0; i < n; i++) {
            if (sim->npcs[i].active && sim->npcs[i].type == 454) {
                flag39 = 1;
                break;
            }
        }
        rc = tr_npc_new(sim, tr_f32_to_i32(center_x(proj)),
                        tr_f32_to_i32(center_y(proj)), flag39 ? 521 : 454, 0,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        proj->ai[1] = (float)slot;
    }
    else if (proj->ai[0] == 320.0f) {
        /* Projectile.cs 24825-24828. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 24830-24843. */
    flag39 = 0;
    if (proj->ai[1] == -1.0f) {
        if (proj->alpha == 255)
            flag39 = 1;
    }
    else {
        flag39 = !(proj->ai[1] >= 0.0f);
        if (!flag39) {
            int32_t idx = tr_f32_to_i32(proj->ai[1]);

            if (idx < 0 || idx >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "style 89 npc index %d Projectile.cs 24836",
                                        (int)idx);
            if (!sim->npcs[idx].active)
                flag39 = 1;
            else {
                int32_t nt = sim->npcs[idx].type;

                if (nt != 439 && nt != 454 && nt != 521)
                    flag39 = 1;
            }
        }
    }

    if (flag39) {
        /* Projectile.cs 24844-24845. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    else {
        /* Projectile.cs 24846. Lighting.AddLight(1.1, 0.9, 0.4) skipped
         * under Main.dedServ. */
    }
    return TR_TICK_OK;
}
