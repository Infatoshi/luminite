/* Exact port of Projectile.VanillaAI aiStyle 165 (whips).
 * Oracle: Projectile.cs 28729-28730 dispatch and AI_165_Whip at 34159-34368.
 * DefaultToWhip at Projectile.cs 9089-9105 sets aiStyle 165. IsAWhip
 * (ProjectileID.cs 46) is 841, 847, 848, 849, 912, 913, 914, 915, 952.
 * Unknown types fail closed. SoundEngine is skipped under Main.dedServ.
 * Spawned fixtures set noEnchantmentVisuals, so UpdateEnchantmentVisuals
 * does not run. CutTiles (Projectile.cs 12060-12067) fills
 * WhipPointsForCollision via FillWhipControlPoints (34370-34420).
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/light.h"
#include "terraria/player/player.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
#include "terraria/tick_sim.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum { k_whip_pts_cap = 64 };

static const int32_t k_style165_types[] = {
    841, 847, 848, 849, 912, 913, 914, 915, 952
};

/* Per-sim pool 24 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */

int tr_projectile_style165_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style165_types) / sizeof(k_style165_types[0]); i++) {
        if (k_style165_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 34162. */
    return (float)3.14159265358979323846;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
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
    return (t - from) / (to - from);
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs. */
    return a + (b - a) * t;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static tr_tick_vec2_t to_rot_vec2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians,
                                    tr_tick_vec2_t center)
{
    /* Utils.RotatedBy. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t v;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    v.x = p.x - center.x;
    v.y = p.y - center.y;
    r.x = center.x + (v.x * c - v.y * s); /* result.X += ... */
    r.y = center.y + (v.x * s + v.y * c);
    return r;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: true). Player.cs 2941-2965 (player-full's helper:
     * fullRotation and the mount offsets; sleeping / sitting fail closed). */
    int rc = tr_player_rotated_relative_point(sim, pl, &pos.x, &pos.y, 1);

    if (rc != TR_TICK_OK)
        return rc;
    *out = pos;
    return TR_TICK_OK;
}

static int get_player_arm_position(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                   tr_tick_vec2_t *out)
{
    /* Main.GetPlayerArmPosition. Main.cs 31411-31428. */
    int32_t idx;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t pos;
    int rc;

    if (pl->body_frame.y < 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GetPlayerArmPosition bodyFrame.Y Main.cs 31414");
    }
    idx = pl->body_frame.y / 56;
    if (idx < 0 || idx >= 20) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetPlayerArmPosition idx=%d Main.cs 31414",
                                (int)idx);
    }
    vector = sim->world.offsets_player_onhand[idx];
    vector.x *= 2.0f;
    vector.y *= 2.0f;
    if (pl->direction != 1)
        vector.x = (float)pl->body_frame.w - vector.x;
    if (pl->grav_dir != 1.0f)
        vector.y = (float)pl->body_frame.h - vector.y;
    vector.x -= (float)(pl->body_frame.w - pl->width) / 2.0f;
    vector.y -= (float)(pl->body_frame.h - 42) / 2.0f;
    rc = tr_player_mounted_center(sim, pl, &mounted.x, &mounted.y);
    if (rc != TR_TICK_OK)
        return rc;
    pos.x = mounted.x - 20.0f / 2.0f + vector.x;
    pos.y = mounted.y - 42.0f / 2.0f + vector.y + pl->gfx_off_y;
    if (pl->mount.active && pl->mount.type == 52) {
        /* Main.cs 31420-31423. */
        pos.y -= (float)tr_mount_player_offset_hitbox(pl);
        pos.x += (float)(12 * pl->direction);
        pos.y += -12.0f;
    }
    rc = rotated_relative_point(sim, pl, pos, out);
    return rc;
}

static int held_use_animation(tr_tick_sim_t *sim, int32_t owner, int32_t selected,
                              int32_t *out)
{
    int32_t type;

    /* ContentSamples.ItemsByType[HeldItem.type].useAnimation.
     * Projectile.cs 34386-34387. Inventory is unbound in the typed sim. */
    if (!out)
        return -1;
    if (!sim->ck || !sim->ck->players.objects)
        return -1;
    if (owner < 0 || owner >= sim->player_count)
        return -1;
    /* Player.inventory is typed (the checkpoint copy is only repacked for the state log). */
    if (selected < 0 || selected >= 59)
        return -1;
    type = sim->players[owner].inventory[selected].type;
    if (type < 0 || (uint32_t)type >= TR_ITEM_DEFAULTS_COUNT)
        return -1;
    *out = tr_item_defaults_use_animation((uint32_t)type);
    return 0;
}

static int store_whip_points(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             const tr_tick_vec2_t *pts, int32_t n)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *list;
    tr_ck_value_t *g_whip_pts;
    int32_t i;
    int32_t slot;

    if (n < 0 || n > k_whip_pts_cap) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FillWhipControlPoints n=%d Projectile.cs 34370",
                                (int)n);
    }
    slot = proj->who_am_i;
    if (!sim->ck || !sim->ck->projectiles.objects
        || slot < 0 || slot >= sim->ck->projectiles.count) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FillWhipControlPoints slot Projectile.cs 34370");
    }
    obj = &sim->ck->projectiles.objects[slot];
    list = ck_obj_field(obj, "WhipPointsForCollision");
    if (!list || list->kind != TR_CK_KIND_LIST) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "WhipPointsForCollision list Projectile.cs 34370");
    }
    g_whip_pts = tr_tick_sim_pool(sim, 24, sizeof(tr_ck_value_t) * k_whip_pts_cap);
    if (!g_whip_pts)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "whip points pool");
    for (i = 0; i < n; i++) {
        memset(&g_whip_pts[i], 0, sizeof(g_whip_pts[i]));
        g_whip_pts[i].kind = TR_CK_KIND_VEC2;
        g_whip_pts[i].u.vec2.x = pts[i].x;
        g_whip_pts[i].u.vec2.y = pts[i].y;
    }
    list->n = n;
    list->u.seq.items = (n > 0) ? g_whip_pts : NULL;
    if (list->u.seq.lengths)
        list->u.seq.lengths[0] = n;
    proj->whip_points_for_collision = n;
    return TR_TICK_OK;
}

int tr_projectile_style165_fill_whip_control_points(tr_tick_sim_t *sim,
                                                    tr_tick_projectile_t *proj,
                                                    tr_tick_vec2_t *out_pts,
                                                    int32_t cap, int32_t *out_n)
{
    /* Projectile.FillWhipControlPoints. Projectile.cs 34370-34420. */
    tr_tick_player_t *pl;
    int32_t owner;
    float time_to_fly_out;
    int32_t segments;
    float range_multiplier;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float num7;
    float num8;
    float num9;
    float num10;
    float num11;
    float num12;
    tr_tick_vec2_t arm;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t pts[k_whip_pts_cap];
    int32_t held_anim;
    int32_t n;
    int32_t i;
    int rc;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FillWhipControlPoints owner=%d Projectile.cs 34385",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* GetWhipSettings. Projectile.cs 34422-34426. */
    time_to_fly_out = (float)(pl->item_animation_max * (proj->extra_updates + 1));
    segments = proj->whip_settings.segments;
    range_multiplier = proj->whip_settings.range_multiplier;
    if (segments <= 0 || segments >= k_whip_pts_cap) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FillWhipControlPoints segments=%d Projectile.cs 34372",
                                (int)segments);
    }
    /* timeToFlyOut 0 (a whip with no item use): ai[0] / 0 is IEEE inf or
     * NaN in C# too and flows on unchanged. */

    num = proj->ai[0] / time_to_fly_out;
    num2 = 0.5f;
    num3 = 1.0f + num2;
    num4 = k_pi() * 10.0f * (1.0f - num * num3)
        * (float)(-proj->sprite_direction) / (float)segments;
    num5 = num * num3;
    num6 = 0.0f;
    if (num5 > 1.0f) {
        num6 = (num5 - 1.0f) / num2;
        num5 = math_lerp(1.0f, 0.0f, num6);
    }

    if (held_use_animation(sim, owner, pl->selected_item, &held_anim) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FillWhipControlPoints HeldItem Projectile.cs 34386");
    }
    num7 = (float)(held_anim * 2) * num * pl->whip_range_multiplier;
    num8 = vec_len(proj->velocity) * num7 * num5 * range_multiplier
        / (float)segments;
    num9 = 1.0f;
    rc = get_player_arm_position(sim, pl, &arm);
    if (rc != TR_TICK_OK)
        return rc;
    vector = arm;
    num10 = 0.0f - k_pi() / 2.0f;
    vector2 = vector;
    num11 = 0.0f + k_pi() / 2.0f
        + k_pi() / 2.0f * (float)proj->sprite_direction;
    vector3 = vector;
    num12 = 0.0f + k_pi() / 2.0f;
    pts[0] = arm;
    n = 1;
    for (i = 0; i < segments; i++) {
        float num13;
        float num14;
        float num15;
        float num16;
        float num17;
        tr_tick_vec2_t rot10;
        tr_tick_vec2_t rot12;
        tr_tick_vec2_t rot11;
        tr_tick_vec2_t vector4;
        tr_tick_vec2_t vector5;
        tr_tick_vec2_t vector6;
        tr_tick_vec2_t value;
        tr_tick_vec2_t vector7;
        tr_tick_vec2_t spinning;
        tr_tick_vec2_t item;

        num13 = (float)i / (float)segments;
        num14 = num4 * num13 * num9;
        rot10 = to_rot_vec2(num10);
        vector4.x = vector.x + rot10.x * num8;
        vector4.y = vector.y + rot10.y * num8;
        rot12 = to_rot_vec2(num12);
        vector5.x = vector3.x + rot12.x * (num8 * 2.0f);
        vector5.y = vector3.y + rot12.y * (num8 * 2.0f);
        rot11 = to_rot_vec2(num11);
        vector6.x = vector2.x + rot11.x * (num8 * 2.0f);
        vector6.y = vector2.y + rot11.y * (num8 * 2.0f);
        num15 = 1.0f - num5;
        num16 = 1.0f - num15 * num15;
        value.x = math_lerp(vector5.x, vector4.x, num16 * 0.9f + 0.1f);
        value.y = math_lerp(vector5.y, vector4.y, num16 * 0.9f + 0.1f);
        vector7.x = math_lerp(vector6.x, value.x, num16 * 0.7f + 0.3f);
        vector7.y = math_lerp(vector6.y, value.y, num16 * 0.7f + 0.3f);
        spinning.x = arm.x + (vector7.x - arm.x) * 1.0f;
        spinning.y = arm.y + (vector7.y - arm.y) * num3;
        num17 = num6;
        num17 *= num17;
        item = vec_rotated_by(spinning,
                              (double)(proj->rotation
                                       + 4.712389f * num17
                                           * (float)proj->sprite_direction),
                              arm);
        if (n >= k_whip_pts_cap) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FillWhipControlPoints overflow Projectile.cs 34412");
        }
        pts[n] = item;
        n++;
        num10 += num14;
        num12 += num14;
        num11 += num14;
        vector = vector4;
        vector3 = vector5;
        vector2 = vector6;
    }

    rc = store_whip_points(sim, proj, pts, n);
    if (rc != TR_TICK_OK)
        return rc;
    if (out_n)
        *out_n = n;
    if (out_pts) {
        int32_t c;
        if (cap < n) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FillWhipControlPoints cap Projectile.cs 34370");
        }
        for (c = 0; c < n; c++)
            out_pts[c] = pts[c];
    }
    return TR_TICK_OK;
}

/* Whip tip: WhipPointsForCollision refilled, the 30x30 box centred on the
 * last point (Utils.CenteredRectangle Utils.cs 559) and the last segment's
 * direction (Vector2.DirectionTo then SafeNormalize(Zero)). */
static void dust_zero_nan_velocity(tr_tick_sim_t *sim, int32_t ds)
{
    /* Dust.NewDustDirect: velocity HasNaNs -> Zero. Dust.cs 125-126. */
    float vx = 0.0f, vy = 0.0f;

    if (tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy) == TR_TICK_OK && (isnan(vx) || isnan(vy)))
        (void)tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
}

static int whip_tip_sized(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float size,
                          int32_t *bx, int32_t *by, float *dx, float *dy)
{
    tr_tick_vec2_t pts[k_whip_pts_cap];
    int32_t n = 0;
    float vx, vy, inv;
    int rc = tr_projectile_style165_fill_whip_control_points(sim, proj, pts, k_whip_pts_cap,
                                                              &n);

    if (rc != TR_TICK_OK)
        return rc;
    if (n < 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "whip tip n=%d Projectile.cs 34226",
                                (int)n);
    *bx = tr_f32_to_i32(pts[n - 1].x - size / 2.0f);
    *by = tr_f32_to_i32(pts[n - 1].y - size / 2.0f);
    vx = pts[n - 1].x - pts[n - 2].x;
    vy = pts[n - 1].y - pts[n - 2].y;
    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
    vx *= inv;
    vy *= inv;
    /* SafeNormalize normalizes the already-normalized vector again. */
    if ((vx == 0.0f && vy == 0.0f) || isnan(vx) || isnan(vy)) {
        vx = 0.0f;
        vy = 0.0f;
    } else {
        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
        vx *= inv;
        vy *= inv;
    }
    *dx = vx;
    *dy = vy;
    return TR_TICK_OK;
}

static int whip_tip(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t *bx,
                    int32_t *by, float *dx, float *dy)
{
    return whip_tip_sized(sim, proj, 30.0f, bx, by, dx, dy);
}

static float nf165(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int style165_dust_switch(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                const tr_tick_player_t *pl, float time_to_fly_out)
{
    float t;
    float env;

    /* timeToFlyOut 0: IEEE division as in C#. Projectile.cs 34181. */
    t = proj->ai[0] / time_to_fly_out;

    switch (proj->type) {
    case 848: {
        /* Projectile.cs 34182-34195. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.1f && nf165(sim, 34185u) < env / 2.0f) {
            int32_t bx, by, ds = 6000;
            float dx, dy;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 172, 0.0f, 0.0f, 100, 0,
                                     0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 847: {
        /* Projectile.cs 34197-34218. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.5f && tr_rng_next_max(&sim->main_rand, 3, 34199u) != 0) {
            tr_tick_vec2_t pts[k_whip_pts_cap], sp;
            int32_t n = 0, num2, num3 = 57, ds = 6000, bx, by;
            int rc = tr_projectile_style165_fill_whip_control_points(sim, proj, pts,
                                                                      k_whip_pts_cap, &n);

            if (rc != TR_TICK_OK)
                return rc;
            if (n < 11)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "whip points n=%d Projectile.cs 34202", (int)n);
            num2 = tr_rng_next_range(&sim->main_rand, n - 10, n, 34202u);
            bx = tr_f32_to_i32(pts[num2].x - 30.0f / 2.0f);
            by = tr_f32_to_i32(pts[num2].y - 30.0f / 2.0f);
            if (tr_rng_next_max(&sim->main_rand, 3, 34205u) == 0)
                num3 = 43;
            rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, num3, 0.0f, 0.0f, 100, 255,
                                 255, 255, 255, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_zero_nan_velocity(sim, ds);
            sp = tr_rotated_by(pts[num2].x - pts[num2 - 1].x, pts[num2].y - pts[num2 - 1].y,
                               (double)((float)pl->direction * (3.14159274f / 2.0f)));
            rc = tr_npc_dust_set_vec2(sim, ds, "position", pts[num2].x, pts[num2].y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, sp.x, sp.y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 849: {
        /* Projectile.cs 34220-34242. GetLerpValue results are unused. */
        (void)get_lerp_value(0.1f, 0.7f, t);
        (void)get_lerp_value(0.9f, 0.7f, t);
        if (t > 0.4f && tr_rng_next_max(&sim->main_rand, 9, 34224u) != 0) {
            int32_t bx, by, ds = 6000;
            float dx, dy;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 191, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 1.3f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_zero_nan_velocity(sim, ds);
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            /* BlackLightningSmall (clientOnly). Projectile.cs 34232-34237.
             * RequestParticleSpawn -> SpawnParticlesDirect (clientOnly) is a
             * no-op at netMode 2 (ParticleOrchestrator.cs 59); otherwise
             * Spawn_BlackLightningSmall (ParticleOrchestrator.cs 1263-1266)
             * runs NextFloat and Next(1, 3), then Main.instance.LoadProjectile
             * 916 NREs on the dedicated-server oracle
             * (ParticleOrchestrator.cs 1269) so the per-particle loop never
             * draws. Same modeling as buffs.c spawn_black_lightning_small. */
            if (tr_rng_next_max(&sim->main_rand, 2, 34232u) == 0
                && !tr_tick_particle_server(sim)) {
                (void)(rng_next_float(sim, 1265u) * (k_pi() * 2.0f));
                (void)tr_rng_next_range(&sim->main_rand, 1, 3, 1266u);
            }
        }
        break;
    }
    case 915: {
        /* Projectile.cs 34244-34265. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.1f) {
            int32_t bx, by, ds = 6000, d2 = 6000;
            float dx, dy, fade = 0.0f, sc = 0.0f;
            uint8_t cr, cg, cb;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_hsl_to_rgb((float)pl->misc_counter / 300.0f * 9.0f
                                         - floorf((float)pl->misc_counter / 300.0f * 9.0f),
                                     1.0f, 0.5f, &cr, &cg, &cb);
            rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 267, 0.0f, 0.0f, 0, cr, cg,
                                 cb, 255, 1.3f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_zero_nan_velocity(sim, ds);
            {
                float m = nf165(sim, 34252u) * 0.8f;

                rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            sc = 0.9f + nf165(sim, 34254u) * 0.9f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
            fade = nf165(sim, 34255u) * 0.9f;
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            if (ds != 6000) {
                rc = tr_npc_dust_clone(sim, ds, &d2);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, d2, "scale", sc / 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, d2, "fadeIn", fade * 0.85f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_color(sim, d2, "color", 255, 255, 255, 255);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        break;
    }
    case 914: {
        /* Projectile.cs 34267-34280. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.1f && (float)tr_rng_next_double(&sim->main_rand, 34269u) < env / 2.0f) {
            /* Leather-ish thorn whip 914. Projectile.cs 34269-34278. */
            int32_t bx, by, ds = 6000;
            float dx, dy;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 39, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity",
                                          tr_rng_next_max(&sim->main_rand, 3, 34276u) == 0);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 952: {
        /* Projectile.cs 34282-34298. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.15f && (float)tr_rng_next_double(&sim->main_rand, 34284u) < env) {
            /* Projectile.cs 34284-34296. */
            int32_t bx, by, ds = 6000;
            float dx, dy;
            int ng;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 26, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 0.7f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            ng = tr_rng_next_max(&sim->main_rand, 3, 34290u) == 0;
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", ng);
            if (rc == TR_TICK_OK && ng)
                rc = tr_npc_dust_scale_plus(sim, ds, 0.4f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 912: {
        /* Projectile.cs 34300-34330. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.1f && nf165(sim, 34303u) < env / 2.0f) {
            int32_t bx, by, ds, j;
            float dx, dy;
            int rc = whip_tip(sim, proj, &bx, &by, &dx, &dy);

            for (j = 0; j < 3 && rc == TR_TICK_OK; j++) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 16, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 1.2f, &ds);
                if (rc == TR_TICK_OK) {
                    dust_zero_nan_velocity(sim, ds);
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                }
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
            }
            if (rc == TR_TICK_OK) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 13, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 0.8f, &ds);
                if (rc == TR_TICK_OK) {
                    dust_zero_nan_velocity(sim, ds);
                    rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
                }
            }
            for (j = 0; j < 3 && rc == TR_TICK_OK; j++) {
                if (tr_rng_next_max(&sim->main_rand, 2, 34319u) == 0)
                    continue;
                ds = 6000;
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 30, 30, 261, 0.0f, 0.0f, 0, 0, 0,
                                     0, 0, 0.8f, &ds);
                if (rc == TR_TICK_OK) {
                    dust_zero_nan_velocity(sim, ds);
                    rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
                }
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            }
            /* Lighting.AddLight(r5.Center.ToVector2(), (0.1, 0.1, 0.2)). Projectile.cs 34329. */
            if (rc == TR_TICK_OK)
                rc = tr_light_add_pos(sim, (float)(bx + 15), (float)(by + 15), 0.1f, 0.1f, 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 913: {
        /* Projectile.cs 34332-34365. */
        env = get_lerp_value(0.1f, 0.7f, t) * get_lerp_value(0.9f, 0.7f, t);
        if (env > 0.1f && nf165(sim, 34335u) < env) {
            int32_t bx, by, ds, i;
            float dx, dy;
            int rc = whip_tip_sized(sim, proj, 20.0f, &bx, &by, &dx, &dy);

            for (i = 0; i < 3 && rc == TR_TICK_OK; i++) {
                if (tr_rng_next_max(&sim->main_rand, 3, 34343u) != 0)
                    continue;
                ds = 6000;
                if (tr_rng_next_max(&sim->main_rand, 7, 34346u) == 0) {
                    rc = tr_npc_dust_new(sim, (float)bx, (float)by, 20, 20, 31, 0.0f, 0.0f, 0, 0,
                                         0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK) {
                        dust_zero_nan_velocity(sim, ds);
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    }
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                                 1.0f + nf165(sim, 34351u) * 0.6f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    continue;
                }
                rc = tr_npc_dust_new(sim, (float)bx, (float)by, 20, 20, 6, 0.0f, 0.0f, 0, 0, 0, 0,
                                     0, 1.2f, &ds);
                if (rc == TR_TICK_OK) {
                    dust_zero_nan_velocity(sim, ds);
                    rc = tr_npc_dust_add_velocity(sim, ds, dx * 2.0f, dy * 2.0f);
                }
                if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 34358u) != 0) {
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f + nf165(sim, 34359u) * 0.9f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                }
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    default:
        break;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_165(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t arm;
    float time_to_fly_out;
    int rc;

    arm.x = 0.0f;
    arm.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 165 has no sim");
    if (!tr_projectile_style165_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_165 type=%d Projectile.cs 34159",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_165 owner=%d Projectile.cs 34161",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 34162. velocity.ToRotation() + PI/2. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + k_pi() / 2.0f;
    proj->ai[0] += 1.0f;

    /* GetWhipSettings. Projectile.cs 34164, 34422-34426. */
    time_to_fly_out = (float)(pl->item_animation_max * (proj->extra_updates + 1));

    rc = get_player_arm_position(sim, pl, &arm);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.cs 34165. Center = arm + velocity * (ai[0] - 1). */
    set_center(proj, arm.x + proj->velocity.x * (proj->ai[0] - 1.0f),
               arm.y + proj->velocity.y * (proj->ai[0] - 1.0f));

    /* Projectile.cs 34166. Dot(velocity, UnitX) is velocity.X. */
    proj->sprite_direction = (proj->velocity.x < 0.0f) ? -1 : 1;
    if (proj->ai[0] >= time_to_fly_out)
        return tr_projectile_kill(sim, proj);

    pl->held_proj = proj->who_am_i;
    /* Player.MatchItemTimeToItemAnimation. Player.cs 3150-3152. */
    pl->item_time = pl->item_animation;

    if (proj->ai[0] == (float)(int)(time_to_fly_out / 2.0f)) {
        /* Projectile.cs 34174-34178. FillWhipControlPoints then PlaySound.
         * SoundEngine is skipped under Main.dedServ. */
        rc = tr_projectile_style165_fill_whip_control_points(sim, proj,
                                                             NULL, 0, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }

    return style165_dust_switch(sim, proj, pl, time_to_fly_out);
}
