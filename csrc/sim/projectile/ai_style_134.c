/* Exact port of Projectile.VanillaAI aiStyle 134 (AI_134_Ballista).
 * Oracle: Projectile.cs 28635-28637 dispatch, body 49315-49411,
 * AI_134_Ballista_FindTarget 49240-49275, GetBallistraShotDelay 49413-49425.
 * Census ai_styles.json projectile style=134 types 677, 678, 679.
 *
 * Supported types: Ballista Rod 677, Ballista Cane 678, Ballista Staff 679.
 * Unknown types fail closed. SoundEngine.PlayTrackedSound returns under
 * Main.dedServ before work. The bolt is type 680 via NewProjectile.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style134_types[] = { 677, 678, 679 };

static const float k_pi = (float)3.14159265358979323846;
static const float k_two_pi = (float)(3.14159265358979323846 * 2.0);

int tr_projectile_style134_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style134_types) / sizeof(k_style134_types[0]); i++) {
        if (k_style134_types[i] == type)
            return 1;
    }
    return 0;
}

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_nan(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t vec_sub(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x - b.x;
    o.y = a.y - b.y;
    return o;
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. FNA Vector2.cs 387-390. */
    float v1 = a.x - b.x;
    float v2 = a.y - b.y;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t fallback)
{
    /* Utils.SafeNormalize -> Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val;
    tr_tick_vec2_t o;
    if (vec_zero(v) || vec_nan(v))
        return fallback;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static float vec_to_rot(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    if (target < cur) {
        num = target + k_pi * 2.0f;
        if (num - cur > cur - target)
            angle = cur + (target - cur) * amount;
        else
            angle = cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        if (target - cur > cur - num)
            angle = cur + (num - cur) * amount;
        else
            angle = cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static int32_t f32_sign(float x)
{
    /* Math.Sign(float). */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. attacker unused,
     * ignoreDontTakeDamage false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int can_hit_line_point(tr_tick_sim_t *sim, tr_tick_vec2_t a,
                              tr_tick_vec2_t b)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(spot, 0, 0, npc.Center, 0, 0).
     * Projectile.cs 49252 / 49269. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    return tr_collision_can_hit_line(&cq, a.x, a.y, 0, 0, b.x, b.y, 0, 0);
}

static int consider_target(tr_tick_sim_t *sim, tr_tick_vec2_t shooting_spot,
                           float shot_range, float dead_bottom_angle,
                           const tr_tick_npc_t *npc, int32_t who, int32_t *best)
{
    float num2;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t def;
    tr_tick_vec2_t ncenter;

    ncenter = entity_center(npc->position, npc->width, npc->height);
    num2 = vec_dist(shooting_spot, ncenter);
    if (num2 > shot_range)
        return 0;
    def.x = 0.0f;
    def.y = 1.0f;
    vector = vec_safe_norm(vec_sub(ncenter, shooting_spot), def);
    if ((fabsf(vector.x) < fabsf(vector.y) * dead_bottom_angle)
        && vector.y > 0.0f)
        return 0;
    if (*best != -1) {
        tr_tick_npc_t *cur = &sim->npcs[*best];
        if (num2 >= vec_dist(shooting_spot,
                             entity_center(cur->position, cur->width,
                                           cur->height)))
            return 0;
    }
    if (!can_hit_line_point(sim, shooting_spot, ncenter))
        return 0;
    *best = who;
    return 1;
}

static int32_t find_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                           float shot_range, float dead_bottom_angle,
                           tr_tick_vec2_t shooting_spot)
{
    /* Projectile.AI_134_Ballista_FindTarget. Projectile.cs 49240-49275. */
    int32_t num = -1;
    int32_t owner;
    int32_t target;
    int32_t j;
    tr_tick_player_t *pl;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return -1;
    pl = &sim->players[owner];
    target = pl->minion_attack_target_npc;
    /* OwnerMinionAttackTargetNPC. Projectile.cs 480-486. */
    if (target >= 0) {
        if (target < 200 && target < TR_TICK_SIM_NPC_CAP
            && target < sim->npc_count) {
            tr_tick_npc_t *owner_minion = &sim->npcs[target];
            if (npc_can_be_chased(owner_minion)) {
                int32_t i;
                /* Oracle uses a 1-iteration loop so continue skips the
                 * rest of the body. Projectile.cs 49245-49255. */
                for (i = 0; i < 1; i++) {
                    if (!npc_can_be_chased(owner_minion))
                        continue;
                    (void)consider_target(sim, shooting_spot, shot_range,
                                          dead_bottom_angle, owner_minion,
                                          owner_minion->who_am_i, &num);
                }
            }
        }
        if (num != -1)
            return num;
    }

    for (j = 0; j < 200; j++) {
        tr_tick_npc_t *npc;
        if (j >= sim->npc_count || j >= TR_TICK_SIM_NPC_CAP)
            continue;
        npc = &sim->npcs[j];
        if (!npc_can_be_chased(npc))
            continue;
        (void)consider_target(sim, shooting_spot, shot_range, dead_bottom_angle,
                              npc, j, &num);
    }
    return num;
}

static int32_t ballistra_shot_delay(const tr_tick_player_t *pl)
{
    /* Projectile.GetBallistraShotDelay. Projectile.cs 49413-49425. */
    int32_t result = 160;
    if (pl->set_squire_t3)
        result = 100;
    if (pl->ballista_panic)
        result = 60;
    if (pl->ballista_panic && pl->set_squire_t3)
        result = 30;
    return result;
}

static int fire_bolt(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     tr_tick_vec2_t center, tr_tick_vec2_t vel, int32_t shot_type)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;
    tr_tick_player_t *pl;
    int32_t owner;

    /* Projectile.NewProjectile. Projectile.cs 49399 / 9159.
     * GetProjectileSource_FromThis is EntitySource_Parent. */
    owner = proj->owner;
    rc = tr_projectile_new(sim, center.x, center.y, vel.x, vel.y, shot_type,
                           proj->damage, proj->knock_back, owner, 0.0f, 0.0f,
                           0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_134 NewProjectile slot %d Projectile.cs 49399",
                                (int)slot);
    child = &sim->projectiles[slot];
    /* FindBannerToAssociateTo from EntitySource_Parent. Projectile.cs 9381. */
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    /* ApplyStatsFromSource. Projectile.TML.cs 119-160. */
    child->original_damage = child->damage;
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    /* Player.TryUpdateChannel. Player.cs 43335-43337. */
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
        pl = &sim->players[owner];
        if (pl->channel_shot_cache.projectile_type_expected == child->type)
            pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_134(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float shot_range;
    float dead_bottom_angle;
    tr_tick_vec2_t center;
    int32_t num;
    int32_t num2;
    float num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t ballistra_delay;
    int32_t num7;
    tr_tick_player_t *pl;
    int32_t owner;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 134 has no sim");
    if (!tr_projectile_style134_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle 134 type=%d Projectile.cs 49315",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_134 owner=%d Projectile.cs 49326",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.AI_134_Ballista. Projectile.cs 49315-49411. */
    shot_range = 900.0f;
    dead_bottom_angle = 0.75f;
    center = entity_center(proj->position, proj->width, proj->height);
    num = 680;
    num2 = 12;
    num3 = 16.0f;
    num4 = 1;
    num5 = 5;
    num6 = 5;
    if (pl->set_squire_t2)
        num3 = 21.0f;

    ballistra_delay = ballistra_shot_delay(pl);
    num2 = num6;
    num7 = proj->type;
    if (num7 == 677)
        center.y -= 4.0f;

    if (proj->ai[0] == 0.0f) {
        proj->direction = pl->direction;
        proj->sprite_direction = pl->direction;
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
        if (proj->direction == -1)
            proj->rotation = k_pi;
    }

    if (proj->ai[0] == 1.0f) {
        int flag = 0;
        int32_t num8;
        proj->frame = 0;
        if (pl->ballista_panic && proj->ai[1] > 60.0f)
            proj->ai[1] = 60.0f;
        if (pl->ballista_panic && pl->set_squire_t3 && proj->ai[1] > 30.0f)
            proj->ai[1] = 30.0f;
        if (proj->ai[1] > 0.0f)
            proj->ai[1] -= 1.0f;
        else
            flag = 1;

        num8 = find_target(sim, proj, shot_range, dead_bottom_angle, center);
        if (num8 != -1) {
            tr_tick_vec2_t vector;
            tr_tick_vec2_t def;
            tr_tick_npc_t *npc;
            if (num8 < 0 || num8 >= TR_TICK_SIM_NPC_CAP
                || num8 >= sim->npc_count)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "AI_134 target=%d Projectile.cs 49360",
                                        (int)num8);
            npc = &sim->npcs[num8];
            def.x = 0.0f;
            def.y = 1.0f;
            vector = vec_safe_norm(vec_sub(entity_center(npc->position,
                                                         npc->width, npc->height),
                                           center),
                                   def);
            proj->rotation = angle_lerp(proj->rotation, vec_to_rot(vector),
                                        0.08f);
            if (proj->rotation > k_pi / 2.0f
                || proj->rotation < -(k_pi / 2.0f))
                proj->direction = -1;
            else
                proj->direction = 1;

            if (flag && owner == sim->world.my_player) {
                proj->direction = f32_sign(vector.x);
                proj->ai[0] = 2.0f;
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
            }
        } else {
            float target_angle = 0.0f;
            if (proj->direction == -1)
                target_angle = k_pi;
            proj->rotation = angle_lerp(proj->rotation, target_angle, 0.05f);
        }
    } else if (proj->ai[0] == 2.0f) {
        int32_t num9;
        tr_tick_vec2_t vector2;
        proj->frame = num4 + (int32_t)(proj->ai[1] / (float)num6);
        if (proj->ai[1] == (float)num2) {
            /* SoundEngine.PlayTrackedSound skipped under Main.dedServ.
             * SoundEngine.TML.cs 36-38 / 85-86. */
            vector2.x = (float)proj->direction;
            vector2.y = 0.0f;
            num9 = find_target(sim, proj, shot_range, dead_bottom_angle,
                               center);
            if (num9 != -1) {
                tr_tick_vec2_t def;
                tr_tick_npc_t *npc;
                if (num9 < 0 || num9 >= TR_TICK_SIM_NPC_CAP
                    || num9 >= sim->npc_count)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_134 fire target=%d Projectile.cs 49389",
                                            (int)num9);
                npc = &sim->npcs[num9];
                def.x = (float)proj->direction;
                def.y = 0.0f;
                vector2 = vec_safe_norm(vec_sub(entity_center(npc->position,
                                                              npc->width,
                                                              npc->height),
                                                center),
                                        def);
            }
            proj->rotation = vec_to_rot(vector2);
            if (proj->rotation > k_pi / 2.0f
                || proj->rotation < -(k_pi / 2.0f))
                proj->direction = -1;
            else
                proj->direction = 1;

            vector2.x *= num3;
            vector2.y *= num3;
            if (owner == sim->world.my_player) {
                rc = fire_bolt(sim, proj, center, vector2, num);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }

        proj->ai[1] += 1.0f;
        if (proj->ai[1] >= (float)(num5 * num6)) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = (float)ballistra_delay;
        }
    }

    proj->sprite_direction = proj->direction;
    proj->tile_collide = 1;
    proj->velocity.y += 0.2f;
    return TR_TICK_OK;
}
