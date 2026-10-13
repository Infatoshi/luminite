/* NPC combat lifecycle, hit side. GOAL.md N5.
 * Oracle: Projectile.Damage Projectile.cs 10185-11720 (NPC loop),
 * NPC.StrikeNPC NPC.cs 65709-65945, VanillaHitEffect NPC.cs 66064+,
 * CombatText.NewText CombatText.cs 42-78, Main.DamageVar Main.cs 57325-57341,
 * HitModifiers.ToHitInfo NPC.TML.Hit.cs 202-251.
 * Death / checkDead when life <= 0 is npc-death-loot; fail-closed here.
 */

#include "terraria/rotate.h"
#include "terraria/world/tile_frame.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/numeric.h"
#include "terraria/player/melee_hit.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/gore_sizes.h"
#include "terraria/light.h"
#include "terraria/tile_collision.h"
#include "terraria/tile_query.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/projectile_defaults.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int proj_is_rapier(int32_t type)
{
    /* Projectile.cs 12460. tape-e3 copper shortsword 938. */
    return type == 802 || type == 842
        || (type >= 938 && type <= 945);
}

static void combat_init_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, sim->ck ? &sim->ck->world : NULL);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit_with_melee_weapon(tr_tick_sim_t *sim,
                                     const tr_tick_projectile_t *proj,
                                     const tr_tick_npc_t *npc)
{
    /* Projectile.CanHitWithMeleeWeapon Projectile.cs 10146. */
    tr_tick_player_t *p;
    tr_collision_query_t cq;
    float pcx, pcy, ncx, ncy, ox, oy, dx, dy, dist;
    int32_t owner;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    p = &sim->players[owner];
    pcx = p->position.x + (float)(p->width / 2);
    pcy = p->position.y + (float)(p->height / 2);
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    dx = pcx - ncx;
    dy = pcy - ncy;
    dist = (float)sqrt((double)(dx * dx + dy * dy));
    if (dist > proj->owner_hit_check_distance)
        return 0;
    combat_init_cq(sim, &cq);
    if (tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width,
                             p->height, npc->position.x, npc->position.y,
                             npc->width, npc->height))
        return 1;
    ox = pcx + (float)(p->direction * p->width / 2);
    oy = pcy + p->grav_dir * (float)(-p->height) / 3.0f;
    if (tr_collision_can_hit_line(&cq, ox, oy, 0, 0,
                                  ncx, ncy + (float)(-npc->height / 3), 0, 0))
        return 1;
    if (tr_collision_can_hit_line(&cq, ox, oy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    return tr_collision_can_hit_line(&cq, ox, pcy, 0, 0,
                                     ncx, ncy + (float)(npc->height / 3), 0, 0);
}

static void rotate_by(float x, float y, float radians, float *ox, float *oy)
{
    /* Utils.RotatedBy center default. Utils.cs 966-974. */
    float c = (float)cos((double)radians);
    float sn = (float)sin((double)radians);

    *ox = 0.0f + (x * c - y * sn);
    *oy = 0.0f + (x * sn + y * c);
}

static int aabb_v_line_width(float ox, float oy, float ow, float oh,
                             float lsx, float lsy, float lex, float ley,
                             float line_width)
{
    /* Collision.CheckAABBvLineCollision width overload. Collision.cs 224-310. */
    float num = line_width * 0.5f;
    float px = lsx;
    float py = lsy;
    float dw = lex - lsx;
    float dh = ley - lsy;
    float ax[4];
    float ay[4];
    float vx;
    float vy;
    float num2;
    float num3;
    float cp;
    int result;
    int i;

    if (dw > 0.0f) {
        dw += line_width;
        px -= num;
    } else {
        px += dw - num;
        dw = 0.0f - dw + line_width;
    }
    if (dh > 0.0f) {
        dh += line_width;
        py -= num;
    } else {
        py += dh - num;
        dh = 0.0f - dh + line_width;
    }
    /* CheckAABBvAABBCollision. Collision.cs 153-159. */
    if (!(ox < px + dw && oy < py + dh && ox + ow > px && oy + oh > py))
        return 0;
    vx = ox - lsx;
    vy = oy - lsy;
    num2 = sqrtf((lex - lsx) * (lex - lsx) + (ley - lsy) * (ley - lsy));
    num3 = (float)atan2((double)(ley - lsy), (double)(lex - lsx));
    rotate_by(vx, vy, 0.0f - num3, &ax[0], &ay[0]);
    rotate_by(vx + ow, vy, 0.0f - num3, &ax[1], &ay[1]);
    rotate_by(vx + ow, vy + oh, 0.0f - num3, &ax[2], &ay[2]);
    rotate_by(vx, vy + oh, 0.0f - num3, &ax[3], &ay[3]);
    cp = num2;
    result = 0;
    for (i = 0; i < 4; i++) {
        if (fabsf(ay[i]) < num && ax[i] < cp && ax[i] >= 0.0f) {
            cp = ax[i];
            result = 1;
        }
    }
    for (i = 0; i < 4; i++) {
        int j = (i + 1) % 4;
        float e1x = num2;
        float e2x = ax[j] - ax[i];
        float e2y = ay[j] - ay[i];
        float d;
        float t;
        float u;

        /* Edges (0,num)-(num2,num) and (0,-num)-(num2,-num). */
        d = e1x * e2y;
        if (d != 0.0f) {
            float wx = ax[i];
            float wy = ay[i] - num;

            t = (wx * e2y - wy * e2x) / d;
            if (t >= 0.0f && t <= 1.0f) {
                u = (wx * 0.0f - wy * e1x) / d;
                if (u >= 0.0f && u <= 1.0f) {
                    result = 1;
                    if (t * e1x < cp)
                        cp = t * e1x;
                }
            }
            wy = ay[i] - (0.0f - num);
            t = (wx * e2y - wy * e2x) / d;
            if (t >= 0.0f && t <= 1.0f) {
                u = (wx * 0.0f - wy * e1x) / d;
                if (u >= 0.0f && u <= 1.0f) {
                    result = 1;
                    if (t * e1x < cp)
                        cp = t * e1x;
                }
            }
        }
    }
    (void)cp;
    return result;
}

static int particle_dust_pair(tr_tick_sim_t *sim, float px, float py, int32_t dtype,
                              float vx, float vy, float scale1, float scale2)
{
    /* ParticleOrchestrator spawner dust pair: NewDustPerfect(pos, type,
     * v.RotatedBy(NextFloatDirection * 2pi * 0.025f) * NextFloat()), then the
     * negated twin. Utils.RotatedBy Utils.cs 966-976, NewDustPerfect Dust.cs 98. */
    float pi2 = (float)3.14159265358979323846 * 2.0f;
    int k;

    for (k = 0; k < 2; k++) {
        float ang = ((float)tr_rng_next_double(&sim->main_rand, 621u) * 2.0f - 1.0f) * pi2 * 0.025f;
        float c = (float)cos((double)ang), sn = (float)sin((double)ang);
        float rx = 0.0f + (vx * c - vy * sn), ry = 0.0f + (vx * sn + vy * c);
        float f = (float)tr_rng_next_double(&sim->main_rand, 621u);
        int32_t ds = 6000;
        int rc;

        if (k == 1) {
            rx = -rx;
            ry = -ry;
        }
        rc = tr_npc_dust_new(sim, px, py, 0, 0, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * f, ry * f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", k == 0 ? scale1 : scale2);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int swing_particles(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, float px,
                           float py)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* Projectile.cs 10773-10790 -> ParticleOrchestrator spawners. NightsEdge
     * (972) has no RNG or dust. GameContent/Drawing/ParticleOrchestrator.cs. */
    float hp = (float)3.14159265358979323846 / 2.0f;
    float n;
    int rc;

    switch (proj->type) {
    case 973: {
        /* Spawn_TrueNightsEdge. ParticleOrchestrator.cs Spawn_TrueNightsEdge:
         * num4 = 0, 2; two dust pairs (type 75) each. */
        float q = (float)3.14159265358979323846 / 4.0f;
        int ii;

        for (n = 0.0f; n < 3.0f; n += 2.0f) {
            float a = q + q * n + 0.0f;

            for (ii = 0; ii < 2; ii++) {
                rc = particle_dust_pair(sim, px, py, 75, (float)cos((double)a) * 4.0f,
                                        (float)sin((double)a) * 4.0f, 1.4f, 1.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    case 985:
    case 984: {
        /* Spawn_TerraBlade 490-569. */
        float num2 = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + hp;

        for (n = 0.0f; n < 4.0f; n += 1.0f) {
            float a = hp * n + num2;
            float vx = (float)cos((double)a) * 4.0f, vy = (float)sin((double)a) * 4.0f;

            rc = particle_dust_pair(sim, px, py, 107, vx, vy, 0.8f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    case 982:
        /* Spawn_Excalibur 571-640. */
        for (n = 0.0f; n < 4.0f; n += 1.0f) {
            float a = hp * n + 0.0f;

            rc = particle_dust_pair(sim, px, py, 169, (float)cos((double)a) * 4.0f,
                                    (float)sin((double)a) * 4.0f, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    case 983: {
        /* Spawn_TrueExcalibur 690-797. */
        float q = (float)3.14159265358979323846 / 4.0f;

        for (n = 0.0f; n < 2.0f; n += 1.0f) {
            float a = hp * n + q;

            if (tr_rng_next_max(&sim->main_rand, 2, 728u) != 0) {
                rc = particle_dust_pair(sim, px, py, 242, (float)cos((double)a) * 4.0f,
                                        (float)sin((double)a) * 4.0f, 1.4f, 1.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (n = 0.0f; n < 4.0f; n += 1.0f) {
            float a = hp * n + 0.0f;

            if (tr_rng_next_max(&sim->main_rand, 2, 787u) != 0) {
                rc = particle_dust_pair(sim, px, py, 169, (float)cos((double)a) * 4.0f,
                                        (float)sin((double)a) * 4.0f, 1.4f, 1.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    default:
        return TR_TICK_OK;
    }
}

static int does_fit_in_cone(float px, float py, float cx, float cy, float cone_length,
                            float cone_rotation, float maximum_angle)
{
    /* Utils.DoesFitInCone. Utils.cs 953-961; RotatedBy 966-976. */
    float sx = px - cx;
    float sy = py - cy;
    float c = (float)cos((double)(0.0f - cone_rotation));
    float sn = (float)sin((double)(0.0f - cone_rotation));
    float rx = 0.0f + (sx * c - sy * sn);
    float ry = 0.0f + (sx * sn + sy * c);
    float num = (float)atan2((double)ry, (double)rx);

    if (num < 0.0f - maximum_angle || num > maximum_angle)
        return 0;
    return (float)sqrt((double)(sx * sx + sy * sy)) < cone_length;
}

static int intersects_cone_slow(int32_t rx, int32_t ry, int32_t rw, int32_t rh, float cx,
                                float cy, float cone_length, float cone_rotation,
                                float maximum_angle)
{
    /* Utils.IntersectsConeSlowMoreAccurate. Utils.cs 932-951;
     * ClosestPointInRect 901-916. */
    float px = cx + (float)cos((double)cone_rotation) * cone_length;
    float py = cy + (float)sin((double)cone_rotation) * cone_length;
    float l = (float)rx, t = (float)ry, r = (float)(rx + rw), b = (float)(ry + rh);

    if (px < l)
        px = l;
    if (px > r)
        px = r;
    if (py < t)
        py = t;
    if (py > b)
        py = b;
    return does_fit_in_cone(px, py, cx, cy, cone_length, cone_rotation, maximum_angle)
        || does_fit_in_cone(l, t, cx, cy, cone_length, cone_rotation, maximum_angle)
        || does_fit_in_cone(r, t, cx, cy, cone_length, cone_rotation, maximum_angle)
        || does_fit_in_cone(l, b, cx, cy, cone_length, cone_rotation, maximum_angle)
        || does_fit_in_cone(r, b, cx, cy, cone_length, cone_rotation, maximum_angle);
}

static int colliding_style190(const tr_tick_projectile_t *proj, int32_t nx, int32_t ny,
                              int32_t nw, int32_t nh)
{
    /* Projectile.Colliding aiStyle 190 swing cones. Projectile.cs 12189-12204. */
    float pi = (float)3.14159265358979323846;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    float cone_length2 = 94.0f * proj->scale;
    float num3 = pi * 2.0f / 25.0f * proj->ai[0];
    float maximum_angle2 = pi / 4.0f;
    float num4 = proj->rotation + num3;
    float from = proj->ai[1] * 0.3f, to = proj->ai[1] * 0.5f, v = proj->local_ai[0], lt, num5;

    if (intersects_cone_slow(nx, ny, nw, nh, cx, cy, cone_length2, num4, maximum_angle2))
        return 1;
    /* Utils.Remap(localAI[0], ai[1]*0.3, ai[1]*0.5, 1, 0): GetLerpValue
     * clamped (Utils.cs 198-218), then MathHelper.Lerp(1, 0, t). */
    if (from < to)
        lt = v < from ? 0.0f : v > to ? 1.0f : (v - from) / (to - from);
    else
        lt = v < to ? 1.0f : v > from ? 0.0f : (v - from) / (to - from);
    num5 = 1.0f + (0.0f - 1.0f) * lt;
    if (num5 > 0.0f) {
        float cone_rotation2 = num4 - pi / 4.0f * proj->ai[0] * num5;

        if (intersects_cone_slow(nx, ny, nw, nh, cx, cy, cone_length2, cone_rotation2,
                                 maximum_angle2))
            return 1;
    }
    return 0;
}

static int colliding_rapier(const tr_tick_projectile_t *proj,
                            const tr_tick_npc_t *npc, int32_t nx, int32_t ny)
{
    /* Projectile.Colliding shortswords Projectile.cs 12460-12466:
     * CheckAABBvLineCollision(Center, Center + velocity * 6, 10 * scale)
     * against npc.getRect() (int position), Projectile.cs 10382. */
    float cx;
    float cy;

    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    return aabb_v_line_width((float)nx, (float)ny,
                             (float)npc->width, (float)npc->height, cx, cy,
                             cx + proj->velocity.x * 6.0f,
                             cy + proj->velocity.y * 6.0f,
                             10.0f * proj->scale);
}

static int npc_type_ok(int32_t type)
{
    return type >= 0 && type < TR_NPC_SETS_COUNT;
}

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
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

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897. Body lives in loot.c. */
    return tr_item_npc_to_banner(id);
}

enum {
    TR_DUST_DUMMY = 6000,
    TR_DUST_NEW_SITE = 161u
};

static void combat_stack_parent(tr_tick_sim_t *sim, int32_t ps, size_t pk)
{
    /* NewProjectile from GetSource_FromThis(projectile): parent CritChance
     * and ArmorPenetration stack. Projectile.TML.cs 143-159. */
    if (ps < 0 || ps >= TR_TICK_SIM_PROJECTILE_CAP || pk >= TR_TICK_SIM_PROJECTILE_CAP)
        return;
    sim->projectiles[ps].crit += sim->projectiles[pk].crit;
    sim->projectiles[ps].armor_penetration += sim->projectiles[pk].armor_penetration;
    sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
    sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
}

static int combat_counterweight(tr_tick_sim_t *sim, int32_t who, float hx, float hy,
                                int32_t dmg, float kb)
{
    /* Player.Counterweight. Player.cs 10090-10129. */
    tr_tick_player_t *p = &sim->players[who];
    int32_t i, num = -1, num2 = 0, num3 = 0, slot;
    float vx, vy, len;

    if (!p->yoyo_glove && p->counter_weight <= 0)
        return TR_TICK_OK;
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];

        if (q->active && q->owner == who) {
            if (q->counterweight)
                num3++;
            else if (q->ai_style == 99) {
                num2++;
                num = i;
            }
        }
    }
    vx = hx - (p->position.x + (float)(p->width / 2));
    vy = hy - (p->position.y + (float)(p->height / 2));
    len = (float)sqrt((double)(vx * vx + vy * vy));
    vx = vx * (1.0f / len) * 16.0f;
    vy = vy * (1.0f / len) * 16.0f;
    if (p->yoyo_glove && num2 < 2) {
        if (num >= 0) {
            const tr_tick_projectile_t *q = &sim->projectiles[num];
            int rc = tr_projectile_new(sim, p->position.x + (float)(p->width / 2),
                                       p->position.y + (float)(p->height / 2), vx, vy, q->type,
                                       q->damage, q->knock_back, who, 1.0f, 0.0f, 0.0f, &slot);

            if (rc == TR_TICK_OK)
                combat_stack_parent(sim, slot, (size_t)num);
            return rc;
        }
    } else if (num3 < num2) {
        int rc = tr_projectile_new(sim, p->position.x + (float)(p->width / 2),
                                   p->position.y + (float)(p->height / 2), vx, vy,
                                   p->counter_weight, (int32_t)((double)dmg * 0.8),
                                   (kb + 6.0f) / 2.0f, who, num3 > 0 ? 1.0f : 0.0f, 0.0f, 0.0f,
                                   &slot);

        if (rc == TR_TICK_OK)
            combat_stack_parent(sim, slot, (size_t)num);
        return rc;
    }
    return TR_TICK_OK;
}

/* Projectile.Damage's vanillaCanDamage gate (Projectile.cs 10188-10195):
 * vanilla minions, pets and state-gated projectiles deal no contact damage
 * unless their condition holds. With no mods loaded ProjectileLoader
 * .CanDamage and .MinionContactDamage return null, so Main.projPet types
 * never re-enable damage (ProjectileLoader.cs). Returns 1 when Damage
 * returns before any hit. */
static int vanilla_cannot_damage(const tr_tick_projectile_t *proj)
{
    const int32_t type = proj->type;

    if (type == 18 || type == 72 || type == 86 || type == 87
        || proj->ai_style == 31 || proj->ai_style == 32 || type == 226
        || type == 378 || type == 613 || type == 650 || type == 882
        || type == 888 || type == 895 || type == 896
        || (type == 434 && proj->local_ai[0] != 0.0f)
        || type == 439 || type == 444
        || (type == 451 && ((int32_t)(proj->ai[0] - 1.0f) / proj->penetrate == 0
                            || proj->ai[1] < 5.0f)
            && proj->ai[0] != 0.0f)
        || type == 500 || type == 653 || type == 1018 || type == 460
        || type == 633 || type == 600 || type == 601 || type == 602
        || type == 535 || (type == 631 && proj->local_ai[1] == 0.0f)
        || (type == 537 && proj->local_ai[0] <= 30.0f) || type == 651
        || (type == 188 && proj->local_ai[0] < 5.0f)
        || (proj->ai_style == 137 && proj->ai[0] != 0.0f)
        || proj->ai_style == 138
        || (type == 261 && sqrtf(proj->velocity.x * proj->velocity.x
                                 + proj->velocity.y * proj->velocity.y) < 1.5f)
        || (type == 818 && proj->ai[0] < 1.0f) || type == 831 || type == 970
        || (type == 833 && proj->ai[0] == 4.0f) || (type == 834 && proj->ai[0] == 4.0f)
        || (type == 835 && proj->ai[0] == 4.0f)
        || (type == 281 && proj->ai[0] == -3.0f)
        || ((type == 598 || type == 636 || type == 614 || type == 971 || type == 975)
            && proj->ai[0] == 1.0f)
        || (type == 923 && proj->local_ai[0] <= 60.0f)
        || (type == 919 && proj->local_ai[0] <= 60.0f)
        || (proj->ai_style == 15 && proj->ai[0] == 0.0f && proj->local_ai[1] <= 12.0f)
        || type == 861
        || (type >= 511 && type <= 513 && proj->ai[1] >= 1.0f)
        || type == 1007
        || (proj->ai_style == 93 && proj->ai[0] != 0.0f && proj->ai[0] != 2.0f)
        || (proj->ai_style == 10 && proj->local_ai[1] == -1.0f)
        || (type == 85 && proj->local_ai[0] >= 54.0f)
        || (tr_proj_sets_main_proj_pet(type) && type != 266 && type != 407
            && type != 317 && (type != 388 || proj->ai[0] != 2.0f)
            && (type < 390 || type > 392) && (type < 393 || type > 395)
            && (type != 533 || !(proj->ai[0] >= 6.0f) || !(proj->ai[0] <= 8.0f))
            && (type < 625 || type > 628)
            && (type != 755 || proj->ai[0] == 0.0f)
            && (type != 946 || proj->ai[0] == 0.0f) && type != 758 && type != 951
            && type != 963
            && (type != 759
                || proj->frame == tr_proj_sets_main_proj_frames(type) - 1)
            && type != 833 && type != 834 && type != 835 && type != 864
            && (type != 623 || proj->ai[0] != 2.0f)))
        return 1;
    return 0;
}

static int combat_supported_proj(int32_t type)
{
    /* tape-e3 copper shortsword stab 938 (aiStyle 161). Residue fixtures
     * fire wooden/flaming arrows and shuriken. Hit-residues add Flamelash
     * 101, Spiky Ball 195, Magical Harp 434, monk 688-690. */
    if (tr_projectile_style161_supported_type(type))
        return 1;
    /* Player.DashMovement solar explosion. Player.cs 17886 / type 608. */
    if (type == 608)
        return 1;
    /* Mechanic wrench 582: Damage arms 10833, 11416. Golfer's ball 721:
     * no Damage arm (critters lane). Golf balls 739-752 (IsAGolfBall):
     * no Damage or StatusNPC arm either (Projectile.cs 9427-12400).
     * Nebula Blaze 635: only the 634/635 immunity arm (11395-11397). */
    if (type == 582 || type == 721 || (type >= 739 && type <= 752) || type == 635)
        return 1;
    /* Tavernkeep ale 669, Zoologist 880: no Damage arm (Projectile.cs
     * 9427-12400; critters lane). */
    if (type == 669 || type == 880 || type == 929) /* 929: no Damage arm either */
        return 1;
    /* AI_016 explosives: the contact arm is the shared aiStyle 16 one
     * (Projectile.cs 10852-10859); no explosive type has a StatusNPC or
     * Damage arm of its own (9427-12400). */
    if (tr_projectile_style16_supported_type(type))
        return 1;
    /* Gem staff bolts and the Crystal Serpent family (AI_029): no arm. */
    if (tr_projectile_style29_supported_type(type))
        return 1;
    /* AI_001 88, 248, 302, 389, 484, 592 (no arm) and Stake 323 (x10 vs
     * vampires, 0.9 cut). */
    if (type == 88 || type == 248 || type == 302 || type == 323 || type == 389 || type == 484
        || type == 592)
        return 1;
    /* aiStyle 1 gap probes: 532/709/937 have no behavioral Damage arm (the
     * 532 case at 10534 only bumps the dead num4); 638-640's post-hit arm
     * (11522-11526) is ported in apply_hit. */
    if (type == 532 || type == 638 || type == 639 || type == 640 || type == 709
        || type == 937)
        return 1;
    /* Empress star 728: the per-hit SummonSuperStarSlash arm (11573-11574)
     * is ported in apply_hit; Super Star Cannon beam 729: no Damage arm
     * (Projectile.cs 9427-12400). */
    if (type == 728 || type == 729
        /* Lantern 918 (AI_178) and Flame sac 995 (AI_192): no Damage arm. */
        || type == 918 || type == 995
        /* Nail 514: immune[owner] = 1 (11369-11371, apply_hit). First
         * Fractal 857: array[i] = 10, immune 0 (11544-11546, apply_hit).
         * Pellet-storm core 871: no Damage post-hit arm (9427-12400); its
         * bullet-storm Colliding arm (12329-12341) fails closed in
         * projectile_shell.c. Reaping scythe 916: only arm is
         * EmitBlackLightningParticles (11341-11342), a netMode-2 no-op
         * (NetManager.cs 93-102 skips SendToServerAndSelf; SpawnParticlesDirect
         * skips at netMode 2). */
        || type == 514 || type == 857 || type == 871 || type == 916
        /* Lihzahrd power sphere 656: the immunity/localAI[0] arm
         * (11531-11535) is ported in apply_hit. Solar Eruption pillar
         * 607: ai[0] = 1 / friendly = false (11517-11520, apply_hit).
         * Magical Harp 434: numUpdates = 0 (11353-11355, apply_hit).
         * Shadow hand 964: the x0.85 cut (11097, apply_hit switch). */
        || type == 656 || type == 607 || type == 434 || type == 964
        /* Trap blade 186, flame trap 187, Ancient Doom 565: no Damage
         * arm (Projectile.cs 9427-12400). */
        || type == 186 || type == 187 || type == 565)
        return 1;
    /* Flames trap 188: only the hitbox Inflate(20) (11888, ported in
     * projectile_shell.c) and the StatusNPC buff 323 (9724). Scutlix
     * crosshair 441, Phantasmal Deathray 455 and Blood Nautilus tears 813:
     * no Damage or StatusNPC arm (Projectile.cs 9427-12400; 455's beam
     * Colliding arm is ported in projectile_shell.c). Stardust Guardian
     * explosion 624: the knockback/direction arm (10840-10853) is ported
     * in apply_hit. */
    if (type == 188 || type == 441 || type == 455 || type == 624 || type == 813)
        return 1;
    /* Boomerangs: the aiStyle 3 turn-back (10813-10824) and the 19 / 33 /
     * 113 StatusNPC arms are ported. */
    if (tr_projectile_style3_supported_type(type))
        return 1;
    /* AI_014: 53, 185, 196, 450, 515, 928 have no arm; 480 StatusNPC buff 39. */
    if (type == 53 || type == 185 || type == 196 || type == 450 || type == 480 || type == 515
        || type == 928)
        return 1;
    /* Boulder of Earth 261 (slow-hit halving, Projectile.cs 11130) and
     * Meowmere cat 502, Charged Blaster orb 459, Ornament Star 907 and its
     * ornaments 335: no StatusNPC or other Damage arm. */
    if (type == 261 || type == 502 || type == 459 || type == 907 || type == 335 || type == 451
        || type == 617 || type == 618 || type == 623
        /* Town NPC throw 669 (AI_068): only the aiStyle 68 fuse arm (10861). */
        || type == 669
        /* Hellfire Arrow 82, Stinger 55: their arms are player-only (Projectile.cs 10059, 10075). */
        || type == 82 || type == 55
        /* Rune 129, Golden Shower 288 (hostile), Cursed Flame 96: only StatusPlayer arms (Projectile.cs 10085-10095). */
        || type == 129 || type == 288 || type == 96
        /* Laser Drill 445 (AI_075 holdout, ownerHitCheck): no type arm. */
        || type == 445)
        return 1;
    /* AI_002 thrown family: StatusNPC arms 54, 497, 504, 583, 954, 979 are
     * ported; 318 hits town NPCs (Projectile.cs 10343). */
    if (tr_projectile_style2_supported_type(type))
        return 1;
    /* Mini Sharkron 408, thrown Bone 21, Magic Dagger 93, Truffle spore 590:
     * no StatusNPC / Damage / on-hit arm of their own (Projectile.cs
     * 9427-12400; aiStyle 2 and 112 have none either). */
    if (type == 408 || type == 21 || type == 93 || type == 590)
        return 1;
    /* 583: StatusNPC buff 20 (Projectile.cs 9549). */
    if (type == 583)
        return 1;
    /* Boulders (AI_025): no per-type Damage or StatusNPC arm in
     * Projectile.cs 9427-12400. Beams (AI_027): only the 132 multihit
     * cut (11088) below; no StatusNPC arm. Spore Sac clouds 567/568
     * (AI_105): only the StatusNPC buff 20 arm (9510-9511), ported
     * below; spore gas 569-571 (AI_106): no arm at all. */
    if (tr_projectile_style25_supported_type(type)
        || tr_projectile_style27_supported_type(type)
        || tr_projectile_style105_supported_type(type)
        || tr_projectile_style106_supported_type(type))
        return 1;
    /* hv-shoot: high velocity bullet 242 (only the 0.85 multihit cut at
     * Projectile.cs 11073), venom / poison darts 265 / 355 (StatusNPC 9752,
     * 0.75 cut 11025). */
    if (type == 242 || type == 265 || type == 355 || type == 336 || type == 337 || type == 819
        /* Meteor Staff 424-426: immune[owner] = 5 (Projectile.cs 11392). */
        || (type >= 424 && type <= 426) || type == 645
        /* AI_036 wasp 189 (Hive Pack +5 at 10607) and bat 316. */
        || type == 189 || type == 316
        /* Vampire Knives 304: vampireHeal on hit (Projectile.cs 11259). */
        || type == 304
        /* Crystal Storm 94: no Damage arm. Hex Doll 496: StatusNPC 9601. */
        || type == 94 || type == 496
        /* Flinx 951: Damage velocity kick, no StatusNPC arm. */
        || type == 951
        /* Piranha Gun 190: aiStyle 39 latch arm, no StatusNPC arm. */
        || type == 190
        /* AI_190 swings: ParticleOrchestrator only (10774-10788); 997
         * spawns the Horseman's pumpkin (11223). */
        || type == 972 || (type >= 982 && type <= 984) || type == 997
        /* Sentry shots: 309 (StatusNPC 9460, penalty 11084), 379 (9620). */
        || type == 309 || type == 379 || type == 967
        /* DD2 Flame Burst Tower shots 664/666/668 (on-hit buffs 9501-9508)
         * and Spore Trap 567/568 (9510): their only Damage arms. */
        || type == 664 || type == 666 || type == 668 || type == 567 || type == 568
        /* Starfury 9: no Damage arm. Flamethrower 85: 9720, 11036. */
        || type == 9 || type == 85
        /* 476: StatusNPC 9608, facing 10895. */
        || type == 476
        /* Titanium shards 908: facing 10876, no StatusNPC / OnHit arm. */
        || type == 908
        /* No Damage arm: 932, 933, 974, 1020, 754. */
        || type == 932 || type == 933 || type == 974 || type == 1020 || type == 754
        /* 756: 11226. */
        || type == 756
        /* 931: penalty 11069, retarget 11593. */
        || type == 931
        /* Kraken 534: aiStyle 99 hit arm (10941). Counterweights 556-561
         * take the same arm (AI_099_1, npc-combat lane). */
        || type == 534 || type == 541 || (type >= 556 && type <= 561)
        /* Flying Knife 491: no Damage arm. */
        || type == 491
        /* Throwing Knife 48 (Merchant's town attack): no Damage or StatusNPC
         * arm (Projectile.cs 9427-11900). */
        || type == 48
        /* Magnet Sphere beam 255: no Damage or StatusNPC arm. */
        || type == 255
        /* Medusa ray 536 (its head 535 never deals damage, Projectile.cs 10188). */
        || type == 536
        /* Vampire Frog 758: no Damage or StatusNPC arm. */
        || type == 758
        /* Molotov 399 and its fires 400-402: StatusNPC buff 24 (9632) and the
         * Eater of Worlds cut (10799). */
        || (type >= 399 && type <= 402)
        /* Flower of Frost 253: StatusNPC buff 324 (9675). */
        || type == 253
        /* Classic ammo: Unholy 4 and Jester's 5 arrows (penetration cuts
         * 11078-11082), Green Laser 20, Meteor Shot 36, Seed 51, Bone Arrow
         * 117 (no arms), Frostburn Arrow 172 (StatusNPC 9663). */
        || type == 4 || type == 5 || type == 20 || type == 36 || type == 51
        || type == 117 || type == 172
        /* Hellfire Arrow 41: timeLeft = 1 on hit (10938), no StatusNPC arm. */
        || type == 41
        /* Merchant Bone Arrow 474 and Javelin 507: no arms. Silver Bullet
         * 981: num19 x3 on the Werewolf 104 (11016). */
        || type == 474 || type == 507 || type == 981
        /* Bee Arrow 469, Hellwing 485 and Shimmer Arrow 1006: no arms. */
        || type == 469 || type == 485 || type == 1006
        /* Hardmode ammo: StatusNPC arms 9650 (287), 9596 (495), 9727-9734
         * (103/104, 278/279, 282/283); Frost Arrow 120 and Party Bullet
         * 284 have none. */
        || type == 103 || type == 104 || type == 120 || type == 278 || type == 279
        || type == 282 || type == 283 || type == 284 || type == 287 || type == 495
        /* Holy Arrow 91 and star 92: no Damage or StatusNPC arms. */
        || type == 91 || type == 92
        /* Crystal Bullet 89: no arms. */
        || type == 89 || type == 90
        /* Chlorophyte 207/225 (no arms), Nano Bullet 285 (StatusNPC 9653),
         * Exploding Bullet 286 (immune 5 at 11386, no StatusNPC arm). */
        || type == 207 || type == 225 || type == 285 || type == 286
        /* Book of Skulls skull 837 and Coin Gun coins 158-161: no Damage or
         * StatusNPC arms. */
        || type == 837 || (type >= 158 && type <= 161)
        /* Rolling cactus spike 763 (hostile and friendly) and Geode 772: no arms. */
        || type == 763 || type == 772
        /* Clothier's curse 585: StatusNPC buff 153 (Projectile.cs 9546). */
        || type == 585
        /* Spectre Wrath 356 (ghostHurt): no Damage or StatusNPC arms. */
        || type == 356
        /* Player-lane shoot fixtures: Enchanted Boomerang 6, Diamond bolt 126,
         * 273, Glowstick 50 and Crystal Vile Shard 494 (no arms); spark 954
         * (9555, 10806) and Ball of Fire 15 (9667). */
        || type == 6 || type == 126 || type == 273 || type == 50 || type == 494
        || type == 954 || type == 15
        /* Crystal Leaf shot 227 and Demon Scythe 44/45: no arms. */
        || type == 227 || type == 44 || type == 45 || type == 80
        /* Player-lane shoot fixtures (15690091): 22, 27, 122-125, 52, 33, 272,
         * 274, yoyos 542-555, Vilethorn 8, 24. */
        || type == 22 || type == 27 || (type >= 122 && type <= 125) || type == 52
        || type == 33 || type == 272 || type == 274 || (type >= 542 && type <= 555)
        || type == 8 || type == 24
        /* Cursed Flames 95: StatusNPC buff 39 (9727). */
        || type == 95
        /* Smolstar 864: armor penetration 25 comes from SetDefaults (TML
         * replaced the 10502 arm), SummonTagDamageMultiplier from the sets
         * table, immunity arm 11436; no StatusNPC arm. Fixture ux-bladestaff. */
        || type == 864
        /* Thrown explosives: only the expert Eater of Worlds arm at
         * Projectile.cs 10993 (fails closed below); no StatusNPC arm. */
        || type == 28 || type == 29 || type == 37 || type == 397 || type == 470
        || type == 516 || type == 517 || type == 519 || type == 588 || type == 637 || type == 773
        /* Launcher rockets I-IV and Snowman Cannon rockets: no Damage or
         * StatusNPC arm (Projectile.cs 9427-11900). */
        || (type >= 133 && type <= 144) || (type >= 338 && type <= 341)
        /* Spears (aiStyle 19): Damage only gates them at the dontTakeDamage
         * jellyfish check (Projectile.cs 10388); Dark Lance 46 has StatusNPC
         * 9605. Daybreak / spear-throw 877-879 keep failing closed (10226,
         * 12250). */
        || (tr_projectile_style19_supported_type(type) && !(type >= 877 && type <= 879))
        /* Bubble 410, Toxic Bubble 523, Vortex Beater rocket 616: no Damage arm. */
        || type == 410 || type == 523 || type == 616
        /* Phantom Phoenix 706: 0.95 per hit (11570), StatusNPC 9540. */
        || type == 706
        /* 661: Colliding gate 12372, immunity 8 (11443). */
        || type == 661
        /* Nebula Arcanum 634: immune 5 (11395). */
        || type == 634
        /* 710: num19 x1.5 (10805), BetsySharpnel (11483). 711: StatusNPC 9537. */
        || type == 710 || type == 711
        /* Phantasm arrow 631: Damage only once localAI[1] is set (10188). */
        || type == 631
        /* Celebration Mk2 rockets 715-718: no Damage or StatusNPC arm. */
        || (type >= 715 && type <= 718)
        /* Sky Dragon's Fury 707: hit direction 11165, Colliding line 12425. */
        || type == 707
        /* Ghastly Glaive 699 (Colliding line 12442, SummonMonkGhast 11567),
         * ghast 700 and Sky Dragon's Fury 708: no Damage or StatusNPC arm
         * (Projectile.cs 9427-12400). */
        || type == 699 || type == 700 || type == 708
        /* Magic missiles: 16 immune 8 (11407), 34 burn (9694), 79 particles (11582). */
        || type == 16 || type == 34 || type == 79
        /* Paintball 587: no Damage arm. */
        || type == 587
        /* 968: Damage num by ai[1] (Projectile.cs 10229). */
        || type == 968
        /* 169 (AI_034): no Damage arm. */
        || type == 169
        /* 973 / 985: particle spawners (Projectile.cs 10777-10783). */
        || type == 973 || type == 985
        /* 927: immune[owner] = 4 (Projectile.cs 11383). */
        || type == 927
        /* 611: spawns 612 on hit (Projectile.cs 11372). */
        || type == 611
        /* 950: facing 10895, penalty 11094. */
        || type == 950
        /* 503: no Damage arm. */
        || type == 503
        /* 660: no Damage arm. */
        || type == 660
        /* 642 (11540), 644 (no arm). */
        || type == 642 || type == 644
        /* Desert Tiger 833-835: no Damage arm. */
        || (type >= 833 && type <= 835)
        /* Tiger pounce 818: num5 1.5x (Projectile.cs 10588). */
        || type == 818
        /* Abigail 963: knockback x0.25 (10551), num5 (10594). */
        || type == 963
        /* 976: StatusNPC 9690. */
        || type == 976
        /* 856: num19 x0.75 (10963), immunity 8 (11443). */
        || type == 856
        /* Bouncing Shield 866: damage x0.8 (11040), immunity arm (11449). */
        || type == 866
        /* Zapinator 876: the hit scramble (10395-10463). */
        || type == 876 || type == 712 || type == 632 || type == 510
        /* Optic Staff twins 387 / 388 and Deadly Sphere 533 (AI_066): no
         * Damage arm but 533's num (10307). */
        || type == 387 || type == 388 || type == 533
        /* Terrarian beam 604: Counterweight (10477), friendly off (10794). */
        || type == 604
        /* Harpoon 23 (AI_013 hit ai[0] = 1, 11509), Beenade 183 (expert EoW
         * /5, 10993), 263 (AI_018), Seedler nut 483 (AI_014): no other arm. */
        || type == 23 || type == 183 || type == 263 || type == 483
        || (type >= 511 && type <= 513)
        /* 969 (AI_177): idStatic immunity; num4 is unused in tML (10540). */
        || type == 969 || type == 917
        /* Probe-3 water hits (npc-combat lane). Drills / chainsaws (AI_020)
         * and yoyos 562-564 have no type arm in Damage or StatusNPC. */
        || (type >= 57 && type <= 62) || type == 107 || type == 213 || type == 214
        || type == 216 || type == 217 || type == 219 || type == 220 || type == 223
        || type == 224 || type == 252 || type == 369 || type == 428 || type == 430
        || type == 432 || type == 609 || (type >= 562 && type <= 564)
        /* Terrarian 603 (AI_099_2): no type arm in Damage or StatusNPC. */
        || type == 603
        /* Harp notes 76-78: damage x0.95 (11034). */
        || (type >= 76 && type <= 78)
        /* AI_027/028 bolts: 114 x0.9 (11031), 116, 118, 173; 119 / 359
         * StatusNPC buff 324 (9457, 9463). */
        || type == 114 || type == 116 || type == 118 || type == 119 || type == 173
        || type == 359
        /* 206 (AI_040), 251 (AI_046), 260 / 433 (AI_048), 294 x0.9 (11022),
         * 262 / 271 / 481 (AI_013 hit sets ai[0] = 1, 11509), 280 Ichor
         * (StatusNPC 9730, expert x0.75 10996), 296 (AI_050 facing 10870,
         * buff 323 9635), 297 (AI_051), 317 (ai[1] = -1, 11155), 407
         * (AI_062), 409 (immune 6, 11410). */
        || type == 206 || type == 251 || type == 260 || type == 433 || type == 294
        || type == 262 || type == 271 || type == 481 || type == 280 || type == 296 || type == 295
        || type == 297 || type == 317 || type == 407 || type == 409
        /* 509: 504 splinters (10883). 595 / 735 (AI_075): immune 5 (11380).
         * 759: hit direction (11168). 877-879: num (10226) and knockback
         * (10546). 999: on-hit bee (11249). */
        || type == 509 || type == 595 || type == 735 || type == 759
        || (type >= 877 && type <= 879) || type == 999
        /* Javelins 598 / 636 / 614 / 971 / 975: stick (10903), buffs
         * (9513-9523, 9543), KillOldestJavelin (11356). */
        || type == 598 || type == 636 || type == 614 || type == 971 || type == 975
        /* Sleepy Octopod 697 (staff line 12426, localAI[1] 11563, hit
         * direction 11164) and its ground explosion 698 (no arm). */
        || type == 697 || type == 698
        /* Wiring traps: geyser 654, mine 164, explosives 108: no Damage arm. */
        || type == 654 || type == 164 || type == 108)
        return 1;
    /* newproj.tsv sweep, static scan residue: these types reach the Damage
     * NPC branch with no per-type arm at all - no case in the armor-pen /
     * knockback / post-hit type switches (Projectile.cs 10494-11162,
     * 11163-11180) and no inline "type ==" arm in the branch body
     * (10310-10494: 11, 31, 47, 57, 69, 22, 54, 318, 414, 604, 626-628,
     * 676, 728, 756, 876, 955, 997; all ported above), or the type is
     * swallowed by vanilla_cannot_damage (10188) before any arm runs.
     * They take the fully ported generic path only. Grouped by aiStyle. */
    if (
        /* aiStyle 0: 7 types. */ type == 0 || (type >= 457 && type <= 458) || type == 832 ||
            type == 874 || (type >= 924 && type <= 925) ||
        /* aiStyle 1: 45 types. */ type == 38 || type == 81 || (type >= 83 && type <= 84) ||
            type == 98 || type == 100 || type == 110 || type == 174 || type == 176 ||
            type == 178 || type == 180 || type == 257 || type == 259 || type == 270 ||
            (type >= 275 && type <= 276) || type == 289 || type == 299 ||
            (type >= 435 && type <= 438) || type == 449 || type == 462 ||
            (type >= 467 && type <= 468) || type == 498 || type == 508 || type == 572 ||
            (type >= 576 && type <= 577) || type == 581 || (type >= 593 && type <= 594) ||
            type == 601 || type == 605 || type == 622 || type == 680 || type == 719 ||
            type == 811 || type == 814 || (type >= 920 && type <= 921) || type == 926 ||
            type == 962 ||
        /* aiStyle 6: 4 types (10 / 11 / 463: the post-loop NPC-transform
         * arms at Projectile.cs 11727-11766 are ported in
         * tr_npc_combat_projectile_damage_npcs). */
        type == 1019 || type == 10 || type == 11 || type == 463 ||
        /* aiStyle 7: 31 types. */ type == 13 || type == 32 || (type >= 73 && type <= 74) ||
            type == 165 || (type >= 230 && type <= 235) || type == 256 || type == 322 ||
            (type >= 331 && type <= 332) || type == 372 || type == 396 || type == 403 ||
            type == 446 || (type >= 486 && type <= 489) || (type >= 646 && type <= 649) ||
            type == 652 || type == 753 || type == 865 || type == 935 ||
        /* aiStyle 8: 1 types. */ type == 258 ||
        /* aiStyle 10: 20 types. */ type == 17 || (type >= 39 && type <= 40) || type == 42 ||
            type == 56 || type == 65 || (type >= 67 && type <= 68) || type == 71 ||
            type == 109 || type == 179 || type == 241 || type == 354 ||
            (type >= 411 && type <= 413) || (type >= 736 && type <= 738) || type == 812 ||
        /* aiStyle 11: 4 types. */ type == 18 || type == 72 || (type >= 86 && type <= 87) ||
        /* aiStyle 14: 5 types. */ type == 277 || type == 378 || type == 473 || type == 538 ||
            type == 870 ||
        /* aiStyle 17: 11 types. */ type == 43 || (type >= 201 && type <= 205) ||
            (type >= 527 && type <= 531) ||
        /* aiStyle 20: 4 types. */ type == 427 || type == 429 || type == 431 || type == 610 ||
        /* aiStyle 26: 60 types. */ (type >= 111 && type <= 112) || type == 127 ||
            type == 175 || (type >= 191 && type <= 194) || (type >= 197 && type <= 200) ||
            (type >= 208 && type <= 211) || type == 236 || (type >= 268 && type <= 269) ||
            type == 314 || type == 324 || type == 334 || type == 353 || type == 380 ||
            type == 398 || type == 499 || type == 765 || type == 774 ||
            (type >= 815 && type <= 817) || type == 821 || type == 825 || type == 854 ||
            (type >= 858 && type <= 860) || type == 875 || type == 881 ||
            (type >= 884 && type <= 886) || (type >= 889 && type <= 892) || type == 894 ||
            type == 897 || (type >= 899 && type <= 901) || type == 934 || type == 956 ||
            (type >= 958 && type <= 960) || type == 994 || type == 998 ||
            (type >= 1003 && type <= 1004) ||
        /* aiStyle 28: 2 types. */ type == 128 || type == 177 ||
        /* aiStyle 31: 8 types. */ (type >= 145 && type <= 149) ||
            (type >= 1015 && type <= 1017) ||
        /* aiStyle 32: 1 types. */ type == 155 ||
        /* aiStyle 33: 6 types. */ type == 163 || type == 310 ||
            (type >= 1008 && type <= 1011) ||
        /* aiStyle 34: 7 types. */ (type >= 167 && type <= 168) || type == 170 ||
            (type >= 415 && type <= 418) ||
        /* aiStyle 35: 4 types. */ type == 171 || type == 475 || (type >= 505 && type <= 506) ||
        /* aiStyle 41: 1 types. */ type == 221 ||
        /* aiStyle 42: 1 types. */ type == 226 ||
        /* aiStyle 44: 1 types. */ type == 229 ||
        /* aiStyle 45: 7 types. */ (type >= 237 && type <= 239) ||
            (type >= 243 && type <= 245) || type == 264 ||
        /* aiStyle 46: 1 types. */ type == 250 ||
        /* aiStyle 47: 1 types. */ type == 254 ||
        /* aiStyle 48: 1 types. */ type == 290 ||
        /* aiStyle 50: 2 types. */ (type >= 291 && type <= 292) ||
        /* aiStyle 51: 1 types. */ type == 293 ||
        /* aiStyle 52: 2 types. */ type == 298 || type == 305 ||
        /* aiStyle 53: 3 types. */ type == 308 || type == 377 || type == 966 ||
        /* aiStyle 55: 1 types. */ type == 321 ||
        /* aiStyle 58: 1 types. */ type == 351 ||
        /* aiStyle 60: 2 types. */ type == 358 || type == 406 ||
        /* aiStyle 61: 19 types. */ (type >= 360 && type <= 366) ||
            (type >= 381 && type <= 382) || type == 760 || type == 775 ||
            (type >= 986 && type <= 993) ||
        /* aiStyle 62: 4 types. */ type == 373 || type == 375 || type == 423 || type == 613 ||
        /* aiStyle 64: 2 types. */ type == 384 || type == 386 ||
        /* aiStyle 65: 1 types. */ type == 385 ||
        /* aiStyle 67: 3 types. */ type == 500 || type == 653 || type == 1018 ||
        /* aiStyle 73: 4 types. */ (type >= 419 && type <= 422) ||
        /* aiStyle 75: 8 types. */ type == 439 || type == 460 || type == 600 || type == 615 ||
            type == 630 || type == 633 || type == 705 || type == 714 ||
        /* aiStyle 76: 1 types. */ type == 453 ||
        /* aiStyle 78: 1 types. */ type == 444 ||
        /* aiStyle 79: 1 types. */ type == 447 ||
        /* aiStyle 80: 1 types. */ type == 448 ||
        /* aiStyle 82: 1 types. */ type == 452 ||
        /* aiStyle 83: 1 types. */ type == 454 ||
        /* aiStyle 84: 1 types. */ type == 461 ||
        /* aiStyle 85: 1 types. */ type == 456 ||
        /* aiStyle 86: 1 types. */ type == 464 ||
        /* aiStyle 88: 3 types. */ (type >= 465 && type <= 466) || type == 580 ||
        /* aiStyle 89: 1 types. */ type == 490 ||
        /* aiStyle 90: 1 types. */ type == 492 ||
        /* aiStyle 92: 1 types. */ type == 1007 ||
        /* aiStyle 94: 1 types. */ type == 518 ||
        /* aiStyle 97: 1 types. */ type == 525 ||
        /* aiStyle 98: 1 types. */ type == 526 ||
        /* aiStyle 100: 1 types. */ type == 535 ||
        /* aiStyle 102: 3 types. */ type == 539 || (type >= 573 && type <= 574) ||
        /* aiStyle 103: 1 types. */ type == 540 ||
        /* aiStyle 107: 2 types. */ type == 575 || type == 596 ||
        /* aiStyle 108: 2 types. */ (type >= 578 && type <= 579) ||
        /* aiStyle 110: 1 types. */ type == 584 ||
        /* aiStyle 111: 1 types. */ type == 586 ||
        /* aiStyle 112: 1 types. */ type == 836 ||
        /* aiStyle 114: 1 types. */ type == 602 ||
        /* aiStyle 122: 1 types. */ type == 629 ||
        /* aiStyle 123: 2 types. */ type == 641 || type == 643 ||
        /* aiStyle 124: 7 types. */ type == 650 || type == 882 || type == 888 ||
            (type >= 895 && type <= 896) || type == 898 || type == 957 ||
        /* aiStyle 125: 1 types. */ type == 651 ||
        /* aiStyle 126: 1 types. */ type == 670 ||
        /* aiStyle 127: 1 types. */ type == 657 ||
        /* aiStyle 128: 1 types. */ type == 658 ||
        /* aiStyle 130: 3 types. */ type == 663 || type == 665 || type == 667 ||
        /* aiStyle 132: 1 types. */ type == 672 ||
        /* aiStyle 133: 2 types. */ (type >= 673 && type <= 674) ||
        /* aiStyle 134: 3 types. */ (type >= 677 && type <= 679) ||
        /* aiStyle 135: 1 types. */ type == 922 ||
        /* aiStyle 138: 3 types. */ (type >= 691 && type <= 693) ||
        /* aiStyle 139: 3 types. */ (type >= 694 && type <= 696) ||
        /* aiStyle 144: 4 types. */ (type >= 701 && type <= 703) || type == 764 ||
        /* aiStyle 145: 1 types. */ type == 704 ||
        /* aiStyle 146: 1 types. */ type == 713 ||
        /* aiStyle 148: 1 types. */ type == 720 ||
        /* aiStyle 150: 1 types. */ type == 722 ||
        /* aiStyle 153: 1 types. */ type == 733 ||
        /* aiStyle 154: 1 types. */ type == 734 ||
        /* aiStyle 157: 1 types. */ type == 961 ||
        /* aiStyle 159: 2 types. */ (type >= 761 && type <= 762) ||
        /* aiStyle 160: 24 types. */ (type >= 766 && type <= 771) ||
            (type >= 822 && type <= 824) || (type >= 826 && type <= 830) ||
            (type >= 838 && type <= 840) || (type >= 843 && type <= 846) || type == 850 ||
            (type >= 852 && type <= 853) ||
        /* aiStyle 161: 1 types. */ type == 842 ||
        /* aiStyle 163: 1 types. */ type == 820 ||
        /* aiStyle 164: 2 types. */ type == 831 || type == 970 ||
        /* aiStyle 165: 1 types. */ type == 841 ||
        /* aiStyle 166: 2 types. */ type == 851 || type == 855 ||
        /* aiStyle 171: 1 types. */ type == 873 ||
        /* aiStyle 173: 1 types. */ type == 872 ||
        /* aiStyle 174: 3 types. */ type == 883 || type == 887 || type == 893 ||
        /* aiStyle 184: 1 types. */ type == 949 ||
        /* aiStyle 187: 1 types. */ type == 965)
        return 1;
    /* World lane: falling star (12) from WorldGen.UpdateWorld_Inner; no
     * type-12 arm in Projectile.Damage (Projectile.cs 10185-11875). */
    if (type == 12)
        return 1;
    /* Musket ball 14 (critters lane WoF kill): no type arm in Damage
     * (Projectile.cs 10185-11875) or StatusNPC. */
    /* Grenade 30 (critters lane EoW kill): the explosive arm at
     * Projectile.cs 10993 is expert-only. */
    /* Gem staff bolts 121-126 (aiStyle 29): no type arm in Damage or
     * StatusNPC; Kill visuals live in projectile_update.c. */
    if (type >= 121 && type <= 126)
        return 1;
    /* Star cloak stars 723-726 (player lane): only the TML-replaced armor
     * penetration arm at Projectile.cs 10529 (ArmorPenetration 25 from
     * SetDefaults) and no StatusNPC arm. Falling star 955: no Damage arm
     * either (the getGood reflect at 10468 fails closed in the Damage path). */
    if ((type >= 723 && type <= 726) || type == 955)
        return 1;
    return type == 1 || type == 2 || type == 3 || type == 14 || type == 30 || type == 101 || type == 195
        || type == 434 || type == 688 || type == 689 || type == 690
        /* DD2 hostile shots that hit the Eternia Crystal: no type arm in
         * Damage's NPC branch (Projectile.cs 10185-11875). */
        || type == 662 || type == 671 || type == 675 || type == 676 || type == 681 || type == 683 || type == 682 || type == 685 || type == 686 || type == 687 || (type >= 325 && type <= 329) || type == 345 || type == 346 || type == 347 || type == 348 || type == 349 || type == 350 || type == 352 || type == 1001
        /* Whips 841 (Leather), 914 (Thorn), 952 (Bone): hv-whip-*. */
        || type == 841 || type == 914 || type == 952
        /* Whips 847 / 848 / 849 / 912 / 913 / 915: StatusNPC 9473-9497, damage
         * factors 11052-11067, owner buffs and the Cool Whip flake 11302-11319,
         * 913 localAI[0] 11327. */
        || type == 847 || type == 848 || type == 849 || type == 912 || type == 913
        || type == 915
        /* Minions (player lane fixtures): Pirates 393-395 (hv-p67-2584),
         * Hornet stinger 374 (hv-minion-2364), Terraprisma 755
         * (hv-p156-4269), Empress Blade 946 (hv-p156-5005). Damage has no
         * other type arm for them; 374's StatusNPC Poisoned is below. */
        || (type >= 393 && type <= 395) || type == 374 || type == 376 || type == 755 || type == 946
        /* Stardust Dragon 625-628 (hv-p121-3531): no type arm in Damage
         * besides the shared immunity array (Projectile.cs 10315). */
        || (type >= 625 && type <= 628)
        /* Bee Gun / Hive Pack bees 181 and 566 (hv-shoot-1121): only the
         * expert Eater of Worlds arm at Projectile.cs 10993 (fails closed). */
        || type == 181 || type == 566
        /* Tiny Eater 307 (306 Kill children): no Damage or StatusNPC arm. */
        || type == 307
        /* Flails (AI_015): StatusNPC 35 / 63 / 948 above, the rest none;
         * Damage only the aiStyle 15 knockback and direction (11176-11183). */
        || type == 25 || type == 26 || type == 35 || type == 63 || type == 154 || type == 247
        || type == 757 || type == 947 || type == 948
        /* Spirit Flame 659: timeLeft 0 (10915), immune 5 (11398), no StatusNPC arm. */
        || type == 659
        /* Pulse Bolt 357: penetrate damage x0.8 (11489), no StatusNPC arm. */
        || type == 357
        /* Poison Dart 267: StatusNPC Poisoned (9710), no Damage arm. */
        || type == 267
        /* North Pole snowflake 344: no Damage or StatusNPC arm. */
        || type == 344
        /* Stynger bolt 246: immune 7 (11401), no StatusNPC arm. */
        || type == 246
        /* Candy Corn 311 (immune 7, 11413) and Jack 'O Lantern 312: no
         * StatusNPC arm. */
        || type == 311 || type == 312
        /* Darts: 478 / 479 StatusNPC above; 477 retargets on hit (11100). */
        || type == 477 || type == 478 || type == 479
        /* AI_004 Vilethorn 7 / 8, Nettle Burst 150-152, Crystal Vile Shard
         * 493 / 494: no Damage or StatusNPC arm (Projectile.cs 9427-11500). */
        || tr_projectile_style4_supported_type(type)
        /* Flying Dragon sonic boom 684: no Damage or StatusNPC arm. */
        || type == 684
        /* Electrosphere missile 442: Kill on the first hit (10567). */
        || type == 442
        /* Flairon 404: ai[0] = 1 on hit (11513); its bubbles 405; no StatusNPC arm. */
        || type == 404 || type == 405
        /* Electrosphere 443: immune 8 (11389), no StatusNPC arm. */
        || type == 443
        /* Solar Eruption blast 612 and Daybreak blast 953: Daybroken
         * (9528-9535), direction (10837), immunity (11548). */
        || type == 612 || type == 953
        /* Spear children: Mushroom spore 131, Chlorophyte Orb 228, North Pole
         * snowflake 343, Ghastly Glaive shot 732: no Damage or StatusNPC arm
         * (Projectile.cs 9427-11400). */
        || type == 131 || type == 228 || type == 343 || type == 732
        /* AI_026 minions: Baby Slime 266 (no Damage arm), spiders 390-392
         * (StatusNPC 9623, localAI[1] = 20 at 11344); fixtures mn-1309,
         * mn-2551 (npc-combat lane). */
        || type == 266 || (type >= 390 && type <= 392)
        /* Mount shots: Scutlix laser 606 and Santank rocket 930 have no
         * type arm in Damage (930 takes the aiStyle 16 fuse cut). */
        || type == 606 || type == 930
        /* Laser Machinegun laser 440: no Damage or StatusNPC arm. */
        || type == 440
        /* Super cart laser 591 (AI_101): no Damage arm. */
        || type == 591
        /* Static residue re-check, session 11: the 31 / 414 / 482 inline
         * arms are ported below (11287, 11314, 10230); 537 / 919 / 923 /
         * 281 exist only as vanilla_cannot_damage clauses (10310-10385)
         * or in the unported hostile-player section (11778-11786), which
         * fails closed on its own. 978 shares the ported 612 / 953 arms
         * (10837-10839, 9531-9532, 9997). 313 / 315 / 319 are buff-type
         * case labels in the shared debuff loop (10676-10688), not
         * projectile arms. 977's num4 += 5 (10561) only feeds the
         * commented-out checkArmorPenetration call (11200), i.e. dead in
         * tML. 524's ai[0] += 50 (10918-10922) is ported in apply_hit.
         * 10 / 11 / 463: their post-loop NPC-transform arms
         * (11727-11766, with AttemptToConvertNPCToEvil) are ported in
         * tr_npc_combat_projectile_damage_npcs. */
        || type == 31 || type == 313 || type == 315 || type == 319 || type == 414
        || type == 482 || type == 524 || type == 537 || type == 281
        || type == 919 || type == 923 || type == 977 || type == 978;
}

/* Set to 1 while recording npc-combat lane fixtures; committed as 0 so only
 * oracle-verified types are admitted. 2 admits every type (inventory
 * builds). 3 is the gate probe: admits every type and prints
 * "GATE-PROBE npc type=N proj type=P" to stderr for each hit the committed
 * allow-list would refuse (scripts/gate-probe.sh). Override with
 * CFLAGS+=-DTR_NPC_COMBAT_LANE_PENDING=N. */
#ifndef TR_NPC_COMBAT_LANE_PENDING
#define TR_NPC_COMBAT_LANE_PENDING 0
#endif

static int combat_lane_verified_npc(int32_t type)
{
    /* npc-combat lane fixtures (Tetra out/cs/statelog-dev/runs, abort mode,
     * no state or RNG divergence up to the tick named; night runs stop at
     * the unported falling star). Fights: vulture61-day, eye190..194-night,
     * zpin/zslimed/zswamp/ztwiggy/zfemale/ztorch-night, slime*-day.
     * Kills (npc.life 1, value and killCount 49 for coins and banner):
     * kill-z3/zsmall/zbig/zbald/zpin/zslimed/zswamp/ztwig/zfem/ztorch,
     * kill-eye2/eye2v/eye190..194, kill-skelsmall/skelbig/skel201..203,
     * kill-bat49/bat51/bat150, kill-miner44, kill-viking167,
     * kill-flinx185, kill-beetle217/218, kill-raven301,
     * kill-lostgirl195 (dies as Nymph 196), kill-goblin73,
     * kill-umbrella225, kill-ghost316, kill3-goblin29, kill2-tim45,
     * kill-archer111, kill-greek481.
     * After oracle patch 0081 (real stats) all of these were re-recorded as
     * rk-* / rf-* and show no divergence. Firing windows: rf-archer111-night
     * (arrow 81 from tick 91), rf-greek481-night (javelin 508 from tick
     * 51). Hardmode: rf-medusa480-night, rk-medusa480,
     * rf-summoner471-night (Chaos Ball 30 struck at tick 309),
     * rk-summoner471. Fights without a kill: eyezor251-night (laser 83
     * and hits, 400 ticks), vamp159-night (159 -> 158 bat -> 159 dive,
     * hit dust, 300 ticks). Events (after oracle 0083, abort mode):
     * goblin army gob-inv-day, rf-/rk-peon26-inv, rf-/rk-thief27-inv,
     * rf-/rk-warrior28-inv (progress and the invasion end); blood moon
     * bm-0, bz489-bm, drip490-bm, groom53-bm, bride536-bm, cbunny46-bm,
     * cpeng148-bm and the rk-*-bm kills for 489, 490, 53, 536, 47, 168.
     * Ice Golem: golem243-night (frost beam 257 and hits, 400 ticks).
     * Pre-hardmode inventory (Tetra scen/batch16-19, abort mode, oracle
     * 0083+): ivN fights (300 ticks, ring swing) and rkN kills (npc.life 1)
     * for every type below; net-id variants ride on their base type. */
    return type == 29 || type == 30 || type == 44 || type == 45 || type == 51
        || type == 61 || type == 73 || type == 111 || type == 132
        || type == 471 || type == 480 || type == 481
        || type == 150 || type == 167 || type == 185
        || (type >= 186 && type <= 196) || (type >= 200 && type <= 203)
        || type == 217 || type == 218 || type == 225 || type == 301
        || type == 316 || type == 590 || type == 251 || type == 158
        || type == 159 || (type >= 26 && type <= 28) || type == 47
        || type == 53 || type == 168 || type == 489 || type == 490
        || type == 536 || type == 243
        /* Inventory batch: hits and kills clean. */
        || type == 5 || type == 23 || type == 31 || type == 32 || type == 34
        || type == 48 || type == 52 || type == 58 || type == 59 || type == 60
        || type == 62 || type == 64 || type == 65 || type == 66 || type == 67
        || type == 69 || type == 71 || type == 85 || type == 161 || type == 164
        || type == 173 || type == 181 || type == 204 || type == 220
        || type == 221 || type == 223 || (type >= 231 && type <= 235)
        || type == 236 || type == 239 || type == 254 || type == 255
        || type == 256 || type == 257 || type == 258 || (type >= 294 && type <= 296)
        || type == 360 || type == 366 || type == 367 || type == 482
        || type == 483 || type == 508 || type == 509 || type == 580
        || type == 581 || type == 624 || type == 629 || type == 632
        /* Flying Fish: fs-iv224, fs-rk224 (full mode, rain). */
        || type == 224
        /* Rare types: Moss Hornet ivm19-21 and rk176, Mouse iv300c and
         * rk300c, Tumbleweed iv546 and rk546, Golden Slime iv667 and
         * rk667. */
        || type == 176 || type == 300 || type == 546 || type == 667
        /* Windy Balloon iv594/rk594 (world lane pop), Giant Bat iv93. */
        || type == 594 || type == 93 || type == 147
        /* Solar Eclipse (ivN / rkN, eclipse=true for iv468e and iv463e;
         * ev-eclipse-1500 runs to the end with RNG agreeing). */
        || type == 162 || type == 166 || type == 253 || (type >= 460 && type <= 463)
        || type == 466 || type == 467 || type == 468 || type == 469 || type == 477
        /* Hardmode invasions (abort, hardmode=1): pirates 212-216, Parrot
         * 252, Flying Dutchman 491 and its cannons 492 (iv/rk491), Frost
         * Legion 143-145; inv-pirate / inv-frost / inv-goblin-hm and the
         * rkinv-*-end kills that end the invasion. */
        || (type >= 212 && type <= 216) || type == 252 || type == 491 || type == 492 || type == 662
        /* Old One's Army tier 1 (dd2-w1..w5, dd2-kill1/-loss/-win/-dm,
         * fdd2-w1/-w5): crystal 548, portals 549, goblin 552, bomber 555,
         * wyvern 558, javelin thrower 561, Dark Mage 564. */
        || type == 548 || type == 549 || type == 552 || type == 555 || type == 558
        || type == 561 || type == 564
        /* Tiers 2 and 3 (dd2-t2-w1..w7, dd2-t3-w1..w7, dd2-raise/-raise3):
         * goblins 553/554, bombers 556/557, wyverns 559/560, javelin
         * throwers 562/563, Dark Mage 565, skeletons 566/567, Withered
         * Beasts 568/569, Drakins 570/571, kobolds 572-575, Ogres 576/577,
         * Lightning Bug 578; Betsy 551 (fdd2-betsy, fdd2-betsy-direct: every
         * attack state, breath 687, fireball 686, wyvern calls). */
        || type == 553 || type == 554 || type == 556 || type == 557 || type == 559
        || type == 560 || type == 562 || type == 563 || (type >= 565 && type <= 578)
        || type == 551
        || (type >= 143 && type <= 145)
        /* Worm fights without a kill: iv7 (Devourer), iv39 (Bone Serpent). */
        || (type >= 7 && type <= 9) || (type >= 39 && type <= 41);
}

static int combat_lane_pending_npc(int32_t type)
{
#if TR_NPC_COMBAT_LANE_PENDING >= 2
    /* Inventory and probe builds only: admit every type. */
    return type != 0;
#elif TR_NPC_COMBAT_LANE_PENDING
    return type == 5 || type == 10 || type == 11 || type == 12 || type == 27
        || type == 28 || type == 29 || type == 44 || type == 45 || type == 51
        || type == 53 || type == 69 || type == 73 || type == 111
        || type == 132 || type == 147 || type == 148 || type == 149
        || type == 150 || type == 167 || (type >= 186 && type <= 196)
        || (type >= 200 && type <= 203) || type == 217 || type == 218
        || type == 225 || type == 301 || type == 302 || type == 316
        || (type >= 317 && type <= 324) || type == 331 || type == 332
        || type == 471 || type == 480 || type == 481 || type == 536
        || type == 590 || type == 665 || type == 251 || type == 243 || type == 158 || type == 159
        || type == 489 || type == 490 || type == 26 || type == 47
        || type == 57 || type == 168;
#else
    (void)type;
    return 0;
#endif
}

static int combat_listed_npc(int32_t type);
static int lava_slime_pool(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

static int combat_hfx_live_dust_npc(int32_t type)
{
    /* Types whose living HitEffect was checked to be Dust.NewDust only (the
     * old Projectile.Damage allow-list): off screen the dust culls. */
    return combat_listed_npc(type) || combat_lane_pending_npc(type);
}

static int combat_listed_npc(int32_t type)
{
    /* Wooden-arrow fixtures: slime (1) plus the pre-hardmode bosses the
     * npc-death-events projectile[0] tapes kill. Strike-modifiers adds
     * zombie (3), EoW (13-15), and Guide (22). Drop-money adds demon eye
     * (2), eater (6), skeleton (21), cave bat (49). Residues add Mother
     * Slime 16, Skeletron hand 36, jellyfish 63, Ice Elemental 185,
     * bubble 371, cultist 379/438, Gigazapper 414, and slime 535.
     * npc-death-loot-residues adds goblin 26, Old Man 37, hornet 42,
     * Clothier 54, Mourning Wood 325, Splinterling 326, Ice Queen 345,
     * Rock Golem 631, Empress 636. Hit-residues add bunny 46, goblin
     * sorcerer 24, WoF 113/114, Twins 125/126, Corruptor 184, Santa-NK1
     * 346, aiStyle 97 (420), and Ghost 676. */
    return type == 1 || type == 2 || type == 3 || type == 4 || type == 6
        || type == 13 || type == 14 || type == 15 || type == 16 || type == 21
        || type == 22 || type == 24 || type == 26 || type == 35 || type == 36
        || type == 37 || type == 42 || type == 46 || type == 49 || type == 50
        || type == 54 || type == 63 || type == 113 || type == 114
        || type == 125 || type == 126 || type == 184 || type == 185
        || type == 266 || type == 325 || type == 326 || type == 345
        || type == 346 || type == 371 || type == 379 || type == 414
        || type == 420 || type == 438 || type == 535 || type == 631
        || type == 636 || type == 676
        /* Stardust Soldier 411 (rf-stardust411, player-full). */
        || type == 411
        /* Pixie 75, Gastropod 122 (fk-eol-kill) and Golem head and fists
         * 246/247 (fk-golem-kill), critters lane on gate-probe evidence. */
        || type == 75 || type == 122 || type == 245 || type == 246 || type == 247
        || type == 153 || type == 177 || type == 43 || type == 439
        /* Solar pillar enemies (critters lane). */
        || (type >= 412 && type <= 419) || (type >= 516 && type <= 519)
        /* Unicorn 86 (fk-ml-kill gate-probe PASS, critters lane). */
        || type == 86
        /* Pillars and their vortex/nebula/stardust enemies (critters lane). */
        || type == 422 || type == 493 || type == 507 || (type >= 396 && type <= 411)
        || (type >= 420 && type <= 429)
        /* The Hungry 115/116 and Deerclops 668 (critters lane). */
        || type == 115 || type == 116 || type == 668 || type == 59
        /* Werewolf 104 (am-981w, Silver Bullet x3 at Projectile.cs 11016). */
        || type == 104
        /* Brain of Cthulhu Creeper 267 (pf-boss-crimson); Leech 117-119. */
        || type == 267 || (type >= 117 && type <= 119)
        || combat_lane_verified_npc(type)
        /* Town critters (critters lane). */
        || (type >= 0 && tr_npc_sets_town_critter(type));
}

enum {
    TR_DAMAGE_CLASS_MELEE = 2,
    TR_DAMAGE_CLASS_MELEE_NO_SPEED = 3,
    TR_DAMAGE_CLASS_RANGED = 4
};

static int proj_counts_as_melee(int32_t type)
{
    int32_t dc;

    if (!proj_type_ok(type) || type >= TR_PROJECTILE_DEFAULTS_COUNT)
        return 0;
    dc = tr_projectile_defaults__damageClass_type_id(type);
    return dc == TR_DAMAGE_CLASS_MELEE || dc == TR_DAMAGE_CLASS_MELEE_NO_SPEED;
}

static int proj_counts_as_ranged(int32_t type)
{
    if (!proj_type_ok(type) || type >= TR_PROJECTILE_DEFAULTS_COUNT)
        return 0;
    return tr_projectile_defaults__damageClass_type_id(type)
        == TR_DAMAGE_CLASS_RANGED;
}

enum { TR_NPC_MAX_BUFFS = 20 };

static int npc_add_buff(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        int32_t type, int32_t time)
{
    /* NPC.AddBuff quiet=false. NPC.cs 73387-73436. Body lives in buffs.c. */
    return tr_npc_add_buff(sim, npc, type, time, 0);
}

static int damage_var(tr_tick_sim_t *sim, float dmg, int32_t percent,
                      float luck, int32_t *out_dmg)
{
    /* Main.DamageVar. Main.cs 57325-57341.
     * NextFloat is (float)NextDouble. Utils.cs 754. */
    int32_t roll;
    float num;
    float num2;
    float num3;

    roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, 57329u) < luck) {
            roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1,
                                     57330u);
            num2 = dmg * (1.0f + (float)roll * 0.01f);
            if (num2 > num)
                num = num2;
        }
    } else if (luck < 0.0f
               && (float)tr_rng_next_double(&sim->main_rand, 57335u) < -luck) {
        roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57336u);
        num3 = dmg * (1.0f + (float)roll * 0.01f);
        if (num3 < num)
            num = num3;
    }
    *out_dmg = cs_math_round((double)num);
    return TR_TICK_OK;
}

static int combat_text_rng(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int crit)
{
    /* CombatText.NewText. CombatText.cs 42-88. netMode 0 so the body runs;
     * combatText is schema-skipped presentation, but the Next draws stay.
     * Crit passes dramatic=true and draws Next(-25, 26). CombatText.cs 84. */
    int32_t w;
    int32_t h;
    int32_t xspan;
    int32_t yspan;

    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    w = npc->width;
    h = npc->height;
    xspan = tr_f64_to_i32((double)w * 0.5);
    yspan = tr_f64_to_i32((double)h * 0.5);
    (void)tr_rng_next_range(&sim->main_rand, -xspan, xspan + 1, 67u);
    (void)tr_rng_next_range(&sim->main_rand, -yspan, yspan + 1, 68u);
    if (crit)
        (void)tr_rng_next_range(&sim->main_rand, -25, 26, 84u);
    return TR_TICK_OK;
}

static int apply_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             int32_t player)
{
    /* NPC.ApplyInteraction. NPC.cs 61096-61108. */
    if (npc->real_life >= 0) {
        if (npc->real_life >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "realLife out of range NPC.cs 61097");
        sim->npcs[npc->real_life].player_interaction[player] = 1u;
        if (player < 255)
            sim->npcs[npc->real_life].last_interaction = player;
    } else {
        npc->player_interaction[player] = 1u;
        if (player < 255)
            npc->last_interaction = player;
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static void ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (!f)
        return;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else if (f->kind == TR_CK_KIND_I8)
        f->i8v = (int8_t)v;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void ck_set_rect(tr_ck_value_t *obj, const char *name, int32_t x, int32_t y,
                        int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_RECT) {
        f->u.rect.x = x;
        f->u.rect.y = y;
        f->u.rect.w = w;
        f->u.rect.h = h;
    }
}

static void ck_set_color(tr_ck_value_t *obj, const char *name, uint8_t r, uint8_t g,
                         uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static float f32_from_u32(uint32_t bits)
{
    float v;

    memcpy(&v, &bits, sizeof(v));
    return v;
}

static tr_ck_value_t *dust_array_item(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;

    if (!sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[TR_TICK_SEC_COLLECTIONS], "Main.dust");
    if (!f)
        f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || !f->value.u.seq.items)
        return NULL;
    if (index < 0 || index >= f->value.n)
        return NULL;
    if (f->value.u.seq.items[index].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &f->value.u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          tr_tick_vec2_t pos, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                          uint8_t ca, float scale)
{
    /* Dust.NewDust Dust.cs 197-272. */
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    ck_set_f32(dust, "fadeIn", 0.0f);
    ck_set_bool(dust, "active", 1);
    ck_set_i32(dust, "type", type);
    ck_set_bool(dust, "noGravity", 0);
    ck_set_color(dust, "color", cr, cg, cb, ca);
    ck_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, TR_DUST_NEW_SITE);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, TR_DUST_NEW_SITE);
    ck_set_vec2(dust, "position", pos.x + (float)fx + 4.0f, pos.y + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE) * 0.1f
        + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE) * 0.1f
        + speed_y;
    ck_set_vec2(dust, "velocity", vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, TR_DUST_NEW_SITE);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    ck_set_rect(dust, "frame", fx, fy, 8, 8);
    ck_set_bool(dust, "noLightEmittence", 0);
    ck_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE)
            * 0.01f;
    sc *= scale;
    ck_set_f32(dust, "scale", sc);
    ck_set_bool(dust, "noLight", 0);
    ck_set_bool(dust, "firstFrame", 1);
    ck_set_i32(dust, "dustIndex", index);
    if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, TR_DUST_NEW_SITE)
            * 0.1f;
        {
            tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
            tr_ck_value_t *scf = ck_obj_field(dust, "scale");

            if (vel && vel->kind == TR_CK_KIND_VEC2) {
                vel->u.vec2.x *= 0.3f;
                vel->u.vec2.y = vy;
            }
            if (scf && scf->kind == TR_CK_KIND_F32)
                scf->u.f32 *= 0.7f;
        }
    }
    if (type == 127 || type == 187) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
        tr_ck_value_t *scf = ck_obj_field(dust, "scale");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        ck_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41)
        ck_set_vec2(dust, "velocity", 0.0f, 0.0f);
    if (type == 80)
        ck_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152) {
        /* Dust.cs 265-270 (critters lane). */
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
        tr_ck_value_t *dpos = ck_obj_field(dust, "position");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.1f;
            vel->u.vec2.y *= 0.1f;
            vel->u.vec2.y = -0.5f;
        }
        if (type == 34 && dpos && dpos->kind == TR_CK_KIND_VEC2) {
            tr_vec2_t p;
            p.x = dpos->u.vec2.x;
            p.y = dpos->u.vec2.y - 8.0f;
            if (!tr_tick_wet_collision(sim, p, 4, 4))
                ck_set_bool(dust, "active", 0);
        }
    }
    return TR_TICK_OK;
}

static int dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                    float scale, int32_t *out_slot)
{
    /* Dust.NewDust Dust.cs 144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_slot)
        *out_slot = TR_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!dust_on_screen(sim, pos))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_DUST_DUMMY; i++) {
        dust = dust_array_item(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, TR_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        /* dust.customData = null (Dust.cs 219): a slot freed outside
         * UpdateDust (Main.DrawDust, a type arm's active = false) must not
         * carry its old customData into the new dust. */
        tr_world_dust_custom_set(sim, i, TR_DUST_CUSTOM_NULL);
        rc = dust_fill_slot(sim, dust, i, pos, width, height, type, speed_x,
                            speed_y, alpha, cr, cg, cb, ca, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_slot)
            *out_slot = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int dust_new_npc(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t type,
                        float speed_x, float speed_y, int32_t alpha,
                        uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                        float scale)
{
    int32_t slot = TR_DUST_DUMMY;

    return dust_new(sim, npc->position, npc->width, npc->height, type, speed_x,
                    speed_y, alpha, cr, cg, cb, ca, scale, &slot);
}

static int gore_special_ai(int32_t t);
static int gore_new_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                         int32_t type, float scale, int32_t *out_slot);

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale)
{
    return gore_new_slot(sim, x, y, vx, vy, type, scale, NULL);
}

/* Gore.NewGorePerfect Gore.cs 1063-1069: NewGore, then position and
 * velocity as given (on Main.gore[600] when no slot was free). */
static int gore_new_perfect_slot(tr_tick_sim_t *sim, float x, float y, float vx,
                                 float vy, int32_t type, float scale,
                                 int32_t *out_slot);

int tr_npc_gore_new_perfect(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                            int32_t type, float scale)
{
    return gore_new_perfect_slot(sim, x, y, vx, vy, type, scale, NULL);
}

int tr_npc_gore_new_perfect_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                                 int32_t type, float scale, int32_t *out_slot)
{
    return gore_new_perfect_slot(sim, x, y, vx, vy, type, scale, out_slot);
}

static int gore_new_perfect_slot(tr_tick_sim_t *sim, float x, float y, float vx,
                                 float vy, int32_t type, float scale,
                                 int32_t *out_slot)
{
    int32_t slot = 600;
    tr_ck_field_t *f;
    int rc = gore_new_slot(sim, x, y, vx, vy, type, scale, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_tick_cosmetic_server(sim) || sim->world.game_paused || sim->world.world_gen_gen || type <= 0)
        slot = 600;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        tr_ck_value_t *obj = &f->value.u.seq.items[slot];
        ck_set_vec2(obj, "position", x, y);
        ck_set_vec2(obj, "velocity", vx, vy);
        tr_tick_gore_slot_load(sim, slot);
    }
    if (out_slot)
        *out_slot = slot;
    return TR_TICK_OK;
}

static void ck_get_vec2(tr_ck_value_t *obj, const char *name, float *x, float *y);

/* Gore.NewGore returning the slot (600 when none was free or skipped). */
int tr_npc_gore_new_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                         int32_t type, float scale, int32_t *out_slot)
{
    *out_slot = 600;
    return gore_new_slot(sim, x, y, vx, vy, type, scale, out_slot);
}

/* Main.gore[slot] vec2 field get/set; slot 600 is the spare entry. The get
 * reads the typed sim->gores pool (kept identical to the tree after every
 * tree write); callers only ever ask for "position" or "velocity". */
int tr_npc_gore_get_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name, float *x,
                         float *y)
{
    const float *v;

    *x = 0.0f;
    *y = 0.0f;
    if (slot < 0 || slot > TR_TICK_CS_MAX_GORE)
        return TR_TICK_OK;
    if (strcmp(name, "position") == 0)
        v = sim->gores[slot].position;
    else if (strcmp(name, "velocity") == 0)
        v = sim->gores[slot].velocity;
    else
        return TR_TICK_OK;
    *x = v[0];
    *y = v[1];
    return TR_TICK_OK;
}

int tr_npc_gore_set_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name, float x,
                         float y)
{
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");

    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        ck_set_vec2(&f->value.u.seq.items[slot], name, x, y);
        tr_tick_gore_slot_load(sim, slot);
    }
    return TR_TICK_OK;
}

int tr_npc_gore_set_i32(tr_tick_sim_t *sim, int32_t slot, const char *name, int32_t v)
{
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    tr_ck_value_t *fv;

    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore[%d] missing", (int)slot);
    fv = ck_obj_field(&f->value.u.seq.items[slot], name);
    if (!fv || fv->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore[%d].%s", (int)slot, name);
    fv->u.i32 = v;
    tr_tick_gore_slot_load(sim, slot);
    return TR_TICK_OK;
}

int tr_npc_gore_new_smoke(tr_tick_sim_t *sim, float x, float y, int32_t type,
                          float dpx, float dpy, float scale, float avx, float avy,
                          float mul)
{
    /* NewGore(pos, default, type), position += (dpx, dpy), scale = scale,
     * velocity += (avx, avy), velocity *= mul (cannon muzzle smoke). */
    int32_t slot = 600;
    tr_ck_field_t *f;
    int rc = gore_new_slot(sim, x, y, 0.0f, 0.0f, type, 1.0f, &slot);

    if (rc != TR_TICK_OK)
        return rc;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        tr_ck_value_t *o = &f->value.u.seq.items[slot];
        tr_ck_value_t *p = ck_obj_field(o, "position");
        tr_ck_value_t *v = ck_obj_field(o, "velocity");

        if (p && p->kind == TR_CK_KIND_VEC2) {
            p->u.vec2.x += dpx;
            p->u.vec2.y += dpy;
        }
        ck_set_f32(o, "scale", scale);
        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = (v->u.vec2.x + avx) * mul;
            v->u.vec2.y = (v->u.vec2.y + avy) * mul;
        }
        tr_tick_gore_slot_load(sim, slot);
    }
    return TR_TICK_OK;
}

struct tr_ck_value *tr_npc_gore_obj(tr_tick_sim_t *sim, int32_t slot)
{
    /* Main.gore[slot] in the checkpoint (600 is the shared dummy). */
    tr_ck_field_t *f;
    if (!sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot < 0 || slot >= f->value.n)
        return NULL;
    if (f->value.u.seq.items[slot].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &f->value.u.seq.items[slot];
}

int tr_npc_gore_new_muladd(tr_tick_sim_t *sim, float x, float y, int32_t type,
                           float mul, float dvx, float dvy)
{
    /* NewGore(pos, default, type), then velocity *= mul, += (dvx, dvy). */
    int32_t slot = 600;
    tr_ck_field_t *f;
    int rc = gore_new_slot(sim, x, y, 0.0f, 0.0f, type, 1.0f, &slot);

    if (rc != TR_TICK_OK)
        return rc;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        tr_ck_value_t *v = ck_obj_field(&f->value.u.seq.items[slot], "velocity");

        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = v->u.vec2.x * mul + dvx;
            v->u.vec2.y = v->u.vec2.y * mul + dvy;
        }
        tr_tick_gore_slot_load(sim, slot);
    }
    return TR_TICK_OK;
}

int tr_npc_gore_new_flask(tr_tick_sim_t *sim, float x, float y, int32_t type,
                          float dvx, float dvy)
{
    /* Projectile 501 Kill gore: NewGore(pos, default, type), velocity *= 0.5,
     * += (dvx, dvy), *= 0.5. Projectile.cs 52594-52614. */
    int32_t slot = 600;
    tr_ck_field_t *f;
    int rc = gore_new_slot(sim, x, y, 0.0f, 0.0f, type, 1.0f, &slot);

    if (rc != TR_TICK_OK)
        return rc;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        tr_ck_value_t *v = ck_obj_field(&f->value.u.seq.items[slot], "velocity");

        if (v && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x = (v->u.vec2.x * 0.5f + dvx) * 0.5f;
            v->u.vec2.y = (v->u.vec2.y * 0.5f + dvy) * 0.5f;
        }
        tr_tick_gore_slot_load(sim, slot);
    }
    return TR_TICK_OK;
}

int tr_npc_gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    return gore_new_slot(sim, x, y, vx, vy, type, scale, out_slot);
}

static int gore_new_slot(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                         int32_t type, float scale, int32_t *out_slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    int32_t tx;
    int32_t ty;

    /* Gore.NewGore Gore.cs 1092-1260. From npc-death-events HitEffect.
     * netMode 2 returns 600 before RNG; identity netMode is 0. */
    if (tr_tick_cosmetic_server(sim) || sim->world.game_paused
        || sim->world.world_gen_gen)
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    if (out_slot)
        *out_slot = 600;
    /* Falling leaves (SpecialAI 3): NewGore reads no texture, so abort mode
     * spawns them as full mode does (critters lane, ux-vanity-trees-abort). */
    if (gore_special_ai(type) == 3) {
        /* handled below */
    } else if (type == 825
        || type == 826 || type == 827 || (type >= 910 && type <= 925)
        || (type >= 1113 && type <= 1121)
        || (type >= 1248 && type <= 1255) || type == 1257 || type == 1278
        || (type >= 1202 && type <= 1204)
        || (type >= 706 && type <= 717) || type == 943 || type == 1147
        || (type >= 1160 && type <= 1162)
        || (type >= 907 && type <= 909))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Gore.NewGore extra type=%d Gore.cs 1153",
                                (int)type);
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs 1110");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;

        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    {
        float orig_vx = vx;
        float orig_vy = vy;

        dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
        dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
        vy -= (float)dy * 0.1f;
        vx += (float)dx * 0.1f;
        ck_set_vec2(obj, "velocity", vx, vy);
        if (type >= 570 && type <= 572)
            ck_set_vec2(obj, "velocity", orig_vx, orig_vy);
    }
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    if (type == 16 || type == 17) {
        ck_set_i32(obj, "alpha", 100);
        ck_set_f32(obj, "scale", 0.7f);
        ck_set_f32(obj, "light", 1.0f);
    }
    if ((type == 1201 || type == 1208) && frame && frame->kind == TR_CK_KIND_OBJECT)
        /* Chum gore: new SpriteFrame(1, 4). Gore.cs 1168-1169 (critters lane). */
        ck_set_u8(frame, "RowCount", 4);
    if ((type == 1217 || type == 1218) && frame && frame->kind == TR_CK_KIND_OBJECT)
        /* Maggot / coin gore: new SpriteFrame(1, 3). Gore.cs 1171-1172. */
        ck_set_u8(frame, "RowCount", 3);
    if (type == 1225) {
        /* Lightning bunny sparks. Gore.cs 1174-1181 (textures load in full mode). */
        int32_t gw = 0, gh = 0;

        if (frame && frame->kind == TR_CK_KIND_OBJECT) {
            ck_set_u8(frame, "ColumnCount", 1);
            ck_set_u8(frame, "RowCount", 3);
            ck_set_u8(frame, "_currentColumn", 0);
            ck_set_u8(frame, "_currentRow", 0);
        }
        ck_set_i32(obj, "timeLeft", 10 + tr_rng_next_max(&sim->main_rand, 6, 1176u));
        ck_set_bool(obj, "sticky", 0);
        if (sim->world.ignore_errors || !tr_gore_texture_size(type, &gw, &gh))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Gore.NewGore 1225 without texture Gore.cs 1178");
        ck_set_vec2(obj, "position", x - (float)(gw / 2) * scale, y - (float)gh * scale / 2.0f);
    }
    ck_set_i32(obj, "realType", 0);
    ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
    if (gore_special_ai(type) == 3) {
        /* NewGore SpecialAI 3. Gore.cs 1201-1213. GoreID.Sets.PaintedFallingLeaf
         * is every SpecialAI 3 type. */
        float nvx = ((float)tr_rng_next_double(&sim->main_rand, 1186u) - 0.5f) * 1.0f;
        float nvy = (float)tr_rng_next_double(&sim->main_rand, 1186u)
            * ((float)3.14159265358979323846 * 2.0f);
        uint8_t row;
        ck_set_vec2(obj, "velocity", nvx, nvy);
        row = (uint8_t)tr_rng_next_max(&sim->main_rand, 8, 1191u);
        if (frame && frame->kind == TR_CK_KIND_OBJECT) {
            /* GoreID.Sets.PaintedFallingLeaf (GoreID.TML.cs 25): every
             * SpecialAI 3 type but 1007 / 1008. */
            ck_set_u8(frame, "ColumnCount", (type == 1007 || type == 1008) ? 1 : 32);
            ck_set_u8(frame, "RowCount", 8);
            ck_set_u8(frame, "_currentRow", row);
        }
        ck_set_u8(obj, "frameCounter",
                  (uint8_t)tr_rng_next_max(&sim->main_rand, 8, 1195u));
    }
    if (gore_special_ai(type) == 1) {
        /* Pirate ship sails. Gore.cs 1196-1197. */
        float nvx = ((float)tr_rng_next_double(&sim->main_rand, 1197u) - 0.5f) * 3.0f;
        float nvy = (float)tr_rng_next_double(&sim->main_rand, 1197u)
            * ((float)3.14159265358979323846 * 2.0f);

        ck_set_vec2(obj, "velocity", nvx, nvy);
    }
    if (type >= 411 && type <= 430) {
        /* Gore.cs 1201-1212. TextureAssets.Gore[Type].IsLoaded under the
         * oracle's textures; the size table stands in. */
        int32_t gw = 0, gh = 0, gt = sim->world.gore_gore_time, tl;
        float gvx = 0.0f, gvy = 0.0f;
        int32_t ty2;

        if (!tr_gore_texture_size(type, &gw, &gh))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Gore.NewGore %d without texture Gore.cs 1201",
                                    (int)type);
        ck_set_vec2(obj, "position", x - (float)(gw / 2) * scale, y - (float)gh * scale);
        ck_get_vec2(obj, "velocity", &gvx, &gvy);
        gvy *= (float)tr_rng_next_range(&sim->main_rand, 90, 150, 1204u) * 0.01f;
        gvx *= (float)tr_rng_next_range(&sim->main_rand, 40, 90, 1205u) * 0.01f;
        ck_set_vec2(obj, "velocity", gvx, gvy);
        ty2 = type + tr_rng_next_max(&sim->main_rand, 4, 1206u) * 5;
        ck_set_i32(obj, "type", ty2);
        tl = tr_rng_next_range(&sim->main_rand, gt / 2, gt * 2, 1208u);
        ck_set_i32(obj, "timeLeft", tl);
        ck_set_bool(obj, "sticky", 1);
        if (gt == 0)
            ck_set_i32(obj, "timeLeft", tr_rng_next_range(&sim->main_rand, 150, 600, 1211u));
    }
    /* SpecialAI 4/5 ambient clouds (GoreID.Sets.SpecialAI), Gore.cs 1231-1239. */
    if (gore_special_ai(type) == 4) {
        ck_set_i32(obj, "alpha", 254);
        ck_set_i32(obj, "timeLeft", 300);
    } else if (gore_special_ai(type) == 5) {
        ck_set_i32(obj, "alpha", 254);
        ck_set_i32(obj, "timeLeft", 240);
    }
    /* DeactivateIfOutsideOfWorld. Gore.cs 245-258. */
    tx = tr_f32_to_i32(x) >> 4;
    ty = tr_f32_to_i32(y) >> 4;
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
        || ty >= sim->world.max_tiles_y) {
        ck_set_bool(obj, "active", 0);
        tr_tick_gore_slot_load(sim, num);
        return TR_TICK_OK;
    }
    tr_tick_gore_slot_load(sim, num);
    if (out_slot)
        *out_slot = num;
    return TR_TICK_OK;
}

static int gore_mul_add(tr_tick_sim_t *sim, int32_t slot, float mul, float dvx, float dvy);
static int dust_mul_vel(tr_tick_sim_t *sim, int32_t slot, float mul);
static int dust_set_no_gravity(tr_tick_sim_t *sim, int32_t slot);

static int hit_effect_eoc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          int32_t hit_direction, double dmg)
{
    int i;
    int rc;

    /* VanillaHitEffect type 4 NPC.cs 70863-70883. */
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 150; i++) {
        rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                          0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 2; i++) {
        float vx;
        float vy;

        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70877u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70877u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 2, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70878u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70878u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 7, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70879u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70879u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 9, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70881u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70881u) * 0.2f;
        /* 10 for the Eye, 146 Retinazer, 145 Spazmatism (critters lane). */
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy,
                      npc->type == 125 ? 146 : (npc->type == 126 ? 145 : 10), 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 125 || npc->type == 126) {
        /* NPC.cs 70892-70921 (critters lane). */
        static const float k_dv[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f },
                                          { 1.0f, -1.0f }, { -1.0f, -1.0f } };
        for (i = 0; i < 10; i++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 5; i++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 4; i++) {
            int32_t g = tr_rng_next_range(&sim->main_rand, 61, 64, 70906u);
            int32_t slot = 600;
            rc = gore_new_slot(sim, npc->position.x, npc->position.y, 0.0f, 0.0f, g, 1.0f,
                               &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_mul_add(sim, slot, 0.4f, k_dv[i][0], k_dv[i][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int hit_effect_boc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          int32_t hit_direction, double dmg)
{
    int i;
    int rc;
    static const int32_t gore_ids[] = { 396, 397, 398, 399, 400, 401 };

    /* VanillaHitEffect type 266 NPC.cs 70828-70846. */
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 150; i++) {
        rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                          0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 6; i++) {
        float vx;
        float vy;

        vx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70841u) * 0.2f;
        vy = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 70841u) * 0.2f;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy,
                      gore_ids[i], 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int hit_effect_leech(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction)
{
    int i;
    int rc;

    /* VanillaHitEffect types 117-119 (Leech). NPC.cs 71020-71033. */
    for (i = 0; i < (npc->life > 0 ? 5 : 10); i++) {
        rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->life > 0)
        return TR_TICK_OK;
    return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                    134 + npc->type - 117, npc->scale);
}

static int hit_effect_creeper(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t hit_direction, double dmg)
{
    int i;
    int rc;

    /* VanillaHitEffect type 267 NPC.cs 70848-70860. */
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 20; i++) {
        rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                          0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                    402, 1.0f);
}

static int hit_effect_skeletron(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int32_t hit_direction, double dmg)
{
    int i;
    int rc;

    /* VanillaHitEffect type 35/36 NPC.cs 72654-72677. */
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = dust_new_npc(sim, npc, 26, (float)hit_direction, -1.0f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 150; i++) {
        rc = dust_new_npc(sim, npc, 26, 2.5f * (float)hit_direction, -2.5f,
                          0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 35) {
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 54, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y, 55, 1.0f);
    }
    /* type 36 Skeletron hand. NPC.cs 72673-72676. */
    rc = gore_new(sim, npc->position.x, npc->position.y,
                  npc->velocity.x, npc->velocity.y, 56, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_new(sim, npc->position.x, npc->position.y,
                  npc->velocity.x, npc->velocity.y, 57, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = gore_new(sim, npc->position.x, npc->position.y,
                  npc->velocity.x, npc->velocity.y, 57, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_new(sim, npc->position.x, npc->position.y,
                    npc->velocity.x, npc->velocity.y, 57, 1.0f);
}

static int hit_effect_deerclops(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int32_t hit_direction, double dmg)
{
    /* VanillaHitEffect type 668. NPC.cs 66291-66313 (critters lane). */
    int i;
    int rc;
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float by = npc->position.y + (float)npc->height;
    float vx = npc->velocity.x * 0.6f;
    float vy = npc->velocity.y * 0.6f;
    float sc = npc->scale;

    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 120; i++) {
        int32_t ds = TR_DUST_DUMMY;
        float a, m;
        rc = tr_npc_dust_new(sim, npc->position.x - 15.0f, npc->position.y - 15.0f,
                             npc->width + 30, npc->height + 30, 5, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        /* Utils.NextVector2Circular(4, 4): unit(NextFloat * 2pi) * 4 * NextFloat. */
        a = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 66302u);
        m = (float)tr_rng_next_double(&sim->main_rand, 66302u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (float)cos((double)a) * 4.0f * m,
                                  (float)sin((double)a) * 4.0f * m);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((rc = gore_new(sim, cx + -10.0f, by + 0.0f, vx, vy, 1274, sc)) != TR_TICK_OK) return rc;
    if ((rc = gore_new(sim, cx + 10.0f, by + 0.0f, vx, vy, 1274, sc)) != TR_TICK_OK) return rc;
    if ((rc = gore_new(sim, cx, cy, vx, vy, 1272, sc)) != TR_TICK_OK) return rc;
    if ((rc = gore_new(sim, cx + -10.0f, cy + 0.0f, vx, vy, 1273, sc)) != TR_TICK_OK) return rc;
    if ((rc = gore_new(sim, cx + 10.0f, cy + 0.0f, vx, vy, 1273, sc)) != TR_TICK_OK) return rc;
    if ((rc = gore_new(sim, cx, npc->position.y, vx, vy, 1270, sc)) != TR_TICK_OK) return rc;
    return gore_new(sim, cx, npc->position.y, vx, vy, 1271, sc);
}

static int hit_effect_hungry(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction)
{
    /* VanillaHitEffect types 115/116. NPC.cs 70995-71018 (critters lane). */
    int i;
    int rc;
    int n = 20;

    if (npc->life > 0) {
        n = 5;
    } else if (npc->type == 115 && sim->world.net_mode != 1) {
        int32_t slot = -1;
        rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                        tr_f32_to_i32(npc->position.y + (float)npc->height), 116, 0,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        n = 10;
    }
    for (i = 0; i < n; i++) {
        rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->life > 0 || npc->type == 115)
        return TR_TICK_OK;
    rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                  132, npc->scale);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                    133, npc->scale);
}

static int hit_effect_lava_bat_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     int32_t hit_direction, double dmg)
{
    /* Lava Slime / Hellbat / Lava Bat. NPC.cs 69424-69474 (critters lane). */
    int i;
    int rc;
    int n = 40;
    if (npc->life > 0)
        n = -1;
    for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 80.0 : i < n; i++) {
        int32_t ds = TR_DUST_DUMMY;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 6,
                             (float)(hit_direction * 2), -1.0f, npc->alpha, 0, 0, 0, 0, 1.5f,
                             &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 69428u) != 0) {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (npc->life > 0)
        return TR_TICK_OK;
    return lava_slime_pool(sim, npc);
}

static int lava_slime_pool(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 69440-69468: the expert lava slime 59 (not remix) and the
     * remix + getGoodWorld 151/60 drop a lava pool at their centre tile
     * when it is not solid and dry. The try/catch swallows out-of-world
     * tiles. */
    int expert59 = tr_npc_expert_mode(sim) && npc->type == 59 && sim->world.net_mode != 1
        && !sim->world.remix_world;
    int remix = (npc->type == 151 || npc->type == 60) && sim->world.net_mode != 1
        && sim->world.remix_world && sim->world.get_good_world;
    int pass;

    for (pass = 0; pass < 2; pass++) {
        tr_world_t *w = &sim->ck->world;
        int32_t x, y;
        size_t id;
        int rc;

        if (pass == 0 ? !expert59 : !remix)
            continue;
        x = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
        y = tr_f32_to_i32((npc->position.y + (float)(npc->height / 2)) / 16.0f);
        if (x < 0 || y < 0 || x >= w->width || y >= w->height)
            continue;
        if (tr_player_worldgen_solid_tile(sim, x, y))
            continue;
        id = tr_tile_id(w, x, y);
        if (w->liquid[id].amount != 0)
            continue;
        w->liquid[id].amount = (uint8_t)tr_rng_next_range(&sim->main_rand, 50, 150,
                                                          pass == 0 ? 69445u : 69460u);
        /* lava(true) then honey(false): the liquid type becomes lava. */
        w->liquid[id].flags = (uint8_t)((w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                        | (uint8_t)TR_LIQUID_LAVA);
        rc = tr_world_square_tile_frame(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int hit_effect_king_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t hit_direction, double dmg)
{
    int rc;
    int32_t n;
    int32_t i;
    int32_t slot;

    /* VanillaHitEffect type 50 NPC.cs 69476-69505. Color(0, 80, 255, 100). */
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 300.0; i++) {
            rc = dust_new_npc(sim, npc, 4, (float)hit_direction, -1.0f,
                              175, 0, 80, 255, 100, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 200; i++) {
        rc = dust_new_npc(sim, npc, 4, (float)(2 * hit_direction), -2.0f,
                          175, 0, 80, 255, 100, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = gore_new(sim,
                  npc->position.x + (float)(npc->width / 2) - 40.0f,
                  npc->position.y,
                  npc->velocity.x, npc->velocity.y, 734, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    n = tr_rng_next_max(&sim->main_rand, 4, 69493u) + 4;
    for (i = 0; i < n; i++) {
        int32_t x;
        int32_t y;

        x = tr_f32_to_i32(npc->position.x)
            + tr_rng_next_max(&sim->main_rand, npc->width - 32, 69495u);
        y = tr_f32_to_i32(npc->position.y)
            + tr_rng_next_max(&sim->main_rand, npc->height - 32, 69496u);
        slot = -1;
        rc = tr_npc_new(sim, x, y, 1, npc->who_am_i + 1,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
            continue;
        rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], 1);
        if (rc != TR_TICK_OK)
            return rc;
        sim->npcs[slot].velocity.x =
            (float)tr_rng_next_range(&sim->main_rand, -15, 16, 69499u) * 0.1f;
        sim->npcs[slot].velocity.y =
            (float)tr_rng_next_range(&sim->main_rand, -30, 1, 69500u) * 0.1f;
        sim->npcs[slot].ai[0] =
            (float)(-1000 * tr_rng_next_max(&sim->main_rand, 3, 69501u));
        sim->npcs[slot].ai[1] = 0.0f;
    }
    return TR_TICK_OK;
}

static int player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t player)
{
    /* NPC.PlayerInteraction / ApplyInteraction. NPC.cs 61029-61107. */
    int32_t i;
    int rc;

    if (npc->real_life >= 0
            ? (sim->npcs[npc->real_life].last_interaction == player)
            : (npc->last_interaction == player))
        return TR_TICK_OK;
    if (npc->type == 13 || npc->type == 14 || npc->type == 15) {
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];
            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type == 13 || other->type == 14 || other->type == 15) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->type == 35 || npc->type == 36) {
        int32_t k;
        int32_t n;

        /* NPC.cs 61049-61054. ApplyInteraction on other Skeletron parts. */
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        for (k = 0; k < n && k < 200; k++) {
            tr_tick_npc_t *other = &sim->npcs[k];

            if (k == npc->who_am_i)
                continue;
            if (!other->active || (other->type != 35 && other->type != 36))
                continue;
            if (player < 0 || player >= 256)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "PlayerInteraction player NPC.cs 61096");
            rc = apply_interaction(sim, other, player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->type == 134 || npc->type == 135 || npc->type == 136) {
        /* NPC.cs 61042-61046. Destroyer. */
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];

            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type == 134 || other->type == 135 || other->type == 136) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->type == 113 || npc->type == 114) {
        /* NPC.cs 61056-61060. Wall of Flesh. */
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];

            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type == 113 || other->type == 114) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->type >= 127 && npc->type <= 131) {
        /* NPC.cs 61063-61067. Skeletron Prime. */
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];

            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type >= 127 && other->type <= 131) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->type >= 245 && npc->type <= 249) {
        /* NPC.cs 61070-61074. Golem. */
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];

            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type >= 245 && other->type <= 249) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (npc->type == 396 || npc->type == 397) {
        int32_t idx = (int32_t)npc->ai[3];

        /* NPC.cs 61077. Moon Lord core via ai[3]. */
        if (idx < 0 || idx >= sim->npc_count || idx >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "PlayerInteraction ai[3] NPC.cs 61077");
        if (sim->npcs[idx].active && sim->npcs[idx].type == 398) {
            rc = apply_interaction(sim, &sim->npcs[idx], player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->type == 393 || npc->type == 394) {
        int32_t idx = (int32_t)npc->ai[0];

        /* NPC.cs 61080. Martian Saucer core via ai[0]. */
        if (idx < 0 || idx >= sim->npc_count || idx >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "PlayerInteraction ai[0] NPC.cs 61080");
        if (sim->npcs[idx].active && sim->npcs[idx].type == 395) {
            rc = apply_interaction(sim, &sim->npcs[idx], player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->type == 492) {
        int32_t idx = (int32_t)npc->ai[0];

        /* NPC.cs 61083. Flying Dutchman core via ai[0]. */
        if (idx < 0 || idx >= sim->npc_count || idx >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "PlayerInteraction ai[0] NPC.cs 61083");
        if (sim->npcs[idx].active && sim->npcs[idx].type == 491) {
            rc = apply_interaction(sim, &sim->npcs[idx], player);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->type == 125 || npc->type == 126) {
        /* NPC.cs 61086-61090. Twins. */
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];

            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type == 125 || other->type == 126) {
                rc = apply_interaction(sim, other, player);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return apply_interaction(sim, npc, player);
}

static int dust_mul_vel(tr_tick_sim_t *sim, int32_t slot, float mul)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;

    obj = dust_array_item(sim, slot);
    if (!obj)
        return TR_TICK_OK;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust velocity Dust.cs 165");
    v->u.vec2.x *= mul;
    v->u.vec2.y *= mul;
    return TR_TICK_OK;
}

static int dust_set_no_gravity(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);

    if (!obj)
        return TR_TICK_OK;
    ck_set_bool(obj, "noGravity", 1);
    return TR_TICK_OK;
}

static int dust_set_f32(tr_tick_sim_t *sim, int32_t slot, const char *name, float v)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);

    if (!obj)
        return TR_TICK_OK;
    ck_set_f32(obj, name, v);
    return TR_TICK_OK;
}

static int dust_add_vel(tr_tick_sim_t *sim, int32_t slot, float ax, float ay)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;

    obj = dust_array_item(sim, slot);
    if (!obj)
        return TR_TICK_OK;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust velocity Dust.cs 165");
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return TR_TICK_OK;
}

static int dust_daybreak_post(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;

    /* NewDust returns 6000 when culled; later writes still land. NPC.cs 66147. */
    obj = dust_array_item(sim, slot);
    if (!obj)
        return TR_TICK_OK;
    ck_set_i32(obj, "alpha", 200);
    v = ck_obj_field(obj, "velocity");
    if (v && v->kind == TR_CK_KIND_VEC2) {
        v->u.vec2.x *= 1.4f;
        v->u.vec2.y *= 1.4f;
    }
    v = ck_obj_field(obj, "scale");
    if (v && v->kind == TR_CK_KIND_F32)
        v->u.f32 += (float)tr_rng_next_double(&sim->main_rand, 66151u);
    else
        (void)tr_rng_next_double(&sim->main_rand, 66151u);
    return TR_TICK_OK;
}

static int can_be_reflected(const tr_tick_projectile_t *proj)
{
    /* Projectile.CanBeReflected. Projectile.cs 15978-15988. */
    if (!proj->active || !proj->friendly || proj->hostile || proj->damage <= 0)
        return 0;
    if (proj->type == 728 || proj->type == 955)
        return 1;
    return proj->ai_style == 1 || proj->ai_style == 2 || proj->ai_style == 8
        || proj->ai_style == 21 || proj->ai_style == 24 || proj->ai_style == 28
        || proj->ai_style == 29 || proj->ai_style == 131;
}

static void vec2_normalize_fna(float *x, float *y)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. Zero becomes Inf/NaN. */
    float inv = 1.0f / (float)sqrt((double)((*x * *x) + (*y * *y)));

    *x *= inv;
    *y *= inv;
}

static float vec2_length_fna(float x, float y)
{
    /* Vector2.Length. FNA Vector2.cs 180. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int reflect_projectile(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float vx;
    float vy;
    float ox;
    float oy;
    float dx;
    float dy;
    float want;
    int i;
    int rc;

    /* NPC.ReflectProjectile. NPC.cs 50327-50350.
     * PlaySound is a no-op under dedServ. Dust.NewDust screen-culls. */
    for (i = 0; i < 3; i++) {
        int32_t dslot = TR_DUST_DUMMY;

        rc = dust_new(sim, proj->position, proj->width, proj->height, 31,
                      0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &dslot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_mul_vel(sim, dslot, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->reflected = 1u;
    proj->hostile = 1u;
    proj->friendly = 0u;
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ReflectProjectile owner NPC.cs 50338");
    pl = &sim->players[proj->owner];
    ox = pl->position.x + (float)(pl->width / 2);
    oy = pl->position.y + (float)(pl->height / 2);
    dx = ox - (proj->position.x + (float)(proj->width / 2));
    dy = oy - (proj->position.y + (float)(proj->height / 2));
    /* vector.Normalize(); vector *= oldVelocity.Length(); NPC.cs 50339-50340. */
    vec2_normalize_fna(&dx, &dy);
    want = vec2_length_fna(proj->old_velocity.x, proj->old_velocity.y);
    dx *= want;
    dy *= want;
    vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 50341u);
    vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 50341u);
    /* velocity.Normalize(); *= vector.Length(); += vector * 20f;
     * Normalize(); *= vector.Length(). NPC.cs 50342-50346. */
    /* vector.Length() is re-measured on the scaled vector (critters lane). */
    want = vec2_length_fna(dx, dy);
    vec2_normalize_fna(&vx, &vy);
    vx *= want;
    vy *= want;
    vx += dx * 20.0f;
    vy += dy * 20.0f;
    vec2_normalize_fna(&vx, &vy);
    vx *= want;
    vy *= want;
    proj->velocity.x = vx;
    proj->velocity.y = vy;
    proj->damage /= 2;
    proj->damage /= 2;
    proj->penetrate = 1;
    return TR_TICK_OK;
}

int tr_npc_reflect_projectiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.ReflectProjectiles. NPC.cs 50299-50306. CanReflectProjectile
     * (NPC.cs 50308-50315) is the hitbox intersect; its type-618 branch
     * only computes a rotation, no state change. Main.projectile slots
     * past the active bound are inactive. */
    int32_t ax = tr_f32_to_i32(npc->position.x);
    int32_t ay = tr_f32_to_i32(npc->position.y);
    int32_t i;
    int rc;

    for (i = 0; i < sim->projectile_count; i++) {
        tr_tick_projectile_t *proj = &sim->projectiles[i];
        int32_t bx = tr_f32_to_i32(proj->position.x);
        int32_t by = tr_f32_to_i32(proj->position.y);

        if (!proj->active || !can_be_reflected(proj))
            continue;
        /* Entity.Hitbox is (int)position, width, height.
         * Rectangle.Intersects. */
        if (!(bx < ax + npc->width && ax < bx + proj->width
              && by < ay + npc->height && ay < by + proj->height))
            continue;
        rc = reflect_projectile(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Projectile.perIDStaticNPCImmunity lives in the world-globals binary
 * section (statelog key wg:); look it up in every section. */
static tr_ck_field_t *id_static_field(tr_tick_sim_t *sim)
{
    int32_t k;

    for (k = 0; k < TR_TICK_BIN_SECTION_COUNT; k++) {
        tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[k],
                                         "Projectile.perIDStaticNPCImmunity");

        if (f)
            return f;
    }
    return NULL;
}

static int id_static_can_hit(tr_tick_sim_t *sim, int32_t proj_type,
                             int32_t npc_index)
{
    tr_ck_field_t *f;
    tr_ck_value_t *outer;
    tr_ck_value_t *inner;
    tr_ck_value_t *cell;
    uint32_t stored = 0;

    /* Projectile.IsNPCIndexImmuneToProjectileType. Projectile.cs 508.
     * Missing / zero cells compare as 0 <= GameUpdateCount. */
    if (!sim->ck || proj_type < 0 || npc_index < 0 || npc_index >= 200)
        return 1;
    f = id_static_field(sim);
    if (!f)
        return 1;
    outer = &f->value;
    if (outer->kind != TR_CK_KIND_ARRAY || proj_type >= outer->n)
        return 1;
    inner = &outer->u.seq.items[proj_type];
    if (inner->kind != TR_CK_KIND_ARRAY || npc_index >= inner->n)
        return 1;
    cell = &inner->u.seq.items[npc_index];
    if (cell->kind == TR_CK_KIND_U32)
        stored = cell->u.u32;
    else if (cell->kind == TR_CK_KIND_I32)
        stored = (uint32_t)cell->u.i32;
    else if (cell->kind == TR_CK_KIND_U64)
        stored = (uint32_t)cell->u.u64;
    return stored <= sim->world.game_update_count;
}

static int id_static_set(tr_tick_sim_t *sim, int32_t proj_type,
                         int32_t npc_index, uint32_t value)
{
    tr_ck_field_t *f;
    tr_ck_value_t *outer;
    tr_ck_value_t *inner;
    tr_ck_value_t *cell;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "perIDStaticNPCImmunity missing Projectile.cs 11350");
    f = id_static_field(sim);
    if (!f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented perIDStaticNPCImmunity write Projectile.cs 11350");
    outer = &f->value;
    if (outer->kind != TR_CK_KIND_ARRAY || proj_type < 0
        || proj_type >= outer->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "perIDStaticNPCImmunity type Projectile.cs 11350");
    inner = &outer->u.seq.items[proj_type];
    if (inner->kind != TR_CK_KIND_ARRAY || npc_index < 0
        || npc_index >= inner->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "perIDStaticNPCImmunity npc Projectile.cs 11350");
    cell = &inner->u.seq.items[npc_index];
    if (cell->kind == TR_CK_KIND_U32)
        cell->u.u32 = value;
    else if (cell->kind == TR_CK_KIND_I32)
        cell->u.i32 = (int32_t)value;
    else if (cell->kind == TR_CK_KIND_U64)
        cell->u.u64 = value;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "perIDStaticNPCImmunity cell kind Projectile.cs 11350");
    return TR_TICK_OK;
}

static int lucky_coin_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           int32_t hit_dir)
{
    int32_t type;
    int32_t slot;
    int32_t stack;
    int rc;
    tr_tick_item_t *it;

    /* Projectile.cs 11232-11247. */
    if (tr_rng_next_max(&sim->main_rand, 5, 11232u) != 0)
        return TR_TICK_OK;
    type = 71;
    if (tr_rng_next_max(&sim->main_rand, 10, 11234u) == 0)
        type = 72;
    if (tr_rng_next_max(&sim->main_rand, 100, 11237u) == 0)
        type = 73;
    rc = tr_item_new_item(sim, tr_f32_to_i32(npc->position.x),
                          tr_f32_to_i32(npc->position.y), npc->width,
                          npc->height, type, 1, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    stack = tr_rng_next_range(&sim->main_rand, 1, 11, 11241u);
    if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
        return TR_TICK_OK;
    it = &sim->items[slot];
    it->stack = stack;
    it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -20, 1, 11242u)
        * 0.2f;
    it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, 10, 31, 11243u)
        * 0.2f * (float)hit_dir;
    it->time_left_in_which_the_item_cannot_be_taken_by_enemies = 60;
    return TR_TICK_OK;
}

static void player_clear_buff_type(tr_tick_player_t *pl, int32_t type)
{
    int32_t i;

    /* Player.ClearBuff. Player.cs 3873. */
    if (type == 0)
        return;
    for (i = 0; i < 44; i++) {
        if (pl->buff_type[i] == type)
            tr_player_del_buff(pl, i);
    }
}

/* VanillaHitEffect branches shaped as: living dust loop, return; death dust
 * loop, then a fixed gore list. Dust.NewDust screen-culls before any RNG
 * (Dust.cs 161-165); Gore.NewGore draws two Next calls (Gore.cs 1127). */
enum {
    HFX_DEAD_2 = 0,  /* (2 * hitDirection, -2f) */
    HFX_DEAD_25 = 1, /* (2.5f * hitDirection, -2.5f) */
    HFX_DEAD_1 = 2,  /* (hitDirection, -2f) */
    HFX_DUST_PLAIN = 0,
    HFX_DUST_NPC = 1,   /* alpha, this.color, scale */
    HFX_DUST_GREY = 2,  /* 100, Color(100, 100, 100, 100) */
    HFX_DUST_GHOST = 3, /* as GREY, then noGravity = true */
    HFX_DUST_BLUE = 4,  /* 100, Color(0, 80, 255, 100) */
    HFX_DUST_S11 = 5,   /* 0, default, scale 1.1f */
    HFX_DUST_NOGRAV = 6, /* plain, then noGravity = true */
    HFX_GORE_SCALED = 1,
    HFX_GORE_ZEROVEL = 2, /* velocity * 0f */
    HFX_GORE_ALPHA = 4,   /* Main.gore[n].alpha = npc.alpha */
    HFX_MAX_GORE = 9
};

typedef struct {
    int16_t gore;
    int8_t dx;
    int8_t dy;
    uint8_t flags;
} hfx_gore_t;

typedef struct {
    int16_t type;
    int32_t line;      /* NPC.cs line of the branch */
    uint8_t dust;      /* dust type */
    uint8_t live_mul;  /* dmg / lifeMax * live_mul living dust */
    uint8_t dead_n;    /* death dust count */
    uint8_t dead_kind;
    uint8_t style;
    uint8_t ngore;
    hfx_gore_t g[HFX_MAX_GORE];
} hfx_t;

#define HG(t, x, y) { t, x, y, HFX_GORE_SCALED }
#define HU(t, x, y) { t, x, y, 0 }
#define HZ(t) { t, 0, 0, HFX_GORE_SCALED | HFX_GORE_ZEROVEL }
#define HA(t) { t, 0, 0, HFX_GORE_ALPHA }
#define SCARECROW HG(441, 0, 0), HG(442, 0, 20), HG(443, 0, 20), HG(444, 0, 34), HG(445, 0, 34)
#define ZOMBIE_BODY HU(4, 0, 20), HU(4, 0, 20), HU(5, 0, 34), HU(5, 0, 34)
#define BONES(a, b) HG(a, 0, 20), HG(a, 0, 20), HG(b, 0, 34), HG(b, 0, 34)

static const hfx_t k_hfx[] = {
    /* Demon eyes NPC.cs 70140-70184. */
    { 190, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(249, 0, 0), HG(2, 14, 0) } },
    { 191, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(248, 0, 0), HG(2, 14, 0) } },
    { 192, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(247, 0, 0), HG(2, 14, 0) } },
    { 193, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(252, 0, 0), HG(253, 14, 0) } },
    { 194, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(250, 0, 0), HG(251, 14, 0) } },
    { 317, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(447, 0, 0), HG(448, 14, 0) } },
    /* Giant Tortoise 153, Ice Tortoise 177. NPC.cs 69507-69540 (critters lane). */
    { 153, 69507, 5, 30, 15, HFX_DEAD_2, 0, 4,
      { HU(177, 0, 0), HU(178, 0, 0), HU(179, 0, 0), HU(179, 0, 0) } },
    { 177, 69524, 5, 30, 15, HFX_DEAD_2, 0, 4,
      { HU(234, 0, 0), HU(235, 0, 0), HU(236, 0, 0), HU(236, 0, 0) } },
    { 318, 70140, 5, 100, 50, HFX_DEAD_2, 0, 2, { HG(449, 0, 0), HG(450, 14, 0) } },
    /* Unicorn NPC.cs 71259-71278; spiders and bats 71280-71351 (critters lane). */
    { 86, 71259, 5, 100, 50, HFX_DEAD_25, 0, 7,
      { HU(101, 0, 0), HU(102, 0, 0), HU(103, 0, 0), HU(103, 0, 0), HU(104, 0, 0),
        HU(104, 0, 0), HU(105, 0, 0) } },
    { 155, 71280, 5, 100, 50, HFX_DEAD_25, 0, 3, { HU(181, 0, 0), HU(182, 0, 0), HU(183, 0, 0) } },
    { 329, 71297, 5, 100, 50, HFX_DEAD_25, 0, 3, { HU(485, 0, 0), HU(486, 0, 0), HU(487, 0, 0) } },
    { 163, 71314, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(205, 0, 0), HU(206, 0, 0), HU(206, 0, 0), HU(206, 0, 0), HU(206, 0, 0) } },
    { 238, 71314, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(205, 0, 0), HU(206, 0, 0), HU(206, 0, 0), HU(206, 0, 0), HU(206, 0, 0) } },
    { 164, 71333, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(207, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0) } },
    { 165, 71333, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(207, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0) } },
    /* Zombies NPC.cs 70562-70745. 186/187/590 extras are in hfx_extra. */
    { 3, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 53, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 536, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 590, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 591, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 109, 70562, 5, 100, 50, HFX_DEAD_25, 0, 6,
      { HG(121, 0, 0), BONES(122, 123), HG(120, 0, 46) } },
    /* Lihzahrds NPC.cs 70460-70478. */
    { 198, 70460, 5, 150, 75, HFX_DEAD_2, 0, 6,
      { HG(258, 0, 0), HG(259, 0, 20), HG(259, 0, 20), HG(260, 0, 20), HG(260, 0, 20),
        HG(261, 0, 20) } },
    { 199, 70460, 5, 150, 75, HFX_DEAD_2, 0, 6,
      { HG(258, 0, 0), HG(259, 0, 20), HG(259, 0, 20), HG(260, 0, 20), HG(260, 0, 20),
        HG(261, 0, 20) } },
    { 132, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(154, 0, 0), ZOMBIE_BODY } },
    { 186, 70562, 5, 100, 50, HFX_DEAD_25, 0, 6,
      { HU(241, 0, 0), ZOMBIE_BODY, HU(242, 0, 0) } },
    { 187, 70562, 5, 100, 50, HFX_DEAD_25, 0, 4, { ZOMBIE_BODY } },
    { 189, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(246, 0, 0), ZOMBIE_BODY } },
    { 251, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(372, 0, 0), ZOMBIE_BODY } },
    { 52, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 161, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(191, 0, 0), BONES(192, 193) } },
    { 162, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(194, 0, 0), BONES(195, 196) } },
    { 223, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(309, 0, 0), BONES(310, 311) } },
    { 632, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(1214, 0, 0), BONES(1215, 1216) } },
    { 104, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(117, 0, 0), BONES(118, 119) } },
    /* The 430-436 zombie variants share the arm (70562-70745). */
    { 430, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(3, 0, 0), ZOMBIE_BODY } },
    { 431, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(191, 0, 0), BONES(192, 193) } },
    { 432, 70562, 5, 100, 50, HFX_DEAD_25, 0, 6,
      { HU(241, 0, 0), ZOMBIE_BODY, HU(242, 0, 0) } },
    { 433, 70562, 5, 100, 50, HFX_DEAD_25, 0, 4, { ZOMBIE_BODY } },
    { 434, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(243, 0, 0), BONES(244, 245) } },
    { 435, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(246, 0, 0), ZOMBIE_BODY } },
    { 436, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(262, 0, 0), BONES(263, 264) } },
    /* Blood Zombie / Drippler NPC.cs 70326-70391. 490's two random gores
     * are in hit_effect_table. */
    { 489, 70326, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(722, 0, 0), BONES(723, 724) } },
    { 490, 70374, 5, 100, 50, HFX_DEAD_25, 0, 3,
      { HG(725, 0, 0), HG(726, 0, 0), HG(727, 0, 0) } },
    /* Gnome NPC.cs 69649-69663. */
    { 624, 69649, 5, 20, 10, HFX_DEAD_2, 0, 4,
      { HU(1190, 0, 0), HU(1191, 0, 0), HU(1192, 0, 0), HU(1193, 0, 0) } },
    /* Wall Creeper / Blood Crawler / Jungle Creeper NPC.cs 71333-71389. */
    { 164, 71333, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(207, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0) } },
    { 165, 71333, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(207, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0), HU(208, 0, 0) } },
    { 239, 71352, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(351, 0, 0), HU(352, 0, 0), HU(352, 0, 0), HU(353, 0, 0), HU(353, 0, 0) } },
    { 240, 71352, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(351, 0, 0), HU(352, 0, 0), HU(352, 0, 0), HU(353, 0, 0), HU(353, 0, 0) } },
    { 236, 71371, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(332, 0, 0), HU(333, 0, 0), HU(334, 0, 0), HU(335, 0, 0), HU(335, 0, 0) } },
    { 237, 71371, 18, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(332, 0, 0), HU(333, 0, 0), HU(334, 0, 0), HU(335, 0, 0), HU(335, 0, 0) } },
    /* Ice Golem NPC.cs 68992-69005 (no later branch). */
    { 243, 68992, 161, 150, 200, HFX_DEAD_2, 0, 1, { HG(359, 0, 0) } },
    { 188, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(243, 0, 0), BONES(244, 245) } },
    { 200, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(262, 0, 0), BONES(263, 264) } },
    { 319, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(451, 0, 0), BONES(453, 452) } },
    { 320, 70562, 5, 100, 50, HFX_DEAD_25, 0, 4,
      { HG(454, 0, 0), HG(455, 0, 20), HG(456, 0, 34), HG(456, 0, 34) } },
    { 321, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(457, 0, 0), BONES(458, 459) } },
    { 331, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(488, 0, 0), BONES(489, 490) } },
    { 332, 70562, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(491, 0, 0), BONES(492, 493) } },
    /* Skeletons NPC.cs 72035-72143. */
    { 44, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 45, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 31, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 32, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 294, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 295, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 296, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(42, 0, 0), BONES(43, 44) } },
    { 167, 72035, 26, 50, 20, HFX_DEAD_25, 0, 6,
      { HG(213, 0, 0), HG(214, 0, 0), BONES(43, 212) } },
    { 201, 72035, 26, 50, 20, HFX_DEAD_25, 0, 6,
      { HG(265, 0, 0), HG(267, 0, 0), BONES(43, 44) } },
    { 202, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(268, 0, 0), BONES(43, 44) } },
    { 203, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(269, 0, 0), BONES(43, 266) } },
    { 322, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5,
      { HG(460, 0, 0), HG(461, 0, 20), HG(462, 0, 20), HG(461, 0, 34), HG(462, 0, 34) } },
    { 323, 72035, 26, 50, 20, HFX_DEAD_25, 0, 4,
      { HG(463, 0, 0), HG(465, 0, 20), HG(464, 0, 34), HG(464, 0, 34) } },
    { 324, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(466, 0, 0), BONES(467, 468) } },
    { 481, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(695, 0, 0), BONES(696, 697) } },
    { 77, 72035, 26, 50, 20, HFX_DEAD_25, 0, 6, { HG(42, 0, 0), HG(106, 0, 0), BONES(43, 44) } },
    { 110, 72035, 26, 50, 20, HFX_DEAD_25, 0, 7,
      { HG(42, 0, 0), HG(130, 0, 0), HG(43, 0, 20), HG(43, 0, 20), HG(131, 0, 34),
        HG(44, 0, 34), HG(44, 0, 34) } },
    { 197, 72035, 26, 50, 20, HFX_DEAD_25, 0, 5, { HG(257, 0, 0), BONES(43, 212) } },
    /* Scorpions NPC.cs 69933-69956. */
    { 366, 69933, 203, 20, 10, HFX_DEAD_2, 0, 3, { HU(561, 0, 0), HU(562, 0, 0), HU(563, 0, 0) } },
    { 367, 69933, 203, 20, 10, HFX_DEAD_2, 0, 3, { HU(564, 0, 0), HU(565, 0, 0), HU(566, 0, 0) } },
    /* Bats NPC.cs 69594-69630. */
    { 51, 69594, 5, 30, 15, HFX_DEAD_2, 0, 1, { HU(83, 0, 0) } },
    { 150, 69594, 5, 30, 15, HFX_DEAD_2, 0, 2, { HU(164, 0, 0), HU(165, 0, 0) } },
    { 93, 69594, 5, 30, 15, HFX_DEAD_2, 0, 1, { HU(107, 0, 0) } },
    /* Bound Wizard NPC.cs 71425-71455 (non-shimmer gores). */
    /* Webbed Stylist NPC.cs 71733-71755 (bound, so altTexture 0, no shimmer). */
    { 354, 71733, 5, 100, 50, HFX_DEAD_25, 0, 6,
      { HU(544, 0, 0), HU(543, 0, 0), HU(546, 0, 20), HU(546, 0, 20), HU(545, 0, 34), HU(545, 0, 34) } },
    { 106, 71425, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(127, 0, 0), HU(128, 0, 20), HU(128, 0, 20), HU(129, 0, 34), HU(129, 0, 34) } },
    /* Bound Golfer NPC.cs 71512-71531 (bound, so altTexture 0, no shimmer;
     * critters lane). */
    { 589, 71512, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(1109, 0, 0), HU(1110, 0, 20), HU(1110, 8, 20), HU(1111, 0, 34), HU(1111, 8, 34) } },
    /* Icy Merman NPC.cs 70480-70497. */
    { 206, 70480, 137, 150, 75, HFX_DEAD_2, 0, 5, { HG(273, 0, 0), BONES(274, 275) } },
    /* Penguins NPC.cs 69848-69877. */
    { 148, 69848, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(160, 0, 0), HU(161, 0, 0) } },
    { 149, 69848, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(162, 0, 0), HU(163, 0, 0) } },
    { 168, 69848, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(215, 0, 0), HU(216, 0, 0) } },
    { 470, 69848, 5, 20, 10, HFX_DEAD_2, 0, 3,
      { HU(673, 0, 0), HU(672, 0, 0), HU(674, 0, 0) } },
    /* Corrupt / Crimson bunny and goldfish NPC.cs 70074-70104. */
    { 47, 70074, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(78, 0, 0), HU(79, 0, 0) } },
    { 57, 70074, 5, 20, 10, HFX_DEAD_2, 0, 1, { HU(84, 0, 0) } },
    { 58, 70074, 5, 20, 10, HFX_DEAD_2, 0, 1, { HU(85, 0, 0) } },
    { 464, 70074, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(668, 0, 0), HU(669, 0, 0) } },
    { 465, 70074, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(670, 0, 0), HU(671, 0, 0) } },
    /* Snow Flinx NPC.cs 73153-73166. */
    { 185, 73153, 5, 100, 50, HFX_DEAD_25, 0, 1, { HG(240, 0, 0) } },
    /* Cochineal / Cyan beetle NPC.cs 71035-71060. */
    { 217, 71035, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 2,
      { HG(292, 0, 0), HG(293, 0, 0) } },
    { 218, 71035, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 2,
      { HG(295, 0, 0), HG(296, 0, 0) } },
    /* Goblin army NPC.cs 73040-73108. */
    { 27, 73040, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(632, 0, 0), BONES(633, 634) } },
    { 28, 73040, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(635, 0, 0), BONES(636, 637) } },
    { 29, 73040, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(48, 0, 0), BONES(49, 50) } },
    { 73, 73040, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(629, 0, 0), BONES(630, 631) } },
    { 111, 73040, 5, 100, 50, HFX_DEAD_25, 0, 6,
      { HG(623, 0, 0), HG(624, 0, 20), HG(624, 0, 20), HG(131, 0, 34),
        HG(625, 0, 34), HG(625, 0, 34) } },
    { 471, 73091, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HG(675, 0, 0), HG(676, 0, 20), HG(677, 0, 20), HG(678, 0, 34), HG(678, 0, 34) } },
    /* Lost Girl NPC.cs 70441-70458. */
    { 195, 70441, 5, 150, 75, HFX_DEAD_2, 0, 5, { HG(254, 0, 0), BONES(255, 256) } },
    { 196, 70441, 5, 150, 75, HFX_DEAD_2, 0, 5, { HG(254, 0, 0), BONES(255, 256) } },
    /* Devourer 7-9 NPC.cs 71131-71146 (gore type - 7 + 18, alpha) and World
     * Feeder 98-100 71147-71162 (gore 110, alpha). */
    { 7, 71131, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(18) } },
    { 8, 71131, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(19) } },
    { 9, 71131, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(20) } },
    { 98, 71147, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(110) } },
    { 99, 71147, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(110) } },
    { 100, 71147, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(110) } },
    /* Clinger 101 NPC.cs 71113-71130. */
    { 101, 71113, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 4,
      { HG(110, 0, 0), HG(114, 0, 0), HG(114, 0, 0), HG(115, 0, 0) } },
    /* Tomb Crawler 513-515 (NPC.cs 67027-67041, gore type - 513 + 822),
     * Dune Splicer 510-512 (67042-67056, gore type - 510 + 819) and Eater of
     * Worlds-style 621-623 (67057-67071, dust 5, gore type - 621 + 1187). */
    { 510, 67042, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(819) } },
    { 511, 67042, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(820) } },
    { 512, 67042, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(821) } },
    { 513, 67027, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(822) } },
    { 514, 67027, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(823) } },
    { 515, 67027, 250, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(824) } },
    { 621, 67057, 5, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(1187) } },
    { 622, 67057, 5, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(1188) } },
    { 623, 67057, 5, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 1, { HA(1189) } },
    /* Digger 95-97 NPC.cs 71178-71191: gore type - 95 + 111. */
    { 95, 71178, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(111, 0, 0) } },
    { 96, 71178, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(112, 0, 0) } },
    { 97, 71178, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(113, 0, 0) } },
    /* Bone Serpent 39-41 NPC.cs 72591-72604: dust 26, gore type - 39 + 67. */
    { 39, 72591, 26, 50, 20, HFX_DEAD_25, 0, 1, { HU(67, 0, 0) } },
    { 40, 72591, 26, 50, 20, HFX_DEAD_25, 0, 1, { HU(68, 0, 0) } },
    { 41, 72591, 26, 50, 20, HFX_DEAD_25, 0, 1, { HU(69, 0, 0) } },
    /* Critters NPC.cs 69879-70012: frog 361, birds 362-365, 602/603, 608/609. */
    { 361, 69879, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(551, 0, 0), HU(552, 0, 0) } },
    { 362, 69970, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(555, 0, 0), HU(556, 0, 0), HU(557, 0, 0) } },
    { 363, 69970, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(555, 0, 0), HU(556, 0, 0), HU(557, 0, 0) } },
    { 364, 69970, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(558, 0, 0), HU(559, 0, 0), HU(560, 0, 0) } },
    { 365, 69970, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(558, 0, 0), HU(559, 0, 0), HU(560, 0, 0) } },
    { 602, 69981, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(1150, 0, 0), HU(1151, 0, 0) } },
    { 603, 69981, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(1150, 0, 0), HU(1151, 0, 0) } },
    { 608, 69999, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(1154, 0, 0), HU(1155, 0, 0), HU(1156, 0, 0) } },
    { 609, 69999, 5, 20, 10, HFX_DEAD_2, 0, 3, { HU(1154, 0, 0), HU(1155, 0, 0), HU(1156, 0, 0) } },
    /* Seagull 607 NPC.cs 69917-69931: living dust 45 (hit_effect_table), dead dust 5. */
    { 607, 69917, 5, 20, 10, HFX_DEAD_2, 0, 2, { HU(1152, 0, 0), HU(1153, 0, 0) } },
    /* 611 NPC.cs 69632-69647. */
    { 611, 69632, 5, 30, 15, HFX_DEAD_2, 0, 3, { HU(1164, 0, 0), HU(1164, 0, 0), HU(1165, 0, 0) } },
    /* Gem critters 639-652 NPC.cs 69685-69722. */
    { 639, 69706, 86, 20, 10, HFX_DEAD_2, 0, 1, { HU(1227, 0, 0) } },
    { 640, 69706, 87, 20, 10, HFX_DEAD_2, 0, 1, { HU(1228, 0, 0) } },
    { 641, 69706, 88, 20, 10, HFX_DEAD_2, 0, 1, { HU(1229, 0, 0) } },
    { 642, 69706, 89, 20, 10, HFX_DEAD_2, 0, 1, { HU(1230, 0, 0) } },
    { 643, 69706, 90, 20, 10, HFX_DEAD_2, 0, 1, { HU(1231, 0, 0) } },
    { 644, 69706, 91, 20, 10, HFX_DEAD_2, 0, 1, { HU(1232, 0, 0) } },
    { 645, 69706, 138, 20, 10, HFX_DEAD_2, 0, 1, { HU(1233, 0, 0) } },
    { 646, 69685, 86, 20, 10, HFX_DEAD_2, 0, 2, { HU(1234, 0, 0), HU(1235, 0, 0) } },
    { 647, 69685, 87, 20, 10, HFX_DEAD_2, 0, 2, { HU(1236, 0, 0), HU(1237, 0, 0) } },
    { 648, 69685, 88, 20, 10, HFX_DEAD_2, 0, 2, { HU(1238, 0, 0), HU(1239, 0, 0) } },
    { 649, 69685, 89, 20, 10, HFX_DEAD_2, 0, 2, { HU(1240, 0, 0), HU(1241, 0, 0) } },
    { 650, 69685, 90, 20, 10, HFX_DEAD_2, 0, 2, { HU(1242, 0, 0), HU(1243, 0, 0) } },
    { 651, 69685, 91, 20, 10, HFX_DEAD_2, 0, 2, { HU(1244, 0, 0), HU(1245, 0, 0) } },
    { 652, 69685, 138, 20, 10, HFX_DEAD_2, 0, 2, { HU(1246, 0, 0), HU(1247, 0, 0) } },
    /* Bound Goblin 105 and Bound Mechanic 123 NPC.cs 71425-71473 (no shimmer variant). */
    { 105, 71425, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(124, 0, 0), HU(125, 0, 20), HU(125, 0, 20), HU(126, 0, 34), HU(126, 0, 34) } },
    { 123, 71455, 5, 100, 50, HFX_DEAD_25, 0, 5, { HU(151, 0, 0), HU(152, 0, 20), HU(152, 0, 20), HU(153, 0, 34), HU(153, 0, 34) } },
    /* Giant Worm NPC.cs 71163-71176: gore type - 7 + 18. */
    { 10, 71163, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(21, 0, 0) } },
    { 11, 71163, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(22, 0, 0) } },
    { 12, 71163, 5, 50, 10, HFX_DEAD_25, 0, 1, { HU(23, 0, 0) } },
    /* Servant of Cthulhu NPC.cs 70931-70945. */
    { 5, 70931, 5, 50, 20, HFX_DEAD_2, 0, 2, { HU(6, 0, 0), HU(7, 0, 0) } },
    /* Ghost NPC.cs 72474-72486 (no gore). */
    { 316, 72474, 192, 100, 50, HFX_DEAD_2, HFX_DUST_GHOST, 0, { HU(0, 0, 0) } },
    /* Raven NPC.cs 70294-70308. */
    { 301, 70294, 5, 100, 50, HFX_DEAD_2, 0, 2, { HU(438, 0, 0), HU(439, 14, 0) } },
    /* Umbrella Slime NPC.cs 68977-68990, Slime Masked 68892-68905. */
    { 225, 68977, 4, 100, 50, HFX_DEAD_2, HFX_DUST_BLUE, 1, { HG(314, 0, 0) } },
    { 302, 68892, 192, 100, 50, HFX_DEAD_2, HFX_DUST_GREY, 1, { HG(440, 0, 0) } },
    /* Medusa NPC.cs 73134-73151. */
    { 480, 73134, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(692, 0, 0), BONES(693, 694) } },
    /* Vulture NPC.cs 70277-70292, Antlion 70222-70275. */
    { 61, 70277, 5, 100, 50, HFX_DEAD_2, 0, 3,
      { HU(86, 0, 0), HU(87, 14, 0), HU(88, 14, 0) } },
    { 69, 70222, 250, 100, 50, HFX_DEAD_2, 0, 2, { HU(97, 0, 0), HU(98, 0, 0) } },
    { 580, 70222, 250, 100, 50, HFX_DEAD_2, 0, 4,
      { HU(1094, 0, 0), HU(1095, 0, 0), HU(1096, 0, 0), HU(1097, 0, 0) } },
    { 581, 70222, 250, 100, 50, HFX_DEAD_2, 0, 5,
      { HU(1098, 0, 0), HU(1099, 0, 0), HU(1100, 0, 0), HU(1101, 0, 0), HU(1101, 0, 0) } },
    { 508, 70222, 250, 100, 50, HFX_DEAD_2, 0, 4,
      { HU(811, 0, 0), HU(812, 0, 0), HU(813, 0, 0), HU(814, 0, 0) } },
    { 509, 70222, 250, 100, 50, HFX_DEAD_2, 0, 5,
      { HU(815, 0, 0), HU(816, 0, 0), HU(817, 0, 0), HU(818, 0, 0), HU(818, 0, 0) } },
    /* Butcher / Psycho NPC.cs 68049-68135. */
    { 460, 68049, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HG(643, 0, 0), HG(645, 0, 20), HG(644, 0, 20), HG(646, 0, 34), HG(646, 0, 34) } },
    { 466, 68119, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HG(656, 0, 0), HG(657, 0, 20), HG(659, 0, 20), HG(658, 0, 34), HG(658, 0, 34) } },
    { 468, 68136, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(662, 0, 0), BONES(663, 664) } },
    /* Eclipse fighters NPC.cs 68155-68225. */
    { 469, 68155, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(665, 0, 0), BONES(666, 667) } },
    { 463, 68172, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(653, 0, 0), BONES(654, 655) } },
    { 461, 68189, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(647, 0, 0), BONES(648, 649) } },
    { 462, 68206, 5, 100, 50, HFX_DEAD_25, 0, 5, { HG(650, 0, 0), BONES(651, 652) } },
    /* Swamp Thing NPC.cs 71082-71104. */
    { 166, 71082, 18, 100, 50, HFX_DEAD_1, HFX_DUST_NPC, 3,
      { HG(209, 0, 0), HG(210, 0, 0), HG(211, 0, 0) } },
    /* Pirates NPC.cs 71966-72012. */
    { 212, 71966, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(336, 0, 0), HU(337, 0, 20), HU(337, 0, 20), HU(338, 0, 34), HU(338, 0, 34) } },
    { 213, 71966, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(339, 0, 0), HU(340, 0, 20), HU(340, 0, 20), HU(341, 0, 34), HU(341, 0, 34) } },
    { 214, 71966, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(342, 0, 0), HU(343, 0, 20), HU(343, 0, 20), HU(344, 0, 34), HU(344, 0, 34) } },
    { 215, 71966, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(345, 0, 0), HU(346, 0, 20), HU(346, 0, 20), HU(347, 0, 34), HU(347, 0, 34) } },
    { 216, 71966, 5, 100, 50, HFX_DEAD_25, 0, 5,
      { HU(348, 0, 0), HU(349, 0, 20), HU(349, 0, 20), HU(350, 0, 34), HU(350, 0, 34) } },
    /* Parrot NPC.cs 70310-70323. */
    { 252, 70310, 5, 100, 50, HFX_DEAD_2, 0, 2, { HU(373, 0, 0), HU(374, 0, 0) } },
    /* Harpy NPC.cs 73240-73254. */
    { 48, 73240, 5, 100, 50, HFX_DEAD_2, 0, 2, { HU(80, 0, 0), HU(81, 0, 0) } },
    /* Pumpkin Moon. Scarecrows 305-314 NPC.cs 68784-68800, Pumpking 327
     * 68803-68817, Mourning Wood 325 68820-68834, Mourning Wood's 326
     * splinterling 68866-68876, Poltergeist 330
     * 72474-72486. */
    { 305, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 306, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 307, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 308, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 309, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 310, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 311, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 312, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 313, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 314, 68784, 194, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 5, { SCARECROW } },
    { 327, 68803, 189, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 9,
      { HZ(476), HZ(477), HZ(478), HZ(479), HZ(480), HZ(481), HZ(482), HZ(483), HZ(484) } },
    { 325, 68820, 191, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 7,
      { HZ(469), HZ(470), HZ(471), HZ(472), HZ(473), HZ(474), HZ(475) } },
    { 326, 68866, 191, 100, 60, HFX_DEAD_2, HFX_DUST_S11, 0, { HU(0, 0, 0) } },
    { 330, 72474, 192, 100, 50, HFX_DEAD_2, HFX_DUST_GHOST, 0, { HU(0, 0, 0) } },
    /* Frost Moon. Flocko 352 NPC.cs 68769-68781, Everscream 344 68845-68863,
     * Ice Queen 345 68837-68843, nutcrackers 348/349 70018-70035, Krampus
     * 351 70037-70054, Elf Archer 350 70056-70072, Gingerbread Man 342
     * 70499-70516, zombie elves 338-340 70518-70542, Yeti 343 70544-70560. */
    { 352, 68769, 67, 100, 60, HFX_DEAD_2, HFX_DUST_NOGRAV, 0, { HU(0, 0, 0) } },
    { 344, 68845, 196, 100, 60, HFX_DEAD_2, HFX_DUST_PLAIN, 9,
      { HZ(508), HZ(509), HZ(510), HZ(511), HZ(512), HZ(509), HZ(510), HZ(511), HZ(512) } },
    { 345, 68837, 0, 0, 0, HFX_DEAD_2, HFX_DUST_PLAIN, 5,
      { HZ(513), HZ(514), HZ(514), HZ(515), HZ(516) } },
    { 348, 70018, 5, 20, 10, HFX_DEAD_2, HFX_DUST_PLAIN, 5,
      { HU(528, 0, 0), HU(529, 0, 0), HU(530, 0, 0), HU(531, 0, 0), HU(532, 0, 0) } },
    { 349, 70018, 5, 20, 10, HFX_DEAD_2, HFX_DUST_PLAIN, 5,
      { HU(528, 0, 0), HU(529, 0, 0), HU(530, 0, 0), HU(531, 0, 0), HU(532, 0, 0) } },
    { 351, 70037, 5, 20, 10, HFX_DEAD_2, HFX_DUST_PLAIN, 5,
      { HU(538, 0, 0), HU(539, 0, 0), HU(540, 0, 0), HU(541, 0, 0), HU(542, 0, 0) } },
    { 350, 70056, 5, 20, 10, HFX_DEAD_2, HFX_DUST_PLAIN, 4,
      { HU(533, 0, 0), HU(534, 0, 0), HU(535, 0, 0), HU(536, 0, 0) } },
    { 342, 70499, 0, 100, 50, HFX_DEAD_25, HFX_DUST_PLAIN, 5,
      { HG(500, 0, 0), HG(501, 0, 20), HG(501, 0, 20), HG(502, 0, 34), HG(502, 0, 34) } },
    { 338, 70518, 5, 100, 50, HFX_DEAD_25, HFX_DUST_PLAIN, 4,
      { HG(494, 0, 0), HG(497, 0, 20), HG(498, 0, 20), HG(499, 0, 34) } },
    { 339, 70518, 5, 100, 50, HFX_DEAD_25, HFX_DUST_PLAIN, 4,
      { HG(495, 0, 0), HG(497, 0, 20), HG(498, 0, 20), HG(499, 0, 34) } },
    { 340, 70518, 5, 100, 50, HFX_DEAD_25, HFX_DUST_PLAIN, 4,
      { HG(496, 0, 0), HG(497, 0, 20), HG(498, 0, 20), HG(499, 0, 34) } },
    { 343, 70544, 5, 100, 50, HFX_DEAD_25, HFX_DUST_PLAIN, 4,
      { HG(503, 0, 0), HG(504, 0, 20), HG(505, 0, 20), HG(506, 0, 34) } },
    /* Demon / Voodoo Demon NPC.cs 73256-73270. */
    { 62, 73256, 5, 100, 50, HFX_DEAD_2, 0, 3, { HU(93, 0, 0), HU(94, 0, 0), HU(94, 0, 0) } },
    { 66, 73256, 5, 100, 50, HFX_DEAD_2, 0, 3, { HU(93, 0, 0), HU(94, 0, 0), HU(94, 0, 0) } },
};

#undef HG
#undef HU
#undef HZ
#undef SCARECROW
#undef ZOMBIE_BODY
#undef BONES

static const hfx_t *hfx_find(int32_t type)
{
    size_t i;

    for (i = 0; i < sizeof(k_hfx) / sizeof(k_hfx[0]); i++) {
        if (k_hfx[i].type == type)
            return &k_hfx[i];
    }
    return NULL;
}

static int hfx_dust(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                    const hfx_t *e, float sx, float sy)
{
    int32_t slot = TR_DUST_DUMMY;
    int rc;

    switch (e->style) {
    case HFX_DUST_NPC:
        return dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                        sx, sy, npc->alpha, npc->color.r, npc->color.g,
                        npc->color.b, npc->color.a, npc->scale, &slot);
    case HFX_DUST_GREY:
    case HFX_DUST_GHOST:
        rc = dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                      sx, sy, 100, 100, 100, 100, 100, 1.0f, &slot);
        if (rc != TR_TICK_OK || e->style != HFX_DUST_GHOST)
            return rc;
        return dust_set_no_gravity(sim, slot);
    case HFX_DUST_BLUE:
        return dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                        sx, sy, 100, 0, 80, 255, 100, 1.0f, &slot);
    case HFX_DUST_S11:
        return dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                        sx, sy, 0, 0, 0, 0, 0, 1.1f, &slot);
    case HFX_DUST_NOGRAV:
        rc = dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                      sx, sy, 0, 0, 0, 0, 0, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return dust_set_no_gravity(sim, slot);
    default:
        return dust_new(sim, npc->position, npc->width, npc->height, e->dust,
                        sx, sy, 0, 0, 0, 0, 0, 1.0f, &slot);
    }
}

static int hfx_zombie_blue_dust(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                int32_t type, float sx, float sy)
{
    int32_t slot = TR_DUST_DUMMY;

    /* Dust.NewDust(position, width, 24, ..., 125, Color(0, 80, 255, 100)).
     * NPC.cs 70575-70583 / 70592-70594. */
    return dust_new(sim, npc->position, npc->width, 24, type, sx, sy, 125,
                    0, 80, 255, 100, 1.0f, &slot);
}

/* VanillaHitEffect living-dust group death gores. NPC.cs 69738-69845
 * (critters lane). Gore.NewGore draws Main.rand. */
static int critter_death_gores(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               int32_t hit_direction)
{
    static const struct { int16_t type; int16_t g[4]; } k_gores[] = {
        { 67, { 95, 95, 96, 0 } },
        { 55, { 553, 554, 0, 0 } },
        { 230, { 553, 554, 0, 0 } },
        { 615, { 1198, 1199, 1200, 1200 } },
        { 74, { 100, 0, 0, 0 } },
        { 297, { 431, 0, 0, 0 } },
        { 298, { 432, 0, 0, 0 } },
        { 299, { 433, 0, 0, 0 } },
        { 538, { 897, 0, 0, 0 } },
        { 300, { 434, 0, 0, 0 } },
        { 610, { 1163, 0, 0, 0 } },
        { 626, { 1197, 0, 0, 0 } },
        { 102, { 116, 0, 0, 0 } },
        { 224, { 312, 313, 0, 0 } },
        { 616, { 1166, 1167, 1168, 1168 } },
        { 617, { 1169, 1170, 1171, 1171 } },
        { 625, { 1194, 1195, 1196, 1196 } },
    };
    float px = npc->position.x;
    float py = npc->position.y;
    float vx = npc->velocity.x;
    float vy = npc->velocity.y;
    int32_t t = npc->type;
    size_t k;
    int i;
    int rc;

    if (t == 46 || t == 303 || t == 337 || t == 540) {
        rc = gore_new(sim, px, py, vx, vy, 76, 1.0f);
        if (rc != TR_TICK_OK) return rc;
        rc = gore_new(sim, px, py, vx, vy, 77, 1.0f);
        if (rc != TR_TICK_OK) return rc;
        if (t == 303) {
            for (i = 0; i < 10; i++) {
                rc = dust_new_npc(sim, npc, 193, (float)(2 * hit_direction), -2.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK) return rc;
            }
        }
        if (t == 540)
            return gore_new(sim, px, py, vx, vy, 926, 1.0f);
        return TR_TICK_OK;
    }
    if (t >= 671 && t <= 675) {
        /* Dragonfly gores: one at position, two at Center +-4. */
        static const int16_t k_a[5] = { 1277, 1280, 1282, 1284, 1286 };
        static const int16_t k_b[5] = { 1279, 1281, 1283, 1285, 1287 };
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        rc = gore_new(sim, px, py, vx, vy, k_a[t - 671], 1.0f);
        if (rc != TR_TICK_OK) return rc;
        rc = gore_new(sim, cx + 4.0f, cy, vx, vy, k_b[t - 671], 1.0f);
        if (rc != TR_TICK_OK) return rc;
        return gore_new(sim, cx + -4.0f, cy, vx, vy, k_b[t - 671], 1.0f);
    }
    if (t == 587) {
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK) return rc;
        }
        rc = gore_new(sim, px, py, vx, vy, 1104, 1.0f);
        if (rc != TR_TICK_OK) return rc;
        return gore_new(sim, px, py, vx, vy, 1105, 1.0f);
    }
    for (k = 0; k < sizeof k_gores / sizeof k_gores[0]; k++) {
        if (k_gores[k].type != t)
            continue;
        for (i = 0; i < 4 && k_gores[k].g[i] != 0; i++) {
            rc = gore_new(sim, px, py, vx, vy, k_gores[k].g[i], 1.0f);
            if (rc != TR_TICK_OK) return rc;
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

/* Moon-enemy HitEffect arms that the table cannot express. Headless
 * Horseman 315 NPC.cs 72508-72538, Present Mimic 341 72218-72236, Santa-NK1
 * 346 72833-72877, Elf Copter 347 72799-72831. */
static int moon_gore_kick(tr_tick_sim_t *sim, float x, float y, float vx, float vy, int32_t type,
                          float scale, float mul, float ax, float ay)
{
    int32_t gs = 600;
    float gx = 0.0f, gy = 0.0f;
    int rc = gore_new_slot(sim, x, y, vx, vy, type, scale, &gs);

    if (rc == TR_TICK_OK)
        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx * mul + ax, gy * mul + ay);
    return rc;
}

static int moon_hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                           double dmg, int *handled)
{
    float px = npc->position.x, py = npc->position.y, hd = (float)hit_direction;
    int32_t i, t = npc->type;
    int rc;

    *handled = 0;
    if (t == 315) {
        int32_t n = 20;

        *handled = 1;
        if (npc->life > 0)
            n = -1;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 50.0 : i < n; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 54, 0.0f, 0.0f, 50, 0, 0,
                          0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        rc = moon_gore_kick(sim, px, py - 10.0f, hd, 0.0f, 99, npc->scale, 0.3f, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = moon_gore_kick(sim, px, py + (float)(npc->height / 2) - 15.0f, hd, 0.0f, 99,
                                npc->scale, 0.3f, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = moon_gore_kick(sim, px, py + (float)npc->height - 20.0f, hd, 0.0f, 99,
                                npc->scale, 0.3f, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = moon_gore_kick(sim, px, py, hd, 0.0f, 446, npc->scale, 0.1f, 0.0f, 0.0f);
        return rc;
    }
    if (t == 341) {
        *handled = 1;
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                rc = dust_new_npc(sim, npc, 196, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 20; i++) {
            rc = dust_new_npc(sim, npc, 196, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = moon_gore_kick(sim, px, py - 10.0f, hd, 0.0f, 61, npc->scale, 0.3f, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, px, py + (float)(npc->height / 2) - 10.0f, hd, 0.0f, 62,
                          npc->scale);
        if (rc == TR_TICK_OK)
            rc = moon_gore_kick(sim, px, py + (float)npc->height - 20.0f, hd, 0.0f, 99,
                                npc->scale, 0.3f, 0.0f, 0.0f);
        return rc;
    }
    if (t == 346 || t == 347) {
        static const int16_t k346[6] = { 518, 519, 520, 521, 522, 523 };
        static const int16_t k347[4] = { 524, 525, 526, 527 };
        static const float kx[4] = { 1.0f, -1.0f, 1.0f, -1.0f };
        static const float ky[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
        int32_t ng = t == 346 ? 6 : 4, nd = t == 346 ? 10 : 7, nf = t == 346 ? 5 : 4;
        int32_t nk = t == 346 ? 4 : 2;

        *handled = 1;
        if (npc->life > 0)
            return TR_TICK_OK;
        for (i = 0; i < ng; i++) {
            rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y,
                          t == 346 ? k346[i] : k347[i], 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < nd; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f, 100, 0, 0,
                          0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < nf; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100, 0, 0,
                          0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100, 0, 0,
                          0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < nk; i++) {
            /* Gore.NewGore(position, default, Main.rand.Next(61, 64)), velocity
             * *= 0.4 then +- 1. The 347 pair is (+1, +1) then (-1, -1). */
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, t == 346 ? 72857u : 72821u);
            float ax = t == 346 ? kx[i] : (i == 0 ? 1.0f : -1.0f);
            float ay = t == 346 ? ky[i] : (i == 0 ? 1.0f : -1.0f);

            rc = moon_gore_kick(sim, px, py, 0.0f, 0.0f, gt, 1.0f, 0.4f, ax, ay);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int hit_effect_table(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            int32_t hit_direction, double dmg, int *handled)
{
    const hfx_t *e;
    int32_t i;
    int rc;
    float sx;
    float sy;

    *handled = 0;
    e = hfx_find(npc->type);
    if (!e)
        return TR_TICK_OK;
    *handled = 1;
    if (npc->life > 0) {
        hfx_t e607;

        if (npc->type == 607) {
            /* Seagull living dust is 45. NPC.cs 69919-69921. */
            e607 = *e;
            e607.dust = 45;
            e = &e607;
        }
        for (i = 0; (double)i < dmg / (double)npc->life_max * (double)e->live_mul;
             i++) {
            rc = hfx_dust(sim, npc, e, (float)hit_direction, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 632 && tr_rng_next_max(&sim->main_rand, 5, 70571u) == 0) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 1217, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 186 && tr_rng_next_max(&sim->main_rand, 5, 70568u) == 0) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 242, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 187) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 200.0; i++) {
                rc = hfx_zombie_blue_dust(sim, npc, 4, (float)hit_direction, -1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if ((npc->type == 590 || npc->type == 591) && !npc->wet) {
            for (i = 0; i < 3; i++) {
                rc = hfx_zombie_blue_dust(sim, npc, 6, (float)hit_direction, -1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (e->dead_kind == HFX_DEAD_25) {
        sx = 2.5f * (float)hit_direction;
        sy = -2.5f;
    } else if (e->dead_kind == HFX_DEAD_1) {
        sx = (float)hit_direction;
        sy = -2.0f;
    } else {
        sx = (float)(2 * hit_direction);
        sy = -2.0f;
    }
    for (i = 0; i < (int32_t)e->dead_n; i++) {
        rc = hfx_dust(sim, npc, e, sx, sy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 187 || npc->type == 433) {
        for (i = 0; i < 25; i++) {
            rc = hfx_zombie_blue_dust(sim, npc, 4, (float)hit_direction, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    for (i = 0; i < (int32_t)e->ngore; i++) {
        const hfx_gore_t *g = &e->g[i];
        int32_t gs = 600;

        rc = gore_new_slot(sim, npc->position.x + (float)g->dx,
                           npc->position.y + (float)g->dy,
                           (g->flags & HFX_GORE_ZEROVEL) ? npc->velocity.x * 0.0f : npc->velocity.x,
                           (g->flags & HFX_GORE_ZEROVEL) ? npc->velocity.y * 0.0f : npc->velocity.y,
                           g->gore, (g->flags & HFX_GORE_SCALED) ? npc->scale : 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        if (g->flags & HFX_GORE_ALPHA) {
            tr_ck_value_t *go = tr_npc_gore_obj(sim, gs);
            tr_ck_value_t *ga = go ? ck_obj_field(go, "alpha") : NULL;

            if (ga && ga->kind == TR_CK_KIND_I32)
                ga->u.i32 = npc->alpha;
        }
    }
    if (npc->type == 632 && sim->world.net_mode != 1) {
        /* Maggot Zombie bursts into 2-3 maggots. NPC.cs 70614-70622. */
        int32_t cnt = tr_rng_next_max(&sim->main_rand, 2, 70614u) + 2;

        for (i = 0; i < cnt; i++) {
            float vx = (float)tr_rng_next_range(&sim->main_rand, -10, 10, 70616u) * 0.2f;
            float vy = -3.5f
                - (float)tr_rng_next_range(&sim->main_rand, 5, 10, 70616u) * 0.3f
                - (float)i * 0.5f;
            int32_t ny = tr_f32_to_i32(npc->position.y)
                + tr_rng_next_max(&sim->main_rand, npc->height / 2, 70617u) + 10;
            int32_t ms = 200;

            rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                            ny, 606, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &ms);
            if (rc != TR_TICK_OK)
                return rc;
            if (ms >= 0 && ms < sim->npc_count) {
                sim->npcs[ms].velocity.x = vx;
                sim->npcs[ms].velocity.y = vy;
                sim->npcs[ms].net_update = 1;
            }
        }
    }
    if (npc->type == 490) {
        uint32_t site;

        for (site = 70389u; site <= 70390u; site++) {
            int32_t r = tr_rng_next_max(&sim->main_rand, 3, site);

            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 725 + r, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if ((npc->type == 186 || npc->type == 432) && tr_rng_next_max(&sim->main_rand, 2, 70744u) == 0)
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y, 242, 1.0f);
    return TR_TICK_OK;
}

static void ck_get_vec2(tr_ck_value_t *obj, const char *name, float *x, float *y);

static int gore_tweak(tr_tick_sim_t *sim, int32_t slot, float dvx, float dvy)
{
    /* Main.gore[slot].scale = 1f; velocity += (dvx, dvy). Slot 600 is the
     * spare entry NewGore returns when no slot is free. */
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    tr_ck_value_t *obj;
    float vx;
    float vy;
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore missing NPC.cs 71602");
    if (slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore slot NPC.cs 71602");
    obj = &f->value.u.seq.items[slot];
    ck_set_f32(obj, "scale", 1.0f);
    ck_get_vec2(obj, "velocity", &vx, &vy);
    ck_set_vec2(obj, "velocity", vx + dvx, vy + dvy);
    tr_tick_gore_slot_load(sim, slot);
    return TR_TICK_OK;
}

/* Main.gore[slot].velocity = velocity * mul + (dvx, dvy): the explosion
 * gores of NPC.cs 72776-72796 (critters lane). */
static int gore_mul_add(tr_tick_sim_t *sim, int32_t slot, float mul, float dvx, float dvy)
{
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    tr_ck_value_t *obj;
    float vx;
    float vy;
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore missing NPC.cs 72777");
    if (slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore slot NPC.cs 72777");
    obj = &f->value.u.seq.items[slot];
    ck_get_vec2(obj, "velocity", &vx, &vy);
    vx *= mul;
    vy *= mul;
    ck_set_vec2(obj, "velocity", vx + dvx, vy + dvy);
    tr_tick_gore_slot_load(sim, slot);
    return TR_TICK_OK;
}

/* Color.Lerp (FNA): amount clamped, each channel (int)(a + (b - a) * t),
 * then Color(int) clamps to a byte. */
static uint8_t color_lerp_ch(uint8_t a, uint8_t b, float t)
{
    int32_t v;
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    v = (int32_t)((float)a + ((float)b - (float)a) * t);
    if (v < 0)
        v = 0;
    if (v > 255)
        v = 255;
    return (uint8_t)v;
}

/* NPC.AI_121_QueenSlime_GetDustColor. NPC.cs 33304-33309: two NextFloat
 * draws, (0,160,255) toward a lerp of (200,200,200)->(255,80,255). */
void tr_npc_queen_slime_dust_color(tr_tick_sim_t *sim, uint8_t *r, uint8_t *g, uint8_t *b)
{
    float t1 = (float)tr_rng_next_double(&sim->main_rand, 33307u);
    uint8_t r3 = color_lerp_ch(200, 255, t1);
    uint8_t g3 = color_lerp_ch(200, 80, t1);
    uint8_t b3 = color_lerp_ch(200, 255, t1);
    float t2 = (float)tr_rng_next_double(&sim->main_rand, 33308u);
    *r = color_lerp_ch(0, r3, t2);
    *g = color_lerp_ch(160, g3, t2);
    *b = color_lerp_ch(255, b3, t2);
}

/* Main.hslToRgb. Main.cs 41242-41267 (critters lane). */
static double hfx_hue2rgb(double c, double t1, double t2)
{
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

static uint8_t hfx_round_byte(double x)
{
    /* (byte)Math.Round(x), MidpointRounding.ToEven; x is in [0, 255]. */
    double fl = floor(x), frac = x - fl;
    int32_t n = (int32_t)fl;
    if (frac > 0.5 || (frac == 0.5 && (n % 2) != 0))
        n++;
    return (uint8_t)n;
}

static void hfx_hsl(float hue, float sat, float lum, uint8_t *r, uint8_t *g, uint8_t *b)
{
    double num = (double)hue, num2, t;
    if (sat == 0.0f) {
        *r = *g = *b = hfx_round_byte((double)lum * 255.0);
        return;
    }
    num2 = !((double)lum < 0.5) ? (double)(lum + sat - lum * sat) : (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    *r = hfx_round_byte(hfx_hue2rgb(num + 1.0 / 3.0, t, num2) * 255.0);
    *g = hfx_round_byte(hfx_hue2rgb(num, t, num2) * 255.0);
    *b = hfx_round_byte(hfx_hue2rgb(num - 1.0 / 3.0, t, num2) * 255.0);
}

static void hfx_circular(tr_tick_sim_t *sim, float hw, float hh, uint32_t site,
                         float *ox, float *oy)
{
    /* Utils.NextVector2Circular: NextVector2Unit() * (hw, hh) * NextFloat().
     * Utils.cs 762-763, ToRotationVector2 Utils.cs 964. */
    float ang = 0.0f + ((float)3.14159265358979323846 * 2.0f)
        * (float)tr_rng_next_double(&sim->main_rand, site);
    float ux = (float)cos((double)ang);
    float uy = (float)sin((double)ang);
    float mag = (float)tr_rng_next_double(&sim->main_rand, site);
    *ox = ux * hw * mag;
    *oy = uy * hh * mag;
}

static int balloon_gore(tr_tick_sim_t *sim, float x, float y, int32_t type_base,
                        int32_t type_rand, uint32_t site)
{
    /* NPC.cs 66201-66213: NewGorePerfect(pos, NextVector2Circular(2, 2),
     * type), velocity.Y -= NextFloat(), velocity *= 4. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    float vx, vy, gx, gy;
    int32_t type = type_base;
    int32_t slot = 600;
    int rc;

    hfx_circular(sim, 2.0f, 2.0f, site, &vx, &vy);
    if (type_rand > 0)
        type += tr_rng_next_max(&sim->main_rand, type_rand, site);
    rc = gore_new_perfect_slot(sim, x, y, vx, vy, type, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.gore slot NPC.cs 66203");
    obj = &f->value.u.seq.items[slot];
    ck_get_vec2(obj, "velocity", &gx, &gy);
    gy -= (float)tr_rng_next_double(&sim->main_rand, site);
    ck_set_vec2(obj, "velocity", gx * 4.0f, gy * 4.0f);
    tr_tick_gore_slot_load(sim, slot);
    return TR_TICK_OK;
}

static int windy_balloon_death(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect type 594, life <= 0. NPC.cs 66197-66222. */
    int32_t num5 = 1125 + tr_f32_to_i32(npc->ai[2] - 1.0f) * 3;
    float c = (float)cos((double)npc->rotation);
    float sn = (float)sin((double)npc->rotation);
    /* (-Vector2.UnitY * 50f).RotatedBy(rotation). Utils.cs 966-974. */
    float rx = -0.0f * 50.0f;
    float ry = -1.0f * 50.0f;
    float bx = npc->position.x + (float)(npc->width / 2);
    float by = npc->position.y + (float)npc->height;
    float v6x = bx + (rx * c - ry * sn);
    float v6y = by + (rx * sn + ry * c);
    float ox, oy;
    int32_t m, num;
    int rc;

    for (m = 0; m < 3; m++) {
        hfx_circular(sim, 15.0f, 15.0f, 66202u, &ox, &oy);
        rc = balloon_gore(sim, v6x + ox, v6y + oy, num5, 3, 66203u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    hfx_circular(sim, 5.0f, 5.0f, 66210u, &ox, &oy);
    rc = balloon_gore(sim, v6x + ox, v6y + oy, 1146, 0, 66211u);
    if (rc != TR_TICK_OK)
        return rc;
    /* AI_113_WindyBalloon_GetSlaveNPC. NPC.cs 35898-35915. */
    num = tr_f32_to_i32(npc->ai[3]);
    if (num >= 0 && num < 200 && num < TR_TICK_SIM_NPC_CAP) {
        tr_tick_npc_t *slave = &sim->npcs[num];
        if (!slave->active || slave->type != 1 || slave->ai[0] != -999.0f) {
            npc->ai[3] = -1.0f;
            npc->net_update = 1;
        } else {
            slave->ai[0] = 0.0f;
            slave->position.y -= 10.0f;
            slave->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int slime_balloon_death(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect type 686, life <= 0. NPC.cs 66163-66195. */
    float c = (float)cos((double)npc->rotation);
    float sn = (float)sin((double)npc->rotation);
    float rx = -0.0f * 50.0f;
    float ry = -1.0f * 50.0f;
    float bx = npc->position.x + (float)(npc->width / 2);
    float by = npc->position.y + (float)npc->height;
    float vx = bx + (rx * c - ry * sn);
    float vy = by + (rx * sn + ry * c);
    float ox, oy;
    int32_t k;
    int rc;

    for (k = 0; k < 3; k++) {
        hfx_circular(sim, 15.0f, 15.0f, 66167u, &ox, &oy);
        rc = balloon_gore(sim, vx + ox, vy + oy, 1143, 3, 66168u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    hfx_circular(sim, 5.0f, 5.0f, 66175u, &ox, &oy);
    rc = balloon_gore(sim, vx + ox, vy + oy, 1146, 0, 66176u);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.net_mode != 1) {
        float px = bx + 0.0f, py = by + 48.0f;
        float pvx = npc->velocity.x, pvy = npc->velocity.y;

        rc = tr_npc_transform(sim, npc, 680);
        if (rc != TR_TICK_OK)
            return rc;
        npc->position.x = px;
        npc->position.y = py;
        npc->velocity.x = pvx;
        npc->velocity.y = pvy;
        npc->net_update = 1;
        sim->world.npc_unlocked_slime_purple_spawn = 1;
    }
    return TR_TICK_OK;
}

static int town_pet_death(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Town pet death puff. NPC.cs 71590-71617 (critters lane). */
    static const float k_dv[4][2] = { {1.0f, 1.0f}, {-1.0f, 1.0f}, {1.0f, -1.0f}, {-1.0f, -1.0f} };
    int i;
    int rc;
    for (i = 0; i < 25; i++) {
        int32_t ds = TR_DUST_DUMMY;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 4; i++) {
        int32_t g = tr_rng_next_range(&sim->main_rand, 61, 64, 71601u + 4u * (uint32_t)i);
        int32_t slot = 600;
        rc = gore_new_slot(sim, npc->position.x + (float)(npc->width / 2) - 24.0f,
                           npc->position.y + (float)(npc->height / 2) - 24.0f,
                           0.0f, 0.0f, g, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_tweak(sim, slot, k_dv[i][0], k_dv[i][1]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Lunar-event enemies share one HitEffect shape: a base dust per hit (or
 * dead_n on death) with a chance (1 in `chance`, 1 = always) of a glowing
 * flame dust (noGravity, scale 1.5, fadeIn 1, velocity * 3). NPC.cs
 * 67072-67860 (critters lane). */
static int hfx_lunar_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                          double dmg, int32_t base, int32_t flame, double live_k,
                          int32_t live_chance, int32_t dead_n, int32_t dead_chance,
                          uint32_t site)
{
    int dead = npc->life <= 0;
    int32_t k;
    for (k = 0; dead ? k < dead_n : (double)k < dmg / (double)npc->life_max * live_k; k++) {
        int32_t ds = TR_DUST_DUMMY, chance = dead ? dead_chance : live_chance;
        int rc = dust_new(sim, npc->position, npc->width, npc->height, base,
                          (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (chance == 1 || tr_rng_next_max(&sim->main_rand, chance, site) == 0) {
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, flame, 0.0f, 0.0f, 0, 0, 0,
                          0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

/* Gore list: {type, dy (0/20/38), scaled (npc scale), center (Center and
 * velocity * mul)}. */
typedef struct {
    int16_t type;
    int8_t dy;
    uint8_t scaled;
    float center_vmul; /* 0 = position + (0, dy) and velocity */
} lunar_gore_t;

static int hfx_lunar_gores(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const lunar_gore_t *g,
                           int n)
{
    int k, rc;
    for (k = 0; k < n; k++) {
        if (g[k].center_vmul != 0.0f)
            rc = gore_new(sim, npc->position.x + (float)(npc->width / 2),
                          npc->position.y + (float)(npc->height / 2),
                          npc->velocity.x * g[k].center_vmul, npc->velocity.y * g[k].center_vmul,
                          g[k].type, 1.0f);
        else
            rc = gore_new(sim, npc->position.x, npc->position.y + (float)g[k].dy,
                          npc->velocity.x, npc->velocity.y, g[k].type,
                          g[k].scaled ? npc->scale : 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Dust.NewDust(position, width, height, type) then noGravity, an optional
 * scale and fadeIn (0 = leave), velocity * vmul (1 = leave), noLight. */
static int hfx_glow(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, tr_tick_vec2_t pos, int32_t type,
                    float scale, float fade_in, float vmul, int no_light)
{
    int32_t ds = TR_DUST_DUMMY;
    int rc = dust_new(sim, pos, npc->width, npc->height, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                      &ds);
    if (rc == TR_TICK_OK)
        rc = dust_set_no_gravity(sim, ds);
    if (rc == TR_TICK_OK && scale != 0.0f)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", scale);
    if (rc == TR_TICK_OK && fade_in != 0.0f)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade_in);
    if (rc == TR_TICK_OK && vmul != 1.0f)
        rc = dust_mul_vel(sim, ds, vmul);
    if (rc == TR_TICK_OK && no_light)
        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
    return rc;
}

static int hfx_base(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, tr_tick_vec2_t pos,
                    int32_t type, float sx, float sy, float scale)
{
    int32_t ds = TR_DUST_DUMMY;
    return dust_new(sim, pos, npc->width, npc->height, type, sx, sy, 0, 0, 0, 0, 0, scale, &ds);
}

/* Gore.NewGore at Top (0), Center (1) or position (2) with velocity * mul. */
static int hfx_gore_at(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int where, float mul,
                       int32_t type)
{
    float x = where == 2 ? npc->position.x : npc->position.x + (float)(npc->width / 2);
    float y = where == 1 ? npc->position.y + (float)(npc->height / 2) : npc->position.y;
    return gore_new(sim, x, y, npc->velocity.x * mul, npc->velocity.y * mul, type, 1.0f);
}

static int32_t hfx_count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 2440-2449. */
    int32_t i, n = 0, cap = sim->npc_count < 200 ? sim->npc_count : 200;
    for (i = 0; i < cap; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    return n;
}

static void hfx_unit_y_rbr(tr_tick_sim_t *sim, uint32_t site, float *ox, float *oy)
{
    /* Vector2.UnitY.RotatedByRandom(2pi). Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, site);

    *ox = r.x;
    *oy = r.y;
}

static int hfx_429_portal(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Vortexian death portal 578. NPC.cs 67412-67450 (critters lane). */
    const tr_world_t *w = &sim->ck->world;
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx = npc->position.x + (float)(npc->width / 2), cy = npc->position.y + (float)(npc->height / 2);
    float pcx, pcy, dx, dy;
    int32_t px, py, qx, qy, tries = 0;
    if (npc->target < 0 || npc->target >= sim->player_count || npc->target >= 255)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "HitEffect 429 target NPC.cs 67414");
    pl = &sim->players[npc->target];
    pcx = pl->position.x + (float)(pl->width / 2);
    pcy = pl->position.y + (float)(pl->height / 2);
    px = (int32_t)(cx / 16.0f);
    py = (int32_t)(cy / 16.0f);
    qx = (int32_t)(pcx / 16.0f);
    qy = (int32_t)(pcy / 16.0f);
    dx = pcx - cx;
    dy = pcy - cy;
    if ((float)sqrt((double)(dx * dx + dy * dy)) > 2000.0f)
        return TR_TICK_OK;
    combat_init_cq(sim, &cq);
    while (tries < 100) {
        int32_t x, y, ad;
        size_t id;
        uint32_t b;
        tries++;
        x = tr_rng_next_range(&sim->main_rand, qx - 20, qx + 20 + 1, 67425u);
        ad = x - qx < 0 ? qx - x : x - qx;
        y = tr_rng_next_range(&sim->main_rand, qy - 20, qy - ad + 1, 67426u);
        if (!((y < qy - 7 || y > qy + 7 || x < qx - 7 || x > qx + 7)
              && (y < py - 3 || y > py + 3 || x < px - 3 || x > px + 3)))
            continue;
        if (x < 0 || y < 0 || x >= w->width || y >= w->height)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "HitEffect 429 tile out of world NPC.cs 67427");
        id = tr_tile_id(w, x, y);
        b = w->state[id].bits;
        if ((b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED))
            continue;
        {
            int solid = 0, flag3 = 1, rc;
            int32_t slot = -1;
            if ((w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_LAVA)
                flag3 = 0;
            if (flag3) {
                rc = tr_collision_solid_tiles(&cq, x - 2, x + 2, y - 2, y + 2, &solid);
                if (rc != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SolidTiles NPC.cs 67432");
                if (solid)
                    flag3 = 0;
            }
            if (flag3 && !tr_collision_can_hit_line(&cq, cx, cy, 0, 0, pcx, pcy, 0, 0))
                flag3 = 0;
            if (!flag3)
                continue;
            rc = tr_projectile_new(sim, (float)(x * 16 + 8), (float)(y * 16 + 8), 0.0f, 0.0f, 578,
                                   0, 1.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            return rc;
        }
    }
    return TR_TICK_OK;
}

static int hfx_405_ring(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t k, int dead)
{
    /* Star Cell ring dust. NPC.cs 67597-67628 (critters lane). */
    int32_t num166 = npc->width / 4, ds = TR_DUST_DUMMY;
    float cx = npc->position.x + (float)(npc->width / 2), cy = npc->position.y + (float)(npc->height / 2);
    float dpx, dpy, dvx, dvy, nx, ny, inv;
    tr_tick_vec2_t p;
    int rc;
    (void)tr_rng_next_double(&sim->main_rand, 67598u);
    (void)tr_rng_next_range(&sim->main_rand, 24, 41, 67598u);
    p.x = cx - 1.0f * (float)num166;
    p.y = cy - 1.0f * (float)num166;
    rc = dust_new(sim, p, num166 * 2, num166 * 2, 229, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
    if (rc != TR_TICK_OK)
        return rc;
    nx = dpx - cx;
    ny = dpy - cy;
    inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));
    nx *= inv;
    ny *= inv;
    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + nx * (float)num166 * npc->scale - 4.0f,
                              cy + ny * (float)num166 * npc->scale - 4.0f);
    if (rc != TR_TICK_OK)
        return rc;
    if (k < 30) {
        float len = (float)sqrt((double)(dvx * dvx + dvy * dvy));
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * len * 2.0f, ny * len * 2.0f);
    } else {
        float r = (float)tr_rng_next_range(&sim->main_rand, 45, 91, 67604u);
        /* FNA Vector2 / float multiplies by 1 / divider. */
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 2.0f * nx * r * (1.0f / 10.0f),
                                  2.0f * ny * r * (1.0f / 10.0f));
    }
    if (rc == TR_TICK_OK)
        rc = dust_set_no_gravity(sim, ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", dead ? 0.7f
                                 : 0.7f + (float)tr_rng_next_double(&sim->main_rand, 67607u));
    return rc;
}

/* Vortex, nebula and stardust enemies. NPC.cs 67305-67860 (critters lane).
 * Returns 1 in *handled when the type is one of them. */
static int hit_effect_lunar2(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                             double dmg, int *handled)
{
    int32_t t = npc->type, k;
    int dead = npc->life <= 0;
    tr_tick_vec2_t pos = npc->position;
    float hd = (float)hit_direction;
    int rc = TR_TICK_OK;
    static const lunar_gore_t g429[5] = { { 808, 0, 1, 0 }, { 809, 20, 1, 0 }, { 809, 20, 1, 0 },
                                          { 810, 34, 1, 0 }, { 810, 34, 1, 0 } };
    static const lunar_gore_t g424[5] = { { 793, 0, 1, 0 }, { 794, 20, 1, 0 }, { 794, 20, 1, 0 },
                                          { 795, 34, 1, 0 }, { 795, 34, 1, 0 } };
    static const lunar_gore_t g411[5] = { { 772, 0, 1, 0 }, { 773, 20, 1, 0 }, { 773, 20, 1, 0 },
                                          { 774, 34, 1, 0 }, { 774, 34, 1, 0 } };

    *handled = 1;
    switch (t) {
    case 426:
        if (!dead)
            return hfx_lunar_dust(sim, npc, hit_direction, dmg, 241, 229, 50.0, 4, 0, 1, 67309u);
        for (k = 0; k < 20 && rc == TR_TICK_OK; k++)
            rc = hfx_base(sim, npc, pos, 241, hd, -1.0f, 1.0f);
        for (k = 0; k < 30 && rc == TR_TICK_OK; k++) {
            static const int32_t pick[3] = { 229, 240, 161 };
            int32_t dt = pick[tr_rng_next_max(&sim->main_rand, 3, 67326u)];
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, pos, npc->width, npc->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                          &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand, 67329u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        }
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 0, 0.7f, 799);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, 800);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 801);
        if (rc != TR_TICK_OK || sim->world.net_mode == 1)
            return rc;
        if (hfx_count_npcs(sim, 428) + hfx_count_npcs(sim, 427) + hfx_count_npcs(sim, 426) * 3
            < 20) {
            /* NPC.cs 67338-67347. */
            for (k = 0; k < 3; k++) {
                float vx, vy, n;
                int32_t slot = -1;
                rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                (int32_t)(npc->position.y + (float)(npc->height / 2)), 428,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                hfx_unit_y_rbr(sim, 67344u, &vx, &vy);
                n = (float)tr_rng_next_range(&sim->main_rand, 3, 6, 67344u);
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].velocity.x = -vx * n - 0.0f * 2.0f;
                    sim->npcs[slot].velocity.y = -vy * n - 1.0f * 2.0f;
                    sim->npcs[slot].net_update = 1;
                }
            }
        }
        return TR_TICK_OK;
    case 427:
        if (!dead)
            return hfx_lunar_dust(sim, npc, hit_direction, dmg, 241, 229, 20.0, 2, 0, 1, 67353u);
        for (k = 0; k < 10 && rc == TR_TICK_OK; k++)
            rc = hfx_base(sim, npc, pos, 241, hd, -1.0f, 1.0f);
        for (k = 0; k < 20 && rc == TR_TICK_OK; k++) {
            static const int32_t pick[3] = { 229, 229, 240 };
            int32_t dt = pick[tr_rng_next_max(&sim->main_rand, 3, 67369u)];
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, pos, npc->width, npc->height, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                          &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.25f + (float)tr_rng_next_double(&sim->main_rand, 67372u));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.25f);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        }
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, 802);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 803);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 804);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, 805);
        return rc;
    case 429:
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 241, 229, 20.0, 4, 20, 3, 67387u);
        if (rc != TR_TICK_OK || !dead)
            return rc;
        rc = hfx_lunar_gores(sim, npc, g429, 5);
        if (rc != TR_TICK_OK || sim->world.net_mode == 1)
            return rc;
        return hfx_429_portal(sim, npc);
    case 425:
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 241, 229, 20.0, 4, 20, 3, 67455u);
        if (rc != TR_TICK_OK || !dead)
            return rc;
        {
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            static const lunar_gore_t g425[5] = { { 798, 20, 1, 0 }, { 809, 20, 1, 0 },
                                                  { 809, 20, 1, 0 }, { 810, 34, 1, 0 },
                                                  { 810, 34, 1, 0 } };
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, 796, npc->scale);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, cx, cy, npc->velocity.x, npc->velocity.y, 797, npc->scale);
            if (rc == TR_TICK_OK)
                rc = hfx_lunar_gores(sim, npc, g425, 5);
        }
        return rc;
    case 428:
        if (!dead) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 20.0 && rc == TR_TICK_OK; k++)
                rc = hfx_base(sim, npc, pos, 241, hd, -1.0f, 1.0f);
            return rc;
        }
        for (k = 0; k < 10 && rc == TR_TICK_OK; k++) {
            rc = hfx_base(sim, npc, pos, 241, hd, -1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = hfx_base(sim, npc, pos,
                              tr_rng_next_max(&sim->main_rand, 2, 67502u) == 0 ? 229 : 240, 0.0f,
                              0.0f, 1.0f);
        }
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 2, 0.8f, 806);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 2, 0.8f, 807);
        return rc;
    case 424:
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 249, 242, 20.0, 4, 20, 3, 67514u);
        if (rc != TR_TICK_OK || !dead)
            return rc;
        return hfx_lunar_gores(sim, npc, g424, 5);
    case 423:
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 249, 242, 50.0, 4, 20, 1, 67547u);
        if (rc != TR_TICK_OK || !dead)
            return rc;
        rc = hfx_gore_at(sim, npc, 1, 0.8f, 790);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, 791);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 792);
        return rc;
    case 421:
    case 420:
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 249, 242, 20.0, 2, 10, 1,
                            t == 421 ? 67575u : 67601u);
        if (rc != TR_TICK_OK || !dead)
            return rc;
        rc = hfx_gore_at(sim, npc, 1, 0.8f, t == 421 ? 785 : 782);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, t == 421 ? 786 : 783);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, t == 421 ? 787 : 784);
        return rc;
    case 405:
    case 406:
        if (!dead) {
            for (k = 0; (double)k < 10.0 + dmg / 10.0 && rc == TR_TICK_OK; k++)
                rc = hfx_405_ring(sim, npc, k, 0);
            return rc;
        }
        for (k = 0; k < 60 && rc == TR_TICK_OK; k++)
            rc = hfx_405_ring(sim, npc, k, 1);
        if (rc != TR_TICK_OK || t != 405)
            return rc;
        {
            /* Star Cell splits. NPC.cs 67630-67646. */
            int32_t n = hfx_count_npcs(sim, 406) + hfx_count_npcs(sim, 405), m = 4;
            if (n >= 4)
                m = 3;
            if (n >= 7)
                m = 2;
            if (n >= 10)
                m = 1;
            for (k = 0; k < m; k++) {
                float vx, vy, f;
                int32_t slot = -1;
                hfx_unit_y_rbr(sim, 67642u, &vx, &vy);
                f = 3.0f + (float)tr_rng_next_double(&sim->main_rand, 67642u) * 4.0f;
                rc = tr_npc_new(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)),
                                (int32_t)(npc->position.y + (float)npc->height), 406,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].velocity.x = vx * f;
                    sim->npcs[slot].velocity.y = vy * f;
                }
            }
        }
        return TR_TICK_OK;
    case 409:
    case 410:
    case 411: {
        double lk = t == 409 ? 50.0 : (t == 410 ? 10.0 : 20.0);
        if (!dead) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * lk && rc == TR_TICK_OK; k++) {
                rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 1.0f);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 4, 67652u) == 0)
                    rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 1.0f, 0);
            }
            return rc;
        }
        for (k = 0; k < (t == 410 ? 5 : 20) && rc == TR_TICK_OK; k++) {
            rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 1.0f);
            if (rc != TR_TICK_OK)
                break;
            if (t == 411) {
                if (tr_rng_next_max(&sim->main_rand, 2, 67764u) == 0)
                    rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 1.0f, 0);
            } else {
                rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 3.0f, 0);
            }
        }
        if (rc != TR_TICK_OK || t == 410)
            return rc;
        if (t == 411)
            return hfx_lunar_gores(sim, npc, g411, 5);
        rc = hfx_gore_at(sim, npc, 1, 0.8f, 775);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.8f, 776);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 777);
        return rc;
    }
    case 407:
        if (!dead) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 50.0 && rc == TR_TICK_OK; k++) {
                rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 0.75f);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 67700u) == 0)
                    rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 1.0f, 0);
            }
            return rc;
        }
        for (k = 0; k < 20 && rc == TR_TICK_OK; k++) {
            if (tr_rng_next_max(&sim->main_rand, 3, 67708u) != 0)
                rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 3.0f, 0);
        }
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 0, 0.8f, 778);
        if (rc == TR_TICK_OK)
            rc = hfx_gore_at(sim, npc, 0, 0.8f, 779);
        for (k = 0; k < 2 && rc == TR_TICK_OK; k++) {
            rc = hfx_gore_at(sim, npc, 1, 0.9f, 780);
            if (rc == TR_TICK_OK)
                rc = hfx_gore_at(sim, npc, 1, 0.9f, 781);
        }
        return rc;
    case 396:
    case 397:
    case 400:
    case 401:
        /* Moon Lord head, hands, True Eye and Leech Clot: no arm. */
        return TR_TICK_OK;
    case 398:
        /* Moon Lord core: only the death drama pieces. NPC.cs 66984-66985. */
        /* ThrowPieces seeds its own UnifiedRandom. NPC.cs 66984-66985. */
        if (dmg == 1337.0 && sim->world.net_mode != 2)
            return tr_npc_moonlord_throw_pieces(
                sim, npc->position.x + (float)(npc->width / 2),
                npc->position.y + (float)(npc->height / 2),
                tr_rng_next_max(&sim->main_rand, 100, 66985u));
        return TR_TICK_OK;
    case 422:
    case 493:
    case 507:
    case 517:
        /* Celestial pillars have no VanillaHitEffect arm (NPC.cs
         * 66064-73289); their death runs from AI_094. */
        return TR_TICK_OK;
    case 402: {
        /* Milkyway Weaver and its oldPos trail. NPC.cs 67724-67770. */
        int32_t slot = (int32_t)(npc - sim->npcs), n = tr_npc_sets_trail_cache_length(402), j, m;
        if (!dead) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 3.0 && rc == TR_TICK_OK; k++) {
                if (tr_rng_next_max(&sim->main_rand, 3, 67728u) == 0)
                    rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 0.75f);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 67731u) == 0)
                    rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 1.0f, 0);
                for (j = 0; j < n && rc == TR_TICK_OK; j++) {
                    tr_tick_vec2_t op;
                    if (tr_rng_next_max(&sim->main_rand, 4, 67737u) != 0)
                        continue;
                    if (tr_npc_old_pos_at(sim, slot, j, &op.x, &op.y) != 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "NPC.oldPos[%d] NPC.cs 67738",
                                                (int)j);
                    if (op.x == 0.0f && op.y == 0.0f)
                        break;
                    if (tr_rng_next_max(&sim->main_rand, 3, 67741u) == 0)
                        rc = hfx_base(sim, npc, op, 17, hd, -1.0f, 0.75f);
                    if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 67744u) == 0)
                        rc = hfx_glow(sim, npc, op, 229, 0.0f, 0.0f, 1.0f, 0);
                }
            }
            return rc;
        }
        for (k = 0; k < 5 && rc == TR_TICK_OK; k++) {
            if (tr_rng_next_max(&sim->main_rand, 3, 67753u) == 0)
                rc = hfx_base(sim, npc, pos, 17, hd, -1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = hfx_glow(sim, npc, pos, 229, 0.0f, 0.0f, 3.0f, 0);
        }
        for (j = 0; j < n && rc == TR_TICK_OK; j++) {
            tr_tick_vec2_t op;
            if (tr_rng_next_max(&sim->main_rand, 4, 67762u) != 0)
                continue;
            if (tr_npc_old_pos_at(sim, slot, j, &op.x, &op.y) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "NPC.oldPos[%d] NPC.cs 67765",
                                        (int)j);
            if (op.x == 0.0f && op.y == 0.0f)
                break;
            for (m = 0; m < 2 && rc == TR_TICK_OK; m++) {
                if (tr_rng_next_max(&sim->main_rand, 3, 67769u) == 0)
                    rc = hfx_base(sim, npc, op, 17, hd, -1.0f, 1.0f);
                if (rc == TR_TICK_OK)
                    rc = hfx_glow(sim, npc, op, 229, 0.0f, 0.0f, 3.0f, 0);
            }
        }
        return rc;
    }
    default:
        break;
    }
    *handled = 0;
    return TR_TICK_OK;
}

/* Main.gore[slot]: alpha = 100, velocity = Transform((len, 0), RotationZ(r))
 * with r = (float)(NextDouble * 2pi). NPC.cs 67879-67883 / 67914-67917. */
static int gore_spin(tr_tick_sim_t *sim, int32_t slot, float len, uint32_t site)
{
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    float r = (float)(tr_rng_next_double(&sim->main_rand, site) * 6.2831854820251465);
    float c = (float)cos((double)r), sn = (float)sin((double)r);

    if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
        tr_ck_value_t *obj = &f->value.u.seq.items[slot];

        ck_set_i32(obj, "alpha", 100);
        ck_set_vec2(obj, "velocity", len * c, len * sn);
        tr_tick_gore_slot_load(sim, slot);
    }
    return TR_TICK_OK;
}

/* Flying Dutchman 491 and its cannons 492 death visuals. NPC.cs 67847-67920. */
static int hit_effect_dutchman(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t k, j;
    int rc;
    float w = (float)npc->width;

    if (npc->life > 0)
        return TR_TICK_OK;
    if (npc->type == 492) {
        for (k = 0; k < 7; k++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f,
                          100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 10; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 67914u);
            int32_t gs = 600;

            rc = gore_new_slot(sim, npc->position.x, npc->position.y, 0.0f, 0.0f, gt, 1.0f,
                               &gs);
            if (rc == TR_TICK_OK)
                rc = gore_spin(sim, gs, 1.0f, 67917u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    {
        float v21x = npc->position.x + (float)(npc->width / 2) - 60.0f;
        float v21y = npc->position.y + (float)(npc->height / 2) - 60.0f;
        double rot = (double)npc->rotation;
        float bx = npc->sprite_direction != 1 ? 1.0f : -1.0f;
        float v22x = (float)((double)bx * cos(rot));
        float v22y = (float)((double)bx * sin(rot));
        float vx = npc->velocity.x, vy = npc->velocity.y, sc = npc->scale;
        static const int32_t k_wreck[3] = { 860, 892, 893 };
        static const float k_rf[5] = { 0.35f, 0.15f, -0.35f, -0.15f, -0.15f };
        static const float k_ry[5] = { 200.0f, 200.0f, 200.0f, 300.0f, 300.0f };

#define DG(m, dy, t)                                                              \
    do {                                                                          \
        rc = gore_new_slot(sim, v21x + v22x * (m), v21y + v22y * (m) - (dy), vx, vy, \
                           (t), sc, NULL);                                        \
        if (rc != TR_TICK_OK)                                                     \
            return rc;                                                            \
    } while (0)
        /* NPC.cs 67848-67856. */
        DG((float)(npc->width / 2), 0.0f, 858);
        DG((float)(npc->width / 3), 0.0f, 857);
        for (k = -1; k < 2; k++) {
            DG(w * (0.45f + (float)k * 0.1f), 0.0f, 859);
            DG(w * (0.4f + (float)k * 0.1f), 0.0f, 859);
            DG(w * (0.35f + (float)k * 0.1f), 0.0f, 859);
        }
        /* NPC.cs 67858-67864: RandomVector2 (two NextDouble) then SelectRandom. */
        for (k = -1; k < 2; k++) {
            for (j = 0; j < 5; j++) {
                float rx = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 67859u) - 40.0f;
                float ry = 80.0f * (float)tr_rng_next_double(&sim->main_rand, 67859u) - 40.0f;
                int32_t gt = k_wreck[tr_rng_next_max(&sim->main_rand, 3, 67859u)];

                rc = gore_new_slot(sim, v21x + v22x * (w * k_rf[j]) - 0.0f + rx,
                                   v21y + v22y * (w * k_rf[j]) - k_ry[j] + ry, vx, vy, gt,
                                   sc, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* NPC.cs 67866-67869. */
        for (k = 0; k < 2; k++) {
            float dy = (float)(160 + 60 * k);

            DG(w * 0.15f, dy, 855);
            DG(w * -0.15f, dy, 855);
        }
        /* NPC.cs 67871-67875. */
        for (k = -1; k < 2; k++) {
            float dy = (float)(20 + 40 * k);

            DG(w * (0.25f + (float)k * 0.1f), dy, 854);
            DG(w * (-0.45f + (float)k * 0.1f), dy, 853);
            DG(w * (0.05f + (float)k * 0.1f), dy, 856);
        }
#undef DG
        /* NPC.cs 67877-67884. */
        for (k = 0; k < 30; k++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 861, 863, 67878u);
            int32_t gs = 600;
            float px, py;

            rc = gore_new_slot(sim, v21x, v21y, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = gore_spin(sim, gs, 4.0f, 67882u);
            if (rc != TR_TICK_OK)
                return rc;
            px = npc->position.x - 20.0f
                + ((float)npc->width + 40.0f)
                    * (float)tr_rng_next_double(&sim->main_rand, 67883u);
            py = npc->position.y - 240.0f
                + (float)(npc->height + 240 - 20)
                    * (float)tr_rng_next_double(&sim->main_rand, 67883u);
            {
                tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");

                if (f && f->value.kind == TR_CK_KIND_ARRAY && gs >= 0 && gs < f->value.n) {
                    ck_set_vec2(&f->value.u.seq.items[gs], "position", px, py);
                    tr_tick_gore_slot_load(sim, gs);
                }
            }
        }
        /* NPC.cs 67886-67895. */
        for (k = 0; k < 120; k++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 4.0f, 4.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* NPC.cs 67897-67902: four fireballs 594. */
        if (sim->world.net_mode != 1) {
            for (k = 0; k < 4; k++) {
                float a = (float)(k < 2 ? 1 : -1)
                    * (3.14159265358979323846f / 8.0f
                       + 3.14159265358979323846f / 4.0f * (float)tr_rng_next_double(&sim->main_rand, 67899u));
                float y0 = -(float)tr_rng_next_double(&sim->main_rand, 67900u) * 0.5f - 0.5f;
                float c = (float)cos((double)a), sn = (float)sin((double)a);
                float fx = (0.0f * c - y0 * sn) * 6.0f;
                float fy = (0.0f * sn + y0 * c) * 6.0f;
                int32_t ps = 1000;

                rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                       npc->position.y + (float)(npc->height / 2), fx, fy,
                                       594, 0, 0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                       &ps);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, ps);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static int daybreak_death(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int i;
    int rc;
    static const int32_t k_daybreak_dust[3] = { 6, 259, 158 };

    /* VanillaHitEffect daybreak. NPC.cs 66142-66160. */
    for (i = 0; i < 20; i++) {
        int32_t idx = tr_rng_next_max(&sim->main_rand, 3, 66145u);
        int32_t dslot = TR_DUST_DUMMY;
        int32_t dtype;

        if (idx < 0 || idx > 2)
            idx = 0;
        dtype = k_daybreak_dust[idx];
        rc = dust_new(sim, npc->position, npc->width, npc->height, dtype,
                      0.0f, -2.5f, 0, 0, 0, 0, 0, 1.0f, &dslot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_daybreak_post(sim, dslot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.net_mode != 1) {
        int32_t j;
        int32_t n;
        float cx;
        float cy;

        cx = npc->position.x + (float)(npc->width / 2);
        cy = npc->position.y + (float)(npc->height / 2);
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        for (j = 0; j < n && j < 200; j++) {
            tr_tick_npc_t *other = &sim->npcs[j];
            float ox;
            float oy;
            float dx;
            float dy;

            if (!other->active || other->buff_immune[189]
                || other->dont_take_damage || other->life_max <= 5
                || other->friendly || other->town_npc)
                continue;
            ox = other->position.x + (float)(other->width / 2);
            oy = other->position.y + (float)(other->height / 2);
            dx = cx - ox;
            dy = cy - oy;
            if (dx * dx + dy * dy >= 100.0f * 100.0f)
                continue;
            rc = npc_add_buff(sim, other, 189, 300);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int party_hat_gore(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect NPC.cs 66069-66140: a town NPC dying in its party
     * hat drops its head gore and the hat gore. NPC.UsesPartyHat NPC.cs 50480-50501,
     * NPC.GetPartyHatColor NPC.cs 50504-50522, GetPartyHatGore NPC.TML.cs 178-199. */
    static const struct { int16_t type, gore, shimmer; } k_hat[] = {
        { 38, 927, 1298 }, { 207, 928, 1305 }, { 17, 929, 1321 }, { 18, 930, 1325 },
        { 227, 931, 1331 }, { 229, 932, -1 }, { 142, 933, 1339 }, { 453, 934, 1343 },
        { 178, 935, 1348 }, { 353, 936, 1351 }, { 368, 937, 1363 }, { 108, 938, 1373 },
        { 588, 1112, 1311 }
    };
    int uses, shimmer, k, rc;
    int32_t g, num, num2, len, first;

    if (!npc->town_npc || npc->life > 0)
        return TR_TICK_OK;
    if (npc->type == 441 || npc->type == 37 || npc->type == 633)
        return TR_TICK_OK;
    if (npc->type == 20 && npc->town_npc_variation_index == 1)
        return TR_TICK_OK;
    if (npc->force_party_hat_on)
        uses = 1;
    else if (npc->is_a_bestiary_icon_dummy)
        uses = 0;
    else
        uses = npc->frame.h > 0 && npc->town_npc
            && (sim->world.birthday_party_genuine_party
                || sim->world.birthday_party_manual_party);
    if (!uses)
        return TR_TICK_OK;
    for (k = 0; k < (int)(sizeof(k_hat) / sizeof(k_hat[0])); k++)
        if (k_hat[k].type == npc->type)
            break;
    if (k == (int)(sizeof(k_hat) / sizeof(k_hat[0])))
        return TR_TICK_OK;
    shimmer = npc->town_npc_variation_index == 1 && npc->type >= 0
        && tr_npc_sets_shimmer_town_transform(npc->type);
    if (shimmer && k_hat[k].shimmer < 0) {
        /* Case 229 without its gore still sets flag. */
    } else {
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                      shimmer ? k_hat[k].shimmer : k_hat[k].gore, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    g = npc->given_name;
    if (g < 0 || g >= sim->str_n || sim->str_len[g] == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented party hat colour from TypeName NPC.cs 50506");
    len = sim->str_len[g];
    first = (int32_t)(unsigned char)sim->str_buf[sim->str_off[g]];
    num = len + first;
    num2 = sim->world.moon_phase;
    if (sim->world.day_time)
        num2--;
    num += npc->who_am_i;
    num += num2 * (npc->who_am_i % 2 == 0 ? 1 : -1);
    if (num < 0)
        num += 5;
    num %= 5;
    if (num == 0)
        num++;
    /* PartyHatColor (PartyHatColor.cs): 1 Blue -> 926, 2 Pink 939, 3 Cyan
     * 940, 4 Purple 941; White (5) is unreachable after % 5. */
    {
        static const int32_t k_hat_gore[5] = { 926, 926, 939, 940, 941 };

        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                        npc->velocity.y, k_hat_gore[num], 1.0f);
    }
}

static int hit_effect_dust_n(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t type,
                             float sx, float sy, int32_t alpha, float scale, int32_t *ds)
{
    *ds = TR_DUST_DUMMY;
    return dust_new(sim, npc->position, npc->width, npc->height, type, sx, sy, alpha,
                    0, 0, 0, 0, scale, ds);
}

static int hit_effect_town_basic(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hd, double dmg)
{
    /* Town NPC blood-and-gore arms (critters lane): 105-108 (NPC.cs
     * 71425-71453), 123/124 (71455-71471), 227 (71619-71638), 228
     * (71640-71658), 550 (71493-71510), 588/589 (71511-71531), 633
     * (71533-71566). Gore entries: x offset, y offset, normal type, shimmer
     * type; alt 1 skips the gore when altTexture != 0. */
    struct tg { int8_t dx, dy; int16_t g, sg; int8_t alt; };
    static const struct { int16_t t; int8_t n; struct tg g[6]; } k[] = {
        { 105, 5, { {0,0,124,1308,0},{0,20,125,1309,0},{0,20,125,1309,0},{0,34,126,1310,0},{0,34,126,1310,0} } },
        { 107, 5, { {0,0,124,1308,0},{0,20,125,1309,0},{0,20,125,1309,0},{0,34,126,1310,0},{0,34,126,1310,0} } },
        { 106, 5, { {0,0,127,1373,0},{0,20,128,1374,0},{0,20,128,1375,0},{0,34,129,1376,0},{0,34,129,1376,0} } },
        { 108, 5, { {0,0,127,1373,1},{0,20,128,1374,0},{0,20,128,1375,0},{0,34,129,1376,0},{0,34,129,1376,0} } },
        { 123, 5, { {0,0,151,1317,0},{0,20,152,1318,0},{0,20,152,1318,0},{0,34,153,1319,0},{0,34,153,1319,0} } },
        { 124, 5, { {0,0,151,1317,0},{0,20,152,1318,0},{0,20,152,1318,0},{0,34,153,1319,0},{0,34,153,1319,0} } },
        { 227, 5, { {0,0,320,1331,1},{0,20,321,1334,0},{0,20,322,1333,0},{0,34,323,1332,0},{0,34,323,1332,0} } },
        { 228, 5, { {0,0,324,1369,0},{0,20,325,1370,0},{0,20,326,1372,0},{0,34,327,1371,0},{0,34,327,1371,0} } },
        { 550, 5, { {0,0,967,1355,0},{0,20,968,1356,0},{8,20,968,1356,0},{0,34,969,1357,0},{8,34,969,1357,0} } },
        { 588, 5, { {0,0,1109,1311,1},{0,20,1110,1312,0},{8,20,1110,1312,0},{0,34,1111,1313,0},{8,34,1111,1313,0} } },
        { 589, 5, { {0,0,1109,1311,1},{0,20,1110,1312,0},{8,20,1110,1312,0},{0,34,1111,1313,0},{8,34,1111,1313,0} } },
        { 633, 6, { {0,0,1219,1377,0},{0,20,1220,1379,0},{8,20,1220,1379,0},{0,34,1221,1382,0},{0,34,1222,1381,0},{8,34,1222,1381,0} } },
        /* 18 (71814-71834), 38 (71854-71874), 178 (71713-71731), 207 (71894-71914),
         * 229 (71659-71690), 353/354 (71733-71756), 368 (71569-71589), 441 (71240-71258). */
        { 18, 5, { {0,0,33,1324,1},{0,20,34,1326,0},{0,20,34,1326,0},{0,34,35,1327,0},{0,34,35,1327,0} } },
        { 38, 5, { {0,0,64,1297,1},{0,20,65,1299,0},{0,20,65,1299,0},{0,34,66,1300,0},{0,34,66,1300,0} } },
        { 178, 4, { {0,0,231,1348,1},{0,20,232,1349,0},{0,20,232,1349,0},{0,34,233,1350,0} } },
        { 207, 5, { {0,0,283,1304,1},{0,20,284,1306,0},{0,20,284,1306,0},{0,34,285,1307,0},{0,34,285,1307,0} } },
        { 229, 5, { {0,0,328,328,1},{0,20,329,329,0},{0,20,329,329,0},{0,34,330,330,0},{0,34,330,330,0} } },
        { 353, 6, { {0,0,544,1353,1},{0,0,543,-1,0},{0,20,546,1353,0},{0,20,546,1353,0},{0,34,545,1354,0},{0,34,545,1354,0} } },
        { 354, 6, { {0,0,544,1353,1},{0,0,543,-1,0},{0,20,546,1353,0},{0,20,546,1353,0},{0,34,545,1354,0},{0,34,545,1354,0} } },
        { 368, 5, { {0,0,567,1362,1},{0,20,568,1364,0},{0,20,568,1364,0},{0,34,569,1365,0},{0,34,569,1365,0} } },
        { 441, 5, { {0,0,768,1358,0},{0,20,769,1359,0},{0,20,770,1361,0},{0,34,771,1360,0},{0,34,771,1360,0} } },
    };
    int shimmer = npc->town_npc_variation_index == 1
        && tr_npc_sets_shimmer_town_transform(npc->type);
    size_t e;
    int32_t i;
    int rc;

    for (e = 0; e < sizeof k / sizeof k[0]; e++)
        if (k[e].t == npc->type)
            break;
    if (e == sizeof k / sizeof k[0])
        return TR_TICK_OK;
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)hd, -1.0f, 0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 229 && shimmer) {
        /* Shimmered Pirate: a puff of dust 180 and no gore. NPC.cs 71667-71675. */
        for (i = 0; i < 50; i++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 180, npc->velocity.x,
                          npc->velocity.y, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < 50; i++) {
        rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hd, -2.5f, 0, 0, 0, 0, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < k[e].n; i++) {
        const struct tg *g = &k[e].g[i];
        int32_t gt = shimmer ? g->sg : g->g;
        if (g->alt && npc->alt_texture != 0 && !(npc->type == 106))
            continue;
        if (gt < 0) /* this gore is skipped for the shimmer variant */
            continue;
        if (npc->type == 633 && npc->alt_texture == 2 && i < 3)
            gt = shimmer ? (i == 0 ? 1378 : 1380) : (i == 0 ? 1223 : 1224); /* 71547-71558 */
        rc = gore_new(sim, npc->position.x + (float)g->dx, npc->position.y + (float)g->dy,
                      npc->velocity.x, npc->velocity.y, gt, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int hit_effect_critters(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hd, double dmg)
{
    /* VanillaHitEffect arms for types whose AI the critters lane ported. */
    const int32_t t = npc->type;
    const float px = npc->position.x, py = npc->position.y;
    int32_t k, ds;
    int rc = TR_TICK_OK;

    if (t == 112 || t == 666) {
        /* NPC.cs 69284-69297: every hit, alive or dead. */
        for (k = 0; k < 20; k++) {
            tr_tick_vec2_t pos = npc->position;
            ds = TR_DUST_DUMMY;
            pos.y += 2.0f;
            rc = dust_new(sim, pos, npc->width, npc->height, 18, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                          2.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 69287u) == 0) {
                rc = tr_npc_dust_set_f32(sim, ds, "scale", tr_npc_dust_get_scale(sim, ds) * 0.6f);
            } else {
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 139) {
        /* Probe. NPC.cs 72678-72716: death only. */
        static const float gv[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
        if (npc->life > 0)
            return TR_TICK_OK;
        for (k = 0; k < 10; k++) {
            rc = hit_effect_dust_n(sim, npc, 31, 0.0f, 0.0f, 100, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            rc = hit_effect_dust_n(sim, npc, 6, 0.0f, 0.0f, 100, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
            if (rc == TR_TICK_OK)
                rc = hit_effect_dust_n(sim, npc, 6, 0.0f, 0.0f, 100, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t gs = 600;
            float vx = 0.0f, vy = 0.0f;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 72696u);
            rc = gore_new_slot(sim, px, py, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx * 0.4f + gv[k][0],
                                          vy * 0.4f + gv[k][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 169) {
        /* Ice Elemental. NPC.cs 72296-72314. */
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 50.0; k++) {
                rc = hit_effect_dust_n(sim, npc, 92, 0.0f, 0.0f, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 100; k++) {
            rc = hit_effect_dust_n(sim, npc, 92, 0.0f, 0.0f, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 533) {
        /* Desert Spirit. NPC.cs 68030-68047. */
        int32_t n = npc->life > 0 ? -1 : 40;
        for (k = 0; n < 0 ? (double)k < dmg / (double)npc->life_max * 50.0 : k < n; k++) {
            rc = hit_effect_dust_n(sim, npc, 27, 0.0f, 0.0f, 50, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK && n > 0)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 619 || t == 620) {
        /* Blood Squid 619 / Hemogoblin Shark 620. NPC.cs 66787-66833. */
        const char *field = t == 620 ? "scale" : "fadeIn";
        int32_t g = t == 620 ? 1183 : 1179;
        int alive = npc->life > 0;
        for (k = 0; alive ? (double)k < dmg / (double)npc->life_max * 150.0 : (float)k < 150.0f;
             k++) {
            rc = hit_effect_dust_n(sim, npc, 5, (float)hd, -1.0f, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.5f, 2.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, field, 1.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (alive)
            return TR_TICK_OK;
        rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y, g, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, px, py + 20.0f, npc->velocity.x, npc->velocity.y, g + 2, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, px, py + 20.0f, npc->velocity.x, npc->velocity.y, g + 3, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, px, py + 34.0f, npc->velocity.x, npc->velocity.y, g + 1, npc->scale);
        return rc;
    }
    if (t == 156 || t == 226 || t == 586) {
        /* Red Devil 156 (NPC.cs 73273-73291), Flying Snake 226 (69594-69627),
         * 586 (70326-70354). */
        double mul = t == 226 ? 30.0 : 100.0;
        int32_t n = t == 226 ? 15 : 50;
        float dsx = t == 586 ? 2.5f * (float)hd : (float)(2 * hd);
        float dsy = t == 586 ? -2.5f : -2.0f;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * mul; k++) {
                rc = hit_effect_dust_n(sim, npc, 5, (float)hd, -1.0f, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < n; k++) {
            rc = hit_effect_dust_n(sim, npc, 5, dsx, dsy, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (t == 156) {
            rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y, 184, 1.0f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y, 185, 1.0f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y, 185, 1.0f);
        } else if (t == 226) {
            static const int32_t g226[4] = { 317, 318, 318, 319 };
            for (k = 0; k < 4 && rc == TR_TICK_OK; k++)
                rc = gore_new(sim, px, py, npc->velocity.x, npc->velocity.y, g226[k], 1.0f);
        } else {
            static const int32_t g586[5] = { 1106, 1107, 1107, 1108, 1108 };
            static const float o586[5] = { 0.0f, 20.0f, 20.0f, 34.0f, 34.0f };
            for (k = 0; k < 5 && rc == TR_TICK_OK; k++)
                rc = gore_new(sim, px, py + o586[k], npc->velocity.x, npc->velocity.y, g586[k],
                              npc->scale);
        }
        return rc;
    }
    return TR_TICK_OK;
}

static int hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      int32_t hit_direction, double dmg, int instant_kill)
{
    /* VanillaHitEffect. NPC.cs 66064. Dust.NewDust screen-culls before RNG
     * (Dust.cs 161-165). Boss death gore comes from npc-death-events. */
    if (!npc->active)
        return TR_TICK_OK;
    {
        int prc = party_hat_gore(sim, npc);

        if (prc != TR_TICK_OK)
            return prc;
    }
    /* Town slimes have no type arm in VanillaHitEffect (NPC.cs 66064-73289).
     * At life <= 0 only the party hat (66069, UsesPartyHat 50480-50501) and
     * daybreak (66142) can act. Critters lane. */
    if (npc->type >= 0 && tr_npc_sets_is_town_slime(npc->type)) {
        /* The party-hat arm (NPC.cs 66069-66140) switches on types 38-588;
         * no town slime is listed, so flag stays false and no gore spawns. */
        if (npc->life > 0)
            return TR_TICK_OK;
        if (npc->daybreak) {
            int drc = daybreak_death(sim, npc);

            if (drc != TR_TICK_OK)
                return drc;
        }
        if (tr_npc_sets_is_town_pet(npc->type))
            return town_pet_death(sim, npc);
        return TR_TICK_OK;
    }
    if (npc->daybreak && npc->life <= 0) {
        int drc = daybreak_death(sim, npc);

        if (drc != TR_TICK_OK)
            return drc;
    }
    if ((npc->type >= 105 && npc->type <= 108) || npc->type == 123 || npc->type == 124
        || npc->type == 227 || npc->type == 228 || npc->type == 550 || npc->type == 588
        || npc->type == 589 || npc->type == 633 || npc->type == 18 || npc->type == 38
        || npc->type == 178 || npc->type == 207 || npc->type == 229 || npc->type == 353
        || npc->type == 354 || npc->type == 368 || npc->type == 441)
        return hit_effect_town_basic(sim, npc, hit_direction, dmg);
    if (npc->type == 139 || npc->type == 156 || npc->type == 169 || npc->type == 226
        || npc->type == 533 || npc->type == 586 || npc->type == 619 || npc->type == 620
        || npc->type == 112 || npc->type == 666)
        return hit_effect_critters(sim, npc, hit_direction, dmg);
    if (npc->type == 383 || npc->type == 389) {
        /* Martian Officer / Gigazapper. NPC.cs 68416-68431, 68521-68536
         * (critters lane). dmg / (lifeMax * 50) is an int product. */
        static const int32_t g383[3] = { 594, 595, 596 }, g389[3] = { 904, 905, 906 };
        const int32_t *g = npc->type == 383 ? g383 : g389;
        int32_t k;
        int drc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)(npc->life_max * 50); k++) {
                int32_t ds = TR_DUST_DUMMY;
                drc = dust_new(sim, npc->position, npc->width, npc->height, 227,
                               (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (drc != TR_TICK_OK)
                    return drc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 30; k++) {
            int32_t ds = TR_DUST_DUMMY;
            drc = dust_new(sim, npc->position, npc->width, npc->height, 227,
                           2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc != TR_TICK_OK)
                return drc;
        }
        for (k = 0; k < 3; k++) {
            drc = gore_new(sim, npc->position.x, npc->position.y + (k == 0 ? 0.0f : k == 1 ? 20.0f : 34.0f),
                           npc->velocity.x, npc->velocity.y, g[k], npc->scale);
            if (drc != TR_TICK_OK)
                return drc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 384) {
        /* Martian Officer bubble shield. NPC.cs 68432-68446 (critters lane). */
        float ccx = npc->position.x + (float)(npc->width / 2);
        float ccy = npc->position.y + (float)(npc->height / 2);
        int32_t k;
        int drc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 50.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                float px = 0.0f, py = 0.0f;
                drc = dust_new(sim, npc->position, npc->width, npc->height, 226,
                               (float)(-1 * hit_direction), -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_set_vec2(sim, ds, "position", px + (ccx - px) * 0.25f,
                                               py + (ccy - py) * 0.25f);
                if (drc == TR_TICK_OK)
                    drc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (drc != TR_TICK_OK)
                    return drc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 70; k++) {
            int32_t ds = TR_DUST_DUMMY;
            drc = dust_new(sim, npc->position, npc->width, npc->height, 226,
                           -2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
            if (drc != TR_TICK_OK)
                return drc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 378) {
        /* Chattering Teeth Bomb. NPC.cs 66962-66972 (critters lane). */
        int32_t k;
        for (k = 0; npc->life > 0 ? ((double)k < dmg / (double)npc->life_max * 50.0) : k < 20;
             k++) {
            int32_t ds = TR_DUST_DUMMY;
            int drc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                      npc->height, 7, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc != TR_TICK_OK)
                return drc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 82 || npc->type == 158 || npc->type == 159
        || npc->type == 250 || npc->type == 253
        || (npc->type >= 254 && npc->type <= 261) || npc->type == 634
        || npc->type == 635) {
        /* Wraith / vampire / Reaper NPC.cs 72445-72473 (dust 54, gore 99)
         * and the mushroom group NPC.cs 72540-72569 (dust 165, gores
         * 375-377, none for 261). */
        int mush = npc->type >= 254;
        int32_t dtype = mush ? 165 : 54;
        int32_t k, n;
        int rc;

        n = npc->life > 0 ? -1 : 20;
        for (k = 0; n < 0 ? (double)k < dmg / (double)npc->life_max * 50.0 : k < n;
             k++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, dtype,
                          0.0f, 0.0f, 50, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->life > 0 || npc->type == 261)
            return TR_TICK_OK;
        rc = tr_npc_gore_new_scaled_vel(sim, npc->position.x,
                                        npc->position.y - 10.0f,
                                        (float)hit_direction, 0.0f,
                                        mush ? 375 : 99, npc->scale, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_new_scaled_vel(
                sim, npc->position.x,
                npc->position.y + (float)(npc->height / 2) - 15.0f,
                (float)hit_direction, 0.0f, mush ? 376 : 99, npc->scale, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_new_scaled_vel(
                sim, npc->position.x,
                npc->position.y + (float)npc->height - 20.0f,
                (float)hit_direction, 0.0f, mush ? 377 : 99, npc->scale, 0.3f);
        return rc;
    }
    if (npc->type == 583 || npc->type == 584 || npc->type == 585) {
        /* Fairy critters. NPC.cs 66998-67024 (world lane). Color.Lerp's
         * NextFloat is an argument, drawn before NewDust's screen cull. */
        static const uint8_t k_col[3][6] = {
            {255, 105, 180, 255, 182, 193}, /* HotPink, LightPink */
            {50, 205, 50, 32, 178, 170},    /* LimeGreen, LightSeaGreen */
            {65, 105, 225, 173, 216, 230}   /* RoyalBlue, LightBlue */
        };
        const uint8_t *c = k_col[npc->type - 583];
        float px = npc->position.x + (float)(npc->width / 2) - 2.0f;
        float py = npc->position.y + (float)(npc->height / 2) - 2.0f;
        int dead = npc->life <= 0;
        int32_t k;
        int rc;

        for (k = 0; dead ? k < 20 : (double)k < dmg / (double)npc->life_max * 50.0; k++) {
            int32_t ds = TR_DUST_DUMMY;
            float t = (float)tr_rng_next_double(&sim->main_rand, dead ? 67019u : 67013u);
            rc = tr_npc_dust_new(sim, px, py, 8, 8, 278, 0.0f, 0.0f, 200,
                                 color_lerp_ch(c[0], c[3], t), color_lerp_ch(c[1], c[4], t),
                                 color_lerp_ch(c[2], c[5], t), 255, 0.65f, &ds);
            if (rc == TR_TICK_OK && dead)
                rc = dust_mul_vel(sim, ds, 1.5f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 686) {
        /* Balloon slime. NPC.cs 66163-66195; no other branch matches 686
         * (daybreak 66142 runs first). */
        if (npc->life > 0)
            return TR_TICK_OK;
        if (npc->daybreak) {
            int drc = daybreak_death(sim, npc);

            if (drc != TR_TICK_OK)
                return drc;
        }
        return slime_balloon_death(sim, npc);
    }
    if (npc->type == 594) {
        /* Windy Balloon. NPC.cs 66197-66222; no other branch matches 594
         * (daybreak 66142 runs first). */
        if (npc->life > 0)
            return TR_TICK_OK;
        if (npc->daybreak) {
            int drc = daybreak_death(sim, npc);

            if (drc != TR_TICK_OK)
                return drc;
        }
        return windy_balloon_death(sim, npc);
    }
    if (npc->type == 359 || npc->type == 360) {
        /* Snail / Glowing Snail. NPC.cs 69163-69197: death dust, then two
         * gores on every hit. */
        int is359 = npc->type == 359;
        int32_t k;
        int rc;

        if (npc->life <= 0) {
            for (k = 0; k < 6; k++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height,
                              is359 ? 201 : 202, (float)(2 * hit_direction), -2.0f,
                              0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, is359 ? 69166u : 69184u) == 0) {
                    rc = dust_set_no_gravity(sim, ds);
                    if (rc == TR_TICK_OK)
                        rc = dust_set_f32(sim, ds, "scale", 1.2f * npc->scale);
                } else {
                    rc = dust_set_f32(sim, ds, "scale", 0.7f * npc->scale);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                      npc->velocity.y, is359 ? 547 : 549, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                        npc->velocity.y, is359 ? 548 : 550, npc->scale);
    }
    if (npc->type == 30 || npc->type == 665 || npc->type == 25 || npc->type == 33) {
        /* Chaos Ball / Shadowflame (NPC.cs 73168-73178), Burning Sphere 25
         * (73016-73027, dust 6) and Water Sphere 33 (73028-73039, dust 172 at
         * 1.2 / 0.6), alive or dead. */
        int32_t k;
        int rc;
        int32_t dt = npc->type == 25 ? 6 : npc->type == 33 ? 172 : 27;
        float s1 = npc->type == 33 ? 1.2f : 2.0f;
        float s2 = npc->type == 33 ? 0.6f : 1.0f;

        for (k = 0; k < 20; k++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                          (0.0f - npc->velocity.x) * 0.2f,
                          (0.0f - npc->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                          s1, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                          (0.0f - npc->velocity.x) * 0.2f,
                          (0.0f - npc->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                          s2, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    {
        /* Critter death dust, six puffs. NPC.cs 69007-69152: bees, fireflies
         * and lightning bugs, shimmer critter, ladybug, stinkbug, butterfly,
         * dragonflies, worm, maggot, grasshopper. No later VanillaHitEffect
         * arm takes these types; a living critter makes no dust. */
        int32_t t = npc->type;
        int32_t dtype = -1, line = 0, g0 = 0, g1 = 0;
        float hi = 1.2f, lo = 0.7f;
        int use_scale = 1;

        if (t == 210 || t == 211) { dtype = 150; line = 69007; hi = 1.5f; lo = 0.8f; use_scale = 0; }
        else if (t == 355 || t == 358 || t == 654) { dtype = 198; line = 69020; hi = 1.5f; lo = 0.8f; }
        else if (t == 677) { dtype = 310; line = 69033; hi = 1.5f; lo = 0.8f; }
        else if (t == 604) { dtype = 198; line = 69051; hi = 1.5f; lo = 0.8f; g0 = 1148; g1 = 1149; }
        else if (t == 669) { dtype = 198; line = 69070; hi = 1.5f; lo = 0.8f; g0 = 1275; g1 = 1276; }
        else if (t == 356) { dtype = 199; line = 69089; hi = 1.5f; lo = 0.8f; }
        else if (t >= 484 && t <= 487) { dtype = 248 + t - 484; line = 69102; }
        else if (t == 357) { dtype = 200; line = 69115; }
        else if (t == 606) { dtype = 124; line = 69128; }
        else if (t == 377) { dtype = 40; line = 69141; }
        if (dtype >= 0) {
            int k;
            int rc;

            if (npc->life > 0)
                return TR_TICK_OK;
            for (k = 0; k < 6; k++) {
                int32_t dslot = TR_DUST_DUMMY;
                float sc = use_scale ? npc->scale : 1.0f;

                rc = dust_new(sim, npc->position, npc->width, npc->height, dtype,
                              (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0,
                              1.0f, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, (uint32_t)(line + 3)) == 0) {
                    dust_set_no_gravity(sim, dslot);
                    dust_set_f32(sim, dslot, "scale", hi * sc);
                } else {
                    dust_set_f32(sim, dslot, "scale", lo * sc);
                }
            }
            if (g0) {
                if (tr_rng_next_max(&sim->main_rand, 2, (uint32_t)(line + 11)) == 0) {
                    rc = gore_new(sim, npc->position.x, npc->position.y,
                                  npc->velocity.x, npc->velocity.y, g0, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->main_rand, 2, (uint32_t)(line + 13)) == 0) {
                    rc = gore_new(sim, npc->position.x, npc->position.y,
                                  npc->velocity.x, npc->velocity.y, g1, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        }
    }
    if (npc->type == 43 || npc->type == 56 || npc->type == 175) {
        /* Man Eater, Snatcher, Angry Trapper. NPC.cs 73208-73245 (critters lane). */
        int k, rc;
        int dead = npc->life <= 0;
        for (k = 0; dead ? k < 50 : (double)k < dmg / (double)npc->life_max * 100.0; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 40, (float)hit_direction,
                          dead ? -2.0f : -1.0f, npc->alpha, npc->color.r, npc->color.g,
                          npc->color.b, npc->color.a, 1.2f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!dead)
            return TR_TICK_OK;
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                      npc->type == 175 ? 227 : 72, 1.0f);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, npc->type == 175 ? 228 : 72, 1.0f);
        return rc;
    }
    if ((npc->type >= 396 && npc->type <= 411) || (npc->type >= 420 && npc->type <= 429)
        || npc->type == 493 || npc->type == 507 || npc->type == 517) {
        int handled = 0, hrc = hit_effect_lunar2(sim, npc, hit_direction, dmg, &handled);
        if (hrc != TR_TICK_OK || handled)
            return hrc;
    }
    if (npc->type == 518 || npc->type == 416 || npc->type == 419 || npc->type == 415
        || npc->type == 417 || npc->type == 418) {
        /* Solar enemies. NPC.cs 67072-67258 (critters lane). */
        static const lunar_gore_t g518[5] = { { 844, 0, 1, 0 }, { 845, 20, 1, 0 }, { 847, 20, 1, 0 },
                                              { 835, 20, 1, 0 }, { 836, 20, 1, 0 } };
        static const lunar_gore_t g419[6] = { { 844, 0, 1, 0 }, { 845, 20, 1, 0 }, { 846, 20, 1, 0 },
                                              { 846, 20, 1, 0 }, { 847, 20, 1, 0 }, { 847, 20, 1, 0 } };
        static const lunar_gore_t g415[4] = { { 831, 0, 0, 0.8f }, { 832, 0, 0, 0.8f },
                                              { 833, 0, 0, 0.9f }, { 834, 0, 0, 0.9f } };
        static const lunar_gore_t g417[8] = { { 837, 0, 1, 0 }, { 838, 20, 1, 0 }, { 838, 20, 1, 0 },
                                              { 838, 20, 1, 0 }, { 839, 20, 1, 0 }, { 839, 20, 1, 0 },
                                              { 840, 38, 1, 0 }, { 840, 38, 1, 0 } };
        static const lunar_gore_t g418[5] = { { 841, 0, 0, 0.8f }, { 842, 0, 0, 0.8f },
                                              { 842, 0, 0, 0.8f }, { 843, 0, 0, 0.9f },
                                              { 843, 0, 0, 0.9f } };
        int32_t t = npc->type, dn, dc, lc;
        int rc;
        lc = t == 418 ? 2 : 4;
        dn = t == 415 ? 40 : (t == 417 ? 30 : 20);
        dc = (t == 415 || t == 418) ? 1 : (t == 417 ? 2 : 3);
        rc = hfx_lunar_dust(sim, npc, hit_direction, dmg, 241, 6, 20.0, lc, dn, dc, 67076u);
        if (rc != TR_TICK_OK || npc->life > 0)
            return rc;
        if (t == 518 || t == 416)
            return hfx_lunar_gores(sim, npc, g518, 5);
        if (t == 419)
            return hfx_lunar_gores(sim, npc, g419, 6);
        if (t == 415)
            return hfx_lunar_gores(sim, npc, g415, 4);
        if (t == 417)
            return hfx_lunar_gores(sim, npc, g417, 8);
        return hfx_lunar_gores(sim, npc, g418, 5);
    }
    if (npc->type == 412 || npc->type == 413 || npc->type == 414) {
        /* Crawltipede. NPC.cs 67141-67157 (critters lane). */
        int32_t k;
        int rc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 50.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 241,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 6; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 241,
                          2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                          2.5f * (float)hit_direction, -2.5f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                        npc->type - 412 + 828, 1.0f);
    }
    if (npc->type == 516) {
        /* Solar Flare. NPC.cs 67260-67272 (critters lane). */
        int32_t k;
        int rc;
        for (k = 0; k < 20; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                          2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds, (float)tr_rng_next_double(&sim->main_rand, 67266u));
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 67267u) == 0) {
                ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 259,
                              2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 519) {
        /* Solar Fragment: dust along its trail. NPC.cs 67274-67288 (critters lane). */
        int32_t j, k, n = tr_npc_sets_trail_cache_length(519);
        int32_t slot = (int32_t)(npc - sim->npcs);
        for (j = 0; j < n; j += 3) {
            float ox, oy;
            if (tr_npc_old_pos_at(sim, slot, j, &ox, &oy) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "NPC.oldPos[%d] NPC.cs 67276",
                                        (int)j);
            for (k = 0; k < 5; k++) {
                static const int32_t pick[3] = { 6, 259, 158 };
                int32_t dt = pick[tr_rng_next_max(&sim->main_rand, 3, 67278u)];
                int32_t ds = TR_DUST_DUMMY;
                tr_tick_vec2_t p;
                int rc;
                p.x = (float)(int32_t)ox;
                p.y = (float)(int32_t)oy;
                rc = dust_new(sim, p, npc->width, npc->height, dt, 2.5f * (float)hit_direction,
                              -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 2.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds,
                                                (float)tr_rng_next_double(&sim->main_rand, 67284u));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 522) {
        /* Ancient Light: a ring of light dust. NPC.cs 67290-67304 (critters lane). */
        double a = tr_rng_next_double(&sim->main_rand, 67291u) * 3.1415927410125732;
        double b = tr_rng_next_double(&sim->main_rand, 67291u) * 3.1415927410125732;
        float c = (float)cos(a - b), sn = (float)sin(a - b);
        float spx = 0.0f + (0.0f * c - -3.0f * sn), spy = 0.0f + (0.0f * sn + -3.0f * c);
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        float num130;
        for (num130 = 0.0f; num130 < 24.0f; num130 += 1.0f) {
            int32_t ds = TR_DUST_DUMMY;
            tr_tick_vec2_t p;
            float r = 3.1415927f * 2.0f * num130 / 24.0f, c2 = (float)cos((double)r),
                  s2 = (float)sin((double)r), rx, ry, m;
            int rc;
            p.x = cx;
            p.y = cy;
            rc = dust_new(sim, p, 0, 0, 66, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
            if (rc != TR_TICK_OK)
                return rc;
            rx = 0.0f + (spx * c2 - spy * s2);
            ry = 0.0f + (spx * s2 + spy * c2);
            m = 0.8f + (float)tr_rng_next_double(&sim->main_rand, 67298u) * 0.4f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rx * 1.05f * m * 2.0f, ry * 1.0f * m * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", 135, 206, 235, 255);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds,
                                            0.5f + (float)tr_rng_next_double(&sim->main_rand, 67302u));
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 122) {
        /* Gastropod. NPC.cs 69372-69387 (critters lane). */
        int k, rc;
        int dead = npc->life <= 0;
        for (k = 0; dead ? k < 50 : (double)k < dmg / (double)npc->life_max * 50.0; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 72,
                          dead ? (float)hit_direction : 0.0f, 0.0f, 200, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 75) {
        /* Pixie. NPC.cs 69389-69401 (critters lane). */
        int k, rc;
        int dead = npc->life <= 0;
        for (k = 0; dead ? k < 50 : (double)k < dmg / (double)npc->life_max * 50.0; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 55,
                          dead ? (float)hit_direction : 0.0f, 0.0f, 200, npc->color.r,
                          npc->color.g, npc->color.b, npc->color.a, 1.0f, &ds);
            if (rc == TR_TICK_OK && dead)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 379 || npc->type == 438 || npc->type == 439 || npc->type == 440
        || (npc->type >= 454 && npc->type <= 459)) {
        /* Cultist family. NPC.cs 68227-68301 (critters lane). */
        int k, rc;
        int32_t t = npc->type;
        if (t == 379 || t == 438) {
            if (npc->life > 0) {
                for (k = 0; (double)k < dmg / (double)(npc->life_max * 50); k++) {
                    int32_t ds = TR_DUST_DUMMY;
                    rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                                  (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                return TR_TICK_OK;
            }
            for (k = 0; k < 30; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                              2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                          900, npc->scale);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f, npc->velocity.x,
                              npc->velocity.y, 901, npc->scale);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f, npc->velocity.x,
                              npc->velocity.y, 901, npc->scale);
            return rc;
        }
        if (t >= 454) {
            /* Phantasm Dragon. NPC.cs 68289-68301. */
            if (npc->life <= 0)
                return TR_TICK_OK;
            for (k = 0; (double)k < dmg / (double)npc->life_max * 50.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 16, 0.0f, 0.0f, 0, 0,
                              0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 1.5f);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc == TR_TICK_OK) {
                    ds = TR_DUST_DUMMY;
                    rc = dust_new(sim, npc->position, npc->width, npc->height, 7, 0.0f, 0.0f, 0,
                                  0, 0, 0, 0, 1.0f, &ds);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        if (t == 439 && npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 100.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 5, 0.0f, 0.0f, 0, 0,
                              0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 1.5f);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        if (t == 440 && npc->life > 0)
            return TR_TICK_OK;
        if (t == 439) {
            for (k = 0; k < 30; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                              2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (k = 0; k < 10; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 16, 0.0f, 0.0f, 0, 0, 0,
                          0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            int32_t n = tr_rng_next_range(&sim->main_rand, 1, 4, 68262u);
            for (k = 0; k < n; k++) {
                int32_t gt = tr_rng_next_range(&sim->main_rand, 11, 14, 68264u);
                rc = tr_npc_gore_new_scaled_vel(sim, npc->position.x,
                                                npc->position.y + (float)(npc->height / 2) - 10.0f,
                                                (float)hit_direction, 0.0f, gt, npc->scale, 0.8f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (t == 440)
            return TR_TICK_OK;
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y, 902,
                      npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y + 10.0f, npc->velocity.x,
                          npc->velocity.y, 903, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f, npc->velocity.x,
                          npc->velocity.y, 901, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f, npc->velocity.x,
                          npc->velocity.y, 901, npc->scale);
        return rc;
    }
    if (npc->type == 372 || npc->type == 373) {
        /* Sharkron. NPC.cs 68320-68338 (critters lane). */
        int k, rc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 100.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        {
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            tr_tick_vec2_t p;
            p.x = cx - 1.0f * 25.0f;
            p.y = cy - 1.0f * 25.0f;
            for (k = 0; k < 75; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, p, 50, 50, 5, (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0,
                              0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 1.0f / 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = gore_new(sim, cx, cy, npc->velocity.x * 0.8f, npc->velocity.y * 0.8f, 583, 1.0f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, cx, cy, npc->velocity.x * 0.8f, npc->velocity.y * 0.8f, 577,
                              1.0f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, cx, cy, npc->velocity.x * 0.9f, npc->velocity.y * 0.9f, 578,
                              1.0f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, cx, cy, npc->velocity.x, npc->velocity.y, 579, 1.0f);
            return rc;
        }
    }
    if (npc->type == 371) {
        /* Detonating Bubble. NPC.cs 68340-68362 (critters lane); the sound
         * is presentation. */
        int k, rc;
        float cx, cy;
        if (npc->life > 0)
            return TR_TICK_OK;
        cx = npc->position.x + (float)(npc->width / 2);
        cy = npc->position.y + (float)(npc->height / 2);
        for (k = 0; k < 60; k++) {
            int32_t ds = TR_DUST_DUMMY;
            tr_tick_vec2_t p;
            float dx, dy, nx, ny, inv, vx, vy;
            uint8_t cr, cg, cb;
            /* vector24 is unused; its draws still run. */
            (void)tr_rng_next_double(&sim->main_rand, 68345u);
            (void)tr_rng_next_range(&sim->main_rand, 24, 41, 68345u);
            p.x = cx - 1.0f * 25.0f;
            p.y = cy - 1.0f * 25.0f;
            rc = dust_new(sim, p, 50, 50, 212, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
            if (rc != TR_TICK_OK)
                return rc;
            dx -= cx;
            dy -= cy;
            inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            nx = dx * inv;
            ny = dy * inv;
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + nx * 25.0f * npc->scale,
                                      cy + ny * 25.0f * npc->scale);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            if (k < 30) {
                float len = (float)sqrt((double)(vx * vx + vy * vy));
                vx = nx * len;
                vy = ny * len;
            } else {
                int32_t m = tr_rng_next_range(&sim->main_rand, 45, 91, 68353u);
                vx = nx * (float)m / 10.0f;
                vy = ny * (float)m / 10.0f;
            }
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            hfx_hsl((float)(0.4000000059604645
                            + tr_rng_next_double(&sim->main_rand, 68355u) * 0.20000000298023224),
                    0.9f, 0.5f, &cr, &cg, &cb);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_color(sim, ds, "color", color_lerp_ch(cr, 255, 0.3f),
                                           color_lerp_ch(cg, 255, 0.3f),
                                           color_lerp_ch(cb, 255, 0.3f),
                                           color_lerp_ch(255, 255, 0.3f));
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 370) {
        /* Duke Fishron. NPC.cs 68364-68382 (critters lane). */
        int k, rc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 100.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 150; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 5,
                          (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            float dx = 20.0f * (float)npc->direction;
            static const int32_t g[6] = { 576, 574, 575, 573, 574, 575 };
            const float gx[6] = { cx - dx, cx, cx, cx + dx, cx, cx };
            const float gy[6] = { cy, cy - 30.0f, cy, cy, cy - 30.0f, cy };
            for (k = 0; k < 6; k++) {
                rc = gore_new(sim, gx[k], gy[k], npc->velocity.x, npc->velocity.y, g[k],
                              npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 657) {
        /* Queen Slime. NPC.cs 66346-66381 (critters lane). */
        int k, rc;
        if (npc->life <= 0) {
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, 1259, 0.8f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, npc->position.x + (float)npc->width * 0.5f,
                              npc->position.y + (float)npc->height * 0.5f, npc->velocity.x,
                              npc->velocity.y, 1259, 0.8f);
            if (rc == TR_TICK_OK)
                rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                              npc->velocity.y, 1258, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
            for (k = 0; k < 150; k++) {
                uint8_t cr, cg, cb;
                float vx, vy, sc;
                int32_t ds = TR_DUST_DUMMY;
                tr_tick_vec2_t pos;
                tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
                vx = 8.0f * ((float)tr_rng_next_double(&sim->main_rand, 66353u) * 2.0f - 1.0f);
                vy = -2.0f + 6.0f * ((float)tr_rng_next_double(&sim->main_rand, 66353u) * 2.0f - 1.0f);
                sc = 1.0f + (float)tr_rng_next_double(&sim->main_rand, 66353u) * 0.5f;
                pos.x = npc->position.x - 10.0f;
                pos.y = npc->position.y - 10.0f;
                rc = dust_new(sim, pos, npc->width + 20, npc->height + 20, 4, vx, vy, 50, cr, cg,
                              cb, 200, sc, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 0.65f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                                  npc->velocity.y * 0.5f);
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 5, 66358u) == 0) {
                    rc = dust_set_no_gravity(sim, ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                                 tr_npc_dust_get_scale(sim, ds) * 1.2f);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 12; k++) {
            uint8_t cr, cg, cb;
            int32_t ds = TR_DUST_DUMMY;
            tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
            rc = dust_new(sim, npc->position, npc->width, npc->height, 4,
                          (float)(2 * hit_direction), -1.0f, 50, cr, cg, cb, 150, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                              npc->velocity.y * 0.3f);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 66374u) == 0) {
                rc = dust_set_no_gravity(sim, ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                             tr_npc_dust_get_scale(sim, ds) * 1.2f);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 658 && npc->type <= 660) {
        /* Queen Slime minions. NPC.cs 66384-66411 (critters lane). */
        int32_t n = 7, dt = 4, k;
        float sc = 1.0f;
        uint8_t cr = 78, cg = 136, cb = 255, ca = 150;
        int rc;
        if (npc->type == 659) {
            dt = 243;
            cr = cg = cb = ca = 0;
        }
        if (npc->type == 660) {
            cr = 150;
            cg = 100;
            cb = 200;
        }
        if (npc->life <= 0) {
            sc = 1.5f;
            n = 40;
            if (npc->type == 660) {
                rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                              npc->velocity.y, 1260, npc->scale);
                if (rc == TR_TICK_OK)
                    rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                                  npc->velocity.y, 1260, npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        for (k = 0; k < n; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                          (float)(2 * hit_direction), -1.0f, 80, cr, cg, cb, ca, sc, &ds);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 66409u) != 0)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 245 && npc->type <= 249) {
        /* Golem body, head, fists, free head. NPC.cs 68907-68952 (critters
         * lane). */
        int32_t t = npc->type;
        int k, rc;
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 100.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 148,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        if (t == 246) {
            int32_t slot = -1;
            if (sim->world.net_mode == 1)
                return TR_TICK_OK;
            return tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                              tr_f32_to_i32(npc->position.y) + npc->height, 249, npc->who_am_i,
                              0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        }
        for (k = 0; k < 50; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 148,
                          (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            static const int32_t r245[6] = { 368, 370, 368, 370, 368, 370 };
            static const int32_t p245[7] = { 360, 361, 362, 363, 364, 367, 366 };
            static const int32_t r249[4] = { 368, 370, 368, 370 };
            static const int32_t p249[3] = { 365, 363, 362 };
            static const int32_t pfist[3] = { 369, 371, 370 };
            const int32_t *rg = t == 245 ? r245 : (t == 249 ? r249 : NULL);
            const int32_t *pg = t == 245 ? p245 : (t == 249 ? p249 : pfist);
            int nr = t == 245 ? 6 : (t == 249 ? 4 : 0);
            int np = t == 245 ? 7 : 3;
            for (k = 0; k < nr; k++) {
                float gx = npc->position.x
                    + (float)tr_rng_next_max(&sim->main_rand, npc->width, 68923u);
                float gy = npc->position.y
                    + (float)tr_rng_next_max(&sim->main_rand, npc->height, 68923u);
                rc = gore_new(sim, gx, gy, npc->velocity.x, npc->velocity.y, rg[k], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < np; k++) {
                rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                              npc->velocity.y, pg[k], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 262 && npc->type <= 265) {
        /* Plantera, hooks, tentacles, spores. NPC.cs 70774-70827 (critters
         * lane). */
        int32_t t = npc->type;
        int k, rc;
        if (t == 265) {
            if (npc->life >= 0)
                return TR_TICK_OK;
            for (k = 0; k < 15; k++) {
                int32_t ds = TR_DUST_DUMMY;
                int32_t dt = tr_rng_next_max(&sim->main_rand, 3, 70819u) != 0 ? 166 : 167;
                rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        if (npc->life > 0) {
            for (k = 0; (double)k < dmg / (double)npc->life_max * 100.0; k++) {
                int32_t ds = TR_DUST_DUMMY;
                int32_t dt = 167;
                if (t == 262 && npc->life > npc->life_max / 2
                    && tr_rng_next_max(&sim->main_rand, 3, 70777u) != 0)
                    dt = 166;
                rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (k = 0; k < 150; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 167,
                          (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            static const int32_t g262[9] = { 381, 382, 383, 384, 385, 386, 386, 387, 387 };
            static const int32_t g263[2] = { 390, 391 };
            static const int32_t g264[2] = { 388, 389 };
            const int32_t *g = t == 262 ? g262 : (t == 263 ? g263 : g264);
            int n = t == 262 ? 9 : 2;
            for (k = 0; k < n; k++) {
                float gx = npc->position.x
                    + (float)tr_rng_next_max(&sim->main_rand, npc->width, 70796u);
                float gy = npc->position.y
                    + (float)tr_rng_next_max(&sim->main_rand, npc->height, 70796u);
                rc = gore_new(sim, gx, gy, npc->velocity.x, npc->velocity.y, g[k], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 127 && npc->type <= 131) {
        /* Skeletron Prime head and arms. NPC.cs 72879-72960 (critters lane):
         * no living effect; on death two part gores then the mechanical
         * explosion (dust 31, dust 6 pairs, four gores 61-63). */
        static const float k_dv[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f },
                                          { 1.0f, -1.0f }, { -1.0f, -1.0f } };
        int32_t g0 = npc->type == 127 ? 149 : 147;
        int k, rc;
        if (npc->life > 0)
            return TR_TICK_OK;
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                      g0, 1.0f);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, g0 + 1, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 10; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 5; k++) {
            int32_t ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f, 100,
                          0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 4; k++) {
            int32_t g = tr_rng_next_range(&sim->main_rand, 61, 64, 72898u);
            int32_t slot = 600;
            rc = gore_new_slot(sim, npc->position.x, npc->position.y, 0.0f, 0.0f, g, 1.0f,
                               &slot);
            if (rc == TR_TICK_OK)
                rc = gore_mul_add(sim, slot, 0.4f, k_dv[k][0], k_dv[k][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 134 && npc->type <= 136) {
        /* The Destroyer. NPC.cs 72740-72798 (critters lane). */
        static const float k_dv[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f },
                                          { 1.0f, -1.0f }, { -1.0f, -1.0f } };
        int k, rc;
        if (npc->type == 135 && npc->life > 0 && sim->world.net_mode != 1) {
            if (npc->ai[2] == 0.0f && tr_rng_next_max(&sim->main_rand, 25, 72745u) == 0) {
                int32_t pslot = -1;
                npc->ai[2] = 1.0f;
                rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                tr_f32_to_i32(npc->position.y + (float)npc->height), 139, 0,
                                0.0f, 0.0f, 0.0f, 0.0f, 255, &pslot);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->net_update = 1;
            }
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                      156, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 72757u) == 0) {
            for (k = 0; k < 10; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f,
                              100, 0, 0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 1.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 5; k++) {
                int32_t ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f,
                              100, 0, 0, 0, 0, 2.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 5.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f,
                              100, 0, 0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 4; k++) {
                int32_t g = tr_rng_next_range(&sim->main_rand, 61, 64, 72775u);
                int32_t slot = 600;
                rc = gore_new_slot(sim, npc->position.x, npc->position.y, 0.0f, 0.0f, g, 1.0f,
                                   &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = gore_mul_add(sim, slot, 0.4f, k_dv[k][0], k_dv[k][1]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 170 || npc->type == 171 || npc->type == 180) {
        /* Pigrons. NPC.cs 72316-72368 (critters lane): dust 54 (16 for
         * 171), scale 1.5, noGravity; on death four gores at
         * (x, y + h/2 - 10) with velocity (hitDirection, 0) * 0.3. */
        int32_t dtype = npc->type == 171 ? 16 : 54;
        int k, rc;
        int dead = npc->life <= 0;
        for (k = 0; dead ? k < 10 : (double)k < dmg / (double)npc->life_max * 50.0; k++) {
            int32_t dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, dtype, 0.0f, 0.0f,
                          0, 0, 0, 0, 0, 1.5f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_mul_vel(sim, dslot, dead ? 2.0f : 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_set_no_gravity(sim, dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; dead && k < 4; k++) {
            int32_t g = 99;
            if (npc->type == 171) {
                g = 11 + k;
                if (g > 13)
                    g = tr_rng_next_range(&sim->main_rand, 11, 14, 72362u);
            }
            rc = tr_npc_gore_new_scaled_vel(sim, npc->position.x,
                                            npc->position.y + (float)(npc->height / 2) - 10.0f,
                                            (float)hit_direction, 0.0f, g, npc->scale, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 120 || npc->type == 137 || npc->type == 138) {
        /* Chaos Elemental, Illuminant Bat/Slime. NPC.cs 69355-69369
         * (critters lane): dust 71, alpha 200, velocity *= 1.5. */
        int k, rc;
        int n = 50;
        for (k = 0; npc->life > 0 ? (double)k < dmg / (double)npc->life_max * 50.0 : k < n;
             k++) {
            int32_t dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 71,
                          npc->life > 0 ? 0.0f : (float)hit_direction, 0.0f, 200, 0, 0,
                          0, 0, 1.0f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_mul_vel(sim, dslot, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 359 || npc->type == 360) {
        /* Snail / Glowing Snail. NPC.cs 69163-69191 (critters lane): death
         * dust like the worm, then two gores on every hit. */
        int32_t dtype = npc->type == 359 ? 201 : 202;
        int32_t g0 = npc->type == 359 ? 547 : 549;
        int k, rc;
        for (k = 0; k < 6 && npc->life <= 0; k++) {
            int32_t dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, dtype,
                          (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0,
                          1.0f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 69166u) == 0) {
                dust_set_no_gravity(sim, dslot);
                dust_set_f32(sim, dslot, "scale", 1.2f * npc->scale);
            } else {
                dust_set_f32(sim, dslot, "scale", 0.7f * npc->scale);
            }
        }
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                      npc->velocity.y, g0, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                        npc->velocity.y, g0 + 1, npc->scale);
    }
    {
        int32_t t = npc->type;
        if ((t >= 442 && t <= 448) || t == 539 || t == 592 || t == 593
            || t == 601 || t == 605 || t == 627) {
            /* Gold critter sparkle dust, the only VanillaHitEffect arm these
             * types reach. NPC.cs 68676-68686 (critters lane). The dust type
             * roll runs before Dust.NewDust's screen cull. */
            int n = npc->life > 0 ? 10 : 20;
            int i;
            for (i = 0; i < n; i++) {
                int32_t dt = tr_rng_next_range(&sim->main_rand, 232, 234,
                                               npc->life > 0 ? 68679u : 68684u);
                int rc = npc->life > 0
                    ? dust_new_npc(sim, npc, dt, (float)hit_direction, -1.0f,
                                   0, 0, 0, 0, 0, 1.0f)
                    : dust_new_npc(sim, npc, dt, (float)(2 * hit_direction), -2.0f,
                                   0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
    }
    {
        int handled = 0;
        int trc = moon_hit_effect(sim, npc, hit_direction, dmg, &handled);

        if (trc != TR_TICK_OK || handled)
            return trc;
    }
    {
        int handled = 0;
        int trc = hit_effect_table(sim, npc, hit_direction, dmg, &handled);

        if (trc != TR_TICK_OK || handled)
            return trc;
    }
    if (npc->type == 1 || npc->type == 16 || npc->type == 71
        || npc->type == 244 || npc->type == 535) {
        /* VanillaHitEffect type 1/16/71/244/535. NPC.cs 68741-68766. */
        int32_t i;
        int rc;
        uint8_t cr = npc->color.r;
        uint8_t cg = npc->color.g;
        uint8_t cb = npc->color.b;
        uint8_t ca = npc->color.a;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 4, (float)hit_direction, -1.0f,
                                  npc->alpha, cr, cg, cb, ca, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 4, (float)(2 * hit_direction), -2.0f,
                              npc->alpha, cr, cg, cb, ca, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1 && npc->type == 16) {
            int32_t n;
            int32_t k;
            int32_t slot;

            /* HitEffect type 16 babies. NPC.cs 68752-68764. */
            n = tr_rng_next_max(&sim->main_rand, 2, 68753u) + 2;
            for (k = 0; k < n; k++) {
                int32_t x;
                int32_t y;

                x = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2));
                y = tr_f32_to_i32(npc->position.y + (float)npc->height);
                slot = -1;
                /* NewNPC(source, x, y, 1): Start defaults to 0 (NPC.cs 68755). */
                rc = tr_npc_new(sim, x, y, 1, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
                    continue;
                rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], -5);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->npcs[slot].velocity.x = npc->velocity.x * 2.0f;
                sim->npcs[slot].velocity.y = npc->velocity.y;
                sim->npcs[slot].velocity.x +=
                    (float)tr_rng_next_range(&sim->main_rand, -20, 20, 68759u)
                    * 0.1f + (float)(k * npc->direction) * 0.3f;
                sim->npcs[slot].velocity.y -=
                    (float)tr_rng_next_range(&sim->main_rand, 0, 10, 68760u)
                    * 0.1f + (float)k;
                sim->npcs[slot].ai[0] =
                    (float)(-1000 * tr_rng_next_max(&sim->main_rand, 3, 68761u));
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 4 || npc->type == 125 || npc->type == 126)
        return hit_effect_eoc(sim, npc, hit_direction, dmg);
    if (npc->type == 50)
        return hit_effect_king_slime(sim, npc, hit_direction, dmg);
    if (npc->type == 35 || npc->type == 36)
        return hit_effect_skeletron(sim, npc, hit_direction, dmg);
    if (npc->type == 668)
        return hit_effect_deerclops(sim, npc, hit_direction, dmg);
    if (npc->type == 115 || npc->type == 116)
        return hit_effect_hungry(sim, npc, hit_direction);
    if (npc->type == 59 || npc->type == 60 || npc->type == 151)
        return hit_effect_lava_bat_slime(sim, npc, hit_direction, dmg);
    if (npc->type == 266)
        return hit_effect_boc(sim, npc, hit_direction, dmg);
    if (npc->type == 267)
        return hit_effect_creeper(sim, npc, hit_direction, dmg);
    if (npc->type >= 117 && npc->type <= 119)
        return hit_effect_leech(sim, npc, hit_direction);
    if (npc->type == 579 || npc->type == 612 || npc->type == 613)
        /* Bartender (unconscious) 579 and water striders 612/613 have no
         * VanillaHitEffect arm (NPC.cs 66064-73500). */
        return TR_TICK_OK;
    if (npc->type == 685 || npc->type == 687) {
        /* Bound town slimes. NPC.cs 69895-69916: living dust 16 (687) or 0
         * (685); death Utils.PoofOfSmoke(Center - (20, 20)). */
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height,
                              npc->type == 687 ? 16 : 0, (float)hit_direction, -1.0f, 0, 0, 0,
                              0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        return tr_npc_poof_of_smoke(sim, npc->position.x + (float)(npc->width / 2) - 20.0f,
                                    npc->position.y + (float)(npc->height / 2) - 20.0f);
    }
    if (npc->type >= 392 && npc->type <= 395) {
        /* Martian Saucer parts. NPC.cs 68608-68638. */
        static const struct { float dx, dy; int32_t g; } k395[6] = {
            { -20.0f, -10.0f, 610 }, { 20.0f, -10.0f, 611 }, { -50.0f, 0.0f, 612 },
            { 50.0f, 0.0f, 613 },    { -60.0f, 10.0f, 614 }, { 0.0f, 30.0f, 615 }
        };
        float ccx = npc->position.x + (float)(npc->width / 2);
        float ccy = npc->position.y + (float)(npc->height / 2);
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                int32_t ds = TR_DUST_DUMMY;
                float px = 0.0f, py = 0.0f;

                rc = dust_new(sim, npc->position, npc->width, npc->height, 228,
                              (float)(-1 * hit_direction), -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (ccx - px) * 0.25f,
                                              py + (ccy - py) * 0.25f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 30; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 228,
                          -1.5f * (float)hit_direction, -1.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 395) {
            for (i = 0; i < 6; i++) {
                rc = gore_new(sim, ccx + k395[i].dx, ccy + k395[i].dy, npc->velocity.x,
                              npc->velocity.y, k395[i].g, npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->type == 393 || npc->type == 394)
            return gore_new(sim, ccx, ccy, npc->velocity.x, npc->velocity.y,
                            npc->type == 393 ? 616 : 617, npc->scale);
        return TR_TICK_OK;
    }
    if (npc->type == 655) {
        /* Magma Snail. NPC.cs 69199-69213: the gore runs on every hit. */
        int32_t i;
        int rc;

        if (npc->life <= 0) {
            for (i = 0; i < 6; i++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height, 174,
                              (float)(2 * hit_direction), -2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, 69203u) == 0) {
                    rc = dust_set_no_gravity(sim, ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f * npc->scale);
                } else {
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f * npc->scale);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x, npc->velocity.y,
                        1256, npc->scale);
    }
    if (npc->type == 369 || npc->type == 376 || npc->type == 663
        || tr_npc_sets_is_town_pet(npc->type)) {
        /* NPC.cs 71590-71622: 25 smoke dusts and four smoke gores on death. */
        static const float k_gv[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
        int32_t i;
        int rc;

        if (npc->life > 0)
            return TR_TICK_OK;
        for (i = 0; i < 25; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f, 100, 0, 0,
                          0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 4; i++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 71600u);
            int32_t gs = 600;
            float gvx = 0.0f, gvy = 0.0f;
            tr_ck_value_t *go;
            tr_ck_value_t *sc;

            rc = gore_new_slot(sim, npc->position.x + (float)(npc->width / 2) - 24.0f,
                               npc->position.y + (float)(npc->height / 2) - 24.0f, 0.0f, 0.0f,
                               gt, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            go = tr_npc_gore_obj(sim, gs);
            sc = go ? ck_obj_field(go, "scale") : NULL;
            if (sc && sc->kind == TR_CK_KIND_F32)
                sc->u.f32 = 1.0f;
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx + k_gv[i][0],
                                          gvy + k_gv[i][1]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 160) {
        /* Truffle. NPC.cs 71795-71813. */
        int shimmer = npc->town_npc_variation_index == 1
            && tr_npc_sets_shimmer_town_transform(npc->type);
        static const int8_t k_dy[5] = { 0, 20, 20, 34, 34 };
        int32_t g0[5] = { 188, 189, 189, 190, 190 };
        int32_t g1[5] = { 1366, 1367, 1367, 1368, 1368 };
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height, 26,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 26,
                          2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 5; i++) {
            rc = gore_new(sim, npc->position.x, npc->position.y + (float)k_dy[i],
                          npc->velocity.x, npc->velocity.y, shimmer ? g1[i] : g0[i], 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 87 && npc->type <= 92) {
        /* Wyvern. NPC.cs 72390-72414. */
        int32_t i;
        int32_t n;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height, 16, 0.0f, 0.0f, 0, 0,
                              0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_mul_vel(sim, ds, 1.5f);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 10; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 16, 0.0f, 0.0f, 0, 0, 0,
                          0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        n = tr_rng_next_range(&sim->main_rand, 1, 4, 72408u);
        for (i = 0; i < n; i++) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 11, 14, 72409u);
            int32_t gs = 600;
            float gvx = 0.0f, gvy = 0.0f;

            rc = gore_new_slot(sim, npc->position.x,
                               npc->position.y + (float)(npc->height / 2) - 10.0f,
                               (float)hit_direction, 0.0f, gt, npc->scale, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx * 0.8f, gvy * 0.8f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 13 || npc->type == 14 || npc->type == 15) {
        /* VanillaHitEffect type 13/14/15 NPC.cs 71193-71217. */
        int rc;
        int32_t i;
        uint8_t cr = npc->color.r;
        uint8_t cg = npc->color.g;
        uint8_t cb = npc->color.b;
        uint8_t ca = npc->color.a;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -1.0f,
                                  npc->alpha, cr, cg, cb, ca, npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -2.0f,
                              npc->alpha, cr, cg, cb, ca, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 13) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 24, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x, npc->position.y,
                            npc->velocity.x, npc->velocity.y, 25, npc->scale);
        }
        if (npc->type == 14) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 26, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x, npc->position.y,
                            npc->velocity.x, npc->velocity.y, 27, npc->scale);
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 28, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y, 29, npc->scale);
    }
    if (npc->type == 142) {
        /* Santa Claus. NPC.cs 71692-71711: the head gore only when
         * altTexture == 0; IsShimmerVariant picks 1338/1340/1341. */
        int rc;
        int32_t i;
        int shimmer = npc->town_npc_variation_index == 1
            && tr_npc_sets_shimmer_town_transform(npc->type);
        static const int32_t k_gy[4] = { 20, 20, 34, 34 };

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->alt_texture == 0) {
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, shimmer ? 1338 : 157, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 4; i++) {
            rc = gore_new(sim, npc->position.x, npc->position.y + (float)k_gy[i],
                          npc->velocity.x, npc->velocity.y,
                          i < 2 ? (shimmer ? 1340 : 158) : (shimmer ? 1341 : 159), 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 17) {
        /* Merchant. NPC.cs 71219-71240: the head gore only without the
         * party hat texture (altTexture 0); shimmer gores 1320/1322/1323. */
        int rc;
        int32_t i;
        int shimmer = npc->town_npc_variation_index == 1
            && tr_npc_sets_shimmer_town_transform(npc->type);

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0,
                              1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->alt_texture == 0) {
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, shimmer ? 1320 : 30, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 4; i++) {
            rc = gore_new(sim, npc->position.x, npc->position.y + (i < 2 ? 20.0f : 34.0f),
                          npc->velocity.x, npc->velocity.y,
                          i < 2 ? (shimmer ? 1322 : 31) : (shimmer ? 1323 : 32), 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 453) {
        /* Skeleton Merchant. NPC.cs 72145-72162: dust 26, scaled gores. */
        int shimmer = npc->town_npc_variation_index == 1
            && tr_npc_sets_shimmer_town_transform(npc->type);
        static const int8_t k_dy[5] = { 0, 20, 20, 34, 34 };
        static const int32_t k_g0[5] = { 638, 639, 640, 641, 642 };
        static const int32_t k_g1[5] = { 1342, 1346, 1345, 1344, 1347 };
        int rc;
        int32_t i;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                rc = dust_new_npc(sim, npc, 26, (float)hit_direction, -1.0f, 0, 0, 0, 0, 0,
                                  1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 20; i++) {
            rc = dust_new_npc(sim, npc, 26, 2.5f * (float)hit_direction, -2.5f, 0, 0, 0, 0, 0,
                              1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 5; i++) {
            if (i == 0 && npc->alt_texture != 0)
                continue;
            rc = gore_new(sim, npc->position.x, npc->position.y + (float)k_dy[i],
                          npc->velocity.x, npc->velocity.y, shimmer ? k_g1[i] : k_g0[i],
                          npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 22 || npc->type == 37 || npc->type == 54 || npc->type == 19
        || npc->type == 20 || npc->type == 208 || npc->type == 209) {
        /* VanillaHitEffect town NPCs with five body gores: Guide 22 (71474),
         * Old Man 37 (71757), Clothier 54 (71776), Arms Dealer 19 (71835),
         * Dryad 20 (71875), Party Girl 208 (71915), Cyborg 209 (71946). */
        int rc;
        int32_t i;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            /* Head, two arm, two leg gores; IsShimmerVariant picks the
             * second set. */
            int shimmer = npc->town_npc_variation_index == 1
                && tr_npc_sets_shimmer_town_transform(npc->type);
            static const int32_t k_gy[5] = { 0, 20, 20, 34, 34 };
            /* { type, normal head, shimmer head }; arms and legs follow. */
            static const int32_t k_tg[7][3] = {
                { 22, 73, 1314 }, { 37, 58, 1328 }, { 54, 58, 1291 }, { 19, 36, 1288 },
                { 20, 39, 1301 }, { 208, 286, 1335 }, { 209, 289, 1294 }
            };
            int32_t k, base = 0, sbase = 0;

            for (k = 0; k < 7; k++) {
                if (k_tg[k][0] == npc->type) {
                    base = k_tg[k][1];
                    sbase = k_tg[k][2];
                }
            }
            for (k = 0; k < 5; k++) {
                int32_t part = k == 0 ? 0 : k < 3 ? 1 : 2;
                int32_t g = (shimmer ? sbase : base) + part;

                rc = gore_new(sim, npc->position.x,
                              npc->position.y + (float)k_gy[k],
                              npc->velocity.x, npc->velocity.y, g, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
    }
    if (npc->type == 46 || npc->type == 55 || npc->type == 230
        || npc->type == 67 || npc->type == 74 || npc->type == 102
        || npc->type == 224 || npc->type == 297 || npc->type == 298
        || npc->type == 299 || npc->type == 300 || npc->type == 303
        || npc->type == 337 || npc->type == 538 || npc->type == 540
        || npc->type == 587 || npc->type == 610 || npc->type == 614
        || npc->type == 616 || npc->type == 617 || npc->type == 625
        || npc->type == 626 || npc->type == 627 || npc->type == 615
        || npc->type == 671 || npc->type == 672 || npc->type == 673
        || npc->type == 674 || npc->type == 675) {
        /* VanillaHitEffect living dust. NPC.cs 69725-69729. */
        {
            int32_t i;
            int rc;

            if (npc->life > 0) {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                    rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                      0, 0, 0, 0, 0, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                return TR_TICK_OK;
            }
            for (i = 0; i < 10; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return critter_death_gores(sim, npc, hit_direction);
        }
    }
    if (npc->type == 2 || npc->type == 6 || npc->type == 21 || npc->type == 49) {
        int rc;
        int32_t i;
        float scale = npc->scale;
        uint8_t cr = npc->color.r;
        uint8_t cg = npc->color.g;
        uint8_t cb = npc->color.b;
        uint8_t ca = npc->color.a;

        /* Drop-money HitEffect. Living dust NPC.cs 70140 / 71082 / 72035 / 69594. */
        if (npc->life > 0) {
            if (npc->type == 6) {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                    rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -1.0f,
                                      npc->alpha, cr, cg, cb, ca, scale);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (npc->type == 21) {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                    rc = dust_new_npc(sim, npc, 26, (float)hit_direction, -1.0f,
                                      0, 0, 0, 0, 0, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (npc->type == 49) {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 30.0; i++) {
                    rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                      0, 0, 0, 0, 0, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                    rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                      0, 0, 0, 0, 0, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        }
        if (npc->type == 2) {
            for (i = 0; i < 50; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->type == 6) {
            for (i = 0; i < 50; i++) {
                rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -2.0f,
                                  npc->alpha, cr, cg, cb, ca, scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (npc->type == 21) {
            for (i = 0; i < 20; i++) {
                rc = dust_new_npc(sim, npc, 26, 2.5f * (float)hit_direction,
                                  -2.5f, 0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            for (i = 0; i < 15; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->type == 2) {
            /* NPC.cs 70140-70184. Gore 1 then 2. */
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 1, scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x + 14.0f, npc->position.y,
                            npc->velocity.x, npc->velocity.y, 2, scale);
        }
        if (npc->type == 6) {
            /* NPC.cs 71082-71111. Gore 14 then 15. */
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 14, scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x, npc->position.y,
                            npc->velocity.x, npc->velocity.y, 15, scale);
        }
        if (npc->type == 21) {
            /* NPC.cs 72035-72143. Gore 42 / 43 / 43 / 44 / 44. */
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 42, scale);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                          npc->velocity.x, npc->velocity.y, 43, scale);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                          npc->velocity.x, npc->velocity.y, 43, scale);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                          npc->velocity.x, npc->velocity.y, 44, scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                            npc->velocity.x, npc->velocity.y, 44, scale);
        }
        /* type 49 NPC.cs 69594-69630. Gore 82. */
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y, 82, 1.0f);
    }
    if (npc->type == 326) {
        /* VanillaHitEffect type 326 NPC.cs 68866-68876. */
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 191, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 60; i++) {
            rc = dust_new_npc(sim, npc, 191, (float)(2 * hit_direction), -2.0f,
                              0, 0, 0, 0, 0, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 37 || npc->type == 54) {
        /* VanillaHitEffect NPC.cs 71757 / 71776. Gore 58/59/60. */
        float scale = npc->scale;
        int rc;
        int32_t i;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 58, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 59, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 59, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                      npc->velocity.x, npc->velocity.y, 60, scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                        npc->velocity.x, npc->velocity.y, 60, scale);
    }
    if (npc->type == 26) {
        /* VanillaHitEffect type 26 NPC.cs 73040-73089. */
        float scale = npc->scale;
        int rc;
        int32_t i;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 626, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 627, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 627, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                      npc->velocity.x, npc->velocity.y, 628, scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                        npc->velocity.x, npc->velocity.y, 628, scale);
    }
    if (npc->type == 42 || npc->type == 176 || npc->type == 205
        || (npc->type >= 231 && npc->type <= 235)) {
        /* VanillaHitEffect hornets / moss hornet / moth NPC.cs 73180-73206. */
        float scale = npc->scale;
        int rc;
        int32_t i;
        uint8_t cr = npc->color.r;
        uint8_t cg = npc->color.g;
        uint8_t cb = npc->color.b;
        uint8_t ca = npc->color.a;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -1.0f,
                                  npc->alpha, cr, cg, cb, ca, scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 18, (float)hit_direction, -2.0f,
                              npc->alpha, cr, cg, cb, ca, scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 205) {
            static const int16_t g205[4] = { 270, 271, 271, 272 };

            for (i = 0; i < 4; i++) {
                rc = gore_new(sim, npc->position.x, npc->position.y,
                              npc->velocity.x, npc->velocity.y, g205[i], scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y,
                      npc->type == 176 ? 229 : 70, scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y,
                        npc->velocity.x, npc->velocity.y,
                        npc->type == 176 ? 230 : 71, scale);
    }
    if (npc->type == 59 || npc->type == 60 || npc->type == 151) {
        /* Lava Slime / Hellbat / Lavabat NPC.cs 69424-69469. The expert
         * lava pool and the remix getGoodWorld pool fail closed. */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 40;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 80.0 : i < n;
             i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                          (float)(hit_direction * 2), -1.0f, npc->alpha, 0, 0, 0,
                          0, 1.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 8, n < 0 ? 69428u : 69436u) != 0) {
                rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        return lava_slime_pool(sim, npc);
    }
    if (npc->type == 482 || npc->type == 483) {
        /* Granite Golem / Granite Elemental NPC.cs 68639-68656. The living
         * count divides by lifeMax * 50. */
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)(npc->life_max * 50); i++) {
                rc = dust_new_npc(sim, npc, 240, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 30; i++) {
            rc = dust_new_npc(sim, npc, 240, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 482) {
            static const int16_t g[4] = { 718, 719, 720, 721 };
            static const int8_t dy[4] = { 0, 10, 20, 40 };

            for (i = 0; i < 4; i++) {
                rc = gore_new(sim, npc->position.x, npc->position.y + (float)dy[i],
                              npc->velocity.x, npc->velocity.y, g[i], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 64 || npc->type == 103) {
        /* Pink / Green Jellyfish NPC.cs 69404-69421 (dust only). */
        uint8_t cr = npc->type == 64 ? 225 : 70, cg = npc->type == 64 ? 70 : 225;
        uint8_t cb = 140;
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                rc = dust_new_npc(sim, npc, 4, (float)hit_direction, -1.0f, 0,
                                  cr, cg, cb, 100, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 25; i++) {
            rc = dust_new_npc(sim, npc, 4, (float)(2 * hit_direction), -2.0f, 0,
                              cr, cg, cb, 100, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 220 || npc->type == 221) {
        /* Sea Snail / Squid NPC.cs 72014-72032. */
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                rc = dust_new_npc(sim, npc, 151, (float)hit_direction, -1.0f, 0,
                                  0, 0, 0, 0, 0.7f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 20; i++) {
            rc = dust_new_npc(sim, npc, 151, 2.5f * (float)hit_direction, -2.5f, 0,
                              0, 0, 0, 0, 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 221) {
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, 298, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                            npc->velocity.y, 299, npc->scale);
        }
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                        npc->velocity.y, 297, npc->scale);
    }
    if (npc->type == 65) {
        /* Shark NPC.cs 70393-70413. */
        int32_t i;
        int rc;
        float vx = npc->velocity.x * 0.8f, vy = npc->velocity.y * 0.8f;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 150.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f, 0,
                                  0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 75; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f, 0,
                              0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 89, 1.0f);
        for (i = 90; rc == TR_TICK_OK && i <= 92; i++)
            rc = gore_new(sim, npc->position.x + 14.0f, npc->position.y, vx, vy,
                          i, 1.0f);
        return rc;
    }
    if (npc->type == 23) {
        /* Meteor Head NPC.cs 72963-72992. */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 50;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 100.0 : i < n;
             i++) {
            int32_t dt = tr_rng_next_max(&sim->main_rand, 2, n < 0 ? 72967u : 72980u) == 0
                ? 6 : 25;
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new_npc(sim, npc, dt,
                              n < 0 ? (float)hit_direction : (float)(2 * hit_direction),
                              n < 0 ? -1.0f : -2.0f, 0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            if (n < 0) {
                rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                              npc->velocity.x * 0.2f, npc->velocity.y * 0.2f, 100,
                              0, 0, 0, 0, 2.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (n < 0)
            return TR_TICK_OK;
        for (i = 0; i < 50; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                          npc->velocity.x * 0.2f, npc->velocity.y * 0.2f, 100,
                          0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 6.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 34) {
        /* Cursed Skull NPC.cs 72590-72615. */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 15;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 30.0 : i < n;
             i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 15,
                          (0.0f - npc->velocity.x) * 0.2f,
                          (0.0f - npc->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 1.8f,
                          &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.3f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 26,
                          (0.0f - npc->velocity.x) * 0.2f,
                          (0.0f - npc->velocity.y) * 0.2f, 0, 0, 0, 0, 0, 0.9f,
                          &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 546) {
        /* Tumbleweed NPC.cs 66911-66959. color2 = Color(150, 108, 78) * 0.7f
         * (FNA Color.Multiply truncates each channel). */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 20;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 50.0 : i < n;
             i++) {
            int k;

            for (k = 0; k < 2; k++) {
                int32_t ds = TR_DUST_DUMMY;
                tr_ck_value_t *d;

                rc = dust_new(sim, npc->position, npc->width, npc->height, 268,
                              0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                d = dust_array_item(sim, ds);
                if (d) {
                    ck_set_color(d, "color", 105, 75, 54, 178);
                    ck_set_bool(d, "noGravity", 1);
                    ck_set_f32(d, "scale", 1.5f);
                    ck_set_f32(d, "fadeIn", 0.7f);
                }
                rc = dust_mul_vel(sim, ds, 3.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        for (i = 0; i < 20; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 54, 0.0f,
                          0.0f, 50, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                      npc->velocity.y, 964, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                          npc->velocity.x, npc->velocity.y, 965, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                          npc->velocity.x, npc->velocity.y, 966, npc->scale);
        return rc;
    }
    if (npc->type == 667) {
        /* Golden Slime coins and dust NPC.cs 66414-66440. */
        int32_t ng = npc->life <= 0 ? 8 : 3;
        int32_t nd = npc->life <= 0 ? 40 : 7;
        float dscale = npc->life <= 0 ? 1.5f : 1.1f;
        float gy = npc->position.y + (float)(npc->height / 2) - 10.0f;
        tr_ck_field_t *gf = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
        int32_t i;
        int rc;

        for (i = 0; i < ng; i++) {
            int32_t gs = 600;
            float vx, vy;

            rc = gore_new_slot(sim, npc->position.x, gy, 0.0f, 0.0f, 1218, 1.0f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            vx = (float)tr_rng_next_range(&sim->main_rand, 1, 10, ng == 8 ? 66424u : 66430u)
                * 0.3f * (ng == 8 ? 2.5f : 2.0f) * (float)hit_direction;
            vy = 0.0f - ((ng == 8 ? 3.0f : 2.5f)
                         + (float)tr_rng_next_max(&sim->main_rand, 4, ng == 8 ? 66424u : 66430u)
                           * 0.3f);
            if (gf && gf->value.kind == TR_CK_KIND_ARRAY && gs >= 0 && gs < gf->value.n) {
                ck_set_vec2(&gf->value.u.seq.items[gs], "velocity", vx, vy);
                tr_tick_gore_slot_load(sim, gs);
            }
        }
        for (i = 0; i < nd; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 10,
                          (float)(2 * hit_direction), -1.0f, 80, 0, 0, 0, 0, dscale, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 3, 66436u) != 0) {
                rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 467) {
        /* Deadly Sphere NPC.cs 72718-72738: death burst only. */
        int32_t i;
        int rc;

        if (npc->life > 0)
            return TR_TICK_OK;
        for (i = 0; i < 7; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 31, 0.0f, 0.0f,
                          100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 3; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f,
                          100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 5.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6, 0.0f, 0.0f,
                          100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_mul_vel(sim, ds, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                      npc->velocity.y, 660, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                        npc->velocity.y, 660, 1.0f);
    }
    if (npc->type == 548)
        return TR_TICK_OK; /* Eternia Crystal: no VanillaHitEffect arm. */
    if (npc->type >= 551 && npc->type <= 578 && npc->type != 548 && npc->type != 549
        && npc->type != 550) {
        /* Old One's Army hit effects. NPC.cs 66462-66786: blood dust (236
         * for skeletons, 273 for ogres), then the gore set on death. */
        typedef struct { float dx, dy; int32_t off; } g_t;
        static const g_t g552[5] = { { 0, 0, 0 }, { 0, 20, 3 }, { 0, 20, 2 }, { 0, 34, 1 }, { 0, 34, 1 } };
        static const g_t g561[7] = { { 0, 0, 3 }, { 0, 20, 0 }, { 0, 20, 4 }, { 0, 20, 5 },
                                     { 0, 20, 2 }, { 0, 34, 1 }, { 0, 34, 1 } };
        static const g_t g555[3] = { { 0, 0, 0 }, { 10, 20, 1 }, { 10, 30, 2 } };
        static const g_t g558[7] = { { 0, 0, 2 }, { 0, 10, 0 }, { 0, 10, 0 }, { 0, 10, 4 },
                                     { 0, 24, 1 }, { 0, 24, 3 }, { 0, 24, 3 } };
        static const g_t g564[11] = { { 0, 0, 0 }, { 0, 15, 1 }, { 0, 15, 2 }, { 0, 15, 3 },
                                      { -20, 35, 4 }, { 0, 35, 5 }, { 0, 35, 6 }, { 0, 35, 10 },
                                      { 0, 25, 7 }, { 0, 25, 8 }, { 0, 25, 9 } };
        static const g_t g570[5] = { { 0, 0, 0 }, { 0, 20, 2 }, { 0, 20, 2 }, { 0, 20, 3 }, { 0, 34, 1 } };
        static const g_t g568[5] = { { 0, 0, 0 }, { 0, 20, 1 }, { 0, 20, 3 }, { 0, 34, 2 }, { 0, 34, 2 } };
        static const g_t g572[5] = { { 0, 0, 0 }, { 0, 20, 3 }, { 0, 20, 2 }, { 0, 34, 1 }, { 0, 34, 1 } };
        static const g_t g574[5] = { { 0, 10, 0 }, { 0, 30, 1 }, { 0, 30, 2 }, { 0, 0, 3 }, { 0, 0, 4 } };
        static const g_t g578[4] = { { 0, 0, 2 }, { 0, 10, 1 }, { 0, 10, 1 }, { 0, 10, 0 } };
        const g_t *gs = NULL;
        int32_t ng = 0, base = 0, t = npc->type, i, dt = 5;
        float ox = npc->position.x, oy = npc->position.y;
        int rc;

        if (t == 566 || t == 567)
            dt = 236;
        if (t == 576 || t == 577)
            dt = 273;
        if (t == 551) {
            /* Betsy reports progress per percent lost. NPC.cs 66536-66539. */
            int32_t a = (int32_t)((float)npc->life / (float)npc->life_max * 100.0f);
            int32_t b = (int32_t)(((double)npc->life + dmg) / (double)(float)npc->life_max * 100.0);

            if (a != b && npc->life > 0 && sim->world.net_mode != 1) {
                rc = tr_npc_dd2_check_progress(sim, npc);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                int32_t ds = TR_DUST_DUMMY;

                rc = dust_new(sim, npc->position, npc->width, npc->height, dt,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; (float)i < 20.0f; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, dt, (float)hit_direction,
                          -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (t == 566 || t == 567) {
            /* NPC.cs 66694-66711. */
            static const float sy[6] = { 20, 20, 20, 20, 34, 34 };
            static const int32_t st[6] = { 972, 972, 973, 973, 971, 971 };

            rc = gore_new(sim, ox, oy, npc->velocity.x, npc->velocity.y, 970, npc->scale);
            for (i = 0; i < 6 && rc == TR_TICK_OK; i++)
                if (tr_rng_next_max(&sim->main_rand, 2, 66697u) == 0)
                    rc = gore_new(sim, ox, oy + sy[i], npc->velocity.x, npc->velocity.y, st[i],
                                  npc->scale);
            return rc;
        }
        if (t == 576 || t == 577) {
            /* NPC.cs 66724-66742. */
            int32_t head = 1005 + (tr_rng_next_max(&sim->main_rand, 5, 66725u) == 0 ? 1 : 0);
            int left = npc->sprite_direction == -1;
            static const float lx[6] = { 0, 18, -40, 4, 36, 32 }, ly[6] = { 0, 28, 70, 28, 90, 90 };
            static const float rxs[6] = { 48, 22, 48, 4, 36, 32 }, ry[6] = { 0, 28, 70, 28, 90, 90 };
            static const int32_t gt[6] = { 0, 1000, 1001, 1002, 1003, 1004 };

            for (i = 0; i < 6; i++) {
                int32_t g = 600;

                rc = tr_npc_gore_new_slot(sim, ox + (left ? lx[i] : rxs[i]),
                                          oy + (left ? ly[i] : ry[i]), npc->velocity.x,
                                          npc->velocity.y, i == 0 ? head : gt[i], npc->scale,
                                          &g);
                if (rc != TR_TICK_OK)
                    return rc;
                if (left && (i == 2 || i == 3)) {
                    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");

                    if (f && f->value.kind == TR_CK_KIND_ARRAY && g >= 0 && g < f->value.n) {
                        ck_set_f32(&f->value.u.seq.items[g], "rotation",
                                   3.14159265358979323846f);
                        tr_tick_gore_slot_load(sim, g);
                    }
                }
            }
            return TR_TICK_OK;
        }
        if (t == 551) {
            /* NPC.cs 66551-66574. */
            static const float rx1[10] = { 0, 72, 102, 178, 136, 82, 100, 170, 190, 100 };
            static const float ry1[10] = { 54, 90, 94, 0, 12, 18, 26, 16, 10, 36 };
            static const float rx2[10] = { 176, 158, 128, 0, 60, 88, 86, 40, 20, 142 };
            static const float ry2[10] = { 54, 90, 94, 0, 12, 18, 26, 16, 10, 36 };
            static const int32_t gt[10] = { 1079, 1080, 1080, 1081, 1082, 1083, 1084, 1085,
                                            1085, 1086 };
            int right = npc->sprite_direction != -1;

            for (i = 0; i < 10; i++) {
                rc = gore_new(sim, ox + (right ? rx1[i] : rx2[i]), oy + (right ? ry1[i] : ry2[i]),
                              npc->velocity.x, npc->velocity.y, gt[i], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        if (t <= 554) {
            gs = g552; ng = 5; base = t == 553 ? 1067 : t == 554 ? 1071 : 983;
        } else if (t <= 557) {
            gs = g555; ng = 3; base = t == 556 ? 1034 : t == 557 ? 1037 : 1031;
        } else if (t <= 560) {
            gs = g558; ng = 7; base = t == 559 ? 1040 : t == 560 ? 1045 : 974;
        } else if (t <= 563) {
            gs = g561; ng = 7; base = t == 562 ? 1055 : t == 563 ? 1061 : 987;
        } else if (t <= 565) {
            gs = g564; ng = 11; base = 1009;
        } else if (t <= 569) {
            gs = g568; ng = 5; base = 1020;
        } else if (t <= 571) {
            gs = g570; ng = 5; base = t == 570 ? 1075 : 979;
        } else if (t <= 573) {
            gs = g572; ng = 5; base = 993;
            ox = npc->position.x + (float)(npc->width / 2) - 10.0f;
            oy = npc->position.y + (float)(npc->height / 2) - 10.0f;
        } else if (t <= 575) {
            gs = g574; ng = 5; base = 1050;
            ox = npc->position.x + (float)(npc->width / 2) - 30.0f;
            oy = npc->position.y + (float)(npc->height / 2) - 10.0f;
        } else {
            gs = g578; ng = 4; base = 997;
        }
        for (i = 0; i < ng; i++) {
            rc = gore_new(sim, ox + gs[i].dx, oy + gs[i].dy, npc->velocity.x, npc->velocity.y,
                          base + gs[i].off, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 411) {
        /* Stardust Soldier NPC.cs 67821-67845. */
        int32_t i, n;
        int rc;
        int dead = npc->life <= 0;

        n = dead ? 20 : -1;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 20.0 : i < n; i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 17,
                          (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, dead ? 2 : 4, 67825u) == 0) {
                ds = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 229, 0.0f, 0.0f,
                              0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = dust_set_no_gravity(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!dead)
            return TR_TICK_OK;
        {
            static const int32_t gt[5] = { 772, 773, 773, 774, 774 };
            static const float gy[5] = { 0.0f, 20.0f, 20.0f, 34.0f, 34.0f };

            for (i = 0; i < 5; i++) {
                rc = gore_new(sim, npc->position.x, npc->position.y + gy[i], npc->velocity.x,
                              npc->velocity.y, gt[i], npc->scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 472) {
        /* Shadowflame Apparition NPC.cs 73110-73132. */
        int32_t i, n;
        int rc;
        float sx = npc->life > 0 ? (float)hit_direction : 2.5f * (float)hit_direction;
        float sy = npc->life > 0 ? -1.0f : -2.5f;

        n = npc->life > 0 ? -1 : 50;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 100.0 : i < n;
             i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 5, sx, sy, 0, 0, 0,
                          0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 73114u) != 0)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                      npc->velocity.y, 679, npc->scale);
        if (rc == TR_TICK_OK)
            rc = gore_new(sim, npc->position.x, npc->position.y, npc->velocity.x,
                          npc->velocity.y, 680, npc->scale);
        return rc;
    }
    if (npc->type == 491 || npc->type == 492) {
        int rc = hit_effect_dutchman(sim, npc);

        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (npc->type == 662) {
        /* Pirate's Curse NPC.cs 72488-72506. */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 50;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 100.0 : i < n;
             i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 180,
                          npc->velocity.x, npc->velocity.y, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_f32(sim, ds, "scale", 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type >= 143 && npc->type <= 145) {
        /* Frost Legion snowmen NPC.cs 69254-69268. */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 50;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 100.0 : i < n;
             i++) {
            int32_t ds = TR_DUST_DUMMY;

            rc = dust_new(sim, npc->position, npc->width, npc->height, 76,
                          (float)hit_direction, -1.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = dust_set_no_gravity(sim, ds);
            if (rc == TR_TICK_OK && n > 0)
                rc = tr_npc_dust_scale_mul(sim, ds, 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 85 || npc->type == 629) {
        /* Mimic / Ice Mimic NPC.cs 72242-72270. */
        int32_t dt = npc->ai[3] == 3.0f ? 37 : npc->ai[3] == 2.0f ? 10 : 7;
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 20;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 50.0 : i < n;
             i++) {
            rc = dust_new_npc(sim, npc, dt, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->life > 0)
            return TR_TICK_OK;
        rc = tr_npc_gore_new_scaled_vel(sim, npc->position.x, npc->position.y - 10.0f,
                                        (float)hit_direction, 0.0f, 61, npc->scale, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_new_scaled_vel(
                sim, npc->position.x, npc->position.y + (float)(npc->height / 2) - 10.0f,
                (float)hit_direction, 0.0f, 62, npc->scale, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_new_scaled_vel(
                sim, npc->position.x, npc->position.y + (float)npc->height - 10.0f,
                (float)hit_direction, 0.0f, 63, npc->scale, 0.3f);
        return rc;
    }
    if (npc->type == 204) {
        /* Spiked Jungle Slime NPC.cs 68964-68975 (no later branch). */
        int32_t i, n;
        int rc;

        n = npc->life > 0 ? -1 : 50;
        for (i = 0; n < 0 ? (double)i < dmg / (double)npc->life_max * 100.0 : i < n;
             i++) {
            rc = dust_new_npc(sim, npc, 4,
                              n < 0 ? (float)hit_direction : (float)(2 * hit_direction),
                              n < 0 ? -1.0f : -2.0f, 100, 149, 208, 104, 255, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 173 || npc->type == 174 || npc->type == 181
        || npc->type == 182 || npc->type == 268) {
        /* Crimera / Face Monster group NPC.cs 70106-70141. */
        static const int16_t gores[5][3] = {
            { 223, 224, 0 }, { 225, 226, 0 }, { 237, 0, 0 }, { 238, 239, 0 },
            { 403, 404, 405 }
        };
        int32_t gi = npc->type == 173 ? 0 : npc->type == 174 ? 1
            : npc->type == 181 ? 2 : npc->type == 182 ? 3 : 4;
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  npc->alpha, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -2.0f,
                              npc->alpha, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 3 && gores[gi][i] != 0; i++) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, gores[gi][i], 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 325) {
        /* VanillaHitEffect type 325 NPC.cs 68820-68834. */
        int32_t g;
        int32_t i;
        int rc;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = dust_new_npc(sim, npc, 191, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 60; i++) {
            rc = dust_new_npc(sim, npc, 191, (float)(2 * hit_direction), -2.0f,
                              0, 0, 0, 0, 0, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (g = 469; g <= 475; g++) {
            rc = gore_new(sim, npc->position.x, npc->position.y, 0.0f, 0.0f,
                          g, npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 345) {
        /* VanillaHitEffect type 345 NPC.cs 68837-68843. */
        static const int32_t k_ice_queen_gore[5] = { 513, 514, 514, 515, 516 };
        int i;
        int rc;

        if (npc->life > 0)
            return TR_TICK_OK;
        for (i = 0; i < 5; i++) {
            rc = gore_new(sim, npc->position.x, npc->position.y, 0.0f, 0.0f,
                          k_ice_queen_gore[i], npc->scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 631) {
        /* VanillaHitEffect type 631 NPC.cs 68658-68673. */
        float scale = npc->scale;
        int rc;
        int32_t i;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)(npc->life_max * 50); i++) {
                rc = dust_new_npc(sim, npc, 1, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 30; i++) {
            rc = dust_new_npc(sim, npc, 1, 2.5f * (float)hit_direction, -2.5f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 1210, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 10.0f,
                      npc->velocity.x, npc->velocity.y, 1211, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 1212, scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y + 40.0f,
                        npc->velocity.x, npc->velocity.y, 1213, scale);
    }
    if (npc->type == 636) {
        /* VanillaHitEffect type 636 NPC.cs 66316-66343. Next(2) before
         * each NewDust. */
        int i;
        int rc;
        float vx;
        float vy;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                int32_t dtype = (tr_rng_next_max(&sim->main_rand, 2, 66319u) == 0)
                    ? 67 : 69;

                rc = dust_new_npc(sim, npc, dtype, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            int32_t dtype;
            float sy;

            if (tr_rng_next_max(&sim->main_rand, 2, 66327u) == 0) {
                dtype = 67;
                sy = -1.0f;
            } else {
                dtype = 69;
                sy = -1.0f;
            }
            rc = dust_new_npc(sim, npc, dtype,
                              (dtype == 67) ? (float)hit_direction
                                            : (float)(2 * hit_direction),
                              sy, 0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        vx = npc->velocity.x * 0.6f;
        vy = npc->velocity.y * 0.6f;
        rc = gore_new(sim, npc->position.x + 10.0f, npc->position.y - 20.0f,
                      vx, vy, 1262, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x + 10.0f, npc->position.y + 40.0f,
                      vx, vy, 1263, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x + 50.0f, npc->position.y + 20.0f,
                      vx, vy, 1264, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x - 10.0f, npc->position.y - 20.0f,
                      vx, vy, 1265, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y, vx, vy, 1266,
                      npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x - 20.0f, npc->position.y - 20.0f,
                      vx, vy, 1267, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x - 20.0f, npc->position.y + 10.0f,
                      vx, vy, 1268, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x + 60.0f, npc->position.y - 20.0f,
                      vx, vy, 1267, npc->scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x + 60.0f, npc->position.y + 10.0f,
                        vx, vy, 1268, npc->scale);
    }
    if (npc->type == 24) {
        /* VanillaHitEffect type 24 NPC.cs 72993-73015. */
        int32_t i;
        int rc;
        int32_t dslot;
        float scale = npc->scale;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                dslot = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                              npc->velocity.x, npc->velocity.y, 100, 0, 0, 0, 0,
                              2.5f, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_set_no_gravity(sim, dslot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 6,
                          npc->velocity.x, npc->velocity.y, 100, 0, 0, 0, 0,
                          2.5f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_set_no_gravity(sim, dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_mul_vel(sim, dslot, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 45, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 46, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 20.0f,
                      npc->velocity.x, npc->velocity.y, 46, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                      npc->velocity.x, npc->velocity.y, 47, scale);
        if (rc != TR_TICK_OK)
            return rc;
        return gore_new(sim, npc->position.x, npc->position.y + 34.0f,
                        npc->velocity.x, npc->velocity.y, 47, scale);
    }
    if (npc->type == 147 || npc->type == 184) {
        /* VanillaHitEffect type 147/184 NPC.cs 69237-69251. */
        int32_t i;
        int rc;
        int32_t dslot;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                dslot = TR_DUST_DUMMY;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 76,
                              (float)hit_direction, -1.0f, 0, 0, 0, 0, 0,
                              1.0f, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_set_no_gravity(sim, dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_new(sim, npc->position, npc->width, npc->height, 4,
                              (float)hit_direction, -1.0f, 100, 97, 200, 255,
                              100, 1.0f, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 30; i++) {
            dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 76,
                          (float)hit_direction, -2.0f, 0, 0, 0, 0, 0, 1.0f,
                          &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_set_no_gravity(sim, dslot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 4,
                          (float)hit_direction, -2.0f, 100, 97, 200, 255, 100,
                          1.0f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 420) {
        /* VanillaHitEffect type 420 NPC.cs 67606-67618. */
        int32_t i;
        int rc;
        int32_t dslot;

        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                rc = dust_new_npc(sim, npc, 249, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, 67610u) == 0) {
                    dslot = TR_DUST_DUMMY;
                    rc = dust_new(sim, npc->position, npc->width, npc->height,
                                  242, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                  &dslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = dust_set_no_gravity(sim, dslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = dust_set_f32(sim, dslot, "scale", 1.5f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = dust_set_f32(sim, dslot, "fadeIn", 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = dust_mul_vel(sim, dslot, 3.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            return TR_TICK_OK;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect type 420 death NPC.cs 67620");
    }
    if (npc->type == 676) {
        /* VanillaHitEffect type 676 NPC.cs 66441-66459. */
        int32_t i;
        int rc;
        int32_t n = 8;
        float sc = 1.1f;
        int32_t dslot;

        if (npc->life <= 0) {
            sc = 1.5f;
            n = 40;
        }
        for (i = 0; i < n; i++) {
            dslot = TR_DUST_DUMMY;
            rc = dust_new(sim, npc->position, npc->width, npc->height, 310,
                          (float)(2 * hit_direction), -1.0f, 80, 0, 0, 0, 0,
                          sc, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 3, 66452u) != 0) {
                rc = dust_set_no_gravity(sim, dslot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = dust_mul_vel(sim, dslot, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_add_vel(sim, dslot, npc->velocity.x * 0.1f,
                              npc->velocity.y * 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 653) {
        /* Lava critter 653. NPC.cs 68689-68699: six dusts on death only. */
        int32_t i;

        if (npc->life <= 0) {
            for (i = 0; i < 6; i++) {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 174, (float)(2 * hit_direction), -2.0f, 0,
                                         0, 0, 0, 0, 1.0f, &ds);

                if (rc != TR_TICK_OK)
                    return rc;
                if (tr_rng_next_max(&sim->main_rand, 2, 68692u) == 0) {
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f * npc->scale);
                } else {
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f * npc->scale);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 113 || npc->type == 114) {
        /* VanillaHitEffect type 113/114 NPC.cs 70947-70971. */
        int32_t i;
        int rc;
        float scale = npc->scale;

        if (npc->life > 0) {
            for (i = 0; i < 20; i++) {
                rc = dust_new_npc(sim, npc, 5, (float)hit_direction, -1.0f,
                                  0, 0, 0, 0, 0, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = dust_new_npc(sim, npc, 5, (float)(2 * hit_direction), -1.0f,
                              0, 0, 0, 0, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 114) {
            rc = gore_new(sim, npc->position.x, npc->position.y,
                          npc->velocity.x, npc->velocity.y, 137, scale);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_new(sim, npc->position.x,
                          npc->position.y + (float)(npc->height / 2),
                          npc->velocity.x, npc->velocity.y, 139, scale);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_new(sim, npc->position.x + (float)(npc->width / 2),
                          npc->position.y, npc->velocity.x, npc->velocity.y,
                          139, scale);
            if (rc != TR_TICK_OK)
                return rc;
            return gore_new(sim, npc->position.x + (float)(npc->width / 2),
                            npc->position.y + (float)(npc->height / 2),
                            npc->velocity.x, npc->velocity.y, 137, scale);
        }
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 137, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x,
                      npc->position.y + (float)(npc->height / 2),
                      npc->velocity.x, npc->velocity.y, 138, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x + (float)(npc->width / 2),
                      npc->position.y, npc->velocity.x, npc->velocity.y,
                      138, scale);
        if (rc != TR_TICK_OK)
            return rc;
        rc = gore_new(sim, npc->position.x + (float)(npc->width / 2),
                      npc->position.y + (float)(npc->height / 2),
                      npc->velocity.x, npc->velocity.y, 137, scale);
        if (rc != TR_TICK_OK)
            return rc;
        /* Extra hell-background dust NPC.cs 70972-70993 when the player is in
         * the underworld (critters lane). num566 uses screenWidth as written. */
        if (!(sim->players[sim->world.my_player].position.y / 16.0f
              > (float)(sim->world.max_tiles_y - 250)))
            return TR_TICK_OK;
        {
            int32_t num565 = tr_f32_to_i32(sim->world.screen_position.y);
            int32_t num566 = num565 + sim->world.screen_width;
            int32_t num567 = tr_f32_to_i32(npc->position.x);
            int32_t num568, num569, num570, k;
            if (npc->direction > 0)
                num567 -= 80;
            num568 = num567 + 140;
            num569 = num567;
            for (num570 = num565; num570 < num566; num570 += 50) {
                for (; num569 < num568; num569 += 46) {
                    float gvx, gvy;
                    int32_t gt;
                    for (k = 0; k < 5; k++) {
                        int32_t ds = TR_DUST_DUMMY;
                        float sx = (float)tr_rng_next_range(&sim->main_rand, -60, 61, 70986u) * 0.1f;
                        float sy = (float)tr_rng_next_range(&sim->main_rand, -60, 61, 70986u) * 0.1f;
                        rc = tr_npc_dust_new(sim, (float)num569, (float)num570, 32, 32, 5, sx, sy,
                                             0, 0, 0, 0, 0, 1.0f, &ds);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    gvx = (float)tr_rng_next_range(&sim->main_rand, -80, 81, 70988u) * 0.1f;
                    gvy = (float)tr_rng_next_range(&sim->main_rand, -60, 21, 70988u) * 0.1f;
                    gt = tr_rng_next_range(&sim->main_rand, 140, 143, 70988u);
                    rc = gore_new(sim, (float)num569, (float)num570, gvx, gvy, gt, 1.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                num569 = num567;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 488) {
        /* Target Dummy. NPC.cs 66987-66996: the only 488 arm. */
        npc->local_ai[0] = (float)(int32_t)dmg;
        if (npc->local_ai[0] < 20.0f)
            npc->local_ai[0] = 20.0f;
        if (npc->local_ai[0] > 120.0f)
            npc->local_ai[0] = 120.0f;
        npc->local_ai[1] = (float)hit_direction;
        return TR_TICK_OK;
    }
    {
        /* Probe-3 fight types (src/npc/hit_effect_more.c). */
        int more = 0;
        int mrc = tr_npc_hit_effect_more(sim, npc, hit_direction, dmg, &more);

        if (mrc != TR_TICK_OK || more)
            return mrc;
    }
    if (npc->type == 661) {
        /* Prismatic Lacewing sparkle dust. NPC.cs 66235-66277. */
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        int32_t num6;
        int n;

        if (npc->life > 0)
            n = (int)((double)dmg / (double)npc->life_max * 100.0);
        else
            n = 100;
        for (num6 = 0; num6 < n; num6++) {
            uint8_t r, g, b;
            int32_t ds = 6000;
            float rot, ux, uy, f, fx, fy;
            int rc;

            if (tr_rng_next_max(&sim->main_rand, 5, 66238u) != 0)
                continue;
            tr_projectile_hsl_to_rgb(fmodf((float)num6 / 100.0f, 1.0f), 1.0f, 0.5f,
                                     &r, &g, &b);
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                 npc->width, npc->height, 267, 0.0f, 0.0f, 0,
                                 (uint8_t)(int32_t)((float)r * 0.5f),
                                 (uint8_t)(int32_t)((float)g * 0.5f),
                                 (uint8_t)(int32_t)((float)b * 0.5f), 127,
                                 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            /* position = Center + NextVector2Circular(width, height). */
            rot = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 66242u);
            ux = (float)cos((double)rot);
            uy = (float)sin((double)rot);
            f = (float)tr_rng_next_double(&sim->main_rand, 66242u);
            fx = ux * (float)npc->width * f;
            fy = uy * (float)npc->height * f;
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + fx, cy + fy);
            if (rc != TR_TICK_OK)
                return rc;
            /* velocity = position - Center, x0.6 when dead. */
            rc = tr_npc_dust_add_velocity(sim, ds,
                                          fx * (npc->life > 0 ? 1.0f : 0.6f),
                                          fy * (npc->life > 0 ? 1.0f : 0.6f));
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (npc->life > 0)
                f = 0.6f + (float)tr_rng_next_double(&sim->main_rand, 66245u)
                    * 0.7f;
            else
                f = 0.7f + (float)tr_rng_next_double(&sim->main_rand, 66267u)
                    * 1.1f;
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.35f);
            if (rc != TR_TICK_OK)
                return rc;
            if (ds != 6000) {
                /* Dust.CloneDust; scale / 2, fadeIn * 0.85, White * 0.5. */
                int32_t cl = ds;
                struct tr_ck_value *o;
                rc = tr_npc_dust_clone(sim, ds, &cl);
                if (rc != TR_TICK_OK)
                    return rc;
                o = tr_npc_dust_obj(sim, cl);
                if (o) {
                    tr_ck_value_t *v = tr_ck_obj_field_fast(o, "scale");
                    if (v && v->kind == TR_CK_KIND_F32)
                        v->u.f32 /= 2.0f;
                    v = tr_ck_obj_field_fast(o, "fadeIn");
                    if (v && v->kind == TR_CK_KIND_F32)
                        v->u.f32 *= 0.85f;
                }
                rc = tr_npc_dust_set_color(sim, cl, "color", 127, 127, 127, 127);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 437) {
        /* VanillaHitEffect type 437 Queen Slime shards on instant kill.
         * NPC.cs 66988-66993: six gores 728-733, position Center-(10,10),
         * velocity UnitY.RotatedByRandom(2pi)*5. */
        int32_t i;

        if (instant_kill) {
            for (i = 0; i < 6; i++) {
                tr_tick_vec2_t r = tr_rotated_by_random(sim, 0.0f, 1.0f,
                                                        6.2831854820251465,
                                                        66989u);
                int rc = gore_new(sim,
                                  npc->position.x + (float)(npc->width / 2)
                                  - 10.0f,
                                  npc->position.y + (float)(npc->height / 2)
                                  - 10.0f,
                                  r.x * 5.0f, r.y * 5.0f, 728 + i, 1.0f);

                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 70 || npc->type == 72 || npc->type == 328
        || npc->type == 523 || npc->type == 547 || npc->type == 549) {
        /* No arm in VanillaHitEffect: these type numbers have zero
         * occurrences in the function body (NPC.cs 66074-73305); a death
         * hit falls to the final else (type != 156 -> return, 73294-73298),
         * so nothing spawns in C#. */
        return TR_TICK_OK;
    }
    if (combat_hfx_live_dust_npc(npc->type) && npc->life > 0) {
        /* Living VanillaHitEffect for residue types is Dust.NewDust. Types
         * without a ported dust loop stay fail-closed on-screen. */
        if (dust_on_screen(sim, npc->position))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HitEffect Dust on-screen NPC.cs 66064");
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented HitEffect type=%d NPC.cs 66064",
                            (int)npc->type);
}

static int check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.checkDead. NPC.cs 59362. Owned by loot.c. */
    return tr_npc_check_dead(sim, npc);
}

static int strike_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      int32_t damage, int crit, int32_t hit_direction,
                      float knockback, int no_player_interaction,
                      int instant_kill, int32_t *out_dealt)
{
    /* NPC.StrikeNPC(HitInfo). NPC.cs 65709-65945. */
    int flag;
    double num;
    int rc;
    int32_t my;

    *out_dealt = 0;
    flag = sim->world.net_mode == 0;
    flag = flag && !no_player_interaction;
    if (!npc->active || npc->life <= 0)
        return TR_TICK_OK;
    num = (double)damage;
    if (instant_kill) {
        /* HitInfo.InstantKill. NPC.cs 65726-65727. */
        if (npc->real_life > 0) {
            if (npc->real_life >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "InstantKill realLife NPC.cs 65727");
            num = (double)sim->npcs[npc->real_life].life;
        } else {
            num = (double)npc->life;
        }
    }
    /* CombatText skipped for InstantKill. NPC.cs 65740. */
    if (!instant_kill && npc->life_max > 1) {
        rc = combat_text_rng(sim, npc, crit);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num < 1.0) {
        *out_dealt = 0;
        return TR_TICK_OK;
    }
    if (flag) {
        my = sim->world.my_player;
        if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "myPlayer out of range NPC.cs 65756");
        rc = player_interaction(sim, npc, my);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->just_hit = 1u;
    if ((npc->type == 438 || npc->type == 379) && sim->world.net_mode != 1) {
        int32_t num2 = (int32_t)(0.0f - npc->ai[3] - 1.0f);

        /* NPC.cs 65759-65762. */
        if (num2 > -1 && num2 < sim->npc_count
            && num2 < TR_TICK_SIM_NPC_CAP
            && sim->npcs[num2].local_ai[0] == 0.0f)
            sim->npcs[num2].local_ai[0] = 1.0f;
    }
    if (npc->town_npc) {
        /* NPC.cs 65765-65783. */
        if (npc->ai_style == 7
            && (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f
                || npc->ai[0] == 16.0f || npc->ai[0] == 17.0f)) {
            int32_t other = (int32_t)npc->ai[2];
            if (other < 0 || other >= sim->npc_count)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "townNPC ai[2] out of range NPC.cs 65767");
            if (sim->npcs[other].active) {
                sim->npcs[other].ai[0] = 1.0f;
                sim->npcs[other].ai[1] = 300.0f
                    + (float)tr_rng_next_max(&sim->main_rand, 300, 65770u);
                sim->npcs[other].ai[2] = 0.0f;
                sim->npcs[other].local_ai[3] = 0.0f;
                sim->npcs[other].direction = hit_direction;
                sim->npcs[other].net_update = 1u;
            }
        }
        npc->ai[0] = 1.0f;
        npc->ai[1] = 300.0f
            + (float)tr_rng_next_max(&sim->main_rand, 300, 65779u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = 0.0f;
        npc->direction = hit_direction;
        npc->net_update = 1u;
    }
    if (npc->ai_style == 8 && sim->world.net_mode != 1) {
        /* NPC.cs 65786-65807. */
        if (npc->type == 172) {
            npc->ai[0] = 450.0f;
        } else if (npc->type == 283 || npc->type == 284) {
            if (tr_rng_next_max(&sim->main_rand, 2, 65791u) == 0) {
                npc->ai[0] = 390.0f;
                npc->net_update = 1u;
            }
        } else if (npc->type == 533) {
            if (tr_rng_next_max(&sim->main_rand, 3, 65797u) != 0) {
                npc->ai[0] = 181.0f;
                npc->net_update = 1u;
            }
        } else {
            npc->ai[0] = 400.0f;
        }
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai_style == 97 && sim->world.net_mode != 1) {
        /* NPC.cs 65809-65811. */
        npc->local_ai[1] = 1.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 371) {
        num = 0.0;
        npc->ai[0] = 1.0f;
        npc->ai[1] = 4.0f;
        npc->dont_take_damage = 1u;
    }
    if (npc->type == 346
        && (double)npc->life >= (double)npc->life_max * 0.5
        && (double)npc->life - num < (double)npc->life_max * 0.5) {
        /* NPC.cs 65821. Gore 517 on the 50% life crossing. */
        rc = gore_new(sim, npc->position.x, npc->position.y,
                      npc->velocity.x, npc->velocity.y, 517, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 184)
        npc->local_ai[0] = 60.0f;
    if (npc->type == 535)
        npc->local_ai[0] = 60.0f;
    if (npc->type == 185)
        npc->local_ai[0] = 1.0f;
    if (!npc->immortal) {
        if (npc->real_life >= 0) {
            tr_tick_npc_t *head;
            if (npc->real_life >= sim->npc_count)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "realLife out of range NPC.cs 65835");
            head = &sim->npcs[npc->real_life];
            head->life -= (int32_t)num;
            npc->life = head->life;
            npc->life_max = head->life_max;
        } else {
            npc->life -= (int32_t)num;
        }
    }
    if (knockback > 0.0f) {
        float num3 = knockback;
        int32_t num8;

        if (num3 > 8.0f) {
            float num4 = num3 - 8.0f;
            num4 *= 0.9f;
            num3 = 8.0f + num4;
        }
        if (num3 > 10.0f) {
            float num5 = num3 - 10.0f;
            num5 *= 0.8f;
            num3 = 10.0f + num5;
        }
        if (num3 > 12.0f) {
            float num6 = num3 - 12.0f;
            num6 *= 0.7f;
            num3 = 12.0f + num6;
        }
        if (num3 > 14.0f) {
            float num7 = num3 - 14.0f;
            num7 *= 0.6f;
            num3 = 14.0f + num7;
        }
        if (num3 > 16.0f)
            num3 = 16.0f;
        if (crit)
            num3 *= 1.4f;
        num8 = (int32_t)num * 10;
        if (tr_npc_expert_mode(sim)) /* NPC.cs 65882-65883. */
            num8 = (int32_t)num * 15;
        if (num8 > npc->life_max) {
            if (hit_direction < 0 && npc->velocity.x > 0.0f - num3) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= num3;
                npc->velocity.x -= num3;
                if (npc->velocity.x < 0.0f - num3)
                    npc->velocity.x = 0.0f - num3;
            } else if (hit_direction > 0 && npc->velocity.x < num3) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x += num3;
                npc->velocity.x += num3;
                if (npc->velocity.x > num3)
                    npc->velocity.x = num3;
            }
            if (npc->type == 185)
                num3 *= 1.5f;
            num3 = npc->no_gravity ? (num3 * -0.5f) : (num3 * -0.75f);
            if (npc->velocity.y > num3) {
                npc->velocity.y += num3;
                if (npc->velocity.y < num3)
                    npc->velocity.y = num3;
            }
        } else {
            if (!npc->no_gravity)
                npc->velocity.y = (0.0f - num3) * 0.75f
                    * npc->knock_back_resist;
            else
                npc->velocity.y = (0.0f - num3) * 0.5f
                    * npc->knock_back_resist;
            npc->velocity.x = num3 * (float)hit_direction
                * npc->knock_back_resist;
        }
    }
    if ((npc->type == 113 || npc->type == 114) && npc->life <= 0) {
        int32_t wi;
        int32_t n;

        /* NPC.cs 65924-65928. HitEffect every WoF part with dmg=num. */
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP)
            n = TR_TICK_SIM_NPC_CAP;
        for (wi = 0; wi < n && wi < 200; wi++) {
            if (!sim->npcs[wi].active)
                continue;
            if (sim->npcs[wi].type != 113 && sim->npcs[wi].type != 114)
                continue;
            rc = hit_effect(sim, &sim->npcs[wi], hit_direction, num,
                            instant_kill);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        rc = hit_effect(sim, npc, hit_direction, (double)damage,
                        instant_kill);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* HitSound: SoundEngine.PlaySound skipped under Main.dedServ. */
    if (npc->real_life >= 0) {
        rc = check_dead(sim, &sim->npcs[npc->real_life]);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = check_dead(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    *out_dealt = (int32_t)num;
    return TR_TICK_OK;
}

static int to_hit_info(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       tr_tick_projectile_t *proj, int crit,
                       float base_knockback, float luck,
                       float extra_flat, float scaling_bonus, float target_mul,
                       float source_mul, float source_base, int32_t *out_damage,
                       float *out_knockback, int32_t *out_dir)
{
    /* HitModifiers.GetDamage / ToHitInfo. NPC.TML.Hit.cs 202-251.
     * GetIncomingStrikeModifiers NPC.cs 65610-65641. */
    float damage;
    float defense;
    float damage_reduction;
    float flat_bonus;
    float armor_pen;
    int32_t varied = 0;
    int32_t percent;
    int rc;

    if (npc->defense >= 9999) {
        /* NPC.SuperArmor (NPC.TML.cs 56): GetDamage returns 1, or the
         * CritDamage 2x for crits, with no DamageVar draw (NPC.TML.Hit.cs
         * 205-211). Knockback and direction as below. */
        *out_damage = crit ? 2 : 1;
        if (npc->knock_back_resist == 0.0f) {
            *out_knockback = 0.0f;
        } else {
            float add = 1.0f + (npc->on_fire2 ? 0.1f : 0.0f);
            float mul = npc->knock_back_resist * (base_knockback / proj->knock_back);
            float kb = base_knockback * add * mul;

            *out_knockback = kb != kb ? 0.0f : kb < 0.0f ? 0.0f : kb;
        }
        *out_dir = proj->direction;
        (void)sim;
        (void)luck;
        return TR_TICK_OK;
    }
    /* SourceDamage.ApplyTo: base * Multiplicative (Projectile.cs 10643's
     * num5 / 1000). NPC.TML.Hit.cs 213. */
    /* StatModifier.ApplyTo: (base + Base) * Multiplicative. */
    damage = ((float)proj->damage + source_base) * source_mul;
    /* HitModifiers.GetDamage. NPC.TML.Hit.cs 214. Tag / parry extras. */
    damage += extra_flat + scaling_bonus * damage;
    flat_bonus = 0.0f;
    defense = 0.0f;
    if (npc->defense >= 0)
        defense += (float)npc->defense;
    else
        flat_bonus += (float)(-npc->defense);
    if (npc->ichor)
        defense -= 15.0f;
    if (npc->betsys_curse)
        defense -= 40.0f;
    damage += flat_bonus;
    /* TargetDamageMultiplier NPC.TML.Hit.cs:215 (banner, Projectile.cs:10989). */
    damage *= target_mul;
    percent = cs_math_round(15.0);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    if (percent > 0) {
        rc = damage_var(sim, damage, percent, luck, &varied);
        if (rc != TR_TICK_OK)
            return rc;
        damage = (float)varied;
    }
    if (defense < 0.0f)
        defense = 0.0f;
    armor_pen = (float)proj->armor_penetration;
    if (armor_pen < 0.0f)
        armor_pen = 0.0f;
    defense = defense - armor_pen;
    if (defense < 0.0f)
        defense = 0.0f;
    damage_reduction = defense * 0.5f;
    damage = damage - damage_reduction;
    if (damage < 1.0f)
        damage = 1.0f;
    if (crit)
        damage = damage * 2.0f;
    damage *= npc->taken_damage_multiplier;
    varied = tr_f32_to_i32(damage);
    if (varied < 1)
        varied = 1;
    *out_damage = varied;
    if (npc->knock_back_resist == 0.0f)
        *out_knockback = 0.0f;
    else {
        /* StatModifier Knockback: GetIncomingStrikeModifiers adds 0.1 to
         * Additive for onFire2 and multiplies knockBackResist (NPC.cs
         * 65633-65636); Damage multiplies num3 / knockBack (Projectile.cs
         * 11186) and passes num3 as the base (11191), so a changed num3
         * counts twice. ApplyTo is (base + 0) * Additive * Multiplicative
         * (StatModifier.cs 121-122); GetKnockback is Math.Max(x, 0), and a
         * NaN multiplier (knockBack 0) leaves no knockback. */
        float add = 1.0f + (npc->on_fire2 ? 0.1f : 0.0f);
        float mul = npc->knock_back_resist * (base_knockback / proj->knock_back);
        float kb = base_knockback * add * mul;

        *out_knockback = kb != kb ? 0.0f : kb < 0.0f ? 0.0f : kb;
    }
    *out_dir = proj->direction;
    return TR_TICK_OK;
}

static int status_npc(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      tr_tick_npc_t *npc, const tr_tick_player_t *pl)
{
    int rc;
    int32_t roll;
    int melee;
    int ranged;
    int whip;

    /* Projectile.StatusNPC. Projectile.cs 9427-9756. */
    melee = proj_counts_as_melee(proj->type);
    ranged = proj_counts_as_ranged(proj->type);
    whip = proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type);
    if ((melee || whip) && pl->melee_enchant > 0 && !proj->no_enchantments) {
        /* Projectile.cs 9430-9452. */
        if (pl->melee_enchant == 1) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 9433u);
            rc = npc_add_buff(sim, npc, 70, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 2) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 9436u);
            rc = npc_add_buff(sim, npc, 39, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 3) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 7, 9439u);
            rc = npc_add_buff(sim, npc, 24, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 5) {
            roll = tr_rng_next_range(&sim->main_rand, 10, 20, 9442u);
            rc = npc_add_buff(sim, npc, 69, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 6) {
            roll = tr_rng_next_range(&sim->main_rand, 1, 4, 9445u);
            rc = npc_add_buff(sim, npc, 31, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 8) {
            roll = tr_rng_next_range(&sim->main_rand, 5, 10, 9448u);
            rc = npc_add_buff(sim, npc, 20, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->melee_enchant == 4) {
            rc = npc_add_buff(sim, npc, 72, 120);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type >= 390 && proj->type <= 392) {
        /* Spider minions. Projectile.cs 9623-9624. */
        roll = tr_rng_next_range(&sim->main_rand, 2, 5, 9624u);
        rc = npc_add_buff(sim, npc, 70, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 195) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 11, 9454u);
        rc = npc_add_buff(sim, npc, 70, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 119) {
        rc = npc_add_buff(sim, npc, 324, 240);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 376) {
        /* Projectile.cs 9629-9630 (after 374, exclusive types). */
        roll = tr_rng_next_range(&sim->main_rand, 3, 7, 9630u);
        rc = npc_add_buff(sim, npc, 24, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 374) {
        /* Projectile.cs 9625-9626. */
        roll = tr_rng_next_range(&sim->main_rand, 4, 7, 9626u);
        rc = npc_add_buff(sim, npc, 20, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Whip tags. Projectile.cs 9466-9499. */
    switch (proj->type) {
    case 841: rc = npc_add_buff(sim, npc, 307, 240); break;
    case 952: rc = npc_add_buff(sim, npc, 326, 240); break;
    case 847: rc = npc_add_buff(sim, npc, 309, 240); break;
    case 849: rc = npc_add_buff(sim, npc, 310, 240); break;
    case 913:
        rc = TR_TICK_OK;
        if (proj->local_ai[0] == 0.0f)
            rc = npc_add_buff(sim, npc, 313, 240);
        if (rc == TR_TICK_OK)
            rc = npc_add_buff(sim, npc, 323, 240);
        break;
    case 912:
        rc = npc_add_buff(sim, npc, 340, 240);
        if (rc == TR_TICK_OK)
            rc = npc_add_buff(sim, npc, 324, 240);
        break;
    case 914:
        rc = npc_add_buff(sim, npc, 315, 240);
        if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 5, 9490u) == 0)
            rc = npc_add_buff(sim, npc, 20, 180);
        break;
    case 848: rc = npc_add_buff(sim, npc, 319, 240); break;
    case 915: rc = npc_add_buff(sim, npc, 316, 240); break;
    default: rc = TR_TICK_OK; break;
    }
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->type == 359) { /* Projectile.cs 9463-9464. */
        rc = npc_add_buff(sim, npc, 324, 420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 664) { /* Projectile.cs 9501-9502. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9501u) == 0) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 6, 9502u);
            rc = npc_add_buff(sim, npc, 24, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 666) { /* Projectile.cs 9504-9505. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9504u) == 0) {
            roll = tr_rng_next_range(&sim->main_rand, 3, 9, 9505u);
            rc = npc_add_buff(sim, npc, 323, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 668) { /* Projectile.cs 9507-9508. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9507u) != 0) {
            roll = tr_rng_next_range(&sim->main_rand, 6, 9, 9508u);
            rc = npc_add_buff(sim, npc, 323, 60 * roll);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 567 || proj->type == 568) { /* Projectile.cs 9510-9511. */
        roll = tr_rng_next_range(&sim->main_rand, 5, 11, 9511u);
        rc = npc_add_buff(sim, npc, 20, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        /* Stuck javelins. Projectile.cs 9513-9523, 9543-9544. */
        float ni = (float)(int32_t)(npc - sim->npcs);
        int32_t jb = 0, jt = 0;

        if (proj->ai[1] == ni) {
            switch (proj->type) {
            case 598: jb = 169; jt = 900; break;
            case 636: jb = 189; jt = 300; break;
            case 971: jb = 337; jt = 540; break;
            case 975: jb = 344; jt = 540; break;
            case 614: jb = 183; jt = 900; break;
            default: break;
            }
        }
        if (jb != 0) {
            rc = npc_add_buff(sim, npc, jb, jt);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 295 || proj->type == 296) { /* Projectile.cs 9635-9636. */
        roll = tr_rng_next_range(&sim->main_rand, 8, 16, 9636u);
        rc = npc_add_buff(sim, npc, 323, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if ((melee || ranged) && !proj->npc_proj && pl->frost_burn
        && !proj->no_enchantments) {
        roll = tr_rng_next_range(&sim->main_rand, 5, 15, 9639u);
        rc = npc_add_buff(sim, npc, 324, 60 * roll);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (melee && pl->magma_stone && !proj->no_enchantments) {
        if (tr_rng_next_max(&sim->main_rand, 7, 9642u) == 0)
            rc = npc_add_buff(sim, npc, 323, 360);
        else if (tr_rng_next_max(&sim->main_rand, 3, 9644u) == 0)
            rc = npc_add_buff(sim, npc, 323, 120);
        else
            rc = npc_add_buff(sim, npc, 323, 60);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 2) {
        if (tr_rng_next_max(&sim->main_rand, 3, 9660u) == 0) {
            rc = npc_add_buff(sim, npc, 24, 180);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 976) { /* Projectile.cs 9690-9692. */
        if (tr_rng_next_max(&sim->main_rand, 4, 9691u) == 0)
            return npc_add_buff(sim, npc, 20, 420);
        return TR_TICK_OK;
    }
    if (proj->type == 711) /* Projectile.cs 9537-9538. */
        return npc_add_buff(sim, npc, 203, 600);
    if (proj->type == 34) { /* Projectile.cs 9694-9697. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9695u) == 0)
            return npc_add_buff(sim, npc, 24, tr_rng_next_range(&sim->main_rand, 240, 480, 9696u));
        return TR_TICK_OK;
    }
    if (proj->type == 706) /* Projectile.cs 9540-9541. */
        return npc_add_buff(sim, npc, 323, 480);
    if (proj->type == 567 || proj->type == 568) /* Projectile.cs 9510-9511. */
        return npc_add_buff(sim, npc, 20,
                            60 * tr_rng_next_range(&sim->main_rand, 5, 11, 9511u));
    if (proj->type == 611) /* Projectile.cs 9525-9526. */
        return npc_add_buff(sim, npc, 189, 300);
    if (proj->type == 612 || proj->type == 953) /* Projectile.cs 9528-9535. */
        return npc_add_buff(sim, npc, 189, 300);
    if (proj->type == 978) /* Projectile.cs 9531-9532. */
        return npc_add_buff(sim, npc, 24, 180);
    if (proj->type == 523) /* Projectile.cs 9611-9612. */
        return npc_add_buff(sim, npc, 20,
                            60 * tr_rng_next_range(&sim->main_rand, 10, 30, 9612u));
    if (proj->type == 476) /* Projectile.cs 9608-9609. */
        return npc_add_buff(sim, npc, 151, 30);
    if (proj->type == 85) /* Flamethrower. Projectile.cs 9720-9723. */
        return npc_add_buff(sim, npc, proj->ai[0] == 1.0f ? 324 : 323, 1200);
    if (proj->type == 188) /* Flames trap. Projectile.cs 9724-9727. */
        return npc_add_buff(sim, npc, 323, 1200);
    if (proj->type == 309) /* Frost Hydra bolt. Projectile.cs 9460-9461. */
        return npc_add_buff(sim, npc, 324, 300);
    if (proj->type == 379) /* Queen Spider spiderling. Projectile.cs 9620-9621. */
        return npc_add_buff(sim, npc, 70,
                            60 * tr_rng_next_range(&sim->main_rand, 2, 5, 9621u));
    if (proj->type == 172) { /* Frostburn Arrow. Projectile.cs 9663-9666. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9664u) == 0)
            return npc_add_buff(sim, npc, 44, 180);
        return TR_TICK_OK;
    }
    if (proj->type == 4 || proj->type == 5 || proj->type == 20 || proj->type == 36
        || proj->type == 51 || proj->type == 117 || proj->type == 41
        || proj->type == 469 || proj->type == 474 || proj->type == 485 || proj->type == 507
        || proj->type == 981 || proj->type == 1006 || proj->type == 120 || proj->type == 284
        || proj->type == 91 || proj->type == 92 || proj->type == 89 || proj->type == 90 || proj->type == 207
        || proj->type == 225 || proj->type == 286 || proj->type == 837
        || (proj->type >= 158 && proj->type <= 161) || proj->type == 763
        || proj->type == 772 || proj->type == 356 || proj->type == 6 || proj->type == 126
        || proj->type == 273 || proj->type == 50 || proj->type == 494 || proj->type == 227
        || proj->type == 44 || proj->type == 45 || proj->type == 80 || proj->type == 22
        || proj->type == 27 || (proj->type >= 122 && proj->type <= 125) || proj->type == 52
        || proj->type == 272 || proj->type == 274 || proj->type == 8 || proj->type == 24
        || proj->type == 21 || proj->type == 93 || proj->type == 590 || proj->type == 408
        || (proj->type >= 542 && proj->type <= 555 && proj->type != 545 && proj->type != 552
            && proj->type != 553)
        /* Boulders (AI_025): no StatusNPC arm (Projectile.cs 9427-9977). */
        || tr_projectile_style25_supported_type(proj->type)
        /* Beams (AI_027): no StatusNPC arm (Projectile.cs 9427-9977).
         * Spore gas (AI_106): no StatusNPC arm either. */
        || tr_projectile_style27_supported_type(proj->type)
        || tr_projectile_style106_supported_type(proj->type))
        return TR_TICK_OK; /* No StatusNPC arm (Projectile.cs 9427-9977). */
    if (proj->type == 583) /* Projectile.cs 9549-9550. */
        return npc_add_buff(sim, npc, 20,
                            60 * tr_rng_next_range(&sim->main_rand, 3, 6, 9550u));
    if (proj->type == 585) /* Clothier's curse. Projectile.cs 9546-9547. */
        return npc_add_buff(sim, npc, 153,
                            60 * tr_rng_next_range(&sim->main_rand, 5, 11, 9547u));
    if (proj->type == 545) { /* Projectile.cs 9587-9588. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9587u) == 0)
            return npc_add_buff(sim, npc, 24,
                                tr_rng_next_range(&sim->main_rand, 60, 240, 9588u));
        return TR_TICK_OK;
    }
    if (proj->type == 553) /* Projectile.cs 9590-9591. */
        return npc_add_buff(sim, npc, 323, tr_rng_next_range(&sim->main_rand, 180, 480, 9591u));
    if (proj->type == 552) { /* Projectile.cs 9593-9594. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9593u) != 0)
            return npc_add_buff(sim, npc, 324,
                                tr_rng_next_range(&sim->main_rand, 120, 320, 9594u));
        return TR_TICK_OK;
    }
    if (proj->type == 19 || proj->type == 113) { /* Projectile.cs 9678-9685. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9679u) == 0)
            return npc_add_buff(sim, npc, proj->type == 19 ? 24 : 44,
                                proj->type == 19 ? 360 : 180);
        return TR_TICK_OK;
    }
    if (proj->type == 33) { /* Thorn Chakram. Projectile.cs 9686-9689. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9687u) == 0)
            return npc_add_buff(sim, npc, 20, 420);
        return TR_TICK_OK;
    }
    if (proj->type == 954 && tr_rng_next_max(&sim->main_rand, 2, 9555u) == 0) {
        /* Projectile.cs 9555-9564. */
        int32_t bt = sim->world.remix_world ? 323 : 24;

        if (tr_rng_next_max(&sim->main_rand, 3, 9560u) == 0)
            return npc_add_buff(sim, npc, bt, tr_rng_next_range(&sim->main_rand, 60, 240, 9561u));
        return npc_add_buff(sim, npc, bt, tr_rng_next_range(&sim->main_rand, 60, 120, 9563u));
    }
    if (proj->type == 954)
        return TR_TICK_OK;
    if (proj->type == 504 || proj->type == 979) {
        /* Projectile.cs 9566-9582. */
        int32_t bt = proj->type == 504 ? 323 : sim->world.remix_world ? 324 : 44;

        if (tr_rng_next_max(&sim->main_rand, 2, 9566u) != 0)
            return TR_TICK_OK;
        if (tr_rng_next_max(&sim->main_rand, 3, 9567u) == 0)
            return npc_add_buff(sim, npc, bt, tr_rng_next_range(&sim->main_rand, 60, 240, 9568u));
        return npc_add_buff(sim, npc, bt, tr_rng_next_range(&sim->main_rand, 60, 120, 9570u));
    }
    if (proj->type == 479) /* Ichor Dart. Projectile.cs 9617-9618. */
        return npc_add_buff(sim, npc, 69,
                            60 * tr_rng_next_range(&sim->main_rand, 7, 15, 9618u));
    if (proj->type == 480 || proj->type == 478) /* Projectile.cs 9614-9615 (the 478 / 480 arm). */
        return npc_add_buff(sim, npc, 39,
                            60 * tr_rng_next_range(&sim->main_rand, 3, 7, 9615u));
    if (proj->type == 497) /* Projectile.cs 9599-9600. */
        return npc_add_buff(sim, npc, 153, tr_rng_next_range(&sim->main_rand, 60, 180, 9600u));
    if (proj->type == 267) { /* Poison Dart. Projectile.cs 9710-9715. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9711u) == 0)
            return npc_add_buff(sim, npc, 20, 3600);
        return npc_add_buff(sim, npc, 20, 1800);
    }
    if (proj->type == 948) { /* Projectile.cs 9698-9701. */
        if (tr_rng_next_max(&sim->main_rand, 6, 9699u) == 0)
            return npc_add_buff(sim, npc, 24,
                                60 * tr_rng_next_range(&sim->main_rand, 2, 4, 9700u));
        return TR_TICK_OK;
    }
    if (proj->type == 35) { /* Sunfury. Projectile.cs 9702-9705. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9703u) == 0)
            return npc_add_buff(sim, npc, 24, 300);
        return TR_TICK_OK;
    }
    if (proj->type == 63) { /* The Dao of Pow. Projectile.cs 9716-9719. */
        if (tr_rng_next_max(&sim->main_rand, 5, 9717u) != 0)
            return npc_add_buff(sim, npc, 31,
                                60 * tr_rng_next_range(&sim->main_rand, 2, 5, 9718u));
        return TR_TICK_OK;
    }
    if (proj->type == 54) { /* Projectile.cs 9706-9708. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9707u) == 0)
            return npc_add_buff(sim, npc, 20, 600);
        return TR_TICK_OK;
    }
    if (proj->type == 15) {
        /* Ball of Fire. Projectile.cs 9667-9673. */
        int32_t bt = sim->world.remix_world ? 323 : 24;

        if (tr_rng_next_max(&sim->main_rand, 2, 9672u) == 0)
            return npc_add_buff(sim, npc, bt, 300);
        return TR_TICK_OK;
    }
    if (proj->type == 287) /* Golden Bullet. Projectile.cs 9650-9651. */
        return npc_add_buff(sim, npc, 72, 120);
    if (proj->type == 285) { /* Nano Bullet. Projectile.cs 9653-9658. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9654u) == 0)
            return npc_add_buff(sim, npc, 31, 180);
        return npc_add_buff(sim, npc, 31, 60);
    }
    if (proj->type == 495) /* Shadowflame Arrow. Projectile.cs 9596-9597. */
        return npc_add_buff(sim, npc, 153,
                            tr_rng_next_range(&sim->main_rand, 120, 300, 9597u));
    if (proj->type == 95 || proj->type == 103 || proj->type == 104
        || proj->type == 482) /* Projectile.cs 9727-9729. */
        return npc_add_buff(sim, npc, 39, 420);
    if (proj->type == 278 || proj->type == 279 || proj->type == 280) /* Projectile.cs 9730-9732. */
        return npc_add_buff(sim, npc, 69, 600);
    if (proj->type == 282 || proj->type == 283) /* Projectile.cs 9733-9735. */
        return npc_add_buff(sim, npc, 70, 600);
    if (proj->type == 253) /* Flower of Frost. Projectile.cs 9675-9676. */
        return npc_add_buff(sim, npc, 324, 480);
    if (proj->type >= 399 && proj->type <= 402) /* Molotov. Projectile.cs 9632-9633. */
        return npc_add_buff(sim, npc, 24,
                            60 * tr_rng_next_range(&sim->main_rand, 3, 7, 9633u));
    if (proj->type == 46) /* Dark Lance. Projectile.cs 9605-9606. */
        return npc_add_buff(sim, npc, 153,
                            tr_rng_next_range(&sim->main_rand, 240, 300, 9606u));
    if (proj->type == 496) /* Shadowflame Hex Doll. Projectile.cs 9601-9602. */
        return npc_add_buff(sim, npc, 153,
                            tr_rng_next_range(&sim->main_rand, 240, 480, 9602u));
    if (proj->type == 524) /* Projectile.cs 9552-9553. */
        return npc_add_buff(sim, npc, 69,
                            60 * tr_rng_next_range(&sim->main_rand, 3, 8, 9553u));
    if (proj->type == 694 || proj->type == 695 || proj->type == 696) {
        /* Projectile.cs 9584-9585. */
        if (pl->set_huntress_t2)
            return npc_add_buff(sim, npc, 204,
                                tr_rng_next_range(&sim->main_rand, 8, 18, 9585u) * 30);
        return TR_TICK_OK;
    }
    if (proj->type == 163 || proj->type == 310 || proj->type == 1008
        || proj->type == 1010 || proj->type == 1011) /* Projectile.cs 9737-9742. */
        return tr_rng_next_max(&sim->main_rand, 3, 9738u) == 0
                   ? npc_add_buff(sim, npc, 24, 600)
                   : npc_add_buff(sim, npc, 24, 300);
    if (proj->type == 1009) /* Projectile.cs 9744-9745. */
        return npc_add_buff(sim, npc, 39, 600);
    if (proj->type == 98) /* Projectile.cs 9746-9747. */
        return npc_add_buff(sim, npc, 20, 600);
    if (proj->type == 184) /* Projectile.cs 9748-9749. */
        return npc_add_buff(sim, npc, 20, 900);
    if (proj->type == 980) /* Projectile.cs 9750-9751. */
        return npc_add_buff(sim, npc, 70, 300);
    /* Projectile.cs 9752-9755. */
    if (proj->type == 265)
        return npc_add_buff(sim, npc, 20, 1800);
    if (proj->type == 355)
        return npc_add_buff(sim, npc, 70, 1800);
    if (proj->type == 664) { /* A.D.D. Projectile.cs 9501-9502. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9501u) == 0)
            return npc_add_buff(sim, npc, 24,
                                60 * tr_rng_next_range(&sim->main_rand, 3, 6, 9502u));
        return TR_TICK_OK;
    }
    if (proj->type == 666) { /* A.D.D.2. Projectile.cs 9504-9505. */
        if (tr_rng_next_max(&sim->main_rand, 2, 9504u) == 0)
            return npc_add_buff(sim, npc, 323,
                                60 * tr_rng_next_range(&sim->main_rand, 3, 9, 9505u));
        return TR_TICK_OK;
    }
    if (proj->type == 668) { /* Ballista pillar shot. Projectile.cs 9507-9508. */
        if (tr_rng_next_max(&sim->main_rand, 3, 9507u) != 0)
            return npc_add_buff(sim, npc, 323,
                                60 * tr_rng_next_range(&sim->main_rand, 6, 9, 9508u));
        return TR_TICK_OK;
    }
    if (tr_projectile_style161_supported_type(proj->type))
        return TR_TICK_OK;
    /* World lane: StatusNPC has no falling star (12) arm. */
    if (proj->type == 1 || proj->type == 2 || proj->type == 3 || proj->type == 12
        || proj->type == 14 || proj->type == 30 || proj->type == 101 || proj->type == 119
        || proj->type == 195 || proj->type == 434 || proj->type == 608
        || proj->type == 688 || proj->type == 689 || proj->type == 690
        /* Gem staff bolts and star cloak stars: no StatusNPC arm. Falling
         * star 955: none either. */
        || (proj->type >= 121 && proj->type <= 126) || (proj->type >= 723 && proj->type <= 726)
        || proj->type == 955
        /* DD2 hostile shots: no StatusNPC arm (Projectile.cs 9427-10184). */
        || proj->type == 662 || proj->type == 671 || proj->type == 675 || proj->type == 676 || proj->type == 681 || proj->type == 683 || proj->type == 682 || proj->type == 685 || proj->type == 686 || proj->type == 687 || (proj->type >= 325 && proj->type <= 329) || proj->type == 345 || proj->type == 346 || proj->type == 347 || proj->type == 348 || proj->type == 349 || proj->type == 350 || proj->type == 352 || proj->type == 1001
        /* Whips: tag buffs above are their only StatusNPC arm. */
        || (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type))
        /* Minions: no StatusNPC arm except 374 above. */
        || (proj->type >= 393 && proj->type <= 395) || proj->type == 374
        || proj->type == 376 || proj->type == 755 || proj->type == 946
        /* AI_026 minions: 266 has no StatusNPC arm; 390-392 above (9623). */
        || proj->type == 266 || (proj->type >= 390 && proj->type <= 392)
        /* Sand ball 32 (AI_010 falling block): no StatusNPC arm
         * (Projectile.cs 9427-12400). */
        || proj->type == 32
        || proj->type == 606 || proj->type == 930 || proj->type == 591 || proj->type == 440
        /* Counterweights: no StatusNPC arm. */
        || proj->type == 541 || (proj->type >= 556 && proj->type <= 561) || proj->type == 491
        || proj->type == 48 || proj->type == 255 || proj->type == 536 || proj->type == 758
        || proj->type == 864 || proj->type == 866 || proj->type == 969 || proj->type == 917
        || proj->type == 876 || proj->type == 712 || proj->type == 632 || proj->type == 510
        || proj->type == 387 || proj->type == 388 || proj->type == 533 || proj->type == 604
        || proj->type == 23 || proj->type == 183 || proj->type == 263 || proj->type == 483
        || (proj->type >= 511 && proj->type <= 513)
        /* Probe-3 water hits: no StatusNPC arm, or the arm runs above
         * (359, 295/296, stuck javelins). */
        || (proj->type >= 57 && proj->type <= 62) || proj->type == 107
        || proj->type == 213 || proj->type == 214 || proj->type == 216 || proj->type == 217
        || proj->type == 219 || proj->type == 220 || proj->type == 223 || proj->type == 224
        || proj->type == 252 || proj->type == 369 || proj->type == 428 || proj->type == 430
        || proj->type == 432 || proj->type == 609 || (proj->type >= 562 && proj->type <= 564)
        || proj->type == 603
        || (proj->type >= 76 && proj->type <= 78) || proj->type == 114 || proj->type == 116
        || proj->type == 118 || proj->type == 173 || proj->type == 359 || proj->type == 206
        || proj->type == 251 || proj->type == 260 || proj->type == 433 || proj->type == 294
        || proj->type == 262 || proj->type == 271 || proj->type == 481 || proj->type == 295
        || proj->type == 296 || proj->type == 297 || proj->type == 317 || proj->type == 407
        || proj->type == 409 || proj->type == 509 || proj->type == 595 || proj->type == 735
        || proj->type == 759 || (proj->type >= 877 && proj->type <= 879) || proj->type == 999
        || proj->type == 598 || proj->type == 636 || proj->type == 614 || proj->type == 971
        || proj->type == 975 || proj->type == 697 || proj->type == 698
        || proj->type == 28 || proj->type == 29 || proj->type == 37 || proj->type == 397
        || proj->type == 470 || proj->type == 516 || proj->type == 517 || proj->type == 519
        || proj->type == 588 || proj->type == 637 || proj->type == 773
        || (proj->type >= 133 && proj->type <= 144) || (proj->type >= 338 && proj->type <= 341)
        /* Spears other than 46 (above): no StatusNPC arm. */
        || (tr_projectile_style19_supported_type(proj->type) && proj->type != 46)
        /* Stardust Dragon: no StatusNPC arm (Projectile.cs 9427-10180). */
        || (proj->type >= 625 && proj->type <= 628)
        || proj->type == 908
        || proj->type == 181 || proj->type == 566 || proj->type == 307 || proj->type == 25 || proj->type == 26 || proj->type == 154 || proj->type == 247 || proj->type == 757 || proj->type == 947 || proj->type == 659 || proj->type == 357 || proj->type == 344 || proj->type == 246 || proj->type == 311 || proj->type == 312 || tr_projectile_style4_supported_type(proj->type) || proj->type == 684 || proj->type == 404 || proj->type == 405 || proj->type == 443 || proj->type == 131 || proj->type == 228 || proj->type == 343 || proj->type == 732 || proj->type == 242 || proj->type == 336 || proj->type == 337 || proj->type == 819 || (proj->type >= 424 && proj->type <= 426) || proj->type == 645 || proj->type == 189 || proj->type == 316 || proj->type == 304 || proj->type == 94 || proj->type == 951 || proj->type == 190 || proj->type == 972 || (proj->type >= 982 && proj->type <= 984) || proj->type == 997 || proj->type == 309 || proj->type == 379 || proj->type == 967 || proj->type == 9 || proj->type == 85 || proj->type == 476 || proj->type == 932 || proj->type == 933 || proj->type == 974 || proj->type == 1020 || proj->type == 754 || proj->type == 756 || proj->type == 931 || proj->type == 587 || proj->type == 968 || proj->type == 169 || proj->type == 973 || proj->type == 985 || proj->type == 927 || proj->type == 950 || proj->type == 503 || proj->type == 660 || proj->type == 642 || proj->type == 644 || (proj->type >= 833 && proj->type <= 835) || proj->type == 818 || proj->type == 963 || proj->type == 976 || proj->type == 856 || proj->type == 654 || proj->type == 164 || proj->type == 108
        || proj->type == 410 || proj->type == 534 || proj->type == 616 || proj->type == 661 || proj->type == 634 || proj->type == 635 || proj->type == 710 || proj->type == 631
        /* Scutlix crosshair 441, Phantasmal Deathray 455, Stardust Guardian
         * explosion 624, Blood Nautilus tears 813: no StatusNPC arm
         * (Projectile.cs 9427-10184). */
        || proj->type == 441 || proj->type == 455 || proj->type == 624 || proj->type == 813
        || (proj->type >= 739 && proj->type <= 752)
        || (proj->type >= 715 && proj->type <= 718) || proj->type == 707
        || proj->type == 699 || proj->type == 700 || proj->type == 16 || proj->type == 79
        /* Explosives (AI_016), the AI_002 thrown family and AI_014 lights: no arm. */
        || proj->type == 53 || proj->type == 185 || proj->type == 196 || proj->type == 450
        || proj->type == 515 || proj->type == 928 || proj->type == 261 || proj->type == 502 || proj->type == 459 || proj->type == 907
        /* Poison dart 477: its only on-hit arm is the Damage-path retarget
         * (Projectile.cs 11100, ported in tr_projectile_crystal_dart_retarget). */
        || proj->type == 477
        || proj->type == 335 || proj->type == 451 || proj->type == 617 || proj->type == 618
        || proj->type == 623 || proj->type == 669 || proj->type == 82 || proj->type == 55
        || proj->type == 129 || proj->type == 288 || proj->type == 96
        || proj->type == 445
        || proj->type == 459
        /* Mechanic wrench 582, golf ball 721: no StatusNPC arm (critters lane).
         * Golf balls 739-752: no StatusNPC arm either. Nebula Blaze 635:
         * only the 634/635 immunity arm (Projectile.cs 11395-11397). */
        || proj->type == 582 || proj->type == 721 || proj->type == 669 || proj->type == 880 || proj->type == 929
        || proj->type == 88 || proj->type == 248 || proj->type == 302 || proj->type == 323
        || proj->type == 389 || proj->type == 484 || proj->type == 592
        /* aiStyle 1 gap probes: Bone Glove skull 532, Moon Lord bullet/arrows
         * 638-640, Sky Dragon's Fury shot 709, Volatile Gelatin Ball 937: no
         * StatusNPC arm (Projectile.cs 9427-10200). */
        || proj->type == 532 || proj->type == 638 || proj->type == 639
        || proj->type == 640 || proj->type == 709 || proj->type == 937
        /* Empress star 728 / Super Star Cannon beam 729: no StatusNPC arm
         * (Projectile.cs 9427-10200). Lantern 918 / Flame sac 995: none
         * either. */
        || proj->type == 728 || proj->type == 729
        || proj->type == 918 || proj->type == 995
        /* Nail 514 (AI_093), First Fractal 857 (AI_168), pellet-storm core
         * 871 (AI_172) and Reaping scythe 916 (AI_176): no StatusNPC arm
         * (Projectile.cs 9427-9756). */
        || proj->type == 514 || proj->type == 857 || proj->type == 871
        || proj->type == 916
        /* Lihzahrd power sphere 656 (AI_127): no StatusNPC arm.
         * Sky Dragon's Fury 708 (AI_142 held): none either. Trap blade
         * 186, flame trap 187, Magical Harp 434, Ancient Doom 565, Solar
         * Eruption pillar 607, shadow hand 964: none either
         * (Projectile.cs 9427-12400). */
        || proj->type == 656 || proj->type == 708
        || proj->type == 186 || proj->type == 187 || proj->type == 434
        || proj->type == 565 || proj->type == 607 || proj->type == 964
        || tr_projectile_style29_supported_type(proj->type)
        /* Boomerangs other than 19 / 33 / 113 (arms above). */
        || (tr_projectile_style3_supported_type(proj->type) && proj->type != 19
            && proj->type != 33 && proj->type != 113)
        || tr_projectile_style16_supported_type(proj->type)
        || tr_projectile_style2_supported_type(proj->type)
        /* SporeTrap 567 / SporeTrap2 568 (AI_105): no StatusNPC case. */
        || proj->type == 567 || proj->type == 568
        /* Flaming Jack 321, Phantasmal Bolt 462, Vortex Vortex portal 579,
         * Queen Slime hook 935, Deerclops ranged 962, DD2 Ballista bolt
         * 680: no StatusNPC arm (Projectile.cs 9427-9756). */
        || proj->type == 321 || proj->type == 462 || proj->type == 579
        || proj->type == 935 || proj->type == 962 || proj->type == 680)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusNPC type=%d Projectile.cs 9427",
                                (int)proj->type);
}

static int32_t *proj_npc_immunity_array(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 10313-10317: Stardust Dragon segments 626-628 use the
     * head's localNPCImmunity (FindStardustDragonHeadOfOwner, Projectile.cs
     * 30420-30428), for the flag5 test and the hit write at 11475. */
    int32_t h;

    if (proj->type == 626 || proj->type == 627 || proj->type == 628) {
        for (h = 0; h < 1000 && h < sim->projectile_count; h++) {
            tr_tick_projectile_t *head = &sim->projectiles[h];

            if (head->active && head->owner == proj->owner && head->type == 625)
                return head->local_npc_immunity;
        }
    }
    return proj->local_npc_immunity;
}

/* Projectile.Damage source multiplier `num`, computed once before the NPC
 * loop and applied as modifiers.SourceDamage *= num. Projectile.cs
 * 10209-10308, 10575. */
/* Per-call scratch, not sim state: written before every read in the same call
 * (docs/mutable-statics.tsv review, npc-combat lane). */
static float s_damage_num = 1.0f;

static float damage_num(const tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    static const float k968[24] = { 1.5f, 1.0f, 1.5f, 0.1f, 1.0f, 1.0f, 1.0f, 0.25f,
                                    1.0f, 0.75f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                                    0.5f, 1.5f, 1.6f, 1.8f, 1.9f, 1.7f, 2.0f, 1.9f };
    float num = 1.0f;
    int32_t t = proj->type;

    if (proj_type_ok(t) && tr_proj_sets_is_arocket_that_deals_double_damage_to_primary_enemy(t)
        && proj->time_left > 3)
        num *= 2.0f;
    if (proj_type_ok(t) && tr_proj_sets_is_amine_that_deals_triple_damage_when_stationary(t)
        && (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                + proj->velocity.y * proj->velocity.y)) < 0.5f)
        num *= 3.0f;
    if (t == 34 && proj->penetrate == 1)
        num *= 1.0f;
    if (proj->ai_style == 15 && proj->ai[0] == 0.0f)
        num *= 1.2f;
    if (proj->ai_style == 15 && (proj->ai[0] == 1.0f || proj->ai[0] == 2.0f))
        num *= 2.0f;
    if (t == 877 || t == 879 || t == 878) {
        const tr_tick_player_t *op = &sim->players[proj->owner];
        float len = (float)sqrt((double)(op->velocity.x * op->velocity.x
                                         + op->velocity.y * op->velocity.y));

        num = 0.1f + len / 7.0f * 0.9f;
    }
    if (t == 968) {
        int32_t k = (int32_t)proj->ai[1];

        num = (k >= 0 && k < 24) ? k968[k] : 1.0f;
    }
    if (t == 533 && proj->local_ai[2] >= 40.0f)
        num *= 0.5f;
    return num;
}

static int zap_solid(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int *out)
{
    /* Collision.SolidTiles(position, width, height). Collision.cs 2470. */
    tr_collision_query_t cq;

    combat_init_cq(sim, &cq);
    return tr_collision_solid_tiles(&cq, (int32_t)(proj->position.x / 16.0f),
                                    (int32_t)((proj->position.x + (float)proj->width) / 16.0f),
                                    (int32_t)(proj->position.y / 16.0f),
                                    (int32_t)((proj->position.y + (float)proj->height) / 16.0f),
                                    out);
}

/* Zapinator 876 on an NPC hit. Projectile.cs 10395-10463. */
static int zapinator_scramble(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_rng_stream_t *r = &sim->main_rand;
    tr_tick_vec2_t v;
    int solid = 0, rc;

    if (tr_rng_next_max(r, 20, 10397u) == 0) {
        proj->tile_collide = 0;
        proj->position.x += (float)tr_rng_next_range(r, -256, 257, 10399u);
    }
    if (tr_rng_next_max(r, 20, 10402u) == 0) {
        proj->tile_collide = 0;
        proj->position.y += (float)tr_rng_next_range(r, -256, 257, 10404u);
    }
    if (tr_rng_next_max(r, 2, 10407u) == 0)
        proj->tile_collide = 0;
    if (tr_rng_next_max(r, 3, 10410u) != 0) {
        float m;

        v = proj->position;
        m = (float)tr_rng_next_range(r, 0, 40, 10412u);
        proj->position.x -= proj->velocity.x * m;
        proj->position.y -= proj->velocity.y * m;
        if (proj->tile_collide) {
            rc = zap_solid(sim, proj, &solid);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->tile_collide && solid) {
            proj->position = v;
            m = (float)tr_rng_next_range(r, 0, 40, 10415u);
            proj->position.x -= proj->velocity.x * m;
            proj->position.y -= proj->velocity.y * m;
            solid = 0;
            if (proj->tile_collide) {
                rc = zap_solid(sim, proj, &solid);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->tile_collide && solid)
                proj->position = v;
        }
    }
    proj->velocity.x *= 0.6f;
    proj->velocity.y *= 0.6f;
    if (tr_rng_next_max(r, 7, 10422u) == 0)
        proj->velocity.x += (float)tr_rng_next_range(r, 30, 31, 10423u) * 0.01f;
    if (tr_rng_next_max(r, 7, 10425u) == 0)
        proj->velocity.y += (float)tr_rng_next_range(r, 30, 31, 10426u) * 0.01f;
    proj->damage = (int32_t)((double)proj->damage * 0.9);
    proj->knock_back *= 0.9f;
    if (tr_rng_next_max(r, 20, 10430u) == 0)
        proj->knock_back *= 10.0f;
    if (tr_rng_next_max(r, 50, 10433u) == 0)
        proj->damage *= 10;
    if (tr_rng_next_max(r, 7, 10436u) == 0) {
        v = proj->position;
        proj->position.x += (float)tr_rng_next_range(r, -64, 65, 10438u);
        solid = 0;
        if (proj->tile_collide) {
            rc = zap_solid(sim, proj, &solid);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->tile_collide && solid)
            proj->position = v;
    }
    if (tr_rng_next_max(r, 7, 10443u) == 0) {
        v = proj->position;
        proj->position.y += (float)tr_rng_next_range(r, -64, 65, 10445u);
        solid = 0;
        if (proj->tile_collide) {
            rc = zap_solid(sim, proj, &solid);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->tile_collide && solid)
            proj->position = v;
    }
    if (tr_rng_next_max(r, 14, 10450u) == 0)
        proj->velocity.x *= -1.0f;
    if (tr_rng_next_max(r, 14, 10453u) == 0)
        proj->velocity.y *= -1.0f;
    if (tr_rng_next_max(r, 10, 10456u) == 0) {
        float m = (float)tr_rng_next_range(r, 1, 201, 10457u) * 0.0005f;

        proj->velocity.x *= m;
        proj->velocity.y *= m;
    }
    proj->ai[1] = proj->tile_collide ? 0.0f : 1.0f;
    proj->net_update = 1;
    return TR_TICK_OK;
}

static int apply_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     tr_tick_npc_t *npc, int32_t i, int *flag4)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int flag;
    int crit;
    int rc;
    int32_t dealt;
    int32_t hit_damage = 1;
    float hit_knockback = 0.0f;
    int32_t hit_dir = 0;
    int32_t dir_at_modifiers = 0;
    int32_t banner;
    float luck;
    float num3;
    float source_mul = s_damage_num; /* SourceDamage *= num. Projectile.cs 10575. */
    float source_base = 0.0f;
    int yoyo_cut = 0;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "projectile owner out of range Projectile.cs 10310");
    pl = &sim->players[owner];
    flag = !proj->npc_proj && !proj->trap;

    if (!combat_supported_proj(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage hit type=%d Projectile.cs 10385",
                                (int)proj->type);
    }
    if (vanilla_cannot_damage(proj)) {
        /* Projectile.cs 10194-10195: Damage returns before any hit. */
        *flag4 = 0;
        return TR_TICK_OK;
    }
#if TR_NPC_COMBAT_LANE_PENDING == 3
    if (!combat_listed_npc(npc->type))
        fprintf(stderr, "GATE-PROBE npc type=%d proj type=%d\n", (int)npc->type,
                (int)proj->type);
#endif
    /* The NPC-type arms of Projectile.Damage (Projectile.cs 10330-11230:
     * guide / clothier, jellyfish zaps, 414 inflate, OOA traps, EoW and
     * destroyer resistances, Cultist resistance, vampires, werewolf, Ghost
     * reflect, Horseman pumpkin) and StrikeNPC (NPC.cs 65709-65945) are
     * ported; the per-type HitEffect, checkDead and NPCLoot paths fail
     * closed on their own. */
    if (proj->type == 876) { /* Before the reflect check (10466). */
        rc = zapinator_scramble(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        /* Projectile.cs 10467-10469: For the Worthy reflects falling stars
         * (SuperStar 728, StarCannonStar 955) off set NPCs. */
        int flag11 = npc->reflects_projectiles != 0;

        if (sim->world.get_good_world
            && (proj->type == 955 || proj->type == 728)
            && npc->type >= 0
            && tr_npc_sets_reflect_star_shots_in_for_the_worthy(npc->type))
            flag11 = 1;
        /* Projectile.cs 10471-10475. Reflect then return from Damage.
         * CanReflectProjectile (NPC.cs 50307) is the hitbox intersect that
         * already happened to enter Damage. */
        if (flag11 && can_be_reflected(proj)) {
            rc = reflect_projectile(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            *flag4 = 0;
            return TR_TICK_OK;
        }
    }
    if (proj->type == 442) {
        /* Electrosphere missile: flag13, Kill() and return from Damage.
         * Projectile.cs 10495-10497, 10567-10570. */
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        *flag4 = 0;
        return TR_TICK_OK;
    }
    if (proj->type == 604) {
        /* Projectile.cs 10477-10478: Counterweight at the NPC centre. */
        rc = combat_counterweight(sim, owner, npc->position.x + (float)(npc->width / 2),
                                  npc->position.y + (float)(npc->height / 2), proj->damage,
                                  proj->knock_back);
        if (rc != TR_TICK_OK)
            return rc;
    }

    crit = 0;
    if (flag) {
        /* DamageType.UseStandardCritCalcs is true for Ranged/Default.
         * CritChance is proj->_crit. Projectile.cs 10628. */
        int32_t dcls = (proj_type_ok(proj->type) && proj->type < TR_PROJECTILE_DEFAULTS_COUNT)
            ? tr_projectile_defaults__damageClass_type_id(proj->type) : 0;

        /* Summon (6) and SummonMeleeSpeed (7) skip the roll
         * (VanillaDamageClasses.cs 66 / 89). */
        if (dcls != 6 && dcls != 7
            && tr_rng_next_max(&sim->main_rand, 100, 10628u) < proj->crit)
            crit = 1;
        /* Monk set extra crit. Projectile.cs 10632-10639. */
        if (proj->type >= 688 && proj->type <= 690) {
            if (pl->set_monk_t3) {
                if (tr_rng_next_max(&sim->main_rand, 4, 10634u) == 0)
                    crit = 1;
            } else if (pl->set_monk_t2
                       && tr_rng_next_max(&sim->main_rand, 6, 10637u) == 0) {
                crit = 1;
            }
        }
    }

    {
        int32_t tag_flat = 0;
        float scaling = 0.0f;
        int is_minion;

        is_minion = proj->minion || proj->sentry
            || (proj_type_ok(proj->type)
                && (tr_proj_sets_minion_shot(proj->type)
                    || tr_proj_sets_sentry_shot(proj->type)));
        if (flag && is_minion) {
            /* Projectile.cs 10657-10750. Tag buffs 307/309/313/310/315/326/
             * 319/316/340. Spawn arms 916/918 stay fail-closed. */
            int32_t j;
            int flag14 = 0;
            int flag15 = 0;
            int flag16 = 0;
            int flag17 = 0;
            int flag18 = 0;
            int flag19 = 0;
            int flag20 = 0;
            int flag21 = 0;
            int flag22 = 0;
            int32_t num6 = 0;
            float num13;

            for (j = 0; j < TR_NPC_MAX_BUFFS; j++) {
                if (npc->buff_time[j] < 1)
                    continue;
                switch (npc->buff_type[j]) {
                case 307:
                    flag14 = 1;
                    break;
                case 309:
                    flag15 = 1;
                    break;
                case 313:
                    flag16 = 1;
                    break;
                case 310:
                    flag17 = 1;
                    break;
                case 315:
                    flag18 = 1;
                    break;
                case 326:
                    flag19 = 1;
                    break;
                case 319:
                    flag21 = 1;
                    break;
                case 316:
                    flag22 = 1;
                    break;
                case 340:
                    flag20 = 1;
                    break;
                default:
                    break;
                }
            }
            if (flag16 || flag17)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented minion tag spawn Projectile.cs 10657");
            if (flag14)
                num6 += 4;
            if (flag18)
                num6 += 6;
            if (flag19)
                num6 += 7;
            if (flag20)
                num6 += 6;
            if (flag15)
                num6 += 9;
            if (flag21) {
                num6 += 8;
                if (tr_rng_next_max(&sim->main_rand, 100, 10718u) < 12)
                    crit = 1;
            }
            if (flag22) {
                num6 += 20;
                if (tr_rng_next_max(&sim->main_rand, 10, 10733u) == 0)
                    crit = 1;
                /* RequestParticleSpawn(RainbowRodHit, Center). Projectile.cs 10736. */
                rc = tr_projectile_rainbow_rod_hit(sim, proj->position.x + (float)(proj->width / 2),
                                                   proj->position.y + (float)(proj->height / 2),
                                                   0.0f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            num13 = 1.0f;
            if (proj_type_ok(proj->type))
                num13 = f32_from_u32(
                    tr_proj_sets_summon_tag_damage_multiplier_bits(proj->type));
            tag_flat = (int32_t)((float)num6 * num13);
        }

        if (flag && proj_counts_as_melee(proj->type) && pl->parry_damage_buff
            && !(proj_type_ok(proj->type)
                 && tr_proj_sets_dont_apply_parry_damage_buff(proj->type))) {
            scaling += 4.0f;
            pl->parry_damage_buff = 0u;
            player_clear_buff_type(pl, 198);
        }

        /* Projectile.cs 10576-10581, 10643: Stardust Dragon segments scale
         * with the head's size; SourceDamage *= num5 / 1000. */
        {
            float num5 = 1000.0f;

            if (proj_type_ok(proj->type) && tr_proj_sets_stardust_dragon(proj->type)) {
                float value = (proj->scale - 1.0f) * 100.0f;

                if (value < 0.0f)
                    value = 0.0f;
                if (value > 50.0f)
                    value = 50.0f;
                num5 = (float)(int32_t)(num5 * (1.0f + value * 0.23f));
            }
            if (proj_type_ok(proj->type) && tr_proj_sets_storm_tiger(proj->type)) {
                /* Projectile.cs 10583-10586. */
                int32_t num7 = pl->owned_projectile_counts[831] - 1;

                if (num7 < 0)
                    num7 = 0;
                num5 = (float)(int32_t)(num5 * (1.0f + (float)num7 * 0.4f));
            }
            if (proj->type == 818) {
                /* Projectile.cs 10588-10591. */
                int32_t num8 = pl->owned_projectile_counts[831] - 1;

                if (num8 < 0)
                    num8 = 0;
                num5 = (float)(int32_t)(num5 * (1.5f + (float)num8 * 0.4f));
            }
            if (proj->type == 963) {
                /* Projectile.cs 10594-10605. CountEnemiesWhoAreImmuneToMeRightNow
                 * (11971) at the cap returns from Damage(). */
                int32_t num9 = pl->owned_projectile_counts[970] - 1;
                int32_t num10, cnt = 0, q;
                float num11 = sim->world.hard_mode ? 1.3f : 0.55f;
                const int32_t *imm = proj_npc_immunity_array(sim, proj);

                if (num9 < 0)
                    num9 = 0;
                num10 = 3 + num9 / 2;
                for (q = 0; q < 200; q++) {
                    if (imm[q] > 0) {
                        cnt++;
                        if (cnt >= num10)
                            break;
                    }
                }
                if (cnt >= num10) {
                    *flag4 = 0;
                    return TR_TICK_OK;
                }
                num5 = (float)(int32_t)(num5 * (1.0f + (float)num9 * num11));
            }
            if (num5 != 1000.0f)
                source_mul *= num5 / 1000.0f;
        }
        /* Projectile.cs 10607-10608: Hive Pack wasps. */
        if (flag && proj->type == 189 && pl->strong_bees)
            source_base += 5.0f;
        num3 = proj->knock_back;
        if (proj->type == 963)
            num3 *= 0.25f; /* Projectile.cs 10551-10552. */
        if (proj->type >= 877 && proj->type <= 879) {
            /* Projectile.cs 10546-10550. */
            float plen = (float)sqrt((double)(pl->velocity.x * pl->velocity.x
                                              + pl->velocity.y * pl->velocity.y));

            num3 *= plen / 7.0f;
        }
        if (proj->type == 261
            && (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                    + proj->velocity.y * proj->velocity.y)) < 3.5f) {
            /* Boulder of Earth. Projectile.cs 11130-11133: SourceDamage /= 2,
             * knockback /= 2. */
            source_mul *= 0.5f;
            num3 /= 2.0f;
        }
        /* Projectile.cs 10769. NextVector2FromRectangle always runs for flag. */
        if (flag) {
            float pxw = (float)tr_f32_to_i32(npc->position.x)
                + (float)tr_rng_next_double(&sim->main_rand, 761u) * (float)npc->width;
            float pyw = (float)tr_f32_to_i32(npc->position.y)
                + (float)tr_rng_next_double(&sim->main_rand, 761u) * (float)npc->height;

            rc = swing_particles(sim, proj, pxw, pyw);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* GetIncomingStrikeModifiers captured the hit direction first
         * (Projectile.cs 10480); the arm below only turns the projectile. */
        dir_at_modifiers = proj->direction;
        if (proj->type == 951) {
            /* Flinx hop off the target. Projectile.cs 10825-10832. */
            float fx = (npc->position.x + (float)(npc->width / 2))
                - (proj->position.x + (float)(proj->width / 2));
            float fy = (npc->position.y + (float)(npc->height / 2))
                - (proj->position.y + (float)(proj->height / 2));

            if ((fx == 0.0f && fy == 0.0f) || isnan(fx) || isnan(fy)) {
                fx = 0.0f;
            } else {
                vec2_normalize_fna(&fx, &fy);
            }
            fx += (-0.5f + (float)tr_rng_next_double(&sim->main_rand, 10826u)) * 13.0f;
            proj->velocity.x = fx;
            proj->velocity.y = -5.0f;
            proj->net_update = 1;
        }
        if (proj->type == 612 || proj->type == 953 || proj->type == 978)
            proj->direction = pl->direction; /* Projectile.cs 10837-10839. */
        else if (proj->type == 624) {
            /* Stardust Cell staff shot: knockback scales with the target's
             * resist and the hit always faces away from the projectile.
             * Projectile.cs 10840-10853 (num3 = knockBack at 10846). */
            float num21 = 1.0f;

            if (npc->knock_back_resist > 0.0f)
                num21 = 1.0f / npc->knock_back_resist;
            proj->knock_back = 4.0f * num21;
            num3 = proj->knock_back;
            proj->direction = npc->position.x + (float)(npc->width / 2)
                < proj->position.x + (float)(proj->width / 2) ? 1 : -1;
        }
        if (proj->ai_style == 16) {
            /* Explosive contact: short fuse, face away. Projectile.cs
             * 10852-10859 (critters lane). */
            if (proj->time_left > 3)
                proj->time_left = 3;
            if (npc->position.x + (float)(npc->width / 2)
                < proj->position.x + (float)(proj->width / 2))
                proj->direction = -1;
            else
                proj->direction = 1;
        }
        if (proj->ai_style == 68) {
            /* Projectile.cs 10861-10868. */
            if (proj->time_left > 3)
                proj->time_left = 3;
            proj->direction = npc->position.x + (float)(npc->width / 2)
                < proj->position.x + (float)(proj->width / 2) ? -1 : 1;
        } else if (proj->ai_style == 50) {
            /* Projectile.cs 10870-10875. */
            proj->direction = npc->position.x + (float)(npc->width / 2)
                < proj->position.x + (float)(proj->width / 2) ? -1 : 1;
        }
        if (proj->type == 509) {
            /* Projectile.cs 10883-10893: Crimson Rod... 504 splinters from
             * GetProjectileSource_FromThis. */
            int32_t num22 = tr_rng_next_range(&sim->main_rand, 2, 6, 10884u), k;
            size_t pk = (size_t)(proj - sim->projectiles);

            for (k = 0; k < num22; k++) {
                float v3x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 10886u);
                float v3y = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 10886u);
                float inv, m;
                int32_t num23 = (int32_t)((double)proj->damage * 0.5), ps = 1000;

                v3x += proj->velocity.x * 3.0f;
                v3y += proj->velocity.y * 3.0f;
                inv = 1.0f / (float)sqrt((double)(v3x * v3x + v3y * v3y));
                v3x *= inv;
                v3y *= inv;
                m = (float)tr_rng_next_range(&sim->main_rand, 35, 81, 10889u) * 0.1f;
                v3x *= m;
                v3y *= m;
                rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                       proj->position.y + (float)(proj->height / 2), v3x, v3y,
                                       504, num23, proj->knock_back * 0.2f, proj->owner, 0.0f,
                                       0.0f, 0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                combat_stack_parent(sim, ps, pk);
            }
        }
        if (proj->ai_style != 16 && proj->ai_style != 68 && proj->ai_style != 50
            && proj->type == 908) {
            /* Projectile.cs 10876-10881 (else-if after aiStyle 16/68/50). */
            proj->direction = npc->position.x + (float)(npc->width / 2)
                < proj->position.x + (float)(proj->width / 2) ? -1 : 1;
        }
        if (proj->type == 659)
            proj->time_left = 0; /* Projectile.cs 10915-10916. */
        if ((proj->type == 476 || proj->type == 950) && !proj->npc_proj) {
            /* Projectile.cs 10895-10901. */
            float ox = pl->position.x + (float)(pl->width / 2);

            proj->direction = npc->position.x + (float)(npc->width / 2) < ox ? -1 : 1;
        }
        if (proj->type == 604) {
            /* Projectile.cs 10794-10797. */
            proj->friendly = 0;
            proj->ai[1] = 1000.0f;
        }
        if (proj->type >= 511 && proj->type <= 513) {
            /* Projectile.cs 10910-10913. */
            proj->ai[1] += 1.0f;
            proj->net_update = 1;
        }
        if (proj->type == 524) {
            /* Projectile.cs 10918-10922. */
            proj->net_update = 1;
            proj->ai[0] += 50.0f;
        }
        if (proj->type == 598 || proj->type == 636 || proj->type == 614 || proj->type == 971
            || proj->type == 975) {
            /* Javelins stick to the NPC. Projectile.cs 10903-10908. */
            proj->ai[0] = 1.0f;
            proj->ai[1] = (float)i;
            proj->velocity.x = (npc->position.x + (float)(npc->width / 2)
                                - (proj->position.x + (float)(proj->width / 2))) * 0.75f;
            proj->velocity.y = (npc->position.y + (float)(npc->height / 2)
                                - (proj->position.y + (float)(proj->height / 2))) * 0.75f;
            proj->net_update = 1;
        }
        if (proj->ai_style == 39) {
            /* Chomper latches onto this NPC. Projectile.cs 10926-10936. */
            if (proj->ai[1] == 0.0f) {
                proj->ai[1] = (float)((int32_t)(npc - sim->npcs) + 1);
                proj->net_update = 1;
            }
            if (pl->position.x + (float)(pl->width / 2)
                < proj->position.x + (float)(proj->width / 2))
                proj->direction = 1;
            else
                proj->direction = -1;
        }
        if (proj->type == 41 && proj->time_left > 1)
            proj->time_left = 1; /* Hellfire Arrow. Projectile.cs 10938-10939. */

        if (proj->ai_style == 99) {
            /* Yoyo hit. Projectile.cs 10941-10960. */
            float ncx = npc->position.x + (float)(npc->width / 2);
            float ncy = npc->position.y + (float)(npc->height / 2);

            rc = combat_counterweight(sim, owner, ncx, ncy, proj->damage, proj->knock_back);
            if (rc != TR_TICK_OK)
                return rc;
            proj->direction = ncx < pl->position.x + (float)(pl->width / 2) ? -1 : 1;
            if (proj->ai[0] >= 0.0f) {
                float vx = proj->position.x + (float)(proj->width / 2) - ncx;
                float vy = proj->position.y + (float)(proj->height / 2) - ncy;
                float len = (float)sqrt((double)(vx * vx + vy * vy));
                tr_collision_query_t cq99;

                /* Vector2.Normalize. FNA Vector2.cs 712. */
                vx *= 1.0f / len;
                vy *= 1.0f / len;
                proj->velocity.x *= -0.5f;
                proj->velocity.y *= -0.5f;
                proj->velocity.x += vx * 16.0f;
                proj->velocity.y += vy * 16.0f;
                proj->net_update = 1;
                proj->local_ai[0] += 20.0f;
                combat_init_cq(sim, &cq99);
                if (!tr_collision_can_hit(&cq99, proj->position.x, proj->position.y,
                                          proj->width, proj->height, pl->position.x,
                                          pl->position.y, pl->width, pl->height)) {
                    proj->local_ai[0] += 40.0f;
                    yoyo_cut = 1;
                }
            }
        }

        /* Item.NPCtoBanner (Item.cs 1897) never returns negative: named
         * cases and the table are >= 0, the vanilla default is 0. */
        banner = npc_to_banner(npc_banner_id(npc));
        if (flag && banner >= 0) {
            int32_t my = sim->world.my_player;
            if (my >= 0 && my < TR_TICK_SIM_PLAYER_CAP)
                sim->players[my].last_creature_hit = banner;
        }

        luck = flag ? pl->luck : 0.0f;
        {
            /* num19 (Projectile.cs 10757-11017) -> TargetDamageMultiplier *=
             * num19 / 1000 (11187), after the banner factor (10989). */
            float num19 = 1000.0f;
            float tmul = flag ? tr_player_banner_offense_mul(sim, npc) : 1.0f;

            if ((proj->type >= 400 && proj->type <= 402) && npc->type >= 13
                && npc->type <= 15) {
                /* Molotov fire on the Eater of Worlds. Projectile.cs 10799-10803. */
                num19 = (float)(int32_t)((double)num19 * 0.65);
                if (proj->penetrate > 1)
                    proj->penetrate--;
            }
            if (proj->type == 710) {
                /* Projectile.cs 10805: no solid tile in Searches.Down(12). */
                const tr_world_t *w710 = &sim->ck->world;
                int32_t ox = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) >> 4;
                int32_t oy = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) >> 4;
                int32_t k2, found = 0;

                for (k2 = 0; k2 < 12 && oy + k2 < sim->world.max_tiles_y && !found; k2++) {
                    int32_t ty = oy + k2;
                    size_t id;
                    int32_t tt;

                    /* IsSolid: InWorld(x, y, 10), active(), Main.tileSolid. */
                    if (ox < 10 || ox >= sim->world.max_tiles_x - 10 || ty < 10
                        || ty >= sim->world.max_tiles_y - 10)
                        continue;
                    id = tr_tile_id(w710, ox, ty);
                    tt = (int32_t)w710->tile_type[id];
                    if ((w710->state[id].bits & TR_STATE_ACTIVE) && tt >= 0 && tt < 699
                        && sim->world.tile_solid[tt])
                        found = 1;
                }
                if (!found)
                    num19 = (float)(int32_t)(num19 * 1.5f);
            }
            if (proj->type == 504 || proj->type == 954 || proj->type == 979) {
                /* Projectile.cs 10806-10809. */
                float num20 = (60.0f - proj->ai[0]) / 2.0f;

                proj->ai[0] += num20;
            }
            if (proj->ai_style == 3 && proj->type != 301 && proj->type != 866
                && proj->type != 902) {
                /* Boomerang turns back on its first hit. Projectile.cs
                 * 10813-10824; 106 runs LightDisc_Bounce first. */
                if (proj->ai[0] == 0.0f) {
                    if (proj->type == 106) {
                        rc = tr_projectile_light_disc_bounce_hit(sim, proj);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    proj->velocity.x = 0.0f - proj->velocity.x;
                    proj->velocity.y = 0.0f - proj->velocity.y;
                    proj->net_update = 1;
                }
                proj->ai[0] = 1.0f;
            } else if (proj->type == 582 || proj->type == 902) {
                /* Projectile.cs 10833-10836 (critters lane). */
                if (proj->ai[0] != 0.0f)
                    proj->direction *= -1;
            }
            if (yoyo_cut)
                num19 = (float)(int32_t)((double)num19 * 0.75); /* 10958 */
            if (proj->type == 1002)
                num19 /= 2.0f;
            if (proj->trap && npc->type >= 0 && tr_npc_sets_belongs_to_invasion_old_ones_army(npc->type))
                num19 /= 2.0f; /* Projectile.cs 10762-10763. */
            if (proj->type == 482 && (npc->ai_style == 6 || npc->ai_style == 37))
                num19 /= 2.0f;
            if (proj->type == 856) {
                /* Projectile.cs 10963-10964. */
                tr_collision_query_t cq856;

                combat_init_cq(sim, &cq856);
                if (!tr_collision_can_hit(&cq856, proj->position.x, proj->position.y,
                                          proj->width, proj->height, pl->position.x,
                                          pl->position.y, pl->width, pl->height))
                    num19 = (float)(int32_t)((double)num19 * 0.75);
            }
            if (tr_npc_expert_mode(sim)
                && (proj->type == 30 || proj->type == 397 || proj->type == 517
                    || proj->type == 28 || proj->type == 37 || proj->type == 516
                    || proj->type == 29 || proj->type == 470 || proj->type == 637
                    || proj->type == 108 || proj->type == 281 || proj->type == 588
                    || proj->type == 519 || proj->type == 773 || proj->type == 183
                    || proj->type == 181 || proj->type == 566 || proj->type == 1002)
                && npc->type >= 13 && npc->type <= 15)
                num19 = (float)((int32_t)num19 / 5); /* Projectile.cs 10992-10994, int num19. */
            if (tr_npc_expert_mode(sim) && proj->type == 280
                && ((npc->type >= 134 && npc->type <= 136) || npc->type == 139))
                num19 = (float)(int32_t)((double)num19 * 0.75); /* Projectile.cs 10996-10997. */
            if (sim->world.net_mode != 2 && npc->type == 439 && proj->type >= 0
                && proj_type_ok(proj->type) && tr_proj_sets_cultist_is_resistant_to(proj->type))
                num19 = (float)(int32_t)(num19 * 0.75f); /* Projectile.cs 11000-11001. */
            if (proj->type == 323 && (npc->type == 159 || npc->type == 158))
                num19 *= 10.0f; /* Stake vs vampires. Projectile.cs 11013-11014. */
            if (proj->type == 981 && npc->type == 104)
                num19 *= 3.0f; /* Projectile.cs 11016-11017. */
            if (num19 != 1000.0f)
                tmul *= num19 / 1000.0f;
            if (proj->ai_style == 15) {
                /* Projectile.cs 11176-11183. */
                if (proj->ai[0] == 0.0f)
                    num3 *= 0.35f;
                if (proj->ai[0] == 6.0f)
                    num3 *= 0.5f;
            }
            rc = to_hit_info(sim, npc, proj, crit, num3, luck,
                             (float)tag_flat, scaling, tmul,
                             source_mul, source_base, &hit_damage, &hit_knockback, &hit_dir);
        }
        if (rc != TR_TICK_OK)
            return rc;
        hit_dir = dir_at_modifiers;
        if (proj->type == 707 || proj->type == 699 || proj->type == 697 || proj->type == 708
            || proj->type == 759 || proj->ai_style == 15
            || (proj->ai_style >= 188 && proj->ai_style <= 191)) {
            /* HitDirectionOverride. Projectile.cs 11162-11169, 11176-11177, 11187. */
            float ocx = pl->position.x + (float)(pl->width / 2);

            hit_dir = ocx < npc->position.x + (float)(npc->width / 2) ? 1 : -1;
        }
    }

    /* Whip multihit penalty, run after ToHitInfo (tML moves it into the
     * OnHit block). Projectile.cs 11043-11067. */
    switch (proj->type) {
    /* Projectile.cs 11023-11029 and 11072-11073. */
    case 265: proj->damage = (int32_t)((double)proj->damage * 0.75); break;
    case 355: proj->damage = (int32_t)((double)proj->damage * 0.75); break;
    case 242: proj->damage = (int32_t)((double)proj->damage * 0.85); break;
    case 323: proj->damage = (int32_t)((double)proj->damage * 0.9); break; /* 11075 */
    case 309: proj->damage = (int32_t)((double)proj->damage * 0.85); break; /* 11084 */
    case 85: proj->damage = (int32_t)((double)proj->damage * 0.85); break; /* 11036 */
    case 931: proj->damage = (int32_t)((double)proj->damage * 0.8); break; /* 11069 */
    case 950: proj->damage = (int32_t)((double)proj->damage * 0.98); break; /* 11094 */
    case 841: proj->damage = (int32_t)((double)proj->damage * 0.5); break;
    case 914: proj->damage = (int32_t)((double)proj->damage * 0.6); break;
    case 952: proj->damage = (int32_t)((double)proj->damage * 0.9); break;
    case 913: proj->damage = (int32_t)((double)proj->damage * 0.66); break;
    case 912: proj->damage = (int32_t)((double)proj->damage * 0.7); break;
    case 847: proj->damage = (int32_t)((double)proj->damage * 0.8); break;
    case 848: proj->damage = (int32_t)((double)proj->damage * 0.95); break;
    case 849: proj->damage = (int32_t)((double)proj->damage * 0.9); break;
    case 915: proj->damage = (int32_t)((double)proj->damage * 0.9); break;
    case 5: proj->damage = (int32_t)((double)proj->damage * 0.9); break; /* 11078 */
    case 4: proj->damage = (int32_t)((double)proj->damage * 0.95); break; /* 11081 */
    case 294: proj->damage = (int32_t)((double)proj->damage * 0.9); break; /* 11021 */
    case 114: proj->damage = (int32_t)((double)proj->damage * 0.9); break; /* 11030 */
    case 76: case 77: case 78:
        proj->damage = (int32_t)((double)proj->damage * 0.95); break; /* 11033 */
    case 866: proj->damage = (int32_t)((double)proj->damage * 0.8); break; /* 11040 */
    case 132: proj->damage = (int32_t)((double)proj->damage * 0.85); break; /* 11087 */
    case 985: proj->damage = (int32_t)((double)proj->damage * 0.75); break; /* 11090 */
    case 964: proj->damage = (int32_t)((double)proj->damage * 0.85); break; /* 11096 */
    default: break;
    }

    if (proj->type == 477 && proj->penetrate > 1) {
        rc = tr_projectile_crystal_dart_retarget(sim, proj, (int32_t)(npc - sim->npcs));
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* StatusNPC. Projectile.cs 9427-9756. Type 1/3 with meleeEnchant 0 and
     * frostBurn/magmaStone 0 is a no-op. Type 2 rolls On Fire. */
    rc = status_npc(sim, proj, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    /* TryDoingOnHitEffects -> Player.OnHit. Projectile.cs 11149 / 11992. */
    if (flag && npc->life > 5
        && proj->type != 221 && proj->type != 227 && proj->type != 614
        && proj->type != 729 && proj->type != 908 && proj->type != 977) {
        /* entity.Center: position + (float)(width / 2) (Entity.cs 75-78). */
        rc = tr_player_melee_on_hit(sim, pl,
                                    npc->position.x + (float)(npc->width / 2),
                                    npc->position.y + (float)(npc->height / 2),
                                    npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj_type_ok(proj->type) && tr_proj_sets_immediately_updates_npcbuff_flags(proj->type)) {
        /* Projectile.cs 11152-11153. */
        rc = tr_npc_buff_set_flags(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 317) {
        /* Projectile.cs 11155-11158. */
        proj->ai[1] = -1.0f;
        proj->net_update = 1;
    }

    rc = strike_npc(sim, npc, hit_damage, crit, hit_dir, hit_knockback,
                    !flag, 0, &dealt);
    if (rc != TR_TICK_OK)
        return rc;

    if (flag && pl->acc_dream_catcher) {
        /* Projectile.cs 11211. HideStrikeDamage is inside addDPS. */
        rc = tr_player_melee_add_dps(sim, pl, npc, dealt);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 676 && proj->active && proj->time_left > 10
        && npc->active && can_be_reflected(proj)) {
        /* Projectile.cs 11217-11219. */
        rc = reflect_projectile(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        proj->penetrate++;
    }
    if (flag && !npc->immortal) {
        if (proj->type == 997 && !npc->spawned_from_statue
            && !(npc_type_ok(npc->type) && tr_npc_sets_counts_as_critter(npc->type))) {
            /* Player.HorsemansBlade_SpawnPumpkin. Projectile.cs 11223,
             * Player.cs 35106-35125. LogicCheckScreen 1920x1200 (Main.cs 1493). */
            int32_t ni = (int32_t)(npc - sim->npcs);
            float ncx = npc->position.x + (float)(npc->width / 2);
            float ncy = npc->position.y + (float)(npc->height / 2);
            int32_t hb_x = tr_rng_next_range(&sim->main_rand, 100, 300, 35111u);
            int32_t hb_y = tr_rng_next_range(&sim->main_rand, 100, 300, 35112u);
            float hb_vx, hb_vy, hb_len;
            int32_t ps = 1000;

            hb_x = tr_rng_next_max(&sim->main_rand, 2, 35113u) != 0 ? hb_x + (1920 / 2 - hb_x)
                                                                    : hb_x - (1920 / 2 + hb_x);
            hb_y = tr_rng_next_max(&sim->main_rand, 2, 35114u) != 0 ? hb_y + (1200 / 2 - hb_y)
                                                                     : hb_y - (1200 / 2 + hb_y);
            hb_x += (int32_t)pl->position.x;
            hb_y += (int32_t)pl->position.y;
            hb_vx = ncx - (float)hb_x;
            hb_vy = ncy - (float)hb_y;
            hb_len = (float)sqrt((double)(hb_vx * hb_vx + hb_vy * hb_vy));
            hb_len = 8.0f / hb_len;
            hb_vx *= hb_len;
            hb_vy *= hb_len;
            rc = tr_projectile_new(sim, (float)hb_x, (float)hb_y, hb_vx, hb_vy, 321,
                                   (int32_t)((float)proj->damage * 1.0f), proj->knock_back,
                                   proj->owner, (float)ni, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (pl->selected_item < 0 || pl->selected_item >= 58)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented HeldItem selectedItem=%d Player.cs 35124",
                                        (int)pl->selected_item);
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* GetProjectileSource_Item(HeldItem): ApplyStatsFromSource
                 * item arm. Projectile.TML.cs 124-137. */
                const tr_tick_item_t *hi = &pl->inventory[pl->selected_item];
                tr_tick_projectile_t *pk = &sim->projectiles[ps];

                pk->crit += tr_player_weapon_crit(sim, pl, hi);
                pk->armor_penetration += tr_player_weapon_armor_pen(sim, pl, hi);
                if (hi->damage >= 0)
                    pk->original_damage = hi->damage;
                sim->proj_original_crit[ps] += hi->crit;
                sim->proj_original_armor_pen[ps] += hi->armor_penetration;
            }
        }
        if (proj->type == 756 && proj->penetrate == 1) {
            /* Projectile.cs 11226-11230. Ends the NPC loop. */
            proj->damage = 0;
            proj->penetrate = -1;
            *flag4 = 0;
        }
        if (pl->has_lucky_coin && npc->value > 0.0f) {
            rc = lucky_coin_drop(sim, npc, hit_dir);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 999 && proj->owner == sim->world.my_player
            && tr_rng_next_max(&sim->main_rand, 3, 11249u) == 0) {
            /* Projectile.cs 11249-11256: beeType / beeDamage / beeKB
             * (Player.cs 10131-10155), then melee = true. */
            float bx = proj->position.x + (float)(proj->width / 2)
                - (npc->position.x + (float)(npc->width / 2));
            float by = proj->position.y + (float)(proj->height / 2)
                - (npc->position.y + (float)(npc->height / 2));
            int32_t btype, bdmg, ps = 1000;
            float bkb;

            if ((bx == 0.0f && by == 0.0f) || isnan(bx) || isnan(by)) {
                bx = 0.0f;
                by = 0.0f;
            } else {
                vec2_normalize_fna(&bx, &by);
            }
            bx *= 0.25f;
            by *= 0.25f;
            if (pl->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
                pl->make_strong_bee = 1;
                btype = 566;
            } else {
                pl->make_strong_bee = 0;
                btype = 181;
            }
            if (pl->make_strong_bee)
                bdmg = proj->damage / 2 + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
            else
                bdmg = proj->damage / 2 + tr_rng_next_max(&sim->main_rand, 2, 10147u);
            bkb = pl->make_strong_bee ? 0.5f + proj->knock_back * 1.1f : proj->knock_back;
            rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                                   proj->position.y + (float)(proj->height / 2), bx, by, btype,
                                   bdmg, bkb, proj->owner, 0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            combat_stack_parent(sim, ps, (size_t)(proj - sim->projectiles));
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP)
                sim->proj_damage_class[ps] = (int8_t)TR_DAMAGE_CLASS_MELEE;
        }
        if (dealt > 0 && npc->life_max > 5 && proj->friendly
            && !proj->hostile && proj->ai_style != 59) {
            if (proj->type == 304 && !pl->moon_leech) {
                /* Projectile.vampireHeal. Projectile.cs 9968-9976. */
                float heal = (float)dealt * 0.075f;
                tr_tick_player_t *me = &sim->players[sim->world.my_player];

                if ((int32_t)heal != 0 && !(me->life_steal <= 0.0f)) {
                    int32_t ps = 1000;

                    me->life_steal -= heal;
                    rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                           npc->position.y + (float)(npc->height / 2), 0.0f,
                                           0.0f, 305, 0, 0.0f, proj->owner, (float)proj->owner,
                                           heal, 0.0f, &ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* GetProjectileSource_OnHit is an EntitySource_Parent of
                     * this projectile: CritChance / ArmorPenetration stack. */
                    combat_stack_parent(sim, ps, (size_t)(proj - sim->projectiles));
                }
            }
            if (npc->can_ghost_heal && pl->ghost_heal && !pl->moon_leech) {
                /* Projectile.ghostHeal. Projectile.cs 9938-9966 (called at
                 * 11262-11263). Spectre Heal 298 from GetProjectileSource_OnHit. */
                float gh_frac = 0.2f - (float)proj->num_hits * 0.05f;

                if (gh_frac > 0.0f) {
                    float gh_amount = (float)dealt * gh_frac;
                    tr_tick_player_t *me = &sim->players[sim->world.my_player];

                    if ((int32_t)gh_amount > 0 && !(me->life_steal <= 0.0f)) {
                        me->life_steal -= gh_amount;
                        if (proj_type_ok(proj->type) && proj->type < TR_PROJECTILE_DEFAULTS_COUNT
                            && tr_projectile_defaults__damageClass_type_id(proj->type) == 5) {
                            float gh_max = 0.0f;
                            int32_t gh_target = proj->owner, k, ps = 1000;
                            float pcx = proj->position.x + (float)(proj->width / 2);
                            float pcy = proj->position.y + (float)(proj->height / 2);

                            for (k = 0; k < 255 && k < TR_TICK_SIM_PLAYER_CAP; k++) {
                                const tr_tick_player_t *q = &sim->players[k];
                                float dx, dy;

                                if (!q->active || q->dead)
                                    continue;
                                if (!((!pl->hostile && !q->hostile) || pl->team == q->team))
                                    continue;
                                dx = pcx - (q->position.x + (float)(q->width / 2));
                                dy = pcy - (q->position.y + (float)(q->height / 2));
                                if (!((float)sqrt((double)(dx * dx + dy * dy)) <= 3000.0f))
                                    continue;
                                if ((float)(q->stat_life_max2 - q->stat_life) > gh_max) {
                                    gh_max = (float)(q->stat_life_max2 - q->stat_life);
                                    gh_target = k;
                                }
                            }
                            rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                                   npc->position.y + (float)(npc->height / 2),
                                                   0.0f, 0.0f, 298, 0, 0.0f, proj->owner,
                                                   (float)gh_target, gh_amount, 0.0f, &ps);
                            if (rc != TR_TICK_OK)
                                return rc;
                            combat_stack_parent(sim, ps, (size_t)(proj - sim->projectiles));
                        }
                    }
                }
            }
            if (npc->can_ghost_heal && pl->ghost_hurt && proj_type_ok(proj->type)
                && proj->type < TR_PROJECTILE_DEFAULTS_COUNT
                && tr_projectile_defaults__damageClass_type_id(proj->type) == 5
                && proj->damage > 0 && dealt > 1) {
                /* Projectile.ghostHurt. Projectile.cs 9890-9936 (called at
                 * 11265-11266): Spectre Wrath 356 at a chaseable NPC. */
                tr_tick_player_t *me = &sim->players[sim->world.my_player];

                if (!(me->ghost_dmg > 1500.0f)) {
                    static int32_t gh_list[200];
                    int32_t num4 = 0, num5 = 0, k;
                    tr_collision_query_t gcq;

                    me->ghost_dmg += (float)proj->damage;
                    combat_init_cq(sim, &gcq);
                    for (k = 0; k < 200 && k < sim->npc_count; k++) {
                        const tr_tick_npc_t *o = &sim->npcs[k];
                        float num6;

                        /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
                        if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
                              && !o->friendly && !o->immortal))
                            continue;
                        num6 = fabsf(o->position.x + (float)(o->width / 2) - proj->position.x
                                     + (float)(proj->width / 2))
                            + fabsf(o->position.y + (float)(o->height / 2) - proj->position.y
                                    + (float)(proj->height / 2));
                        if (!(num6 < 800.0f))
                            continue;
                        if (tr_collision_can_hit(&gcq, proj->position.x, proj->position.y, 1, 1,
                                                 o->position.x, o->position.y, o->width,
                                                 o->height)
                            && num6 > 50.0f) {
                            gh_list[num5++] = k;
                        } else if (num5 == 0) {
                            gh_list[num4++] = k;
                        }
                    }
                    if (num4 != 0 || num5 != 0) {
                        int32_t num2 = num5 <= 0
                            ? gh_list[tr_rng_next_max(&sim->main_rand, num4, 9927u)]
                            : gh_list[tr_rng_next_max(&sim->main_rand, num5, 9927u)];
                        float num7 = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 9928u);
                        float num8 = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 9929u);
                        float num9 = (float)sqrt((double)(num7 * num7 + num8 * num8));
                        int32_t ps = 1000;

                        num9 = 4.0f / num9;
                        num7 *= num9;
                        num8 *= num9;
                        rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                               npc->position.y + (float)(npc->height / 2), num7,
                                               num8, 356, proj->damage, 0.0f, proj->owner,
                                               (float)num2, 0.0f, 0.0f, &ps);
                        if (rc != TR_TICK_OK)
                            return rc;
                        combat_stack_parent(sim, ps, (size_t)(proj - sim->projectiles));
                    }
                }
            }
            if ((npc->can_ghost_heal && pl->set_nebula && pl->nebula_cd == 0
                    && proj_type_ok(proj->type) && proj->type < TR_PROJECTILE_DEFAULTS_COUNT
                    && tr_projectile_defaults__damageClass_type_id(proj->type) == 5)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented on-hit Nebula drop Projectile.cs 11268");
            }
            if (proj_counts_as_melee(proj->type) && pl->beetle_offense
                && !npc->immortal) {
                /* Projectile.cs 11280-11288. */
                if (pl->beetle_orbs == 0)
                    pl->beetle_counter += (float)(dealt * 3);
                else if (pl->beetle_orbs == 1)
                    pl->beetle_counter += (float)(dealt * 2);
                else
                    pl->beetle_counter += (float)dealt;
                pl->beetle_countdown = 0;
            }
            if (proj->arrow && proj->type != 631 && pl->phantasm_time > 0) {
                /* Projectile.cs 11291-11298, inside the flag24 block after beetle.
                 * Utils.RandomVector2(rand, 0, 1). */
                float rx = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 11292u) + 0.0f;
                float ry = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 11292u) + 0.0f;
                float sx = pl->position.x + (float)pl->width * rx;
                float sy = pl->position.y + (float)pl->height * ry;
                float dx = npc->position.x + (float)(npc->width / 2) - sx;
                float dy = npc->position.y + (float)(npc->height / 2) - sy;
                float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                int32_t num41 = (int32_t)((float)proj->damage * 0.3f), k;
                size_t pk = (size_t)(proj - sim->projectiles);

                for (k = 0; k < 3; k++) {
                    int32_t ps = 1000;

                    rc = tr_projectile_new(sim, sx, sy, dx * inv * 6.0f, dy * inv * 6.0f, 631, num41,
                                           0.0f, proj->owner, (float)i, 15.0f * (float)k, 0.0f, &ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                    combat_stack_parent(sim, ps, pk);
                }
            }
            /* Whip owner buffs. Projectile.cs 11300-11321. */
            if (proj->type == 914 || proj->type == 847 || proj->type == 849) {
                int32_t bt = proj->type == 914 ? 314 : proj->type == 847 ? 308 : 311;

                rc = tr_player_add_buff(sim, pl, bt, 180, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (proj->type == 912) {
                /* Cool Whip snowflake. Projectile.cs 11311-11319. */
                if (!pl->cool_whip_buff) {
                    int32_t ps = 1000;

                    rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                           npc->position.y + (float)(npc->height / 2), 0.0f,
                                           0.0f, 917, 15, 0.0f, proj->owner, 0.0f, 0.0f, 0.0f,
                                           &ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                    combat_stack_parent(sim, ps, (size_t)(proj - sim->projectiles));
                    pl->cool_whip_buff = 1;
                }
                rc = tr_player_add_buff(sim, pl, 312, 180, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (flag && (proj_counts_as_melee(proj->type)
        || (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type)))
        && pl->melee_enchant == 7) {
        int32_t slot = -1;
        float cx = npc->position.x + (float)npc->width * 0.5f;
        float cy = npc->position.y + (float)npc->height * 0.5f;

        /* Projectile.cs 11325. Flask of Party confetti, type 289. */
        rc = tr_projectile_new(sim, cx, cy, npc->velocity.x, npc->velocity.y,
                               289, 0, 0.0f, owner, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag && proj->type == 913)
        proj->local_ai[0] = 1.0f; /* Projectile.cs 11327-11328. */
    if (sim->world.net_mode != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SendStrikeNPC Projectile.cs 11331");
    }
    if (proj->type >= 390 && proj->type <= 392) /* Projectile.cs 11344-11345. */
        proj->local_ai[1] = 20.0f;

    /* Immunity. Projectile.cs 11347-11479. Type 1 uses the default arm.
     * Type 3 shuriken with usesLocalNPCImmunity uses localNPCImmunity. */
    if (proj->uses_id_static_npc_immunity) {
        if (proj->penetrate != 1 || proj->applies_immunity_time_on_single_hits) {
            if (owner >= 0 && owner < 256)
                npc->immune[owner] = 0;
            rc = id_static_set(sim, proj->type, i,
                               sim->world.game_update_count
                               + (uint32_t)proj->id_static_npc_hit_cooldown);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 434) {
        /* Projectile.cs 11353. Magical Harp: freeze remaining updates. */
        proj->num_updates = 0;
    } else if (proj->type == 598 || proj->type == 636 || proj->type == 614) {
        /* KillOldestJavelin. Projectile.cs 11356-11365, 11948-11969: buffers
         * of 6 / 8 / 10 stuck javelins on this NPC; the soonest to expire dies. */
        /* The static Point[] buffers keep stale entries between calls. */
        int32_t cap = proj->type == 636 ? 8 : proj->type == 614 ? 10 : 6;
        tr_tick_point_t *buf = proj->type == 636 ? sim->world.projectile_javelins_max8
            : proj->type == 614 ? sim->world.projectile_javelins_max10
                                : sim->world.projectile_javelins_max6;
        int32_t num = 0, q, num2 = 0;
        int32_t pk = (int32_t)(proj - sim->projectiles);

        for (q = 0; q < 1000 && q < TR_TICK_SIM_PROJECTILE_CAP; q++) {
            const tr_tick_projectile_t *o = &sim->projectiles[q];

            if (q != pk && o->active && o->owner == sim->world.my_player
                && o->type == proj->type && o->ai[0] == 1.0f && o->ai[1] == (float)i) {
                buf[num].x = q;
                buf[num].y = o->time_left;
                num++;
                if (num >= cap)
                    break;
            }
        }
        if (num >= cap) {
            for (q = 1; q < cap; q++)
                if (buf[q].y < buf[num2].y)
                    num2 = q;
            rc = tr_projectile_kill(sim, &sim->projectiles[buf[num2].x]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 632 || proj->type == 595 || proj->type == 735) {
        /* Projectile.cs 11366-11368, 11380-11382. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 5;
    } else if (proj->type == 514) {
        /* Projectile.cs 11369-11371. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 1;
    } else if (proj->type == 443) {
        /* Electrosphere. Projectile.cs 11389-11391. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 8;
    } else if (proj->type == 409) {
        /* Projectile.cs 11410-11412. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 6;
    } else if (proj->type == 582 || proj->type == 902) {
        /* Projectile.cs 11416-11422. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 7;
        if (proj->ai[0] != 1.0f) {
            proj->ai[0] = 1.0f;
            proj->net_update = 1;
        }
    } else if (proj->type == 866) {
        /* Bouncing Shield. Projectile.cs 11449-11471. The break ends the NPC
         * loop; the caller subtracts netOffset as C# does before it. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = -1;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        proj->penetrate--;
        if (proj->penetrate == 0) {
            proj->penetrate = 1;
            proj->damage = 0;
            proj->ai[1] = -1.0f;
            proj->net_update = 1;
            *flag4 = 0;
            return TR_TICK_OK;
        }
        if (proj->owner == sim->world.my_player) {
            int32_t num43 = -1;
            float num44 = proj->ai[1];

            rc = tr_projectile_find_target_los(sim, proj, &num43);
            if (rc != TR_TICK_OK)
                return rc;
            proj->ai[1] = (float)num43;
            if (proj->ai[1] != num44)
                proj->net_update = 1;
            if (num43 != -1) {
                /* velocity.Length() * DirectionTo(npc.Center): Normalize
                 * multiplies by 1 / length. */
                const tr_tick_npc_t *t = &sim->npcs[num43];
                float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                                 + proj->velocity.y * proj->velocity.y));
                float dx = t->position.x + (float)(t->width / 2)
                    - (proj->position.x + (float)(proj->width / 2));
                float dy = t->position.y + (float)(t->height / 2)
                    - (proj->position.y + (float)(proj->height / 2));
                float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));

                proj->velocity.x = len * (dx * inv);
                proj->velocity.y = len * (dy * inv);
            }
        }
    } else if (proj->type == 451) {
        /* Influx Waver. Projectile.cs 11424-11434: no immunity, no OnHit
         * hooks, no penetrate count; the break ends the NPC loop (the
         * caller subtracts netOffset once, as the C# arm does). */
        if (proj->ai[0] == 0.0f)
            proj->ai[0] += (float)proj->penetrate;
        else
            proj->ai[0] -= (float)(proj->penetrate + 1);
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
        *flag4 = 0;
        return TR_TICK_OK;
    } else if (proj->type == 611) {
        /* Projectile.cs 11372-11379. GetProjectileSource_FromThis stacks
         * parent crit / armor pen, then CritChance = 0 (Fix #4161). */
        if (proj->local_ai[1] <= 0.0f) {
            int32_t ps = 1000;
            float a1 = 0.85f + (float)tr_rng_next_double(&sim->main_rand, 11374u) * 1.15f;
            size_t pk = (size_t)(proj - sim->projectiles);

            rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                   npc->position.y + (float)(npc->height / 2), 0.0f, 0.0f, 612,
                                   proj->damage, 10.0f, proj->owner, 0.0f, a1, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                sim->projectiles[ps].crit = 0;
            }
        }
        proj->local_ai[1] = 4.0f;
    } else if (proj->type == 634 || proj->type == 635) {
        /* Projectile.cs 11395-11397. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 5;
    } else if (proj->type == 659) {
        /* Projectile.cs 11398-11400. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 5;
    } else if (proj->type == 246 || proj->type == 249) {
        /* Stynger bolt and shrapnel. Projectile.cs 11401-11406. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 7;
    } else if (proj->type == 311) {
        /* Candy Corn. Projectile.cs 11413-11415. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 7;
    } else if (proj->type == 864) {
        /* Smolstar. Projectile.cs 11436-11442. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 10;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        if (proj->ai[0] > 0.0f) {
            proj->ai[0] = -1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    } else if (proj->type == 856 || proj->type == 661) {
        /* Projectile.cs 11443-11446. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 8;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
    } else if (proj->type == 16) {
        /* Projectile.cs 11407-11409. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 8;
    } else if (proj->type == 927) {
        /* Projectile.cs 11383-11385. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 4;
    } else if (proj->type == 286) {
        /* Exploding Bullet. Projectile.cs 11386-11388. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 5;
    } else if (proj->type >= 424 && proj->type <= 426) {
        /* Projectile.cs 11392-11394. */
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 5;
    } else if (proj->uses_local_npc_immunity
               && proj->local_npc_hit_cooldown != -2) {
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = proj->local_npc_hit_cooldown;
    } else if (proj->penetrate != 1 || proj->applies_immunity_time_on_single_hits) {
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 10;
    }

    if (proj->type == 710 && proj->ai[1] != -1.0f && proj->owner == sim->world.my_player) {
        /* BetsySharpnel. Projectile.cs 11483, 38188-38202. */
        float bnum = 3.14159274f / 4.0f;
        float bnum3 = (0.0f - bnum * 2.0f) / 4.0f;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t k;
        size_t pk = (size_t)(proj - sim->projectiles);

        for (k = 0; k < 5; k++) {
            double r = (double)(bnum + bnum3 * (float)k);
            float c = (float)cos(r), sn = (float)sin(r);
            int32_t ps = 1000;

            rc = tr_projectile_new(sim, cx, cy, 0.0f + (0.0f * c - 6.0f * sn),
                                   0.0f + (0.0f * sn + 6.0f * c), 710, proj->damage,
                                   proj->knock_back, proj->owner, 0.0f, -1.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            combat_stack_parent(sim, ps, pk);
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP)
                memcpy(sim->projectiles[ps].local_npc_immunity,
                       sim->projectiles[pk].local_npc_immunity,
                       sizeof(sim->projectiles[ps].local_npc_immunity));
        }
    }

    if (proj->penetrate > 0 && proj->type != 317 && proj->type != 866) {
        if (proj->type == 357)
            proj->damage = (int32_t)((double)proj->damage * 0.8); /* Projectile.cs 11489-11490. */
        proj->penetrate--;
        if (proj->penetrate == 0) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (proj->stops_dealing_damage_after_penetrate_hits) {
                proj->penetrate = -1;
                proj->damage = 0;
            }
            *flag4 = 0;
        }
    }
    if (proj->ai_style == 7) {
        /* Hooks. Projectile.cs 11503-11507. */
        proj->ai[0] = 1.0f;
        proj->damage = 0;
        proj->net_update = 1;
    } else if (proj->ai_style == 13 || proj->ai_style == 69) {
        /* Harpoon-style chains and Flairon return. Projectile.cs 11508-11516. */
        proj->ai[0] = 1.0f;
        proj->net_update = 1;
    }
    if (proj->type == 638 || proj->type == 639 || proj->type == 640) {
        /* Moon Lord bullets/arrows: no immunity window, 4% damage decay per
         * hit. Projectile.cs 11522-11526. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = -1;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        proj->damage = (int32_t)((double)proj->damage * 0.96);
    }
    if (proj->type == 617 || proj->type == 618) {
        /* Nebula Arcanum orb and bolt. Projectile.cs 11527-11530, 11536-11539
         * (the post-hit chain; 617/618 use none of aiStyle 7/13/69). */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = proj->type == 617 ? 8 : 20;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
    }
    if (proj->type == 642) {
        /* Projectile.cs 11540-11543. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 10;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
    }
    if (proj->type == 857) {
        /* First Fractal. Projectile.cs 11544-11546. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 10;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
    }
    if (proj->type == 656) {
        /* Lihzahrd power sphere. Projectile.cs 11531-11535. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 8;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        proj->local_ai[0] += 1.0f;
    }
    if (proj->type == 607) {
        /* Solar Eruption pillar. Projectile.cs 11517-11520. */
        proj->ai[0] = 1.0f;
        proj->net_update = 1;
        proj->friendly = 0;
    }
    if (proj->type == 434) {
        /* Magical Harp. Projectile.cs 11353-11355. */
        proj->num_updates = 0;
    }
    if (proj->type == 916) {
        /* EmitBlackLightningParticles(nPC). Projectile.cs 11341-11342,
         * 11985-11990: RequestParticleSpawn(clientOnly: false) sends the
         * packet with SendToServerAndSelf, which does nothing at netMode 2
         * (NetManager.cs 93-102), and SpawnParticlesDirect skips at netMode 2
         * (ParticleOrchestrator.cs 59) — a no-op on the dedicated server. */
    }
    if (proj->type == 611 || proj->type == 612) {
        /* Solar Eruption and its blast. Projectile.cs 11548-11551. */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = 6;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 4;
    }
    if (proj->type == 645) {
        /* Lunar Flare: explode on the first hit. Projectile.cs 11552-11559
         * (the post-hit chain; earlier arms are other types). */
        if (i >= 0 && i < 200)
            proj_npc_immunity_array(sim, proj)[i] = -1;
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 0;
        if (proj->ai[1] != -1.0f) {
            proj->ai[0] = 0.0f;
            proj->ai[1] = -1.0f;
            proj->net_update = 1;
        }
    }
    if ((proj->type == 34 || proj->type == 79) && proj->ai[0] == -1.0f) {
        /* Projectile.cs 11576-11586. */
        proj->ai[1] = -1.0f;
        proj->net_update = 1;
    }
    if (proj->type == 79) {
        /* Projectile.cs 11588-11591: RainbowRodHit at nPC.Center with
         * MovementVector = velocity (not clientOnly, so it runs at netMode 0). */
        int rcr = tr_projectile_rainbow_rod_hit(sim,
                                                npc->position.x + (float)(npc->width / 2),
                                                npc->position.y + (float)(npc->height / 2),
                                                proj->velocity.x, proj->velocity.y);

        if (rcr != TR_TICK_OK)
            return rcr;
    }
    if (proj->type == 931) {
        /* Projectile.cs 11593-11599. */
        int32_t num45 = -1;
        int rcf = tr_projectile_find_target_los(sim, proj, &num45);

        if (rcf != TR_TICK_OK)
            return rcf;
        if (num45 != -1) {
            proj->ai[0] = (float)num45;
            proj->net_update = 1;
        }
    }
    if (proj->type == 697) { /* Projectile.cs 11563-11566. */
        if (proj->ai[0] >= 42.0f)
            proj->local_ai[1] = 1.0f;
    } else if (proj->type == 699) { /* Projectile.cs 11567-11569. */
        rc = tr_projectile_summon_monk_ghast(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 728) {
        /* SummonSuperStarSlash. Projectile.cs 11573-11574, 12007-12015. */
        float ang = (float)3.14159265358979323846 * 2.0f
            * (float)tr_rng_next_double(&sim->main_rand, 12008u);
        float vx = (float)cos((double)ang) * 200.0f;
        float vy = (float)sin((double)ang) * 200.0f;
        float nx, ny, inv;
        float tx = npc->position.x + (float)(npc->width / 2);
        float ty = npc->position.y + (float)(npc->height / 2);
        int32_t ps = 1000;
        size_t pk = (size_t)(proj - sim->projectiles);

        if (vy < 0.0f)
            vy = -vy;
        vy += 100.0f;
        /* v.SafeNormalize(Vector2.UnitY) * 6f. */
        inv = 1.0f / sqrtf(vx * vx + vy * vy);
        if (vx == 0.0f && vy == 0.0f) {
            nx = 0.0f;
            ny = 1.0f;
        } else {
            nx = vx * inv;
            ny = vy * inv;
        }
        nx *= 6.0f;
        ny *= 6.0f;
        rc = tr_projectile_new(sim, tx - nx * 20.0f, ty - ny * 20.0f, nx, ny,
                               729, (int32_t)((double)proj->damage * 0.75),
                               0.0f, proj->owner, 0.0f, ty, 0.0f, &ps);
        if (rc != TR_TICK_OK)
            return rc;
        if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            /* Parent CritChance / ArmorPenetration stack. Projectile.TML.cs
             * 143-159. */
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        }
    }
    if (proj->type == 706) /* Projectile.cs 11570-11572. */
        proj->damage = (int32_t)((float)proj->damage * 0.95f);
    if (proj->ai_style == 165 && npc->active)
        pl->minion_attack_target_npc = i; /* Projectile.cs 11600-11603. */
    else if (proj->type == 623) {
        /* Stardust Guardian punch. Projectile.cs 11604-11609: PositionInWorld
         * = Lerp(Center, npc.Hitbox.ClosestPointInRect(Center), 0.5) + (0,
         * NextFloatDirection * 10), then MovementVector = (direction,
         * NextFloatDirection * 0.5) * (3 + 3 * NextFloat). */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t rl = (int32_t)npc->position.x, rt = (int32_t)npc->position.y;
        float qx = cx, qy = cy, px, py, mx, my, k;

        if (qx < (float)rl)
            qx = (float)rl;
        if (qx > (float)(rl + npc->width))
            qx = (float)(rl + npc->width);
        if (qy < (float)rt)
            qy = (float)rt;
        if (qy > (float)(rt + npc->height))
            qy = (float)(rt + npc->height);
        px = cx + (qx - cx) * 0.5f;
        py = cy + (qy - cy) * 0.5f;
        py += ((float)tr_rng_next_double(&sim->main_rand, 11606u) * 2.0f - 1.0f) * 10.0f;
        mx = (float)proj->direction;
        my = ((float)tr_rng_next_double(&sim->main_rand, 11607u) * 2.0f - 1.0f) * 0.5f;
        k = 3.0f + 3.0f * (float)tr_rng_next_double(&sim->main_rand, 11607u);
        rc = tr_projectile_stardust_punch(sim, px, py + 0.0f, mx * k, my * k);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->num_hits++;
    if (proj->uses_owner_melee_hit_cd && flag && owner < 255 && i >= 0
        && i < 200)
        pl->melee_npc_hit_cooldown[i] = pl->item_animation;
    return TR_TICK_OK;
}

int tr_npc_combat_projectile_damage_npcs(tr_tick_sim_t *sim,
                                         tr_tick_projectile_t *proj)
{
    int32_t i;
    int32_t owner;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;
    int rc;
    const int32_t *imm;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "Damage NPC loop has no sim");

    /* Projectile.cs 10209-10324. Caller already gated owner==myPlayer &&
     * damage>0. Hitbox is Damage_GetHitbox: type 1/3 have no inflate. */
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    hw = proj->width;
    hh = proj->height;
    /* Damage_GetHitbox. Projectile.cs 11877-11896. */
    if (proj->type == 101) {
        hx -= 30;
        hy -= 30;
        hw += 60;
        hh += 60;
    }
    if (proj->type == 85) {
        float t;
        int32_t num;

        /* Utils.Remap(localAI[0], 0, 72, 10, 40). */
        t = proj->local_ai[0] / 72.0f;
        if (t < 0.0f)
            t = 0.0f;
        if (t > 1.0f)
            t = 1.0f;
        num = (int32_t)(10.0f + t * 30.0f);
        hx -= num;
        hy -= num;
        hw += num * 2;
        hh += num * 2;
    }
    if (proj->type == 188) {
        hx -= 20;
        hy -= 20;
        hw += 40;
        hh += 40;
    }
    if (proj->ai_style == 29) {
        hx -= 4;
        hy -= 4;
        hw += 8;
        hh += 8;
    }
    if (proj->type == 967) {
        hx -= 10;
        hy -= 10;
        hw += 20;
        hh += 20;
    }

    owner = proj->owner;
    flag = !proj->npc_proj && !proj->trap;
    flag2 = proj->uses_owner_melee_hit_cd && flag && owner < 255;
    flag3 = proj->damage > 0;
    if (!flag3)
        return TR_TICK_OK;
    imm = proj_npc_immunity_array(sim, proj);

    s_damage_num = damage_num(sim, proj);
    flag4 = 1;
    for (i = 0; i < 200 && flag4; i++) {
        tr_tick_npc_t *npc;
        int flag5;
        int flag6;
        int flag8;
        int flag9;
        int32_t nx;
        int32_t ny;

        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;

        flag5 = (!proj->uses_local_npc_immunity
                 && !proj->uses_id_static_npc_immunity)
            || (proj->uses_local_npc_immunity
                && imm[i] == 0)
            || (proj->uses_id_static_npc_immunity
                && id_static_can_hit(sim, proj->type, i));
        if (flag2 && owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].melee_npc_hit_cooldown[i] > 0)
            flag5 = 0;
        if (!((!npc->dont_take_damage
               || (npc_type_ok(npc->type)
                   && tr_npc_sets_zapping_jellyfish(npc->type)))
              && flag5)
            || (npc->ai_style == 112 && npc->ai[2] > 1.0f))
            continue;

        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;

        flag6 = !npc->friendly;
        if (proj->type == 318)
            flag6 = 1;
        if (npc->type == 22 && owner < 255 && sim->players[owner].kill_guide)
            flag6 = 1;
        if (npc->type == 54 && owner < 255 && sim->players[owner].kill_clothier)
            flag6 = 1;
        if (owner < 255) {
            /* Player.CanNPCBeHitByPlayerOrPlayerProjectile. Player.cs 17359. */
            if (npc_type_ok(npc->type) && tr_npc_sets_counts_as_critter(npc->type)
                && (sim->players[owner].dont_hurt_critters
                    || proj->minion || proj->sentry
                    || (proj_type_ok(proj->type)
                        && (tr_proj_sets_minion_shot(proj->type)
                            || tr_proj_sets_sentry_shot(proj->type)))))
                flag6 = 0;
        }

        if (!((proj->friendly
               && (flag6
                   || (npc_type_ok(npc->type)
                       && tr_npc_sets_zapping_jellyfish(npc->type))))
              || (proj->hostile && npc->friendly
                  && !npc->dont_take_damage_from_hostiles))) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        flag8 = proj->max_penetrate == 1 && !proj->uses_local_npc_immunity
            && !proj->uses_id_static_npc_immunity;
        if (!(owner < 0 || npc->immune[owner] == 0 || flag8)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        flag9 = 0;
        if (proj->type == 11 && (npc->type == 47 || npc->type == 57))
            flag9 = 1;
        else if (proj->type == 31 && npc->type == 69)
            flag9 = 1;
        else if (npc->trap_immune && proj->trap)
            flag9 = 1;
        else if (npc->immortal && proj->npc_proj)
            flag9 = 1;
        if (flag9) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if (!(npc->no_tile_collide || !proj->owner_hit_check
              || can_hit_with_melee_weapon(sim, proj, npc))) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (proj->ai_style == 15 && proj->ai[0] == 0.0f) {
            /* Flail spin: ClosestPointInRect(MountedCenter) - MountedCenter,
             * Y / 0.8, length <= 55. Projectile.cs 12156-12163; the 414
             * hitbox is inflated by 8 first. */
            const tr_tick_player_t *op = &sim->players[owner];
            float mx = op->position.x + (float)(op->width / 2);
            float my = op->position.y + 21.0f;
            int32_t g = npc->type == 414 ? 8 : 0;
            float l = (float)(nx - g), t = (float)(ny - g);
            float r = (float)(nx - g + npc->width + g * 2);
            float b = (float)(ny - g + npc->height + g * 2);
            float px = mx < l ? l : mx > r ? r : mx;
            float py = my < t ? t : my > b ? b : my;
            float dx = px - mx, dy = (py - my) / 0.8f;

            if (!((float)sqrt((double)(dx * dx + dy * dy)) <= 55.0f)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (npc->type == 414) {
            int32_t num2 = 8;

            nx -= num2;
            ny -= num2;
            if (!rect_intersects(hx, hy, hw, hh, nx, ny,
                                 npc->width + num2 * 2,
                                 npc->height + num2 * 2)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if ((proj->type == 598 || proj->type == 614 || proj->type == 636)
                   && npc->width > 8 && npc->height > 8) {
            /* Javelins shrink the target: targetRect.Inflate(-w / 8, -h / 8).
             * Projectile.cs 12309-12310, 12355-12356, 12365-12366. */
            int32_t dw = npc->width / 8, dh = npc->height / 8;

            if (!rect_intersects(hx, hy, hw, hh, nx + dw, ny + dh, npc->width - dw * 2,
                                 npc->height - dh * 2)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type)) {
            /* Colliding whip arm: WhipPointsForCollision refilled, myRect
             * centred on each point. Projectile.cs 12342-12352. */
            tr_tick_vec2_t wp[64];
            int32_t wn = 0, k, hit = 0;
            int rcw = tr_projectile_style165_fill_whip_control_points(sim, proj, wp, 64, &wn);

            if (rcw != TR_TICK_OK)
                return rcw;
            for (k = 0; k < wn && !hit; k++) {
                int32_t px = tr_f32_to_i32(wp[k].x), py = tr_f32_to_i32(wp[k].y);

                hit = rect_intersects(px - hw / 2, py - hh / 2, hw, hh, nx, ny, npc->width,
                                      npc->height);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 687 || proj->type == 686) {
            /* Betsy's breath line and fireball trail. Projectile.cs 12517-12544. */
            int hit = 0;

            if (proj->type == 687) {
                float num22 = proj->ai[0] / 25.0f, num23 = (proj->ai[0] - 38.0f) / 40.0f;
                float ux = (float)cos((double)proj->rotation);
                float uy = (float)sin((double)proj->rotation);
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                if (num22 > 1.0f)
                    num22 = 1.0f;
                if (num23 < 0.0f)
                    num23 = 0.0f;
                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx + ux * 400.0f * num23,
                                        pcy + uy * 400.0f * num23, pcx + ux * 400.0f * num22,
                                        pcy + uy * 400.0f * num22, 40.0f * proj->scale);
            } else {
                int32_t j;

                for (j = 0; j < 20 && !hit; j++) {
                    tr_tick_vec2_t v;

                    if (tr_projectile_old_pos_at(sim, proj, j, &v) != 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "Colliding 686 oldPos Projectile.cs 12536");
                    if (v.x == 0.0f && v.y == 0.0f)
                        break;
                    hit = rect_intersects(tr_f32_to_i32(v.x), tr_f32_to_i32(v.y), hw, hh, nx, ny,
                                          npc->width, npc->height);
                }
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type >= 877 && proj->type <= 879) {
            /* Jousting lances: the static 300x300 _lanceHitboxBounds centred on
             * position, then a 95-long line. Projectile.cs 12250-12259. */
            float f = proj->rotation - 3.14159274f / 4.0f - 3.14159274f / 2.0f
                - (proj->sprite_direction == 1 ? 3.14159274f : 0.0f);
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            tr_tick_rect_t *lb = &sim->world.projectile_lance_hitbox_bounds;
            int hit;

            lb->x = (int32_t)proj->position.x - lb->w / 2;
            lb->y = (int32_t)proj->position.y - lb->h / 2;
            hit = rect_intersects(lb->x, lb->y, lb->w, lb->h, nx, ny, npc->width, npc->height)
                && aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                     (float)npc->height, pcx, pcy,
                                     pcx + (float)cos((double)f) * 95.0f,
                                     pcy + (float)sin((double)f) * 95.0f, 23.0f * proj->scale);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->ai_style == 19) {
            /* Spear extension box. Projectile.cs 12389-12407, then myRect
             * (12415). */
            int32_t ex, ey, ew, eh;
            int hit = 0;

            if (tr_projectile_spear_extension_hitbox(sim, proj, &ex, &ey, &ew, &eh)) {
                float ccx = proj->position.x + (float)(proj->width / 2);
                float ccy = proj->position.y + (float)(proj->height / 2);
                float v10x = (float)(ex + ew / 2), v10y = (float)(ey + eh / 2);
                float ddx = v10x - ccx, ddy = v10y - ccy;
                float num17 = (float)sqrt((double)(ddx * ddx + ddy * ddy));
                float num18 = (float)(ew > eh ? ew : eh), num19;

                if (num18 < 12.0f)
                    num18 = 12.0f;
                for (num19 = num18; num19 < num17 && !hit; num19 += num18) {
                    float a = num19 / num17;
                    float lx = ccx + (v10x - ccx) * a, ly = ccy + (v10y - ccy) * a;

                    hit = rect_intersects((int32_t)(lx - (float)ew / 2.0f),
                                          (int32_t)(ly - (float)eh / 2.0f), ew, eh, nx, ny,
                                          npc->width, npc->height);
                }
                if (!hit)
                    hit = rect_intersects(ex, ey, ew, eh, nx, ny, npc->width, npc->height);
            }
            if (!hit)
                hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 758) {
            /* Vampire Frog lunge box. Projectile.cs 12361-12363: in ai[0] == 2,
             * CenteredRectangle(Center + (spriteDirection * 30, 0), (50, 20))
             * also hits; then the usual myRect.Intersects (12415). */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);

            if (!hit && proj->ai[0] == 2.0f) {
                float ccx = proj->position.x + (float)(proj->width / 2)
                    + (float)(proj->sprite_direction * 30);
                float ccy = proj->position.y + (float)(proj->height / 2) + 0.0f;

                hit = rect_intersects((int32_t)(ccx - 50.0f / 2.0f), (int32_t)(ccy - 20.0f / 2.0f),
                                      50, 20, nx, ny, npc->width, npc->height);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 607) {
            /* Solar Eruption pillar 607 shifts its own hitbox by velocity
             * before the intersect. Projectile.cs 12368-12371, 12415. */
            if (!rect_intersects(hx + (int32_t)proj->velocity.x,
                                 hy + (int32_t)proj->velocity.y, hw, hh, nx, ny,
                                 npc->width, npc->height)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 963 && proj->ai[0] >= 2.0f) {
            if (!rect_intersects(hx, hy, hw, hh, nx - 30, ny - 30, npc->width + 60,
                                 npc->height + 60)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 642 || proj->type == 632) {
            /* myRect.Intersects, then Center -> Center + velocity * localAI[1],
             * width 30 * scale (642) or 22 * scale (Last Prism 632).
             * Projectile.cs 12415, 12451-12456, 12468-12473. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);

            if (!hit) {
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx, pcy,
                                        pcx + proj->velocity.x * proj->local_ai[1],
                                        pcy + proj->velocity.y * proj->local_ai[1],
                                        (proj->type == 632 ? 22.0f : 30.0f) * proj->scale);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 611) {
            /* myRect.Intersects, then the line Center -> Center + v +
             * SafeNormalize(v) * 48, width 16 * scale. Projectile.cs 12415, 12484-12490. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);

            if (!hit) {
                float vx = proj->velocity.x, vy = proj->velocity.y, ux = 0.0f, uy = 0.0f;
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                if (!((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy)) {
                    ux = vx;
                    uy = vy;
                    vec2_normalize_fna(&ux, &uy);
                }
                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx, pcy, pcx + vx + ux * 48.0f,
                                        pcy + vy + uy * 48.0f, 16.0f * proj->scale);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 623) {
            /* Projectile.Colliding 623: during the punch (ai[0] == 2) the
             * CenteredRectangle(Center + (direction * 40, 0), (80, 40)); then
             * myRect.Intersects. Projectile.cs 12206-12211, 12415. */
            int hit = 0;

            if (proj->ai[0] == 2.0f) {
                float pcx = proj->position.x + (float)(proj->width / 2)
                    + (float)(proj->direction * 40);
                float pcy = proj->position.y + (float)(proj->height / 2) + 0.0f;

                hit = rect_intersects(nx, ny, npc->width, npc->height,
                                      (int32_t)(pcx - 80.0f / 2.0f), (int32_t)(pcy - 40.0f / 2.0f),
                                      80, 40);
            }
            if (!hit)
                hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 927) {
            /* Projectile.Colliding 927: myRect offset along velocity,
             * num9 = Remap(num8, 0, 1, 1, 5); then myRect.Intersects.
             * Projectile.cs 12238-12247, 12415. */
            float vx = proj->velocity.x, vy = proj->velocity.y;
            float len = (float)sqrt((double)(vx * vx + vy * vy));
            float num8;
            int hit = 0;

            if ((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy) {
                vx = 0.0f;
                vy = 0.0f;
            } else {
                vx *= 1.0f / len;
                vy *= 1.0f / len;
            }
            for (num8 = 0.0f; num8 <= 1.0f && !hit; num8 += 0.05f) {
                float num9 = 1.0f + (5.0f - 1.0f) * num8;
                float ox = vx * (float)proj->width * num9 * proj->scale;
                float oy = vy * (float)proj->width * num9 * proj->scale;

                hit = rect_intersects(hx + (int32_t)ox, hy + (int32_t)oy, hw, hh, nx, ny,
                                      npc->width, npc->height);
            }
            if (!hit)
                hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 973 || proj->type == 985) {
            /* Projectile.Colliding 973 radius / 985 fast cone, each with
             * CanHit(Center, 0, 0, targetRect.Center, 0, 0); then
             * myRect.Intersects. Projectile.cs 12166-12186, 12415. */
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            float tcx = (float)(nx + npc->width / 2), tcy = (float)(ny + npc->height / 2);
            float l = (float)nx, t = (float)ny;
            float r = (float)(nx + npc->width), b = (float)(ny + npc->height);
            float qx, qy;
            int hit = 0;
            tr_collision_query_t cq2;

            if (proj->type == 973) {
                qx = pcx < l ? l : pcx > r ? r : pcx;
                qy = pcy < t ? t : pcy > b ? b : pcy;
                qx -= pcx;
                qy -= pcy;
                hit = (float)sqrt((double)(qx * qx + qy * qy)) < 100.0f * proj->scale;
            } else {
                float cl = 90.0f * proj->scale, rot = proj->rotation;
                float max_a = (float)3.14159265358979323846 / 4.0f;
                float c, sn, rx2, ry2, ang;

                qx = pcx + (float)cos((double)rot) * cl;
                qy = pcy + (float)sin((double)rot) * cl;
                qx = qx < l ? l : qx > r ? r : qx;
                qy = qy < t ? t : qy > b ? b : qy;
                qx -= pcx;
                qy -= pcy;
                c = (float)cos((double)(0.0f - rot));
                sn = (float)sin((double)(0.0f - rot));
                rx2 = 0.0f + (qx * c - qy * sn);
                ry2 = 0.0f + (qx * sn + qy * c);
                ang = (float)atan2((double)ry2, (double)rx2);
                hit = !(ang < 0.0f - max_a || ang > max_a)
                    && (float)sqrt((double)(qx * qx + qy * qy)) < cl;
            }
            if (hit) {
                combat_init_cq(sim, &cq2);
                hit = tr_collision_can_hit(&cq2, pcx, pcy, 0, 0, tcx, tcy, 0, 0);
            }
            if (!hit)
                hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 756 || proj->type == 961) {
            /* myRect.Intersects, then the 200-unit line. Projectile.cs 12415, 12509-12514. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);

            if (!hit) {
                float vx = proj->velocity.x, vy = proj->velocity.y;
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                if ((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy) {
                    vx = 0.0f; /* SafeNormalize(-Vector2.UnitY) */
                    vy = -1.0f;
                } else {
                    vec2_normalize_fna(&vx, &vy);
                }
                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx, pcy,
                                        pcx + vx * 200.0f * proj->scale,
                                        pcy + vy * 200.0f * proj->scale, 22.0f * proj->scale);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 933) {
            /* Zenith. Projectile.Colliding Projectile.cs 12215-12236. */
            tr_tick_rect_t *lb = &sim->world.projectile_lance_hitbox_bounds;
            float num6 = 40.0f, hp = (float)3.14159265358979323846 / 2.0f;
            int hit = 0;
            int32_t zi;

            for (zi = 14; !hit; zi += 15) {
                tr_tick_vec2_t op;
                float orot, num7, v2x, v2y, v3x, v3y;

                if (tr_projectile_old_pos_at(sim, proj, zi, &op) != 0)
                    break; /* past oldPos.Length */
                num7 = proj->local_ai[0] - (float)zi;
                if (num7 < 0.0f || num7 > 60.0f)
                    continue;
                if (tr_projectile_old_rot_at(sim, proj, zi, &orot) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Colliding 933 oldRot Projectile.cs 12222");
                v2x = op.x + (float)proj->width / 2.0f;
                v2y = op.y + (float)proj->height / 2.0f;
                v3x = (float)cos((double)(orot + hp));
                v3y = (float)sin((double)(orot + hp));
                lb->x = tr_f32_to_i32(v2x) - lb->w / 2;
                lb->y = tr_f32_to_i32(v2y) - lb->h / 2;
                hit = rect_intersects(lb->x, lb->y, lb->w, lb->h, nx, ny, npc->width,
                                      npc->height)
                    && aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                         (float)npc->height, v2x - v3x * num6, v2y - v3y * num6,
                                         v2x + v3x * num6, v2y + v3y * num6, 20.0f);
            }
            if (!hit) {
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);
                float v4x = (float)cos((double)(proj->rotation + hp));
                float v4y = (float)sin((double)(proj->rotation + hp));

                lb->x = tr_f32_to_i32(proj->position.x) - lb->w / 2;
                lb->y = tr_f32_to_i32(proj->position.y) - lb->h / 2;
                hit = rect_intersects(lb->x, lb->y, lb->w, lb->h, nx, ny, npc->width,
                                      npc->height)
                    && aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                         (float)npc->height, pcx - v4x * num6, pcy - v4y * num6,
                                         pcx + v4x * num6, pcy + v4y * num6, 20.0f);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 919 || proj->type == 932 || proj->type == 974) {
            /* Projectile.Colliding line arms. Projectile.cs 12262-12285. */
            float f = proj->rotation;
            float ux = (float)cos((double)f), uy = (float)sin((double)f);
            float pcx = proj->position.x + (float)(proj->width / 2);
            float pcy = proj->position.y + (float)(proj->height / 2);
            int hit;

            if (proj->type == 974) {
                float num11 = 46.0f * proj->scale;
                int32_t inf = (int32_t)num11;

                hit = rect_intersects(hx - inf, hy - inf, hw + inf * 2, hh + inf * 2, nx, ny,
                                      npc->width, npc->height)
                    && aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                         (float)npc->height, pcx - ux * num11, pcy - uy * num11,
                                         pcx + ux * num11, pcy + uy * num11,
                                         8.0f * proj->scale);
            } else {
                tr_tick_rect_t *lb = &sim->world.projectile_lance_hitbox_bounds;

                lb->x = tr_f32_to_i32(proj->position.x) - lb->w / 2;
                lb->y = tr_f32_to_i32(proj->position.y) - lb->h / 2;
                hit = rect_intersects(lb->x, lb->y, lb->w, lb->h, nx, ny, npc->width,
                                      npc->height)
                    && aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                         (float)npc->height, pcx - ux * 40.0f, pcy - uy * 40.0f,
                                         pcx + ux * 40.0f, pcy + uy * 40.0f, 8.0f);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->ai_style == 190) {
            if (!colliding_style190(proj, nx, ny, npc->width, npc->height)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj_is_rapier(proj->type)) {
            /* Colliding: myRect.Intersects(targetRect) returns true before
             * the shortsword line test. Projectile.cs 12415. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width,
                                      npc->height)
                || colliding_rapier(proj, npc, nx, ny);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 699) {
            /* Intersects (12415), then the glaive line. Projectile.cs 12442-12449. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);

            if (!hit) {
                float sg = proj->velocity.x > 0.0f ? 1.0f : proj->velocity.x < 0.0f ? -1.0f : 0.0f;
                float f6 = proj->rotation - 3.14159274f / 4.0f * sg
                    + (proj->sprite_direction == -1 ? 3.14159274f : 0.0f);
                float ux = (float)cos((double)f6), uy = (float)sin((double)f6);
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx, pcy, pcx + ux * -95.0f,
                                        pcy + uy * -95.0f, 23.0f * proj->scale);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 707 || proj->type == 697) {
            /* Intersects (12415), then the staff line. Projectile.cs 12425-12437. */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            float reach = proj->type == 697 ? 65.0f : 110.0f;

            if (!hit) {
                float sg = proj->velocity.x > 0.0f ? 1.0f : proj->velocity.x < 0.0f ? -1.0f : 0.0f;
                float f5 = proj->rotation - 3.14159274f / 4.0f * sg;
                float ux = (float)cos((double)f5), uy = (float)sin((double)f5);
                float pcx = proj->position.x + (float)(proj->width / 2);
                float pcy = proj->position.y + (float)(proj->height / 2);

                hit = aabb_v_line_width((float)nx, (float)ny, (float)npc->width,
                                        (float)npc->height, pcx + ux * (0.0f - reach),
                                        pcy + uy * (0.0f - reach), pcx + ux * reach,
                                        pcy + uy * reach, 23.0f * proj->scale);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 711) {
            /* Intersects (12415), then oldPos boxes while penetrate != -1
             * (12546-12554). */
            int hit = rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            int32_t q;

            for (q = 0; !hit && proj->penetrate != -1 && q < 20; q++) {
                tr_tick_vec2_t op;

                if (tr_projectile_old_pos_at(sim, proj, q, &op) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "711 oldPos[%d] Projectile.cs 12547", (int)q);
                if (op.x == 0.0f && op.y == 0.0f)
                    break;
                hit = rect_intersects(tr_f32_to_i32(op.x), tr_f32_to_i32(op.y), hw, hh, nx, ny,
                                      npc->width, npc->height);
            }
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (proj->type == 661) {
            /* Projectile.cs 12372-12375, then myRect.Intersects (12415). */
            float mcx = (float)(hx + hw / 2), mcy = (float)(hy + hh / 2);
            float tcx = (float)(nx + npc->width / 2), tcy = (float)(ny + npc->height / 2);
            float dd = (float)sqrt((double)((mcx - tcx) * (mcx - tcx) + (mcy - tcy) * (mcy - tcy)));
            tr_collision_query_t cq661;
            int hit;

            combat_init_cq(sim, &cq661);
            hit = !(dd > 500.0f)
                && tr_collision_can_hit_line(&cq661, mcx, mcy, 0, 0, tcx, tcy, 0, 0)
                && rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height);
            if (!hit) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        } else if (!rect_intersects(hx, hy, hw, hh, nx, ny, npc->width,
                                    npc->height)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        if (npc_type_ok(npc->type) && tr_npc_sets_zapping_jellyfish(npc->type)) {
            int can_hit_player = 1;

            /* Projectile.cs 10387-10392. TakeDamageFromJellyfish stays
             * fail-closed; a jellyfish that can take damage falls through. */
            if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
                && npc_type_ok(npc->type)
                && tr_npc_sets_counts_as_critter(npc->type)
                && sim->players[owner].dont_hurt_critters)
                can_hit_player = 0;
            if ((npc->dont_take_damage || !can_hit_player)
                && (proj->ai_style == 19 || proj->ai_style == 161
                    || proj->ai_style == 75 || proj->ai_style == 140
                    || (proj_type_ok(proj->type)
                        && (tr_proj_sets_is_awhip(proj->type)
                            || tr_proj_sets_allows_contact_damage_from_jellyfish(proj->type))))) {
                tr_tick_player_t *hurt_pl = &sim->players[owner];
                int32_t jdmg;
                int32_t acd;

                /* Projectile.cs 10387 / Player.TakeDamageFromJellyfish 36832. */
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                jdmg = (int32_t)((double)npc->damage * 1.3);
                rc = tr_player_hurt_from_npc(sim, hurt_pl, npc, jdmg,
                                             -hurt_pl->direction, -1, 1, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
                if (i >= 0 && i < 200)
                    hurt_pl->melee_npc_hit_cooldown[i] = hurt_pl->item_animation;
                acd = (int32_t)((double)hurt_pl->item_animation_max * 0.33);
                if (acd < 1)
                    acd = 1;
                hurt_pl->attack_cd = acd;
                continue;
            }
            if (npc->dont_take_damage || !flag6) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                continue;
            }
        }

        rc = apply_hit(sim, proj, npc, i, &flag4);
        if (rc != TR_TICK_OK)
            return rc;

        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }

    if (flag3 && !proj->reflected) {
        int32_t my = sim->world.my_player;
        int32_t m;

        /* Projectile.cs 11622-11629. netMode 0 has one player; the body
         * skips owner and inactive slots, so this is a no-op. */
        if (my >= 0 && my < TR_TICK_SIM_PLAYER_CAP
            && sim->players[my].hostile) {
            for (m = 0; m < 255; m++) {
                tr_tick_player_t *other;

                if (m == owner)
                    continue;
                if (m >= sim->player_count || m >= TR_TICK_SIM_PLAYER_CAP)
                    continue;
                other = &sim->players[m];
                if (!other->active || other->dead || other->immune
                    || !other->hostile)
                    continue;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Damage PvP other player Projectile.cs 11622");
            }
        }
    }

    /* Post-loop NPC-transform arms. Projectile.cs 11727-11766. */
    if (proj->type == 10 && sim->world.net_mode != 1) {
        /* Projectile.cs 11727-11747. */
        int32_t n;
        for (n = 0; n < 200 && n < sim->npc_count; n++) {
            tr_tick_npc_t *n2 = &sim->npcs[n];
            if (!n2->active)
                continue;
            if (n2->type == 534) {
                if (rect_intersects(hx, hy, hw, hh, (int32_t)n2->position.x,
                                    (int32_t)n2->position.y, n2->width, n2->height)) {
                    rc = tr_npc_transform(sim, n2, 441);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                float cx, cy;
                if (n2->type != 687
                    || !rect_intersects(hx, hy, hw, hh, (int32_t)n2->position.x,
                                        (int32_t)n2->position.y, n2->width, n2->height))
                    continue;
                rc = tr_npc_transform(sim, n2, 683);
                if (rc != TR_TICK_OK)
                    return rc;
                cx = n2->position.x + (float)(n2->width / 2) - 20.0f;
                cy = n2->position.y + (float)(n2->height / 2) - 20.0f;
                /* Utils.PoofOfSmoke(Center - (20, 20)); netMode 2 sends are
                 * no-ops. Projectile.cs 11733-11737. */
                rc = tr_npc_poof_of_smoke(sim, cx, cy);
                if (rc != TR_TICK_OK)
                    return rc;
                if (!sim->world.npc_unlocked_slime_yellow_spawn)
                    sim->world.npc_unlocked_slime_yellow_spawn = 1;
            }
        }
    }

    if ((proj->type == 11 || proj->type == 463) && sim->world.net_mode != 1) {
        /* Projectile.cs 11749-11766 + NPC.AttemptToConvertNPCToEvil
         * (NPC.cs 75004-75026). */
        int crimson = proj->type == 463;
        int32_t n;
        for (n = 0; n < 200 && n < sim->npc_count; n++) {
            tr_tick_npc_t *n2 = &sim->npcs[n];
            int32_t to = 0;
            if (!n2->active)
                continue;
            if (!rect_intersects(hx, hy, hw, hh, (int32_t)n2->position.x,
                                 (int32_t)n2->position.y, n2->width, n2->height))
                continue;
            if (n2->type == 46 || n2->type == 303 || n2->type == 337
                || n2->type == 443 || n2->type == 540)
                to = crimson ? 464 : 47;
            else if (n2->type == 55 || n2->type == 230 || n2->type == 592
                     || n2->type == 593)
                to = crimson ? 465 : 57;
            else if (n2->type == 148 || n2->type == 149)
                to = crimson ? 470 : 168;
            if (to != 0) {
                rc = tr_npc_transform(sim, n2, to);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_strike_npc_hit(tr_tick_sim_t *sim, int32_t npc_slot,
                          const tr_npc_hit_info_t *hit, int from_net,
                          int no_player_interaction, int32_t *dmg_done)
{
    tr_tick_npc_t *npc;
    int rc;
    int32_t dealt = 0;

    /* NPC.StrikeNPC(HitInfo). Player.ItemCheck melee. Body is strike_npc. */
    (void)from_net;
    if (!sim || !hit)
        return TR_TICK_ERR_ARG;
    if (npc_slot < 0 || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for npc", (int)npc_slot);
    npc = &sim->npcs[npc_slot];
    rc = strike_npc(sim, npc, hit->damage, hit->crit, hit->hit_direction,
                    hit->knockback, no_player_interaction, hit->instant_kill,
                    &dealt);
    if (rc != TR_TICK_OK)
        return rc;
    if (dmg_done)
        *dmg_done = dealt;
    return TR_TICK_OK;
}

int tr_npc_combat_player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     int32_t player)
{
    return player_interaction(sim, npc, player);
}

int tr_npc_dust_new(tr_tick_sim_t *sim, float x, float y, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                    uint8_t ca, float scale, int32_t *out_slot)
{
    tr_tick_vec2_t pos;

    pos.x = x;
    pos.y = y;
    return dust_new(sim, pos, width, height, type, speed_x, speed_y, alpha,
                    cr, cg, cb, ca, scale, out_slot);
}

/* Main.dust[slot].name for a write: a missing object or field is a state
 * error (a silent no-op would hide a divergence). No checkpoint: no dust. */
static int dust_field_w(tr_tick_sim_t *sim, int32_t slot, const char *name, int kind,
                        tr_ck_value_t **out)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *f;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    obj = dust_array_item(sim, slot);
    f = obj ? ck_obj_field(obj, name) : NULL;
    if (!f || f->kind != kind)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].%s write", (int)slot,
                                name);
    *out = f;
    return TR_TICK_OK;
}

int tr_npc_dust_scale_velocity(tr_tick_sim_t *sim, int32_t slot, float mx,
                               float my)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;

    obj = dust_array_item(sim, slot);
    if (!obj)
        return sim->ck ? tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)slot)
                       : TR_TICK_OK;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust velocity Dust.cs 165");
    v->u.vec2.x *= mx;
    v->u.vec2.y *= my;
    return TR_TICK_OK;
}

int tr_npc_projectile_from_npc(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                               int32_t slot)
{
    /* Projectile.NewProjectile with EntitySource_Parent(npc):
     * ApplyStatsFromSource (Projectile.TML.cs 119-123) and
     * FindBannerToAssociateTo (Projectile.cs 9381-9388). */
    tr_tick_projectile_t *proj;

    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return TR_TICK_OK;
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    proj->banner_id_to_respond_to = npc_to_banner(npc_banner_id(npc));
    return TR_TICK_OK;
}

int tr_npc_dust_mid_center(tr_tick_sim_t *sim, int32_t slot, float cx,
                           float cy)
{
    /* dust.position = (dust.position + Center) / 2f. */
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return sim->ck ? tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)slot)
                       : TR_TICK_OK;
    v = ck_obj_field(obj, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust position Dust.cs 165");
    v->u.vec2.x = (v->u.vec2.x + cx) / 2.0f;
    v->u.vec2.y = (v->u.vec2.y + cy) / 2.0f;
    return TR_TICK_OK;
}

int tr_npc_dust_get_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         float *x, float *y)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *f = obj ? ck_obj_field(obj, name) : NULL;

    if (!f || f->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].%s", (int)slot, name);
    *x = f->u.vec2.x;
    *y = f->u.vec2.y;
    return TR_TICK_OK;
}

int tr_npc_dust_set_color(tr_tick_sim_t *sim, int32_t slot, const char *name,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, name, TR_CK_KIND_COLOR, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return TR_TICK_OK;
}

int tr_npc_dust_set_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         float x, float y)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, name, TR_CK_KIND_VEC2, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return TR_TICK_OK;
}

int tr_npc_dust_set_f32(tr_tick_sim_t *sim, int32_t slot, const char *name,
                        float v)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, name, TR_CK_KIND_F32, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.f32 = v;
    return TR_TICK_OK;
}

int tr_npc_dust_set_i32(tr_tick_sim_t *sim, int32_t slot, const char *name,
                        int32_t v)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, name, TR_CK_KIND_I32, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.i32 = v;
    return TR_TICK_OK;
}

int tr_npc_dust_set_frame_y(tr_tick_sim_t *sim, int32_t slot, int32_t y)
{
    /* Main.dust[slot].frame.Y = y. */
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, "frame", TR_CK_KIND_RECT, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.rect.y = y;
    return TR_TICK_OK;
}

/* Main.dust[slot].scale; 0 when the slot has no object (culled dummy). */
float tr_npc_dust_get_scale(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return 0.0f;
    v = ck_obj_field(obj, "scale");
    if (v && v->kind == TR_CK_KIND_F32)
        return v->u.f32;
    return 0.0f;
}

int32_t tr_npc_dust_get_type(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return 0;
    v = ck_obj_field(obj, "type");
    if (v && v->kind == TR_CK_KIND_I32)
        return v->u.i32;
    return 0;
}

tr_ck_value_t *tr_npc_dust_obj(tr_tick_sim_t *sim, int32_t slot)
{
    return dust_array_item(sim, slot);
}

int tr_npc_dust_clone(tr_tick_sim_t *sim, int32_t src, int32_t *out)
{
    /* Dust.CloneDust. Dust.cs 280-302 (critters lane). */
    static const char *const k_fields[] = {
        "position", "velocity", "fadeIn", "noGravity", "scale", "rotation",
        "noLight", "active", "type", "color", "alpha", "frame"
    };
    tr_ck_value_t *rf, *obj, *pv, *tv;
    int32_t num = 6000;
    size_t k;
    int rc;

    *out = src;
    if (src == 6000)
        return TR_TICK_OK;
    rf = dust_array_item(sim, src);
    pv = rf ? ck_obj_field(rf, "position") : NULL;
    tv = rf ? ck_obj_field(rf, "type") : NULL;
    if (!pv || pv->kind != TR_CK_KIND_VEC2 || !tv || tv->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] CloneDust Dust.cs 285",
                                (int)src);
    if (tr_world_dust_custom_get(sim, src) != TR_DUST_CUSTOM_NULL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CloneDust customData Dust.cs 300");
    rc = tr_npc_dust_new(sim, pv->u.vec2.x, pv->u.vec2.y, 0, 0, tv->u.i32, 0.0f, 0.0f, 0, 0, 0,
                         0, 0, 1.0f, &num);
    if (rc != TR_TICK_OK)
        return rc;
    *out = num;
    obj = dust_array_item(sim, num);
    rf = dust_array_item(sim, src);
    if (!obj || !rf)
        return TR_TICK_OK;
    for (k = 0; k < sizeof(k_fields) / sizeof(k_fields[0]); k++) {
        tr_ck_value_t *a = ck_obj_field(rf, k_fields[k]);
        tr_ck_value_t *b = ck_obj_field(obj, k_fields[k]);
        if (!a || !b || a->kind != b->kind)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].%s CloneDust",
                                    (int)num, k_fields[k]);
        *b = *a;
    }
    /* shader is presentation; customData is null on both (NewDust nulls it). */
    return TR_TICK_OK;
}

int tr_npc_dust_scale_mul(tr_tick_sim_t *sim, int32_t slot, float mul)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, "scale", TR_CK_KIND_F32, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.f32 *= mul;
    return TR_TICK_OK;
}

int tr_npc_dust_get_no_gravity(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return 0;
    v = ck_obj_field(obj, "noGravity");
    return v && v->kind == TR_CK_KIND_BOOL && v->b;
}

int tr_npc_dust_scale_plus(tr_tick_sim_t *sim, int32_t slot, float add)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, "scale", TR_CK_KIND_F32, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->u.f32 += add;
    return TR_TICK_OK;
}

int tr_npc_dust_add_velocity(tr_tick_sim_t *sim, int32_t slot, float ax,
                             float ay)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return sim->ck ? tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)slot)
                       : TR_TICK_OK;
    v = ck_obj_field(obj, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust velocity Dust.cs 165");
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return TR_TICK_OK;
}

int tr_npc_dust_add_position(tr_tick_sim_t *sim, int32_t slot, float ax,
                             float ay)
{
    tr_ck_value_t *obj = dust_array_item(sim, slot);
    tr_ck_value_t *v;

    if (!obj)
        return sim->ck ? tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)slot)
                       : TR_TICK_OK;
    v = ck_obj_field(obj, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust position Dust.cs 165");
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return TR_TICK_OK;
}

int tr_npc_dust_set_bool(tr_tick_sim_t *sim, int32_t slot, const char *name,
                         int v)
{
    tr_ck_value_t *f;
    int rc = dust_field_w(sim, slot, name, TR_CK_KIND_BOOL, &f);

    if (rc != TR_TICK_OK || !f)
        return rc;
    f->b = v ? 1u : 0u;
    return TR_TICK_OK;
}

int tr_npc_gore_new_scaled_vel(tr_tick_sim_t *sim, float x, float y, float vx,
                               float vy, int32_t type, float scale,
                               float vel_mul)
{
    /* Gore.NewGore then Main.gore[num].velocity *= vel_mul. NewGore fills
     * the first inactive slot (Gore.cs 1110-1120). */
    tr_ck_field_t *f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    int32_t slot = 600;
    int32_t i;
    int rc;

    if (f && f->value.kind == TR_CK_KIND_ARRAY) {
        for (i = 0; i < f->value.n && i < 600; i++) {
            tr_ck_value_t *a = ck_obj_field(&f->value.u.seq.items[i], "active");

            if (a && a->kind == TR_CK_KIND_BOOL && !a->b) {
                slot = i;
                break;
            }
        }
    }
    rc = gore_new(sim, x, y, vx, vy, type, scale);
    if (rc != TR_TICK_OK || slot >= 600 || !f)
        return rc;
    {
        tr_ck_value_t *obj = &f->value.u.seq.items[slot];
        tr_ck_value_t *v = ck_obj_field(obj, "velocity");
        tr_ck_value_t *t = ck_obj_field(obj, "type");

        if (t && t->kind == TR_CK_KIND_I32 && t->u.i32 == type && v
            && v->kind == TR_CK_KIND_VEC2) {
            v->u.vec2.x *= vel_mul;
            v->u.vec2.y *= vel_mul;
        }
    }
    tr_tick_gore_slot_load(sim, slot);
    return TR_TICK_OK;
}

static int gore_update_plain(int32_t type)
{
    /* Gore.Update branches that end in the sticky TextureAssets read
     * (Gore.cs 799) without drawing Main.rand: SpecialAI 0 (gore_new
     * already refuses SpecialAI and LiquidDroplet types) and none of the
     * per-type branches at Gore.cs 299-570, 629, 696, 834. */
    if (type == 1217 || type == 1218 || (type >= 276 && type <= 282)
        || (type >= 570 && type <= 572) || type == 11 || type == 12
        || type == 13 || (type >= 61 && type <= 63) || type == 99
        || (type >= 220 && type <= 222) || (type >= 375 && type <= 377)
        || (type >= 435 && type <= 437) || (type >= 861 && type <= 862)
        || type == 16 || type == 17 || type == 1201 || type == 1208
        || type == 331 || (type >= 580 && type <= 582)
        || (type >= 411 && type <= 430) || (type >= 907 && type <= 909))
        return 0;
    /* Ogre spit 1024-1026: flag (Gore.cs 304) is read only after the
     * texture read, at 805 and 812. */
    return 1;
}


/* GoreID.Sets.SpecialAI. ID/GoreID.cs 23. */
static int gore_special_ai(int32_t t)
{
    if (t == 860 || t == 892 || t == 893 || (t >= 1014 && t <= 1016))
        return 1;
    if (t >= 825 && t <= 827)
        return 2;
    if ((t >= 910 && t <= 925) || (t >= 1113 && t <= 1121)
        || (t >= 1248 && t <= 1255) || t == 1257 || t == 1278
        || t == 1007 || t == 1008)
        return 3;
    if (t >= 1087 && t <= 1090)
        return 4;
    if (t >= 1091 && t <= 1093)
        return 5;
    if (t >= 1202 && t <= 1204)
        return 6;
    if (t == 1225)
        return 7;
    return 0;
}

/* GoreID.Sets.DisappearSpeed / DisappearSpeedAlpha. ID/GoreID.cs 30, 37. */
static int32_t gore_disappear_speed(int32_t t)
{
    if (t == 1007) return 3;
    if (t == 1008) return 10;
    if (t >= 1024 && t <= 1026) return 7;
    return 1;
}

static int32_t gore_disappear_speed_alpha(int32_t t)
{
    if (t == 1007 || t == 1218) return 3;
    if (t == 1008) return 10;
    if (t >= 1024 && t <= 1026) return 7;
    return 1;
}

/* GoreID.Sets.LiquidDroplet. */
static int gore_liquid_droplet(int32_t t)
{
    return (t >= 706 && t <= 717) || t == 943 || t == 1147
        || (t >= 1160 && t <= 1162);
}

static float ck_get_f32(tr_ck_value_t *obj, const char *name)
{
    tr_ck_value_t *v = ck_obj_field(obj, name);
    return (v && v->kind == TR_CK_KIND_F32) ? v->u.f32 : 0.0f;
}

static int32_t ck_get_i32(tr_ck_value_t *obj, const char *name)
{
    tr_ck_value_t *v = ck_obj_field(obj, name);
    return (v && v->kind == TR_CK_KIND_I32) ? v->u.i32 : 0;
}

static int ck_get_bool(tr_ck_value_t *obj, const char *name)
{
    tr_ck_value_t *v = ck_obj_field(obj, name);
    return (v && v->kind == TR_CK_KIND_BOOL) ? (v->b != 0) : 0;
}

static uint8_t ck_get_u8(tr_ck_value_t *obj, const char *name)
{
    tr_ck_value_t *v = ck_obj_field(obj, name);
    if (!v) return 0;
    if (v->kind == TR_CK_KIND_U8) return v->u8v;
    if (v->kind == TR_CK_KIND_I8) return (uint8_t)v->i8v;
    return 0;
}

static void ck_get_vec2(tr_ck_value_t *obj, const char *name, float *x, float *y)
{
    tr_ck_value_t *v = ck_obj_field(obj, name);
    *x = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.x : 0.0f;
    *y = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.y : 0.0f;
}

static int gore_fail(tr_tick_sim_t *sim, const char *what, int32_t type, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Gore.Update %s type=%d Gore.cs %d",
                            what, (int)type, (int)line);
}


/* Tile reads for the gore leaf update. Out-of-array reads as an empty tile. */
static int gore_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && w->state && x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static uint8_t gore_tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!gore_tile_in(w, x, y) || !w->liquid) return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

/* WorldGen.SolidTile(int, int). WorldGen.cs 51917. */
static int gore_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t bits;
    uint16_t t;
    if (!gore_tile_in(w, x, y)) return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if (!(bits & TR_STATE_ACTIVE)) return 0;
    t = w->tile_type[id];
    if (t >= 699 || !sim->world.tile_solid[t] || sim->world.tile_solid_top[t]) return 0;
    if (bits & (TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK | TR_STATE_ACTUATED)) return 0;
    return 1;
}

/* Rectangle(x0,y0,w0,h0).Intersects(x1,y1,w1,h1). */
static int gore_rect_hit(int32_t x0, int32_t y0, int32_t w0, int32_t h0,
                         int32_t x1, int32_t y1, int32_t w1, int32_t h1)
{
    return x1 < x0 + w0 && x0 < x1 + w1 && y1 < y0 + h0 && y0 < y1 + h1;
}

/* Gore_UpdateLeaf. Gore.cs 880-971. Writes position, velocity, rotation,
 * timeLeft, alpha and active through the pointers. */
static int gore_update_leaf(tr_tick_sim_t *sim, tr_ck_value_t *obj, int32_t type,
                            float scale, float *px, float *py, float *vx, float *vy,
                            float *rotation, int32_t *time_left, int32_t *alpha,
                            int *active)
{
    const tr_world_t *w = &sim->ck->world;
    float vecx = *px + 12.0f / 2.0f - 4.0f / 2.0f;
    float vecy = *py + 12.0f / 2.0f - 4.0f / 2.0f;
    float v2x;
    float v2y;
    vecy -= 4.0f;
    v2x = *px - vecx;
    v2y = *py - vecy;
    if (*vy < 0.0f) {
        float v3x = *vx;
        float v3y = -0.2f;
        int32_t num = (int32_t)((float)4 * 0.9f);
        int32_t ptx = tr_f32_to_i32((float)num / 2.0f + vecx) >> 4;
        int32_t pty = tr_f32_to_i32((float)num / 2.0f + vecy) >> 4;
        int flag;
        uint8_t liq;
        tr_vec2_t p;
        tr_vec2_t v;
        if (!tr_worldgen_in_world(ptx, pty, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y)) {
            *active = 0;
            return TR_TICK_OK;
        }
        liq = gore_tile_liquid(w, ptx, pty);
        flag = liq > 0
            && gore_rect_hit(ptx * 16, pty * 16 + liq / 16, 16, 16 - liq / 16,
                             tr_f32_to_i32(vecx), tr_f32_to_i32(vecy) + 6, num, num);
        if (flag) {
            /* Gore.cs 905-920. */
            uint8_t lt = (uint8_t)(w->liquid[tr_tile_id(w, ptx, pty)].flags & TR_LIQUID_TYPE_MASK);

            if (lt == 2) {
                v3x = 0.0f;
            } else if (lt == 1) {
                int32_t k;

                *active = 0;
                for (k = 0; k < 5; k++) {
                    int32_t ds = 6000;
                    int rc = tr_npc_dust_new(sim, *px, *py, num, num, 31, 0.0f, -0.2f, 0, 0, 0,
                                             0, 0, 1.0f, &ds);

                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else {
                v3x = sim->world.wind_speed_current; /* Main.WindForVisuals */
            }
            if ((double)*py > sim->world.world_surface * 16.0)
                v3x = 0.0f;
        }
        if (!gore_solid_tile(sim, ptx, pty + 1) && !flag) {
            *vy = 0.1f;
            *time_left = 0;
            *alpha += 20;
        }
        p.x = vecx;
        p.y = vecy;
        v.x = v3x;
        v.y = v3y;
        v = tr_tick_tile_collision(sim, p, v, num, num, 0, 0, 1);
        v3x = v.x;
        if (flag) /* vector3.ToRotation() + pi / 2. Gore.cs 929. */
            *rotation = (float)atan2((double)v.y, (double)v.x) + (float)3.14159265358979323846 / 2.0f;
        v3x *= 0.94f;
        if (!flag || ((double)v3x > -0.01 && (double)v3x < 0.01))
            v3x = 0.0f;
        if (*time_left > 0)
            *time_left -= gore_disappear_speed(type);
        else
            *alpha += gore_disappear_speed_alpha(type);
        *vx = v3x;
        *px += *vx;
        return TR_TICK_OK;
    }
    {
        float c;
        float sn;
        float v4x;
        float v4y;
        float v5x;
        float v5y;
        int32_t num3 = 4;
        tr_vec2_t p;
        tr_vec2_t v;
        tr_vec4_t s4;
        int32_t gw = 0;
        int32_t gh = 0;
        uint8_t cols = 1;
        uint8_t rows = 1;
        tr_ck_value_t *frame = ck_obj_field(obj, "Frame");
        float wdt;
        float hgt;
        int32_t p2x;
        int32_t p2y;
        uint8_t liq;

        *vy += (float)3.14159265358979323846 / 180.0f;
        /* Vector2.UnitY.RotatedBy(velocity.Y). Utils.cs 966-975. */
        c = (float)cos((double)*vy);
        sn = (float)sin((double)*vy);
        v4x = (0.0f * c - 1.0f * sn) * 1.0f;
        v4y = fabsf(0.0f * sn + 1.0f * c) * 1.0f;
        if ((double)*py < sim->world.world_surface * 16.0)
            v4x += sim->world.wind_speed_current * 4.0f;
        v5x = v4x;
        v5y = v4y;
        p.x = vecx;
        p.y = vecy;
        v.x = v4x;
        v.y = v4y;
        v = tr_tick_tile_collision(sim, p, v, num3, num3, 0, 0, 1);
        s4 = tr_tick_slope_collision(sim, p, v, num3, num3, 1.0f, 0);
        *px = s4.x;
        *py = s4.y;
        v4x = s4.z;
        v4y = s4.w;
        *px += v2x;
        *py += v2y;
        if (v4x != v5x || v4y != v5y)
            *vy = -1.0f;
        if (!tr_gore_texture_size(type, &gw, &gh))
            return gore_fail(sim, "leaf texture missing", type, 950);
        if (frame && frame->kind == TR_CK_KIND_OBJECT) {
            cols = ck_get_u8(frame, "ColumnCount");
            rows = ck_get_u8(frame, "RowCount");
        }
        if (cols == 0 || rows == 0)
            return gore_fail(sim, "leaf frame", type, 950);
        /* Width/Height: scale * GetSourceRectangle. Gore.cs 30-46. */
        wdt = scale * (float)(gw / cols - (cols != 1 ? 2 : 0));
        hgt = scale * (float)(gh / rows - (rows != 1 ? 2 : 0));
        p2x = tr_f32_to_i32(wdt * 0.5f + *px) >> 4;
        p2y = tr_f32_to_i32(hgt * 0.5f + *py) >> 4;
        if (!tr_worldgen_in_world(p2x, p2y, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y)) {
            *active = 0;
            return TR_TICK_OK;
        }
        liq = gore_tile_liquid(w, p2x, p2y);
        if (liq > 0
            && gore_rect_hit(p2x * 16, p2y * 16 + liq / 16, 16, 16 - liq / 16,
                             tr_f32_to_i32(vecx), tr_f32_to_i32(vecy) + 6, num3, num3))
            *vy = -1.0f;
        *px += v4x;
        *py += v4y;
        *rotation = (float)atan2((double)v4y, (double)v4x)
            + (float)3.14159265358979323846 / 2.0f;
        if (*time_left > 0)
            *time_left -= gore_disappear_speed(type);
        else
            *alpha += gore_disappear_speed_alpha(type);
        return TR_TICK_OK;
    }
}

/* Gore.Update with gore textures loaded (full mode, oracle strip 0080 gives
 * TextureAssets.Gore their true sizes). Gore.cs 261-878. ModGore is null
 * and GoreLoader.SetupUpdateType/TakeDownUpdateType do nothing for vanilla
 * gores. Lighting.AddLight is presentation. */
static int gore_coin_step(tr_tick_sim_t *sim, float px, float py, float *vx,
                          float *vy, int32_t alpha, uint8_t row, int32_t *time_left);

static int gore_update_full(tr_tick_sim_t *sim, tr_ck_value_t *obj)
{
    int32_t type = ck_get_i32(obj, "type");
    int sticky = ck_get_bool(obj, "sticky");
    int32_t alpha = ck_get_i32(obj, "alpha");
    int32_t time_left = ck_get_i32(obj, "timeLeft");
    float scale = ck_get_f32(obj, "scale");
    float rotation = ck_get_f32(obj, "rotation");
    float px, py, vx, vy;
    int sa = gore_special_ai(type);
    int flag = type >= 1024 && type <= 1026;
    int active = 1;

    ck_get_vec2(obj, "position", &px, &py);
    ck_get_vec2(obj, "velocity", &vx, &vy);

    if (sticky) {
        /* DeactivateIfOutsideOfWorld. Gore.cs 245-258. */
        int32_t tx = tr_f32_to_i32(px) >> 4;
        int32_t ty = tr_f32_to_i32(py) >> 4;
        float num;
        if (!tr_worldgen_in_world(tx, ty, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y)) {
            ck_set_bool(obj, "active", 0);
            return TR_TICK_OK;
        }
        num = (float)sqrt((double)(vx * vx + vy * vy));
        if (num > 32.0f) {
            float k = 32.0f / num;
            vx *= k;
            vy *= k;
        }
    }
    if (sa == 4 || sa == 5) {
        /* Gore.UpdateAmbientFloorCloud / UpdateAmbientAirborneCloud,
         * Gore.cs 84-158. Tile reads at (position + (15, 0)).ToTileCoordinates. */
        int32_t ptx = tr_f32_to_i32(px + 15.0f) >> 4;
        int32_t pty = tr_f32_to_i32(py) >> 4;
        int flag2 = 0;
        time_left -= gore_disappear_speed(type);
        if (time_left <= 0) {
            ck_set_i32(obj, "timeLeft", time_left);
            ck_set_bool(obj, "active", 0);
            return TR_TICK_OK;
        }
        if (sa == 4) {
            if (gore_solid_tile(sim, ptx, pty)
                || (!gore_solid_tile(sim, ptx, pty + 1) && !gore_solid_tile(sim, ptx, pty + 2)))
                flag2 = 1;
            if (time_left <= 30)
                flag2 = 1;
            vx = 0.4f * sim->world.wind_speed_current; /* Main.WindForVisuals */
            if (!flag2) {
                if (alpha > 220)
                    alpha--;
            } else {
                alpha++;
                if (alpha >= 255)
                    active = 0;
            }
        } else {
            rotation = (float)atan2((double)vy, (double)vx); /* Vector2.ToRotation */
            if (gore_solid_tile(sim, ptx, pty))
                flag2 = 1;
            if (time_left <= 60)
                flag2 = 1;
            if (!flag2) {
                if (alpha > 240 && tr_rng_next_max(&sim->main_rand, 5, 143u) == 0)
                    alpha--;
            } else {
                if (tr_rng_next_max(&sim->main_rand, 5, 147u) == 0)
                    alpha++;
                if (alpha >= 255)
                    active = 0;
            }
        }
        if (active) {
            px += vx;
            py += vy;
        }
        ck_set_vec2(obj, "position", px, py);
        ck_set_vec2(obj, "velocity", vx, vy);
        ck_set_f32(obj, "rotation", rotation);
        ck_set_i32(obj, "alpha", alpha);
        ck_set_i32(obj, "timeLeft", time_left);
        ck_set_bool(obj, "active", active);
        return TR_TICK_OK;
    }
    if (sa == 7) {
        /* Gore.UpdateLightningBunnySparks. Gore.cs 197-215. */
        if (ck_get_u8(obj, "frameCounter") == 0) {
            tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
            int32_t row = tr_rng_next_max(&sim->main_rand, 3, 201u);

            ck_set_u8(obj, "frameCounter", 1);
            if (fr && fr->kind == TR_CK_KIND_OBJECT)
                ck_set_u8(fr, "_currentRow", (uint8_t)row);
        }
        time_left -= gore_disappear_speed(type);
        ck_set_i32(obj, "timeLeft", time_left);
        if (time_left <= 0) {
            ck_set_bool(obj, "active", 0);
            return TR_TICK_OK;
        }
        alpha = (int32_t)(255.0f + (0.0f - 255.0f) * ((float)time_left / 15.0f));
        ck_set_i32(obj, "alpha", alpha);
        {
            /* num = (255 - alpha) / 255 * scale; Lighting.AddLight(position +
             * (Width / 2, Height / 2), num * 0.4, num, num), Width/Height =
             * scale * GetSourceRectangle (Frame 1 x 3). Gore.cs 211-213. */
            tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
            int32_t gw = 0, gh = 0, cols = 1, rows = 1;
            float num, wdt, hgt;
            int lrc;
            if (!tr_gore_texture_size(type, &gw, &gh))
                return gore_fail(sim, "lightning spark texture missing", type, 213);
            if (fr && fr->kind == TR_CK_KIND_OBJECT) {
                cols = ck_get_u8(fr, "ColumnCount");
                rows = ck_get_u8(fr, "RowCount");
            }
            if (cols == 0 || rows == 0)
                return gore_fail(sim, "lightning spark frame", type, 213);
            wdt = scale * (float)(gw / cols - (cols != 1 ? 2 : 0));
            hgt = scale * (float)(gh / rows - (rows != 1 ? 2 : 0));
            num = (255.0f - (float)alpha) / 255.0f;
            num *= scale;
            lrc = tr_light_add_pos(sim, px + wdt / 2.0f, py + hgt / 2.0f, num * 0.4f, num, num);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
        ck_set_vec2(obj, "position", px + vx, py + vy);
        ck_set_vec2(obj, "velocity", vx, vy);
        return TR_TICK_OK;
    }
    if (sa >= 6)
        return gore_fail(sim, "SpecialAI fog/spark", type, 280);
    if ((type == 1217 || type == 1218) && ck_get_u8(obj, "frameCounter") == 0) {
        /* Gore.cs 298-302. */
        tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
        int32_t row = tr_rng_next_max(&sim->main_rand, 3, 301u);

        ck_set_u8(obj, "frameCounter", 1);
        if (fr && fr->kind == TR_CK_KIND_OBJECT)
            ck_set_u8(fr, "_currentRow", (uint8_t)row);
    }

    if (type >= 276 && type <= 282) {
        vx *= 0.98f;
        vy *= 0.98f;
        if (vy < scale)
            vy += 0.05f;
        if ((double)vy > 0.1) {
            if (vx > 0.0f)
                rotation += 0.01f;
            else
                rotation -= 0.01f;
        }
    }

    if (type >= 570 && type <= 572) {
        scale -= 0.001f;
        if ((double)scale <= 0.01) {
            scale = 0.01f;
            time_left = 0;
        }
        sticky = 0;
        rotation = vx * 0.1f;
    } else if (gore_liquid_droplet(type)) {
        return gore_fail(sim, "liquid droplet", type, 328);
    } else if (type == 11 || type == 12 || type == 13 || type == 61 || type == 62
               || type == 63 || type == 99 || type == 220 || type == 221
               || type == 222 || (type >= 375 && type <= 377)
               || (type >= 435 && type <= 437) || (type >= 861 && type <= 862)) {
        vy *= 0.98f;
        vx *= 0.98f;
        scale -= 0.007f;
        if ((double)scale < 0.1) {
            scale = 0.1f;
            alpha = 255;
        }
    } else if (type == 16 || type == 17) {
        vy *= 0.98f;
        vx *= 0.98f;
        scale -= 0.01f;
        if ((double)scale < 0.1) {
            scale = 0.1f;
            alpha = 255;
        }
    } else if (type == 1201) {
        /* Chum. Gore.cs 461-490 (critters lane). */
        const tr_world_t *w = &sim->ck->world;
        int32_t num6, num7;
        uint8_t liq = 0;
        if (ck_get_u8(obj, "frameCounter") == 0) {
            tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
            int32_t row = tr_rng_next_max(&sim->main_rand, 4, 464u);
            ck_set_u8(obj, "frameCounter", 1);
            if (fr && fr->kind == TR_CK_KIND_OBJECT)
                ck_set_u8(fr, "_currentRow", (uint8_t)row);
        }
        scale -= 0.002f;
        if ((double)scale < 0.1) {
            scale = 0.1f;
            alpha = 255;
        }
        rotation += vx * 0.1f;
        num6 = (int32_t)(px + 6.0f) / 16;
        num7 = (int32_t)(py - 6.0f) / 16;
        if (num6 < 0 || num7 < 0 || num6 >= w->width || num7 >= w->height)
            return gore_fail(sim, "chum tile index", type, 474);
        liq = w->liquid[tr_tile_id(w, num6, num7)].amount;
        if (liq <= 0) {
            vy += 0.2f;
            if (vy < 0.0f) {
                vx *= 0.92f;
                vy *= 0.92f;
            }
        } else {
            float num8;
            vy += 0.005f;
            num8 = (float)sqrt((double)(vx * vx + vy * vy));
            if (num8 > 1.0f) {
                vx *= 0.1f;
                vy *= 0.1f;
            } else if (num8 > 0.1f) {
                vx *= 0.98f;
                vy *= 0.98f;
            }
        }
    } else if (type == 1208) {
        /* Floating chum chunk. Gore.cs 489-555 (critters lane). */
        const tr_world_t *w = &sim->ck->world;
        tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
        int32_t gw = 0, gh = 0, cols = 0, rows = 0, num9, num10;
        float wdt, hgt, cx, cy;
        int flag2;
        if (ck_get_u8(obj, "frameCounter") == 0) {
            int32_t row = tr_rng_next_max(&sim->main_rand, 4, 493u);
            ck_set_u8(obj, "frameCounter", 1);
            if (fr && fr->kind == TR_CK_KIND_OBJECT)
                ck_set_u8(fr, "_currentRow", (uint8_t)row);
        }
        if (!tr_gore_texture_size(type, &gw, &gh))
            return gore_fail(sim, "chum chunk texture missing", type, 496);
        if (fr && fr->kind == TR_CK_KIND_OBJECT) {
            cols = ck_get_u8(fr, "ColumnCount");
            rows = ck_get_u8(fr, "RowCount");
        }
        if (cols == 0 || rows == 0)
            return gore_fail(sim, "chum chunk frame", type, 496);
        /* Width/Height: scale * GetSourceRectangle. Gore.cs 30-46. */
        wdt = scale * (float)(gw / cols - (cols != 1 ? 2 : 0));
        hgt = scale * (float)(gh / rows - (rows != 1 ? 2 : 0));
        cx = px + wdt / 2.0f;
        cy = py + hgt / 2.0f;
        num9 = (int32_t)cx / 16;
        num10 = (int32_t)cy / 16;
        if (num9 < 1 || num10 < 1 || num9 >= w->width - 1 || num10 >= w->height - 1)
            return gore_fail(sim, "chum chunk tile index", type, 499);
        flag2 = w->liquid[tr_tile_id(w, num9, num10)].amount > 0;
        scale -= 0.0005f;
        if ((double)scale < 0.1) {
            scale = 0.1f;
            alpha = 255;
        }
        rotation += vx * 0.1f;
        if (flag2) {
            int32_t x = (int32_t)(cx / 16.0f), y = (int32_t)(cy / 16.0f);
            float num14 = py + hgt;
            uint8_t l0, l1, l2;
            int flag3, max_value;
            vx *= 0.9f;
            if (vy > 0.0f)
                vy *= 0.5f;
            /* ChumFloatingChunk_GetWaterLine. Gore.cs 217-243. */
            l0 = w->liquid[tr_tile_id(w, x, y - 1)].amount;
            l1 = w->liquid[tr_tile_id(w, x, y)].amount;
            l2 = w->liquid[tr_tile_id(w, x, y + 1)].amount;
            if (l0 > 0)
                num14 = (float)(y * 16) - (float)((int32_t)l0 / 16);
            else if (l1 > 0)
                num14 = (float)((y + 1) * 16) - (float)((int32_t)l1 / 16);
            else if (l2 > 0)
                num14 = (float)((y + 2) * 16) - (float)((int32_t)l2 / 16);
            if (cy > num14) {
                vy -= 0.1f;
                if (vy < -8.0f)
                    vy = -8.0f;
                if (cy + vy < num14)
                    vy = num14 - cy;
            } else {
                vy = num14 - cy;
            }
            flag3 = !flag2 && (float)sqrt((double)(vx * vx + vy * vy)) < 0.8f;
            max_value = flag2 ? 270 : 15;
            if (tr_rng_next_max(&sim->main_rand, max_value, 538u) == 0 && !flag3) {
                int32_t gs = 600;
                int rc = tr_npc_gore_new_slot(sim, px + 0.0f, py + 6.0f, 0.0f, 0.0f, 1201,
                                              scale * 0.7f, &gs);
                if (rc != TR_TICK_OK)
                    return rc;
                if (flag2) {
                    float d = (float)tr_rng_next_double(&sim->main_rand, 541u) * 2.0f - 1.0f;
                    float f = (float)tr_rng_next_double(&sim->main_rand, 541u);
                    rc = tr_npc_gore_set_vec2(sim, gs, "velocity", 1.0f * d * 0.5f + 0.0f * f,
                                              0.0f * d * 0.5f + 1.0f * f);
                } else {
                    float gx = 0.0f, gy = 0.0f;
                    rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
                    if (rc == TR_TICK_OK && gy < 0.0f)
                        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gx, 0.0f - gy);
                }
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            if (vy == 0.0f)
                vx *= 0.95f;
            vx *= 0.98f;
            vy += 0.3f;
            if (vy > 15.9f)
                vy = 15.9f;
        }
    } else if (type == 331) {
        alpha += 5;
        vy *= 0.95f;
        vx *= 0.95f;
        rotation = vx * 0.1f;
    } else if (sa == 3) {
        /* Gore.cs 555-561. */
        tr_ck_value_t *frame = ck_obj_field(obj, "Frame");
        uint8_t fc = (uint8_t)(ck_get_u8(obj, "frameCounter") + 1);
        ck_set_u8(obj, "frameCounter", fc);
        if (fc >= 8 && vy > 0.2f) {
            uint8_t row = frame ? ck_get_u8(frame, "_currentRow") : 0;
            int32_t num15 = row / 4;
            ck_set_u8(obj, "frameCounter", 0);
            row = (uint8_t)(row + 1);
            if (row >= 4 + num15 * 4)
                row = (uint8_t)(num15 * 4);
            if (frame)
                ck_set_u8(frame, "_currentRow", row);
        }
    } else if (sa != 1 && sa != 2) {
        if (type >= 907 && type <= 909)
            return gore_fail(sim, "bubble 907-909", type, 565);
        else if (type == 1218) {
            tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
            int crc = gore_coin_step(sim, px, py, &vx, &vy, alpha,
                                     fr && fr->kind == TR_CK_KIND_OBJECT
                                         ? ck_get_u8(fr, "_currentRow") : 0,
                                     &time_left);

            if (crc != TR_TICK_OK)
                return crc;
            rotation = 0.0f;
        }
        else if (type < 411 || type > 430) {
            vy += 0.2f;
            rotation += vx * 0.05f;
        } else {
            rotation += vx * 0.1f;
        }
    }

    if (type >= 580 && type <= 582) {
        rotation = 0.0f;
        vx *= 0.95f;
    }
    if (sa == 2)
        return gore_fail(sim, "SpecialAI 2 smoke", type, 638);

    if (type >= 411 && type <= 430) {
        /* Balloon gores. Gore.cs 699-746. */
        int32_t gw = 0, gh = 0;

        alpha = 50;
        vx = (vx * 50.0f + sim->world.wind_speed_current * 2.0f
              + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 701u) * 0.1f) / 51.0f;
        vy = (vy * 50.0f + -0.25f
              + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 702u) * 0.2f) / 51.0f;
        rotation = vx * 0.3f;
        if (!tr_gore_texture_size(type, &gw, &gh))
            return gore_fail(sim, "411-430 balloon texture", type, 704);
        {
            int32_t rw = (int32_t)((float)gw * scale), rh = (int32_t)((float)gh * scale);
            int32_t rx = (int32_t)px, ry = (int32_t)py, k;
            tr_collision_ctx_t ctx;
            tr_vec2_t pos;

            for (k = 0; k < TR_TICK_SIM_PLAYER_CAP && k < 255; k++) {
                const tr_tick_player_t *q = &sim->players[k];
                int32_t qx, qy;

                if (!q->active || q->dead)
                    continue;
                qx = (int32_t)q->position.x;
                qy = (int32_t)q->position.y;
                if (rx < qx + q->width && qx < rx + rw && ry < qy + q->height && qy < ry + rh)
                    time_left = 0;
            }
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            pos.x = px;
            pos.y = py;
            if (tr_collision_solid_collision(&ctx, pos, rw, rh))
                time_left = 0;
        }
        if (time_left > 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 716u) == 0)
                time_left--;
            if (tr_rng_next_max(&sim->main_rand, 50, 719u) == 0)
                time_left -= 5;
            if (tr_rng_next_max(&sim->main_rand, 100, 722u) == 0)
                time_left -= 10;
        } else {
            /* Pop dust (TerraRL_Headless off in the oracle). Gore.cs 725-744. */
            float num25 = (float)gw * scale * 0.8f, num26 = (float)gw * scale,
                  num27 = (float)gh * scale;
            int32_t num28 = 176, l;

            alpha = 255;
            if (type >= 416 && type <= 420)
                num28 = 177;
            if (type >= 421 && type <= 425)
                num28 = 178;
            if (type >= 426 && type <= 430)
                num28 = 179;
            for (l = 0; (float)l < num25; l++) {
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, px, py, (int32_t)num26, (int32_t)num27, num28, 0.0f,
                                         0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", scale);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (sa != 3 && sa != 1) {
        if (sticky) {
            int32_t w = 0;
            int32_t h = 0;
            int32_t num36;
            int32_t ext;
            tr_vec2_t p2;
            tr_vec2_t v2;
            if (!tr_gore_texture_size(type, &w, &h))
                return gore_fail(sim, "texture missing", type, 799);
            num36 = w;
            if (h < num36)
                num36 = h;
            if (flag)
                num36 = 4;
            num36 = (int32_t)((float)num36 * 0.9f);
            ext = (int32_t)((float)num36 * scale);
            p2.x = px;
            p2.y = py;
            v2.x = vx;
            v2.y = vy;
            v2 = tr_tick_tile_collision(sim, p2, v2, ext, ext, 0, 0, 1);
            vx = v2.x;
            vy = v2.y;
            if (vy == 0.0f) {
                if (flag)
                    vx *= 0.94f;
                else
                    vx *= 0.97f;
                if ((double)vx > -0.01 && (double)vx < 0.01)
                    vx = 0.0f;
            }
            if (time_left > 0)
                time_left -= gore_disappear_speed(type);
            else
                alpha += gore_disappear_speed_alpha(type);
        } else {
            alpha += 2 * gore_disappear_speed_alpha(type);
        }
    }

    if (sa == 1) {
        /* Gore_UpdateSail Gore.cs 990-1037. Full mode only: the dedicated
         * oracle throws at TextureAssets.Gore[type] and resets the slot. */
        int32_t gw = 32, gh = 32, num;
        tr_vec2_t p2, v2, v3;

        if (!tr_gore_texture_size(type, &gw, &gh))
            return gore_fail(sim, "sail texture missing", type, 995);
        num = gw;
        if (gh < num)
            num = gh;
        p2.x = px;
        p2.y = py;
        if (vy < 0.0f) {
            /* Gore.cs 1001: only this branch shrinks the box to 0.9; the
             * falling branch (1018-1027) uses the full texture size. */
            int32_t n9 = (int32_t)((float)num * 0.9f);

            v2.x = vx;
            v2.y = 0.6f;
            v2 = tr_tick_tile_collision(sim, p2, v2, (int32_t)((float)n9 * scale),
                                        (int32_t)((float)n9 * scale), 0, 0, 1);
            v2.x *= 0.97f;
            if ((double)v2.x > -0.01 && (double)v2.x < 0.01)
                v2.x = 0.0f;
            if (time_left > 0)
                time_left--;
            else
                alpha++;
            vx = v2.x;
        } else {
            float c, sn;

            vy += 3.14159265358979323846f / 60.0f;
            c = (float)cos((double)vy);
            sn = (float)sin((double)vy);
            v2.x = (0.0f * c - 1.0f * sn) * 2.0f;
            v2.y = fabsf(0.0f * sn + 1.0f * c) * 3.0f;
            v2.x *= 2.0f;
            v2.y *= 2.0f;
            v3 = v2;
            v2 = tr_tick_tile_collision(sim, p2, v2, (int32_t)((float)num * scale),
                                        (int32_t)((float)num * scale), 0, 0, 1);
            if (v2.x != v3.x || v2.y != v3.y)
                vy = -1.0f;
            px += v2.x;
            py += v2.y;
            rotation = (float)atan2((double)v2.y, (double)v2.x) + 3.14159265358979323846f;
            if (time_left > 0)
                time_left--;
            else
                alpha++;
        }
    } else if (sa == 3) {
        int rc = gore_update_leaf(sim, obj, type, scale, &px, &py, &vx, &vy,
                                  &rotation, &time_left, &alpha, &active);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        px += vx;
        py += vy;
    }
    if (alpha >= 255)
        active = 0;
    {
        /* Gore.cs 856-874: a glowing gore lights the tile at its texture
         * centre (the client frame's textures are loaded: true sizes). */
        tr_ck_value_t *lv = ck_obj_field(obj, "light");
        float light = (lv && lv->kind == TR_CK_KIND_F32) ? lv->u.f32 : 0.0f;
        if (light > 0.0f) {
            float n38 = light * scale, n39 = light * scale, n40 = light * scale;
            int32_t gw = 32, gh = 32;
            int lrc;
            if (type == 16) {
                n40 *= 0.3f;
                n39 *= 0.8f;
            } else if (type == 17) {
                n39 *= 0.6f;
                n38 *= 0.3f;
            }
            (void)tr_gore_texture_size(type, &gw, &gh);
            lrc = tr_light_add(sim, (int32_t)((px + (float)gw * scale / 2.0f) / 16.0f),
                               (int32_t)((py + (float)gh * scale / 2.0f) / 16.0f), n38, n39, n40);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
    }

    ck_set_vec2(obj, "position", px, py);
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_f32(obj, "rotation", rotation);
    ck_set_f32(obj, "scale", scale);
    ck_set_i32(obj, "alpha", alpha);
    ck_set_i32(obj, "timeLeft", time_left);
    ck_set_bool(obj, "sticky", sticky);
    ck_set_bool(obj, "active", active);
    return TR_TICK_OK;
}

/* Coin gore 1218 (Golden Slime). Gore.cs 590-619: horizontal drag, a
 * sparkle dust on one roll in five, then gravity. */
static int gore_coin_step(tr_tick_sim_t *sim, float px, float py, float *vx,
                          float *vy, int32_t alpha, uint8_t row, int32_t *time_left)
{
    if (time_left && *time_left > 8)
        *time_left = 8;
    *vx *= 0.95f;
    if (fabsf(*vx) <= 0.1f)
        *vx = 0.0f;
    if (alpha < 100 && (float)sqrt((double)(*vx * *vx + *vy * *vy)) > 0.0f
        && tr_rng_next_max(&sim->main_rand, 5, 598u) == 0) {
        int32_t dt = row == 1 ? 245 : row == 2 ? 244 : 246;
        int32_t ds = 6000;
        int rc = tr_npc_dust_new(sim, px + 6.0f, py + 4.0f, 4, 4, dt, 0.0f, 0.0f,
                                 0, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK) {
            tr_ck_value_t *d = dust_array_item(sim, ds);

            if (d) {
                ck_set_i32(d, "alpha", 255);
                ck_set_f32(d, "scale", 0.8f);
                ck_set_vec2(d, "velocity", 0.0f, 0.0f);
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    *vy += 0.2f;
    return TR_TICK_OK;
}

static int gore_update_puff(int32_t type)
{
    /* Gore.cs 443 list: the non-sticky smoke / puff gores. */
    return type == 11 || type == 12 || type == 13 || (type >= 61 && type <= 63)
        || type == 99 || (type >= 220 && type <= 222)
        || (type >= 375 && type <= 377) || (type >= 435 && type <= 437)
        || (type >= 861 && type <= 862);
}

static void gore_puff_step(tr_ck_value_t *obj)
{
    /* Gore.Update for a non-sticky puff gore (Gore.cs 443-450, 829-831,
     * 853-857): no texture read, so the dedicated oracle runs it to the
     * end. DisappearSpeedAlpha is 1 for these types (GoreID.cs 37). */
    tr_ck_value_t *vel = ck_obj_field(obj, "velocity");
    tr_ck_value_t *pos = ck_obj_field(obj, "position");
    tr_ck_value_t *sc = ck_obj_field(obj, "scale");
    tr_ck_value_t *al = ck_obj_field(obj, "alpha");
    tr_ck_value_t *ac = ck_obj_field(obj, "active");

    if (!vel || !pos || !sc || !al || !ac)
        return;
    vel->u.vec2.y *= 0.98f;
    vel->u.vec2.x *= 0.98f;
    sc->u.f32 -= 0.007f;
    if ((double)sc->u.f32 < 0.1) {
        sc->u.f32 = 0.1f;
        al->u.i32 = 255;
    }
    al->u.i32 += 2;
    pos->u.vec2.x += vel->u.vec2.x;
    pos->u.vec2.y += vel->u.vec2.y;
    if (al->u.i32 >= 255)
        ac->b = 0;
}

int tr_npc_gore_update(tr_tick_sim_t *sim, int32_t slot)
{
    /* Main.DoUpdateInWorld gore loop Main.cs 15354-15370, Gore.Update
     * Gore.cs 261-870. The dedicated oracle has no gore textures, so a
     * sticky gore throws at TextureAssets.Gore[type].IsLoaded (Gore.cs 799);
     * Main.ignoreErrors catches it and the slot becomes new Gore()
     * (Main.cs 15362). Nothing before that read draws Main.rand for the
     * plain types, and every field set before it is discarded. */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    int32_t i;
    int32_t lo;
    int32_t hi;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Main.cs 15354");
    arr = &f->value;
    lo = slot >= 0 ? slot : 0;
    hi = slot >= 0 ? slot + 1 : arr->n;
    if (hi > arr->n)
        hi = arr->n;
    if (hi > 600)
        hi = 600;
    for (i = lo; i < hi; i++) {
        tr_ck_value_t *obj = &arr->u.seq.items[i];
        tr_ck_value_t *v;
        tr_ck_value_t *frame;
        int32_t type;
        int32_t tx;
        int32_t ty;
        float px;
        float py;

        v = ck_obj_field(obj, "active");
        if (!v || v->kind != TR_CK_KIND_BOOL || !v->b)
            continue;
        if (!sim->world.ignore_errors) {
            /* Full mode: textures carry their sizes, nothing throws. */
            int rc = gore_update_full(sim, obj);
            if (rc != TR_TICK_OK)
                return rc;
            tr_tick_gore_slot_load(sim, i);
            continue;
        }
        v = ck_obj_field(obj, "sticky");
        if (v && v->kind == TR_CK_KIND_BOOL && !v->b) {
            /* World lane: a non-sticky gore (falling-star 16/17) reads no
             * texture until the light at Gore.cs 870-873, which throws
             * when light > 0 and the slot becomes new Gore(); without
             * light the update runs as in full mode. */
            tr_ck_value_t *lv = ck_obj_field(obj, "light");
            if (!lv || lv->kind != TR_CK_KIND_F32 || !(lv->u.f32 > 0.0f)) {
                int rc = gore_update_full(sim, obj);
                if (rc != TR_TICK_OK)
                    return rc;
                tr_tick_gore_slot_load(sim, i);
                continue;
            }
            goto reset_gore;
        }
        v = ck_obj_field(obj, "type");
        type = (v && v->kind == TR_CK_KIND_I32) ? v->u.i32 : 0;
        if (gore_update_puff(type)) {
            tr_ck_value_t *st = ck_obj_field(obj, "sticky");

            if (st && st->kind == TR_CK_KIND_BOOL && !st->b) {
                gore_puff_step(obj);
                tr_tick_gore_slot_load(sim, i);
                continue;
            }
        }
        if (type == 1217 || type == 1218) {
            /* Gore.cs 298-302: the frame roll draws Main.rand before the
             * sticky texture read throws (after the out-of-world check). */
            tr_ck_value_t *st = ck_obj_field(obj, "sticky");

            if (st && st->kind == TR_CK_KIND_BOOL && st->b) {
                v = ck_obj_field(obj, "position");
                px = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.x : 0.0f;
                py = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.y : 0.0f;
                tx = tr_f32_to_i32(px) >> 4;
                ty = tr_f32_to_i32(py) >> 4;
                if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
                    || ty >= sim->world.max_tiles_y) {
                    ck_set_bool(obj, "active", 0);
                    tr_tick_gore_slot_load(sim, i);
                    continue;
                }
                {
                    tr_ck_value_t *fr = ck_obj_field(obj, "Frame");
                    uint8_t row = fr && fr->kind == TR_CK_KIND_OBJECT
                        ? ck_get_u8(fr, "_currentRow") : 0;

                    if (ck_get_u8(obj, "frameCounter") == 0)
                        row = (uint8_t)tr_rng_next_max(&sim->main_rand, 3, 301u);
                    if (type == 1218) {
                        tr_ck_value_t *vv = ck_obj_field(obj, "velocity");
                        tr_ck_value_t *av = ck_obj_field(obj, "alpha");
                        float cvx = vv && vv->kind == TR_CK_KIND_VEC2 ? vv->u.vec2.x : 0.0f;
                        float cvy = vv && vv->kind == TR_CK_KIND_VEC2 ? vv->u.vec2.y : 0.0f;
                        float vlen = (float)sqrt((double)(cvx * cvx + cvy * cvy));
                        int crc;

                        if (vlen > 32.0f) {
                            cvx *= 32.0f / vlen;
                            cvy *= 32.0f / vlen;
                        }
                        crc = gore_coin_step(sim, px, py, &cvx, &cvy,
                                             av && av->kind == TR_CK_KIND_I32 ? av->u.i32 : 0,
                                             row, NULL);
                        if (crc != TR_TICK_OK)
                            return crc;
                    }
                }
                goto reset_gore;
            }
        }
        if (gore_special_ai(type) == 3) {
            /* Falling leaf without textures: the sticky out-of-world check
             * (Gore.cs 270-272), then the first Width read throws and the
             * slot becomes new Gore() with no draws (ux-vanity-trees-abort,
             * critters lane). */
            v = ck_obj_field(obj, "position");
            px = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.x : 0.0f;
            py = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.y : 0.0f;
            tx = tr_f32_to_i32(px) >> 4;
            ty = tr_f32_to_i32(py) >> 4;
            if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
                || ty >= sim->world.max_tiles_y) {
                ck_set_bool(obj, "active", 0);
                continue;
            }
            goto reset_gore;
        }
        if (!gore_update_plain(type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Gore.Update type=%d Gore.cs 299",
                                    (int)type);
        v = ck_obj_field(obj, "sticky");
        if (!v || v->kind != TR_CK_KIND_BOOL || !v->b)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Gore.Update non-sticky Gore.cs 829");
        v = ck_obj_field(obj, "position");
        px = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.x : 0.0f;
        py = (v && v->kind == TR_CK_KIND_VEC2) ? v->u.vec2.y : 0.0f;
        /* DeactivateIfOutsideOfWorld Gore.cs 245-258, ToTileCoordinates. */
        tx = tr_f32_to_i32(px) >> 4;
        ty = tr_f32_to_i32(py) >> 4;
        if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
            || ty >= sim->world.max_tiles_y) {
            ck_set_bool(obj, "active", 0);
            tr_tick_gore_slot_load(sim, i);
            continue;
        }
    reset_gore:
        /* new Gore(): Gore.cs 16-29, Gore.TML.cs. */
        ck_set_vec2(obj, "position", 0.0f, 0.0f);
        ck_set_vec2(obj, "velocity", 0.0f, 0.0f);
        ck_set_f32(obj, "rotation", 0.0f);
        ck_set_f32(obj, "scale", 0.0f);
        ck_set_i32(obj, "alpha", 0);
        ck_set_i32(obj, "type", 0);
        ck_set_f32(obj, "light", 0.0f);
        ck_set_bool(obj, "active", 0);
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
        ck_set_bool(obj, "behindTiles", 0);
        ck_set_u8(obj, "frameCounter", 0);
        ck_set_i32(obj, "realType", 0);
        ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
        frame = ck_obj_field(obj, "Frame");
        if (frame && frame->kind == TR_CK_KIND_OBJECT) {
            ck_set_i32(frame, "PaddingX", 2);
            ck_set_i32(frame, "PaddingY", 2);
            ck_set_u8(frame, "ColumnCount", 1);
            ck_set_u8(frame, "RowCount", 1);
            ck_set_u8(frame, "_currentColumn", 0);
            ck_set_u8(frame, "_currentRow", 0);
        }
        tr_tick_gore_slot_load(sim, i);
    }
    return TR_TICK_OK;
}

int tr_projectile_crystal_dart_retarget(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                        int32_t skip)
{
    /* Crystal Dart 477 picks a random chaseable NPC 20..700 away in line of
     * sight (at most 9) and turns toward it at the same speed. Projectile.cs
     * 11100-11124 (on hit, skip = the hit NPC) and 14610-14634 (bounce). */
    int32_t arr[10];
    int32_t n = 0, l, cnt = sim->npc_count < 200 ? sim->npc_count : 200;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    tr_collision_query_t cq;

    combat_init_cq(sim, &cq);
    for (l = 0; l < cnt; l++) {
        const tr_tick_npc_t *o = &sim->npcs[l];
        float ox, oy, d;

        if (l == skip)
            continue;
        if (!(o->active && o->chaseable && o->life_max > 5 && !o->dont_take_damage
              && !o->friendly && !o->immortal))
            continue;
        ox = o->position.x + (float)(o->width / 2);
        oy = o->position.y + (float)(o->height / 2);
        d = (float)sqrt((double)((cx - ox) * (cx - ox) + (cy - oy) * (cy - oy)));
        if (d > 20.0f && d < 700.0f && tr_collision_can_hit_line(&cq, cx, cy, 1, 1, ox, oy, 1, 1)) {
            arr[n++] = l;
            if (n >= 9)
                break;
        }
    }
    if (n > 0) {
        const tr_tick_npc_t *o;
        float vx, vy, inv, sp;

        n = tr_rng_next_max(&sim->main_rand, n, 11119u);
        o = &sim->npcs[arr[n]];
        vx = o->position.x + (float)(o->width / 2) - cx;
        vy = o->position.y + (float)(o->height / 2) - cy;
        sp = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                  + proj->velocity.y * proj->velocity.y));
        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
        vx *= inv;
        vy *= inv;
        proj->velocity.x = vx * sp;
        proj->velocity.y = vy * sp;
        proj->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_combat_hit_effect_dmg(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t hit_direction,
                                 double dmg)
{
    /* NPC.HitEffect(int, double): instantKill = dmg == 9999, which passes
     * Damage 1 on to VanillaHitEffect. NPC.cs 66043-66055 (critters lane). */
    int instant = dmg == 9999.0;
    if (npc->active && npc->type == 437) {
        /* Mysterious Tablet: only the instant-kill shards. NPC.cs 66978-66983. */
        int k, rc;
        if (!instant)
            return TR_TICK_OK;
        for (k = 0; k < 6; k++) {
            double a = tr_rng_next_double(&sim->main_rand, 66980u) * 6.2831854820251465;
            double b = tr_rng_next_double(&sim->main_rand, 66980u) * 6.2831854820251465;
            float c = (float)cos(a - b), sn = (float)sin(a - b);
            float ux = 0.0f + (0.0f * c - 1.0f * sn), uy = 0.0f + (0.0f * sn + 1.0f * c);
            rc = gore_new(sim, npc->position.x + (float)(npc->width / 2) - 10.0f,
                          npc->position.y + (float)(npc->height / 2) - 10.0f, ux * 5.0f,
                          uy * 5.0f, 728 + k, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return hit_effect(sim, npc, hit_direction, instant ? 1.0 : (double)(int32_t)dmg,
                      instant);
}

int tr_npc_combat_hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.HitEffect() defaults: hitDirection 0, dmg 10.0. NPC.cs 66043. */
    return hit_effect(sim, npc, 0, 10.0, 0);
}

/* Utils.PoofOfSmoke Utils.cs 644-658: 3-6 smoke gores and 10 dusts. Each
 * Main.rand draw sits where C# evaluates it (velocity argument before the
 * gore type; the dust angle before its speed factor). */
int tr_npc_poof_of_smoke(tr_tick_sim_t *sim, float px, float py)
{
    tr_ck_field_t *f;
    int32_t num, i;
    int rc;

    num = tr_rng_next_range(&sim->main_rand, 3, 7, 646u);
    for (i = 0; i < num; i++) {
        float a = (float)tr_rng_next_double(&sim->main_rand, 648u) * ((float)3.14159265358979323846 * 2.0f);
        float vx = (float)cos((double)a) * 2.0f * 0.7f;
        float vy = (float)sin((double)a) * 0.7f * 0.7f;
        int32_t gt = tr_rng_next_range(&sim->main_rand, 11, 14, 648u);
        int32_t slot = 600;
        rc = gore_new_slot(sim, px, py, vx, vy, gt, 1.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
        if (f && f->value.kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < f->value.n) {
            tr_ck_value_t *obj = &f->value.u.seq.items[slot];
            float gx, gy;
            ck_set_f32(obj, "scale", 0.7f);
            ck_get_vec2(obj, "velocity", &gx, &gy);
            ck_set_vec2(obj, "velocity", gx * 0.5f, gy * 0.5f);
        }
        tr_tick_gore_slot_load(sim, slot);
    }
    for (i = 0; i < 10; i++) {
        int32_t ds = TR_DUST_DUMMY;
        float a, m, dx, dy;
        rc = dust_new(sim, (tr_tick_vec2_t){ px, py }, 14, 14, 16, 0.0f, 0.0f, 100,
                      0, 0, 0, 0, 1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_add_position(sim, ds, 5.0f, 5.0f);
        if (rc != TR_TICK_OK)
            return rc;
        a = (float)tr_rng_next_double(&sim->main_rand, 656u) * ((float)3.14159265358979323846 * 2.0f);
        m = 0.5f + 0.5f * (float)tr_rng_next_double(&sim->main_rand, 656u);
        dx = (float)cos((double)a) * 2.0f * 0.7f * m;
        dy = (float)sin((double)a) * 0.7f * 0.7f * m;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx, dy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_collision_aabb_v_line_width(float ox, float oy, float ow, float oh, float lsx, float lsy,
                                   float lex, float ley, float line_width)
{
    return aabb_v_line_width(ox, oy, ow, oh, lsx, lsy, lex, ley, line_width);
}
