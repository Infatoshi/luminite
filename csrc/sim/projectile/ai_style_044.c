/* Exact port of Projectile.VanillaAI aiStyle 44 (short movers).
 * Oracle: Projectile.cs 20860-20900 inline body. Kill dust at 53187-53197
 * (type 732) and 54007-54014 (type 229). Census types 228, 229, 732.
 *
 * Supported types: Chlorophyte Orb 228, Chlorophyte Jackhammer 229,
 * type 732. Other style-44 types fail closed. SoundEngine and
 * Lighting.AddLight are skipped under Main.dedServ / TerraRL_Headless.
 * Dust.NewDust is real.
 */

#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style44_types[] = { 228, 229, 732 };

int tr_projectile_style44_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style44_types) / sizeof(k_style44_types[0]); i++) {
        if (k_style44_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int32_t proj_frames(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 1022)
        return 0;
    return sim->world.proj_frames[type];
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static int type732_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t ds;
    float vx;
    float vy;

    /* Projectile.cs 20874-20879. NewDustDirect zeroes NaN velocity. */
    if (tr_rng_next_max(&sim->main_rand, 5, 20874u) != 0)
        return TR_TICK_OK;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         226, 0.0f, 0.0f, 150, 0, 0, 0, 0, 0.8f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK && (vx != vx || vy != vy))
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 1.2f, 1.2f);
    return rc;
}

int tr_projectile_ai_style_044_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int i;
    int32_t ds;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 44 Kill has no sim");
    if (proj->type == 228)
        return TR_TICK_OK;
    if (proj->type == 732) {
        /* Projectile.cs 53187-53197. */
        n = tr_rng_next_range(&sim->main_rand, 5, 10, 53188u);
        cx = center_x(proj);
        cy = center_y(proj);
        for (i = 0; i < n; i++) {
            float vx = 0.0f;
            float vy = 0.0f;
            float px;
            float py;
            float frac = (float)i / (float)n;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 226, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.6f, 1.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            vy -= 1.0f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx * 0.5f + proj->velocity.x * frac * 0.7f,
                                          vy * 0.5f + proj->velocity.y * frac * 0.7f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                          py + (cy - py) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 229) {
        /* Projectile.cs 54007-54014. */
        for (i = 0; i < 25; i++) {
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 157, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill type=%d Projectile.cs 50708",
                            (int)proj->type);
}

int tr_projectile_ai_style_044(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num349;
    int32_t frames;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 44 has no sim");
    if (!tr_projectile_style44_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 44 type=%d Projectile.cs 20860",
                                (int)proj->type);
    }

    /* Projectile.cs 20861-20894. */
    num349 = 6;
    if (proj->type == 228) {
        proj->velocity.x *= 0.96f;
        proj->velocity.y *= 0.96f;
        proj->alpha += 2;
        if (proj->alpha > 200) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 732) {
        num349 = 3;
        proj->alpha += 20;
        if (proj->alpha > 255) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = type732_ai_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        proj->rotation = to_rotation(proj->velocity);
        /* Projectile.cs 20883. */
        rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.3f, 0.6f, 0.8f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 229) {
        /* SoundEngine.PlaySound skipped under Main.dedServ when ai[0]==0.
         * Projectile.cs 20886-20887. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 20.0f) {
            proj->velocity.y += 0.3f;
            proj->velocity.x *= 0.98f;
        }
    }

    /* Projectile.cs 20896-20899. Frame step still runs after Kill. */
    proj->frame_counter += 1;
    if (proj->frame_counter >= num349) {
        proj->frame_counter = 0;
        proj->frame += 1;
        frames = proj_frames(sim, proj->type);
        if (proj->frame >= frames)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}
