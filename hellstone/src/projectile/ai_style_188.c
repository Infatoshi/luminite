/* Exact port of Projectile.VanillaAI aiStyle 188 (LightsBane).
 * Oracle: Projectile.cs 28797-28799 dispatch and AI_188_LightsBane at
 * 29724-29753. Census ai_styles.json projectile style=188 type 974.
 * Unknown types fail closed.
 *
 * PlaySound is a no-op under the headless stub (SoundEngine.TML.cs 36-38)
 * and under Main.dedServ. Dust.NewDust screen-culls before its own RNG
 * (Dust.cs 161-165); NewDustPerfect still writes Main.dust[6000] and the
 * caller writes noGravity / noLight / noLightEmittence. NextFloatDirection
 * and NextFloat in the velocity argument always run when num2 is in [0, 1].
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style188_types[] = { 974 };

int tr_projectile_style188_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style188_types) / sizeof(k_style188_types[0]); i++) {
        if (k_style188_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29748. */
    return (float)3.14159265358979323846;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection: (float)NextDouble * 2f - 1f. Utils.cs 755. */
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center getter. Entity.cs 76-77. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

int tr_projectile_ai_style_188(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t from;
    tr_tick_vec2_t to;
    tr_tick_vec2_t dust_pos;
    tr_tick_vec2_t dust_vel;
    float f;
    float num;
    float num2;
    float amount;
    float dir;
    float nf;
    float ang;
    int rc;

    if (!tr_projectile_style188_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_188 type=%d Projectile.cs 29724",
                                (int)proj->type);
    }

    /* Projectile.cs 29726-29731. PlaySound is a no-op; soundDelay still
     * becomes -1. Volume multiply is skipped when the instance is null. */
    if (proj->sound_delay == 0)
        proj->sound_delay = -1;

    /* Projectile.cs 29733-29741. */
    proj->scale = proj->ai[0];
    proj->local_ai[0] += 1.0f;
    proj->frame_counter += 1;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame += 1;
        if (proj->frame >= 12)
            return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 29743-29747. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x);
    f = proj->rotation;
    num = 46.0f * proj->scale;
    vector = to_rotation_vector2(f);
    num2 = proj->local_ai[0] / 36.0f * 4.0f;
    if (num2 < 0.0f || num2 > 1.0f)
        return TR_TICK_OK;

    /* Projectile.cs 29748-29751. Argument RNG before NewDustPerfect. */
    center = proj_center(proj);
    from.x = center.x - vector.x * num;
    from.y = center.y - vector.y * num;
    to.x = center.x + vector.x * num;
    to.y = center.y + vector.y * num;
    amount = proj->local_ai[0] / 36.0f;
    dust_pos.x = math_lerp(from.x, to.x, amount);
    dust_pos.y = math_lerp(from.y, to.y, amount);
    dir = rng_next_float_direction(sim, 29748u);
    ang = k_pi() * 2.0f * dir * 0.02f;
    dust_vel = vec_rotated_by(vector, (double)ang);
    nf = rng_next_float(sim, 29748u);
    dust_vel.x = dust_vel.x * 8.0f * nf;
    dust_vel.y = dust_vel.y * 8.0f * nf;
    {
        /* NewDustPerfect(pos, 278, vel, 0, new Color(60, 0, 150), 0.7f * num2),
         * Dust.cs 98-106; then noGravity, noLight, noLightEmittence. */
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, dust_pos.x, dust_pos.y, 0, 0, 278, 0.0f, 0.0f, 0, 60, 0, 150,
                             255, 0.7f * num2, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", dust_pos.x, dust_pos.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dust_vel.x, dust_vel.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    }
    return rc;
}
