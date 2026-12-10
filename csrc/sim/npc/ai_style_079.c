/* Exact port of the inline aiStyle 79 body (Moon Lord head).
 * Oracle: NPC.cs 27464-27814. Census ai_styles.json style=79 type 396.
 * Unknown types fail closed. Missing-core HitEffect, PopAllAttached
 * (localAI[3]==13), ai[0] -3/-2/1/2, remix deathray extra shots, and
 * the num1274 debug arms stay fail-closed until a fixture reaches them.
 * Dust.NewDust and SoundEngine are presentation; NextDouble in the
 * deathray charge arm still runs and is closed with that arm. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style79_types[] = {
    396
};

/* NPC.InitializeMoonLordAttacks. NPC.cs 994-1104. Head uses [*, 2, *, *]. */
static const int32_t k_ml_attacks[3][3][2][5] = {
    {
        { { 0, 1, 2, 0, 3 }, { 50, 70, 330, 60, 90 } },
        { { 1, 0, 3, 0, 2 }, { 70, 50, 90, 60, 330 } },
        { { 3, 0, 2, 3, 1 }, { 180, 30, 435, 180, 375 } }
    },
    {
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } }
    },
    {
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
        { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } }
    }
};

int tr_npc_style79_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style79_types) / sizeof(k_style79_types[0]); i++) {
        if (k_style79_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. NPC.cs 27515 / 27633. */
    return (float)3.14159265358979323846;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static void set_center(tr_tick_npc_t *npc, float cx, float cy)
{
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
}

static float vec2_length(float x, float y)
{
    /* Vector2.Length. float mul then double sqrt. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static void to_rotation_vector2(float f, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)f);
    *oy = (float)sin((double)f);
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static void vec2_from_elipse(float ang_x, float ang_y, float sz_x, float sz_y,
                             float *ox, float *oy)
{
    /* Utils.Vector2FromElipse. Utils.cs 561-575. */
    float nx;
    float ny;
    float vx;
    float vy;

    if (sz_x == 0.0f && sz_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    if (ang_x == 0.0f && ang_y == 0.0f) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    vec2_normalize(ang_x, ang_y, &ang_x, &ang_y);
    vec2_normalize(sz_x, sz_y, &vx, &vy);
    vx = 1.0f / vx;
    vy = 1.0f / vy;
    ang_x *= vx;
    ang_y *= vy;
    vec2_normalize(ang_x, ang_y, &nx, &ny);
    *ox = nx * sz_x / 2.0f;
    *oy = ny * sz_y / 2.0f;
}

static float math_helper_lerp(float a, float b, float amount)
{
    /* MathHelper.Lerp. */
    return a + (b - a) * amount;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. MathHelper.cs 314-329. */
    float two_pi = k_pi() * 2.0f;
    if (angle > -k_pi() && angle <= k_pi())
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -k_pi())
        return angle + two_pi;
    if (angle > k_pi())
        return angle - two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    if (target < cur) {
        num = target + k_pi() * 2.0f;
        if (num - cur > cur - target)
            angle = math_helper_lerp(cur, target, amount);
        else
            angle = math_helper_lerp(cur, num, amount);
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi() * 2.0f;
        if (target - cur > cur - num)
            angle = math_helper_lerp(cur, num, amount);
        else
            angle = math_helper_lerp(cur, target, amount);
    }
    return wrap_angle(angle);
}

static int fire_eye(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                    float x, float y, float vx, float vy)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 462. NPC.cs 27717.
     * GetSpawnSource_ForProjectile is EntitySource_Parent. NPC.cs 73997.
     * NPCtoBanner(396) is 0. Item.cs 2636-2640. */
    rc = tr_projectile_new(sim, x, y, vx, vy, 462, 30, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_079 NewProjectile slot %d NPC.cs 27717",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    proj->banner_id_to_respond_to = 0;
    return TR_TICK_OK;
}

static int head_deathray(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1247, float num1248,
                         int32_t *num1250)
{
    /* Phantasmal Deathray. NPC.cs 27595-27660 (critters lane). Sounds are
     * presentation. */
    const float pi = k_pi();
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    int rc;

    if (num1247 < 180.0f) {
        npc->local_ai[1] -= 0.05f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        if (num1247 >= 60.0f) {
            int32_t num1260 = num1247 >= 120.0f ? 1 : 0, k;
            for (k = 0; k < 1 + num1260; k++) {
                float sc = k % 2 == 1 ? 1.65f : 0.8f, rx, ry, px, py, nx, ny;
                float a = (float)tr_rng_next_double(&sim->main_rand, 27613u) * (pi * 2.0f);
                int32_t ds = 6000;
                to_rotation_vector2(a, &rx, &ry);
                /* FNA Vector2 / float multiplies by 1 / divider. */
                px = cx + rx * 27.0f * (1.0f / 2.0f);
                py = cy + ry * 59.0f * (1.0f / 2.0f);
                rc = tr_npc_dust_new(sim, px - 1.0f * 8.0f, py - 1.0f * 8.0f, 16, 16, 229,
                                     npc->velocity.x / 2.0f, npc->velocity.y / 2.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                vec2_normalize(cx - px, cy - py, &nx, &ny);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          nx * 3.5f * (10.0f - (float)num1260 * 2.0f) * (1.0f / 10.0f),
                                          ny * 3.5f * (10.0f - (float)num1260 * 2.0f) * (1.0f / 10.0f));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
                if (rc != TR_TICK_OK)
                    return rc;
                tr_world_dust_custom_set_npc(sim, ds, npc->who_am_i);
            }
        }
    } else if (num1247 < num1248 - 15.0f) {
        float num1266, num1267;
        if (num1247 == 180.0f && sim->world.net_mode != 1) {
            const tr_tick_player_t *pl;
            float sx, sy, num1265, rx, ry;
            int32_t slot = -1;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
            if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_079 target NPC.cs 27624");
            pl = &sim->players[npc->target];
            vec2_normalize(entity_center_x(pl->position.x, pl->width) - cx,
                           entity_center_y(pl->position.y, pl->height) - cy, &sx, &sy);
            num1265 = sx < 0.0f ? 1.0f : -1.0f;
            {
                /* RotatedBy((0f - num1265) * ((float)Math.PI * 2f) / 6f). */
                double r = (double)((0.0f - num1265) * (pi * 2.0f) / 6.0f);
                float c = (float)cos(r), s = (float)sin(r);
                rx = 0.0f + (sx * c - sy * s);
                ry = 0.0f + (sx * s + sy * c);
            }
            rc = tr_projectile_new(sim, cx, cy, rx, ry, 455, 75, 0.0f, sim->world.my_player,
                                   num1265 * (pi * 2.0f) / 540.0f, (float)npc->who_am_i, 0.0f,
                                   &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = (vec2_to_rotation(rx, ry) + pi * 3.0f) * num1265;
            npc->net_update = 1;
        }
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 1.0f)
            npc->local_ai[1] = 1.0f;
        num1266 = npc->ai[2] >= 0.0f ? 1.0f : -1.0f;
        num1267 = npc->ai[2];
        if (num1267 < 0.0f)
            num1267 *= -1.0f;
        num1267 += pi * -3.0f;
        num1267 += num1266 * (pi * 2.0f) / 540.0f;
        npc->local_ai[0] = num1267;
        npc->ai[2] = (num1267 + pi * 3.0f) * num1266;
    } else {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f) {
            npc->local_ai[1] = 0.0f;
            if (sim->world.net_mode != 1 && sim->world.get_good_world && sim->world.remix_world)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_079 remix 1021 shots NPC.cs 27650");
        }
        *num1250 = 3;
    }
    return TR_TICK_OK;
}

static int has_buff(const tr_tick_player_t *p, int32_t type)
{
    /* Player.FindBuffIndex != -1. */
    int32_t k;
    for (k = 0; k < (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])); k++)
        if (p->buff_type[k] == type)
            return 1;
    return 0;
}

static int head_leech(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1247)
{
    /* Moon Leech. NPC.cs 27668-27697 (critters lane). Also ai[0] -2. */
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    float x217 = cx + 0.0f, y217 = cy + 216.0f;
    int32_t k;
    int rc;
    if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_079 target NPC.cs 27677");
    if (num1247 == 0.0f && sim->world.net_mode != 1) {
        const tr_tick_player_t *tp = &sim->players[npc->target];
        for (k = 0; k < 255 && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            const tr_tick_player_t *p = &sim->players[k];
            float dx = p->position.x + (float)(p->width / 2) - x217;
            float dy = p->position.y + (float)(p->height / 2) - y217;
            if (p->active && !p->dead && (float)sqrt((double)(dx * dx + dy * dy)) <= 3000.0f) {
                float vx = tp->position.x + (float)(tp->width / 2) - x217;
                float vy = tp->position.y + (float)(tp->height / 2) - y217;
                int32_t slot = -1;
                if (vx != 0.0f || vy != 0.0f)
                    vec2_normalize(vx, vy, &vx, &vy);
                rc = tr_projectile_new(sim, x217, y217, vx, vy, 456, 0, 0.0f,
                                       sim->world.my_player, (float)(npc->who_am_i + 1),
                                       (float)k, 0.0f, &slot);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if ((num1247 == 120.0f || num1247 == 180.0f || num1247 == 240.0f) && sim->world.net_mode != 1) {
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            const tr_tick_projectile_t *pr = &sim->projectiles[k];
            int32_t pi = (int32_t)pr->ai[1];
            if (pr->active && pr->type == 456 && pi >= 0 && pi < TR_TICK_SIM_PLAYER_CAP
                && has_buff(&sim->players[pi], 145)) {
                const tr_tick_player_t *tp = &sim->players[npc->target];
                int32_t slot = -1;
                rc = tr_npc_new(sim, (int32_t)(tp->position.x + (float)(tp->width / 2)),
                                (int32_t)(tp->position.y + (float)(tp->height / 2)), 401, 0, 0.0f,
                                0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].net_update = 1;
                    sim->npcs[slot].ai[0] = (float)(npc->who_am_i + 1);
                    sim->npcs[slot].ai[1] = (float)k;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_079(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t parent_i;
    const tr_tick_npc_t *parent;
    float num1247 = 0.0f;
    float num1248 = 0.0f;
    int32_t num1249 = 0;
    int32_t num1250 = 0;
    float vx211 = 27.0f;
    float vy211 = 59.0f;
    int32_t num1272;
    int32_t num1273;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_079 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_079 has no checkpoint");
    if (!tr_npc_style79_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=79 NPC.cs 27464",
                                (int)npc->type);

    /* NPC.cs 27466-27469. */
    parent_i = tr_f32_to_i32(npc->ai[3]);
    if (parent_i < 0 || parent_i >= TR_TICK_CS_MAX_NPCS
        || parent_i >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_079 parent index %d NPC.cs 27466",
                                (int)parent_i);
    if (parent_i >= sim->npc_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_079 missing core HitEffect NPC.cs 27467");
    parent = &sim->npcs[parent_i];
    if (!parent->active || parent->type != 398) {
        /* HitEffect() is (0, 10.0); the AI runs on (critters lane). */
        int hrc;
        npc->life = 0;
        hrc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 10.0);
        if (hrc != TR_TICK_OK)
            return hrc;
        npc->active = 0;
    }

    /* NPC.cs 27472-27473. */
    if (npc->local_ai[3] == 13.0f && !npc->dont_take_damage) {
        /* NPC.PopAllAttachedProjectilesAndTakeDamageForThem. NPC.cs 12330-12338,
         * Projectile.IsAttachedTo 50654-50660 (critters lane). */
        int32_t i, n = sim->projectile_count;
        if (n > 1000)
            n = 1000;
        if (n > TR_TICK_SIM_PROJECTILE_CAP)
            n = TR_TICK_SIM_PROJECTILE_CAP;
        for (i = 0; i < n; i++) {
            tr_tick_projectile_t *p = &sim->projectiles[i];
            if (p->active && p->owner == sim->world.my_player
                && tr_proj_sets_is_an_npcattached_explosive(p->type) && p->ai_style == 113
                && p->ai[0] == 1.0f && p->ai[1] == (float)npc->who_am_i) {
                rc = tr_projectile_kill(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* NPC.cs 27475-27477. */
    npc->dont_take_damage = (npc->local_ai[3] >= 15.0f) ? 1u : 0u;
    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    set_center(npc,
               entity_center_x(parent->position.x, parent->width),
               entity_center_y(parent->position.y, parent->height) - 400.0f);

    if (npc->ai[0] >= 0.0f) {
        float num1251 = npc->ai[0];
        int32_t num1252;
        int32_t num1253 = 2;
        int32_t num1254 = 0;
        int32_t num1255 = 0;

        /* NPC.cs 27484-27508. */
        npc->ai[1] += 1.0f;
        num1252 = tr_f32_to_i32(parent->ai[2]);
        if (num1252 < 0 || num1252 >= 3)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_079 attack row %d NPC.cs 27486",
                                    (int)num1252);
        for (; num1254 < 5; num1254++) {
            num1248 = (float)k_ml_attacks[num1252][num1253][1][num1254];
            if (!(num1248 + (float)num1255 <= npc->ai[1]))
                break;
            num1255 += tr_f32_to_i32(num1248);
        }
        if (num1254 == 5) {
            num1254 = 0;
            npc->ai[1] = 0.0f;
            num1248 = (float)k_ml_attacks[num1252][num1253][1][num1254];
            num1255 = 0;
        }
        npc->ai[0] = (float)k_ml_attacks[num1252][num1253][0][num1254];
        num1247 = (float)(tr_f32_to_i32(npc->ai[1]) - num1255);
        if (npc->ai[0] != num1251)
            npc->net_update = 1;
    }

    if (npc->ai[0] == -3.0f) {
        /* Empty socket while the core dies. NPC.cs 27511-27524 (critters lane). */
        npc->damage = 0;
        npc->dont_take_damage = 1;
        npc->rotation = math_helper_lerp(npc->rotation, k_pi() / 12.0f, 0.07f);
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 32.0f)
            npc->ai[1] = 0.0f;
        if (npc->ai[1] < 0.0f)
            npc->ai[1] = 0.0f;
        if (npc->local_ai[2] < 14.0f)
            npc->local_ai[2] += 1.0f;
    } else if (npc->ai[0] == -2.0f) {
        /* Eye gone: keep leeching. NPC.cs 27525-27575 (critters lane). */
        if (parent->ai[0] == 2.0f) {
            npc->ai[0] = -3.0f;
            return TR_TICK_OK;
        }
        npc->damage = 80;
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 32.0f)
            npc->ai[1] = 0.0f;
        if (npc->ai[1] < 0.0f)
            npc->ai[1] = 0.0f;
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 555.0f)
            npc->ai[2] = 0.0f;
        if (npc->ai[2] >= 120.0f) {
            num1247 = npc->ai[2] - 120.0f;
            num1248 = 555.0f;
            num1249 = 2;
            rc = head_leech(sim, npc, num1247);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->ai[0] == 0.0f) {
        tr_tick_player_t *pl;
        int32_t ti;
        float v6x;
        float v6y;
        float num1259;

        /* NPC.cs 27577-27592. */
        num1250 = 3;
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        v6x = entity_center_x(pl->position.x, pl->width)
            - entity_center_x(npc->position.x, npc->width) - 0.0f;
        v6y = entity_center_y(pl->position.y, pl->height)
            - entity_center_y(npc->position.y, npc->height) - -22.0f;
        num1259 = vec2_length(v6x, v6y) / 500.0f;
        if (num1259 > 1.0f)
            num1259 = 1.0f;
        num1259 = 1.0f - num1259;
        num1259 *= 2.0f;
        if (num1259 > 1.0f)
            num1259 = 1.0f;
        npc->local_ai[0] = vec2_to_rotation(v6x, v6y);
        npc->local_ai[1] = num1259;
        npc->local_ai[2] = math_helper_lerp(npc->local_ai[2], 1.0f, 0.2f);
    }

    if (npc->ai[0] == 1.0f) {
        rc = head_deathray(sim, npc, num1247, num1248, &num1250);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        num1249 = 2;
        num1250 = 3;
        rc = head_leech(sim, npc, num1247);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 3.0f) {
        tr_tick_player_t *pl;
        int32_t ti;
        float v7x;
        float v7y;

        /* NPC.cs 27699-27718. */
        if ((double)num1247 == 1.0) {
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        v7x = entity_center_x(pl->position.x, pl->width)
            + pl->velocity.x * 20.0f
            - entity_center_x(npc->position.x, npc->width);
        v7y = entity_center_y(pl->position.y, pl->height)
            + pl->velocity.y * 20.0f
            - entity_center_y(npc->position.y, npc->height);
        npc->local_ai[0] = angle_lerp(npc->local_ai[0],
                                      vec2_to_rotation(v7x, v7y), 0.5f);
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 1.0f)
            npc->local_ai[1] = 1.0f;
        /* SoundEngine.PlaySound. NPC.cs 27711-27712. Presentation, no RNG. */
        if ((num1247 == num1248 - 14.0f || num1247 == num1248 - 7.0f
             || num1247 == num1248)
            && sim->world.net_mode != 1) {
            float ang_x;
            float ang_y;
            float el_x;
            float el_y;
            float shot_x;
            float shot_y;
            float vx;
            float vy;

            to_rotation_vector2(npc->local_ai[0], &ang_x, &ang_y);
            vec2_from_elipse(ang_x, ang_y, vx211 * npc->local_ai[1],
                             vy211 * npc->local_ai[1], &el_x, &el_y);
            vec2_normalize(v7x, v7y, &vx, &vy);
            vx *= 8.0f;
            vy *= 8.0f;
            shot_x = entity_center_x(npc->position.x, npc->width) + el_x;
            shot_y = entity_center_y(npc->position.y, npc->height) + el_y;
            rc = fire_eye(sim, npc, shot_x, shot_y, vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* NPC.cs 27721-27745. The localAI[3] clamp writes localAI[2]. */
    num1272 = num1249 * 7;
    if ((float)num1272 > npc->local_ai[2])
        npc->local_ai[2] += 1.0f;
    if ((float)num1272 < npc->local_ai[2])
        npc->local_ai[2] -= 1.0f;
    if (npc->local_ai[2] < 0.0f)
        npc->local_ai[2] = 0.0f;
    if (npc->local_ai[2] > 14.0f)
        npc->local_ai[2] = 14.0f;

    num1273 = num1250 * 5;
    if ((float)num1273 > npc->local_ai[3])
        npc->local_ai[3] += 1.0f;
    if ((float)num1273 < npc->local_ai[3])
        npc->local_ai[3] -= 1.0f;
    if (npc->local_ai[3] < 0.0f)
        npc->local_ai[2] = 0.0f;
    if (npc->local_ai[3] > 15.0f)
        npc->local_ai[2] = 15.0f;

    /* NPC.cs 27747-27814. num1274 is 0, so the debug arms never run. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style79(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. Type 396 has no VanillaFindFrame case. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style79_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-79 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
