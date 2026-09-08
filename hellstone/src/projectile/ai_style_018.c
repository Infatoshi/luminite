/* Exact port of Projectile.VanillaAI aiStyle 18 (ProjAIStyleID.Sickle).
 * Oracle: Projectile.cs 18903-18936 inline body.
 * Census ai_styles.json projectile style=18.
 *
 * Supported types: 44 (Demon Scythe hostile), 45 (Demon Scythe), 263 (Ice
 * Sickle), 274 (Death Sickle). Other sickle types fail closed. Dust is
 * presentation; Dust.NewDust screen-culls before RNG, then the caller still
 * writes Main.dust[6000].noGravity. SoundEngine is skipped under dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

static const int32_t k_style18_types[] = { 44, 45, 263, 274 };

int tr_projectile_style18_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style18_types) / sizeof(k_style18_types[0]); i++) {
        if (k_style18_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int style18_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    /* Projectile.cs 18932-18935. Two NewDust(27) then noGravity = true. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 18 Dust.NewDust on-screen Projectile.cs 18933");
    }
    for (i = 0; i < 2; i++) {
        rc = tr_projectile_dust_dummy_no_gravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_018(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 18 has no sim");
    if (!tr_projectile_style18_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 18 type=%d Projectile.cs 18903",
                                (int)proj->type);
    }

    /* Projectile.cs 18904-18907. PlaySound skipped under dedServ. */
    if (proj->ai[1] == 0.0f && proj->type == 44)
        proj->ai[1] = 1.0f;

    /* Projectile.cs 18909-18921. Ice Sickle / Death Sickle return from AI. */
    if (proj->type == 263 || proj->type == 274) {
        if (proj->type == 274 && proj->velocity.x < 0.0f)
            proj->sprite_direction = -1;
        proj->rotation += (float)proj->direction * 0.05f;
        proj->rotation += (float)proj->direction * 0.5f
            * ((float)proj->time_left / 180.0f);
        if (proj->type == 274) {
            proj->velocity.x *= 0.96f;
            proj->velocity.y *= 0.96f;
        } else {
            proj->velocity.x *= 0.95f;
            proj->velocity.y *= 0.95f;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 18923-18930. Demon Scythe delay, accel, then cap. */
    proj->rotation += (float)proj->direction * 0.8f;
    proj->ai[0] += 1.0f;
    if (!(proj->ai[0] < 30.0f)) {
        if (proj->ai[0] < 100.0f) {
            proj->velocity.x *= 1.06f;
            proj->velocity.y *= 1.06f;
        } else {
            proj->ai[0] = 200.0f;
        }
    }

    rc = style18_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
