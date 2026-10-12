/* Exact port of NPC.AI_120_HallowBoss.
 * Oracle: NPC.cs 32028-32030 / 34066-34929. Census ai_styles.json style=120.
 * Types: 636 Empress of Light. Unknown types fail closed.
 * Classic mode, night (critters lane): spawn-in, hover, every phase-1 and
 * phase-2 attack, the phase switch (10) and despawn (13). expertMode
 * (case 11 and the expert variants) ported; the daytime enrage and
 * remixWorld fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/light.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <string.h>

static const int32_t k_style120_types[] = {
    636
};

int tr_npc_style120_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style120_types) / sizeof(k_style120_types[0]); i++) {
        if (k_style120_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int32_t attack_damage_for_projectiles(const tr_tick_sim_t *sim,
                                             float normal_damage,
                                             float expert_damage)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1196.
     * GameModeInfo is unbound; journey keeps amount 0. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal_damage + (expert_damage - normal_damage) * amount;
    return tr_f32_to_i32(v);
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

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. Vector2.cs 387-390. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-717. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static void vec2_safe_normalize(float x, float y, float def_x, float def_y,
                                float *out_x, float *out_y)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *out_x = def_x;
        *out_y = def_y;
        return;
    }
    vec2_normalize(x, y, out_x, out_y);
}

static float math_clamp(float value, float min, float max)
{
    /* MathHelper.Clamp. MathHelper.cs 150-160. */
    value = (value > max) ? max : value;
    value = (value < min) ? min : value;
    return value;
}

static int32_t clamp_i32(int32_t value, int32_t lo, int32_t hi)
{
    /* Utils.Clamp<T>. Utils.cs 116-125. */
    if (value > hi)
        return hi;
    if (value < lo)
        return lo;
    return value;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-217. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static float math_lerp(float value1, float value2, float amount)
{
    /* MathHelper.Lerp. MathHelper.cs 235-238. */
    return value1 + (value2 - value1) * amount;
}

static void set_opacity(tr_tick_npc_t *npc, float value)
{
    /* NPC.Opacity setter. NPC.cs 937-943. */
    npc->alpha = tr_f32_to_i32(math_clamp((1.0f - value) * 255.0f, 0.0f, 255.0f));
}

static int is_phase2(const tr_tick_npc_t *npc)
{
    /* AI_120_HallowBoss_IsInPhase2. NPC.cs 33941-33947. */
    if (npc->ai[3] != 1.0f)
        return npc->ai[3] == 3.0f;
    return 1;
}

static int is_genuinely_enraged(const tr_tick_npc_t *npc)
{
    /* AI_120_HallowBoss_IsGenuinelyEnraged. NPC.cs 33949-33955. */
    if (npc->ai[3] != 2.0f)
        return npc->ai[3] == 3.0f;
    return 1;
}

static int should_empress_be_enraged(tr_tick_sim_t *sim)
{
    /* ShouldEmpressBeEnraged. NPC.cs 34040-34063. */
    if (sim->world.remix_world)
        return -1;
    return sim->world.day_time ? 1 : 0;
}

static int has_valid_player_target(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t ti;
    tr_tick_player_t *pl;

    /* NPC.HasValidTarget / HasPlayerTarget. NPC.cs 795-815. */
    if (npc->target < 0 || npc->target >= 255)
        return 0;
    ti = npc->target;
    if (ti >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[ti];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static int get_aimed_player_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   float *out_x, float *out_y, int *out_valid)
{
    tr_tick_player_t *pl;
    int32_t ti;

    /* GetTargetData Player. NPC.cs 983-991 / NPCAimedTarget.cs 15-17, 31-37. */
    *out_valid = 0;
    if (npc->target >= 300)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 NPC target GetTargetData NPC.cs 988");
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    ti = npc->target;
    pl = &sim->players[ti];
    /* NPCAimedTarget.Center = Position + Size / 2f. NPCAimedTarget.cs 17-19.
     * FNA Vector2 / float uses 1/divider. Vector2.cs 1171-1176. */
    *out_x = pl->position.x + (float)pl->width * 0.5f;
    *out_y = pl->position.y + (float)pl->height * 0.5f;
    *out_valid = 1;
    return TR_TICK_OK;
}

static void dash_to(tr_tick_npc_t *npc, float target_x, float target_y)
{
    float cx;
    float cy;
    float vx;
    float vy;
    float len;
    float lerp;
    float num;
    float nx;
    float ny;
    float a_x;
    float a_y;
    float b_x;
    float b_y;
    float factor;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    /* DirectionTo is discarded. NPC.cs 34933 / Entity.cs 181. */
    target_y += -300.0f;
    /* Entity.Distance. Entity uses Vector2.Distance(Center, other). */
    if (vec2_dist(cx, cy, target_x, target_y) > 200.0f) {
        vec2_normalize(target_x - cx, target_y - cy, &nx, &ny);
        target_x -= nx * 100.0f;
        target_y -= ny * 100.0f;
    }
    vx = target_x - cx;
    vy = target_y - cy;
    len = vec2_len(vx, vy);
    lerp = get_lerp_value(100.0f, 600.0f, len, 1);
    num = vec2_len(vx, vy);
    if (num > 18.0f)
        num = 18.0f;
    vec2_safe_normalize(vx, vy, 0.0f, 0.0f, &nx, &ny);
    a_x = nx * num;
    a_y = ny * num;
    factor = 1.0f / 6.0f;
    b_x = vx * factor;
    b_y = vy * factor;
    npc->velocity.x = math_lerp(a_x, b_x, lerp);
    npc->velocity.y = math_lerp(a_y, b_y, lerp);
}

static int spawn_type874(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;
    float ox;
    float oy;

    ox = npc_center_x(npc);
    oy = npc_center_y(npc) + -80.0f;
    /* Projectile.NewProjectile type 874. NPC.cs 34137.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997.
     * NPCtoBanner(636) is 0. Item.cs 2636-2640. */
    rc = tr_projectile_new(sim, ox, oy, 0.0f, 0.0f, 874, 0, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_120 NewProjectile slot %d NPC.cs 34137",
                                (int)slot);
    proj = &sim->projectiles[slot];
    proj->original_damage = proj->damage;
    proj->banner_id_to_respond_to = 0;
    return TR_TICK_OK;
}

static int select_phase1_attack(int32_t num35)
{
    /* NPC.cs 34211-34253. */
    int32_t num36 = 2;
    int32_t num37 = 0;
    int32_t num38 = num37++;
    int32_t num39 = num37++;
    int32_t num40 = num37++;
    int32_t num41 = num37++;
    int32_t num42 = num37++;
    int32_t num43 = num37++;
    int32_t num44 = num37++;
    int32_t num45 = num37++;
    int32_t num46 = num37++;
    int32_t num47 = num37++;

    if (num35 % num37 == num38)
        num36 = 2;
    if (num35 % num37 == num39)
        num36 = 8;
    if (num35 % num37 == num40)
        num36 = 6;
    if (num35 % num37 == num41)
        num36 = 8;
    if (num35 % num37 == num42)
        num36 = 5;
    if (num35 % num37 == num43)
        num36 = 2;
    if (num35 % num37 == num44)
        num36 = 8;
    if (num35 % num37 == num45)
        num36 = 4;
    if (num35 % num37 == num46)
        num36 = 8;
    if (num35 % num37 == num47)
        num36 = 5;
    return num36;
}

static int fail120(tr_tick_sim_t *sim, int32_t line, const char *what)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_120 %s NPC.cs %d", what, (int)line);
}

static float rnd_f(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

typedef struct {
    uint8_t r, g, b, a;
} col_t;

static int32_t round_even(double x)
{
    /* Math.Round(double), MidpointRounding.ToEven. */
    double fl, frac;
    int32_t n;
    if (x < 0.0)
        return -round_even(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    return (n % 2 == 0) ? n : n + 1;
}

static double hue2rgb(double c, double t1, double t2)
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

static col_t hsl(float hue, float sat, float lum)
{
    /* Main.hslToRgb. Main.cs 41242-41267. */
    col_t o;
    double num = (double)hue, num2, t;
    o.a = 255;
    if (sat == 0.0f) {
        o.r = o.g = o.b = (uint8_t)round_even((double)lum * 255.0);
        return o;
    }
    num2 = !((double)lum < 0.5) ? (double)(lum + sat - lum * sat) : (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    o.r = (uint8_t)round_even(hue2rgb(num + 1.0 / 3.0, t, num2) * 255.0);
    o.g = (uint8_t)round_even(hue2rgb(num, t, num2) * 255.0);
    o.b = (uint8_t)round_even(hue2rgb(num - 1.0 / 3.0, t, num2) * 255.0);
    return o;
}

static float opacity_of(const tr_tick_npc_t *npc)
{
    /* NPC.Opacity getter. NPC.cs 937-943. */
    return 1.0f - (float)npc->alpha / 255.0f;
}

typedef struct {
    int valid;
    float cx, cy, vx, vy;
} aim_t;

static int target_data(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, aim_t *t)
{
    /* NPC.GetTargetData for a player target; Invalid has zero Center and
     * Velocity. NPC.cs 983-991. */
    int rc;
    t->cx = t->cy = t->vx = t->vy = 0.0f;
    rc = get_aimed_player_center(sim, npc, &t->cx, &t->cy, &t->valid);
    if (rc != TR_TICK_OK)
        return rc;
    if (t->valid) {
        t->vx = sim->players[npc->target].velocity.x;
        t->vy = sim->players[npc->target].velocity.y;
    } else {
        t->cx = t->cy = 0.0f;
    }
    return TR_TICK_OK;
}

static void simple_fly(tr_tick_npc_t *npc, float dx, float dy, float m)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += m;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += m;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= m;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= m;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += m;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += m;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= m;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= m;
    }
}

/* if (Distance(p) > num3) SimpleFlyMovement(DirectionTo(p).SafeNormalize(0)
 * * speed, accel). */
static void fly_to(tr_tick_npc_t *npc, float px, float py, float num3, float speed, float accel)
{
    float cx = npc_center_x(npc), cy = npc_center_y(npc), nx, ny, sx, sy;
    if (!(vec2_dist(cx, cy, px, py) > num3))
        return;
    vec2_normalize(px - cx, py - cy, &nx, &ny);
    vec2_safe_normalize(nx, ny, 0.0f, 0.0f, &sx, &sy);
    simple_fly(npc, sx * speed, sy * speed, accel);
}

static void rot_by(float x, float y, double rad, float *ox, float *oy)
{
    /* Utils.RotatedBy, center zero. */
    float c = (float)cos(rad), s = (float)sin(rad);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static int dust_set_col(tr_tick_sim_t *sim, int32_t ds, col_t c)
{
    return tr_npc_dust_set_color(sim, ds, "color", c.r, c.g, c.b, c.a);
}

/* Dust.CloneDust then scale /= 2, fadeIn *= 0.85, color white. NPC.cs
 * 34155-34160 / 34901-34906. */
static int clone_halved(tr_tick_sim_t *sim, int32_t ds)
{
    int32_t cl;
    tr_ck_value_t *o;
    int rc;
    if (ds == 6000)
        return TR_TICK_OK;
    rc = tr_npc_dust_clone(sim, ds, &cl);
    if (rc != TR_TICK_OK)
        return rc;
    o = tr_npc_dust_obj(sim, cl);
    if (o) {
        float sc = tr_npc_dust_get_scale(sim, cl);
        float fi = 0.0f;
        int32_t k;
        for (k = 0; k < o->n; k++)
            if (o->u.object.names[k] && strcmp(o->u.object.names[k], "fadeIn") == 0
                && o->u.object.fields[k].kind == TR_CK_KIND_F32)
                fi = o->u.object.fields[k].u.f32;
        rc = tr_npc_dust_set_f32(sim, cl, "scale", sc / 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, cl, "fadeIn", fi * 0.85f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, cl, "color", 255, 255, 255, 255);
    }
    return rc;
}

/* The 267 sparkle used by spawn-in and despawn (NPC.cs 34143-34161 and
 * 34890-34907). */
static int sparkle(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int despawn, float lerp_arg,
                   col_t c)
{
    int32_t ds = 6000;
    float a, m, ox, oy, vx, vy, f;
    int rc;
    if (despawn)
        rc = tr_npc_dust_new(sim, npc->position.x - (float)npc->width * 0.5f,
                             npc->position.y - (float)npc->height * 0.5f, npc->width * 2,
                             npc->height * 2, 267, 0.0f, 0.0f, 0, c.r, c.g, c.b, c.a, 1.0f, &ds);
    else
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                             267, 0.0f, 0.0f, 0, c.r, c.g, c.b, c.a, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    /* NextVector2Circular(hw, hh). Utils.cs 763. */
    a = 6.2831855f * rnd_f(sim, 34148u);
    m = rnd_f(sim, 34148u);
    if (despawn) {
        ox = (float)cos((double)a) * (float)npc->width * m;
        oy = (float)sin((double)a) * (float)npc->height * m;
        rc = tr_npc_dust_set_vec2(sim, ds, "position", npc_center_x(npc) + ox,
                                  npc_center_y(npc) + oy);
    } else {
        ox = (float)cos((double)a) * ((float)npc->width * 3.0f) * m;
        oy = (float)sin((double)a) * ((float)npc->height * 3.0f) * m;
        rc = tr_npc_dust_set_vec2(sim, ds, "position", npc_center_x(npc) + ox + 0.0f,
                                  npc_center_y(npc) + oy + -150.0f);
    }
    if (rc != TR_TICK_OK)
        return rc;
    f = rnd_f(sim, 34149u) * 0.8f;
    rc = tr_npc_dust_scale_velocity(sim, ds, f, f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc != TR_TICK_OK)
        return rc;
    if (despawn) {
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f + rnd_f(sim, 34895u) * 1.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f + rnd_f(sim, 34896u) * 1.2f * lerp_arg);
    } else {
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.6f + rnd_f(sim, 34151u) * 0.7f * lerp_arg);
    }
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK)
        rc = despawn ? tr_npc_dust_set_vec2(sim, ds, "velocity", vx + 0.0f * -2.0f, vy + 1.0f * -2.0f)
                     : tr_npc_dust_set_vec2(sim, ds, "velocity", vx + 0.0f * 3.0f, vy + 1.0f * 3.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.35f);
    if (rc == TR_TICK_OK)
        rc = clone_halved(sim, ds);
    return rc;
}

/* AI_120_HallowBoss_DoMagicEffect. NPC.cs 33957-34038. */
static int magic_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float spx, float spy,
                        int type, float progress)
{
    float num = 4.0f, num2 = 1.0f, fade_in = 0.0f, num3 = 0.5f;
    int32_t num4 = 2, num5 = 267, i;
    int rc;
    switch (type) {
    case 1:
        num2 = 0.5f; fade_in = 2.0f; num3 = 0.0f;
        break;
    case 2:
    case 4:
        num = 50.0f; num2 = 0.5f; fade_in = 0.0f; num3 = 0.0f; num4 = 4;
        break;
    case 3:
        num = 30.0f; num2 = 0.1f; fade_in = 2.5f; num3 = 0.0f;
        break;
    case 5:
        if (progress == 0.0f) {
            num4 = 0;
        } else {
            num4 = 5;
            num5 = tr_rng_next_range(&sim->main_rand, 86, 92, 33988u);
        }
        if (progress >= 1.0f)
            num4 = 0;
        break;
    default:
        break;
    }
    for (i = 0; i < num4; i++) {
        float a = 6.2831855f * rnd_f(sim, 33995u);
        float vx = (float)cos((double)a) * num, vy = (float)sin((double)a) * num, m;
        float sc;
        col_t c;
        int32_t ds = 6000;
        m = rnd_f(sim, 33995u) * (1.0f - num3) + num3;
        vx *= m;
        vy *= m;
        c = hsl(rnd_f(sim, 33995u), 1.0f, 0.5f);
        sc = (rnd_f(sim, 33995u) * 2.0f + 2.0f) * num2;
        /* Dust.NewDustPerfect. Dust.cs 98-105. */
        rc = tr_npc_dust_new(sim, spx, spy, 0, 0, num5, 0.0f, 0.0f, 0, c.r, c.g, c.b, c.a, sc,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", spx, spy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade_in);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (type == 2 || type == 4) {
            float r = 6.2831855f * ((float)i / 4.0f) + 0.7853982f;
            float l = get_lerp_value(1.0f, 0.0f, progress, 1);
            float nvx = (float)cos((double)r) * 8.0f * l, nvy = (float)sin((double)r) * 8.0f * l;
            float num6 = type == 4 ? 0.5f : 0.0f;
            col_t c2;
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     3.0f * get_lerp_value(0.7f, 0.0f, progress, 1)
                                     * get_lerp_value(0.0f, 0.3f, progress, 1));
            nvx += npc->velocity.x * 0.3f;
            nvy += npc->velocity.y * 0.3f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nvx, nvy);
            c2 = hsl(fmodf((float)i / 5.0f + num6 + progress * 0.5f, 1.0f), 1.0f, 0.5f);
            c2.a = (uint8_t)(c2.a / 2);
            if (rc == TR_TICK_OK)
                rc = dust_set_col(sim, ds, c2);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 127);
        } else if (type == 5) {
            /* progress > 0 here: the progress == 0 arm makes no dust. */
            float cvx, cvy;
            rc = dust_set_col(sim, ds, hsl(fmodf(progress * 2.0f, 1.0f), 1.0f, 0.5f));
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 0);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &cvx, &cvy);
            if (rc == TR_TICK_OK) {
                cvx *= 3.0f;
                cvy *= 3.0f;
                cvx *= 0.1f;
                cvx += npc->velocity.x * 1.0f;
                cvy += npc->velocity.y * 1.0f;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", cvx, cvy);
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int new_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, float vx,
                    float vy, int32_t type, int32_t dmg, float ai0, float ai1)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, dmg, 0.0f, sim->world.my_player, ai0,
                               ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

/* Boss_CanShootExtraAt skips the main target; netMode 0 has no other
 * player. NPC.cs 34947-34963. */
static int extras_none(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t line)
{
    int32_t i;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (i == npc->target)
            continue;
        if (sim->players[i].active && !sim->players[i].dead)
            return fail120(sim, line, "Boss_CanShootExtraAt other players");
    }
    return TR_TICK_OK;
}

/* One lance aimed past a moving target (cases 4 and 11). NPC.cs
 * 34440-34460. */
static int lance_at(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const aim_t *t, float dirx,
                    float diry, float num86, int32_t dmg)
{
    float v31x = t->cx + t->vx * 90.0f, v31y = t->cy + t->vy * 90.0f;
    float v32x = t->cx + dirx * num86 - t->vx * 30.0f;
    float v32y = t->cy + diry * num86 - t->vy * 30.0f;
    if (vec2_dist(v32x, v32y, t->cx, t->cy) < num86) {
        float v33x = t->cx - v32x, v33y = t->cy - v32y, nx, ny;
        if (v33x == 0.0f && v33y == 0.0f) {
            v33x = dirx;
            v33y = diry;
        }
        vec2_normalize(v33x, v33y, &nx, &ny);
        v32x = t->cx - nx * num86;
        v32y = t->cy - ny * num86;
    }
    return new_proj(sim, npc, v32x, v32y, 0.0f, 0.0f, 919, dmg,
                    (float)atan2((double)(v31y - v32y), (double)(v31x - v32x)),
                    npc->ai[1] / 100.0f);
}

int tr_npc_ai_style_120(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const float vec_x = -150.0f, vec_y = -250.0f;
    const float vec3_x = 0.0f, vec3_y = -350.0f;
    const float vec4_x = 0.0f, vec4_y = -350.0f;
    const float vec5_x = -80.0f, vec5_y = -500.0f;
    float num = 0.5f, num2 = 12.0f, num3 = 40.0f, num4 = 6400.0f;
    int32_t num6 = 50, num7 = 70, num8 = 45, num9 = 45, num10 = 50;
    int flag, flag2, flag3, flag4, flag5 = 1, flag6 = 1, enrage, rc;
    int32_t num17 = 0, ai0;
    float num16;
    aim_t td;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_120 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_120 has no checkpoint");
    if (!tr_npc_style120_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=120 NPC.cs 34066",
                                (int)npc->type);
    if (sim->world.net_mode == 1)
        return fail120(sim, 34136, "client");

    flag = is_phase2(npc);
    flag2 = expert_mode(sim);
    enrage = should_empress_be_enraged(sim);
    if (enrage < 0)
        return fail120(sim, 34042, "remix ShouldEmpressBeEnraged");
    flag4 = enrage;
    /* flag3 = flag && expertMode is taken before the enrage forces flag2.
     * NPC.cs 34085. */
    flag3 = flag && flag2;
    /* NPC.cs 34087-34088. */
    if (npc->life == npc->life_max && flag4 && !is_genuinely_enraged(npc))
        npc->ai[3] += 2.0f;
    /* NPC.cs 34096-34105. */
    {
        int32_t num11 = 30, num12 = 30, num13 = 30, num14 = 35, num15 = 65;
        if (flag) {
            num6 = 60; num8 = 50; num9 = 50; num10 = 60; num7 = 65;
            num11 = 35; num12 = 35; num13 = 35; num14 = 40; num15 = 30;
        }
        /* GetAttackDamage_ForProjectiles. NPC.cs 34109-34113. */
        num6 = attack_damage_for_projectiles(sim, (float)num6, (float)num11);
        num8 = attack_damage_for_projectiles(sim, (float)num8, (float)num12);
        num9 = attack_damage_for_projectiles(sim, (float)num9, (float)num13);
        num10 = attack_damage_for_projectiles(sim, (float)num10, (float)num14);
        num7 = attack_damage_for_projectiles(sim, (float)num7, (float)num15);
    }
    if (flag4) {
        /* Day enrage. NPC.cs 34114-34121. */
        num6 = 9999; num8 = 9999; num9 = 9999; num10 = 9999; num7 = 9999;
        flag2 = 1;
    }
    num16 = flag2 ? 0.3f : 1.0f;
    if (flag)
        num17 += 15;
    if (flag2)
        num17 += 5;

    ai0 = tr_f32_to_i32(npc->ai[0]);
    switch (ai0) {
    case 0:
        if (npc->ai[1] == 0.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 5.0f;
            rc = spawn_type874(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        if (npc->ai[1] > 10.0f && npc->ai[1] < 150.0f) {
            /* NPC.cs 34142-34162 (critters lane). */
            int m;
            for (m = 0; m < 2; m++) {
                float num68 = math_lerp(1.3f, 0.7f, opacity_of(npc))
                    * get_lerp_value(0.0f, 120.0f, npc->ai[1], 1);
                rc = sparkle(sim, npc, 0, num68, hsl(npc->ai[1] / 180.0f, 1.0f, 0.5f));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        flag5 = 0;
        flag6 = 0;
        set_opacity(npc, math_clamp(npc->ai[1] / 180.0f, 0.0f, 1.0f));
        if (npc->ai[1] >= 180.0f) {
            if (flag4 && !is_genuinely_enraged(npc))
                npc->ai[3] += 2.0f; /* NPC.cs 34167-34168. */
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 1: {
        float num34 = flag ? 20.0f : 45.0f;
        int32_t num35, num36 = 2, num37 = 0;
        if (sim->world.get_good_world)
            num34 /= 2.0f;
        if (npc->ai[1] <= 10.0f) {
            if (npc->ai[1] == 0.0f) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = target_data(sim, npc, &td);
            if (rc != TR_TICK_OK)
                return rc;
            if (!td.valid) {
                npc->ai[0] = 13.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] += 1.0f;
                npc->velocity.x /= 4.0f;
                npc->velocity.y /= 4.0f;
                npc->net_update = 1;
                break;
            }
            dash_to(npc, td.cx, td.cy);
            npc->net_update = 1;
        }
        if (vec2_len(npc->velocity.x, npc->velocity.y) > 16.0f && npc->ai[1] > 10.0f) {
            npc->velocity.x /= 2.0f;
            npc->velocity.y /= 2.0f;
        }
        npc->velocity.x *= 0.92f;
        npc->velocity.y *= 0.92f;
        npc->ai[1] += 1.0f;
        if (!(npc->ai[1] >= num34))
            break;
        num35 = tr_f32_to_i32(npc->ai[2]);
        if (!flag) {
            num36 = select_phase1_attack(num35);
            if ((float)npc->life / (float)npc->life_max <= 0.5f)
                num36 = 10;
        } else {
            /* NPC.cs 34256-34303; num51 (case 11) only with flag2. */
            int32_t n48 = num37++, n49 = num37++, n50 = num37++, n51 = flag2 ? num37++ : -1;
            int32_t n52 = num37++, n53 = num37++, n54 = num37++, n55 = num37++;
            int32_t n56 = num37++, n57 = num37++;
            int32_t r = num35 % num37;
            if (r == n48) num36 = 7;
            if (r == n49) num36 = 2;
            if (r == n50) num36 = 8;
            if (r == n52) num36 = 5;
            if (r == n53) num36 = 2;
            if (r == n54) num36 = 6;
            if (r == n55) num36 = 4;
            if (r == n56) num36 = 8;
            if (r == n51) num36 = 11;
            if (r == n57) num36 = 12;
        }
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        {
            /* NPC.cs 34305-34322. */
            int flag12 = is_genuinely_enraged(npc)
                && (!sim->world.day_time || sim->world.time >= 53400.0);

            if (!td.valid || vec2_dist(npc_center_x(npc), npc_center_y(npc), td.cx, td.cy) > num4
                || flag12)
                num36 = 13;
        }
        if (num36 == 8 && td.cx > npc_center_x(npc))
            num36 = 9;
        if (flag2 && num36 != 5 && num36 != 12) {
            /* DirectionFrom(target).SafeNormalize.RotatedBy(pi/2 * dir) * 20. */
            float fx, fy, sx, sy, rx, ry;
            int dir = td.cx > npc_center_x(npc) ? 1 : -1;

            vec2_normalize(npc_center_x(npc) - td.cx, npc_center_y(npc) - td.cy, &fx, &fy);
            vec2_safe_normalize(fx, fy, 0.0f, 0.0f, &sx, &sy);
            rot_by(sx, sy, (double)(1.5707964f * (float)dir), &rx, &ry);
            npc->velocity.x = rx * 20.0f;
            npc->velocity.y = ry * 20.0f;
        }
        npc->ai[0] = (float)num36;
        npc->ai[1] = 0.0f;
        npc->ai[2] += 1.0f;
        npc->net_update = 1;
        break;
    }
    case 2:
    case 12: {
        /* Prismatic bolts. NPC.cs 34330-34371, 34800-34837 (cases 2 and 12). */
        int is12 = ai0 == 12;
        float num90 = 90.0f - (float)num17;
        float ox = -55.0f, oy = -30.0f;
        if (!is12) {
            rc = target_data(sim, npc, &td);
            if (rc != TR_TICK_OK)
                return rc;
            fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec_x,
                   (td.valid ? td.cy : npc_center_y(npc)) + vec_y, num3, num2, num);
            if (npc->ai[1] < 60.0f) {
                rc = magic_effect(sim, npc, npc_center_x(npc) + ox, npc_center_y(npc) + oy, 1,
                                  get_lerp_value(0.0f, 60.0f, npc->ai[1], 1));
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_f32_to_i32(npc->ai[1]) % (flag2 ? 2 : 3) == 0 && npc->ai[1] < 60.0f) {
                float ai3 = npc->ai[1] / 60.0f, vx, vy;
                float d = rnd_f(sim, 34354u) * 2.0f - 1.0f;
                rot_by(0.0f, -6.0f, (double)(1.5707964f * d), &vx, &vy);
                if (flag3) /* NPC.cs 34351-34352. */
                    rot_by(0.0f, -10.0f, (double)(6.2831855f * rnd_f(sim, 34352u)), &vx, &vy);
                rc = new_proj(sim, npc, npc_center_x(npc) + ox, npc_center_y(npc) + oy, vx, vy,
                              873, num8, (float)npc->target, ai3);
                if (rc == TR_TICK_OK)
                    rc = extras_none(sim, npc, 34362);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            int flag11;
            float num23;
            if (npc->ai[1] == 0.0f) {
                npc->velocity.x = 0.0f;
                npc->velocity.y = -12.0f;
            }
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
            flag11 = npc->ai[1] < 60.0f && npc->ai[1] >= 10.0f;
            if (flag11) {
                rc = magic_effect(sim, npc, npc_center_x(npc) + ox, npc_center_y(npc) + oy, 1,
                                  get_lerp_value(0.0f, 60.0f, npc->ai[1], 1));
                if (rc != TR_TICK_OK)
                    return rc;
            }
            num23 = (npc->ai[1] - 10.0f) / 50.0f;
            if (tr_f32_to_i32(npc->ai[1]) % (flag2 ? 4 : 6) == 0 && flag11) {
                float vx, vy;
                rot_by(0.0f, -20.0f, (double)(6.2831855f * num23), &vx, &vy);
                rc = new_proj(sim, npc, npc_center_x(npc) + ox, npc_center_y(npc) + oy, vx, vy,
                              873, num8, (float)npc->target, num23);
                if (rc == TR_TICK_OK)
                    rc = extras_none(sim, npc, 34827);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 60.0f + num90) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 4: {
        /* Ethereal lances around the target. NPC.cs 34392-34487. */
        float num81 = (float)(20 - num17);
        if (npc->ai[1] >= 6.0f && npc->ai[1] < 54.0f) {
            float pr = get_lerp_value(0.0f, 100.0f, npc->ai[1], 1);
            rc = magic_effect(sim, npc, npc_center_x(npc) + -55.0f, npc_center_y(npc) + -20.0f, 2, pr);
            if (rc == TR_TICK_OK)
                rc = magic_effect(sim, npc, npc_center_x(npc) + 55.0f, npc_center_y(npc) + -20.0f, 4, pr);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec3_x,
               (td.valid ? td.cy : npc_center_y(npc)) + vec3_y, num3, num2, num);
        if (tr_f32_to_i32(npc->ai[1]) % 4 == 0 && npc->ai[1] < 100.0f) {
            int32_t num82 = flag2 ? 5 : 4, num85 = tr_f32_to_i32(npc->ai[1]) / 4;
            float ux, uy, nx, ny, sx, sy;
            rot_by(1.0f, 0.0f,
                   (double)(3.1415927f / (float)(num82 * 2)
                            + (float)num85 * (3.1415927f / (float)num82) + 0.0f),
                   &ux, &uy);
            if (!flag2)
                ux += (ux > 0.0f) ? 0.5f : -0.5f;
            vec2_normalize(ux, uy, &nx, &ny);
            if (!(vec2_dist(npc_center_x(npc), npc_center_y(npc), td.cx, td.cy) > 2400.0f)) {
                vec2_safe_normalize(td.vx, td.vy, 0.0f, 1.0f, &sx, &sy);
                if (sx * nx + sy * ny > 0.0f) {
                    nx *= -1.0f;
                    ny *= -1.0f;
                }
                rc = lance_at(sim, npc, &td, nx, ny, flag2 ? 450.0f : 300.0f, num6);
                if (rc == TR_TICK_OK)
                    rc = extras_none(sim, npc, 34465);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 100.0f + num81) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 5: {
        /* Everlasting rainbow. NPC.cs 34489-34521. */
        float num63 = 30.0f - (float)num17;
        float v20x = npc_center_x(npc) + 55.0f, v20y = npc_center_y(npc) + -30.0f;
        if (npc->ai[1] < 42.0f) {
            rc = magic_effect(sim, npc, npc_center_x(npc) + 55.0f, npc_center_y(npc) + -30.0f, 3,
                              get_lerp_value(0.0f, 42.0f, npc->ai[1], 1));
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec4_x,
               (td.valid ? td.cy : npc_center_y(npc)) + vec4_y, num3, num2, num);
        if (tr_f32_to_i32(npc->ai[1]) % 42 == 0 && npc->ai[1] < 42.0f) {
            float num64 = 6.2831855f * rnd_f(sim, 34505u), num65;
            for (num65 = 0.0f; num65 < 1.0f; num65 += 1.0f / 13.0f) {
                float vx, vy, rx, ry;
                rot_by(0.0f, 1.0f, (double)(1.5707964f + 6.2831855f * num65 + num64), &vx, &vy);
                rot_by(vx, vy, -1.5707963705062866, &rx, &ry);
                rc = new_proj(sim, npc, v20x + rx * 30.0f, v20y + ry * 30.0f, vx * 8.0f,
                              vy * 8.0f, 872, num9, 0.0f, num65);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 42.0f + num63) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 6: {
        /* Sun dance. NPC.cs 34522-34553. */
        float num25 = (float)(120 - num17);
        float v9x = npc_center_x(npc) + 0.0f, v9y = npc_center_y(npc) + -100.0f;
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec5_x,
               (td.valid ? td.cy : npc_center_y(npc)) + vec5_y, num3, num2 * 0.3f, num * 0.7f);
        if (tr_f32_to_i32(npc->ai[1]) % 60 == 0 && npc->ai[1] < 180.0f) {
            int32_t num26 = tr_f32_to_i32(npc->ai[1]) / 60;
            int32_t num27 = td.cx > npc_center_x(npc) ? 1 : 0;
            float num29 = 1.0f / (flag2 ? 8.0f : 6.0f), num30;
            for (num30 = 0.0f; num30 < 1.0f; num30 += num29) {
                float num31 = fmodf(num30 + num29 * 0.5f + (float)num26 * num29 * 0.5f, 1.0f);
                float aiv = 6.2831855f * (num31 + (float)num27);
                rc = new_proj(sim, npc, v9x, v9y, 0.0f, 0.0f, 923, num10, aiv,
                              (float)npc->who_am_i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 180.0f + num25) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 7: {
        /* Lance walls. NPC.cs 34555-34654. */
        float num70 = 20.0f, num71 = 60.0f, num72 = num71 * 4.0f;
        if (flag2) { /* NPC.cs 34562-34566. */
            num70 = 40.0f;
            num71 = 40.0f;
            num72 = num71 * 6.0f;
        }
        num70 -= (float)num17;
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec4_x,
               (td.valid ? td.cy : npc_center_y(npc)) + vec4_y, num3, num2 * 0.4f, num);
        if (fmodf((float)tr_f32_to_i32(npc->ai[1]), num71) == 0.0f && npc->ai[1] < num72) {
            int32_t num73 = tr_f32_to_i32(npc->ai[1]) / (int32_t)num71;
            float num74 = 13.0f, num75 = 150.0f, num76 = num74 * num75;
            float c3x = td.cx, c3y = td.cy;
            (void)rnd_f(sim, 34577u);
            if (vec2_dist(npc_center_x(npc), npc_center_y(npc), c3x, c3y) <= 3200.0f) {
                float v26x = 0.0f, v26y = 0.0f, v27x = 0.0f, v27y = 1.0f;
                float num77 = 0.4f, num78 = 1.4f, num79 = 1.0f, num80;
                if (flag2) { /* NPC.cs 34588-34593. */
                    num74 += 5.0f;
                    num75 += 50.0f;
                    num79 *= 1.0f;
                    num76 *= 0.5f;
                }
                switch (num73) {
                case 0:
                    c3x += (0.0f - num76) / 2.0f * num79;
                    c3y += 0.0f * num79;
                    v26x = 0.0f; v26y = num76; v27x = 1.0f; v27y = 0.0f;
                    break;
                case 1:
                    c3x += num76 / 2.0f * num79;
                    c3y += num75 / 2.0f * num79;
                    v26x = 0.0f; v26y = num76; v27x = -1.0f; v27y = -0.0f;
                    break;
                case 2:
                    c3x += (0.0f - num76) * num77 * num79;
                    c3y += (0.0f - num76) * num77 * num79;
                    v26x = num76 * num78; v26y = 0.0f; v27x = 1.0f; v27y = 1.0f;
                    break;
                case 3:
                    c3x += (num76 * num77 + num75 / 2.0f) * num79;
                    c3y += (0.0f - num76) * num77 * num79;
                    v26x = (0.0f - num76) * num78; v26y = 0.0f; v27x = -1.0f; v27y = 1.0f;
                    break;
                case 4:
                    c3x += (0.0f - num76) * num77 * num79;
                    c3y += num76 * num77 * num79;
                    v26x = num76 * num78; v26y = 0.0f;
                    vec2_normalize(td.cx - c3x, td.cy - c3y, &v27x, &v27y);
                    break;
                case 5:
                    c3x += (num76 * num77 + num75 / 2.0f) * num79;
                    c3y += num76 * num77 * num79;
                    v26x = (0.0f - num76) * num78; v26y = 0.0f;
                    vec2_normalize(td.cx - c3x, td.cy - c3y, &v27x, &v27y);
                    break;
                default:
                    break;
                }
                for (num80 = 0.0f; num80 <= 1.0f; num80 += 1.0f / num74) {
                    float ogx = c3x + v26x * (num80 - 0.5f), ogy = c3y + v26y * (num80 - 0.5f);
                    float v2x = v27x, v2y = v27y;

                    if (flag2) {
                        /* NPC.cs 34631-34635: Lerp(v27, origin.DirectionTo(target
                         * + velocity * 20 * num80), 0.75).SafeNormalize(UnitY). */
                        float tx = td.cx + td.vx * 20.0f * num80, ty = td.cy + td.vy * 20.0f * num80;
                        float dx, dy, lx, ly;

                        vec2_normalize(tx - ogx, ty - ogy, &dx, &dy);
                        lx = v27x + (dx - v27x) * 0.75f;
                        ly = v27y + (dy - v27y) * 0.75f;
                        vec2_safe_normalize(lx, ly, 0.0f, 1.0f, &v2x, &v2y);
                    }
                    rc = new_proj(sim, npc, ogx, ogy, 0.0f, 0.0f, 919, num7,
                                  (float)atan2((double)v2y, (double)v2x), num80);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= num72 + num70) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 8:
    case 9: {
        /* Dash. NPC.cs 34656-34689. */
        float num32 = (float)(20 - num17);
        int32_t num33 = npc->ai[0] != 8.0f ? 1 : -1;
        flag6 = !(npc->ai[1] >= 6.0f) || !(npc->ai[1] <= 40.0f);
        rc = magic_effect(sim, npc, npc_center_x(npc), npc_center_y(npc), 5,
                          get_lerp_value(40.0f, 90.0f, npc->ai[1], 1));
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->ai[1] <= 40.0f) {
            float dx, dy, nx, ny, sx, sy;
            rc = target_data(sim, npc, &td);
            if (rc != TR_TICK_OK)
                return rc;
            dx = (td.valid ? td.cx : npc_center_x(npc)) + (float)(num33 * -550);
            dy = (td.valid ? td.cy : npc_center_y(npc)) + 0.0f;
            vec2_normalize(dx - npc_center_x(npc), dy - npc_center_y(npc), &nx, &ny);
            vec2_safe_normalize(nx, ny, 0.0f, 0.0f, &sx, &sy);
            simple_fly(npc, sx * num2, sy * num2, num * 2.0f);
            if (npc->ai[1] == 40.0f) {
                npc->velocity.x *= 0.3f;
                npc->velocity.y *= 0.3f;
            }
        } else if (npc->ai[1] <= 90.0f) {
            npc->velocity.x = math_lerp(npc->velocity.x, (float)(num33 * 50), 0.05f);
            npc->velocity.y = math_lerp(npc->velocity.y, 0.0f, 0.05f);
            if (npc->ai[1] == 90.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
            num16 *= 1.5f;
        } else {
            npc->velocity.x *= 0.92f;
            npc->velocity.y *= 0.92f;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 90.0f + num32) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 10: {
        /* Phase transition. NPC.cs 34691-34717. */
        float num94 = (float)(20 - num17);
        flag6 = !(npc->ai[1] >= 30.0f) || !(npc->ai[1] <= 170.0f);
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        if (npc->ai[1] == 90.0f) {
            if (npc->ai[3] == 0.0f)
                npc->ai[3] = 1.0f;
            if (npc->ai[3] == 2.0f)
                npc->ai[3] = 3.0f;
            rc = target_data(sim, npc, &td);
            if (rc != TR_TICK_OK)
                return rc;
            npc->position.x = td.cx + 0.0f - (float)(npc->width / 2);
            npc->position.y = td.cy + -250.0f - (float)(npc->height / 2);
            npc->net_update = 1;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 180.0f + num94) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 11: {
        /* Ethereal lances on the target's path (flag2 only). NPC.cs 34719-34798. */
        float num58 = (float)(20 - num17);
        if (npc->ai[1] >= 6.0f && npc->ai[1] < 54.0f) {
            float pr = get_lerp_value(0.0f, 100.0f, npc->ai[1], 1);
            rc = magic_effect(sim, npc, npc_center_x(npc) + -55.0f, npc_center_y(npc) + -20.0f, 2, pr);
            if (rc == TR_TICK_OK)
                rc = magic_effect(sim, npc, npc_center_x(npc) + 55.0f, npc_center_y(npc) + -20.0f, 4, pr);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        fly_to(npc, (td.valid ? td.cx : npc_center_x(npc)) + vec3_x,
               (td.valid ? td.cy : npc_center_y(npc)) + vec3_y, num3, num2, num);
        if (tr_f32_to_i32(npc->ai[1]) % 3 == 0 && npc->ai[1] < 100.0f
            && !(vec2_dist(npc_center_x(npc), npc_center_y(npc), td.cx, td.cy) > 2400.0f)) {
            /* vector13 = -velocity; its SafeNormalize result is discarded. */
            float v13x = -td.vx, v13y = -td.vy, num60 = 100.0f;
            float v14x = td.cx + td.vx * 90.0f, v14y = td.cy + td.vy * 90.0f;
            float v15x = td.cx + v13x * num60, v15y = td.cy + v13y * num60;

            if (vec2_dist(v15x, v15y, td.cx, td.cy) < num60) {
                float v16x = td.cx - v15x, v16y = td.cy - v15y, nx, ny;

                if (v16x == 0.0f && v16y == 0.0f) {
                    v16x = v13x;
                    v16y = v13y;
                }
                vec2_normalize(v16x, v16y, &nx, &ny);
                v15x = td.cx - nx * num60;
                v15y = td.cy - ny * num60;
            }
            rc = new_proj(sim, npc, v15x, v15y, 0.0f, 0.0f, 919, num6,
                          (float)atan2((double)(v14y - v15y), (double)(v14x - v15x)),
                          npc->ai[1] / 100.0f);
            if (rc == TR_TICK_OK)
                rc = extras_none(sim, npc, 34772);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 100.0f + num58) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        break;
    }
    case 13: {
        /* Despawn. NPC.cs 34839-34925. */
        int flag7, flag10, i;
        if (npc->ai[1] == 0.0f) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = -7.0f;
        }
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = target_data(sim, npc, &td);
        if (rc != TR_TICK_OK)
            return rc;
        flag5 = 0;
        /* NPC.cs 34852-34870: genuinely enraged at night or late day. */
        flag7 = is_genuinely_enraged(npc)
            && (!sim->world.day_time || sim->world.time >= 53400.0);
        if (!flag7)
            flag7 = !td.valid
                || vec2_dist(npc_center_x(npc), npc_center_y(npc), td.cx, td.cy) > num4;
        npc->alpha = clamp_i32(npc->alpha + (flag7 ? 1 : -1) * 5, 0, 255);
        flag10 = npc->alpha == 0 || npc->alpha == 255;
        for (i = 0; i < 5; i++) {
            float num19 = math_lerp(1.3f, 0.7f, opacity_of(npc));
            col_t c = hsl(rnd_f(sim, 34890u), 1.0f, 0.5f);
            rc = sparkle(sim, npc, 1, num19, c);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->ai[1] += 1.0f;
        if (!(npc->ai[1] >= 20.0f && flag10))
            break;
        if (npc->alpha == 255) {
            npc->active = 0;
            return TR_TICK_OK;
        }
        npc->ai[0] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        break;
    }
    default:
        /* 3 is unreached by the attack tables. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_120 ai[0]=%d NPC.cs 34132", (int)ai0);
    }

    npc->dont_take_damage = flag6 ? 0 : 1;
    /* GetAttackDamage_ScaledByStrength, classic. NPC.cs 1168. */
    npc->damage = tr_f32_to_i32((float)npc->def_damage * num16 * 1.0f * npc->strength_multiplier);
    if (flag4)
        npc->damage = 9999; /* NPC.cs 34914-34915. */
    if (flag)
        npc->defense = tr_f32_to_i32((float)npc->def_defense * 1.2f);
    else
        npc->defense = npc->def_defense;
    npc->local_ai[0] += 1.0f;
    if (npc->local_ai[0] >= 44.0f)
        npc->local_ai[0] = 0.0f;
    if (flag5)
        npc->alpha = clamp_i32(npc->alpha - 5, 0, 255);
    {
        float op = opacity_of(npc);
        return tr_light_add_pos(sim, npc_center_x(npc), npc_center_y(npc), op, op, op); /* NPC.cs 34928 */
    }
}

int tr_npc_find_frame_style120(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 636. NPC.cs 50795-50797. */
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
    if (npc->type != 636) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-120 type NPC.cs 50795");
    }
    npc->frame.y = is_phase2(npc) ? num : 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
