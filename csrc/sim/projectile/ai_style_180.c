/* Exact port of Projectile.VanillaAI aiStyle 180 (FairyQueenSunDance).
 * Oracle: Projectile.cs 28773-28776 dispatch and AI_180_FairyQueenSunDance
 * at 32001-32041. Census ai_styles.json projectile style=180 type 923.
 * Unknown types fail closed. No Main.rand draws. SoundEngine.PlaySound is
 * a no-op under this oracle (SlotId.Invalid). Lighting.AddLight /
 * DelegateMethods.CastLightOpen is ported (tr_cast_light_point).
 */

#include <math.h>
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

int tr_projectile_style180_supported_type(int32_t type)
{
    return type == 923;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 32008-32009. */
    return (float)3.14159265358979323846;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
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

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

int tr_projectile_ai_style_180(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float num2;
    float lerp_value;
    int32_t num3;

    if (!tr_projectile_style180_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_180 type=%d Projectile.cs 32001",
                                (int)proj->type);
    }

    /* Projectile.cs 32003. SoundEngine.PlaySound is SlotId.Invalid. */

    proj->local_ai[0] += 1.0f;
    num = 180.0f;
    /* Discarded hue: ai[0] / ((float)Math.PI * 2f). Projectile.cs 32008. */
    num2 = k_pi() / 9.0f;
    if (proj->local_ai[0] >= num)
        return tr_projectile_kill(sim, proj);

    proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;

    proj->scale = get_lerp_value(0.0f, 20.0f, proj->local_ai[0])
        * get_lerp_value(num, num - 60.0f, proj->local_ai[0]);
    lerp_value = get_lerp_value(50.0f, num, proj->local_ai[0]);
    proj->rotation = proj->ai[0] + lerp_value * num2;
    num3 = tr_f32_to_i32(proj->ai[1]);
    /* Main.npc.IndexInRange. Main.cs 1273, Length 201. */
    if (num3 >= 0 && num3 < TR_TICK_SIM_NPC_CAP) {
        if (num3 < sim->npc_count) {
            tr_tick_npc_t *npc = &sim->npcs[num3];
            if (npc->active && npc->type == 636) {
                set_center(proj,
                           npc->position.x + (float)(npc->width / 2),
                           npc->position.y + (float)(npc->height / 2));
            }
        }
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        {
            /* Projectile.cs 32029-32036: twelve-step CastLightOpen ray. */
            float vx = (float)cos((double)proj->rotation);
            float vy = (float)sin((double)proj->rotation);
            float hue = fmodf(proj->ai[0] / (k_pi() * 2.0f) + proj->local_ai[0] / num, 1.0f);
            float num4 = 800.0f * proj->scale;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            float num5;
            uint8_t cr, cg, cb;
            float lr, lg, lb;

            tr_projectile_hsl_to_rgb(hue, 1.0f, 0.85f, &cr, &cg, &cb);
            lr = (float)cr / 255.0f * proj->scale;
            lg = (float)cg / 255.0f * proj->scale;
            lb = (float)cb / 255.0f * proj->scale;
            for (num5 = 0.0f; num5 <= 1.0f; num5 += 1.0f / 12.0f) {
                int rc = tr_cast_light_point(sim,
                                             tr_f32_to_i32(cx + vx * num4 * num5) >> 4,
                                             tr_f32_to_i32(cy + vy * num4 * num5) >> 4, lr,
                                             lg, lb, 1);

                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else {
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
