/* Exact port of Projectile.AI_194_HorsemanPumpkin (type 1001, the Headless
 * Horseman's jack-o'-lantern). Oracle: Projectile.cs 28816-28818 dispatch,
 * body 29145-29180. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style194_supported_type(int32_t type)
{
    return type == 1001;
}

static float sign_f(float v)
{
    return (float)((v > 0.0f) - (v < 0.0f));
}

static float clampf(float v, float lo, float hi)
{
    /* Utils.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

/* Projectile.Opacity setter. Projectile.cs 459-461. */
static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    float a = (1.0f - value) * 255.0f;

    proj->alpha = (int32_t)clampf(a, 0.0f, 255.0f);
}

int tr_projectile_ai_style_194(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num = tr_f32_to_i32(proj->ai[0]);
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    float tx = cx, ty = cy, vx, vy;
    const float num3 = 4.0f, num4 = 5.0f, num5 = 0.4f, num6 = 0.4f;
    const int32_t num2 = 30;

    if (!tr_projectile_style194_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_194 type=%d Projectile.cs 29145",
                                (int)proj->type);
    /* Main.player.IndexInRange(num). */
    if (num >= 0 && num < 256) {
        const tr_tick_player_t *pl;

        if (num >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_194 player %d Projectile.cs 29149", (int)num);
        pl = &sim->players[num];
        if (pl->active && !pl->dead) {
            tx = pl->position.x + (float)(pl->width / 2);
            ty = pl->position.y + (float)(pl->height / 2);
        }
    }
    vx = tx - cx;
    vy = ty - cy;
    if (!(vy < (float)num2) || !(vy > (float)(-num2))) {
        float num7 = sign_f(vy) * num6;

        proj->velocity.y = clampf(proj->velocity.y + num7, 0.0f - num4, num4);
    }
    proj->velocity.x = clampf(proj->velocity.x + sign_f(vx) * num5, 0.0f - num3, num3);
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    proj->sprite_direction = !(proj->velocity.x < 0.0f) ? 1 : -1;
    if (proj->time_left < 6)
        set_opacity(proj, (1.0f - (float)proj->alpha / 255.0f) - 0.1f);
    else
        set_opacity(proj, (1.0f - (float)proj->alpha / 255.0f) + 1.0f / 30.0f);
    if (tr_rng_next_max(&sim->main_rand, 3, 29172u) != 0) {
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, proj->velocity.x, proj->velocity.y, 0, 0, 0, 0,
                                 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
