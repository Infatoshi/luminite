/* Exact ports of Projectile.AI_142_MonkStaffT2And3 for Ghastly Glaive 699 and
 * Sky Dragon's Fury 708, and AI_143_MonkStaffT2Ghast for its ghast 700.
 * Oracle: Projectile.cs 28660-28666 dispatch, AI_142 50108-50259, AI_143
 * 50261-50309, SummonMonkGhast 12018-12044. Lighting and sound are
 * presentation.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

#define PI_F 3.14159274f

int tr_projectile_style142_supported_type(int32_t type)
{
    return type == 699 || type == 700 || type == 708;
}

static float nf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void rot(float x, float y, double r, float *ox, float *oy)
{
    /* Utils.RotatedBy around the origin. Utils.cs 966-974. */
    float c = (float)cos(r), s = (float)sin(r);

    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static void safe_norm(float x, float y, float dx, float dy, float *ox, float *oy)
{
    /* Vector2.SafeNormalize(default). Utils.cs 1024. */
    if ((x == 0.0f && y == 0.0f) || isnan(x) || isnan(y)) {
        *ox = dx;
        *oy = dy;
        return;
    }
    {
        float inv = 1.0f / (float)sqrt((double)(x * x + y * y));

        *ox = x * inv;
        *oy = y * inv;
    }
}

static void norm(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 712. */
    float inv = 1.0f / (float)sqrt((double)(x * x + y * y));

    *ox = x * inv;
    *oy = y * inv;
}

static int monk_dust_pair(tr_tick_sim_t *sim, float cx, float cy, int from_origin, float ox,
                          float oy, float v4x, float v4y, float phase, float rad)
{
    /* NewDustDirect(Center, 14, 14, 228, 0, 0, 110); velocity =
     * origin.DirectionTo(dust.position) * 2 (AI_142) or v4 * 2 (AI_143);
     * position = Center + v4.RotatedBy(phase * 2pi * 2 + i / 2 * 2pi) * rad;
     * scale = 1 + 0.6 NextFloat; velocity += v4 * 3; noGravity.
     * Projectile.cs 50134-50142 and 50298-50306. */
    float num6 = 2.0f;
    int32_t i;

    for (i = 0; (float)i < num6; i++) {
        int32_t ds = 6000;
        float dpx = 0.0f, dpy = 0.0f, vx = v4x * 2.0f, vy = v4y * 2.0f, rx, ry;
        int rc = tr_npc_dust_new(sim, cx, cy, 14, 14, 228, 0.0f, 0.0f, 110, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
        if (rc != TR_TICK_OK)
            return rc;
        if (from_origin) {
            norm(dpx - ox, dpy - oy, &vx, &vy);
            vx *= 2.0f;
            vy *= 2.0f;
        }
        rot(v4x, v4y, (double)(phase * (PI_F * 2.0f) * 2.0f + (float)i / num6 * (PI_F * 2.0f)),
            &rx, &ry);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx * rad, cy + ry * rad);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f + 0.6f * nf(sim, 50140u));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, v4x * 3.0f, v4y * 3.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int ai_142(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl = &sim->players[proj->owner];
    tr_tick_vec2_t vector;
    int rc = tr_projectile_held_point(sim, pl, &vector);

    if (rc != TR_TICK_OK)
        return rc;
    proj->direction = pl->direction;
    pl->held_proj = proj->who_am_i;
    proj->position.x = vector.x - (float)(proj->width / 2);
    proj->position.y = vector.y - (float)(proj->height / 2);
    if (pl->dead)
        return tr_projectile_kill(sim, proj);
    if (!pl->frozen) {
        float num, num2, num3, num4, num5 = 22.0f, spx, spy, rx, ry, ax, ay, tx, ty, v3x, v3y,
                                     v4x, v4y, cx, cy;

        /* Lighting.AddLight(player.Center, 0.75, 0.9, 1.15). Projectile.cs 50169. */
        rc = tr_light_add_center(sim, pl->position.x, pl->position.y, pl->width, pl->height, 0.75f, 0.9f, 1.15f);
        if (rc != TR_TICK_OK)
            return rc;
        proj->direction = pl->direction;
        proj->sprite_direction = proj->direction;
        proj->alpha -= 127;
        if (proj->alpha < 0)
            proj->alpha = 0;
        if (proj->type == 699 && proj->local_ai[0] > 0.0f)
            proj->local_ai[0] -= 1.0f;
        num = (float)pl->item_animation / (float)pl->item_animation_max;
        num2 = 1.0f - num;
        num3 = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        num4 = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                    + proj->velocity.y * proj->velocity.y));
        rot(1.0f, 0.0f, (double)(PI_F + num2 * (PI_F * 2.0f)), &spx, &spy);
        spx *= num4;
        spy *= proj->ai[0];
        rot(spx, spy, (double)num3, &rx, &ry);
        rot(num4 + num5, 0.0f, (double)num3, &ax, &ay);
        proj->position.x += rx + ax;
        proj->position.y += ry + ay;
        rot(num4 + num5 + 40.0f, 0.0f, (double)num3, &ax, &ay);
        tx = vector.x + rx + ax;
        ty = vector.y + ry + ay;
        proj->rotation = (float)atan2((double)(ty - vector.y), (double)(tx - vector.x))
            + PI_F / 4.0f * (float)pl->direction;
        if (proj->sprite_direction == -1)
            proj->rotation += PI_F;
        norm(tx - vector.x, ty - vector.y, &v3x, &v3y);
        safe_norm(proj->velocity.x, proj->velocity.y, 0.0f, 1.0f, &v4x, &v4y);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        if (proj->type == 708) {
            /* Projectile.cs 50168-50240. The discarded SafeNormalize calls
             * at 50184-50186 have no side effects. */
            int k;

            if ((pl->item_animation == 2 || pl->item_animation == 6
                 || pl->item_animation == 10)
                && proj->owner == sim->world.my_player) {
                /* Main.rand.NextVector2Square(-0.2, 0.2) at 50189 draws
                 * twice even though the switch overwrites vector7. */
                float sqx = 0.4f * nf(sim, 50189u) - 0.2f;
                float sqy = 0.4f * nf(sim, 50189u) - 0.2f;
                float v7x = v4x + sqx, v7y = v4y + sqy;
                int32_t slot = 1000;

                v7x *= 12.0f;
                v7y *= 12.0f;
                switch (pl->item_animation) {
                case 2:
                    rot(v4x, v4y, 0.3839724659919739, &v7x, &v7y);
                    break;
                case 6:
                    rot(v4x, v4y, -0.3839724659919739, &v7x, &v7y);
                    break;
                default:
                    v7x = v4x;
                    v7y = v4y;
                    break;
                }
                {
                    float num10plus = 10.0f + (float)tr_rng_next_max(&sim->main_rand, 4, 50199u);

                    v7x *= num10plus;
                    v7y *= num10plus;
                }
                rc = tr_projectile_new(sim, cx, cy, v7x, v7y, 709, proj->damage, 0.0f,
                                       proj->owner, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                    /* EntitySource_Parent(this): ApplyStatsFromSource
                     * (Projectile.TML.cs 143-159). */
                    tr_tick_projectile_t *c = &sim->projectiles[slot];
                    size_t pk = (size_t)(proj - sim->projectiles);

                    c->banner_id_to_respond_to = proj->banner_id_to_respond_to;
                    c->original_damage = c->damage;
                    c->crit += proj->crit;
                    c->armor_penetration += proj->armor_penetration;
                    sim->proj_original_crit[slot] += sim->proj_original_crit[pk];
                    sim->proj_original_armor_pen[slot] += sim->proj_original_armor_pen[pk];
                }
            }
            for (k = 0; k < 3; k += 2) {
                float num12 = 1.0f, num13 = 1.0f, mult;
                int32_t ds = 6000;

                switch (k) {
                case 1:
                    num13 = -1.0f;
                    break;
                case 2:
                    num13 = 1.25f;
                    num12 = 0.5f;
                    break;
                default:
                    break;
                }
                if (tr_rng_next_max(&sim->main_rand, 6, 50216u) == 0)
                    continue;
                num13 *= 1.2f;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                     proj->width, proj->height, 226, 0.0f, 0.0f,
                                     100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                mult = 4.0f + 4.0f * nf(sim, 50218u);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          v4x * mult * num13 * num12,
                                          v4y * mult * num13 * num12);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.75f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.8f);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 3, 50224u) == 0) {
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 0);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        }
        rc = monk_dust_pair(sim, cx, cy, 1, vector.x, vector.y, v4x, v4y, num2, 10.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 50147u) == 0) {
            int32_t ds = 6000;
            float dpx = 0.0f, dpy = 0.0f, nx, ny;

            rc = tr_npc_dust_new(sim, cx, cy, 20, 20, 228, 0.0f, 0.0f, 110, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
            if (rc != TR_TICK_OK)
                return rc;
            norm(dpx - vector.x, dpy - vector.y, &nx, &ny);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * 2.0f, ny * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + v3x * -110.0f,
                                          cy + v3y * -110.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.45f + 0.4f * nf(sim, 50151u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f + 0.4f * nf(sim, 50152u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (pl->who_am_i == sim->world.my_player && pl->item_animation <= 2) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        pl->reuse_delay = 2;
    }
    return TR_TICK_OK;
}

static int ai_143(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    union {
        uint32_t u;
        float f;
    } conv;
    int rc;

    /* PlayTrackedSound / GetActiveSound are Invalid / null under dedServ. */
    conv.u = 65535u;
    proj->local_ai[1] = conv.f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 50.0f) {
        proj->alpha += 25;
        if (proj->alpha > 255)
            proj->alpha = 255;
    } else {
        proj->alpha -= 25;
        if (proj->alpha < 100)
            proj->alpha = 100;
    }
    proj->velocity.x *= 0.98f;
    proj->velocity.y *= 0.98f;
    if (++proj->frame_counter >= 5) {
        proj->frame_counter = 0;
        if (++proj->frame >= 4)
            proj->frame = 0;
    }
    if (proj->ai[0] >= 60.0f) {
        /* Kill() does not return. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->direction = proj->velocity.x > 0.0f ? 1 : -1;
    proj->sprite_direction = proj->direction;
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    if (proj->sprite_direction == -1)
        proj->rotation += PI_F;
    if (proj->ai[0] >= 10.0f && proj->ai[0] < 34.0f) {
        float vx, vy, cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        safe_norm(proj->velocity.x, proj->velocity.y, 0.0f, 1.0f, &vx, &vy);
        return monk_dust_pair(sim, cx, cy, 0, 0.0f, 0.0f, vx, vy, proj->ai[0] / 60.0f, 7.0f);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_142(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_142 has no sim");
    if (proj->type == 699 || proj->type == 708)
        return ai_142(sim, proj);
    if (proj->type == 700)
        return ai_143(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_142/143 type=%d Projectile.cs 50108",
                            (int)proj->type);
}

int tr_projectile_summon_monk_ghast(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.SummonMonkGhast. Projectile.cs 12018-12044. */
    int32_t list[200], count = 0, i, n = sim->npc_count < 200 ? sim->npc_count : 200, num, ps;
    float pcx = proj->position.x + (float)(proj->width / 2);
    float pcy = proj->position.y + (float)(proj->height / 2);
    float cx = pcx, cy = pcy, zx = 0.0f, zy = 0.0f, vx, vy, v2x, v2y, nx, ny;
    size_t pk = (size_t)(proj - sim->projectiles);
    int rc;

    if (proj->local_ai[0] > 0.0f)
        return TR_TICK_OK;
    proj->local_ai[0] = 1000.0f;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *o = &sim->npcs[i];
        float ox, oy;

        /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
        if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage && !o->friendly
              && !o->immortal))
            continue;
        ox = o->position.x + (float)(o->width / 2);
        oy = o->position.y + (float)(o->height / 2);
        if ((float)sqrt((double)((pcx - ox) * (pcx - ox) + (pcy - oy) * (pcy - oy))) < 800.0f)
            list[count++] = i;
    }
    if (count > 0) {
        const tr_tick_npc_t *o = &sim->npcs[list[tr_rng_next_max(&sim->main_rand, count, 12034u)]];

        cx = o->position.x + (float)(o->width / 2);
        cy = o->position.y + (float)(o->height / 2);
        zx = o->velocity.x;
        zy = o->velocity.y;
    }
    num = tr_rng_next_max(&sim->main_rand, 2, 12039u) * 2 - 1;
    vx = (float)num * (4.0f + (float)tr_rng_next_max(&sim->main_rand, 3, 12040u));
    vy = 0.0f;
    v2x = cx + (float)(-num * 120);
    v2y = cy + 0.0f;
    safe_norm(cx + zx * 15.0f - v2x, cy + zy * 15.0f - v2y, 0.0f, 0.0f, &nx, &ny);
    vx += nx * 2.0f;
    vy += ny * 2.0f;
    ps = 1000;
    rc = tr_projectile_new(sim, v2x, v2y, vx, vy, 700, proj->damage, 0.0f, proj->owner, 0.0f,
                           0.0f, 0.0f, &ps);
    if (rc != TR_TICK_OK)
        return rc;
    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
        /* Parent CritChance / ArmorPenetration stack. Projectile.TML.cs 143-159. */
        sim->projectiles[ps].crit += proj->crit;
        sim->projectiles[ps].armor_penetration += proj->armor_penetration;
        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
    }
    return TR_TICK_OK;
}
