/* Exact port of the inline aiStyle 81 body (True Eye of Cthulhu).
 * Oracle: NPC.cs 27892-28260. Census ai_styles.json style=81 type 400.
 * Fixtures reach hover (ai[0]==0) and the first tick of attack 1 (ai[0]==1,
 * num1281==0). Parent-missing HitEffect, later attacks, enrage, and
 * phantasmal projectile spawns stay fail-closed until a fixture reaches
 * them. SoundEngine.PlaySound is presentation under dedServ; the Next(420)
 * draw still runs, and Next(100, 101) runs when that draw is 0. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style81_types[] = {
    400
};

/* NPC.InitializeMoonLordAttacks2. NPC.cs 1107-1142. */
static const int32_t k_moonlord_attacks2[2][10] = {
    { 0, 1, 0, 2, 0, 3, 0, 4, 0, 2 },
    { 90, 90, 90, 135, 90, 200, 90, 375, 90, 135 }
};

int tr_npc_style81_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style81_types) / sizeof(k_style81_types[0]); i++) {
        if (k_style81_types[i] == type)
            return 1;
    }
    return 0;
}

static const float k_pi = (float)3.14159265358979323846;

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-78. width / 2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length: (float)Sqrt((X * X) + (Y * Y)). */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize: num = 1f / Length(); X *= num; Y *= num. */
    float inv = 1.0f / vec2_len(x, y);
    *out_x = x * inv;
    *out_y = y * inv;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float mathhelper_lerp(float value1, float value2, float amount)
{
    /* MathHelper.Lerp. FNA MathHelper.cs. */
    return value1 + (value2 - value1) * amount;
}

static float mathhelper_wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float pi = (float)3.14159265358979323846;
    float two_pi = (float)(3.14159265358979323846 * 2.0);
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159.
     * The 2-pi offset is (float)Math.PI * 2f, not TwoPi. */
    float angle;
    float pi2 = k_pi * 2.0f;
    float num;
    if (target < cur) {
        num = target + pi2;
        if (num - cur > cur - target)
            angle = mathhelper_lerp(cur, target, amount);
        else
            angle = mathhelper_lerp(cur, num, amount);
    } else {
        if (!(target > cur))
            return cur;
        num = target - pi2;
        if (target - cur > cur - num)
            angle = mathhelper_lerp(cur, num, amount);
        else
            angle = mathhelper_lerp(cur, target, amount);
    }
    return mathhelper_wrap_angle(angle);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int parent_is_moon_lord_core(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t parent_i;
    const tr_tick_npc_t *parent;

    /* Main.npc[(int)ai[3]]. NPC.cs 27898. */
    parent_i = tr_f32_to_i32(npc->ai[3]);
    if (parent_i < 0 || parent_i >= 200 || parent_i >= TR_TICK_SIM_NPC_CAP)
        return 0;
    parent = &sim->npcs[parent_i];
    return parent->active && parent->type == 398;
}

static int hover_separate(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t n;
    float cx;
    float cy;
    float num1289 = 0.25f;

    /* NPC.cs 27979-27991. Always walks 200 slots. */
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *other;
        float ox;
        float oy;
        if (i == npc->who_am_i)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != 400)
            continue;
        ox = entity_center_x(other->position.x, other->width);
        oy = entity_center_y(other->position.y, other->height);
        if (vec2_dist(cx, cy, ox, oy) < 150.0f) {
            if (npc->position.x < other->position.x)
                npc->velocity.x -= num1289;
            else
                npc->velocity.x += num1289;
            if (npc->position.y < other->position.y)
                npc->velocity.y -= num1289;
            else
                npc->velocity.y += num1289;
        }
    }
    return TR_TICK_OK;
}

static int style81_hover(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;
    float v10x;
    float v10y;
    float vx;
    float vy;
    float num1287 = 24.0f;
    int32_t num1288 = 30;
    int rc;

    /* NPC.cs 27960-27991. */
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_081 missing target NPC.cs 27961");
    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    v10x = pl_cx + pl->velocity.x * 20.0f - npc_cx;
    v10y = pl_cy + pl->velocity.y * 20.0f - npc_cy;
    npc->local_ai[0] = angle_lerp(npc->local_ai[0],
                                  vec2_to_rotation(v10x, v10y), 0.5f);
    npc->local_ai[1] += 0.05f;
    if (npc->local_ai[1] > 0.7f)
        npc->local_ai[1] = 0.7f;
    npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 1.0f, 0.2f);
    vx = pl_cx - npc_cx;
    vy = pl_cy - npc_cy;
    vy -= 200.0f;
    vec2_normalize(vx, vy, &vx, &vy);
    vx *= num1287;
    vy *= num1287;
    /* Velocity writes match the oracle's float order. NPC.cs 27977-27978. */
    npc->velocity.x = (npc->velocity.x * (float)(num1288 - 1) + vx)
        / (float)num1288;
    npc->velocity.y = (npc->velocity.y * (float)(num1288 - 1) + vy)
        / (float)num1288;
    return hover_separate(sim, npc);
}

static void elipse30(float ang, float scale, float *ox, float *oy);

static int style81_attack1(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           float num1281, float num1282)
{
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;
    float v11x;
    float v11y;
    float len;
    int rc;

    /* NPC.cs 27993-28021. */
    if (num1281 == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }
    npc->velocity.x *= 0.95f;
    npc->velocity.y *= 0.95f;
    len = vec2_len(npc->velocity.x, npc->velocity.y);
    if (len < 1.0f) {
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
    }
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_081 missing target NPC.cs 28003");
    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    v11x = pl_cx + pl->velocity.x * 20.0f - npc_cx;
    v11y = pl_cy + pl->velocity.y * 20.0f - npc_cy;
    npc->local_ai[0] = angle_lerp(npc->local_ai[0],
                                  vec2_to_rotation(v11x, v11y), 0.5f);
    npc->local_ai[1] += 0.05f;
    if (npc->local_ai[1] > 1.0f)
        npc->local_ai[1] = 1.0f;
    if (num1281 < 20.0f)
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 1.1f, 0.2f);
    else
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 0.4f, 0.2f);
    /* SoundEngine.PlaySound. NPC.cs 28014-28015. Presentation under dedServ. */
    if ((num1281 == num1282 - 14.0f || num1281 == num1282 - 7.0f
         || num1281 == num1282)
        && sim->world.net_mode != 1) {
        /* Phantasmal Bolt. NPC.cs 28017-28021 (critters lane). */
        float ex, ey, nx, ny;
        int32_t slot = -1;
        elipse30(npc->local_ai[0], npc->local_ai[1], &ex, &ey);
        vec2_normalize(v11x, v11y, &nx, &ny);
        rc = tr_projectile_new(sim, npc_cx + ex, npc_cy + ey, nx * 8.0f, ny * 8.0f, 462, 35, 0.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc == TR_TICK_OK)
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1176. */
    float d;
    cur = mathhelper_wrap_angle(cur);
    target = mathhelper_wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    d = target - cur;
    if (d < 0.0f - max_change)
        d = 0.0f - max_change;
    if (d > max_change)
        d = max_change;
    cur += d;
    return mathhelper_wrap_angle(cur);
}

static void elipse30(float ang, float scale, float *ox, float *oy)
{
    /* Utils.Vector2FromElipse(ang.ToRotationVector2(), (30, 30) * scale).
     * Utils.cs 561-575. */
    float ax = (float)cos((double)ang), ay = (float)sin((double)ang), sx = 30.0f * scale,
          sy = 30.0f * scale, vx, vy;
    if ((sx == 0.0f && sy == 0.0f) || (ax == 0.0f && ay == 0.0f)) {
        *ox = 0.0f;
        *oy = 0.0f;
        return;
    }
    vec2_normalize(ax, ay, &ax, &ay);
    vec2_normalize(sx, sy, &vx, &vy);
    vx = 1.0f / vx;
    vy = 1.0f / vy;
    ax *= vx;
    ay *= vy;
    vec2_normalize(ax, ay, &ax, &ay);
    *ox = ax * sx / 2.0f;
    *oy = ay * sy / 2.0f;
}

static int new_proj81(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, float vx, float vy,
                      int32_t type, int32_t dmg, float ai0, float ai1)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, dmg, 0.0f, sim->world.my_player, ai0, ai1,
                               0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

static int style81_spheres(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1281)
{
    /* Phantasmal Spheres in a ring. NPC.cs 28023-28128 (critters lane). */
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    int32_t k;
    int rc;
    if (num1281 < 15.0f) {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 0.4f, 0.2f);
        npc->velocity.x *= 0.8f;
        npc->velocity.y *= 0.8f;
        if (vec2_len(npc->velocity.x, npc->velocity.y) < 1.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        }
    } else if (num1281 < 75.0f) {
        static const int32_t a[6] = { 0, 2, 5, 3, 1, 4 }, b[6] = { 2, 5, 3, 1, 4, 0 };
        float num1291 = (num1281 - 15.0f) / 10.0f, t, r8, r9, v8x, v8y, v9x, v9y, x234, y234;
        int32_t sel = (int32_t)num1291, n92 = 0, n93 = 0;
        if (sel >= 0 && sel < 6) {
            n92 = a[sel];
            n93 = b[sel];
        }
        r8 = (float)n92 * (k_pi * 2.0f) / 6.0f;
        r9 = (float)n93 * (k_pi * 2.0f) / 6.0f;
        /* (UnitY * -30).RotatedBy(r). UnitY * -30 is (-0, -30). */
        v8x = 0.0f + (-0.0f * (float)cos((double)r8) - -30.0f * (float)sin((double)r8));
        v8y = 0.0f + (-0.0f * (float)sin((double)r8) + -30.0f * (float)cos((double)r8));
        v9x = 0.0f + (-0.0f * (float)cos((double)r9) - -30.0f * (float)sin((double)r9));
        v9y = 0.0f + (-0.0f * (float)sin((double)r9) + -30.0f * (float)cos((double)r9));
        t = num1291 - (float)(int32_t)num1291;
        x234 = v8x + (v9x - v8x) * t;
        y234 = v8y + (v9y - v8y) * t;
        npc->local_ai[0] = vec2_to_rotation(x234, y234);
        npc->local_ai[1] = mathhelper_lerp(npc->local_ai[1], vec2_len(x234, y234) / 30.0f, 0.5f);
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            float vx, vy;
            rc = tr_npc_dust_new(sim, cx + x234 - 1.0f * 4.0f, cy + y234 - 1.0f * 4.0f, 0, 0, 229,
                                 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            /* FNA Vector2 / float multiplies by 1 / divider. */
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx + x234 * (1.0f / 15.0f),
                                          vy + y234 * (1.0f / 15.0f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (fmodf(num1281 - 15.0f, 10.0f) == 0.0f && sim->world.net_mode != 1) {
            float nx, ny;
            vec2_normalize(x234, y234, &nx, &ny);
            if (nx != nx || ny != ny) {
                nx = 0.0f * -1.0f;
                ny = 1.0f * -1.0f;
            }
            rc = new_proj81(sim, npc, cx + x234, cy + y234, nx * 4.0f, ny * 4.0f, 454, 40, 30.0f,
                            (float)npc->who_am_i);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (num1281 < 105.0f) {
        const tr_tick_player_t *pl;
        npc->local_ai[0] = angle_lerp(npc->local_ai[0], npc->ai[2] - k_pi / 2.0f, 0.2f);
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 0.75f, 0.2f);
        if (num1281 == 75.0f) {
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
            npc->velocity.x = 0.0f * -7.0f;
            npc->velocity.y = 1.0f * -7.0f;
            for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
                tr_tick_projectile_t *pr = &sim->projectiles[k];
                if (pr->active && pr->type == 454 && pr->ai[1] == (float)npc->who_am_i
                    && pr->ai[0] != -1.0f) {
                    pr->velocity.x += npc->velocity.x;
                    pr->velocity.y += npc->velocity.y;
                    pr->net_update = 1;
                }
            }
        }
        npc->velocity.y *= 0.96f;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_081 target NPC.cs 28097");
        npc->ai[2] = vec2_to_rotation(entity_center_x(pl->position.x, pl->width) - cx,
                                      entity_center_y(pl->position.y, pl->height) - cy)
            + k_pi / 2.0f;
        npc->rotation = angle_towards(npc->rotation, npc->ai[2], k_pi / 30.0f);
    } else if (num1281 < 120.0f) {
        float vx, vy;
        if (num1281 == 105.0f)
            npc->net_update = 1;
        vx = (float)cos((double)(npc->ai[2] - k_pi / 2.0f)) * 12.0f;
        vy = (float)sin((double)(npc->ai[2] - k_pi / 2.0f)) * 12.0f;
        npc->velocity.x = vx * 2.0f;
        npc->velocity.y = vy * 2.0f;
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *pr = &sim->projectiles[k];
            if (pr->active && pr->type == 454 && pr->ai[1] == (float)npc->who_am_i
                && pr->ai[0] != -1.0f) {
                pr->ai[0] = -1.0f;
                pr->velocity.x = vx;
                pr->velocity.y = vy;
                pr->net_update = 1;
            }
        }
    } else {
        npc->velocity.x *= 0.92f;
        npc->velocity.y *= 0.92f;
        npc->rotation = angle_lerp(npc->rotation, 0.0f, 0.2f);
    }
    return TR_TICK_OK;
}

static int style81_circle(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1281)
{
    /* Circling Phantasmal Eyes. NPC.cs 28130-28183 (critters lane). */
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    int rc;
    if (num1281 < 15.0f) {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 0.4f, 0.2f);
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
        if (vec2_len(npc->velocity.x, npc->velocity.y) < 1.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        }
    } else if (num1281 < 45.0f) {
        npc->local_ai[0] = 0.0f;
        npc->local_ai[1] = (float)sin((double)((num1281 - 15.0f) * (k_pi * 2.0f) / 15.0f)) * 0.5f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[0] = k_pi;
    } else if (num1281 < 185.0f) {
        float vx, vy, nx, ny, num1299;
        if (num1281 == 45.0f) {
            npc->ai[2] = (float)(tr_rng_next_max(&sim->main_rand, 2, 28150u) == 0 ? 1 : -1)
                * (k_pi * 2.0f) / 40.0f;
            npc->net_update = 1;
        }
        if (fmodf(num1281 - 15.0f - 30.0f, 40.0f) == 0.0f)
            npc->ai[2] *= 0.95f;
        npc->local_ai[0] += npc->ai[2];
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 1.0f)
            npc->local_ai[1] = 1.0f;
        vx = (float)cos((double)npc->local_ai[0]) * 30.0f * npc->local_ai[1];
        vy = (float)sin((double)npc->local_ai[0]) * 30.0f * npc->local_ai[1];
        num1299 = mathhelper_lerp(8.0f, 20.0f, (num1281 - 15.0f - 30.0f) / 140.0f);
        vec2_normalize(vx, vy, &nx, &ny);
        npc->velocity.x = nx * num1299;
        npc->velocity.y = ny * num1299;
        npc->rotation = angle_lerp(npc->rotation,
                                   vec2_to_rotation(npc->velocity.x, npc->velocity.y) + k_pi / 2.0f,
                                   0.2f);
        if (fmodf(num1281 - 15.0f - 30.0f, 10.0f) == 0.0f && sim->world.net_mode != 1) {
            float len = vec2_len(30.0f, 30.0f);
            float ai3 = (k_pi * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 28171u) - k_pi)
                    / 30.0f
                + k_pi / 180.0f * npc->ai[2];
            rc = new_proj81(sim, npc, cx + nx * len * 0.4f, cy + ny * len * 0.4f, nx * 8.0f,
                            ny * 8.0f, 452, 35, 0.0f, ai3);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        npc->velocity.x *= 0.88f;
        npc->velocity.y *= 0.88f;
        npc->rotation = angle_lerp(npc->rotation, 0.0f, 0.2f);
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 1.0f, 0.2f);
    }
    return TR_TICK_OK;
}

static int style81_deathray(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num1281, float num1282)
{
    /* Phantasmal Deathray. NPC.cs 28185-28258 (critters lane). */
    float cx = entity_center_x(npc->position.x, npc->width);
    float cy = entity_center_y(npc->position.y, npc->height);
    int rc;
    if (num1281 == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }
    if (num1281 < 180.0f) {
        npc->local_ai[2] = mathhelper_lerp(npc->local_ai[2], 1.0f, 0.2f);
        npc->local_ai[1] -= 0.05f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        if (vec2_len(npc->velocity.x, npc->velocity.y) < 1.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        }
        if (num1281 >= 60.0f) {
            int32_t num1300 = num1281 >= 120.0f ? 1 : 0, k;
            for (k = 0; k < 1 + num1300; k++) {
                float sc = k % 2 == 1 ? 1.65f : 0.8f;
                float a = (float)tr_rng_next_double(&sim->main_rand, 28212u) * (k_pi * 2.0f);
                float px = cx + (float)cos((double)a) * 30.0f * (1.0f / 2.0f);
                float py = cy + (float)sin((double)a) * 30.0f * (1.0f / 2.0f), nx, ny;
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, px - 1.0f * 8.0f, py - 1.0f * 8.0f, 16, 16, 229,
                                     npc->velocity.x / 2.0f, npc->velocity.y / 2.0f, 0, 0, 0, 0, 0,
                                     1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                vec2_normalize(cx - px, cy - py, &nx, &ny);
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                          nx * 3.5f * (10.0f - (float)num1300 * 2.0f) * (1.0f / 10.0f),
                                          ny * 3.5f * (10.0f - (float)num1300 * 2.0f) * (1.0f / 10.0f));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
                if (rc != TR_TICK_OK)
                    return rc;
                tr_world_dust_custom_set_npc(sim, ds, npc->who_am_i);
            }
        }
    } else if (num1281 < num1282 - 15.0f) {
        float num1306, num1307;
        if (num1281 == 180.0f && sim->world.net_mode != 1) {
            const tr_tick_player_t *pl;
            float sx, sy, s5, rx, ry;
            double r;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_081 target NPC.cs 28226");
            vec2_normalize(entity_center_x(pl->position.x, pl->width) - cx,
                           entity_center_y(pl->position.y, pl->height) - cy, &sx, &sy);
            s5 = sx < 0.0f ? 1.0f : -1.0f;
            r = (double)((0.0f - s5) * (k_pi * 2.0f) / 6.0f);
            rx = 0.0f + (sx * (float)cos(r) - sy * (float)sin(r));
            ry = 0.0f + (sx * (float)sin(r) + sy * (float)cos(r));
            rc = new_proj81(sim, npc, cx, cy, rx, ry, 455, 50, s5 * (k_pi * 2.0f) / 540.0f,
                            (float)npc->who_am_i);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = (vec2_to_rotation(rx, ry) + k_pi * 3.0f) * s5;
            npc->net_update = 1;
        }
        npc->local_ai[1] += 0.05f;
        if (npc->local_ai[1] > 1.0f)
            npc->local_ai[1] = 1.0f;
        num1306 = npc->ai[2] >= 0.0f ? 1.0f : -1.0f;
        num1307 = npc->ai[2];
        if (num1307 < 0.0f)
            num1307 *= -1.0f;
        num1307 += k_pi * -3.0f;
        num1307 += num1306 * (k_pi * 2.0f) / 540.0f;
        npc->local_ai[0] = num1307;
        npc->ai[2] = (num1307 + k_pi * 3.0f) * num1306;
    } else {
        npc->local_ai[1] -= 0.07f;
        if (npc->local_ai[1] < 0.0f)
            npc->local_ai[1] = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_081(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1281;
    float num1282 = 0.0f;
    float num1283;
    int32_t num1284;
    int32_t num1285;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_081 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_081 has no checkpoint");
    if (!tr_npc_style81_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=81 NPC.cs 27893",
                                (int)npc->type);

    /* NPC.cs 27894-27895. PlaySound is presentation; the style draw still runs. */
    if (tr_rng_next_max(&sim->main_rand, 420, 27894u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 100, 101, 27895u);

    if (!parent_is_moon_lord_core(sim, npc)) {
        /* NPC.cs 27898-27902: no HitEffect arm for 400; the AI goes on. */
        int rc;
        npc->life = 0;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }

    /* NPC.cs 27904-27928. */
    num1283 = npc->ai[0];
    npc->ai[1] += 1.0f;
    num1284 = 0;
    num1285 = 0;
    for (; num1284 < 10; num1284++) {
        num1282 = (float)k_moonlord_attacks2[1][num1284];
        if (!(num1282 + (float)num1285 <= npc->ai[1]))
            break;
        num1285 += tr_f32_to_i32(num1282);
    }
    if (num1284 == 10) {
        num1284 = 0;
        npc->ai[1] = 0.0f;
        num1282 = (float)k_moonlord_attacks2[1][num1284];
        num1285 = 0;
    }
    npc->ai[0] = (float)k_moonlord_attacks2[0][num1284];
    num1281 = (float)(tr_f32_to_i32(npc->ai[1]) - num1285);
    if (npc->ai[0] != num1283)
        npc->net_update = 1;

    if (npc->ai[0] == -1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_081 ai[0]==-1 NPC.cs 27930");
    if (npc->ai[0] == 0.0f)
        return style81_hover(sim, npc);
    if (npc->ai[0] == 1.0f)
        return style81_attack1(sim, npc, num1281, num1282);
    if (npc->ai[0] == 2.0f)
        return style81_spheres(sim, npc, num1281);
    if (npc->ai[0] == 3.0f)
        return style81_circle(sim, npc, num1281);
    if (npc->ai[0] != 4.0f)
        return TR_TICK_OK;
    return style81_deathray(sim, npc, num1281, num1282);
}

int tr_npc_find_frame_style81(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num49;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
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
    if (!tr_npc_style81_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-81 type NPC.cs 54694");
    }
    /* VanillaFindFrame type 400. NPC.cs 54694-54705. */
    npc->frame_counter += 1.0;
    if (npc->ai[0] == 0.0f || npc->ai[0] == 3.0f)
        npc->frame_counter += 1.0;
    if (npc->frame_counter >= 16.0)
        npc->frame_counter = 0.0;
    num49 = tr_f64_to_i32(npc->frame_counter) % 16;
    num49 /= 4;
    npc->frame.y = num * num49;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
