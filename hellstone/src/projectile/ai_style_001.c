/* Exact port of Projectile.AI_001 for wooden arrow and musket ball.
 * Oracle: Projectile.cs 38211-41241. Census ai_styles.json projectile style=1.
 *
 * Supported types: 1 (wooden arrow), 2 (flaming arrow), 14 (musket ball),
 * 81 (hostile wooden arrow, Goblin Archer), 82 (hostile flaming arrow),
 * 174 (ice spike, Spiked Ice Slime), 508 (javelin, Greek Skeleton),
 * 719 (Queen Bee stinger), 920/921/926 (Queen Slime minion and crystal
 * spikes).
 * Other AI_001 types fail closed. Type 2 has no extra AI_001 arm; its
 * Update dust is screen-culled. Dust, lighting, and sound are presentation;
 * dedServ plus the Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/npc/npc.h"
#include "terraria/rotate.h"
#include "terraria/dust_cull.h"
#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/projectile_defaults.h"
#include "terraria/world/dust_update.h"
#include "terraria/world.h"
#include "terraria/tile_query.h"
#include "terraria/collision_query.h"
#include "terraria/rng_stream.h"
#include "terraria/collision_query.h"
#include "terraria/light.h"

#include <math.h>

/* Lighting.AddLight((int)Center.X / 16, (int)Center.Y / 16, r, g, b) and
 * Lighting.AddLight(Center, r, g, b) for the projectile. */
static int light_tile(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, float r, float g,
                      float b)
{
    return tr_light_add(sim, (int32_t)(proj->position.x + (float)(proj->width / 2)) / 16,
                        (int32_t)(proj->position.y + (float)(proj->height / 2)) / 16, r, g, b);
}

static int light_center(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, float r, float g,
                        float b)
{
    return tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                            proj->position.y + (float)(proj->height / 2), r, g, b);
}

static const int32_t k_style1_types[] = { 442, 684, 438, 449, 357, 267, 344, 246, 311, 312, 477, 478, 479, 1, 2, 14, 408, 88, 248, 302, 323, 389, 484, 592, 601, 811, 814, 616, 634, 661, 706, 710, 711, 587, 660, 242, 265, 336, 337, 355, 424, 425, 426, 645, 819, 325, 345, 348, 349, 350, 38, 55, 81, 82, 83, 84, 98, 100, 110, 174, 176, 180, 257, 275, 276, 195, 606, 374, 376, 498, 508, 572, 594, 662, 671, 675, 676, 682, 685, 686, 719, 920, 921, 926, 962, 467, 468, 259, 576, 577, 581, 462, 622, 593, 184, 980, 299, 435, 436, 437, 472, 4, 5, 20, 36, 51, 117, 172, 41, 289, 474, 507, 981, 469, 485, 1006, 103, 104, 120, 278, 279, 282, 283, 284, 287, 495, 91, 89, 207, 225, 285, 286, 837, 158, 159, 160, 161, 605, 763, 772, 585, 270, 876, 178, 712, 635, 459, 440,
    /* Moon Lord bullets/arrows, Bone Glove skull, Sky Dragon's Fury shot,
     * Volatile Gelatin Ball (npc lane, gap probes). */
    532, 638, 639, 640, 709, 937,
    /* DD2 Ballista bolt 680 from the ballista rods (AI_137 child spawn):
     * no AI_001 type arm, runs the generic default. */
    680 };

static int32_t p587_round_even(double x)
{
    /* Math.Round(double), MidpointRounding.ToEven. */
    double fl, frac;
    int32_t n;

    if (x < 0.0)
        return -p587_round_even(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    return (n & 1) == 0 ? n : n + 1;
}

static uint8_t p587_clamp_u8(int32_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static double p587_hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb. Main.cs 41270-41287. */
    if (c < 0.0)
        c += 1.0;
    if (c > 1.0)
        c -= 1.0;
    if (6.0 * c < 1.0)
        return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0)
        return t2;
    if (3.0 * c < 2.0)
        return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

void tr_projectile_hsl_to_rgb(float hue, float sat, float lum, uint8_t *r, uint8_t *g,
                              uint8_t *b)
{
    /* Main.hslToRgb. Main.cs 41242-41267. */
    double num = (double)hue;
    double num2;
    double t;

    if (sat == 0.0f) {
        *r = *g = *b = p587_clamp_u8(p587_round_even((double)lum * 255.0));
        return;
    }
    if (!((double)lum < 0.5))
        num2 = (double)(lum + sat - lum * sat);
    else
        num2 = (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    *r = p587_clamp_u8(p587_round_even(p587_hue2rgb(num + 1.0 / 3.0, t, num2) * 255.0));
    *g = p587_clamp_u8(p587_round_even(p587_hue2rgb(num, t, num2) * 255.0));
    *b = p587_clamp_u8(p587_round_even(p587_hue2rgb(num - 1.0 / 3.0, t, num2) * 255.0));
}

void tr_projectile_hsl_full_sat_half_lum(float hue, uint8_t *r, uint8_t *g, uint8_t *b)
{
    tr_projectile_hsl_to_rgb(hue, 1.0f, 0.5f, r, g, b);
}

static float rnd_f(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rnd_circ(tr_tick_sim_t *sim, float hw, float hh, uint32_t site, float *x, float *y)
{
    /* Utils.NextVector2Circular: NextVector2Unit() * (hw, hh) * NextFloat(). */
    float a = 6.28318548f * rnd_f(sim, site);
    float m = rnd_f(sim, site);
    *x = (float)cos((double)a) * hw * m;
    *y = (float)sin((double)a) * hh * m;
}

static int dust_perfect(tr_tick_sim_t *sim, float px, float py, int32_t type, float vx, float vy,
                        int32_t *out)
{
    /* Dust.NewDustPerfect. Dust.cs 98-105. */
    int rc;
    *out = 6000;
    rc = tr_npc_dust_new(sim, px, py, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, out);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "position", px, py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "velocity", vx, vy);
    return rc;
}

static int p706_ember(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h)
{
    /* Projectile.cs 39669-39674: NewDustDirect(Center - Size / 4, w/2, h/2,
     * SelectRandom(6, 31, 31)). */
    int32_t dt = tr_rng_next_max(&sim->main_rand, 3, 39669u) == 0 ? 6 : 31;
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 2.3f, 2.3f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    return rc;
}

static int ring16_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type)
{
    /* Projectile.cs 39646-39658 (661) and 39734-39745 (706): 16 dusts on a
     * (1, 4) ellipse rotated to the velocity. */
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    float c2 = (float)cos((double)vr), s2 = (float)sin((double)vr);
    float num = 16.0f;
    int32_t k;

    for (k = 0; (float)k < num; k++) {
        double r = (double)((float)k * (6.28318548f / num));
        float c = (float)cos(r), sn = (float)sin(r);
        /* -(Vector2.UnitY.RotatedBy(r)): member access binds before negation. */
        float rx = -(0.0f + (0.0f * c - 1.0f * sn)), ry = -(0.0f + (0.0f * sn + 1.0f * c));
        float sx = 0.0f + rx * 1.0f, sy = 0.0f + ry * 4.0f;
        float tx = 0.0f + (sx * c2 - sy * s2), ty = 0.0f + (sx * s2 + sy * c2);
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;
        int rc = tr_npc_dust_new(sim, cx, cy, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + tx, cy + ty);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 4.0f + proj->velocity.x * 0.3f,
                                      vy * 4.0f + proj->velocity.y * 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static void rot_by(float x, float y, double r, float *ox, float *oy)
{
    /* Utils.RotatedBy, default center. Utils.cs 966-974. */
    float c = (float)cos(r), sn = (float)sin(r);

    *ox = 0.0f + (x * c - y * sn);
    *oy = 0.0f + (x * sn + y * c);
}

static void rot_by_random(tr_tick_sim_t *sim, float x, float y, double max, uint32_t site,
                          float *ox, float *oy)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, x, y, max, site);

    *ox = r.x;
    *oy = r.y;
}

static int p634_side_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, double spread,
                          int32_t type, int32_t alpha, float scale, float vmul, uint32_t site,
                          int32_t *out)
{
    /* -Vector2.UnitX.RotatedByRandom(spread).RotatedBy(velocity.ToRotation()),
     * NewDust(position, width, height, type, 0, 0, alpha, default, scale),
     * velocity *= vmul, position = Center + v * width / 2f. */
    float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    float x, y;
    int32_t ds = 6000;
    int rc;

    rot_by_random(sim, 1.0f, 0.0f, spread, site, &x, &y);
    rot_by(x, y, (double)vr, &x, &y);
    x = -x;
    y = -y;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, &ds);
    *out = ds;
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, vmul, vmul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2)
                                      + x * (float)proj->width / 2.0f,
                                  proj->position.y + (float)(proj->height / 2)
                                      + y * (float)proj->width / 2.0f);
    return rc;
}

static int p634_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *killed)
{
    /* Nebula Arcanum 634 / 635. Projectile.cs 38560-38724. Sound and
     * AddLight are presentation. */
    static const int32_t k_sel5[5] = { 242, 73, 72, 71, 255 };
    static const int32_t k_sel3[3] = { 242, 59, 88 };
    float num28 = 5.0f, num29 = 250.0f, num30 = 6.0f, v9x = 8.0f, v9y = 10.0f, num31 = 1.2f;
    int32_t maxu = proj->extra_updates + 1;
    int32_t num32 = 4 * maxu;
    int32_t num33 = k_sel5[tr_rng_next_max(&sim->main_rand, 5, 38567u)];
    int32_t num34 = 255, k, ds;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int rc;

    *killed = 0;
    if (proj->type == 635) {
        v9x = 10.0f;
        v9y = 20.0f;
        num31 = 1.0f;
        num29 = 500.0f;
        num34 = 88;
        num32 = 3 * maxu;
        num33 = k_sel3[tr_rng_next_max(&sim->main_rand, 3, 38575u)];
    }
    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = 1.0f;
        proj->local_ai[0] = (float)(-tr_rng_next_max(&sim->main_rand, 48, 38580u));
    } else if (proj->ai[1] == 1.0f && proj->owner == sim->world.my_player) {
        int32_t num35 = -1, n = sim->npc_count < 200 ? sim->npc_count : 200;
        float num36 = num29;
        tr_collision_query_t cq;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (k = 0; k < n; k++) {
            const tr_tick_npc_t *o = &sim->npcs[k];
            float ox, oy, d;

            /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
            if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                  && !o->friendly && !o->immortal))
                continue;
            ox = o->position.x + (float)(o->width / 2);
            oy = o->position.y + (float)(o->height / 2);
            d = (float)sqrt((double)((ox - cx) * (ox - cx) + (oy - cy) * (oy - cy)));
            if (d < num36 && num35 == -1
                && tr_collision_can_hit_line(&cq, cx, cy, 1, 1, ox, oy, 1, 1)) {
                num36 = d;
                num35 = k;
            }
        }
        if (num36 < 20.0f) {
            *killed = 1;
            return tr_projectile_kill(sim, proj);
        }
        if (num35 != -1) {
            proj->ai[1] = num28 + 1.0f;
            proj->ai[0] = (float)num35;
            proj->net_update = 1;
        }
    } else if (proj->ai[1] > num28) {
        int32_t num39 = tr_f32_to_i32(proj->ai[0]);
        const tr_tick_npc_t *o;

        proj->ai[1] += 1.0f;
        if (num39 < 0 || num39 >= 200)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "634 target %d Projectile.cs 38610",
                                    (int)num39);
        o = &sim->npcs[num39];
        if (!o->active || !(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                            && !o->friendly && !o->immortal)) {
            proj->ai[1] = 1.0f;
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
        } else {
            float vx = o->position.x + (float)(o->width / 2) - cx;
            float vy = o->position.y + (float)(o->height / 2) - cy;
            float len = (float)sqrt((double)(vx * vx + vy * vy));
            float num40 = 30.0f;

            if (len < 20.0f) {
                *killed = 1;
                return tr_projectile_kill(sim, proj);
            }
            if (!(vx == 0.0f && vy == 0.0f)) {
                float inv = 1.0f / len;

                vx = vx * inv * num30;
                vy = vy * inv * num30;
            }
            /* FNA Vector2 / float multiplies by the reciprocal. */
            proj->velocity.x = (proj->velocity.x * (num40 - 1.0f) + vx) * (1.0f / num40);
            proj->velocity.y = (proj->velocity.y * (num40 - 1.0f) + vy) * (1.0f / num40);
        }
    }
    if (proj->ai[1] >= 1.0f && proj->ai[1] < num28) {
        proj->ai[1] += 1.0f;
        if (proj->ai[1] == num28)
            proj->ai[1] = 1.0f;
    }
    proj->alpha -= 40;
    if (proj->alpha < 0)
        proj->alpha = 0;
    proj->sprite_direction = proj->direction;
    proj->frame_counter++;
    if (proj->frame_counter >= num32) {
        proj->frame++;
        proj->frame_counter = 0;
        if (proj->frame >= 4)
            proj->frame = 0;
    }
    /* Lighting.AddLight(Center, rgb2). Projectile.cs 38646-38655. */
    {
        int lrc = proj->type == 635 ? light_center(sim, proj, 0.4f, 0.6f, 0.9f)
                                    : light_center(sim, proj, 0.7f, 0.1f, 0.5f);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] == 48.0f) {
        proj->local_ai[0] = 0.0f;
    } else if (proj->alpha == 0) {
        for (k = 0; k < 2; k++) {
            float ang = proj->local_ai[0] * (3.14159274f / 24.0f) + (float)k * 3.14159274f;
            float ux, uy, px, py, tx, ty, inv;
            float rc2 = (float)cos((double)proj->rotation), rs2 = (float)sin((double)proj->rotation);

            rot_by(0.0f, 1.0f, (double)ang, &ux, &uy);
            ux = -ux * v9x - rc2 * 10.0f;
            uy = -uy * v9y - rs2 * 10.0f;
            ds = 6000;
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, num34, 0.0f, 0.0f, 160, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", num31);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            px = cx + ux + proj->velocity.x * 2.0f;
            py = cy + uy + proj->velocity.y * 2.0f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            tx = cx + proj->velocity.x * 2.0f * 8.0f - px;
            ty = cy + proj->velocity.y * 2.0f * 8.0f - py;
            inv = 1.0f / (float)sqrt((double)(tx * tx + ty * ty));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          tx * inv * 2.0f + proj->velocity.x * 2.0f,
                                          ty * inv * 2.0f + proj->velocity.y * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 12, 38671u) == 0) {
        rc = p634_side_dust(sim, proj, 0.19634954631328583, 31, 100, 1.0f, 0.1f, 38673u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &cx, &cy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + proj->velocity.x * 2.0f,
                                      cy + proj->velocity.y * 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 64, 38681u) == 0) {
        rc = p634_side_dust(sim, proj, 0.39269909262657166, 31, 155, 0.8f, 0.3f, 38683u, &ds);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 38687u) == 0)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 4, 38692u) == 0) {
        for (k = 0; k < 2; k++) {
            rc = p634_side_dust(sim, proj, 0.7853981852531433, num33, 0, 1.2f, 0.3f, 38694u,
                                &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 38699u) == 0)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 12, 38706u) == 0 && proj->type == 634) {
        rc = p634_side_dust(sim, proj, 0.19634954631328583, num34, 100, 1.0f, 0.3f, 38707u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 38715u) == 0 && proj->type == 635) {
        rc = p634_side_dust(sim, proj, 0.19634954631328583, num34, 100, 1.0f, 0.3f, 38716u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static const float k_pi_f1 = 3.1415927f;

static float angle_lerp1(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1160. */
    float angle, num;
    if (target < cur) {
        num = target + k_pi_f1 * 2.0f;
        angle = (num - cur > cur - target) ? cur + (target - cur) * amount
                                            : cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi_f1 * 2.0f;
        angle = (target - cur > cur - num) ? cur + (num - cur) * amount
                                            : cur + (target - cur) * amount;
    }
    return tr_projectile_wrap_angle(angle); /* MathHelper.WrapAngle */
}

/* -UnitX.RotatedByRandom(max).RotatedBy(velocity.ToRotation()). */
static void back_dir(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, double max,
                     uint32_t site, float *ox, float *oy)
{
    double a = tr_rng_next_double(&sim->main_rand, site) * max;
    double b = tr_rng_next_double(&sim->main_rand, site) * max;
    float rx, ry;
    rot_by(-1.0f, -0.0f, a - b, &rx, &ry);
    rot_by(rx, ry, (double)(float)atan2((double)proj->velocity.y, (double)proj->velocity.x), ox,
         oy);
}

/* Cultist fireballs 467 and 468. Projectile.cs 38310-38558 (critters lane). */
static int cultist_fireball(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *killed)
{
    int is467 = proj->type == 467;
    int dtype = is467 ? 6 : 27;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int rc, k;
    *killed = 0;
    if (proj->ai[1] == 0.0f) {
        proj->ai[1] = 1.0f;
    } else if (proj->ai[1] == 1.0f && sim->world.net_mode != 1) {
        int32_t num2 = -1;
        float num3 = 2000.0f;
        tr_collision_query_t cq;
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (k = 0; k < 255 && k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            const tr_tick_player_t *pl = &sim->players[k];
            float pcx, pcy, d;
            if (!pl->active || pl->dead)
                continue;
            pcx = pl->position.x + (float)(pl->width / 2);
            pcy = pl->position.y + (float)(pl->height / 2);
            d = (float)sqrt((double)((pcx - cx) * (pcx - cx) + (pcy - cy) * (pcy - cy)));
            if ((d < num3 || num2 == -1) && tr_collision_can_hit(&cq, cx, cy, 1, 1, pcx, pcy, 1, 1)) {
                num3 = d;
                num2 = k;
            }
        }
        if (num3 < 20.0f) {
            *killed = 1;
            return tr_projectile_kill(sim, proj);
        }
        if (num2 != -1) {
            proj->ai[1] = 21.0f;
            proj->ai[0] = (float)num2;
            proj->net_update = 1;
        }
    } else if (proj->ai[1] > 20.0f && proj->ai[1] < 200.0f) {
        int32_t pi = (int32_t)proj->ai[0];
        const tr_tick_player_t *pl;
        proj->ai[1] += 1.0f;
        if (pi < 0 || pi >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_001 467 target index Projectile.cs 38342");
        pl = &sim->players[pi];
        if (!pl->active || pl->dead) {
            proj->ai[1] = 1.0f;
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
        } else {
            float num6 = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            float vx = pl->position.x + (float)(pl->width / 2) - cx;
            float vy = pl->position.y + (float)(pl->height / 2) - cy;
            float tgt, num7, len;
            if ((float)sqrt((double)(vx * vx + vy * vy)) < 20.0f) {
                *killed = 1;
                return tr_projectile_kill(sim, proj);
            }
            tgt = (float)atan2((double)vy, (double)vx);
            if (vx == 0.0f && vy == 0.0f)
                tgt = num6;
            num7 = angle_lerp1(num6, tgt, is467 ? 0.008f : 0.01f);
            len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                       + proj->velocity.y * proj->velocity.y));
            rot_by(len, 0.0f, (double)num7, &proj->velocity.x, &proj->velocity.y);
        }
    }
    if (proj->ai[1] >= 1.0f && proj->ai[1] < 20.0f) {
        proj->ai[1] += 1.0f;
        if (proj->ai[1] == 20.0f)
            proj->ai[1] = 1.0f;
    }
    proj->alpha -= 40;
    if (proj->alpha < 0)
        proj->alpha = 0;
    proj->sprite_direction = proj->direction;
    proj->frame_counter++;
    if (proj->frame_counter >= 3) {
        proj->frame++;
        proj->frame_counter = 0;
        if (proj->frame >= 4)
            proj->frame = 0;
    }
    rc = is467 ? tr_light_add_pos(sim, cx, cy, 1.1f, 0.9f, 0.4f)
               : tr_light_add_pos(sim, cx, cy, 0.2f, 0.1f, 0.6f);
    if (rc != TR_TICK_OK)
        return rc;
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] == 12.0f) {
        proj->local_ai[0] = 0.0f;
        for (k = 0; k < 12; k++) {
            float sx = 1.0f * (float)(-proj->width) / 2.0f, sy = 0.0f * (float)(-proj->width) / 2.0f;
            float rx, ry, dpx, dpy, nx, ny, inv;
            int32_t ds = 6000;
            rot_by(-0.0f, -1.0f, (double)((float)k * k_pi_f1 / 6.0f), &rx, &ry);
            sx += rx * 8.0f;
            sy += ry * 16.0f;
            rot_by(sx, sy, (double)(proj->rotation - k_pi_f1 / 2.0f), &rx, &ry);
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, dtype, 0.0f, 0.0f, 160, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            dpx = cx + rx;
            dpy = cy + ry;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", dpx, dpy);
            nx = cx - proj->velocity.x * 3.0f - dpx;
            ny = cy - proj->velocity.y * 3.0f - dpy;
            inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * inv * 1.25f, ny * inv * 1.25f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 4, 38392u) == 0) {
        float bx, by;
        int32_t ds = 6000;
        back_dir(sim, proj, 0.19634954631328583, 38394u, &bx, &by);
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + bx * (float)proj->width / 2.0f,
                                      cy + by * (float)proj->width / 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 32, 38402u) == 0) {
        float bx, by;
        int32_t ds = 6000;
        back_dir(sim, proj, 0.39269909262657166, 38404u, &bx, &by);
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 155, 0, 0, 0, 0, 0.8f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + bx * (float)proj->width / 2.0f,
                                      cy + by * (float)proj->width / 2.0f);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 38408u) == 0)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 38413u) == 0) {
        for (k = 0; k < 2; k++) {
            float bx, by;
            int32_t ds = 6000;
            back_dir(sim, proj, 0.7853981852531433, 38415u, &bx, &by);
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + bx * (float)proj->width / 2.0f,
                                          cy + by * (float)proj->width / 2.0f);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 38421u) == 0)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int solid_tile_wg(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51934: out of range
     * throws and the catch returns false. */
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t bits;
    int32_t t;

    if (i < 0 || j < 0 || i >= sim->world.max_tiles_x || j >= sim->world.max_tiles_y)
        return 0;
    id = tr_tile_id(w, i, j);
    bits = w->state[id].bits;
    t = (int32_t)w->tile_type[id];
    return (bits & TR_STATE_ACTIVE) != 0 && t < 699 && sim->world.tile_solid[t]
        && !sim->world.tile_solid_top[t] && (bits & (UINT32_C(1) << 24)) == 0
        && ((bits >> 25) & 7u) == 0 && (bits & TR_STATE_ACTUATED) == 0;
}

int tr_projectile_style1_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style1_types) / sizeof(k_style1_types[0]); i++) {
        if (k_style1_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_001(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag3;
    int flag4;
    int flag7;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_001 has no sim");
    if (!tr_projectile_style1_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_001 type=%d Projectile.cs 38211",
                                (int)proj->type);
    }

    if (proj->type == 469 && proj->wet && !proj->honey_wet && !proj->shimmer_wet) {
        /* Bee Arrow. Projectile.cs 38213-38214. Kill() does not return; the
         * rest of AI_001 still runs. */
        int rck = tr_projectile_kill(sim, proj);

        if (rck != TR_TICK_OK)
            return rck;
    }

    if (proj->type == 601) {
        /* Portal gun bolt. Projectile.cs 38216-38261. Sound is presentation. PortalHelper.GetPortalColor at netMode 0. */
        uint8_t cr, cg, cb;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t k;
        int rc;

        if ((int32_t)proj->ai[0] != 0)
            tr_projectile_hsl_to_rgb(0.52f, 1.0f, 0.6f, &cr, &cg, &cb);
        else
            tr_projectile_hsl_to_rgb(0.12f, 1.0f, 0.5f, &cr, &cg, &cb);
        /* Lighting.AddLight(Center + velocity * 3, portalColor.ToVector3() *
         * 0.5). Projectile.cs 38218-38220. */
        rc = tr_light_add_pos(sim, cx + proj->velocity.x * 3.0f, cy + proj->velocity.y * 3.0f,
                              (float)cr / 255.0f * 0.5f, (float)cg / 255.0f * 0.5f,
                              (float)cb / 255.0f * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->alpha > 0 && proj->alpha <= 15) {
            for (k = 0; k < 4; k++) {
                int32_t ds = 6000;
                float rx, ry;

                rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 264, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
                /* Utils.RandomVector2(rand, -1, 1). */
                rx = 2.0f * (float)tr_rng_next_double(&sim->main_rand, 38227u) + -1.0f;
                ry = 2.0f * (float)tr_rng_next_double(&sim->main_rand, 38227u) + -1.0f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 2.0f + rx,
                                          proj->velocity.y * 2.0f + ry);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, 255);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ds >= 0 && ds < 6000)
                    tr_world_dust_custom_set_player(sim, ds, proj->owner);
            }
        }
        proj->alpha -= 15;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (++proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            if (++proj->frame >= sim->world.proj_frames[proj->type])
                proj->frame = 0;
        }
        if (proj->alpha == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 263, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
            if (rc == TR_TICK_OK) /* velocity / 4f is a 0.25 multiply. */
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.25f,
                                          proj->velocity.y * 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, 255);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 472) {
        /* Web spit. Projectile.cs 38263-38280. Sound is presentation. */
        int32_t ds = 6000, k;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 30, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.75f,
                                          proj->velocity.y * 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->local_ai[0] == 0.0f) {
            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 20; k++) {
                float vx = 0.0f, vy = 0.0f;

                ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 30, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc != TR_TICK_OK)
                    return rc;
                vx *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 38276u) * 0.01f;
                vy *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 38277u) * 0.01f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 436) {
        /* Martian blaster bolt. Projectile.cs 38288-38302. Sound skipped. */
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= 4)
                proj->frame = 0;
        }
        /* Projectile.cs 38307. */
        {
            int lrc = light_tile(sim, proj, 0.3f, 1.1f, 0.5f);

            if (lrc != TR_TICK_OK)
                return lrc;
        }
    }
    if (proj->type == 634 || proj->type == 635) {
        int killed = 0;
        int rc = p634_ai(sim, proj, &killed);

        if (rc != TR_TICK_OK || killed)
            return rc;
    }

    if (proj->type == 467 || proj->type == 468) {
        int killed = 0;
        int rc = cultist_fireball(sim, proj, &killed);
        if (rc != TR_TICK_OK || killed)
            return rc;
    }

    if (proj->type == 606 || proj->type == 449 || proj->type == 440) {
        /* Scutlix laser 606, saucer turret laser 449 and Laser Machinegun
         * laser 440. Projectile.cs 38833-38877. */
        float num56 = proj->type == 606 ? 150.0f : 100.0f;
        float num57 = proj->type == 606 ? 5.0f : 3.0f;

        if (proj->alpha > 0)
            proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
        {
            /* Projectile.cs 38843-38847. */
            int lrc = proj->type == 606   ? light_center(sim, proj, 0.7f, 0.3f, 0.3f)
                      : proj->type == 440 ? light_tile(sim, proj, 0.25f, 0.4f, 0.7f)
                                          : light_tile(sim, proj, 0.7f, 0.65f, 0.3f);

            if (lrc != TR_TICK_OK)
                return lrc;
        }
        if (proj->ai[1] == 0.0f) {
            proj->local_ai[0] += num57;
            if (proj->local_ai[0] == num57 * 1.0f && proj->type == 606) {
                int k;

                for (k = 0; k < 4; k++) {
                    int32_t ds = 6000;
                    float dvx, dvy;
                    int rc = tr_npc_dust_new(sim,
                                             proj->position.x + (float)(proj->width / 2)
                                                 - proj->velocity.x * 0.5f,
                                             proj->position.y + (float)(proj->height / 2)
                                                 - proj->velocity.y * 0.5f,
                                             0, 0, 182, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.4f, &ds);

                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* velocity *= 0.2f; velocity += velocity / 10f (reciprocal multiply). */
                    dvx *= 0.2f;
                    dvy *= 0.2f;
                    dvx += proj->velocity.x * (1.0f / 10.0f);
                    dvy += proj->velocity.y * (1.0f / 10.0f);
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (proj->local_ai[0] > num56)
                proj->local_ai[0] = num56;
        } else {
            proj->local_ai[0] -= num57;
            if (proj->local_ai[0] <= 0.0f)
                return tr_projectile_kill(sim, proj);
        }
    }

    if (proj->type == 323) {
        /* Projectile.cs 38282-38286. */
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 592) {
        /* Projectile.cs 38903-38904. */
        int lrc = light_tile(sim, proj, 0.15f, 0.15f, 0.4f);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 484) {
        /* Projectile.cs 39556-39563. */
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f;
        int lrc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                  proj->height, 78, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (lrc == TR_TICK_OK)
            lrc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (lrc == TR_TICK_OK)
            lrc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (lrc == TR_TICK_OK)
            lrc = tr_npc_dust_set_f32(sim, ds, "scale", 0.75f);
        if (lrc == TR_TICK_OK)
            lrc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (lrc != TR_TICK_OK)
            return lrc;
        px = (px + proj->position.x + (float)(proj->width / 2)) / 2.0f;
        py = (py + proj->position.y + (float)(proj->height / 2)) / 2.0f;
        {
            float m = (float)tr_rng_next_range(&sim->main_rand, 0, 101, 39562u);

            px += proj->velocity.x * m * 0.01f;
            py += proj->velocity.y * m * 0.01f;
        }
        lrc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 876) {
        /* Zapinator. Projectile.cs 39792-39803. */
        proj->tile_collide = proj->ai[1] == 0.0f;
        if (proj->alpha > 0)
            proj->alpha -= 10;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 88) {
        /* Projectile.cs 39805-39811. */
        if (proj->alpha > 0)
            proj->alpha -= 10;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 684) {
        /* Flying Dragon sonic boom. Projectile.cs 39003-39024. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float rx, ry;
        tr_tick_vec2_t r;
        int32_t ds = 6000;
        int rc;

        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
        proj->local_ai[0] += 1.0f;
        /* Utils.RandomVector2(rand, -0.5, 0.5) * (20, 80), rotated. */
        rx = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 39010u) + -0.5f;
        ry = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 39010u) + -0.5f;
        r = tr_rotated_by(rx * 20.0f, ry * 80.0f,
                          (double)(float)atan2((double)proj->velocity.y,
                                               (double)proj->velocity.x));
        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 60, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", 127);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + r.x, cy + r.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, ds, "color", 255, 255, 255, 0);
        if (rc == TR_TICK_OK)
            rc = light_center(sim, proj, 1.1f, 0.3f, 0.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 408) {
        /* Mini Sharkron. Projectile.cs 39027-39033. */
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
    }
    if (proj->type == 459) {
        /* Charged Blaster orb. Projectile.cs 38726-38763. */
        int32_t num51, k, sz;
        float cx, cy;
        int rc;

        proj->alpha -= 30;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= 3)
                proj->frame = 0;
        }
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        proj->scale = proj->ai[1];
        sz = (int32_t)(22.0f * proj->scale);
        proj->width = sz;
        proj->height = sz;
        proj->position.x = cx - (float)(sz / 2);
        proj->position.y = cy - (float)(sz / 2);
        rc = light_tile(sim, proj, 0.4f, 0.85f, 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
        if ((double)proj->scale < 0.85) {
            num51 = tr_rng_next_max(&sim->main_rand, 3, 38747u) == 0 ? 1 : 0;
        } else {
            num51 = 1;
            proj->penetrate = -1;
            proj->max_penetrate = -1;
        }
        for (k = 0; k < num51; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, proj->velocity.x, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                 &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_position(sim, ds, -3.0f, -3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK) {
                float inv = 1.0f / 3.0f;

                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * inv,
                                          proj->velocity.y * inv);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha",
                                         255 - (int32_t)(255.0f * proj->scale));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 709) {
        /* Sky Dragon's Fury shot. Projectile.cs 38765-38798. Lighting and
         * sound are presentation. */
        proj->alpha -= 30;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= 3)
                proj->frame = 0;
        }
        proj->ai[1] += 1.0f;
        if (proj->ai[1] >= 30.0f) {
            int rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    }
    if (proj->type == 442) {
        /* Electrosphere missile. Projectile.cs 38790-38831. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float tx = proj->ai[0] * 16.0f + 8.0f, ty = proj->ai[1] * 16.0f + 8.0f;

        proj->frame = 0;
        if (proj->alpha != 0) {
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] >= 4.0f) {
                proj->alpha -= 90;
                if (proj->alpha < 0) {
                    proj->alpha = 0;
                    proj->local_ai[0] = 2.0f;
                }
            }
        }
        if ((float)sqrt((double)((cx - tx) * (cx - tx) + (cy - ty) * (cy - ty))) <= 16.0f)
            return tr_projectile_kill(sim, proj);
        if (proj->alpha == 0) {
            int rc;

            proj->local_ai[1] += 1.0f;
            if (proj->local_ai[1] >= 120.0f)
                return tr_projectile_kill(sim, proj);
            rc = light_tile(sim, proj, 0.3f, 0.45f, 0.8f);
            if (rc != TR_TICK_OK)
                return rc;
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] == 3.0f) {
                int32_t k;

                proj->local_ai[0] = 0.0f;
                for (k = 0; k < 8; k++) {
                    tr_tick_vec2_t u = tr_rotated_by(0.0f, 1.0f,
                                                     (double)((float)k * 3.14159274f / 4.0f));
                    float sx = -8.0f + (-u.x) * 2.0f, sy = 0.0f + (-u.y) * 4.0f;
                    tr_tick_vec2_t r = tr_rotated_by(sx, sy,
                                                     (double)(proj->rotation - 3.14159274f / 2.0f));
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 135, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                         &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + r.x, cy + r.y);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.66f,
                                                  proj->velocity.y * 0.66f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    if (proj->type == 438) {
        /* Projectile.cs 38879-38880. */
        int lrc = light_tile(sim, proj, 0.4f, 0.1f, 0.2f);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 593) {
        /* Ancient Doom bolt: frame cycle and dust 240. Projectile.cs
         * 38882-38901 (critters lane). Lighting is presentation. */
        {
            /* Projectile.cs 38883. */
            int lrc = light_tile(sim, proj, 0.4f, 0.1f, 0.3f);

            if (lrc != TR_TICK_OK)
                return lrc;
        }
        if (++proj->frame_counter >= 12) {
            if (++proj->frame >= tr_proj_sets_main_proj_frames(593))
                proj->frame = 0;
            proj->frame_counter = 0;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 38890u) == 0) {
            float vx, vy, cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            int32_t ds = 6000;
            int rc;
            rot_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 38891u, &vx, &vy);
            rc = tr_npc_dust_new(sim, cx - vx * 8.0f, cy - vy * 8.0f, 0, 0, 240, 0.0f, 0.0f, 0,
                                 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * 8.0f * proj->scale,
                                          cy - vy * 8.0f * proj->scale);
            /* velocity = rotated * 2, then Vector2.Zero. */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         0.5f + (float)tr_rng_next_double(&sim->main_rand, 38897u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 462) {
        /* Phantasmal Bolt trail. Projectile.cs 38906-38917 (critters lane). */
        int32_t ds = 6000;
        float px, py;
        int rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                 proj->position.y + (float)(proj->height / 2), 0, 0, 229, 0.0f,
                                 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x, proj->velocity.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 1.0f * 4.0f, py - 1.0f * 4.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc != TR_TICK_OK)
            return rc;
        if (++proj->frame_counter >= 9) {
            proj->frame_counter = 0;
            if (++proj->frame >= 5)
                proj->frame = 0;
        }
    }

    if (proj->type == 437) {
        /* Martian brain-scrambler bolt. Projectile.cs 38920-38947. */
        int32_t k;
        int rc;

        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        if (proj->local_ai[0] == 0.0f) {
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);

            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 4; k++) {
                int32_t ds = 6000;
                float dx = 0.0f, dy = 0.0f;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 226, proj->velocity.x, 0.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", dx + (cx - dx) * 0.25f,
                                              dy + (cy - dy) * 0.25f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.66f,
                                                  proj->velocity.y * 0.66f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->ai[0] < 16.0f) {
            for (k = 0; k < 2; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 226, proj->velocity.x, 0.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(
                        sim, ds, "position",
                        proj->position.x + (float)((proj->direction == 1 ? 1 : 0) * proj->width),
                        proj->position.y + (float)(2 + (proj->height - 4) * k));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 38213-39514: type-specific dust/sound/kill. Types 1, 2,
     * and 14 take none of those branches. The C# chain opens with 435
     * (Projectile.cs 38949-38960). */
    if (proj->type == 435) {
        /* Martian ray gun bolt. Sound is presentation. */
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->sprite_direction = proj->direction;
        /* Projectile.cs 38960-38966. */
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= 4)
                proj->frame = 0;
        }
        {
            /* Projectile.cs 38968. */
            int lrc = light_tile(sim, proj, 0.3f, 0.8f, 1.1f);

            if (lrc != TR_TICK_OK)
                return lrc;
        }
    } else if (proj->type == 174) {
        /* Projectile.cs 39061-39076. Culled dust at oldPosition - v * 3. */
        if (proj->alpha == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->old_position.x - proj->velocity.x * 3.0f,
                                     proj->old_position.y - proj->velocity.y * 3.0f,
                                     proj->width, proj->height, 76, 0.0f, 0.0f,
                                     50, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
    } else if (proj->type == 605) {
        /* Slime spike (NPC 535). Projectile.cs 39078-39126 with num70 = 4,
         * Color(78, 136, 255, 150), scale 1.2, noGravity, num72 = 0. */
        if (proj->alpha == 0 && tr_rng_next_max(&sim->main_rand, 3, 39084u) == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x + proj->velocity.x,
                                     proj->position.y + proj->velocity.y, proj->width,
                                     proj->height, 4, 0.0f, 0.0f, 50, 78, 136, 255, 150, 1.2f,
                                     &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                              proj->velocity.y * 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
    } else if (proj->type == 920 || proj->type == 921 || proj->type == 926
               || proj->type == 937) {
        /* Projectile.cs 39078-39126 (critters lane). Sound is presentation. */
        if (proj->type == 920 && proj->frame_counter == 0) {
            proj->frame_counter = 1;
            proj->frame = tr_rng_next_max(&sim->main_rand, 3, 39081u);
        }
        if ((proj->type == 926 || proj->type == 937) && proj->alpha == 0
            && tr_rng_next_max(&sim->main_rand, 3, 39084u) == 0) {
            uint8_t cr, cg, cb;
            int32_t ds = 6000;
            int ng, rc;
            tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
            ng = 1;
            if (proj->type == 926) {
                ng = tr_rng_next_max(&sim->main_rand, 2, 39100u) == 0;
                rc = tr_npc_dust_new(sim, proj->position.x - 8.0f + proj->velocity.x,
                                     proj->position.y - 8.0f + proj->velocity.y,
                                     proj->width + 16, proj->height + 16, 4, 0.0f, 0.0f, 50,
                                     cr, cg, cb, 150, 1.2f, &ds);
            } else {
                /* Volatile Gelatin Ball: num72 = 0. Projectile.cs 39104-39107. */
                rc = tr_npc_dust_new(sim, proj->position.x + proj->velocity.x,
                                     proj->position.y + proj->velocity.y,
                                     proj->width, proj->height, 4, 0.0f, 0.0f, 50,
                                     cr, cg, cb, 150, 1.2f, &ds);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                              proj->velocity.y * 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", ng);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        /* Projectile.cs 39123: 937 keeps ai[1] untouched. */
        if (proj->type != 937 && proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
    } else if (proj->type == 176) {
        /* Projectile.cs 39128-39144 (jungle spike). Culled dust at
         * oldPosition; lighting is presentation. */
        if (proj->alpha == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->old_position.x, proj->old_position.y,
                                     proj->width, proj->height, 22, 0.0f, 0.0f,
                                     100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.15f, 0.15f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.8f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
    } else if ((proj->type == 257 || proj->type == 259) && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39273-39276 (Ice Golem frost beam); 259 Golem eye
         * laser 39224-39227 (critters lane). */
        proj->ai[1] = 1.0f;
    } else if (proj->type == 577 && proj->sound_delay == 0) {
        /* Storm Diver bullet muzzle dust. Projectile.cs 39321-39334 (critters lane). */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                         + proj->velocity.y * proj->velocity.y));
        float nx = 0.0f, ny = 0.0f;
        int k;
        proj->sound_delay = -1;
        if (!(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) && len == len
            && proj->velocity.x == proj->velocity.x && proj->velocity.y == proj->velocity.y) {
            float inv = 1.0f / len;
            nx = proj->velocity.x * inv;
            ny = proj->velocity.y * inv;
        }
        for (k = 0; k < 5; k++) {
            int32_t num85 = k != 0 ? 3 : 0, ds = 6000;
            float num86 = k == 0 ? 12.0f + 8.0f * (float)tr_rng_next_double(&sim->main_rand, 39326u)
                                 : 12.0f * (float)tr_rng_next_double(&sim->main_rand, 39326u);
            float rot = 0.0f + 3.1415927f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 39327u);
            float ux = (float)cos((double)rot) * 1.0f, uy = (float)sin((double)rot) * 1.0f;
            float f = (float)tr_rng_next_double(&sim->main_rand, 39327u);
            float vx = nx * num86 + ux * f * (float)num85, vy = ny * num86 + uy * f * (float)num85;
            float sc = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 39328u) * 0.5f;
            int rc = tr_npc_dust_new(sim, cx, cy, 8, 8, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0, sc, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 438 && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39236-39239. Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if (proj->type == 593 && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39240-39243 (critters lane). Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if (proj->type == 462 && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39248-39263: the sound pick still draws Next(2). */
        float nx, ny, inv;
        int32_t n, k;
        proj->ai[1] = 1.0f;
        (void)tr_rng_next_max(&sim->main_rand, 2, 39250u);
        inv = 1.0f / (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                          + proj->velocity.y * proj->velocity.y));
        nx = proj->velocity.x * inv;
        ny = proj->velocity.y * inv;
        n = tr_rng_next_range(&sim->main_rand, 5, 10, 39256u);
        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx, vy, px, py;
            int rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                     proj->position.y + (float)(proj->height / 2), 0, 0, 229,
                                     0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx + nx * 2.0f,
                                          vy - 1.0f + ny * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 1.0f * 4.0f,
                                          py - 1.0f * 4.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 408 && proj->ai[1] == 0.0f) {
        /* Mini Sharkron. Projectile.cs 39220-39223. Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if (proj->type == 576 && proj->ai[1] == 0.0f) {
        /* Nebula Eye bolt. Projectile.cs 39317-39320 (critters lane). */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 248 || proj->type == 302 || proj->type == 389
                || proj->type == 592) && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39232 (302), 39244 (592), 39269 (389), 39313 (248).
         * Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 110 || proj->type == 180) && proj->ai[1] == 0.0f) {
        /* Snowman / pirate bullets. Projectile.cs 39228-39231, 39309-39312. */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 83 || proj->type == 84 || proj->type == 100)
               && proj->ai[1] == 0.0f) {
        /* 100 Death Laser: Projectile.cs 39277-39280 (critters lane). */
        /* Projectile.cs 39216-39219 / 39265-39268 (lasers; 84 critters lane). */
        proj->ai[1] = 1.0f;
    } else if (proj->type == 41) {
        /* Hellfire Arrow. Projectile.cs 39418-39423. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.6f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 55) {
        /* Hornet stinger. Projectile.cs 39424-39427. Culled dust. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                 proj->width, proj->height, 18, 0.0f, 0.0f,
                                 0, 0, 0, 0, 0, 0.9f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 719) {
        /* Queen Bee stinger. Projectile.cs 39428-39445 (critters lane). The
         * dusts are culled; field writes land on the dummy slot. */
        int32_t ds;
        int k;
        int rc = TR_TICK_OK;
        float dx = proj->position.x - proj->velocity.x;
        float dy = proj->position.y - proj->velocity.y;
        if (tr_rng_next_max(&sim->main_rand, 2, 39429u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, dx, dy, proj->width, proj->height, 147, 0.0f, 0.0f,
                                 0, 0, 0, 0, 0, 0.9f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->local_ai[0] == 0.0f) {
            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 20 && rc == TR_TICK_OK; k++) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, dx, dy, proj->width, proj->height, 147, 0.0f, 0.0f,
                                     0, 0, 0, 0, 0, 1.3f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.75f,
                                                  proj->velocity.y * 0.75f);
            }
            for (k = 0; k < 10 && rc == TR_TICK_OK; k++) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, dx, dy, proj->width, proj->height, 147, 0.0f, 0.0f,
                                     0, 0, 0, 0, 0, 1.3f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 763) {
        /* Rolling cactus spike. Projectile.cs 39447-39456: five NewDustDirect
         * puffs on the first tick. */
        if (proj->local_ai[0] == 0.0f) {
            int32_t k;

            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 5; k++) {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x,
                                         proj->position.y - proj->velocity.y, proj->width,
                                         proj->height, 40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.1f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (proj->type == 772) {
        /* Geode. Projectile.cs 39457-39465. */
        if (tr_rng_next_max(&sim->main_rand, 7, 39458u) == 0) {
            static const int32_t k_geode[7] = { 86, 87, 88, 89, 90, 91, 138 };
            int32_t dt = k_geode[tr_rng_next_max(&sim->main_rand, 7, 39460u)];
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x,
                                     proj->position.y - proj->velocity.y, proj->width,
                                     proj->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.7f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.6f,
                                          proj->velocity.y * 0.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.8f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 374) {
        /* Hornet minion stinger. Projectile.cs 39467-39477; sound skipped. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        if (tr_rng_next_max(&sim->main_rand, 2, 39473u) == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                     proj->width, proj->height, 18, 0.0f, 0.0f,
                                     0, 0, 0, 0, 0, 0.9f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 376) {
        /* Imp fireball. Projectile.cs 39479-39502; sound skipped. */
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 3.0f) {
            int32_t n = proj->local_ai[0] > 5.0f ? 2 : 1, k;

            for (k = 0; k < n; k++) {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y + 2.0f,
                                         proj->width, proj->height, 6,
                                         proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 100,
                                         0, 0, 0, 0, 2.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->wet && !proj->lava_wet)
                return tr_projectile_kill(sim, proj);
        }
    } else if (proj->type == 91 && tr_rng_next_max(&sim->main_rand, 2, 39503u) == 0) {
        /* Holy Arrow. Projectile.cs 39503-39506; the named Type argument
         * draws first. */
        int32_t dt = tr_rng_next_max(&sim->main_rand, 2, 39504u) != 0 ? 58 : 15;
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, proj->velocity.x * 0.25f,
                                 proj->velocity.y * 0.25f, 150, 0, 0, 0, 0, 0.9f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 195 && proj->ai[1] == 0.0f) {
        /* Pygmy Spear. Projectile.cs 39293-39296. Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 275 || proj->type == 276) && proj->ai[1] == 0.0f) {
        /* Plantera seeds. Projectile.cs 39297-39304 (critters lane). */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 98 || proj->type == 184 || proj->type == 980)
               && proj->ai[1] == 0.0f) {
        /* 184 and 980 share the dart arm. Projectile.cs 39285-39292. */
        /* PoisonDartTrap. Projectile.cs 39281-39284. Sound is presentation. */
        proj->ai[1] = 1.0f;
    } else if ((proj->type == 81 || proj->type == 82) && proj->ai[1] == 0.0f) {
        /* Projectile.cs 39305-39308. Sound is presentation. */
        proj->ai[1] = 1.0f;
    }

    if (proj->type == 275 || proj->type == 276) {
        /* Projectile.cs 39044-39051 (critters lane). */
        proj->frame_counter++;
        if (proj->frame_counter > 1) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame > 1)
                proj->frame = 0;
        }
    }

    if (proj->type == 572) {
        /* Salamander spit. Projectile.cs 40110-40124 (critters lane). Sound
         * is presentation; two culled dusts, each written on the returned
         * slot. */
        int k;
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                     proj->width, proj->height, 40, proj->velocity.x,
                                     proj->velocity.y, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          (proj->position.x + (float)(proj->width / 2)
                                           + proj->position.x) / 2.0f,
                                          (proj->position.y + (float)(proj->height / 2)
                                           + proj->position.y) / 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 581) {
        /* Alien Queen spit. Projectile.cs 40141-40155 (critters lane). */
        int k;
        static const int32_t pick[3] = { 229, 161, 161 };
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000, t = pick[tr_rng_next_max(&sim->main_rand, 3, 40147u)];
            float vx, vy;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, t, proj->velocity.x, proj->velocity.y, 100, 0,
                                     0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            /* FNA Vector2 / float multiplies by 1 / divider. */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx * (1.0f / 4.0f) + proj->velocity.x * (1.0f / 2.0f),
                                          vy * (1.0f / 4.0f) + proj->velocity.y * (1.0f / 2.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          proj->position.x + (float)(proj->width / 2),
                                          proj->position.y + (float)(proj->height / 2));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 577) {
        /* Projectile.cs 40127-40128. */
        int lrc = light_center(sim, proj, 0.1f, 0.3f, 0.4f);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 576) {
        /* Projectile.cs 40130-40140 (critters lane). */
        int k;
        int lrc = light_center(sim, proj, 0.4f, 0.2f, 0.4f);

        if (lrc != TR_TICK_OK)
            return lrc;
        for (k = 0; k < 5; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 242, proj->velocity.x, proj->velocity.y, 100,
                                     0, 0, 0, 0, 1.0f, &ds);
            float px, py;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          /* FNA Vector2 / float multiplies by 1 / divider. */
                                          px - proj->velocity.x * (1.0f / 5.0f) * (float)k,
                                          py - proj->velocity.y * (1.0f / 5.0f) * (float)k);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 39516-39542. Bullet alpha fade case list. */
    if (proj->type == 14 || proj->type == 20 || proj->type == 36 || proj->type == 83
        || proj->type == 84 || proj->type == 89 || proj->type == 100 || proj->type == 104
        || proj->type == 110 || (proj->type >= 158 && proj->type <= 161)
        || proj->type == 180 || proj->type == 279 || (proj->type >= 283 && proj->type <= 287)
        || proj->type == 389) {
        if (proj->alpha > 0)
            proj->alpha -= 15;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 462) {
        /* Projectile.cs 39565-39572 (critters lane). */
        float num110 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                            + proj->velocity.y * proj->velocity.y));
        if (proj->alpha > 0)
            proj->alpha -= (int32_t)(uint8_t)(int32_t)((double)num110 * 0.9);
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 469) {
        /* Bee Arrow. Projectile.cs 39208-39214. */
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] > 2.0f) {
            proj->alpha -= 50;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
    }
    if (proj->type == 576 || proj->type == 577) {
        /* Projectile.cs 39543-39552 (critters lane). */
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] > 2.0f) {
            if (proj->alpha > 0)
                proj->alpha -= 15;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
    }

    if (proj->type == 710) {
        /* Betsy's Wrath shrapnel / Aerial Bane arrow. Projectile.cs 39335-39358.
         * Kill() does not return; the rest of AI_001 still runs. */
        proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (tr_rng_next_max(&sim->main_rand, 4, 39340u) == 0) {
            int32_t ds = 6000;
            int rc = TR_TICK_OK;

            if (tr_rng_next_max(&sim->main_rand, 2, 39342u) == 0) {
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.6f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            }
            ds = 6000;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", proj->ai[1] == -1.0f ? 1.5f : 1.22f);
            if (rc == TR_TICK_OK && proj->wet)
                rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 639) {
        /* Moon Lord arrow: remember the spawn point and direction for the
         * trail spawned in Kill. Projectile.cs 39360-39377. */
        if (proj->local_ai[0] == 0.0f && proj->local_ai[1] == 0.0f) {
            proj->local_ai[0] = proj->position.x + (float)(proj->width / 2);
            proj->local_ai[1] = proj->position.y + (float)(proj->height / 2);
            proj->ai[0] = proj->velocity.x;
            proj->ai[1] = proj->velocity.y;
        }
        proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    else if (proj->type == 640) {
        /* Moon Lord arrow trail. Projectile.cs 39378-39420. */
        proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;

        if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
            int k, rc;
            proj->ai[0] = 0.0f;
            /* All live oldPos entries equal oldPos[0] → Kill. */
            int flag = 1;
            for (k = 1; k < tr_projectile_defaults_oldPos_count(proj->type); k++) {
                tr_tick_vec2_t op0, opk;
                if (tr_projectile_old_pos_at(sim, proj, 0, &op0) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "640 oldPos[0] Projectile.cs 39386");
                if (tr_projectile_old_pos_at(sim, proj, k, &opk) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "640 oldPos[%d] Projectile.cs 39386", k);
                if (opk.x != op0.x || opk.y != op0.y)
                    flag = 0;
            }
            if (flag) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }

            if (tr_rng_next_max(&sim->main_rand, proj->extra_updates, 39390u) == 0
                && (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f
                    || tr_rng_next_max(&sim->main_rand,
                                       proj->local_ai[1] == 2.0f ? 2 : 6, 39390u) == 0)) {
                for (k = 0; k < 2; k++) {
                    int32_t ds = 6000;
                    float num90 = proj->rotation
                        + ((tr_rng_next_max(&sim->main_rand, 2, 39392u) == 1) ? -1.0f : 1.0f)
                              * (k_pi_f1 / 2.0f);
                    float num91 = (float)tr_rng_next_double(&sim->main_rand, 39393u) * 0.8f + 1.0f;
                    rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                         proj->position.y + (float)(proj->height / 2), 0, 0,
                                         229, (float)cos((double)num90) * num91,
                                         (float)sin((double)num90) * num91,
                                         0, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }

                if (tr_rng_next_max(&sim->main_rand, 10, 39400u) == 0) {
                    int32_t ds = 6000;
                    double ang = 1.5707963705062866;
                    float c = (float)cos(ang), s = (float)sin(ang);
                    float m = ((float)tr_rng_next_double(&sim->main_rand, 39401u) - 0.5f)
                        * (float)proj->width;
                    float vx = (c * proj->velocity.x - s * proj->velocity.y) * m;
                    float vy = (s * proj->velocity.x + c * proj->velocity.y) * m;
                    float dvx = 0.0f, dvy = 0.0f;

                    rc = tr_npc_dust_new(sim,
                                         proj->position.x + (float)(proj->width / 2) + vx - 4.0f,
                                         proj->position.y + (float)(proj->height / 2) + vy - 4.0f,
                                         8, 8, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
                    if (rc == TR_TICK_OK) {
                        /* Projectile.cs 39404: 0f - Math.Abs(velocity.Y).
                         * IEEE 754 0f - (+0f) == +0f (never -0f). */
                        float ay = fabsf(dvy);
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx,
                                                  ay == 0.0f ? 0.0f : -ay);
                    }
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else if (proj->num_updates == 1) {
            int32_t ds = 6000;
            int rc;
            float num94 = proj->rotation + k_pi_f1 / 2.0f
                + ((tr_rng_next_max(&sim->main_rand, 2, 39409u) == 1) ? -1.0f : 1.0f)
                      * (k_pi_f1 / 2.0f);
            float num95 = (float)tr_rng_next_double(&sim->main_rand, 39410u) * 0.25f + 0.25f;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, 0, 0, 229,
                                 (float)cos((double)num94) * num95,
                                 (float)sin((double)num94) * num95, 0, 0, 0, 0, 0,
                                 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 661) {
        /* Projectile.cs 39632-39661. */
        int32_t k;
        int rc;

        if (proj->alpha <= 0) {
            for (k = 0; k < 3; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 240, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->alpha > 0) {
            proj->alpha -= 55;
            proj->scale = 1.3f;
            if (proj->alpha < 0) {
                proj->alpha = 0;
                rc = ring16_dust(sim, proj, 62);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 706) {
        /* Phantom Phoenix shot. Projectile.cs 39663-39750. Sound is
         * presentation. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float qx = cx - (float)proj->width / 4.0f, qy = cy - (float)proj->height / 4.0f;
        int32_t k;
        int rc;

        if (proj->wet)
            return tr_projectile_kill(sim, proj);
        if (proj->local_ai[1] == 0.0f) {
            proj->local_ai[1] += 1.0f;
            for (k = 0; k < 15; k++) {
                if (tr_rng_next_max(&sim->main_rand, 4, 39668u) != 0) {
                    rc = p706_ember(sim, qx, qy, proj->width / 2, proj->height / 2);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        {
            /* PlayTrackedSound / GetActiveSound are Invalid / null under
             * dedServ: localAI[0] = SlotId.Invalid.ToFloat() (65535u bits). */
            union {
                uint32_t u;
                float f;
            } conv;

            conv.u = 65535u;
            proj->local_ai[0] = conv.f;
        }
        if (proj->alpha <= 0) {
            float a, spx, spy, c, sn, v23x = 0.0f, v23y = 0.0f, len;
            int32_t j;

            for (k = 0; k < 2; k++) {
                if (tr_rng_next_max(&sim->main_rand, 4, 39686u) != 0) {
                    rc = p706_ember(sim, qx, qy, proj->width / 2, proj->height / 2);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            a = (float)proj->frame_counter * 6.28318548f / 40.0f - 1.57079637f;
            spy = (float)cos((double)a) * 16.0f;
            spx = 0.0f * 16.0f;
            /* RotatedBy(rotation). Utils.cs 966. */
            c = (float)cos((double)proj->rotation);
            sn = (float)sin((double)proj->rotation);
            a = spx;
            spx = 0.0f + (a * c - spy * sn);
            spy = 0.0f + (a * sn + spy * c);
            len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                       + proj->velocity.y * proj->velocity.y));
            /* SafeNormalize(Vector2.Zero). Utils.cs 1024. */
            if (!(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
                && !isnan(proj->velocity.x) && !isnan(proj->velocity.y)) {
                float inv = 1.0f / len;

                v23x = proj->velocity.x * inv;
                v23y = proj->velocity.y * inv;
            }
            for (j = 0; j < 2; j++) {
                int32_t ds = 6000;
                float px = 0.0f, py = 0.0f;

                rc = tr_npc_dust_new(sim, qx, qy, proj->width / 2, proj->height / 2, 6, 0.0f,
                                     0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + spx, cy + spy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.15f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK && j == 1)
                    rc = tr_npc_dust_add_position(sim, ds, proj->velocity.x * 0.5f,
                                                  proj->velocity.y * 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px + proj->velocity.x * 1.2f,
                                              py + proj->velocity.y * 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, v23x * 2.0f, v23y * 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (++proj->frame_counter >= 40)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / 5;
        if (proj->alpha > 0) {
            proj->alpha -= 55;
            if (proj->alpha < 0) {
                proj->alpha = 0;
                rc = ring16_dust(sim, proj, 6);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* v3_1 = (1, 0.6, 0.2), PlotTileLine(Center, Center + velocity * 4,
         * 40, CastLightOpen). Projectile.cs 39749-39750. */
        rc = tr_cast_light_line(sim, cx, cy, cx + proj->velocity.x * 4.0f,
                                cy + proj->velocity.y * 4.0f, 40.0f, 1.0f, 0.6f, 0.2f, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 638) {
        /* Moon Lord bullet: fade with speed and burst on an NPC in the path.
         * Projectile.cs 39753-39799. */
        float num128 = sqrtf(proj->velocity.x * proj->velocity.x
                             + proj->velocity.y * proj->velocity.y);
        if (proj->alpha > 0) {
            proj->alpha -= (int32_t)((double)num128 * 0.3);
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        {
            int flag2 = 0, num129;
            int hx = tr_f32_to_i32(proj->position.x);
            int hy = tr_f32_to_i32(proj->position.y);
            int hw = proj->width, hh = proj->height;
            hx += tr_f32_to_i32(proj->velocity.x);
            hy += tr_f32_to_i32(proj->velocity.y);
            for (num129 = 0; num129 < 200; num129++) {
                const tr_tick_npc_t *n = &sim->npcs[num129];
                int nx, ny, nw, nh;
                if (!n->active || n->dont_take_damage || n->friendly)
                    continue;
                if (proj->owner >= 0 && proj->owner < 256
                    && n->immune[proj->owner] != 0)
                    continue;
                if (proj->local_npc_immunity[num129] != 0)
                    continue;
                nx = tr_f32_to_i32(n->position.x);
                ny = tr_f32_to_i32(n->position.y);
                nw = n->width;
                nh = n->height;
                if (hx < nx + nw && hx + hw > nx && hy < ny + nh && hy + hh > ny) {
                    flag2 = 1;
                    break;
                }
            }
            if (flag2) {
                int num130 = tr_rng_next_range(&sim->main_rand, 15, 31, 39771u);
                int num131;
                for (num131 = 0; num131 < num130; num131++) {
                    int32_t ds = 6000;
                    float vx, vy;
                    int rc = tr_npc_dust_new(sim,
                                             proj->position.x + (float)(proj->width / 2),
                                             proj->position.y + (float)(proj->height / 2),
                                             0, 0, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0, 0.8f,
                                             &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 1.6f,
                                                  vy * 1.6f - 1.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x,
                                                      proj->velocity.y);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (proj->type == 532) {
        /* Bone Glove skull. Projectile.cs 39813-39815. */
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 39816-39909. Type 14 is in the flag3=false list. */
    flag3 = 1;
    flag4 = 0;
    if (proj->type == 257 || proj->type == 259 || proj->type == 593) {
        /* Projectile.cs 39784-39790 (257, 593); 259 at 40422-40428 (critters lane). */
        if (proj->alpha > 0)
            proj->alpha -= 10;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    {
        /* The flag3 = false case list, Projectile.cs 39817-39908. */
        static const int16_t k_no_flag3[] = {
            5, 14, 20, 36, 38, 55, 83, 84, 88, 89, 98, 100, 104, 110, 158, 159, 160, 161,
            180, 184, 242, 248, 257, 259, 265, 270, 279, 283, 284, 285, 286, 287, 299, 302,
            323, 325, 348, 349, 350, 355, 374, 376, 389, 435, 436, 438, 440, 442, 449, 459,
            462, 467, 468, 469, 472, 483, 484, 485, 498, 576, 577, 585, 592, 593, 601, 606,
            616, 634, 635, 638, 639, 660, 661, 682, 684, 706, 709, 710, 712, 876, 980, 981
        };
        size_t q;

        for (q = 0; q < sizeof(k_no_flag3) / sizeof(k_no_flag3[0]); q++)
            if (k_no_flag3[q] == proj->type)
                flag3 = 0;
    }
    if (proj->type == 1006)
        flag4 = 1; /* Projectile.cs 39903-39905. */
    if (flag3)
        proj->ai[0] += 1.0f;

    if (proj->type == 1006 && tr_rng_next_max(&sim->main_rand, 8, 39911u) == 0) {
        /* Shimmer Arrow. Projectile.cs 39911-39918: NewDustPerfect(Center +
         * NextVector2Circular(4, 4), 306, velocity * 1.25, 0, hslToRgb(
         * NextFloat(), 1, 0.5), 1 + NextFloat() * 0.4), then CloneDust. */
        float ox, oy, hue, sc;
        uint8_t cr, cg, cb;
        int32_t ds = 6000, ds2 = 6000;
        int rc;

        rnd_circ(sim, 4.0f, 4.0f, 39912u, &ox, &oy);
        hue = rnd_f(sim, 39912u);
        tr_projectile_hsl_to_rgb(hue, 1.0f, 0.5f, &cr, &cg, &cb);
        sc = 1.0f + rnd_f(sim, 39912u) * 0.4f;
        {
            float px = proj->position.x + (float)(proj->width / 2) + ox;
            float py = proj->position.y + (float)(proj->height / 2) + oy;

            rc = tr_npc_dust_new(sim, px, py, 0, 0, 306, 0.0f, 0.0f, 0, cr, cg, cb, 255, sc,
                                 &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 1.25f,
                                      proj->velocity.y * 1.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", tr_npc_dust_get_scale(sim, ds) + 0.05f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_clone(sim, ds, &ds2);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, ds2, "color", 255, 255, 255, 255);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_plus(sim, ds2, -0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 270) {
        /* Skeletron skull. Projectile.cs 39920-39949. Sound skipped. */
        tr_tick_vec2_t pc;
        int32_t num133;
        float num134;

        /* Player.FindClosest(Center, 1, 1). */
        pc.x = proj->position.x + (float)(proj->width / 2);
        pc.y = proj->position.y + (float)(proj->height / 2);
        num133 = tr_projectile_find_closest_player(sim, pc, 1, 1);

        proj->ai[1] += 1.0f;
        if (proj->ai[1] < 110.0f && proj->ai[1] > 30.0f && num133 >= 0
            && num133 < TR_TICK_SIM_PLAYER_CAP) {
            const tr_tick_player_t *tp = &sim->players[num133];
            float vx, vy, inv, len2;

            num134 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                          + proj->velocity.y * proj->velocity.y));
            vx = tp->position.x + (float)(tp->width / 2)
                - (proj->position.x + (float)(proj->width / 2));
            vy = tp->position.y + (float)(tp->height / 2)
                - (proj->position.y + (float)(proj->height / 2));
            inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx *= inv;
            vy *= inv;
            vx *= num134;
            vy *= num134;
            /* (velocity * 24 + v) / 25f: Vector2 / float is * (1 / 25f). */
            proj->velocity.x = (proj->velocity.x * 24.0f + vx) * (1.0f / 25.0f);
            proj->velocity.y = (proj->velocity.y * 24.0f + vy) * (1.0f / 25.0f);
            len2 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                        + proj->velocity.y * proj->velocity.y));
            inv = 1.0f / len2;
            proj->velocity.x *= inv;
            proj->velocity.y *= inv;
            proj->velocity.x *= num134;
            proj->velocity.y *= num134;
        }
        if ((float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                 + proj->velocity.y * proj->velocity.y)) < 18.0f) {
            proj->velocity.x *= 1.02f;
            proj->velocity.y *= 1.02f;
        }
        if (proj->local_ai[0] == 0.0f) {
            int32_t k;
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);

            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 10; k++) {
                int32_t ds = 6000;
                float dx = 0.0f, dy = 0.0f, inv;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 5, proj->velocity.x, proj->velocity.y, 0,
                                         0, 0, 0, 0, 2.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
                if (rc != TR_TICK_OK)
                    return rc;
                dx = pcx - dx;
                dy = pcy - dy;
                inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                dx *= inv;
                dy *= inv;
                dx *= -5.0f;
                dy *= -5.0f;
                dx += proj->velocity.x * 0.5f;
                dy += proj->velocity.y * 0.5f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx, dy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    if (proj->type == 585) {
        /* Clothier's curse. Projectile.cs 39951-39989. Sound and lighting
         * are presentation. */
        int rc;

        if (proj->local_ai[0] == 0.0f) {
            int32_t k;
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);

            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 3; k++) {
                int32_t ds = 6000;
                float dx = 0.0f, dy = 0.0f, inv;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 27, proj->velocity.x, proj->velocity.y, 0, 0,
                                     0, 0, 0, 2.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
                if (rc != TR_TICK_OK)
                    return rc;
                dx = pcx - dx;
                dy = pcy - dy;
                /* Vector2.Normalize; then * -5f; then += velocity / 2f. */
                inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                dx *= inv;
                dy *= inv;
                dx *= -5.0f;
                dy *= -5.0f;
                dx += proj->velocity.x * 0.5f;
                dy += proj->velocity.y * 0.5f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx, dy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->frame_counter++;
        if (proj->frame_counter >= 12)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / 2;
        if (proj->frame > 3)
            proj->frame = 6 - proj->frame;
        /* NPCID.Sets.MagicAuraColor[54] = (100, 4, 227).ToVector3().
         * Projectile.cs 39980-39981, NPCID.cs 5413. */
        rc = light_center(sim, proj, 100.0f / 255.0f, 4.0f / 255.0f, 227.0f / 255.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 39981u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                 proj->width - 8, proj->height - 8, 27, proj->velocity.x * 0.2f,
                                 proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_position(sim, ds, -(proj->velocity.x * 2.0f),
                                              -(proj->velocity.y * 2.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 682) {
        /* Lightning bug zap. Projectile.cs 38971-38991; sound skipped. */
        if (proj->ai[1] == 0.0f) {
            int32_t k;

            proj->ai[1] = 1.0f;
            for (k = 0; k < 8; k++) {
                int32_t ds = 6000;
                float vx, vy, px, py;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 272, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                         &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.65f,
                                                  proj->velocity.y * 0.65f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.8f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px + vx * 3.0f,
                                              py + vy * 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha -= 40;
        if (proj->alpha < 0)
            proj->alpha = 0;
        /* Projectile.cs 38991-39000. */
        proj->sprite_direction = proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter >= 3) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= 4)
                proj->frame = 0;
        }
        if (sim->client.on) {
            int rc = tr_light_add(sim,
                                  (int32_t)(proj->position.x + (float)(proj->width / 2)) / 16,
                                  (int32_t)(proj->position.y + (float)(proj->height / 2)) / 16,
                                  0.5f, 0.2f, 1.1f);

            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 675) {
        /* Dark Mage bolt. Projectile.cs 40275-40284. Sound skipped. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 671) {
        /* Drakin shot. Projectile.cs 40157-40186. */
        int32_t k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (proj->local_ai[0] == 0.0f) {
            float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                             + proj->velocity.y * proj->velocity.y));
            float nx = 0.0f, ny = 0.0f;

            /* Vector2.SafeNormalize(Vector2.Zero). Utils.cs 1024. */
            if (!(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
                && !isnan(proj->velocity.x) && !isnan(proj->velocity.y)) {
                float inv = 1.0f / len; /* FNA Vector2.Normalize. */

                nx = proj->velocity.x * inv;
                ny = proj->velocity.y * inv;
            }
            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 8; k++) {
                /* Utils.SelectRandom<int>(Main.rand, 27, 62). Utils.cs 1441. */
                int32_t dt = tr_rng_next_max(&sim->main_rand, 2, 40161u) == 0 ? 27 : 62;
                int32_t ds = 6000;
                float a;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, dt, proj->velocity.x, proj->velocity.y,
                                         100, 0, 0, 0, 0, 1.0f, &ds);

                if (rc != TR_TICK_OK)
                    return rc;
                /* NextFloatDirection() * pi, ToRotationVector2. Utils.cs 755, 965. */
                a = ((float)tr_rng_next_double(&sim->main_rand, 40163u) * 2.0f - 1.0f)
                    * 3.14159274f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          (float)cos((double)a) * 2.0f + nx * 3.0f,
                                          (float)sin((double)a) * 2.0f + ny * 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
        for (k = 0; k < 2; k++) {
            /* Utils.SelectRandom<int>(Main.rand, 27, 27, 62). */
            int32_t dt = tr_rng_next_max(&sim->main_rand, 3, 40177u) == 2 ? 62 : 27;
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, dt, proj->velocity.x, proj->velocity.y, 100,
                                     0, 0, 0, 0, 1.0f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          vx / 4.0f + proj->velocity.x / 2.0f,
                                          vy / 4.0f + proj->velocity.y / 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 819) {
        /* Projectile.cs 40210-40240. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float vx = proj->velocity.x, vy = proj->velocity.y;
        int32_t k;
        int rc;

        if (proj->local_ai[0] == 0.0f) {
            float len = (float)sqrt((double)(vx * vx + vy * vy)), nx = 0.0f, ny = 0.0f;

            /* SafeNormalize(Vector2.Zero), FNA Normalize. */
            if (!(vx == 0.0f && vy == 0.0f) && !isnan(vx) && !isnan(vy)) {
                float inv = 1.0f / len;

                nx = vx * inv;
                ny = vy * inv;
            }
            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 8; k++) {
                int32_t ds = 6000;
                float a;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 5, vx, vy, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                a = ((float)tr_rng_next_double(&sim->main_rand, 40215u) * 2.0f - 1.0f)
                    * 3.14159274f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          (float)cos((double)a) * 2.0f + nx * 2.0f,
                                          (float)sin((double)a) * 2.0f + ny * 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
        for (k = 1; k < 6; k++) {
            int32_t ds = 6000;
            float dvx = 0.0f, dvy = 0.0f;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 5, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (dvx * 0.5f + vx * 0.5f) * 0.25f,
                                          (dvy * 0.5f + vy * 0.5f) * 0.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
            if (rc == TR_TICK_OK)
                /* velocity * k / 5f: FNA Vector2 / float multiplies by 1 / 5. */
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * (float)k * (1.0f / 5.0f),
                                          cy - vy * (float)k * (1.0f / 5.0f));
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 40234u) == 0) {
            /* NewDustPerfect(Center - velocity * 3, 267, velocity * 0.5, 0,
             * Color.Red * f): FNA Color * float truncates each channel. */
            float f = (float)tr_rng_next_double(&sim->main_rand, 40235u) * 0.3f + 0.1f;
            float px = cx - vx * 3.0f, py = cy - vy * 3.0f;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0,
                                 (uint8_t)(int32_t)(255.0f * f), 0, 0,
                                 (uint8_t)(int32_t)(255.0f * f), 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.5f, vy * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* Lighting.AddLight(Center, 0.3, 0.05, 0.05). Projectile.cs 40240. */
        rc = tr_light_add_pos(sim, cx, cy, 0.3f, 0.05f, 0.05f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 811 || proj->type == 814) {
        /* Blood Squid spit 811 (Projectile.cs 40186-40209) and Dreadnautilus
         * blood shot 814 (40242-40273). Sound is presentation. */
        int is814 = proj->type == 814;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float vx = proj->velocity.x, vy = proj->velocity.y;
        int32_t k;
        int rc;

        if (proj->local_ai[0] == 0.0f) {
            float len = (float)sqrt((double)(vx * vx + vy * vy)), nx = 0.0f, ny = 0.0f;

            if (!(vx == 0.0f && vy == 0.0f) && !isnan(vx) && !isnan(vy)) {
                float inv = 1.0f / len;

                nx = vx * inv;
                ny = vy * inv;
            }
            proj->local_ai[0] = 1.0f;
            for (k = 0; k < 8; k++) {
                int32_t ds = 6000;
                float a;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 5, vx, vy, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                a = ((float)tr_rng_next_double(&sim->main_rand, 40248u) * 2.0f - 1.0f)
                    * 3.14159274f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          (float)cos((double)a) * 2.0f + nx * (is814 ? 2.0f : 3.0f),
                                          (float)sin((double)a) * 2.0f + ny * (is814 ? 2.0f : 3.0f));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", is814 ? 0.9f : 1.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", is814 ? 1.1f : 1.7f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
        /* oldPos.Length is TrailCacheLength[814] = 40. ProjectileID.cs 369. */
        int32_t trail = is814 ? tr_proj_sets_trail_cache_length(proj->type) : 1;

        for (k = 0; k < 2 + trail - 1; k++) {
            /* Two dusts at Center, then one per live oldPos[1..9] on Next(3)
             * == 0: velocity = velocity / 4 + projectile velocity / 2,
             * scale 1.2, position = base + NextFloat() * velocity * 2. */
            int32_t ds = 6000;
            float bx = cx, by = cy, dvx = 0.0f, dvy = 0.0f, f;

            if (k >= 2) {
                tr_tick_vec2_t op;

                if (tr_projectile_old_pos_at(sim, proj, k - 1, &op) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "814 oldPos[%d] Projectile.cs 40266", (int)(k - 1));
                if (op.x == 0.0f && op.y == 0.0f)
                    break;
                if (tr_rng_next_max(&sim->main_rand, 3, 40267u) != 0)
                    continue;
                rc = tr_npc_dust_new(sim, op.x, op.y, proj->width, proj->height, 5, vx, vy, 100,
                                     0, 0, 0, 0, 1.0f, &ds);
                bx = op.x + (float)proj->width * 0.5f;
                by = op.y + (float)proj->height * 0.5f;
            } else {
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 5, vx, vy, 100, 0, 0, 0, 0, 1.0f, &ds);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx * 0.25f + vx * 0.5f,
                                          dvy * 0.25f + vy * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
            f = (float)tr_rng_next_double(&sim->main_rand, 40261u);
            rc = tr_npc_dust_set_vec2(sim, ds, "position", bx + f * vx * 2.0f, by + f * vy * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 242 || proj->type == 302 || proj->type == 438 || proj->type == 592) {
        /* High velocity bullet / 302 / 438 / 592. Projectile.cs 39565-39572. */
        float num110 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                            + proj->velocity.y * proj->velocity.y));

        if (proj->alpha > 0)
            proj->alpha -= (int32_t)(uint8_t)(int32_t)((double)num110 * 0.9);
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    if (proj->type == 660 || proj->type == 712) {
        /* v3_1 = (0.6, 1, 1) * 0.2 (660) or (0.4, 0.4, 0.4) * 0.7 (712),
         * PlotTileLine(Center, Center + velocity * 10, 8, CastLightOpen).
         * Projectile.cs 39575-39576, 39597-39598. */
        float lcx = proj->position.x + (float)(proj->width / 2);
        float lcy = proj->position.y + (float)(proj->height / 2);
        int is660 = proj->type == 660;
        int lrc = tr_cast_light_line(sim, lcx, lcy, lcx + proj->velocity.x * 10.0f,
                                     lcy + proj->velocity.y * 10.0f, 8.0f,
                                     is660 ? 0.6f * 0.2f : 0.4f * 0.7f,
                                     is660 ? 1.0f * 0.2f : 0.4f * 0.7f,
                                     is660 ? 1.0f * 0.2f : 0.4f * 0.7f, 1);

        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (proj->type == 660 && proj->alpha > 0) {
        /* Projectile.cs 39574-39593. Sound is presentation. */
        float num111 = 16.0f;
        float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t n112;
        int rc;

        proj->alpha = 0;
        proj->scale = 1.1f;
        proj->frame = tr_rng_next_max(&sim->main_rand, 14, 39581u);
        for (n112 = 0; (float)n112 < num111; n112++) {
            double a = (double)((float)n112 * (3.14159265358979323846f * 2.0f / num111));
            float c = (float)cos(a), sn = (float)sin(a);
            float rx = 0.0f + (0.0f * c - 1.0f * sn), ry = 0.0f + (0.0f * sn + 1.0f * c);
            float spx = 0.0f + -rx * 1.0f, spy = 0.0f + -ry * 4.0f;
            float c2 = (float)cos((double)vr), s2 = (float)sin((double)vr);
            float qx = 0.0f + (spx * c2 - spy * s2), qy = 0.0f + (spx * s2 + spy * c2);
            float nx = qx, ny = qy;
            int32_t ds = 6000;

            if ((nx == 0.0f && ny == 0.0f) || nx != nx || ny != ny) {
                nx = 0.0f;
                ny = 1.0f;
            } else {
                float inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));

                nx *= inv;
                ny *= inv;
            }
            rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 180, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + qx, cy + qy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          proj->velocity.x * 0.0f + nx * 1.0f,
                                          proj->velocity.y * 0.0f + ny * 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 712) {
        /* Projectile.cs 39599-39624 (light above). */
        if (proj->alpha == 255)
            proj->frame = tr_rng_next_max(&sim->main_rand, 2, 39600u) * 4;
        if (++proj->frame_counter >= 4) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame == 4)
                proj->frame = 0;
            if (proj->frame >= 8)
                proj->frame = 4;
        }
        if (proj->alpha > 0) {
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            float vr = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            float vnx = 0.0f, vny = 0.0f;
            int32_t k;
            int rc;

            proj->alpha = 0;
            proj->scale = 1.1f;
            proj->frame = tr_rng_next_max(&sim->main_rand, 14, 39613u);
            if (!((proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
                  || isnan(proj->velocity.x) || isnan(proj->velocity.y))) {
                float inv = 1.0f / (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                        + proj->velocity.y * proj->velocity.y));

                vnx = proj->velocity.x * inv;
                vny = proj->velocity.y * inv;
            }
            for (k = 0; (float)k < 4.0f; k++) {
                double a = (double)((float)k * (3.14159265358979323846f * 2.0f / 4.0f));
                float c = (float)cos(a), sn = (float)sin(a);
                /* -UnitY rotated, then * (1, 4). */
                float rx = 0.0f + (-0.0f * c - -1.0f * sn), ry = 0.0f + (-0.0f * sn + -1.0f * c);
                float spx = 0.0f + rx * 1.0f, spy = 0.0f + ry * 4.0f;
                float c2 = (float)cos((double)vr), s2 = (float)sin((double)vr);
                float qx = 0.0f + (spx * c2 - spy * s2), qy = 0.0f + (spx * s2 + spy * c2);
                float nx = qx, ny = qy, dvx = 0.0f, dvy = 0.0f, px, py;
                int32_t ds = 6000;

                if ((nx == 0.0f && ny == 0.0f) || nx != nx || ny != ny) {
                    nx = 0.0f;
                    ny = 1.0f;
                } else {
                    float inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));

                    nx *= inv;
                    ny *= inv;
                }
                rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 15, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.7f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                px = cx + qx + vnx * 50.0f;
                py = cy + qy + vny * 50.0f;
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
                dvx = (dvx * 2.0f + nx * 0.3f + vnx * 3.0f) * 0.7f;
                dvy = (dvy * 2.0f + ny * 0.3f + vny * 3.0f) * 0.7f;
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px + dvx * 5.0f,
                                              py + dvy * 5.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 270 || proj->type == 837) {
        /* Skeletron skull 270 and Book of Skulls skull 837. Projectile.cs
         * 40388-40420 (the 270 || 837 arm of the 299 chain). */
        int32_t k;
        int sk = proj->type == 270;

        if (sk)
            proj->alpha = 0;
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->frame++;
        if (proj->frame > 2)
            proj->frame = 0;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                     proj->width - 8, proj->height - 8, sk ? 5 : 6,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 100, 0, 0,
                                     0, 0, sk ? 1.5f : 2.0f, &ds);

            /* position -= velocity (270) or velocity * 2f (837). */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_position(sim, ds,
                                              -(sk ? proj->velocity.x : proj->velocity.x * 2.0f),
                                              -(sk ? proj->velocity.y : proj->velocity.y * 2.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 299) {
        /* Hostile magic bolt 299. Projectile.cs 40366-40386. */
        int32_t k;
        int rc;

        if (proj->local_ai[0] == 6.0f) {
            for (k = 0; k < 40; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 181, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.75f,
                                                  proj->velocity.y * 0.75f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 6.0f) {
            for (k = 0; k < 3; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 181, proj->velocity.x * 0.2f,
                                     proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.6f, 0.6f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 265 || proj->type == 355) {
        /* Venom / poison darts. Projectile.cs 40429-40457. */
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->alpha == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, proj->type == 265 ? 163 : 205,
                                     proj->velocity.x, proj->velocity.y, 100, 0, 0, 0, 0, 1.2f,
                                     &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, -(proj->velocity.x * 0.4f),
                                              -(proj->velocity.y * 0.4f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 282) {
        /* Venom Arrow. Projectile.cs 39035-39042. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 171, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(
                sim, ds, "scale",
                (float)tr_rng_next_range(&sim->main_rand, 1, 10, 39037u) * 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                          proj->velocity.y * 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 225 && tr_rng_next_max(&sim->main_rand, 2, 39054u) == 0) {
        /* Chlorophyte Arrow. Projectile.cs 39054-39059. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 981 && tr_rng_next_max(&sim->main_rand, 6, 40460u) == 0) {
        /* Silver Bullet. Projectile.cs 40460-40465. */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 279, proj->velocity.x, proj->velocity.y, 100, 0,
                                 0, 0, 0, 1.2f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 350 || proj->type == 325) {
        /* Santa-NK1 rocket 350 (Projectile.cs 39147-39176) and Mourning
         * Wood greek fire 325 (39178-39205). Sound skipped. */
        int rc;
        int r350 = proj->type == 350;

        proj->alpha -= 100;
        if (proj->alpha < 0)
            proj->alpha = 0;
        /* Lighting.AddLight((int)Center.X / 16, (int)Center.Y / 16, 0.9, 0.6,
         * 0.2). Projectile.cs 39152 / 39183. */
        rc = tr_light_add(sim,
                          (int32_t)(proj->position.x + (float)(proj->width / 2)) / 16,
                          (int32_t)(proj->position.y + (float)(proj->height / 2)) / 16,
                          0.9f, 0.6f, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->alpha == 0) {
            const int32_t n2 = 2;
            float bx = proj->position.x + (float)(proj->width / 2) - (float)n2
                - proj->velocity.x * 0.5f;
            float by = proj->position.y + (float)(proj->height / 2) - (float)n2 - 2.0f
                - proj->velocity.y * 0.5f;

            if (tr_rng_next_max(&sim->main_rand, 3, r350 ? 39155u : 39186u) != 0) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, bx, by, n2 * 2, n2 * 2, 6, 0.0f, 0.0f, 100, 0, 0, 0,
                                     0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(
                        sim, ds,
                        (r350 ? 1.3f : 1.2f)
                            + (float)tr_rng_next_max(&sim->main_rand, 10, r350 ? 39157u : 39188u)
                                * 0.05f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                                  proj->velocity.y * 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 4, r350 ? 39164u : 39195u) == 0) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, bx, by, n2 * 2, n2 * 2, 31, 0.0f, 0.0f, 100, 0, 0, 0,
                                     0, 0.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(
                        sim, ds, "fadeIn",
                        r350 ? 0.6f + (float)tr_rng_next_max(&sim->main_rand, 5, 39166u) * 0.1f
                             : 0.5f + (float)tr_rng_next_max(&sim->main_rand, 5, 39197u) * 0.05f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.05f, 0.05f);
                if (rc == TR_TICK_OK && r350)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.25f,
                                                  proj->velocity.y * 0.25f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
    }
    if (proj->type == 587) {
        /* Paintball. Projectile.cs 40034-40063. Sound is presentation. */
        uint8_t cr, cg, cb;
        int rc;

        tr_projectile_hsl_full_sat_half_lum(proj->ai[1], &cr, &cg, &cb);
        proj->local_ai[0] += 1.0f;
        if (!(proj->local_ai[0] < 2.0f)) {
            if (proj->local_ai[0] == 2.0f) {
                int k;

                for (k = 0; k < 4; k++) {
                    int32_t ds = 6000;
                    float dx, dy, inv;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 76, proj->velocity.x, proj->velocity.y, 0,
                                         cr, cg, cb, 200, 1.1f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    dx = (proj->position.x + (float)(proj->width / 2)) - dx;
                    dy = (proj->position.y + (float)(proj->height / 2)) - dy;
                    /* Vector2.Normalize: multiply by 1 / Length. */
                    inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                    dx *= inv;
                    dy *= inv;
                    dx *= -3.0f;
                    dy *= -3.0f;
                    dx += proj->velocity.x * 0.5f;
                    dy += proj->velocity.y * 0.5f;
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx, dy);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                int32_t ds = 6000;

                proj->frame++;
                if (proj->frame > 2)
                    proj->frame = 0;
                rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                     proj->width - 8, proj->height - 8, 76,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 0, cr, cg,
                                     cb, 200, 0.9f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                              proj->position.x + (float)(proj->width / 2),
                                              proj->position.y + (float)(proj->height / 2));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.5f,
                                              proj->velocity.y * 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 349) {
        /* Ice Queen's frost wave. Projectile.cs 40065-40084. */
        proj->frame = tr_f32_to_i32(proj->ai[0]);
        proj->velocity.y += 0.2f;
        if (proj->local_ai[0] == 0.0f || proj->local_ai[0] == 2.0f) {
            proj->scale += 0.01f;
            proj->alpha -= 50;
            if (proj->alpha <= 0) {
                proj->local_ai[0] = 1.0f;
                proj->alpha = 0;
            }
        } else if (proj->local_ai[0] == 1.0f) {
            proj->scale -= 0.01f;
            proj->alpha += 50;
            if (proj->alpha >= 255) {
                proj->local_ai[0] = 2.0f;
                proj->alpha = 255;
            }
        }
    }
    if (proj->type == 348) {
        /* Ice Queen's frost shard. Projectile.cs 40086-40107. Sound skipped. */
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = 1.0f;
        if (proj->ai[0] == 0.0f || proj->ai[0] == 2.0f) {
            proj->scale += 0.01f;
            proj->alpha -= 50;
            if (proj->alpha <= 0) {
                proj->ai[0] = 1.0f;
                proj->alpha = 0;
            }
        } else if (proj->ai[0] == 1.0f) {
            proj->scale -= 0.01f;
            proj->alpha += 50;
            if (proj->alpha >= 255) {
                proj->ai[0] = 2.0f;
                proj->alpha = 255;
            }
        }
    }
    if (proj->type == 686 || proj->type == 711) {
        /* Betsy's fireball 686 (Projectile.cs 40309-40333) and Betsy's
         * Wrath 711 (40334-40364). Sound skipped. */
        int rc;

        if (proj->local_ai[0] == 0.0f) {
            proj->local_ai[0] = 1.0f;
            if (proj->type == 711) {
                int32_t k;

                for (k = 0; k < 10; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 55, 0.0f, 0.0f, 200, 0, 0, 0, 0, 1.0f,
                                         &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_mul(sim, ds, 0.65f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                                      proj->velocity.y * 0.3f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (proj->ai[0] >= 2.0f) {
            proj->alpha -= 25;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 40321u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 55, 0.0f, 0.0f, 200, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 0.7f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 1.0f,
                                              proj->velocity.y * 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            tr_tick_vec2_t op9;

            if (tr_projectile_old_pos_at(sim, proj, 9, &op9) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "686 oldPos[9] Projectile.cs 40327");
            if (tr_rng_next_max(&sim->main_rand, 3, 40327u) == 0
                && !(op9.x == 0.0f && op9.y == 0.0f)) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, op9.x, op9.y, proj->width, proj->height, 55, 0.0f,
                                     0.0f, 50, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 0.85f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.85f,
                                                  proj->velocity.y * 0.85f);
                /* Color.Purple. */
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, ds, "color", 128, 0, 128, 255);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 676) {
        /* Ogre spit. Projectile.cs 40285-40307. Sound skipped. */
        int32_t k;

        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
        for (k = 0; k < 2; k++) {
            if (tr_rng_next_max(&sim->main_rand, 5, 40295u) != 0) {
                /* Utils.SelectRandom<int>(Main.rand, 4, 256). Utils.cs 1441. */
                int32_t dt = tr_rng_next_max(&sim->main_rand, 2, 40296u) == 0 ? 4 : 256;
                int32_t ds = 6000;
                float vx = 0.0f, vy = 0.0f, f, rad, c, sn, rx, ry;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, dt, proj->velocity.x, proj->velocity.y,
                                         100, 0, 0, 0, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                              vx / 4.0f + proj->velocity.x / 2.0f,
                                              vy / 4.0f + proj->velocity.y / 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                f = (float)tr_rng_next_double(&sim->main_rand, 40300u);
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f + f * 0.4f);
                if (rc != TR_TICK_OK)
                    return rc;
                /* position = Center + Vector2(width * 2, 0).RotatedBy(2pi *
                 * NextFloat()) * NextFloat(). Utils.cs 966-974. */
                rad = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 40302u);
                c = (float)cos((double)rad);
                sn = (float)sin((double)rad);
                rx = (float)(proj->width * 2) * c;
                ry = (float)(proj->width * 2) * sn;
                f = (float)tr_rng_next_double(&sim->main_rand, 40302u);
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          proj->position.x + (float)(proj->width / 2) + rx * f,
                                          proj->position.y + (float)(proj->height / 2) + ry * f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK && tr_npc_dust_get_type(sim, ds) == 4)
                    rc = tr_npc_dust_set_color(sim, ds, "color", 80, 170, 40, 120);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj->type == 594) {
        /* Dutchman wreck fireball. Projectile.cs 39992-40012. */
        int32_t num140 = tr_f32_to_i32(43.0f - proj->ai[1]) / 13;
        int32_t num141 = proj->ai[1] < 20.0f ? 6 : 31;
        int32_t k;

        if (num140 < 1)
            num140 = 1;
        for (k = 0; k < num140; k++) {
            int32_t ds = 6000;
            float px = 0.0f, py = 0.0f;
            int rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                     proj->width - 8, proj->height - 8, num141,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 0,
                                     0, 0, 0, 0, 2.0f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - proj->velocity.x * 2.0f,
                                          py - proj->velocity.y * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK && num141 == 6)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         (float)tr_rng_next_double(&sim->main_rand, 40005u)
                                             * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > (float)(43 * (proj->extra_updates + 1)))
            return tr_projectile_kill(sim, proj);
    }

    if (proj->type == 622) {
        /* Moon Lord death drama spark. Projectile.cs 40016-40032 (critters lane). */
        if (tr_rng_next_max(&sim->main_rand, 3, 40018u) != 0) {
            int32_t ds = 6000;
            float px = 0.0f, py = 0.0f;
            int rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                                     proj->width - 8, proj->height - 8, 229,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 0,
                                     0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - proj->velocity.x * 2.0f,
                                          py - proj->velocity.y * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > (float)(23 * (proj->extra_updates + 1)))
            return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 39911-41068: type-specific homing, dust, scale. Types 1
     * and 14 skip them and fall through to the default gravity arm. */

    /* Projectile.cs 40576 (81), 40583 (174), 41030 (508) and 41069-41108
     * (default arrow). */
    if (proj->type == 275 || proj->type == 276) {
        /* Projectile.cs 40824-40850 (critters lane). */
        if (proj->alpha > 0)
            proj->alpha -= 30;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[0] >= 35.0f) {
            proj->ai[0] = 35.0f;
            proj->velocity.y += 0.025f;
        }
        if (tr_npc_expert_mode(sim)) {
            /* Projectile.cs 40834-40849. */
            tr_tick_vec2_t pc;
            int32_t num217;
            float vx, vy, inv, len2;
            float num216 = 18.0f;
            int num218 = 70;

            /* Player.FindClosest(Center, 1, 1). */
            pc.x = proj->position.x + (float)(proj->width / 2);
            pc.y = proj->position.y + (float)(proj->height / 2);
            num217 = tr_projectile_find_closest_player(sim, pc, 1, 1);
            if (num217 < 0 || num217 >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_001 expert seed homing player Projectile.cs 40835");
            vx = sim->players[num217].position.x
                + (float)(sim->players[num217].width / 2) - pc.x;
            vy = sim->players[num217].position.y
                + (float)(sim->players[num217].height / 2) - pc.y;
            inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx *= inv;
            vy *= inv;
            vx *= num216;
            vy *= num216;
            /* (velocity * (num218 - 1) + vector30) / num218: Vector2 / float
             * is * (1 / num218). */
            proj->velocity.x = (proj->velocity.x * (float)(num218 - 1) + vx)
                * (1.0f / (float)num218);
            proj->velocity.y = (proj->velocity.y * (float)(num218 - 1) + vy)
                * (1.0f / (float)num218);
            len2 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                        + proj->velocity.y * proj->velocity.y));
            if (len2 < 14.0f) {
                inv = 1.0f / len2;
                proj->velocity.x *= inv;
                proj->velocity.y *= inv;
                proj->velocity.x *= 14.0f;
                proj->velocity.y *= 14.0f;
            }
            proj->tile_collide = 0;
            if (proj->time_left > 180)
                proj->time_left = 180;
        }
    } else if (proj->type == 408) {
        /* Mini Sharkron. Projectile.cs 40937-40942. */
        if (proj->ai[0] >= 45.0f) {
            proj->ai[0] = 45.0f;
            proj->velocity.y += 0.05f;
        }
    } else if (proj->type == 195) {
        /* Pygmy Spear. Projectile.cs 40875-40885. */
        int32_t num220 = 40;

        if (proj->ai[0] >= (float)num220) {
            proj->ai[0] = (float)num220;
            proj->velocity.y += 0.15f;
            proj->tile_collide = 1;
        } else {
            proj->tile_collide = proj->velocity.y > 0.0f;
        }
    } else if (proj->type == 267 || proj->type == 477 || proj->type == 478
               || proj->type == 479) {
        /* Darts. Projectile.cs 40886-40934. */
        int32_t pk = (int32_t)(proj - sim->projectiles);
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 3.0f)
            proj->alpha = 0;
        if (proj->ai[0] >= 20.0f) {
            proj->ai[0] = 20.0f;
            if (proj->type != 477)
                proj->velocity.y += 0.075f;
        }
        if (proj->type == 479 && sim->world.my_player == proj->owner) {
            if (proj->ai[1] >= 0.0f) {
                proj->penetrate = -1;
                proj->max_penetrate = -1;
            } else if (proj->penetrate < 0) {
                proj->penetrate = 1;
                proj->max_penetrate = 1;
            }
            if (proj->ai[1] >= 0.0f)
                proj->ai[1] += 1.0f;
            if (proj->ai[1] > (float)tr_rng_next_range(&sim->main_rand, 5, 30, 40904u)) {
                float num221 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                    + proj->velocity.y * proj->velocity.y));
                float ux = proj->velocity.x, uy = proj->velocity.y, inv;
                int32_t num222, q;

                proj->ai[1] = -1000.0f;
                inv = 1.0f / (float)sqrt((double)(ux * ux + uy * uy));
                ux *= inv;
                uy *= inv;
                num222 = tr_rng_next_range(&sim->main_rand, 2, 4, 40909u);
                if (tr_rng_next_max(&sim->main_rand, 4, 40910u) == 0)
                    num222++;
                for (q = 0; q < num222; q++) {
                    float vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 40914u);
                    float vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 40914u);
                    int32_t ps = -1;
                    int rc;

                    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                    vx *= inv;
                    vy *= inv;
                    vx += ux * 2.0f;
                    vy += uy * 2.0f;
                    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                    vx *= inv;
                    vy *= inv;
                    vx *= num221;
                    vy *= num221;
                    rc = tr_projectile_new(sim, cx, cy, vx, vy, proj->type, proj->damage,
                                           proj->knock_back, proj->owner, 0.0f, -1000.0f, 0.0f,
                                           &ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                        sim->projectiles[ps].crit += proj->crit;
                        sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                    }
                }
            }
        }
        if (proj->type == 478 && sim->world.my_player == proj->owner) {
            proj->ai[1] += 1.0f;
            if (proj->ai[1] > (float)tr_rng_next_range(&sim->main_rand, 5, 20, 40928u)) {
                int32_t ps = -1;
                int rc;

                if (proj->time_left > 40)
                    proj->time_left -= 20;
                proj->ai[1] = 0.0f;
                rc = tr_projectile_new(sim, cx, cy, 0.0f, 0.0f, 480,
                                       (int32_t)((double)proj->damage * 0.8),
                                       proj->knock_back * 0.5f, proj->owner, 0.0f, 0.0f, 0.0f,
                                       &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    sim->projectiles[ps].crit += proj->crit;
                    sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                }
            }
        }
    } else if (proj->type == 357) {
        /* Pulse Bolt trail. Projectile.cs 40467-40485. */
        if (proj->alpha < 170) {
            int32_t k;

            for (k = 0; k < 10; k++) {
                float x = proj->position.x - proj->velocity.x / 10.0f * (float)k;
                float y = proj->position.y - proj->velocity.y / 10.0f * (float)k;
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, x, y, 1, 1, 206, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                         &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", proj->alpha);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", x, y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->alpha > 0)
            proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
    } else if (proj->type == 207 || proj->type == 837) {
        /* Chlorophyte Bullet 207 and Book of Skulls skull 837. Projectile.cs
         * 40487-40574. */
        float num184, num185, num186, num187, num188 = 300.0f;
        float pcx = proj->position.x + (float)(proj->width / 2);
        float pcy = proj->position.y + (float)(proj->height / 2);
        int flag5 = 0;
        int32_t num189 = 0;

        if (proj->type == 207 && proj->alpha < 170) {
            int32_t k;

            for (k = 0; k < 10; k++) {
                float x2 = proj->position.x - proj->velocity.x / 10.0f * (float)k;
                float y2 = proj->position.y - proj->velocity.y / 10.0f * (float)k;
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, x2, y2, 1, 1, 75, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                         &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", proj->alpha);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", x2, y2);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num184 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                      + proj->velocity.y * proj->velocity.y));
        num185 = proj->local_ai[0];
        if (num185 == 0.0f) {
            proj->local_ai[0] = num184;
            num185 = num184;
        }
        if (proj->alpha > 0)
            proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
        num186 = proj->position.x;
        num187 = proj->position.y;
        {
            tr_collision_query_t cq;
            int32_t k, n = sim->npc_count < 200 ? sim->npc_count : 200;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            if (proj->ai[1] == 0.0f) {
                for (k = 0; k < n; k++) {
                    const tr_tick_npc_t *o = &sim->npcs[k];
                    float ox, oy, d;

                    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
                    if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                          && !o->friendly && !o->immortal))
                        continue;
                    if (!(proj->ai[1] == 0.0f || proj->ai[1] == (float)(k + 1)))
                        continue;
                    ox = o->position.x + (float)(o->width / 2);
                    oy = o->position.y + (float)(o->height / 2);
                    d = fabsf(pcx - ox) + fabsf(pcy - oy);
                    if (d < num188
                        && tr_collision_can_hit(&cq, pcx, pcy, 1, 1, o->position.x,
                                                o->position.y, o->width, o->height)) {
                        num188 = d;
                        num186 = ox;
                        num187 = oy;
                        flag5 = 1;
                        num189 = k;
                    }
                }
                if (flag5)
                    proj->ai[1] = (float)(num189 + 1);
                flag5 = 0;
            }
        }
        if (proj->ai[1] > 0.0f) {
            int32_t num194 = tr_f32_to_i32(proj->ai[1] - 1.0f);
            const tr_tick_npc_t *o = &sim->npcs[num194];

            /* CanBeChasedBy(this, ignoreDontTakeDamage: true) && !dontTakeDamage. */
            if (o->active && o->chaseable && o->life_max > 5 && !o->friendly && !o->immortal
                && !o->dont_take_damage) {
                float ox = o->position.x + (float)(o->width / 2);
                float oy = o->position.y + (float)(o->height / 2);

                if (fabsf(pcx - ox) + fabsf(pcy - oy) < 1000.0f) {
                    flag5 = 1;
                    num186 = ox;
                    num187 = oy;
                }
            } else {
                proj->ai[1] = 0.0f;
            }
        }
        if (!proj->friendly)
            flag5 = 0;
        if (flag5) {
            float vcx = proj->position.x + (float)proj->width * 0.5f;
            float vcy = proj->position.y + (float)proj->height * 0.5f;
            float num198 = num186 - vcx, num199 = num187 - vcy;
            float num200 = (float)sqrt((double)(num198 * num198 + num199 * num199));

            num200 = num185 / num200;
            num198 *= num200;
            num199 *= num200;
            float n201 = proj->type == 837 ? 32.0f : 8.0f;

            proj->velocity.x = (proj->velocity.x * (n201 - 1.0f) + num198) / n201;
            proj->velocity.y = (proj->velocity.y * (n201 - 1.0f) + num199) / n201;
        }
    } else if (proj->type == 81 || proj->type == 91) {
        /* Projectile.cs 40576-40581. */
        if (proj->ai[0] >= 20.0f) {
            proj->ai[0] = 20.0f;
            proj->velocity.y += 0.07f;
        }
    } else if (proj->type == 174 || proj->type == 605 || proj->type == 920
               || proj->type == 921 || proj->type == 926) {
        if (proj->ai[0] >= 5.0f) {
            proj->ai[0] = 5.0f;
            proj->velocity.y += 0.15f;
        }
    } else if (proj->type == 937) {
        /* Volatile Gelatin Ball. Projectile.cs 40589-40594. */
        if (proj->ai[0] >= 5.0f) {
            proj->ai[0] = 5.0f;
            proj->velocity.y += 0.07f;
        }
    } else if (proj->type == 962) {
        /* Deerclops rubble. Projectile.cs 40595-40616 (critters lane). */
        proj->frame = tr_f32_to_i32(proj->ai[1]);
        if (proj->local_ai[0] == 0.0f) {
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            int k;
            int rc;
            proj->local_ai[0] = 1.0f;
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            for (k = 0; k < 10; k++) {
                float ox, oy, l, vx, vy, ax, ay;
                int32_t ds;
                rnd_circ(sim, 24.0f, 24.0f, 40602u, &ox, &oy);
                if (k < 5) {
                    l = 0.2f + (0.7f - 0.2f) * rnd_f(sim, 40602u);
                    vx = proj->velocity.x * l;
                    vy = proj->velocity.y * l;
                } else {
                    float cxv, cyv;
                    rnd_circ(sim, 2.0f, 2.0f, 40608u, &cxv, &cyv);
                    l = 0.2f + (0.5f - 0.2f) * rnd_f(sim, 40608u);
                    vx = cxv + proj->velocity.x * l;
                    vy = cyv + proj->velocity.y * l;
                }
                rc = dust_perfect(sim, cx + ox, cy + oy, 16, vx, vy, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                rnd_circ(sim, 0.5f, 0.5f, k < 5 ? 40603u : 40609u, &ax, &ay);
                rc = tr_npc_dust_add_velocity(sim, ds, ax, ay);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                             0.8f + rnd_f(sim, k < 5 ? 40604u : 40610u) * 0.5f);
                if (rc == TR_TICK_OK && k >= 5)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->ai[0] >= 5.0f)
            proj->velocity.y += 0.15f;
    } else if (proj->type == 176) {
        /* Projectile.cs 40818-40822. */
        if (proj->ai[0] >= 15.0f) {
            proj->ai[0] = 15.0f;
            proj->velocity.y += 0.05f;
        }
    } else if (proj->type == 172) {
        /* Frostburn Arrow. Projectile.cs 40854-40859. */
        if (proj->ai[0] >= 17.0f) {
            proj->ai[0] = 17.0f;
            proj->velocity.y += 0.085f;
        }
    } else if (proj->type == 117) {
        /* Bone Arrow. Projectile.cs 40860-40865. */
        if (proj->ai[0] >= 35.0f) {
            proj->ai[0] = 35.0f;
            proj->velocity.y += 0.06f;
        }
    } else if (proj->type == 120 || proj->type == 495) {
        /* Frost Arrow 120 (Projectile.cs 40866-40874) and Shadowflame Arrow
         * 495 (41036-41044). */
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, proj->position.x - proj->velocity.x,
                                 proj->position.y - proj->velocity.y, proj->width, proj->height,
                                 proj->type == 120 ? 67 : 27, proj->velocity.x,
                                 proj->velocity.y, 100, 0, 0, 0, 0, 1.2f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->ai[0] >= 30.0f) {
            proj->ai[0] = 30.0f;
            proj->velocity.y += proj->type == 120 ? 0.05f : 0.04f;
        }
    } else if (proj->type == 498) {
        /* Nailhead nail. Projectile.cs 41045-41060; the sound is
         * presentation. Rotation is set here, not by the default arm. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] += 1.0f;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 50.0f) {
            proj->velocity.x *= 0.98f;
            proj->velocity.y += 0.15f;
            proj->rotation += (float)proj->direction * 0.5f;
        } else {
            proj->rotation = (float)atan2((double)proj->velocity.y,
                                          (double)proj->velocity.x) + 1.57f;
        }
    } else if (proj->type == 437) {
        /* Gigazapper zap fades and dies. Projectile.cs 41061-41067. */
        if (proj->ai[0] >= 12.0f) {
            if (proj->ai[0] >= 20.0f) {
                int krc = tr_projectile_kill(sim, proj);
                if (krc != TR_TICK_OK)
                    return krc;
            }
            proj->alpha += 30;
        }
    } else if (proj->type == 645) {
        /* Lunar Flare. Projectile.cs 40631-40693. */
        const tr_world_t *w = &sim->ck->world;
        int32_t tx, ty, ds = 6000, maxu = proj->extra_updates + 1;
        int solid = 0, rc;

        if (proj->ai[1] != -1.0f && proj->position.y > proj->ai[1])
            proj->tile_collide = 1;
        if (isnan(proj->position.x) || isnan(proj->position.y))
            return tr_projectile_kill(sim, proj);
        /* WorldGen.SolidTile(Framing.GetTileSafely(x / 16, y / 16)). */
        tx = tr_f32_to_i32(proj->position.x) / 16;
        ty = tr_f32_to_i32(proj->position.y) / 16;
        if (tx >= 0 && ty >= 0 && tx < w->width && ty < w->height) {
            size_t id = tr_tile_id(w, tx, ty);
            int32_t t = (int32_t)w->tile_type[id];
            uint32_t bits = w->state[id].bits;

            solid = (bits & TR_STATE_ACTIVE) && t >= 0 && t < 699 && sim->world.tile_solid[t]
                && !sim->world.tile_solid_top[t] && !(bits & TR_STATE_HALF_BLOCK)
                && (bits & TR_STATE_SLOPE_MASK) == 0 && !(bits & TR_STATE_ACTUATED);
        }
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      proj->position.x + (float)(proj->width / 2),
                                      proj->position.y + (float)(proj->height / 2));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK && solid)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->ai[1] == -1.0f) {
            float cx, cy;

            proj->ai[0] += 1.0f;
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            proj->tile_collide = 0;
            proj->penetrate = -1;
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            proj->position.x = cx;
            proj->position.y = cy;
            proj->width = 140;
            proj->height = 140;
            /* Center = position (the old centre). */
            proj->position.x = cx - (float)(proj->width / 2);
            proj->position.y = cy - (float)(proj->height / 2);
            proj->alpha -= 10;
            if (proj->alpha < 0)
                proj->alpha = 0;
            if (++proj->frame_counter >= maxu * 3) {
                proj->frame_counter = 0;
                proj->frame++;
            }
            if (proj->ai[0] >= (float)(sim->world.proj_frames[proj->type] * maxu * 3))
                return tr_projectile_kill(sim, proj);
            return TR_TICK_OK;
        }
        proj->alpha = 255;
        if (proj->num_updates == 0) {
            int32_t k, num206 = -1, n = sim->npc_count < 200 ? sim->npc_count : 200;
            float num207 = 60.0f;
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            tr_collision_query_t cq;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (k = 0; k < n; k++) {
                const tr_tick_npc_t *o = &sim->npcs[k];
                float ocx, ocy, d;

                /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
                if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                      && !o->friendly && !o->immortal))
                    continue;
                ocx = o->position.x + (float)(o->width / 2);
                ocy = o->position.y + (float)(o->height / 2);
                d = (float)sqrt((double)((pcx - ocx) * (pcx - ocx) + (pcy - ocy) * (pcy - ocy)));
                if (d < num207
                    && tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ocx, ocy, 0, 0)) {
                    num207 = d;
                    num206 = k;
                }
            }
            if (num206 != -1) {
                proj->ai[0] = 0.0f;
                proj->ai[1] = -1.0f;
                proj->net_update = 1;
                return TR_TICK_OK;
            }
        }
    } else if (proj->type >= 424 && proj->type <= 426) {
        /* Meteor Staff. Projectile.cs 40694-40723. The rotation it adds is
         * replaced by the default arm at 41224. */
        const tr_tick_player_t *ow = &sim->players[proj->owner];
        float vx = proj->velocity.x, vy = proj->velocity.y;
        float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float v27x = cx + vx * inv * 10.0f, v27y = cy + vy * inv * 10.0f;
        float c = (float)cos(1.5707963705062866), sn = (float)sin(1.5707963705062866);
        float cm = (float)cos(-1.5707963705062866), snm = (float)sin(-1.5707963705062866);
        float rpx = vx * c - vy * sn, rpy = vx * sn + vy * c;
        float rmx = vx * cm - vy * snm, rmy = vx * snm + vy * cm;
        int side, rc;

        if (proj->position.y > ow->position.y - 300.0f)
            proj->tile_collide = 1;
        if ((double)proj->position.y < sim->world.world_surface * 16.0)
            proj->tile_collide = 1;
        proj->scale = proj->ai[1];
        proj->rotation += vx * 2.0f;
        for (side = 0; side < 2; side++) {
            float rx = side == 0 ? rpx : rmx, ry = side == 0 ? rpy : rmy;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * 0.33f + vx / 4.0f,
                                          ry * 0.33f + vy / 4.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", v27x + rx, v27y + ry);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 337) {
        /* Blizzard Staff shard. Projectile.cs 40617-40630. */
        const tr_tick_player_t *ow = &sim->players[proj->owner];

        if (proj->position.y > ow->position.y - 300.0f)
            proj->tile_collide = 1;
        if ((double)proj->position.y < sim->world.world_surface * 16.0)
            proj->tile_collide = 1;
        proj->frame = tr_f32_to_i32(proj->ai[1]);
        if (tr_rng_next_max(&sim->main_rand, 2, 40625u) == 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 197, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 344) {
        /* North Pole snowflake. Projectile.cs 40724-40768. */
        int32_t ty = tr_f32_to_i32(proj->position.y + proj->velocity.y) / 16 + 1;

        if (solid_tile_wg(sim, tr_f32_to_i32(proj->position.x) / 16, ty)
            || solid_tile_wg(sim, tr_f32_to_i32(proj->position.x + (float)proj->width) / 16, ty))
            return tr_projectile_kill(sim, proj);
        proj->local_ai[1] += 1.0f;
        if (proj->local_ai[1] > 5.0f) {
            proj->alpha -= 50;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        proj->frame = tr_f32_to_i32(proj->ai[1]);
        if (proj->local_ai[1] >= 20.0f) {
            proj->velocity.y += 0.15f;
            proj->velocity.x *= 0.96f;
        }
        if (proj->local_ai[1] >= 25.0f) {
            int32_t pk = (int32_t)(proj - sim->projectiles), q;
            float zx = 0.0f, num212 = 0.0f;
            const float num213 = 60.0f;

            proj->local_ai[1] = 20.0f;
            for (q = 0; q < 1000 && q < TR_TICK_SIM_PROJECTILE_CAP; q++) {
                const tr_tick_projectile_t *o = &sim->projectiles[q];
                float dx, dy, len;

                if (q == pk || !o->active || o->type != proj->type)
                    continue;
                dx = o->position.x - proj->position.x;
                dy = o->position.y - proj->position.y;
                len = (float)sqrt((double)(dx * dx + dy * dy));
                if (!(len > num213)) {
                    /* Utils.Remap(len, 0, 60, 1, 0): clamped GetLerpValue,
                     * then Lerp. Utils.cs 198-224. */
                    float t = len < 0.0f ? 0.0f : len > num213 ? 1.0f : (len - 0.0f) / (num213 - 0.0f);
                    float num215 = 1.0f + (0.0f - 1.0f) * t;
                    int32_t sg = dx > 0.0f ? 1 : dx < 0.0f ? -1 : 0;

                    num212 += 1.0f;
                    zx += (float)(-sg) * num215;
                }
            }
            if (num212 > 0.0f) {
                float vx = zx;

                if (vx == 0.0f)
                    vx = 1.0f;
                proj->velocity.x += vx * 0.25f;
                proj->velocity.y += 0.0f * 0.25f;
            }
        }
    } else if (proj->type == 345 || proj->type == 336) {
        /* Everscream needle 345 and seedler seed 336. Projectile.cs
         * 40770-40779; the localAI sound is 345's only. */
        if (proj->type == 345 && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        if (proj->ai[0] >= 50.0f) {
            proj->ai[0] = 50.0f;
            proj->velocity.y += 0.5f;
        }
    } else if (proj->type == 246) {
        /* Stynger bolt. Projectile.cs 40781-40789. */
        proj->alpha -= 20;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[0] >= 60.0f) {
            proj->ai[0] = 60.0f;
            proj->velocity.y += 0.15f;
        }
    } else if (proj->type == 311) {
        /* Candy Corn. Projectile.cs 40791-40804. */
        if (proj->alpha > 0)
            proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->ai[0] >= 30.0f) {
            proj->ai[0] = 30.0f;
            if (proj->ai[1] == 0.0f)
                proj->ai[1] = 1.0f;
            proj->velocity.y += 0.5f;
        }
    } else if (proj->type == 312) {
        /* Jack 'O Lantern. Projectile.cs 40805-40815. */
        if (proj->ai[0] >= 5.0f)
            proj->alpha = 0;
        if (proj->ai[0] >= 20.0f) {
            proj->ai[0] = 30.0f;
            proj->velocity.y += 0.5f;
        }
        {
            int lrc = light_center(sim, proj, 0.6f, 0.4f, 0.3f);

            if (lrc != TR_TICK_OK)
                return lrc;
        }
    } else if (proj->type == 616) {
        /* Vortex Beater rocket. Projectile.cs 40943-41029. */
        float num227 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                            + proj->velocity.y * proj->velocity.y));
        float num228 = proj->local_ai[0];
        float num229 = proj->position.x, num230 = proj->position.y, num231 = 800.0f;
        int flag6 = 0;
        int32_t num232 = 0;

        if (proj->alpha < 170) {
            float num224 = 3.0f;
            int32_t k;

            for (k = 0; (float)k < num224; k++) {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, 1, 1, 229,
                                         0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(
                        sim, ds, "position",
                        proj->position.x + (float)(proj->width / 2)
                            - proj->velocity.x * (1.0f / num224) * (float)k,
                        proj->position.y + (float)(proj->height / 2)
                            - proj->velocity.y * (1.0f / num224) * (float)k);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (num228 == 0.0f) {
            proj->local_ai[0] = num227;
            num228 = num227;
        }
        if (proj->alpha > 0)
            proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 20.0f) {
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            tr_collision_query_t cq;
            int32_t k, n = sim->npc_count < 200 ? sim->npc_count : 200;

            proj->ai[0] -= 1.0f;
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            if (proj->ai[1] == 0.0f) {
                for (k = 0; k < n; k++) {
                    const tr_tick_npc_t *o = &sim->npcs[k];
                    float ox, oy, d;

                    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
                    if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                          && !o->friendly && !o->immortal))
                        continue;
                    if (!(proj->ai[1] == 0.0f || proj->ai[1] == (float)(k + 1)))
                        continue;
                    ox = o->position.x + (float)(o->width / 2);
                    oy = o->position.y + (float)(o->height / 2);
                    d = fabsf(pcx - ox) + fabsf(pcy - oy);
                    if (d < num231
                        && tr_collision_can_hit(&cq, pcx, pcy, 1, 1, o->position.x,
                                                o->position.y, o->width, o->height)) {
                        num231 = d;
                        num229 = ox;
                        num230 = oy;
                        flag6 = 1;
                        num232 = k;
                    }
                }
                if (flag6)
                    proj->ai[1] = (float)(num232 + 1);
                flag6 = 0;
            }
            if (proj->ai[1] != 0.0f) {
                int32_t num237 = tr_f32_to_i32(proj->ai[1] - 1.0f);
                const tr_tick_npc_t *o = &sim->npcs[num237];

                /* CanBeChasedBy(this, ignoreDontTakeDamage: true). */
                if (o->active && o->chaseable && o->life_max > 5 && !o->friendly
                    && !o->immortal) {
                    float ox = o->position.x + (float)(o->width / 2);
                    float oy = o->position.y + (float)(o->height / 2);

                    if (fabsf(pcx - ox) + fabsf(pcy - oy) < 1000.0f) {
                        flag6 = 1;
                        num229 = ox;
                        num230 = oy;
                    }
                }
            }
            if (!proj->friendly)
                flag6 = 0;
            if (flag6) {
                float dx = num229 - pcx, dy = num230 - pcy;
                float num243 = (float)sqrt((double)(dx * dx + dy * dy));

                num243 = num228 / num243;
                dx *= num243;
                dy *= num243;
                proj->velocity.x = (proj->velocity.x * 7.0f + dx) / 8.0f;
                proj->velocity.y = (proj->velocity.y * 7.0f + dy) / 8.0f;
            }
        }
    } else if (proj->type == 675) {
        /* Projectile.cs 41069: 675 takes no gravity arm. */
    } else if (proj->type == 639) {
        /* Luminite Arrow (Moon Lord arrow). Projectile.cs 41084-41087.
         * MaxUpdates == extraUpdates + 1 (Projectile.cs 467). */
        if (proj->time_left <= (proj->extra_updates + 1) * 45 - 14)
            proj->velocity.y += 0.1f;
    } else if (proj->type == 710) {
        /* Projectile.cs 41088-41099. */
        if (proj->ai[0] >= 0.0f) {
            proj->ai[0] += 1.0f;
            if (proj->ai[0] >= 20.0f) {
                proj->velocity.y += 0.2f;
                if (proj->velocity.y > 0.0f)
                    proj->velocity.x *= 0.98f;
                if (proj->velocity.y > 12.0f)
                    proj->velocity.y = 12.0f;
            }
        }
    } else if (proj->type == 686 || proj->type == 711) {
        /* Betsy's fireball / Betsy's Wrath. Projectile.cs 41070-41081. */
        if (proj->ai[0] >= 10.0f)
            proj->velocity.y += 0.1f;
        if (proj->ai[0] >= 20.0f)
            proj->velocity.y += 0.1f;
        if (proj->ai[0] > 20.0f)
            proj->ai[0] = 20.0f;
        proj->velocity.x *= 0.99f;
        if (proj->velocity.y > 32.0f)
            proj->velocity.y = 32.0f;
    } else if (proj->type == 507 || proj->type == 508 || proj->type == 662
               || proj->type == 680 || proj->type == 685) {
        /* Projectile.cs 41030-41034. */
        if (proj->ai[0] > 60.0f) {
            proj->velocity.x *= 0.98f;
            proj->velocity.y += 0.3f;
        }
    } else if (proj->type == 634 || proj->type == 635 || proj->type == 442) {
        /* Projectile.cs 41069: no gravity arm. */
    } else if (proj->ai[0] >= 15.0f) {
        proj->ai[0] = 15.0f;
        if (flag4)
            proj->velocity.y -= 0.1f;
        else
            proj->velocity.y += 0.1f;
    }

    /* Projectile.cs 41111-41227. Default rotation (498 sets its own,
     * Projectile.cs 41224). */
    if (proj->type == 921 || proj->type == 926 || proj->type == 937)
        proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.05f;
    else if (proj->type == 248) {
        /* Projectile.cs 41114-41119. */
        if (proj->velocity.x < 0.0f)
            proj->rotation -= (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.05f;
        else
            proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.05f;
    } else if (proj->type == 270 || proj->type == 585 || proj->type == 601
             || proj->type == 706 || proj->type == 837) {
        /* Projectile.cs 41120-41126. */
        proj->sprite_direction = proj->direction;
        if (proj->direction < 0)
            proj->rotation = (float)atan2((double)(0.0f - proj->velocity.y),
                                          (double)(0.0f - proj->velocity.x));
        else
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    } else if (proj->type == 311) {
        /* Projectile.cs 41127-41132. */
        if (proj->ai[1] != 0.0f)
            proj->rotation += proj->velocity.x * 0.1f
                + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 41129u) * 0.025f;
        else
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 1.57f;
    } else if (proj->type == 312) {
        proj->rotation += proj->velocity.x * 0.02f; /* Projectile.cs 41133-41135. */
    }
    else if (proj->type == 682 || proj->type == 435 || proj->type == 408 || proj->type == 459) {
        /* Projectile.cs 41140-41149 (408 and 435/459/682 share the arm). */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        if (proj->direction == -1)
            proj->rotation += 3.14159265358979323846f;
    } else if (proj->type == 436) {
        /* Projectile.cs 41159-41164. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        proj->rotation += 3.14159265358979323846f;
        if (proj->direction == -1)
            proj->rotation += 3.14159265358979323846f;
    } else if (proj->type == 532) {
        /* Bone Glove skull. Projectile.cs 41184-41186. */
        proj->rotation += 0.2f + fabsf(proj->velocity.x) * 0.1f;
    } else if (proj->type == 772) {
        /* Geode. Projectile.cs 41190-41192. */
        float sg = proj->velocity.x > 0.0f ? 1.0f : (proj->velocity.x < 0.0f ? -1.0f : 0.0f);

        proj->rotation += sg * (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.05f;
    } else if (proj->type == 485) {
        /* Hellwing bat. Projectile.cs 41193-41215. */
        int32_t ds = 6000;
        int rc;

        /* FNA Vector2 / float multiplies by the reciprocal. */
        proj->velocity.x = (proj->velocity.x * 39.0f + proj->ai[0]) * (1.0f / 40.0f);
        proj->velocity.y = (proj->velocity.y * 39.0f + proj->ai[1]) * (1.0f / 40.0f);
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_mid_center(sim, ds, proj->position.x + (float)(proj->width / 2),
                                        proj->position.y + (float)(proj->height / 2));
        if (rc != TR_TICK_OK)
            return rc;
        proj->frame_counter++;
        if (proj->frame_counter >= 2) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= 5)
                proj->frame = 0;
        }
        if (proj->velocity.x < 0.0f) {
            proj->sprite_direction = -1;
            proj->rotation = (float)atan2((double)(0.0f - proj->velocity.y),
                                          (double)(0.0f - proj->velocity.x));
        } else {
            proj->sprite_direction = 1;
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        }
    } else if (proj->type == 469) {
        /* Bee Arrow. Projectile.cs 41165-41174. */
        proj->sprite_direction = proj->velocity.x > 0.0f ? -1 : 1;
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + 1.57f;
    } else if (proj->type == 477) {
        /* Crystal Dart. Projectile.cs 41175-41183. */
        if (proj->local_ai[1] < 5.0f) {
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 1.57f;
            proj->local_ai[1] += 1.0f;
        } else {
            proj->rotation = (proj->rotation * 2.0f
                              + (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                              + 1.57f) / 3.0f;
        }
    } else if (proj->type == 675)
        proj->rotation += proj->velocity.x * 0.03f; /* Projectile.cs 41135. */
    else if (proj->type == 676) {
        /* Projectile.cs 41139: no rotation change. */
    }
    else if (proj->type == 660)
        /* Projectile.cs 41150-41151. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            + 3.14159265358979323846f / 4.0f;
    else if (proj->type == 640) {
        /* Projectile.cs 41217-41220. */
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f)
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 3.14159265358979323846f / 2.0f;
    }
    else if (proj->type == 325)
        /* Projectile.cs 41221-41222. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            - 3.14159265358979323846f / 2.0f;
    else if (proj->type == 684 || proj->type == 686 || proj->type == 711 || proj->type == 712)
        /* Projectile.cs 41156-41157. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            + 3.14159265358979323846f / 2.0f;
    else if (proj->type == 662 || proj->type == 685)
        /* Projectile.cs 41152-41153. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            - 3.14159265358979323846f - 3.14159265358979323846f / 4.0f;
    else if (proj->type != 498)
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;

    /* Projectile.cs 41229-41240. */
    flag7 = 1;
    if (flag7) {
        if (flag4 && proj->velocity.y < -16.0f)
            proj->velocity.y = -16.0f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
    }
    return TR_TICK_OK;
}
