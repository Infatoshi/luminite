/* Exact port of the inline aiStyle 133 body (Dark Mage spell marks).
 * Oracle: Projectile.cs 28585-28636. Types 673 (skeleton raise mark) and
 * 674 (heal burst). Unknown types fail closed. Sound is presentation.
 * NPC.HealEffect is CombatText.NewText at netMode 0: two Main.rand.Next
 * draws (CombatText.cs 42).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style133_supported_type(int32_t type)
{
    return type == 673 || type == 674;
}

static float lerp_value_clamped(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static void heal_text(tr_tick_sim_t *sim, const tr_tick_npc_t *n)
{
    /* NPC.HealEffect NPC.cs 58731-58746 -> CombatText.NewText. */
    int32_t xmin, xmax, ymin, ymax;

    if (tr_tick_cosmetic_server(sim))
        return;
    xmin = -tr_f64_to_i32((double)n->width * 0.5);
    xmax = tr_f64_to_i32((double)n->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)n->height * 0.5);
    ymax = tr_f64_to_i32((double)n->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
}

int tr_projectile_ai_style_133(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!tr_projectile_style133_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_133 type=%d Projectile.cs 28586",
                                (int)proj->type);
    if (proj->type == 673) {
        float opacity = 0.0f, a;

        proj->ai[0] += 1.0f;
        if (proj->ai[0] < 20.0f) {
            opacity = lerp_value_clamped(0.0f, 20.0f, proj->ai[0]);
        } else if (proj->ai[0] < 60.0f) {
            opacity = 1.0f;
        } else if (proj->ai[0] < 80.0f) {
            opacity = lerp_value_clamped(80.0f, 60.0f, proj->ai[0]);
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* Opacity setter. Projectile.cs 459-461. */
        a = (1.0f - opacity) * 255.0f;
        if (a < 0.0f)
            a = 0.0f;
        if (a > 255.0f)
            a = 255.0f;
        proj->alpha = tr_f32_to_i32(a);
        return TR_TICK_OK;
    }
    proj->ai[0] += 1.0f;
    if (!(proj->ai[0] >= 40.0f))
        return TR_TICK_OK;
    {
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t i, n = sim->npc_count;

        if (n > 200)
            n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *o = &sim->npcs[i];
            float dx, dy;
            int32_t amount, missing;

            if (!o->active || o->damage < 1 || o->life_max < 30 || o->type == 564
                || o->type == 565)
                continue;
            dx = cx - (o->position.x + (float)(o->width / 2));
            dy = cy - (o->position.y + (float)(o->height / 2));
            if ((float)sqrt((double)(dx * dx + dy * dy)) > 1000.0f)
                continue;
            amount = 500;
            missing = o->life_max - o->life;
            if (amount > missing)
                amount = missing;
            if (amount > 0) {
                o->life += amount;
                heal_text(sim, o);
                o->net_update = 1;
            }
        }
    }
    return tr_projectile_kill(sim, proj);
}

/* Projectile.AI_146_DD2Victory is empty (Projectile.cs 38184-38186). Type
 * 713 rides out its timeLeft. */
int tr_projectile_ai_style_146(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (proj->type != 713)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_146 type=%d Projectile.cs 38184",
                                (int)proj->type);
    return TR_TICK_OK;
}
