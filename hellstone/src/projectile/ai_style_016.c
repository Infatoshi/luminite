/* Exact port of Projectile.AI_016 for Explosive (ProjAIStyleID.Explosive).
 * Oracle: Projectile.cs 18857-18859 dispatch, body 33572-34081.
 * Census ai_styles.json projectile style=16.
 *
 * Supported types: Bomb 28, Dynamite 29, Grenade 30, Sticky Bomb 37,
 * Explosives 108.
 * Other AI_016 types fail closed. Dust.NewDust is screen-culled before RNG;
 * Main.rand draws that sit before or after NewDust still run. SoundEngine
 * is skipped under Main.dedServ.
 */

#include "terraria/collision_query.h"
#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style16_types[] = {
    28, 29, 30, 37, 102, 108, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144,
    164, 338, 339, 340, 341, 397, 470, 516, 517, 519, 588, 637, 681, 773, 930,
    /* Gap-probe family (npc-combat lane): Happy Grenade 75, 303, the 1.4
     * rockets 776-810, cluster fragments 862/863, liquid bombs 903-906,
     * 910/911 and 1002. Unported arms below fail closed. */
    75, 303, 776, 777, 778, 779, 780, 781, 782, 783, 784, 785, 786, 787, 788, 789, 790, 791,
    792, 793, 794, 795, 796, 797, 798, 799, 800, 801, 803, 804, 805, 806, 807, 808, 809, 810,
    862, 863, 903, 904, 905, 906, 910, 911, 1002
};

int tr_projectile_style16_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style16_types) / sizeof(k_style16_types[0]); i++) {
        if (k_style16_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive_at(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int keep_damage_type(int32_t type)
{
    /* Projectile.cs 33796. Types that do not zero damage while the fuse
     * is still counting. */
    if (type == 30 || type == 75 || type == 517 || type == 681 || type == 588
        || type == 397 || type == 108 || type == 1002 || type == 164
        || type == 303)
        return 1;
    if (type >= 133 && type <= 144)
        return 1;
    if (type >= 338 && type <= 341)
        return 1;
    if (type >= 776 && type <= 801)
        return 1;
    if (type >= 803 && type <= 810)
        return 1;
    if (type == 862 || type == 863 || type == 930)
        return 1;
    return 0;
}

static int grenade_family(int32_t type)
{
    /* Projectile.cs 34057 first arm. */
    return type == 30 || type == 397 || type == 517 || type == 681
        || type == 588 || type == 779 || type == 783 || type == 862
        || type == 863;
}

static int skip_default_gravity_type(int32_t type)
{
    /* Negation list in Projectile.cs 34057 second arm. */
    return type == 30 || type == 397 || type == 517 || type == 588
        || type == 779 || type == 783 || type == 862 || type == 863;
}

static int rocket_rot_type(int32_t type)
{
    /* Types that take a non-default rotation arm. Projectile.cs 34026-34080. */
    if (type == 338 || type == 339 || type == 340 || type == 341
        || type == 803 || type == 804 || type == 808 || type == 809
        || type == 810 || type == 805 || type == 806 || type == 807
        || type == 930)
        return 1;
    if (type == 134 || type == 137 || type == 140 || type == 143
        || type == 303 || type == 776 || type == 780 || type == 793
        || type == 796 || type == 799 || type == 784 || type == 787
        || type == 790)
        return 1;
    if (type == 135 || type == 138 || type == 141 || type == 144
        || type == 778 || type == 782 || type == 795 || type == 798
        || type == 801 || type == 786 || type == 789 || type == 792)
        return 1;
    if (type == 133 || type == 136 || type == 139 || type == 142
        || type == 777 || type == 781 || type == 794 || type == 797
        || type == 800 || type == 785 || type == 788 || type == 791)
        return 1;
    return 0;
}

static int fuse_dust_skip_type(int32_t type)
{
    /* Projectile.cs 33990 exclusion list before Next(2). */
    return type == 30 || type == 517 || type == 681 || type == 397
        || type == 519 || type == 588 || type == 779 || type == 783
        || type == 862 || type == 863;
}

static int sticky_type(int32_t type)
{
    /* Projectile.cs 33610. */
    return type == 37 || type == 397 || type == 470 || type == 519
        || type == 773 || type == 911;
}

void tr_projectile_resize(tr_tick_projectile_t *proj, int32_t nw, int32_t nh)
{
    /* Projectile.Resize. Projectile.cs 16596-16602. */
    float cx;
    float cy;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    proj->width = nw;
    proj->height = nh;
    proj->position.x = cx - (float)(nw / 2);
    proj->position.y = cy - (float)(nh / 2);
}

int tr_projectile_prepare_bomb_to_blow(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.PrepareBombToBlow. Projectile.cs 33513-33570. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "PrepareBombToBlow has no sim");
    proj->tile_collide = 0;
    if (proj->type < TR_PROJ_SETS_COUNT)
        proj->ai[1] = 0.0f;
    proj->alpha = 255;
    if (proj->type == 28 || proj->type == 37 || proj->type == 516
        || proj->type == 519) {
        tr_projectile_resize(proj, 128, 128);
        proj->damage = 100;
        proj->knock_back = 8.0f;
    } else if (proj->type == 773) {
        tr_projectile_resize(proj, 48, 96);
        proj->damage = 100;
        proj->knock_back = 8.0f;
    } else if (proj->type == 29 || proj->type == 470 || proj->type == 637) {
        tr_projectile_resize(proj, 250, 250);
        proj->damage = 250;
        proj->knock_back = 10.0f;
    } else if (proj->type == 30 || proj->type == 397 || proj->type == 517
               || proj->type == 588) {
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 8.0f;
    } else if ((proj->type >= 133 && proj->type <= 138) || proj->type == 338
               || proj->type == 339 || proj->type == 930) {
        /* Rockets I-II and Santank. Projectile.cs 33546-33549. */
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 8.0f;
    } else if ((proj->type >= 139 && proj->type <= 144) || proj->type == 340
               || proj->type == 341) {
        /* Rockets III-IV. Projectile.cs 33563-33566. */
        tr_projectile_resize(proj, 200, 200);
        proj->knock_back = 10.0f;
    } else if (proj->type == 681) {
        tr_projectile_resize(proj, 80, 80);
        proj->knock_back = 8.0f;
    } else if (proj->type == 779 || proj->type == 783 || proj->type == 862
               || proj->type == 863) {
        /* Projectile.cs 33542-33545. */
        tr_projectile_resize(proj, 48, 48);
        proj->knock_back = 8.0f;
    } else if (proj->type == 794 || proj->type == 797 || proj->type == 795
               || proj->type == 798 || proj->type == 793 || proj->type == 796
               || proj->type == 808) {
        /* Projectile.cs 33550-33553 (the C# lists 808 twice; 809 matches no arm). */
        tr_projectile_resize(proj, 250, 250);
        proj->knock_back = 12.0f;
    } else if (proj->type == 776 || proj->type == 780 || proj->type == 777
               || proj->type == 781 || proj->type == 778 || proj->type == 782
               || proj->type == 803 || proj->type == 804) {
        /* Projectile.cs 33554-33557. */
        tr_projectile_resize(proj, 128, 128);
        proj->knock_back = 12.0f;
    } else if ((proj->type >= 784 && proj->type <= 792) || proj->type == 805
               || proj->type == 806 || proj->type == 807 || (proj->type >= 799 && proj->type <= 801)
               || proj->type == 810 || (proj->type >= 903 && proj->type <= 906)
               || proj->type == 910 || proj->type == 911) {
        /* Liquid rockets and bombs. Projectile.cs 33558-33562. */
        if ((proj->type >= 903 && proj->type <= 906) || proj->type == 910 || proj->type == 911)
            proj->damage = 100;
        tr_projectile_resize(proj, 48, 48);
        proj->knock_back = 12.0f;
    } else if (proj->type == 108 || proj->type == 102 || proj->type == 164 || proj->type == 75
               || proj->type == 303 || proj->type == 1002 || proj->type == 809) {
        /* Projectile.cs 33513-33570. These match no resize arm. */
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PrepareBombToBlow type=%d Projectile.cs 33519",
                                (int)proj->type);
    }
    /* ProjectileLoader.PrepareBombToBlow is a no-op without mods. */
    return TR_TICK_OK;
}

static const float k_pi16 = (float)3.14159265358979323846;
static const float k_two_pi16 = (float)(3.14159265358979323846 * 2.0);

static float wrap_angle16(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi16 && angle <= k_pi16)
        return angle;
    angle = fmodf(angle, k_two_pi16);
    if (angle <= -k_pi16)
        return angle + k_two_pi16;
    if (angle > k_pi16)
        return angle - k_two_pi16;
    return angle;
}

static float angle_lerp16(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159; equal angles return cur unwrapped. */
    float angle, n;

    if (target < cur) {
        n = target + k_pi16 * 2.0f;
        angle = (n - cur > cur - target) ? cur + (target - cur) * amount
                                         : cur + (n - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        n = target - k_pi16 * 2.0f;
        angle = (target - cur > cur - n) ? cur + (n - cur) * amount
                                         : cur + (target - cur) * amount;
    }
    return wrap_angle16(angle);
}

static float angle_towards16(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1176. */
    float d;

    cur = wrap_angle16(cur);
    target = wrap_angle16(target);
    if (cur < target) {
        if (target - cur > k_pi16)
            cur += k_pi16 * 2.0f;
    } else if (cur - target > k_pi16) {
        cur -= k_pi16 * 2.0f;
    }
    d = target - cur;
    if (d > max_change)
        d = max_change;
    if (d < 0.0f - max_change)
        d = 0.0f - max_change;
    cur += d;
    return wrap_angle16(cur);
}

static tr_tick_vec2_t vnorm16(float x, float y)
{
    /* FNA Vector2.Normalize: 1f / (float)Math.Sqrt(x*x + y*y), then multiply. */
    tr_tick_vec2_t v;
    float inv = 1.0f / (float)sqrt((double)(x * x + y * y));

    v.x = x * inv;
    v.y = y * inv;
    return v;
}

static tr_tick_vec2_t rot_vec16(float f)
{
    /* Utils.ToRotationVector2. */
    tr_tick_vec2_t v;

    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static tr_tick_vec2_t rotated_by16(tr_tick_vec2_t v, double rad)
{
    /* Utils.RotatedBy about the origin. Utils.cs 966-975. */
    tr_tick_vec2_t r;
    float c = (float)cos(rad), sn = (float)sin(rad);

    r.x = 0.0f + (v.x * c - v.y * sn);
    r.y = 0.0f + (v.x * sn + v.y * c);
    return r;
}

static tr_tick_vec2_t next_circular16(tr_tick_sim_t *sim, float hw, float hh, uint32_t site)
{
    /* Utils.NextVector2Circular: NextVector2Unit() * (hw, hh) * NextFloat(). */
    tr_tick_vec2_t u = rot_vec16(0.0f + k_pi16 * 2.0f
                                 * (float)tr_rng_next_double(&sim->main_rand, site));
    float m = (float)tr_rng_next_double(&sim->main_rand, site);

    u.x = u.x * hw * m;
    u.y = u.y * hh * m;
    return u;
}

static tr_tick_vec2_t proj_center16(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;

    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t direction_to_owner16(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Entity.DirectionTo(player.Center) = Vector2.Normalize(dest - Center). */
    const tr_tick_player_t *pl = &sim->players[proj->owner];
    tr_tick_vec2_t c = proj_center16(proj);

    return vnorm16(pl->position.x + (float)(pl->width / 2) - c.x,
                   pl->position.y + (float)(pl->height / 2) - c.y);
}

void tr_projectile_scarab_dig_snap8(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                    int32_t *sx, int32_t *sy)
{
    /* Projectile.GetScarabBombDigDirectionSnap8. Projectile.cs 50622-50633. */
    tr_tick_vec2_t v = direction_to_owner16(sim, proj);

    *sx = !(v.x > 0.0f) ? 1 : -1;
    *sy = !(v.y > 0.0f) ? 1 : -1;
    if (fabsf(v.x) > fabsf(v.y) * 2.0f)
        *sy = 0;
    else if (fabsf(v.y) > fabsf(v.x) * 2.0f)
        *sx = 0;
}

static int dust_perfect16(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t type,
                          tr_tick_vec2_t vel, float scale, int32_t *ds)
{
    /* Dust.NewDustPerfect. Dust.cs 98-106. */
    int rc;

    *ds = 6000;
    rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, scale, ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *ds, "position", pos.x, pos.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *ds, "velocity", vel.x, vel.y);
    return rc;
}

static int scarab_stuck(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Scarab Bomb stuck to a tile. Projectile.cs 33667-33719. */
    const tr_tick_player_t *pl;
    tr_tick_vec2_t v2, vector2, c, pos, vel, circ;
    float num8, num9;
    int32_t ds, sx, sy;
    int flag2;
    int rc;

    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_016 773 owner Projectile.cs 33668");
    pl = &sim->players[proj->owner];
    v2 = direction_to_owner16(sim, proj);
    /* SafeNormalize(Vector2.UnitX * player.direction). Utils.cs. */
    if ((v2.x == 0.0f && v2.y == 0.0f) || isnan(v2.x) || isnan(v2.y)) {
        v2.x = 1.0f * (float)pl->direction;
        v2.y = 0.0f * (float)pl->direction;
    } else {
        v2 = vnorm16(v2.x, v2.y);
    }
    num8 = proj->rotation;
    num9 = (float)atan2((double)v2.y, (double)v2.x) + k_pi16 / 2.0f;
    proj->rotation = angle_lerp16(proj->rotation, num9, 0.2f);
    proj->rotation = angle_towards16(proj->rotation, num9, 0.05f);
    vector2 = rot_vec16(proj->rotation - k_pi16 / 2.0f);
    c = proj_center16(proj);

    if (tr_rng_next_max(&sim->main_rand, 3, 33675u) == 0) {
        pos.x = c.x + vector2.x * 10.0f;
        pos.y = c.y + vector2.y * 10.0f;
        circ = next_circular16(sim, 0.25f, 0.25f, 33676u);
        vel.x = vector2.x * 2.0f + circ.x;
        vel.y = vector2.y * 2.0f + circ.y;
        rc = dust_perfect16(sim, pos, 59, vel, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 33678u) == 0) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 0);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 33685u) == 0) {
        tr_projectile_scarab_dig_snap8(sim, proj, &sx, &sy);
        pos.x = c.x + vector2.x * -10.0f;
        pos.y = c.y + vector2.y * -10.0f;
        vel.x = (float)sx * 1.5f;
        vel.y = (float)sy * 1.5f;
        rc = dust_perfect16(sim, pos, 59, vel, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 15, 33690u) == 0) {
        pos.x = c.x + vector2.x * 10.0f;
        pos.y = c.y + vector2.y * 10.0f;
        circ = next_circular16(sim, 0.25f, 0.25f, 33691u);
        vel.x = vector2.x * 3.0f + circ.x;
        vel.y = vector2.y * 3.0f + circ.y;
        rc = dust_perfect16(sim, pos, 88, vel, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 33693u) == 0) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    flag2 = tr_rng_next_max(&sim->main_rand, 30, 33697u) == 0;
    if (num8 != proj->rotation && tr_rng_next_max(&sim->main_rand, 40, 33698u) == 0)
        flag2 = 1;
    if (flag2) {
        float num10 = k_pi16 * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 33702u);
        float num11;

        for (num11 = 0.0f; num11 < 1.0f; num11 += 1.0f / 7.0f) {
            tr_tick_vec2_t sp = rot_vec16(num11 * (k_pi16 * 2.0f) + num10);

            sp.x *= 1.0f;
            sp.y *= 0.3f;
            sp = rotated_by16(sp, (double)num9);
            pos.x = c.x + sp.x + vector2.x * 8.0f;
            pos.y = c.y + sp.y + vector2.y * 8.0f;
            vel.x = vector2.x * 3.0f + sp.x;
            vel.y = vector2.y * 3.0f + sp.y;
            rc = dust_perfect16(sim, pos, 59, vel, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.6f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (++proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        if (++proj->frame >= 4)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}

static void safe_norm(float x, float y, float *ox, float *oy)
{
    /* Vector2.SafeNormalize(Vector2.Zero). Utils.cs; FNA Normalize. */
    float inv;

    *ox = 0.0f;
    *oy = 0.0f;
    if ((x == 0.0f && y == 0.0f) || isnan(x) || isnan(y))
        return;
    inv = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * inv;
    *oy = y * inv;
}

static void set_center16(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter: int half size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static int sticky_branch(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *flag)
{
    const tr_world_t *w;
    int32_t num3, num4, num5, num6, j, k;
    float vx, vy;

    /* Projectile.cs 33609-33657. try/catch: OOB is skipped. */
    *flag = 0;
    if (!sticky_type(proj->type))
        return TR_TICK_OK;
    w = &sim->ck->world;
    num3 = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
    num4 = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
    num5 = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
    num6 = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_x)
        num4 = sim->world.max_tiles_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > sim->world.max_tiles_y)
        num6 = sim->world.max_tiles_y;
    for (j = num3; j < num4; j++) {
        for (k = num5; k < num6; k++) {
            uint16_t t;
            if (!tile_nactive_at(w, j, k))
                continue;
            t = tile_type_at(w, j, k);
            if (!tr_tile_sets_main_tile_solid((int32_t)t)
                || tr_tile_sets_main_tile_solid_top((int32_t)t))
                continue;
            vx = (float)(j * 16);
            vy = (float)(k * 16);
            if (!(proj->position.x + (float)proj->width - 4.0f > vx)
                || !(proj->position.x + 4.0f < vx + 16.0f)
                || !(proj->position.y + (float)proj->height - 4.0f > vy)
                || !(proj->position.y + 4.0f < vy + 16.0f))
                continue;
            if (proj->type == 911 && proj->owner == sim->world.my_player
                && proj->local_ai[0] == 0.0f) {
                /* Projectile.cs 33639-33647: back off 4 from a tile centre
                 * closer than 12. */
                float cx = proj->position.x + (float)(proj->width / 2);
                float cy = proj->position.y + (float)(proj->height / 2);
                float ddx = cx - (vx + 8.0f), ddy = cy - (vy + 8.0f);

                if ((float)sqrt((double)(ddx * ddx + ddy * ddy)) < 12.0f) {
                    float nx = 0.0f, ny = 0.0f;

                    safe_norm(proj->velocity.x, proj->velocity.y, &nx, &ny);
                    set_center16(proj, cx + nx * -4.0f, cy + ny * -4.0f);
                }
                proj->local_ai[0] = 1.0f;
                proj->net_update = 1;
            }
            proj->velocity.x = 0.0f;
            proj->velocity.y = -0.2f;
            *flag = 1;
        }
    }
    if (*flag && proj->type == 911) {
        /* Projectile.cs 33659-33665. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t px = tr_f32_to_i32(cx) >> 4, py = tr_f32_to_i32(cy) >> 4;

        if (tile_nactive_at(w, px, py)
            && tr_tile_sets_main_tile_solid((int32_t)tile_type_at(w, px, py))
            && !tr_tile_sets_main_tile_solid_top((int32_t)tile_type_at(w, px, py))) {
            float nx = 0.0f, ny = 0.0f;

            safe_norm((float)(px * 16 + 8) - cx, (float)(py * 16 + 8) - cy, &nx, &ny);
            set_center16(proj, cx + nx * -4.0f, cy + ny * -4.0f);
        }
    }
    return TR_TICK_OK;
}


static void rot_by(float x, float y, float rot, float *ox, float *oy)
{
    /* Utils.RotatedBy (Utils.cs 966-975) about the origin: cos and sin are
     * cast to float and the rotation runs in float. */
    float c = (float)cos((double)rot);
    float s = (float)sin((double)rot);
    float vx = x - 0.0f;
    float vy = y - 0.0f;
    float rx = 0.0f;
    float ry = 0.0f;
    rx += vx * c - vy * s;
    ry += vx * s + vy * c;
    *ox = rx;
    *oy = ry;
}


static int32_t dust_water(const tr_tick_sim_t *sim);

static int32_t fuse_flame_type(const tr_tick_sim_t *sim, int32_t type)
{
    /* num29. Projectile.cs 33997-34010. */
    if (type == 773)
        return 59;
    if (type == 903)
        return dust_water(sim);
    if (type == 904)
        return 35;
    if (type == 905)
        return 152;
    if (type == 910 || type == 911)
        return 0;
    return 6;
}

static int fuse_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33990-34016 (critters lane: real Dust.NewDust; off-screen
     * returns the dummy 6000, which takes the field writes). */
    int32_t ds;
    int rc;
    float cx, cy, ox, oy;

    if (fuse_dust_skip_type(proj->type))
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 2, 33990u) != 0)
        return TR_TICK_OK;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 0.1f + (float)tr_rng_next_max(&sim->main_rand, 5, 33992u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                 1.5f + (float)tr_rng_next_max(&sim->main_rand, 5, 33993u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    rot_by(0.0f, (float)(-(proj->height / 2)), proj->rotation, &ox, &oy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ox * 1.1f, cy + oy * 1.1f);
    if (rc != TR_TICK_OK)
        return rc;
    ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         fuse_flame_type(sim, proj->type), 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                         &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 1.0f + (float)tr_rng_next_max(&sim->main_rand, 5, 34013u) * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    rot_by(0.0f, (float)(-(proj->height / 2) - 6), proj->rotation, &ox, &oy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ox * 1.1f, cy + oy * 1.1f);
    return rc;
}

static int32_t dust_water(const tr_tick_sim_t *sim)
{
    /* Dust.dustWater Dust.cs 375-404 (no modded water styles). */
    switch (sim->world.water_style) {
    case 2: return 98;
    case 3: return 99;
    case 4: return 100;
    case 5: return 101;
    case 6: return 102;
    case 7: return 103;
    case 8: return 104;
    case 9: return 105;
    case 10: return 123;
    case 12: return 288;
    default: return 33;
    }
}

static int32_t smoke_dust_type(tr_tick_sim_t *sim, int32_t type)
{
    /* num13. Projectile.cs 33741-33749: the Next(3) draws run every tick. */
    if (type == 776 || type == 780 || type == 803 || type == 804)
        return 228;
    if (type == 784 || type == 805)
        return tr_rng_next_max(&sim->main_rand, 3, 33745u) == 0 ? 6 : dust_water(sim);
    if (type == 787 || type == 806)
        return tr_rng_next_max(&sim->main_rand, 3, 33747u) == 0 ? 6 : 35;
    if (type == 790 || type == 807)
        return tr_rng_next_max(&sim->main_rand, 3, 33749u) == 0 ? 6 : 152;
    return 6;
}

static int smoke_type_fix(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t ds)
{
    /* Main.dust[n].type 152 / 35 / dustWater: scale and velocity tweak.
     * Projectile.cs 33826-33837, 33913-33924. The dummy 6000 keeps whatever
     * type it last had. */
    tr_ck_value_t *o = tr_npc_dust_obj(sim, ds);
    tr_ck_value_t *t = o ? tr_ck_obj_field_fast(o, "type") : NULL;
    int32_t dt;
    float mul;
    int rc;

    if (!t || t->kind != TR_CK_KIND_I32)
        return TR_TICK_OK;
    dt = t->u.i32;
    if (dt == 152 || dt == 35)
        mul = 0.5f;
    else if (dt == dust_water(sim))
        mul = 0.65f;
    else
        return TR_TICK_OK;
    rc = tr_npc_dust_scale_mul(sim, ds, mul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f);
    return rc;
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh, uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float ang = (float)3.14159265358979323846 * 2.0f
        * (float)tr_rng_next_double(&sim->main_rand, site);
    float mag = (float)tr_rng_next_double(&sim->main_rand, site);
    tr_tick_vec2_t v;

    v.x = (float)cos((double)ang) * hw * mag;
    v.y = (float)sin((double)ang) * hh * mag;
    return v;
}

static int perfect_copy(tr_tick_sim_t *sim, int32_t src, float scale_add, int32_t *out)
{
    /* Dust.NewDustPerfect(d.position, d.type, d.velocity, d.alpha, d.color,
     * d.scale + scale_add). Dust.cs 98-105. */
    tr_ck_value_t *o = tr_npc_dust_obj(sim, src);
    tr_ck_value_t *f;
    float px = 0.0f, py = 0.0f, vx = 0.0f, vy = 0.0f, sc = 1.0f;
    int32_t type = 0, alpha = 0;
    uint8_t c[4] = { 0, 0, 0, 0 };
    int rc;

    if (!o)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)src);
    rc = tr_npc_dust_get_vec2(sim, src, "position", &px, &py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, src, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    f = tr_ck_obj_field_fast(o, "type");
    if (f && f->kind == TR_CK_KIND_I32)
        type = f->u.i32;
    f = tr_ck_obj_field_fast(o, "alpha");
    if (f && f->kind == TR_CK_KIND_I32)
        alpha = f->u.i32;
    f = tr_ck_obj_field_fast(o, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        sc = f->u.f32;
    f = tr_ck_obj_field_fast(o, "color");
    if (f && f->kind == TR_CK_KIND_COLOR) {
        c[0] = f->u.color.r;
        c[1] = f->u.color.g;
        c[2] = f->u.color.b;
        c[3] = f->u.color.a;
    }
    *out = 6000;
    rc = tr_npc_dust_new(sim, px, py, 0, 0, type, 0.0f, 0.0f, alpha, c[0], c[1], c[2], c[3],
                         sc + scale_add, out);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "position", px, py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "velocity", vx, vy);
    return rc;
}

static int sparkle_pair(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t ds,
                        float scale_add, uint32_t site)
{
    /* Projectile.cs 33839-33851 / 33926-33938: two NewDustPerfect copies
     * when the dust is not the 6000 dummy. */
    int32_t d2;
    tr_tick_vec2_t v;
    float a;
    int rc;

    if (ds == 6000)
        return TR_TICK_OK;
    rc = perfect_copy(sim, ds, scale_add, &d2);
    if (rc != TR_TICK_OK)
        return rc;
    v = next_vector2_circular(sim, 3.0f, 3.0f, site);
    rc = tr_npc_dust_set_vec2(sim, d2, "velocity", v.x, v.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, d2, "noGravity", 1);
    if (rc != TR_TICK_OK || d2 == 6000)
        return rc;
    ds = d2;
    rc = perfect_copy(sim, ds, scale_add, &d2);
    if (rc != TR_TICK_OK)
        return rc;
    a = (float)3.14159265358979323846 * 2.0f * ((float)proj->time_left / 20.0f);
    rc = tr_npc_dust_set_vec2(sim, d2, "velocity", (float)cos((double)a) * 3.0f,
                              (float)sin((double)a) * 3.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, d2, "noGravity", 1);
    return rc;
}

static int rocket_group(int32_t type)
{
    /* Classic launcher rockets. 1: rockets (134/137/140/143), 2: grenades
     * (133/136/139/142), 3: mines (135/138/141/144). Projectile.cs 33914-33988. */
    if (type == 134 || type == 137 || type == 140 || type == 143 || type == 303 || type == 776
        || type == 780 || type == 793 || type == 796 || type == 799 || type == 784
        || type == 787 || type == 790)
        return 1;
    if (type == 133 || type == 136 || type == 139 || type == 142 || type == 777 || type == 781
        || type == 794 || type == 797 || type == 800 || type == 785 || type == 788
        || type == 791)
        return 2;
    if (type == 135 || type == 138 || type == 141 || type == 144 || type == 778 || type == 782
        || type == 795 || type == 798 || type == 801 || type == 786 || type == 789
        || type == 792)
        return 3;
    return 0;
}

static int rocket_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t num13)
{
    /* Projectile.cs 33899-33968. */
    int n, rc;

    if (fabsf(proj->velocity.x) >= 8.0f || fabsf(proj->velocity.y) >= 8.0f) {
        for (n = 0; n < 2; n++) {
            float o23 = 0.0f, o24 = 0.0f, bx, by;
            int32_t ds = 6000;

            if (n == 1) {
                o23 = proj->velocity.x * 0.5f;
                o24 = proj->velocity.y * 0.5f;
            }
            bx = proj->position.x + 3.0f + o23 - proj->velocity.x * 0.5f;
            by = proj->position.y + 3.0f + o24 - proj->velocity.y * 0.5f;
            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, num13, 0.0f,
                                 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds,
                                           2.0f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                         33926u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = smoke_type_fix(sim, proj, ds);
            if (rc == TR_TICK_OK && (proj->type == 793 || proj->type == 796))
                rc = sparkle_pair(sim, proj, ds, 0.0f, 33928u);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, 31, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         1.0f + (float)tr_rng_next_max(&sim->main_rand, 5,
                                                                       33961u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.05f, 0.05f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (fabsf(proj->velocity.x) < 15.0f && fabsf(proj->velocity.y) < 15.0f) {
        proj->velocity.x *= 1.1f;
        proj->velocity.y *= 1.1f;
    }
    return TR_TICK_OK;
}

static int grenade_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33970-33975. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_mul(sim, ds,
                                   1.0f + (float)tr_rng_next_max(&sim->main_rand, 10, 33972u)
                                   * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return rc;
}

static int mine_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33977-33988. */
    int32_t ds = 6000;
    int rc;

    if ((double)proj->velocity.x > -0.2 && (double)proj->velocity.x < 0.2
        && (double)proj->velocity.y > -0.2 && (double)proj->velocity.y < 0.2) {
        proj->alpha += 2;
        if (proj->alpha > 200)
            proj->alpha = 200;
        return TR_TICK_OK;
    }
    proj->alpha = 0;
    rc = tr_npc_dust_new(sim, proj->position.x + 3.0f - proj->velocity.x * 0.5f,
                         proj->position.y + 3.0f - proj->velocity.y * 0.5f, proj->width - 8,
                         proj->height - 8, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_mul(sim, ds,
                                   1.6f + (float)tr_rng_next_max(&sim->main_rand, 5, 33984u)
                                   * 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.05f, 0.05f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return rc;
}

static int cluster_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33970-33986. NewDustDirect speeds (0 - v) / 10f are
     * (0 - v) * (1 / 10f); velocity is overwritten, so the NaN guard is moot. */
    int rc;
    int k;

    for (k = 0; k < 2; k++) {
        int32_t ds = 6000;

        if (tr_rng_next_max(&sim->main_rand, k == 0 ? 25 : 5, k == 0 ? 33971u : 33978u) != 0)
            continue;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, k == 0 ? 228 : 31,
                             (0.0f - proj->velocity.x) * (1.0f / 10.0f),
                             (0.0f - proj->velocity.y) * (1.0f / 10.0f), 100, 0, 0, 0, 0, 1.0f,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->frame_counter == 0) {
        proj->frame_counter = 1;
        proj->frame = tr_rng_next_max(&sim->main_rand, 4, 33985u);
    }
    return TR_TICK_OK;
}

static int rocket_homing(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t num13)
{
    /* Homing rockets (Snowman Cannon 338-341, 803-810, Santank 930).
     * Projectile.cs 33799-33912. */
    float x, y, num18 = proj->type == 930 ? 650.0f : 600.0f,
        num22 = proj->type == 930 ? 12.0f : 16.0f, tx, ty, len;
    int flag3 = 0, l;
    int32_t m;
    int rc;

    proj->local_ai[1] += 1.0f;
    if (proj->local_ai[1] > 6.0f) {
        proj->alpha = 0;
    } else {
        proj->alpha = (int32_t)(255.0f - 42.0f * proj->local_ai[1]) + 100;
        if (proj->alpha > 255)
            proj->alpha = 255;
    }
    for (l = 0; l < 2; l++) {
        float num14 = 0.0f, num15 = 0.0f;
        float bx, by;

        if (l == 1) {
            num14 = proj->velocity.x * 0.5f;
            num15 = proj->velocity.y * 0.5f;
        }
        if (!(proj->local_ai[1] > 9.0f))
            continue;
        bx = proj->position.x + 3.0f + num14 - proj->velocity.x * 0.5f;
        by = proj->position.y + 3.0f + num15 - proj->velocity.y * 0.5f;
        if (tr_rng_next_max(&sim->main_rand, 2, 33818u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, num13, 0.0f,
                                 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds,
                                           1.4f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                         33820u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = smoke_type_fix(sim, proj, ds);
            if (rc == TR_TICK_OK && (proj->type == 808 || proj->type == 809))
                rc = sparkle_pair(sim, proj, ds, 0.5f, 33841u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 33852u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, 31, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 0.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         0.5f + (float)tr_rng_next_max(&sim->main_rand, 5,
                                                                       33854u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.05f, 0.05f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    x = proj->position.x;
    y = proj->position.y;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 30.0f) {
        tr_collision_query_t cq;

        proj->ai[0] = 30.0f;
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (m = 0; m < 200 && m < sim->npc_count; m++) {
            const tr_tick_npc_t *n = &sim->npcs[m];
            float num19, num20, num21;

            /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
            if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                  && !n->friendly && !n->immortal))
                continue;
            num19 = n->position.x + (float)(n->width / 2);
            num20 = n->position.y + (float)(n->height / 2);
            num21 = fabsf(proj->position.x + (float)(proj->width / 2) - num19)
                + fabsf(proj->position.y + (float)(proj->height / 2) - num20);
            if (num21 < num18
                && tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                        proj->height, n->position.x, n->position.y, n->width,
                                        n->height)) {
                num18 = num21;
                x = num19;
                y = num20;
                flag3 = 1;
            }
        }
    }
    if (!flag3) {
        x = proj->position.x + (float)(proj->width / 2) + proj->velocity.x * 100.0f;
        y = proj->position.y + (float)(proj->height / 2) + proj->velocity.y * 100.0f;
    }
    /* (target - Center).SafeNormalize(-Vector2.UnitY) * num22, then
     * Vector2.Lerp(velocity, value2, 1f / 12f). */
    tx = x - (proj->position.x + (float)(proj->width / 2));
    ty = y - (proj->position.y + (float)(proj->height / 2));
    if (tx == 0.0f && ty == 0.0f) {
        tx = 0.0f;
        ty = -1.0f;
    } else {
        float inv;

        len = (float)sqrt((double)(tx * tx + ty * ty));
        inv = 1.0f / len;
        tx *= inv;
        ty *= inv;
        if (isnan(tx) || isnan(ty)) {
            tx = 0.0f;
            ty = -1.0f;
        }
    }
    tx *= num22;
    ty *= num22;
    proj->velocity.x = proj->velocity.x + (tx - proj->velocity.x) * (1.0f / 12.0f);
    proj->velocity.y = proj->velocity.y + (ty - proj->velocity.y) * (1.0f / 12.0f);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_016(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag = 0;
    int rc;
    int32_t num13 = 6;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_016 has no sim");
    if (!tr_projectile_style16_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 type=%d Projectile.cs 33572",
                                (int)proj->type);
    }

    /* Projectile.cs 33574-33575. Liquid rockets and bombs fuse out in water. */
    if (proj->wet
        && (proj->type == 799 || proj->type == 800 || proj->type == 801 || proj->type == 810
            || proj->type == 906 || proj->type == 784 || proj->type == 785 || proj->type == 786
            || proj->type == 805 || proj->type == 903 || proj->type == 787 || proj->type == 788
            || proj->type == 789 || proj->type == 806 || proj->type == 904 || proj->type == 790
            || proj->type == 791 || proj->type == 792 || proj->type == 807 || proj->type == 905))
        proj->time_left = 1;
    /* Projectile.cs 33577-33581. Types 108/164/1002 increment ai[0] then
     * maybe Kill. Kill does not return from AI_016. */
    if (proj->type == 108 || proj->type == 164 || proj->type == 1002) {
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 3.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 102) {
        /* Prime's bomb dies on platforms and planter boxes. Projectile.cs
         * 33583-33592 (critters lane). Center uses (float)(width / 2). */
        const tr_world_t *w = &sim->ck->world;
        int32_t tx = tr_f32_to_i32((proj->position.x + (float)(proj->width / 2)) / 16.0f);
        int32_t ty = tr_f32_to_i32((proj->position.y + (float)(proj->height / 2)) / 16.0f);
        if (tx >= 0 && ty >= 0 && tx < sim->world.max_tiles_x && ty < sim->world.max_tiles_y
            && (w->state[tr_tile_id(w, tx, ty)].bits & TR_STATE_ACTIVE) != 0) {
            /* tile.active(), actuated or not. */
            uint16_t t = tile_type_at(w, tx, ty);
            if (tr_tile_sets_platforms((int32_t)t) || t == 380)
                return tr_projectile_kill(sim, proj);
        }
    }

    if (proj->type == 75) {
        /* Happy Grenade. Projectile.cs 33595-33607: any live player within 40
         * of the Center pops it. Sound is presentation. */
        int32_t i;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
            const tr_tick_player_t *pl = &sim->players[i];
            float dx, dy;

            if (!pl->active || pl->dead || pl->ghost)
                continue;
            dx = cx - (pl->position.x + (float)(pl->width / 2));
            dy = cy - (pl->position.y + (float)(pl->height / 2));
            if ((float)sqrt((double)(dx * dx + dy * dy)) < 40.0f)
                return tr_projectile_kill(sim, proj);
        }
    }

    rc = sticky_branch(sim, proj, &flag);
    if (rc != TR_TICK_OK)
        return rc;
    if (flag && proj->type == 773) {
        rc = scarab_stuck(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 519) {
        /* Bomb Fish fuse frames. Projectile.cs 33721-33735. */
        float num12;

        proj->local_ai[1] += 1.0f;
        num12 = 180.0f - proj->local_ai[1];
        if (num12 < 0.0f)
            num12 = 0.0f;
        proj->frame_counter++;
        if (num12 < 15.0f)
            proj->frame_counter++;
        if ((float)proj->frame_counter >= (num12 / 10.0f + 6.0f) / 2.0f) {
            proj->frame++;
            proj->frame_counter = 0;
            if (proj->frame >= tr_proj_sets_main_proj_frames(proj->type))
                proj->frame = 0;
        }
    }

    if (proj->type == 681 && proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f; /* Projectile.cs 33738. */
    num13 = smoke_dust_type(sim, proj->type);

    if (proj->type == 102) {
        /* Projectile.cs 33751-33781 (critters lane). Sound is presentation. */
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 1)
            proj->frame = 0;
        if (proj->velocity.y == 0.0f) {
            proj->position.x += (float)(proj->width / 2);
            proj->position.y += (float)(proj->height / 2);
            proj->width = 128;
            proj->height = 128;
            proj->position.x -= (float)(proj->width / 2);
            proj->position.y -= (float)(proj->height / 2);
            proj->damage = 40;
            proj->knock_back = 8.0f;
            proj->time_left = 3;
            proj->net_update = 1;
        }
    }

    if (proj->type == 303 && proj->time_left <= 3 && proj->hostile) {
        /* Projectile.cs 33783-33790. */
        proj->position.x += (float)(proj->width / 2);
        proj->position.y += (float)(proj->height / 2);
        proj->width = 128;
        proj->height = 128;
        proj->position.x -= (float)(proj->width / 2);
        proj->position.y -= (float)(proj->height / 2);
    }

    /* Projectile.cs 33792-33793. */
    if (proj->owner == sim->world.my_player && proj->time_left <= 3) {
        rc = tr_projectile_prepare_bomb_to_blow(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        if (!keep_damage_type(proj->type))
            proj->damage = 0;
        /* Projectile.cs 33799-33989. Rocket/smoke arms. */
        if (proj->type == 930 || (proj->type >= 338 && proj->type <= 341)
            || (proj->type >= 803 && proj->type <= 810))
            rc = rocket_homing(sim, proj, num13);
        else if (rocket_group(proj->type) == 1)
            rc = rocket_trail(sim, proj, num13);
        else if (rocket_group(proj->type) == 2)
            rc = grenade_trail(sim, proj);
        else if (rocket_group(proj->type) == 3)
            rc = mine_trail(sim, proj);
        else if (proj->type == 779 || proj->type == 783 || proj->type == 862
                 || proj->type == 863)
            rc = cluster_trail(sim, proj);
        else
            rc = fuse_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->type == 681) {
            /* Projectile.cs 34017-34022: NewDustDirect on the returned slot. */
            int32_t ds = 6000;
            float ox, oy;
            int sx = proj->velocity.x > 0.0f ? 1 : proj->velocity.x < 0.0f ? -1 : 0;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + (float)tr_rng_next_max(&sim->main_rand, 5,
                                                                       34019u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            rot_by((float)(6 * sx), (float)(-(proj->height / 2) - 6), proj->rotation, &ox, &oy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          proj->position.x + (float)(proj->width / 2) + ox * 1.1f,
                                          proj->position.y + (float)(proj->height / 2) + oy * 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 34025. */
    proj->ai[0] += 1.0f;

    if (proj->type == 930 || (proj->type >= 338 && proj->type <= 341)
        || (proj->type >= 803 && proj->type <= 810)) {
        /* Projectile.cs 34026-34035. */
        if (proj->velocity.x < 0.0f) {
            proj->sprite_direction = -1;
            proj->rotation = (float)atan2((double)(0.0f - proj->velocity.y),
                                          (double)(0.0f - proj->velocity.x)) - 1.57f;
        } else {
            proj->sprite_direction = 1;
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 1.57f;
        }
        return TR_TICK_OK;
    }
    if (rocket_group(proj->type) == 1) {
        /* Projectile.cs 34037-34040. No default spin for rockets. */
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f)
            proj->rotation = (float)atan2((double)proj->velocity.y,
                                          (double)proj->velocity.x) + 1.57f;
        return TR_TICK_OK;
    }
    if (rocket_group(proj->type) == 3) {
        /* Projectile.cs 34041-34050. */
        proj->velocity.y += 0.2f;
        proj->velocity.x *= 0.97f;
        proj->velocity.y *= 0.97f;
        if ((double)proj->velocity.x > -0.1 && (double)proj->velocity.x < 0.1)
            proj->velocity.x = 0.0f;
        if ((double)proj->velocity.y > -0.1 && (double)proj->velocity.y < 0.1)
            proj->velocity.y = 0.0f;
        proj->rotation += proj->velocity.x * 0.1f;
        return TR_TICK_OK;
    }
    if (rocket_group(proj->type) == 2) {
        /* Projectile.cs 34051-34056. */
        if (proj->ai[0] > 15.0f) {
            if (proj->velocity.y == 0.0f)
                proj->velocity.x *= 0.95f;
            proj->velocity.y += 0.2f;
        }
        proj->rotation += proj->velocity.x * 0.1f;
        return TR_TICK_OK;
    }
    if (rocket_rot_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 rotation type=%d Projectile.cs 34026",
                                (int)proj->type);
    }

    /* Projectile.cs 34057-34075. Default bomb/grenade gravity. */
    if ((grenade_family(proj->type) && proj->ai[0] > 10.0f)
        || (!skip_default_gravity_type(proj->type) && proj->ai[0] > 5.0f)) {
        proj->ai[0] = 10.0f;
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if (proj->type == 29 || proj->type == 470 || proj->type == 637)
                proj->velocity.x *= 0.99f;
            if ((double)proj->velocity.x > -0.01
                && (double)proj->velocity.x < 0.01) {
                proj->velocity.x = 0.0f;
                proj->net_update = 1;
            }
        }
        proj->velocity.y += 0.2f;
        if (proj->type == 911) {
            /* MathHelper.Clamp(v, -8, 8). Projectile.cs 34071-34074. */
            if (proj->velocity.x > 8.0f)
                proj->velocity.x = 8.0f;
            if (proj->velocity.x < -8.0f)
                proj->velocity.x = -8.0f;
            if (proj->velocity.y > 8.0f)
                proj->velocity.y = 8.0f;
            if (proj->velocity.y < -8.0f)
                proj->velocity.y = -8.0f;
        }
    }

    /* Projectile.cs 34077-34080. Default spin. */
    if (proj->type == 519)
        proj->rotation += proj->velocity.x * 0.06f;
    else if (proj->type != 134 && proj->type != 137 && proj->type != 140
        && proj->type != 143 && proj->type != 303
        && (proj->type < 338 || proj->type > 341) && proj->type != 776
        && proj->type != 780 && proj->type != 793 && proj->type != 796
        && proj->type != 799 && proj->type != 784 && proj->type != 787
        && proj->type != 790 && proj->type != 803 && proj->type != 804
        && proj->type != 808 && proj->type != 809 && proj->type != 810
        && proj->type != 805 && proj->type != 806 && proj->type != 807
        && proj->type != 930)
        proj->rotation += proj->velocity.x * 0.1f;
    return TR_TICK_OK;
}
