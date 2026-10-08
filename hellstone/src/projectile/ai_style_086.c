/* Exact port of Projectile.VanillaAI aiStyle 86 (Ice Mist).
 * Oracle: Projectile.cs 24374-24437 inline body. Census ai_styles.json
 * projectile style=86 type 464 only.
 *
 * Ice Queen fires type 464 with ai[1]=1 (NPC.cs 49023). That shot flies,
 * rotates, and at ai[0] multiples of 30 spawns another 464 with ai[1]=0.
 * The burst (ai[1] != 1) undoes HandleMovement, fades, and dies at 45.
 * SoundEngine and Lighting.AddLight are skipped under Main.dedServ.
 * Burst dust and lights are real (critters lane). Other types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style86_types[] = { 464 };

int tr_projectile_style86_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style86_types) / sizeof(k_style86_types[0]); i++) {
        if (k_style86_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    /* (float)Math.PI. Projectile.cs 24404, 24430. */
    return (float)3.14159265358979323846;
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



static tr_tick_vec2_t vec_rotated_by(float x, float y, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (x * c - y * s);
    r.y = 0.0f + (x * s + y * c);
    return r;
}

static float vec_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int clamp_alpha(tr_tick_projectile_t *proj)
{
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (proj->alpha > 255)
        proj->alpha = 255;
    return TR_TICK_OK;
}

static int burst_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t vector83;
    tr_tick_vec2_t spinningpoint14;
    float num750;
    int num751;
    int num752;
    int rc;

    /* Projectile.cs 24426-24436. */
    vector83 = vec_rotated_by(0.0f, -720.0f,
                              (double)vec_to_rotation(proj->velocity.x,
                                                      proj->velocity.y));
    num750 = fmodf(proj->ai[0], 45.0f) / 45.0f;
    spinningpoint14.x = vector83.x * num750;
    spinningpoint14.y = vector83.y * num750;
    for (num751 = 0; num751 < 6; num751++) {
        tr_tick_vec2_t spun;
        float cx;
        float cy;

        spun = vec_rotated_by(spinningpoint14.x, spinningpoint14.y,
                              (double)((float)num751 * (pi_f() * 2.0f) / 6.0f));
        cx = center_x(proj) + spun.x;
        cy = center_y(proj) + spun.y;
        rc = tr_light_add_pos(sim, cx, cy, 0.3f, 0.75f, 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
        for (num752 = 0; num752 < 2; num752++) {
            float rx;
            float ry;
            float px;
            float py;

            /* Utils.RandomVector2. Utils.cs 1422. Evaluated before NewDust. */
            rx = (8.0f - (-8.0f)) * (float)tr_rng_next_double(&sim->main_rand,
                                                              24433u)
                + (-8.0f);
            ry = (8.0f - (-8.0f)) * (float)tr_rng_next_double(&sim->main_rand,
                                                              24433u)
                + (-8.0f);
            px = cx + rx / 2.0f;
            py = cy + ry / 2.0f;
            {
                /* Real dust (critters lane). Projectile.cs 24433-24434. */
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, px, py, 8, 8, 197, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_086(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 86 has no sim");
    if (!tr_projectile_style86_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 86 type=%d Projectile.cs 24374",
                                (int)proj->type);
    }

    /* Projectile.cs 24376-24379. PlaySound skipped under Main.dedServ. */
    if (proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    proj->ai[0] += 1.0f;
    if (proj->ai[1] == 1.0f) {
        /* Ice Queen shot. Projectile.cs 24382-24406. */
        if (proj->ai[0] >= 130.0f)
            proj->alpha += 10;
        else
            proj->alpha -= 10;
        (void)clamp_alpha(proj);
        if (proj->ai[0] >= 150.0f)
            return tr_projectile_kill(sim, proj);
        if (fmodf(proj->ai[0], 30.0f) == 0.0f && sim->world.net_mode != 1) {
            /* Projectile.cs 24400-24402 (critters lane). */
            int32_t slot = -1;
            float rx = (float)cos((double)proj->rotation), ry = (float)sin((double)proj->rotation);
            rc = tr_projectile_new(sim, center_x(proj), center_y(proj), rx, ry, 464,
                                   proj->damage, proj->knock_back, proj->owner, 0.0f, 0.0f,
                                   0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                /* ApplyStatsFromSource and the parent's banner. */
                sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
                sim->projectiles[slot].banner_id_to_respond_to = proj->banner_id_to_respond_to;
            }
        }
        proj->rotation += pi_f() / 30.0f;
        return tr_light_add_pos(sim, center_x(proj), center_y(proj), 0.3f, 0.75f, 0.9f);
    }

    /* Burst. Projectile.cs 24409-24436. */
    proj->position.x -= proj->velocity.x;
    proj->position.y -= proj->velocity.y;
    if (proj->ai[0] >= 40.0f)
        proj->alpha += 3;
    else
        proj->alpha -= 40;
    (void)clamp_alpha(proj);
    if (proj->ai[0] >= 45.0f)
        return tr_projectile_kill(sim, proj);
    rc = burst_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
