/* Exact port of Projectile.VanillaAI aiStyle 166 (ProjAIStyleID.ReleasedProjectile).
 * Oracle: Projectile.cs 28731-28733 dispatch and AI_166_Dove at 34083-34141.
 * Census ai_styles.json projectile style=166 types 851 (Released Dove) and
 * 855 (Released Lavafly). Unknown types fail closed.
 *
 * Main.rand.Next(4) at localAI[0] == 0 sets the starting frame (34088).
 * Lighting.AddLight for type 855 is presentation and is skipped. Dust and
 * sound are absent from this body. Kill has no type-166 visual arm.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style166_types[] = { 851, 855 };

int tr_projectile_style166_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style166_types) / sizeof(k_style166_types[0]); i++) {
        if (k_style166_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 34114. */
    return (float)3.14159265358979323846;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    /* Microsoft.Xna.Framework.MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

int tr_projectile_ai_style_166(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int is_lavafly;
    int32_t num2;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 166 has no sim");
    if (!tr_projectile_style166_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_166 type=%d Projectile.cs 34083",
                                (int)proj->type);
    }

    /* Projectile.cs 34085. type 855 is the lavafly branch. */
    is_lavafly = proj->type == 855;
    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        /* Projectile.cs 34088. */
        proj->frame = tr_rng_next_max(&sim->main_rand, 4, 34088u);
    }

    num2 = 4;
    if (is_lavafly)
        num2 = 6;

    /* Projectile.cs 34095-34098. */
    if (++proj->frame_counter > num2) {
        proj->frame_counter = 0;
        if (++proj->frame > 3)
            proj->frame = 0;
    }

    /* Projectile.cs 34101-34103. */
    proj->sprite_direction = -1;
    if (proj->velocity.x > 0.0f)
        proj->sprite_direction = 1;

    if (is_lavafly) {
        /* Projectile.cs 34106-34108: Lighting.AddLight(Center,
         * (1, 0.6, 0.1) * (1 - alpha / 255)). */
        float num3 = 1.0f - (float)proj->alpha / 255.0f;
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 1.0f * num3, 0.6f * num3, 0.1f * num3);
        if (lrc != TR_TICK_OK)
            return lrc;
        proj->rotation = proj->velocity.x * 0.2f;
        if (proj->velocity.y < -1.0f) {
            proj->velocity.y *= 0.99f;
        } else {
            float two_pi;
            float arg;
            two_pi = k_pi() * 2.0f;
            /* Projectile.cs 34114. (float)(timeLeft % 200) / 200f * 2pi. */
            arg = (float)(proj->time_left % 200) / 200.0f * two_pi;
            proj->velocity.y += (float)sin((double)arg) * 0.25f;
            if (proj->velocity.y > 0.5f)
                proj->velocity.y *= 0.8f;
            proj->velocity.y = math_helper_clamp(proj->velocity.y, -1.5f, 1.5f);
        }

        {
            /* Main.WindForVisuals is windSpeedCurrent. Main.cs 2753. */
            float num4 = sim->world.wind_speed_current;
            if (num4 == 0.0f)
                num4 = 0.1f;
            proj->velocity.x += 0.0525f * num4;
            proj->velocity.x = math_helper_clamp(proj->velocity.x, -2.0f, 2.0f);
        }
    } else {
        /* Projectile.cs 34129-34134. Released Dove. */
        proj->rotation = proj->velocity.x * 0.15f;
        proj->velocity.y -= 0.025f;
        if (proj->velocity.y < -3.0f)
            proj->velocity.y = -3.0f;
        proj->velocity.x = math_helper_clamp(proj->velocity.x, -5.0f, 5.0f);
    }

    /* Projectile.cs 34137-34140. Fade then Kill. */
    if (proj->time_left < 90)
        proj->alpha += 3;
    if (proj->alpha >= 255) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
