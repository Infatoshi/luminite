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
    164, 338, 339, 340, 341, 397, 470, 516, 517, 519, 588, 637, 681, 773, 930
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
    } else if (proj->type == 108 || proj->type == 102 || proj->type == 164) {
        /* Projectile.cs 33513-33570. Types 108, 102 and 164 match no resize arm. */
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

static int sticky_branch(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int *flag)
{
    const tr_world_t *w;
    int32_t num3, num4, num5, num6, j, k;
    float vx, vy;

    /* Projectile.cs 33609-33657. try/catch: OOB is skipped. */
    *flag = 0;
    if (!sticky_type(proj->type))
        return TR_TICK_OK;
    /* 911 adds the dig-in arm at Projectile.cs 33639-33665. */
    if (proj->type == 911)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 sticky type=%d Projectile.cs 33610",
                                (int)proj->type);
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
            proj->velocity.x = 0.0f;
            proj->velocity.y = -0.2f;
            *flag = 1;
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
    if (proj->type == 903 || proj->type == 904
        || proj->type == 905 || proj->type == 910 || proj->type == 911)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 fuse dust type=%d Projectile.cs 33997",
                                (int)proj->type);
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
                         proj->type == 773 ? 59 : 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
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

static int rocket_group(int32_t type)
{
    /* Classic launcher rockets. 1: rockets (134/137/140/143), 2: grenades
     * (133/136/139/142), 3: mines (135/138/141/144). Projectile.cs 33914-33988. */
    if (type == 134 || type == 137 || type == 140 || type == 143)
        return 1;
    if (type == 133 || type == 136 || type == 139 || type == 142)
        return 2;
    if (type == 135 || type == 138 || type == 141 || type == 144)
        return 3;
    return 0;
}

static int rocket_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33914-33968 (num13 = 6). */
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
            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, 6, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds,
                                           2.0f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                         33926u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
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

static int rocket_homing(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Homing rockets (Snowman Cannon 338-341, Santank 930). Projectile.cs
     * 33799-33912; num13 is 6. */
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

            rc = tr_npc_dust_new(sim, bx, by, proj->width - 8, proj->height - 8, 6, 0.0f, 0.0f,
                                 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds,
                                           1.4f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                         33820u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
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

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_016 has no sim");
    if (!tr_projectile_style16_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_016 type=%d Projectile.cs 33572",
                                (int)proj->type);
    }

    /* Projectile.cs 33574. Firework wet fuse. Supported types skip. */
    /* Projectile.cs 33577-33581. Type 108 increments ai[0] then maybe Kill.
     * Kill does not return from AI_016. */
    if (proj->type == 108 || proj->type == 164) {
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

    /* Projectile.cs 33792-33793. */
    if (proj->owner == sim->world.my_player && proj->time_left <= 3) {
        rc = tr_projectile_prepare_bomb_to_blow(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        if (!keep_damage_type(proj->type))
            proj->damage = 0;
        /* Projectile.cs 33799-33989. Rocket/smoke arms. */
        if (proj->type == 930 || (proj->type >= 338 && proj->type <= 341))
            rc = rocket_homing(sim, proj);
        else if (rocket_group(proj->type) == 1)
            rc = rocket_trail(sim, proj);
        else if (rocket_group(proj->type) == 2)
            rc = grenade_trail(sim, proj);
        else if (rocket_group(proj->type) == 3)
            rc = mine_trail(sim, proj);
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

    if (proj->type == 930 || (proj->type >= 338 && proj->type <= 341)) {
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
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_016 type=911 clamp Projectile.cs 34071");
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
