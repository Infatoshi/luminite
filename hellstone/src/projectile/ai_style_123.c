/* Exact port of Projectile.VanillaAI aiStyle 123 (Lunar Portal / Rainbow
 * Crystal sentries). Oracle: Projectile.cs 27207-27382; Kill 51788-51803.
 *
 * Supported types: Lunar Portal 641, Rainbow Crystal 643. Lighting and
 * sound are presentation. Dust goes through tr_npc_dust_new (its own
 * screen cull); customData Vector2 is recorded for Dust.cs 823-829.
 */

#include "terraria/light.h"
#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/world/dust_update.h"

#include <math.h>

#define K_PI 3.14159265358979323846f

int tr_projectile_style123_supported_type(int32_t type)
{
    return type == 641 || type == 643;
}

static float nf(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rot(float x, float y, double rad, float *ox, float *oy)
{
    /* Utils.RotatedBy around the origin. Utils.cs 966-976. */
    float c = (float)cos(rad), s = (float)sin(rad);

    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void rot_random(tr_tick_sim_t *sim, float x, float y, double max, float *ox, float *oy,
                       uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, x, y, max, site);

    *ox = r.x;
    *oy = r.y;
}

static int can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage || npc->friendly)
        return 0;
    return !npc->immortal;
}

static int can_hit_line(tr_tick_sim_t *sim, float x1, float y1, float x2, float y2)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(a, 0, 0, b, 0, 0). */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, x1, y1, 0, 0, x2, y2, 0, 0);
}

static int new_child(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float x, float y, float vx,
                     float vy, int32_t type, float ai0, float ai1)
{
    /* NewProjectile(GetProjectileSource_FromThis(), ...): parent crit and
     * armor penetration stack (Projectile.TML.cs 143-159). */
    int32_t ps = 1000;
    size_t pk = (size_t)(proj - sim->projectiles);
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, proj->damage, proj->knock_back,
                               proj->owner, ai0, ai1, 0.0f, &ps);

    if (rc != TR_TICK_OK)
        return rc;
    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
        sim->projectiles[ps].crit += proj->crit;
        sim->projectiles[ps].armor_penetration += proj->armor_penetration;
        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
    }
    return TR_TICK_OK;
}

static float disco_hue(const tr_tick_sim_t *sim)
{
    /* Main.rgbToHsl(new Color(DiscoR, DiscoG, DiscoB)).X. Main.cs 41290-41324. */
    float num = (float)(uint8_t)sim->world.disco_r / 255.0f;
    float num2 = (float)(uint8_t)sim->world.disco_g / 255.0f;
    float num3 = (float)(uint8_t)sim->world.disco_b / 255.0f;
    float val = fmaxf(fmaxf(num, num2), num3);
    float val2 = fminf(fminf(num, num2), num3);
    float num4 = 0.0f;

    if (val != val2) {
        float num6 = val - val2;

        if (val == num)
            num4 = (num2 - num3) / num6 + (float)(num2 < num3 ? 6 : 0);
        if (val == num2)
            num4 = (num3 - num) / num6 + 2.0f;
        if (val == num3)
            num4 = (num - num2) / num6 + 4.0f;
        num4 /= 6.0f;
    }
    return num4;
}

static int portal_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float cx, float cy)
{
    float vx, vy;
    int32_t ds;
    int rc;

    /* Projectile.cs 27222-27244. */
    if (tr_rng_next_max(&sim->main_rand, 2, 27222u) == 0) {
        int32_t k;

        rot_random(sim, 0.0f, 1.0f, 6.2831854820251465, &vx, &vy, 27223u);
        ds = 6000;
        rc = tr_npc_dust_new(sim, cx - vx * 30.0f, cy - vy * 30.0f, 0, 0, 229, 0.0f, 0.0f, 0, 0,
                             0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        k = tr_rng_next_range(&sim->main_rand, 10, 21, 27226u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * (float)k, cy - vy * (float)k);
        if (rc == TR_TICK_OK) {
            float rx, ry;

            rot(vx, vy, 1.5707963705062866, &rx, &ry);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * 6.0f, ry * 6.0f);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f + nf(sim, 27228u));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        tr_world_dust_custom_set_vec2(sim, ds, cx, cy);
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 27233u) == 0) {
        float rx, ry;

        rot_random(sim, 0.0f, 1.0f, 6.2831854820251465, &vx, &vy, 27234u);
        ds = 6000;
        rc = tr_npc_dust_new(sim, cx - vx * 30.0f, cy - vy * 30.0f, 0, 0, 240, 0.0f, 0.0f, 0, 0,
                             0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - vx * 30.0f, cy - vy * 30.0f);
        rot(vx, vy, -1.5707963705062866, &rx, &ry);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * 3.0f, ry * 3.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f + nf(sim, 27239u));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        tr_world_dust_custom_set_vec2(sim, ds, cx, cy);
    }
    if (proj->ai[0] < 0.0f) {
        static const float k_sc[2] = { 0.8f, 1.65f };

        /* Projectile.cs 27245-27253. customData = this is a no-op for 229. */
        ds = 6000;
        rc = tr_npc_dust_new(sim, cx - 8.0f, cy - 8.0f, 16, 16, 229, proj->velocity.x / 2.0f,
                             proj->velocity.y / 2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     k_sc[tr_rng_next_max(&sim->main_rand, 2, 27251u)]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_123(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag62, flag63;
    float num951 = 1000.0f;
    float cx, cy;
    const tr_tick_player_t *pl;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 123 has no sim");
    if (!tr_projectile_style123_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 123 type=%d Projectile.cs 27207",
                                (int)proj->type);
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_123 owner=%d", (int)proj->owner);
    pl = &sim->players[proj->owner];
    flag62 = proj->type == 641;
    flag63 = proj->type == 643;
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);

    if (flag62) {
        /* Projectile.cs 27212-27254. */
        proj->alpha -= 5;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->direction == 0)
            proj->direction = pl->direction;
        proj->rotation -= (float)proj->direction * (K_PI * 2.0f) / 120.0f;
        proj->scale = 1.0f - (float)proj->alpha / 255.0f;
        {
            /* Lighting.AddLight(Center, (0.3, 0.9, 0.7) * Opacity).
             * Projectile.cs 27222. */
            float op = 1.0f - (float)proj->alpha / 255.0f;
            rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.3f * op, 0.9f * op, 0.7f * op);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = portal_dust(sim, proj, cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag63) {
        /* Projectile.cs 27256-27281. */
        proj->alpha -= 5;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->direction == 0)
            proj->direction = pl->direction;
        if (++proj->frame_counter >= 3) {
            proj->frame_counter = 0;
            if (++proj->frame >= tr_proj_sets_main_proj_frames(proj->type))
                proj->frame = 0;
        }
        if (proj->alpha == 0 && tr_rng_next_max(&sim->main_rand, 15, 27269u) == 0) {
            int32_t ds = 6000;
            float vx, vy, k;

            rc = tr_npc_dust_new(sim, proj->position.x + (float)(proj->width / 2),
                                 proj->position.y, 0, 0, 261, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                                 &ds);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rot_random(sim, 0.0f, 1.0f, 6.2831854820251465, &vx, &vy, 27274u);
            k = 4.0f * nf(sim, 27274u) + 26.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + vx * k, cy + vy * k);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 60.0f)
            proj->local_ai[0] = 0.0f;
    }

    if (proj->ai[0] < 0.0f) {
        /* Projectile.cs 27283-27287. */
        proj->ai[0] += 1.0f;
        if (flag62)
            proj->ai[1] -= (float)proj->direction * (K_PI / 8.0f) / 50.0f;
    }

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 27289-27321. */
        int32_t num953 = -1;
        float num954 = num951;
        int32_t i;

        if (pl->minion_attack_target_npc >= 0 && pl->minion_attack_target_npc < sim->npc_count) {
            const tr_tick_npc_t *t = &sim->npcs[pl->minion_attack_target_npc];

            if (can_be_chased(t)) {
                float tx = t->position.x + (float)(t->width / 2);
                float ty = t->position.y + (float)(t->height / 2);
                float d = (float)sqrt((double)((cx - tx) * (cx - tx) + (cy - ty) * (cy - ty)));

                if (d < num954 && can_hit_line(sim, cx, cy, tx, ty)) {
                    num954 = d;
                    num953 = pl->minion_attack_target_npc;
                }
            }
        }
        if (num953 < 0) {
            for (i = 0; i < 200 && i < sim->npc_count; i++) {
                const tr_tick_npc_t *n = &sim->npcs[i];
                float tx, ty, d;

                if (!can_be_chased(n))
                    continue;
                tx = n->position.x + (float)(n->width / 2);
                ty = n->position.y + (float)(n->height / 2);
                d = (float)sqrt((double)((cx - tx) * (cx - tx) + (cy - ty) * (cy - ty)));
                if (d < num954 && can_hit_line(sim, cx, cy, tx, ty)) {
                    num954 = d;
                    num953 = i;
                }
            }
        }
        if (num953 != -1) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = (float)num953;
            proj->net_update = 1;
            return TR_TICK_OK;
        }
    }

    if (!(proj->ai[0] > 0.0f))
        return TR_TICK_OK;
    {
        int32_t num958 = (int32_t)proj->ai[1];
        const tr_tick_npc_t *t;
        float num959, tx, ty, dx, dy, num960;
        int32_t num961;

        if (num958 < 0 || num958 >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_123 target=%d", (int)num958);
        t = &sim->npcs[num958];
        if (!can_be_chased(t)) {
            proj->ai[0] = 0.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            return TR_TICK_OK;
        }
        proj->ai[0] += 1.0f;
        num959 = flag62 ? 10.0f : flag63 ? 5.0f : 30.0f;
        if (!(proj->ai[0] >= num959))
            return TR_TICK_OK;
        tx = t->position.x + (float)(t->width / 2);
        ty = t->position.y + (float)(t->height / 2);
        dx = tx - cx;
        dy = ty - cy;
        {
            /* Entity.DirectionTo: Vector2.Normalize (multiply by 1 / Length). */
            float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));

            dx *= inv;
            dy *= inv;
        }
        if (dx != dx || dy != dy) {
            dx = 0.0f;
            dy = 1.0f;
        }
        num960 = (float)atan2((double)dy, (double)dx);
        num961 = dx > 0.0f ? 1 : -1;
        if (flag62) {
            /* Projectile.cs 27341-27349. */
            proj->direction = num961;
            proj->ai[0] = -20.0f;
            proj->ai[1] = num960 + (float)num961 * K_PI / 6.0f;
            proj->net_update = 1;
            if (proj->owner == sim->world.my_player) {
                rc = new_child(sim, proj, cx, cy, dx, dy, 642, proj->ai[1],
                               (float)(int32_t)(proj - sim->projectiles));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!flag63)
            return TR_TICK_OK;
        /* Projectile.cs 27351-27381. */
        proj->direction = num961;
        proj->ai[0] = -20.0f;
        proj->net_update = 1;
        if (proj->owner != sim->world.my_player)
            return TR_TICK_OK;
        {
            float rvx = (1.0f - 0.0f) * (float)tr_rng_next_double(&sim->main_rand, 27360u) + 0.0f;
            float rvy = (1.0f - 0.0f) * (float)tr_rng_next_double(&sim->main_rand, 27360u) + 0.0f;
            float v154x = t->position.x + (float)t->width * rvx - cx;
            float v154y = t->position.y + (float)t->height * rvy - cy;
            int32_t num962;

            for (num962 = 0; num962 < 3; num962++) {
                float ox = cx + v154x + t->velocity.x * 30.0f;
                float oy = cy + v154y + t->velocity.y * 30.0f;
                float d = (float)sqrt((double)((cx - ox) * (cx - ox) + (cy - oy) * (cy - oy)));
                /* Utils.GetLerpValue(800, 200, d), clamped: false. */
                float lt = (d - 800.0f) / (200.0f - 800.0f);
                float num963 = 0.1f + (0.75f - 0.1f) * lt;
                float x8;

                if (num962 > 0) {
                    float rx, ry, k;

                    rot_random(sim, v154x, v154y, 0.7853981852531433, &rx, &ry, 27367u);
                    k = nf(sim, 27367u) * num963 + 0.5f;
                    ox = cx + rx * k;
                    oy = cy + ry * k;
                }
                x8 = disco_hue(sim);
                rc = new_child(sim, proj, ox, oy, 0.0f, 0.0f, 644, x8,
                               (float)(int32_t)(proj - sim->projectiles));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_123_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 51788-51803: the owner's portal lasers / crystal
     * blasts die with the sentry. */
    int32_t child = proj->type == 641 ? 642 : 644;
    int32_t i;
    int rc;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        tr_tick_projectile_t *q = &sim->projectiles[i];

        if (q->active && q->owner == proj->owner && q->type == child) {
            rc = tr_projectile_kill(sim, q);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
