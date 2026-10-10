/* Exact port of the inline aiStyle 78 body (Moon Lord Hand).
 * Oracle: NPC.cs 27029-27464. Census ai_styles.json style=78 type 397.
 * InitializeMoonLordAttacks (NPC.cs 994-1105) is a static table rewrite with
 * no RNG; the result is hardcoded. SoundEngine and dust are presentation
 * under dedServ. Projectile spawns, HitEffect on a missing core, enrage
 * (ai[0]==-2), phaser (ai[0]==3), and the death-eye sweep (ai[0]==2 shot
 * sites) stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style78_types[] = {
    397
};

/* MoonLordAttacksArray after InitializeMoonLordAttacks. NPC.cs 1013-1102.
 * Layout [coreAi2][arm][kind][slot]: kind 0 is attack id, kind 1 is duration.
 * Arm 0 is the left hand (ai[2]==0), arm 1 is the right hand (ai[2]==1). */
static const int k_moon_lord_attacks[3][3][2][5] = {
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

int tr_npc_style78_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style78_types) / sizeof(k_style78_types[0]); i++) {
        if (k_style78_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static void set_center(tr_tick_npc_t *npc, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static void vec2_normalize(float *x, float *y)
{
    /* Vector2.Normalize: multiply by 1/Length. FNA Vector2.cs 198-203. */
    float val = 1.0f / vec2_len(*x, *y);
    *x *= val;
    *y *= val;
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static float vec2_lerp(float a, float b, float t)
{
    /* Vector2.Lerp / MathHelper.Lerp component. */
    return a + (b - a) * t;
}

static float fclamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static const tr_tick_npc_t *parent_npc(const tr_tick_sim_t *sim, float ai3)
{
    int32_t i;

    i = tr_f32_to_i32(ai3);
    if (i < 0 || i >= 200 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static int parent_is_core(const tr_tick_npc_t *parent)
{
    return parent && parent->active && parent->type == 398;
}

static int attack_at(int core_ai2, int arm, int kind, int slot)
{
    if (core_ai2 < 0 || core_ai2 > 2)
        core_ai2 = 0;
    if (arm < 0 || arm > 2)
        arm = 0;
    if (kind < 0 || kind > 1)
        kind = 0;
    if (slot < 0 || slot > 4)
        slot = 0;
    return k_moon_lord_attacks[core_ai2][arm][kind][slot];
}

static int fly_to_hover(tr_tick_npc_t *npc, float target_x, float target_y)
{
    float dx;
    float dy;
    float old_vx;
    float old_vy;

    /* NPC.cs 27107-27118 and 27089-27099. */
    dx = target_x - npc_center_x(npc);
    dy = target_y - npc_center_y(npc);
    if (vec2_len(dx, dy) > 20.0f) {
        vec2_normalize(&dx, &dy);
        dx *= 6.0f;
        dy *= 6.0f;
        old_vx = npc->velocity.x;
        old_vy = npc->velocity.y;
        if (!vec2_is_zero(dx, dy))
            simple_fly_movement(npc, dx, dy, 0.3f);
        npc->velocity.x = vec2_lerp(old_vx, npc->velocity.x, 0.5f);
        npc->velocity.y = vec2_lerp(old_vy, npc->velocity.y, 0.5f);
    }
    return TR_TICK_OK;
}

static int pop_attached_projectiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    int32_t my;

    /* NPC.PopAllAttachedProjectilesAndTakeDamageForThem. NPC.cs 12330-12338. */
    my = sim->world.my_player;
    n = sim->projectile_count;
    if (n > 1000)
        n = 1000;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->active)
            continue;
        if (p->owner != my)
            continue;
        /* ProjectileID.Sets.IsAnNPCAttachedExplosive and IsAttachedTo
         * (Projectile.cs 50654-50660; critters lane). */
        if (tr_proj_sets_is_an_npcattached_explosive(p->type) && p->ai_style == 113
            && p->ai[0] == 1.0f && p->ai[1] == (float)npc->who_am_i) {
            int rc = tr_projectile_kill(sim, &sim->projectiles[i]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static void elipse(float ang_x, float ang_y, float sz_x, float sz_y, float *ox, float *oy)
{
    /* Utils.Vector2FromElipse. Utils.cs 561-575. */
    float inv, vx, vy;
    if ((sz_x == 0.0f && sz_y == 0.0f) || (ang_x == 0.0f && ang_y == 0.0f)) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    inv = 1.0f / (float)sqrt((double)(ang_x * ang_x + ang_y * ang_y));
    ang_x *= inv;
    ang_y *= inv;
    inv = 1.0f / (float)sqrt((double)(sz_x * sz_x + sz_y * sz_y));
    vx = 1.0f / (sz_x * inv);
    vy = 1.0f / (sz_y * inv);
    ang_x *= vx;
    ang_y *= vy;
    inv = 1.0f / (float)sqrt((double)(ang_x * ang_x + ang_y * ang_y));
    *ox = ang_x * inv * sz_x / 2.0f;
    *oy = ang_y * inv * sz_y / 2.0f;
}

static int ai_attack_eye(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float num1219, float num1218, int *num1221)
{
    int num1227 = 7;
    int num1228 = 4;
    int span = num1227 * num1228;
    float local0;
    float ang;

    /* NPC.cs 27120-27153. */
    *num1221 = 0;
    if (num1219 >= (float)(span * 2)) {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        return TR_TICK_OK;
    }
    if (num1219 >= (float)span) {
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 0.75f)
            npc->local_ai[1] = 0.75f;
        ang = (float)3.14159265358979323846 * 2.0f
            * (float)fmod((double)num1219, (double)span) / (float)span
            - (float)3.14159265358979323846 / 2.0f;
        local0 = to_rotation((float)cos((double)ang) * 30.0f,
                             (float)sin((double)ang) * 66.0f);
        npc->local_ai[0] = local0;
        if (fmod((double)num1219, (double)num1228) == 0.0) {
            /* Phantasmal Eye. NPC.cs 27134-27142 (critters lane). */
            float ax = (float)cos((double)local0), ay = (float)sin((double)local0);
            float ex, ey, nx, ny, inv, len170, ai1, cx, cy;
            int32_t slot = -1;
            int rc;
            elipse(ax, ay, 30.0f * npc->local_ai[1], 66.0f * npc->local_ai[1], &ex, &ey);
            inv = 1.0f / (float)sqrt((double)(ex * ex + ey * ey));
            nx = ex * inv;
            ny = ey * inv;
            len170 = (float)sqrt((double)(30.0f * 30.0f + 66.0f * 66.0f));
            cx = npc_center_x(npc) + nx * len170 * 0.4f + 1.0f * (0.0f - num1218);
            cy = npc_center_y(npc) + ny * len170 * 0.4f + 3.0f;
            ai1 = (3.1415927f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 27140u)
                   - 3.1415927f) / 30.0f
                + 3.1415927f / 180.0f * num1218;
            rc = tr_projectile_new(sim, cx, cy, nx * 8.0f, ny * 8.0f, 452, 30, 0.0f,
                                   sim->world.my_player, 0.0f, ai1, 0.0f, &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    npc->local_ai[1] += 0.02f;
    if (npc->local_ai[1] > 0.75f)
        npc->local_ai[1] = 0.75f;
    ang = (float)3.14159265358979323846 * 2.0f
        * (float)fmod((double)num1219, (double)span) / (float)span
        - (float)3.14159265358979323846 / 2.0f;
    npc->local_ai[0] = to_rotation((float)cos((double)ang) * 30.0f,
                                   (float)sin((double)ang) * 66.0f);
    return TR_TICK_OK;
}

static float ml_smoothstep(float a, float b, float amount)
{
    /* MathHelper.SmoothStep / Hermite. FNA MathHelper.cs 182-217, 269-278. */
    const float eps = 5.96046448e-08f; /* MachineEpsilonFloat, 2^-24 */
    float t = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    double v1 = (double)a, v2 = (double)b, s = (double)t, r;
    if (fabsf(t - 0.0f) < eps)
        r = v1;
    else if (fabsf(t - 1.0f) < eps)
        r = v2;
    else
        r = ((2.0 * v1 - 2.0 * v2 + 0.0 + 0.0) * (s * s * s))
            + ((3.0 * v2 - 3.0 * v1 - 2.0 * 0.0 - 0.0) * (s * s)) + (0.0 * s) + v1;
    return (float)r;
}

static float ml_wrap(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    const float pi = 3.1415927f, two_pi = (float)(3.14159265358979323846 * 2.0);
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static float ml_angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float num, angle;
    if (target < cur) {
        num = target + 3.1415927f * 2.0f;
        angle = num - cur > cur - target ? cur + (target - cur) * amount
                                         : cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - 3.1415927f * 2.0f;
        angle = target - cur > cur - num ? cur + (num - cur) * amount
                                         : cur + (target - cur) * amount;
    }
    return ml_wrap(angle);
}

static int hand_sphere_volley(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const tr_tick_npc_t *parent,
                              float num1219, float num1218, int *num1221)
{
    /* Phantasmal Spheres. NPC.cs 27154-27237 (critters lane). */
    float cx = npc_center_x(npc), cy = npc_center_y(npc);
    float v179x = 220.0f * num1218 + npc_center_x(parent) + num1218 * 100.0f;
    float v179y = -60.0f + npc_center_y(parent) + -50.0f;
    float v180x = 400.0f * num1218, v180y = -60.0f;
    float dx, dy, len, m;
    int rc;

    npc->local_ai[1] -= 0.05f;
    if (npc->local_ai[1] < 0.0f)
        npc->local_ai[1] = 0.0f;
    if (num1219 < 30.0f || num1219 >= 300.0f) {
        if (num1219 >= 300.0f)
            *num1221 = 3;
        dx = v179x - cx;
        dy = v179y - cy;
        if (dx != 0.0f || dy != 0.0f) {
            len = (float)sqrt((double)(dx * dx + dy * dy));
            m = len < 8.0f ? len : 8.0f;
            vec2_normalize(&dx, &dy);
            npc->velocity.x = ml_smoothstep(npc->velocity.x, dx * m, 0.2f);
            npc->velocity.y = ml_smoothstep(npc->velocity.y, dy * m, 0.2f);
        }
    } else if (num1219 < 210.0f) {
        int32_t num1231 = (int32_t)num1219 - 30;
        float t;
        *num1221 = 1;
        if (num1231 % 30 == 0 && sim->world.net_mode != 1) {
            int32_t num1232 = num1231 / 30, slot = -1;
            float vx = 5.0f * num1218, vy = -8.0f;
            vx += ((float)num1232 - 3.5f) * num1218 * 3.0f;
            vy += ((float)num1232 - 4.5f) * 1.0f;
            vx *= 1.2f;
            vy *= 1.2f;
            rc = tr_projectile_new(sim, cx, cy, vx, vy, 454, 40, 1.0f, sim->world.my_player, 0.0f,
                                   (float)npc->who_am_i, 0.0f, &slot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        t = (num1219 - 30.0f) / 180.0f;
        dx = ml_smoothstep(v179x, v179x + v180x, t) - cx;
        dy = ml_smoothstep(v179y, v179y + v180y, t) - cy;
        if (dx != 0.0f || dy != 0.0f) {
            len = (float)sqrt((double)(dx * dx + dy * dy));
            m = len < 20.0f ? len : 20.0f;
            vec2_normalize(&dx, &dy);
            npc->velocity.x = npc->velocity.x + (dx * m - npc->velocity.x) * 0.5f;
            npc->velocity.y = npc->velocity.y + (dy * m - npc->velocity.y) * 0.5f;
        }
    } else if (num1219 < 292.0f) {
        *num1221 = num1219 < 282.0f ? 0 : (num1219 < 287.0f ? 1 : 2);
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
    } else {
        float t;
        *num1221 = 3;
        if (num1219 == 292.0f && sim->world.net_mode != 1) {
            /* Player.FindClosest. Player.cs 3342-3363. */
            int32_t best = 0, i, k;
            float bd = -1.0f, sx, sy, inv;
            for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++)
                if (sim->players[i].active) {
                    best = i;
                    break;
                }
            for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
                const tr_tick_player_t *p = &sim->players[i];
                float d;
                if (!p->active || p->dead)
                    continue;
                d = fabsf(p->position.x + (float)(p->width / 2)
                          - (npc->position.x + (float)(npc->width / 2)))
                    + fabsf(p->position.y + (float)(p->height / 2)
                            - (npc->position.y + (float)(npc->height / 2)));
                if (bd == -1.0f || d < bd) {
                    bd = d;
                    best = i;
                }
            }
            sx = sim->players[best].position.x + (float)(sim->players[best].width / 2)
                - (cx + 0.0f * -350.0f);
            sy = sim->players[best].position.y + (float)(sim->players[best].height / 2)
                - (cy + 1.0f * -350.0f);
            inv = 1.0f / (float)sqrt((double)(sx * sx + sy * sy));
            sx *= inv;
            sy *= inv;
            if (sx != sx || sy != sy) {
                sx = 0.0f;
                sy = 1.0f;
            }
            sx *= 12.0f;
            sy *= 12.0f;
            for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
                tr_tick_projectile_t *pr = &sim->projectiles[k];
                if (pr->active && pr->type == 454 && pr->ai[1] == (float)npc->who_am_i
                    && pr->ai[0] != -1.0f) {
                    pr->ai[0] = -1.0f;
                    pr->velocity.x = sx;
                    pr->velocity.y = sy;
                    pr->net_update = 1;
                }
            }
        }
        t = 1.0f - (num1219 - 270.0f) / 30.0f;
        dx = ml_smoothstep(v179x, v179x + v180x, t) - cx;
        dy = ml_smoothstep(v179y, v179y + v180y, t) - cy;
        if (dx != 0.0f || dy != 0.0f) {
            len = (float)sqrt((double)(dx * dx + dy * dy));
            m = len < 14.0f ? len : 14.0f;
            vec2_normalize(&dx, &dy);
            npc->velocity.x = npc->velocity.x + (dx * m - npc->velocity.x) * 0.1f;
            npc->velocity.y = npc->velocity.y + (dy * m - npc->velocity.y) * 0.1f;
        }
    }
    return TR_TICK_OK;
}

static int hand_bolts(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1219, float num1220)
{
    /* Phantasmal Bolts from the palm eye. NPC.cs 27239-27258 (critters lane). */
    const tr_tick_player_t *pl;
    float v4x, v4y;
    int rc;
    if (num1219 == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }
    if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_078 target NPC.cs 27245");
    pl = &sim->players[npc->target];
    v4x = pl->position.x + (float)(pl->width / 2) + pl->velocity.x * 20.0f - npc_center_x(npc);
    v4y = pl->position.y + (float)(pl->height / 2) + pl->velocity.y * 20.0f - npc_center_y(npc);
    npc->local_ai[0] = ml_angle_lerp(npc->local_ai[0], to_rotation(v4x, v4y), 0.5f);
    npc->local_ai[1] += 0.05f;
    if (npc->local_ai[1] > 1.0f)
        npc->local_ai[1] = 1.0f;
    if ((num1219 == num1220 - 14.0f || num1219 == num1220 - 7.0f || num1219 == num1220)
        && sim->world.net_mode != 1) {
        float ex, ey, nx = v4x, ny = v4y;
        int32_t slot = -1;
        elipse((float)cos((double)npc->local_ai[0]), (float)sin((double)npc->local_ai[0]),
               30.0f * npc->local_ai[1], 66.0f * npc->local_ai[1], &ex, &ey);
        vec2_normalize(&nx, &ny);
        rc = tr_projectile_new(sim, npc_center_x(npc) + ex, npc_center_y(npc) + ey, nx * 8.0f,
                               ny * 8.0f, 462, 30, 0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                               &slot);
        if (rc == TR_TICK_OK)
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_078(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_tick_npc_t *parent;
    int flag79;
    float num1218;
    float num1219 = 0.0f;
    int num1221 = 0;
    int rc;
    int flag80 = 1;
    float pcx;
    float pcy;
    int num1236;
    float num1220 = 0.0f;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_078 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_078 has no checkpoint");
    if (!tr_npc_style78_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=78 NPC.cs 27029",
                                (int)npc->type);

    /* InitializeMoonLordAttacks. NPC.cs 27030 / 994-1105. No RNG. */

    parent = parent_npc(sim, npc->ai[3]);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_078 core index %d out of range NPC.cs 27031",
                                (int)tr_f32_to_i32(npc->ai[3]));
    if (!parent_is_core(parent)) {
        /* NPC.cs 27031-27035 (critters lane). HitEffect() is (0, 10.0); the
         * AI then runs on against the dead core. */
        npc->life = 0;
        rc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 10.0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }

    flag79 = (npc->ai[2] == 0.0f) ? 1 : 0;
    /* -flag79.ToDirectionInt. NPC.cs 27038. */
    num1218 = flag79 ? -1.0f : 1.0f;
    npc->sprite_direction = tr_f32_to_i32(num1218);

    if (npc->frame_counter == 19.0 && !npc->dont_take_damage) {
        rc = pop_attached_projectiles(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    npc->dont_take_damage = (npc->frame_counter >= 21.0) ? 1 : 0;

    if (npc->ai[0] != -2.0f) {
        float num1222 = npc->ai[0];
        int num1223;
        int num1224;
        int num1225 = 0;
        int num1226 = 0;

        /* NPC.cs 27049-27074. */
        npc->ai[1] += 1.0f;
        num1223 = tr_f32_to_i32(parent->ai[2]);
        num1224 = flag79 ? 0 : 1;
        for (; num1225 < 5; num1225++) {
            num1220 = (float)attack_at(num1223, num1224, 1, num1225);
            if (!(num1220 + (float)num1226 <= npc->ai[1]))
                break;
            num1226 += tr_f32_to_i32(num1220);
        }
        if (num1225 == 5) {
            num1225 = 0;
            npc->ai[1] = 0.0f;
            num1220 = (float)attack_at(num1223, num1224, 1, num1225);
            num1226 = 0;
        }
        npc->ai[0] = (float)attack_at(num1223, num1224, 0, num1225);
        num1219 = (float)(tr_f32_to_i32(npc->ai[1]) - num1226);
        if (npc->ai[0] != num1222)
            npc->net_update = 1;
    }

    if (npc->ai[0] == -2.0f) {
        /* Eye gone: hover by the core. NPC.cs 27077-27099 (critters lane). */
        npc->damage = 80;
        num1221 = 0;
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 32.0f)
            npc->ai[1] = 0.0f;
        if (npc->ai[1] < 0.0f)
            npc->ai[1] = 0.0f;
        rc = fly_to_hover(npc, npc_center_x(parent) + 350.0f * num1218,
                          npc_center_y(parent) - 100.0f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 0.0f) {
        /* NPC.cs 27101-27118. */
        num1221 = 3;
        npc->local_ai[1] -= 0.05f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        pcx = npc_center_x(parent);
        pcy = npc_center_y(parent);
        rc = fly_to_hover(npc, pcx + 350.0f * num1218, pcy - 100.0f);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 1.0f) {
        rc = ai_attack_eye(sim, npc, num1219, num1218, &num1221);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 2.0f) {
        rc = hand_sphere_volley(sim, npc, parent, num1219, num1218, &num1221);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[0] == 3.0f) {
        rc = hand_bolts(sim, npc, num1219, num1220);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Moon Lord hand ai[0]=%g NPC.cs 27077",
                                (double)npc->ai[0]);
    }

    if (flag80) {
        float vector193x;
        float vector193y;
        float minx;
        float miny;
        float maxx;
        float maxy;
        float tmp;
        float wantx;
        float wanty;
        float clx;
        float cly;

        /* NPC.cs 27261-27275. */
        pcx = npc_center_x(parent);
        pcy = npc_center_y(parent);
        vector193x = 220.0f * num1218 + pcx;
        vector193y = -60.0f + pcy;
        minx = vector193x + num1218 * 110.0f;
        miny = vector193y - 150.0f;
        maxx = minx + num1218 * 370.0f;
        maxy = miny + 150.0f;
        if (minx > maxx) {
            tmp = minx;
            minx = maxx;
            maxx = tmp;
        }
        if (miny > maxy) {
            tmp = miny;
            miny = maxy;
            maxy = tmp;
        }
        wantx = npc_center_x(npc) + npc->velocity.x;
        wanty = npc_center_y(npc) + npc->velocity.y;
        clx = fclamp(wantx, minx, maxx);
        cly = fclamp(wanty, miny, maxy);
        if (clx != wantx || cly != wanty)
            set_center(npc, clx - npc->velocity.x, cly - npc->velocity.y);
    }

    num1236 = num1221 * 7;
    if ((double)num1236 > npc->frame_counter)
        npc->frame_counter += 1.0;
    if ((double)num1236 < npc->frame_counter)
        npc->frame_counter -= 1.0;
    if (npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    if (npc->frame_counter > 21.0)
        npc->frame_counter = 21.0;

    /* num1237 is always 0. NPC.cs 27290-27292. switch is a no-op. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style78(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num48;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 397. NPC.cs 54689-54693. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style78_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-78 type NPC.cs 54689");
    }
    num48 = tr_f64_to_i32(npc->frame_counter) / 7;
    npc->frame.y = num * num48;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
