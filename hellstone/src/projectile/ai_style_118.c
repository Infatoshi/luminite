/* Exact port of Projectile.VanillaAI aiStyle 118 (Nebula Arcanum orb 617)
 * and aiStyle 119 (its trailing bolt 618). Oracle: Projectile.cs
 * 26919-27067 (AI_118), 27069-27133 (AI_119), Kill 51995-52086 (617) and
 * 52110-52132 (618, the 620 shard burst with dust 86). The tile bounce
 * (14359), collide box (13838) and local-immunity arms (11527, 11536) live
 * in projectile_update.c and combat.c. Dust customData = this follows the
 * orb through Dust.UpdateDust (tick/dust_update.c).
 */

#include "terraria/collision_query.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
#include "terraria/world/dust_update.h"

#include <math.h>

#define K_PI ((float)3.14159265358979323846)

int tr_projectile_style118_supported_type(int32_t type)
{
    return type == 617 || type == 618;
}

static float pcx(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float pcy(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static float vlen(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

static int32_t slot_of(const tr_tick_sim_t *sim, const tr_tick_projectile_t *p)
{
    return (int32_t)(p - sim->projectiles);
}

/* GetProjectileSource_FromThis stacks crit and armor penetration
 * (Projectile.TML.cs 143-159). */
static void stack_parent(tr_tick_sim_t *sim, int32_t ps, int32_t pk)
{
    if (ps < 0 || ps >= TR_TICK_SIM_PROJECTILE_CAP)
        return;
    sim->projectiles[ps].crit += sim->projectiles[pk].crit;
    sim->projectiles[ps].armor_penetration += sim->projectiles[pk].armor_penetration;
    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
}

/* NewDust(Center - v * 30, 0, 0, type) for the orbit dust; v drawn first. */
static int orbit_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_vec2_t v,
                      int32_t type, int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, pcx(proj) - v.x * 30.0f, pcy(proj) - v.y * 30.0f, 0, 0, type,
                           0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, ds);
}

/* noGravity, position = Center - v * dist, velocity = v.RotatedBy(rot) * mul,
 * scale = base + NextFloat(), fadeIn 0.5, customData = this. */
static int orbit_dust_pose(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t ds,
                           tr_tick_vec2_t v, float dist, double rot, float mul, float base,
                           uint32_t site)
{
    tr_tick_vec2_t r = tr_rotated_by(v.x, v.y, rot);
    int rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", pcx(proj) - v.x * dist,
                                  pcy(proj) - v.y * dist);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", r.x * mul, r.y * mul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 base + (float)tr_rng_next_double(&sim->main_rand, site));
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
    if (rc == TR_TICK_OK && ds >= 0 && ds < 6000)
        tr_world_dust_custom_set_proj(sim, ds, slot_of(sim, proj));
    return rc;
}

/* Dust 86/90 arm: v, NewDust, then position uses Next(lo, hi). */
static int spiral_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type_fixed,
                       int choose, float base, int crimson)
{
    tr_tick_vec2_t v = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 26934u);
    int32_t type = type_fixed, ds;
    float dist;
    int rc;

    if (choose)
        type = tr_rng_next_max(&sim->main_rand, 2, 26935u) == 0 ? 86 : 90;
    rc = orbit_dust(sim, proj, v, type, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    dist = (float)tr_rng_next_range(&sim->main_rand, 10, 21, 26937u);
    rc = orbit_dust_pose(sim, proj, ds, v, dist, 1.5707963705062866, 6.0f, base, 26939u);
    if (rc == TR_TICK_OK && crimson)
        rc = tr_npc_dust_set_color(sim, ds, "color", 220, 20, 60, 255);
    return rc;
}

/* Dust 240 arm: v, NewDust(Center - v * 30, 240), position Center - v * dist. */
static int ring_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int dist_rand, float mul,
                     float base)
{
    tr_tick_vec2_t v = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 26944u);
    float dist = 30.0f;
    int32_t ds;
    int rc = orbit_dust(sim, proj, v, 240, &ds);

    if (rc != TR_TICK_OK)
        return rc;
    if (dist_rand)
        dist = (float)tr_rng_next_range(&sim->main_rand, 20, 31, 26994u);
    return orbit_dust_pose(sim, proj, ds, v, dist, -1.5707963705062866, mul, base, 26948u);
}

static int chase_ok(const tr_tick_npc_t *n, int ignore_dont_take_damage)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
    return n->active && n->chaseable && n->life_max > 5
        && (!n->dont_take_damage || ignore_dont_take_damage) && !n->friendly && !n->immortal;
}

static int ai_617(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num933 = 0;
    int rc;

    proj->ai[0] += 1.0f;
    if (vlen(proj->velocity.x, proj->velocity.y) <= 4.0f)
        num933 = 1;
    proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;

    if (num933 == 0) {
        /* Projectile.cs 26930-26964. */
        proj->rotation -= K_PI / 30.0f;
        if (tr_rng_next_max(&sim->main_rand, 3, 26931u) == 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 26932u) == 0)
                rc = spiral_dust(sim, proj, 0, 1, 0.5f, 0);
            else
                rc = ring_dust(sim, proj, 0, 3.0f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->ai[0] >= 30.0f) {
            proj->velocity.x *= 0.98f;
            proj->velocity.y *= 0.98f;
            proj->scale += 0.0074468083f;
            if (proj->scale > 1.3f)
                proj->scale = 1.3f;
            proj->rotation -= K_PI / 180.0f;
        }
        if (vlen(proj->velocity.x, proj->velocity.y) < 4.1f) {
            /* FNA Vector2.Normalize (instance): multiply by 1 / Length. */
            float inv = 1.0f / vlen(proj->velocity.x, proj->velocity.y);

            proj->velocity.x *= inv;
            proj->velocity.y *= inv;
            proj->velocity.x *= 4.0f;
            proj->velocity.y *= 4.0f;
            proj->ai[0] = 0.0f;
        }
    } else {
        /* Projectile.cs 26966-27061. */
        float tx = pcx(proj), ty = pcy(proj), num935 = 800.0f;
        int flag57 = 0;
        int32_t num936 = 0, m;

        proj->rotation -= K_PI / 30.0f;
        if (tr_rng_next_max(&sim->main_rand, 2, 26969u) == 0) {
            rc = spiral_dust(sim, proj, 86, 0, 0.9f, 0);
            if (rc == TR_TICK_OK)
                rc = spiral_dust(sim, proj, 90, 0, 0.9f, 1);
        } else {
            rc = ring_dust(sim, proj, 1, 5.0f, 0.9f);
        }
        if (rc != TR_TICK_OK)
            return rc;
        if (fmodf(proj->ai[0], 30.0f) == 0.0f && proj->ai[0] < 241.0f
            && sim->world.my_player == proj->owner) {
            tr_tick_vec2_t v = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, 27003u);
            int32_t ps = -1;

            rc = tr_projectile_new(sim, pcx(proj), pcy(proj), v.x * 12.0f, v.y * 12.0f, 618,
                                   proj->damage / 2, 0.0f, proj->owner, 0.0f,
                                   (float)slot_of(sim, proj), 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            stack_parent(sim, ps, slot_of(sim, proj));
        }
        if (proj->ai[1] == 0.0f) {
            tr_collision_query_t cq;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (m = 0; m < 200 && m < sim->npc_count; m++) {
                const tr_tick_npc_t *n = &sim->npcs[m];
                float nx, ny, d;

                if (!chase_ok(n, 0))
                    continue;
                nx = n->position.x + (float)(n->width / 2);
                ny = n->position.y + (float)(n->height / 2);
                d = vlen(pcx(proj) - nx, pcy(proj) - ny);
                if (d < num935
                    && tr_collision_can_hit(&cq, proj->position.x + (float)(proj->width / 2),
                                            proj->position.y + (float)(proj->height / 2), 1, 1,
                                            n->position.x, n->position.y, n->width,
                                            n->height)) {
                    num935 = d;
                    tx = nx;
                    ty = ny;
                    flag57 = 1;
                    num936 = m;
                }
            }
            if (flag57) {
                if (proj->ai[1] != (float)(num936 + 1))
                    proj->net_update = 1;
                proj->ai[1] = (float)(num936 + 1);
            }
            flag57 = 0;
        }
        if (proj->ai[1] != 0.0f) {
            int32_t num938 = (int32_t)(proj->ai[1] - 1.0f);

            if (num938 < 0 || num938 >= 200 || num938 >= sim->npc_count)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "617 target %d Projectile.cs 27031", (int)num938);
            {
                const tr_tick_npc_t *n = &sim->npcs[num938];
                float nx = n->position.x + (float)(n->width / 2);
                float ny = n->position.y + (float)(n->height / 2);

                if (n->active && chase_ok(n, 1) && vlen(pcx(proj) - nx, pcy(proj) - ny) < 1000.0f) {
                    flag57 = 1;
                    tx = nx;
                    ty = ny;
                }
            }
        }
        if (!proj->friendly)
            flag57 = 0;
        if (flag57) {
            float num939 = 4.0f;
            int32_t num940 = 8;
            float vx = proj->position.x + (float)proj->width * 0.5f;
            float vy = proj->position.y + (float)proj->height * 0.5f;
            float num941 = tx - vx, num942 = ty - vy;
            float num943 = (float)sqrt((double)(num941 * num941 + num942 * num942));

            num943 = num939 / num943;
            num941 *= num943;
            num942 *= num943;
            proj->velocity.x = (proj->velocity.x * (float)(num940 - 1) + num941) / (float)num940;
            proj->velocity.y = (proj->velocity.y * (float)(num940 - 1) + num942) / (float)num940;
        }
    }

    /* Projectile.cs 27063-27067. */
    if (proj->alpha < 150) {
        rc = tr_light_add_pos(sim, pcx(proj), pcy(proj), 0.7f, 0.2f, 0.6f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] >= 600.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}

static float sign_f(float v)
{
    return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f);
}

static int ai_618(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* AI_119 for 618: parent 617, life 420, pull 0.15. Projectile.cs 27069-27133. */
    const float num946 = 420.0f;
    int flag60 = 1;
    int32_t num948;
    tr_tick_projectile_t *par = NULL;
    int rc;

    proj->ai[0] += 1.0f;
    if (!(proj->ai[0] < num946))
        return TR_TICK_OK;
    num948 = (int32_t)proj->ai[1];
    if (num948 < 0 || num948 >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "618 parent %d Projectile.cs 27100",
                                (int)num948);
    par = &sim->projectiles[num948];
    if (par->active && par->type == 617) {
        tr_tick_vec2_t op;

        if (tr_projectile_old_pos_at(sim, par, 1, &op) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "617 oldPos[1] Projectile.cs 27102");
        if (!(op.x == 0.0f && op.y == 0.0f)) {
            proj->position.x += par->position.x - op.x;
            proj->position.y += par->position.y - op.y;
        }
        if (isnan(pcx(proj)) || isnan(pcy(proj)))
            return tr_projectile_kill(sim, proj);
    } else {
        proj->ai[0] = num946;
        flag60 = 0;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag60) {
        float l;

        proj->velocity.x += sign_f(pcx(par) - pcx(proj)) * 0.15f;
        proj->velocity.y += sign_f(pcy(par) - pcy(proj)) * 0.15f;
        l = vlen(proj->velocity.x, proj->velocity.y);
        if (l > 6.0f) {
            float f = 6.0f / vlen(proj->velocity.x, proj->velocity.y);

            proj->velocity.x *= f;
            proj->velocity.y *= f;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 27123u) == 0) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, pcx(proj), pcy(proj), 8, 8, 86, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", pcx(proj), pcy(proj));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x, proj->velocity.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        if (flag60 && ds >= 0 && ds < 6000)
            tr_world_dust_custom_set_proj(sim, ds, (int32_t)proj->ai[1]);
    }
    proj->alpha = 255;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_118(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_118 has no sim");
    if (proj->type == 617)
        return ai_617(sim, proj);
    if (proj->type == 618)
        return ai_618(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_118/119 type=%d Projectile.cs 26919",
                            (int)proj->type);
}

/* Center + v * (float)NextDouble() * width / 2 (Vector2 / float multiplies
 * by the reciprocal). */
static void ring_point(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, tr_tick_vec2_t v,
                       int with_rand, uint32_t site, float *x, float *y)
{
    float r = with_rand ? (float)tr_rng_next_double(&sim->main_rand, site) : 1.0f;
    float w = (float)proj->width;

    if (with_rand) {
        *x = pcx(proj) + v.x * r * w * 0.5f;
        *y = pcy(proj) + v.y * r * w * 0.5f;
    } else {
        *x = pcx(proj) + v.x * w * 0.5f;
        *y = pcy(proj) + v.y * w * 0.5f;
    }
}

static int kill_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type, int32_t alpha,
                     float scale, int edge, int32_t *ds)
{
    tr_tick_vec2_t v;
    float x, y;
    int rc;

    *ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height, type,
                         0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (edge) {
        /* UnitX.RotatedByRandom(pi).RotatedBy(velocity.ToRotation()) * width / 2. */
        v = tr_rotated_by_random(sim, 1.0f, 0.0f, 3.1415927410125732, 52023u);
        v = tr_rotated_by(v.x, v.y,
                          (double)(float)atan2((double)proj->velocity.y,
                                               (double)proj->velocity.x));
        ring_point(sim, proj, v, 0, 0u, &x, &y);
    } else {
        v = tr_rotated_by_random(sim, 0.0f, 1.0f, 3.1415927410125732, 52005u);
        ring_point(sim, proj, v, 1, 52005u, &x, &y);
    }
    return tr_npc_dust_set_vec2(sim, *ds, "position", x, y);
}

static int spawn_shards(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t n, float ylim,
                        int32_t lo, int32_t hi, int32_t dust)
{
    int32_t k;
    int rc;

    for (k = 0; k < n; k++) {
        float bx = (30.0f - -30.0f) * (float)tr_rng_next_double(&sim->main_rand, 52058u) + -30.0f;
        float by = (30.0f - -30.0f) * (float)tr_rng_next_double(&sim->main_rand, 52058u) + -30.0f;
        float vx, vy, inv, m;
        int32_t ps = -1;

        bx += pcx(proj);
        by += pcy(proj);
        do {
            vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52059u);
            vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52059u);
        } while (vx == 0.0f && vy == 0.0f);
        inv = 1.0f / vlen(vx, vy);
        vx *= inv;
        vy *= inv;
        if (vy > ylim)
            vy *= -1.0f;
        m = (float)tr_rng_next_range(&sim->main_rand, lo, hi, 52068u) * 0.1f;
        vx *= m;
        vy *= m;
        rc = tr_projectile_new(sim, bx, by, vx, vy, 620, (int32_t)((double)proj->damage * 0.65),
                               proj->knock_back * 0.8f, proj->owner, (float)dust, 0.0f, 0.0f,
                               &ps);
        if (rc != TR_TICK_OK)
            return rc;
        stack_parent(sim, ps, slot_of(sim, proj));
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_118_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t k, ds;
    int rc;

    if (proj->type == 618) {
        /* Projectile.cs 52110-52132: ai[0] = 86, then the 620 burst. */
        proj->ai[0] = 86.0f;
        return tr_projectile_style29_shard_burst(sim, proj, 86, 0);
    }
    if (proj->type != 617)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill AI_118 type=%d Projectile.cs 51995",
                                (int)proj->type);

    /* Projectile.cs 51995-52001: blast, Damage. Sound skipped (dedServ). */
    tr_projectile_resize(proj, 176, 176);
    proj->max_penetrate = -1;
    proj->penetrate = -1;
    rc = tr_projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    for (k = 0; k < 4; k++) {
        rc = kill_dust(sim, proj, 240, 100, 1.5f, 0, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 30; k++) {
        rc = kill_dust(sim, proj, 62, 200, 3.7f, 0, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc == TR_TICK_OK)
            rc = kill_dust(sim, proj, 90, 100, 1.5f, 0, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc == TR_TICK_OK) /* Color.Crimson * 0.5f (FNA Color.Multiply truncates). */
            rc = tr_npc_dust_set_color(sim, ds, "color", 110, 10, 30, 127);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 20; k++) {
        /* 10 dust 62 (scale 2.7), then 10 dust 240 (scale 1.5), on the rim. */
        rc = kill_dust(sim, proj, k < 10 ? 62 : 240, 0, k < 10 ? 2.7f : 1.5f, 1, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 2; k++) {
        int32_t gs = 600, a, b, gt;
        float gx, gy, gvx = 0.0f, gvy = 0.0f, px, py;
        tr_tick_vec2_t v;

        a = tr_rng_next_max(&sim->main_rand, 100, 52040u);
        gx = proj->position.x + (float)(proj->width * a) / 100.0f;
        b = tr_rng_next_max(&sim->main_rand, 100, 52040u);
        gy = proj->position.y + (float)(proj->height * b) / 100.0f;
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 52040u);
        rc = tr_npc_gore_new_slot(sim, gx - 10.0f, gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        v = tr_rotated_by_random(sim, 0.0f, 1.0f, 3.1415927410125732, 52041u);
        ring_point(sim, proj, v, 1, 52041u, &px, &py);
        rc = tr_npc_gore_set_vec2(sim, gs, "position", px, py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
        if (rc != TR_TICK_OK)
            return rc;
        gvx *= 0.3f;
        gvy *= 0.3f;
        gvx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52044u) * 0.05f;
        gvy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52045u) * 0.05f;
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.my_player == proj->owner) {
        int32_t me = slot_of(sim, proj), num178, num179, num180, num181;

        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *o = &sim->projectiles[k];

            if (o->active && o->type == 618 && o->ai[1] == (float)me) {
                rc = tr_projectile_kill(sim, o);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        num178 = tr_rng_next_range(&sim->main_rand, 5, 9, 52054u);
        num179 = tr_rng_next_range(&sim->main_rand, 5, 9, 52055u);
        num180 = tr_rng_next_max(&sim->main_rand, 2, 52056u) == 0 ? 86 : 90;
        num181 = num180 == 86 ? 90 : 86;
        rc = spawn_shards(sim, proj, num178, 0.2f, 70, 101, num180);
        if (rc == TR_TICK_OK)
            rc = spawn_shards(sim, proj, num179, 0.4f, 40, 81, num181);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
