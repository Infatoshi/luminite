/* Exact port of Projectile.VanillaAI aiStyle 172 (ProjAIStyleID.SplitShotCore).
 * Oracle: Projectile.cs 28749-28751 dispatch and
 * AI_172_HallowBossRainbowPelletStorm at 32516-32547. Census ai_styles.json
 * projectile style=172 type 871 HallowBossSplitShotCore. Unknown types fail
 * closed. No Main.rand draws. Dust, light, and sound are absent from this
 * body. The GetBulletPosition loop at 32540-32546 is a discarded query.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

static const int32_t k_style172_types[] = { 871 };

int tr_projectile_style172_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style172_types) / sizeof(k_style172_types[0]); i++) {
        if (k_style172_types[i] == type)
            return 1;
    }
    return 0;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

int tr_projectile_ai_style_172(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float lerp_value;
    float num;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 172 has no sim");
    if (!tr_projectile_style172_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_172 type=%d Projectile.cs 32516",
                                (int)proj->type);
    }

    /* Projectile.cs 32518-32526. Warmup while localAI[1] <= 90. */
    if (proj->local_ai[1] <= 90.0f) {
        proj->local_ai[1] += 1.0f;
        proj->scale = 0.5f;
        set_opacity(proj, 0.5f);
        /* Utils.GetLerpValue(0f, 90f, localAI[1]), clamped false. */
        lerp_value = (proj->local_ai[1] - 0.0f) / (90.0f - 0.0f);
        /* MathHelper.Lerp(5f, 1f, lerpValue). */
        proj->scale = 5.0f + (1.0f - 5.0f) * lerp_value;
        set_opacity(proj, 1.0f - (1.0f - lerp_value * lerp_value));
        return TR_TICK_OK;
    }

    /* Projectile.cs 32528-32546. Storm timer, then Kill. */
    proj->scale = 1.0f;
    set_opacity(proj, 1.0f);
    /* AI_172_GetPelletStormsCount is 6. Projectile.cs 32549. */
    num = 150.0f + 10.0f * (float)6;
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= num) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    proj->rotation = 0.0f;
    /* Projectile.cs 32539-32546. GetPelletStormInfo / GetBulletPosition
     * only compute local positions; no writes and no RNG. */
    return TR_TICK_OK;
}
