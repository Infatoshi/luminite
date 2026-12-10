/* Exact port of Projectile.VanillaAI aiStyle 151 (SuperStar).
 * Oracle: Projectile.cs 28687-28689 dispatch and AI_151_SuperStar at
 * 16433-16460. Kill dust/gore at Projectile.cs 54442-54461. Census type
 * 728 only (Empress of Light Star Shooter); other types fail closed.
 * Dust.NewDust is real and screen-culled before RNG; PlaySound and the
 * Gore visual choice are skipped under Main.dedServ but their Main.rand
 * draws are not.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style151_types[] = { 728 };

int tr_projectile_style151_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style151_types) / sizeof(k_style151_types[0]); i++) {
        if (k_style151_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy around Vector2.Zero. Utils.cs 966-974. Cos/Sin of
     * double, then float; -0 becomes +0 via the + 0.0f center add. */
    tr_tick_vec2_t r;

    r.x = 0.0f + (p.x * (float)cos(radians) - p.y * (float)sin(radians));
    r.y = 0.0f + (p.x * (float)sin(radians) + p.y * (float)cos(radians));
    return r;
}

static int star_screen_intersects(const tr_tick_sim_t *sim,
                                  const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 16447 / 54457. Utils.CenteredRectangle of
     * screenPosition + screenSize/2 with size screenSize + (400,400). */
    float cx;
    float cy;
    float sx;
    float sy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t hx;
    int32_t hy;

    cx = sim->world.screen_position.x + (float)sim->world.screen_width * 0.5f;
    cy = sim->world.screen_position.y + (float)sim->world.screen_height * 0.5f;
    sx = (float)sim->world.screen_width + 400.0f;
    sy = (float)sim->world.screen_height + 400.0f;
    rx = tr_f32_to_i32(cx - sx / 2.0f);
    ry = tr_f32_to_i32(cy - sy / 2.0f);
    rw = tr_f32_to_i32(sx);
    rh = tr_f32_to_i32(sy);
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    /* Rectangle.Intersects: pure overlap test of the two integer rects. */
    return hx < rx + rw && rx < hx + (int32_t)proj->width
        && hy < ry + rh && ry < hy + (int32_t)proj->height;
}

int tr_projectile_ai_style_151(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 151 has no sim");
    if (!tr_projectile_style151_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 151 type=%d Projectile.cs 16433",
                                (int)proj->type);
    }

    /* Projectile.cs 16435-16438. */
    proj->alpha -= 10;
    if (proj->alpha < 100)
        proj->alpha = 100;

    /* Projectile.cs 16440-16443. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0)
        proj->sound_delay = 20 + tr_rng_next_max(&sim->main_rand, 40, 16441u);

    /* Projectile.cs 16445. */
    proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
        * 0.005f * (float)proj->direction;

    /* Projectile.cs 16446-16448: the rand draw is behind the screen check. */
    if (star_screen_intersects(sim, proj)
        && tr_rng_next_max(&sim->main_rand, 6, 16447u) == 0) {
        /* Utils.SelectRandom(Main.rand, 16, 17, 17, 17) is one Next(4). */
        int32_t gtype = tr_rng_next_max(&sim->main_rand, 4, 16448u) == 0
            ? 16 : 17;
        rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                             proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                             gtype, 1.0f, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 16450-16459. */
    for (i = 0; i < 2; i++) {
        if (tr_rng_next_max(&sim->main_rand, 8, 16451u) == 0) {
            int32_t ds = 6000;
            float vx;
            float vy;
            tr_tick_vec2_t rot;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 228, 0.0f, 0.0f,
                                 127, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            /* dust.velocity += velocity.RotatedBy(pi/8 * (1 - 2i)) * 0.2. */
            rot = vec_rotated_by(proj->velocity,
                                 (double)((float)3.14159265358979323846 / 8.0f
                                          * (float)(1 - 2 * i)));
            vx = 0.0f;
            vy = 0.0f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx + rot.x * 0.2f, vy + rot.y * 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_151_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    float step;
    int rc;
    int i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 151 Kill has no sim");
    if (!tr_projectile_style151_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 151 type=%d Projectile.cs 54442",
                                (int)proj->type);
    }

    /* Projectile.cs 54443-54446. PlaySound skipped under dedServ. */
    for (i = 0; i < 7; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                             proj->width, proj->height, 58,
                             proj->velocity.x * 0.1f, proj->velocity.y * 0.1f,
                             150, 0, 0, 0, 0, 0.8f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 54448-54450: 8 dust 278, CornflowerBlue. */
    for (step = 0.0f; step < 1.0f; step += 0.125f) {
        int32_t ds = 6000;
        tr_tick_vec2_t rot;
        float ang;
        float speed;

        ang = step * ((float)3.14159265358979323846 * 2.0f)
            + (float)tr_rng_next_double(&sim->main_rand, 54449u) * 0.5f;
        speed = 4.0f + (float)tr_rng_next_double(&sim->main_rand, 54449u) * 4.0f;
        rot.x = 0.0f;
        rot.y = 1.0f;
        rot = vec_rotated_by(rot, (double)ang);
        rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                             proj->position.y + (float)(proj->height / 2),
                             0, 0, 278, 0.0f, 0.0f, 150, 100, 149, 237, 255,
                             1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2),
                                  proj->position.y + (float)(proj->height / 2));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rot.x * speed,
                                      rot.y * speed);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 54452-54454: 4 dust 278, Gold. */
    for (step = 0.0f; step < 1.0f; step += 0.25f) {
        int32_t ds = 6000;
        tr_tick_vec2_t rot;
        float ang;
        float speed;

        ang = step * ((float)3.14159265358979323846 * 2.0f)
            + (float)tr_rng_next_double(&sim->main_rand, 54453u) * 0.5f;
        speed = 2.0f + (float)tr_rng_next_double(&sim->main_rand, 54453u) * 3.0f;
        rot.x = 0.0f;
        rot.y = 1.0f;
        rot = vec_rotated_by(rot, (double)ang);
        rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                             proj->position.y + (float)(proj->height / 2),
                             0, 0, 278, 0.0f, 0.0f, 150, 255, 215, 0, 255,
                             1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2),
                                  proj->position.y + (float)(proj->height / 2));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rot.x * speed,
                                      rot.y * speed);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 54456-54461: 7 gores behind the screen check. */
    if (star_screen_intersects(sim, proj)) {
        for (i = 0; i < 7; i++) {
            /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs
             * 762-765: one angle draw on the ellipse edge. */
            float ang = (float)3.14159265358979323846 * 2.0f
                * (float)tr_rng_next_double(&sim->main_rand, 54459u);
            int32_t gtype;
            tr_tick_vec2_t edge;
            float vlen;

            gtype = tr_rng_next_max(&sim->main_rand, 8, 54459u) == 0 ? 16 : 17;
            edge.x = (float)cos((double)ang) * 0.5f;
            edge.y = (float)sin((double)ang) * 0.5f;
            vlen = sqrtf(proj->velocity.x * proj->velocity.x
                         + proj->velocity.y * proj->velocity.y);
            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                 edge.x * vlen, edge.y * vlen, gtype, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
