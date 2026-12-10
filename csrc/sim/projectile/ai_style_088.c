/* Exact port of Projectile.VanillaAI aiStyle 88 (cultist / vortex lightning).
 * Oracle: Projectile.cs 24468-24747. Census: CultistBossLightningOrb 465,
 * CultistBossLightningOrbArc 466, VortexLightning 580.
 *
 * Type 465 is the orb; 466/580 are the arcs (critters lane: arcs, orb
 * sparks, lights and the TrailingMode 1 dust are ported). SoundEngine is
 * skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/collision_query.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/unified_random.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style88_types[] = { 465, 466, 580 };

int tr_projectile_style088_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style88_types) / sizeof(k_style88_types[0]); i++) {
        if (k_style88_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_088_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    (void)last;
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 collide has no sim");
    /* Projectile.cs 14377-14387. */
    if (proj->type != 466 && proj->type != 580 && proj->type != 640)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide type=%d Projectile.cs 14377",
                                (int)proj->type);
    if (proj->local_ai[1] < 1.0f) {
        proj->local_ai[1] += 2.0f;
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}


static const float k_pi88 = 3.1415927f;

static float cx88(const tr_tick_projectile_t *p) { return p->position.x + (float)(p->width / 2); }
static float cy88(const tr_tick_projectile_t *p) { return p->position.y + (float)(p->height / 2); }

static void rot88(float x, float y, double r, float *ox, float *oy)
{
    float c = (float)cos(r), s = (float)sin(r);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void norm88(float x, float y, float *ox, float *oy)
{
    float v = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * v;
    *oy = y * v;
}

static void cq88(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int new_child(tr_tick_sim_t *sim, const tr_tick_projectile_t *parent, float x, float y,
                     float vx, float vy, int32_t type, int32_t dmg, float kb, int32_t owner,
                     float ai0, float ai1)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, dmg, kb, owner, ai0, ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
        /* ApplyStatsFromSource and the parent's banner. */
        sim->projectiles[slot].original_damage = sim->projectiles[slot].damage;
        sim->projectiles[slot].banner_id_to_respond_to = parent->banner_id_to_respond_to;
    }
    return TR_TICK_OK;
}

/* Orb arcs. Projectile.cs 24490-24516 (critters lane). */
static int orb_arcs(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t idx[5];
    float px[5], py[5];
    int32_t n = 0, k;
    float cx = cx88(proj), cy = cy88(proj);
    tr_collision_query_t cq;
    cq88(sim, &cq);
    for (k = 0; k < 255 && k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
        const tr_tick_player_t *pl = &sim->players[k];
        float qx, qy, d;
        if (!pl->active || pl->dead)
            continue;
        qx = pl->position.x + (float)(pl->width / 2);
        qy = pl->position.y + (float)(pl->height / 2);
        d = (float)sqrt((double)((qx - cx) * (qx - cx) + (qy - cy) * (qy - cy)));
        if (d < 2000.0f && tr_collision_can_hit(&cq, cx, cy, 1, 1, qx, qy, 1, 1)) {
            idx[n] = k;
            px[n] = qx;
            py[n] = qy;
            if (++n >= 5)
                break;
        }
    }
    (void)idx;
    for (k = 0; k < n; k++) {
        float vx = px[k] - cx, vy = py[k] - cy, rx, ry, nx, ny, aiv;
        double a, b;
        int rc;
        aiv = (float)tr_rng_next_max(&sim->main_rand, 100, 24509u);
        a = tr_rng_next_double(&sim->main_rand, 24510u) * 0.7853981852531433;
        b = tr_rng_next_double(&sim->main_rand, 24510u) * 0.7853981852531433;
        rot88(vx, vy, a - b, &rx, &ry);
        norm88(rx, ry, &nx, &ny);
        rc = new_child(sim, proj, cx, cy, nx * 7.0f, ny * 7.0f, 466, proj->damage, 0.0f,
                       sim->world.my_player, (float)atan2((double)vy, (double)vx), aiv);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Orb sparks. Projectile.cs 24529-24557 (critters lane). */
static int orb_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int pass, rc;
    float cx = cx88(proj), cy = cy88(proj);
    for (pass = 0; pass < 2; pass++) {
        float num = (float)tr_rng_next_double(&sim->main_rand, 24530u) * 1.0f - 0.5f;
        float vx, vy, rx, ry, dx, dy;
        int32_t ds = 6000;
        if (num < -0.5f)
            num = -0.5f;
        if (num > 0.5f)
            num = 0.5f;
        rot88((float)(-proj->width) * (pass == 0 ? 0.2f : 0.6f) * proj->scale, 0.0f,
              (double)(num * (k_pi88 * 2.0f)), &vx, &vy);
        rot88(vx, vy, (double)(float)atan2((double)proj->velocity.y, (double)proj->velocity.x),
              &rx, &ry);
        rc = tr_npc_dust_new(sim, cx - 1.0f * 5.0f, cy - 1.0f * 5.0f, 10, 10, 226,
                             (0.0f - proj->velocity.x) / 3.0f, (0.0f - proj->velocity.y) / 3.0f,
                             150, 0, 0, 0, 0, 0.7f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (pass == 0) {
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx, cy + ry);
            norm88(cx + rx - cx, cy + ry - cy, &dx, &dy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx * 2.0f, dy * 2.0f);
        } else {
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx, cy + ry);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Lightning arcs 466 and 580. Projectile.cs 24558-24746 (critters lane). */
static int arc(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int is580 = proj->type == 580;
    float cx = cx88(proj), cy = cy88(proj);
    int rc, k;
    if (is580 && proj->local_ai[1] == 0.0f && proj->ai[0] >= 900.0f) {
        proj->ai[0] -= 1000.0f;
        proj->local_ai[1] = -1.0f;
    }
    proj->frame_counter++;
    rc = tr_light_add_pos(sim, cx, cy, 0.3f, 0.45f, 0.5f);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
        int draw;
        if (proj->frame_counter >= proj->extra_updates * 2) {
            int same = 1;
            int32_t n;
            tr_tick_vec2_t o0, on;
            proj->frame_counter = 0;
            if (tr_projectile_old_pos_at(sim, proj, 0, &o0) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "oldPos 466 Projectile.cs 24565");
            for (n = 1; tr_projectile_old_pos_at(sim, proj, n, &on) == 0; n++)
                if (on.x != o0.x || on.y != o0.y)
                    same = 0;
            if (same)
                return tr_projectile_kill(sim, proj);
        }
        draw = tr_rng_next_max(&sim->main_rand, proj->extra_updates, 24576u) == 0;
        if (draw && is580) {
            /* velocity is zero here, so the second Next always runs. */
            draw = tr_rng_next_max(&sim->main_rand, proj->local_ai[1] == 2.0f ? 2 : 6, 24683u) == 0;
        }
        if (draw) {
            for (k = 0; k < 2; k++) {
                float a = proj->rotation
                    + (tr_rng_next_max(&sim->main_rand, 2, 24578u) == 1 ? -1.0f : 1.0f)
                          * (k_pi88 / 2.0f);
                float m = (float)tr_rng_next_double(&sim->main_rand, 24579u) * 0.8f + 1.0f;
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 226, (float)cos((double)a) * m,
                                     (float)sin((double)a) * m, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 5, 24586u) == 0) {
                float rx, ry, f, vx, vy;
                int32_t ds = 6000;
                rot88(proj->velocity.x, proj->velocity.y, 1.5707963705062866, &rx, &ry);
                f = (float)tr_rng_next_double(&sim->main_rand, 24587u) - 0.5f;
                rx = rx * f * (float)proj->width;
                ry = ry * f * (float)proj->width;
                rc = tr_npc_dust_new(sim, cx + rx - 1.0f * 4.0f, cy + ry - 1.0f * 4.0f, 8, 8, 31,
                                     0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, tr_zero_minus_abs_f(vy));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    {
        float num775, spx = -0.0f, spy = -1.0f, ex = (float)(proj->extra_updates + 1);
        tr_unified_random_t ur;
        int32_t tries = 0;
        if (proj->frame_counter < proj->extra_updates * 2)
            return TR_TICK_OK;
        proj->frame_counter = 0;
        num775 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                      + proj->velocity.y * proj->velocity.y));
        tr_urand_init(&ur, (int32_t)proj->ai[1]);
        for (;;) {
            int32_t num777 = tr_urand_next(&ur);
            float f, vx, vy;
            int bad = 0;
            proj->ai[1] = (float)num777;
            num777 %= 100;
            f = (float)num777 / 100.0f * (k_pi88 * 2.0f);
            vx = (float)cos((double)f);
            vy = (float)sin((double)f);
            if (vy > 0.0f)
                vy *= -1.0f;
            if (vy > -0.02f)
                bad = 1;
            if (vx * ex * 2.0f * num775 + proj->local_ai[0] > 40.0f)
                bad = 1;
            if (vx * ex * 2.0f * num775 + proj->local_ai[0] < -40.0f)
                bad = 1;
            if (bad) {
                if (tries++ >= 100) {
                    proj->velocity.x = 0.0f;
                    proj->velocity.y = 0.0f;
                    if (!is580)
                        proj->local_ai[1] = 1.0f;
                    else if (proj->local_ai[1] < 1.0f)
                        proj->local_ai[1] += 2.0f;
                    break;
                }
                continue;
            }
            spx = vx;
            spy = vy;
            break;
        }
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f) {
            float rx, ry;
            proj->local_ai[0] += spx * ex * 2.0f * num775;
            rot88(spx, spy, (double)(proj->ai[0] + k_pi88 / 2.0f), &rx, &ry);
            proj->velocity.x = rx * num775;
            proj->velocity.y = ry * num775;
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + k_pi88 / 2.0f;
            if (is580 && tr_rng_next_max(&sim->main_rand, 4, 24735u) == 0
                && sim->world.net_mode != 1 && proj->local_ai[1] == 0.0f) {
                float num787 = (float)tr_rng_next_range(&sim->main_rand, -3, 4, 24736u)
                    * (k_pi88 / 3.0f) / 3.0f;
                float ux = (float)cos((double)proj->ai[0]), uy = (float)sin((double)proj->ai[0]);
                float v95x, v95y, len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                             + proj->velocity.y * proj->velocity.y));
                tr_collision_query_t cq;
                rot88(ux, uy, (double)num787, &v95x, &v95y);
                v95x *= len;
                v95y *= len;
                cq88(sim, &cq);
                if (!tr_collision_can_hit_line(&cq, cx, cy, 0, 0, cx + v95x * 50.0f,
                                               cy + v95y * 50.0f, 0, 0)) {
                    rc = new_child(sim, proj, cx - v95x, cy - v95y, v95x, v95y, proj->type,
                                   proj->damage, proj->knock_back, proj->owner,
                                   (float)atan2((double)v95y, (double)v95x) + 1000.0f,
                                   proj->ai[1]);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_088_trailing_mode1_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* TrailingMode 1 shift dust for 466 and 580. Projectile.cs 13385-13401. */
    float a = proj->rotation + k_pi88 / 2.0f
        + (tr_rng_next_max(&sim->main_rand, 2, 13386u) == 1 ? -1.0f : 1.0f) * (k_pi88 / 2.0f);
    float m = (float)tr_rng_next_double(&sim->main_rand, 13387u) * 2.0f + 2.0f;
    tr_tick_vec2_t o;
    int32_t ds = 6000, last = 0;
    int rc;
    while (tr_projectile_old_pos_at(sim, proj, last + 1, &o) == 0)
        last++;
    if (tr_projectile_old_pos_at(sim, proj, last, &o) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "oldPos 466 Projectile.cs 13389");
    rc = tr_npc_dust_new(sim, o.x, o.y, 0, 0, 229, (float)cos((double)a) * m,
                         (float)sin((double)a) * m, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.7f);
    return rc;
}

static int style465(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t frames;

    /* Projectile.cs 24470-24473. PlaySound skipped under dedServ. */
    if (proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    /* Projectile.cs 24475-24487. */
    if (proj->ai[0] < 180.0f) {
        proj->alpha -= 5;
        if (proj->alpha < 0)
            proj->alpha = 0;
    } else {
        proj->alpha += 5;
        if (proj->alpha > 255) {
            proj->alpha = 255;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    }

    /* Projectile.cs 24489-24516. */
    proj->ai[0] += 1.0f;
    if (fmodf(proj->ai[0], 30.0f) == 0.0f && proj->ai[0] < 180.0f
        && sim->world.net_mode != 1) {
        rc = orb_arcs(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = tr_light_add_pos(sim, cx88(proj), cy88(proj), 0.4f, 0.85f, 0.9f); /* Projectile.cs 24519 */
    if (rc != TR_TICK_OK)
        return rc;
    proj->frame_counter++;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
        frames = 1;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    /* Projectile.cs 24526-24557. */
    if (proj->alpha >= 150 || !(proj->ai[0] < 180.0f))
        return TR_TICK_OK;

    return orb_dust(sim, proj);
}

int tr_projectile_ai_style_088(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 88 has no sim");
    if (!tr_projectile_style088_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 88 type=%d Projectile.cs 24468",
                                (int)proj->type);
    }
    if (proj->type == 465)
        return style465(sim, proj);
    if (proj->type == 466 || proj->type == 580)
        return arc(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 88 body Projectile.cs 24468");
}
