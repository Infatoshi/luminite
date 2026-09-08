/* Exact port of Projectile.AI_075 (held projectiles).
 * Oracle: Projectile.cs 23365-23366 dispatch, body 47434-48510.
 * Census types: 439, 445, 460, 595, 600, 611, 615, 630, 633, 705, 714, 735, 927.
 *
 * This lane names Charged Blaster Cannon hold (460) and Flairon hold (615).
 * Other style-75 types fail closed. Dust.NewDust / PlaySound are skipped
 * under Main.dedServ before RNG; fixtures stay off the remaining dust
 * loops. NewProjectile 459 (Charged Blaster Orb) is the first-tick child.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const int32_t k_style75_types[] = { 460, 615 };

int tr_projectile_style75_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style75_types) / sizeof(k_style75_types[0]); i++) {
        if (k_style75_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 47437. */
    return (float)3.14159265358979323846;
}

static float k_twopi(void)
{
    return k_pi() * 2.0f;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 319-330. */
    float pi = k_pi();
    float twopi = k_twopi();

    if (angle > -pi && angle <= pi)
        return angle;
    if (!isfinite(angle)) {
        float nan;
        uint32_t bits = 0xffc00000u;
        memcpy(&nan, &bits, sizeof(nan));
        return nan;
    }
    angle = fmodf(angle, twopi);
    if (!isfinite(angle)) {
        float nan;
        uint32_t bits = 0xffc00000u;
        memcpy(&nan, &bits, sizeof(nan));
        return nan;
    }
    if (angle <= -pi)
        return angle + twopi;
    if (angle > pi)
        return angle - twopi;
    return angle;
}

static float to_rotation(float x, float y)
{
    /* Vector2.ToRotation / Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int vec2_has_nans(float x, float y)
{
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize static. */
    float len = (float)sqrt((double)((x * x) + (y * y)));
    *ox = x / len;
    *oy = y / len;
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or stool. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static int player_cced(const tr_tick_player_t *pl)
{
    /* Player.CCed. Player.cs 2321-2326. */
    if (!pl->frozen && !pl->webbed && !pl->custom_c_ced)
        return pl->stoned != 0;
    return 1;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, int reverse, int add_gfx,
                                  tr_tick_vec2_t *out)
{
    float num;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    int32_t num2;
    float c;
    float s;
    float dx;
    float dy;

    /* Player.RotatedRelativePoint. Player.cs 2941-2964. */
    if (pl->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Player.cs 2944");
    if (pl->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Player.cs 2959");
    if (pl->full_rotation != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Player.cs 2943");
    if (pl->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Player.cs 2244");

    num = reverse ? (0.0f - pl->full_rotation) : pl->full_rotation;
    vector.x = pl->position.x + (float)(pl->width / 2);
    vector.y = pl->position.y + (float)pl->height + pl->gfx_off_y;
    /* mount.PlayerOffset is 0 while unmounted. Player.cs 2948. */
    num2 = 4;
    c = (float)cos((double)num);
    s = (float)sin((double)num);
    vector2.x = 0.0f * c - (float)num2 * s;
    vector2.y = -(float)num2 + (0.0f * s + (float)num2 * c);
    if (add_gfx)
        pos.y += pl->gfx_off_y;
    dx = pos.x - vector.x;
    dy = pos.y - vector.y;
    out->x = vector.x + (dx * c - dy * s) + vector2.x;
    out->y = vector.y + (dx * s + dy * c) + vector2.y;
    return TR_TICK_OK;
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    tr_tick_vec2_t mc;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulley Player.cs 35075");
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mc = mounted_center(pl);
    pl->item_location.x = mc.x + (mc.x - pl->item_location.x);
    return TR_TICK_OK;
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3101. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 108. Integer half-width. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static float center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int spawn_orb_459(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float x, float y, float vx, float vy, int32_t damage,
                         float ai1)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;
    tr_tick_player_t *pl;
    int32_t owner;

    /* Projectile.cs 47757-47768. GetProjectileSource_FromThis is
     * EntitySource_Parent. ApplyStatsFromSource stacks parent crit. */
    rc = tr_projectile_new(sim, x, y, vx, vy, 459, damage, proj->knock_back,
                           proj->owner, 0.0f, ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_075 NewProjectile 459 slot Projectile.cs 47768");
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    owner = proj->owner;
    if (owner == sim->world.my_player && owner >= 0
        && owner < TR_TICK_SIM_PLAYER_CAP) {
        /* Player.TryUpdateChannel. Player.cs 43335-43337. */
        pl = &sim->players[owner];
        if (pl->channel_shot_cache.projectile_type_expected == child->type)
            pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
    }
    return TR_TICK_OK;
}

static int ai_075_type_460(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl)
{
    int32_t num20;
    int32_t num21;
    int flag3;
    int flag4;
    int flag5;
    int rc;

    /* Projectile.cs 47624-47776. */
    proj->ai[0] += 1.0f;
    num20 = 0;
    if (proj->ai[0] >= 80.0f)
        num20++;
    if (proj->ai[0] >= 180.0f)
        num20++;
    flag3 = 0;
    if (proj->ai[0] == 80.0f || proj->ai[0] == 180.0f
        || (proj->ai[0] > 180.0f && fmodf(proj->ai[0], 20.0f) == 0.0f))
        flag3 = 1;
    flag4 = proj->ai[0] >= 180.0f;
    num21 = 5;
    if (!flag4)
        proj->ai[1] += 1.0f;
    flag5 = 0;
    if (proj->ai[0] == 1.0f)
        flag5 = 1;
    if (flag4 && fmodf(proj->ai[0], 20.0f) == 0.0f)
        flag5 = 1;
    if ((!flag4 && proj->ai[1] >= (float)num21)
        || (flag4 && fmodf(proj->ai[0], 5.0f) == 0.0f)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 460 mouse aim Projectile.cs 47650");
    }
    if (proj->sound_delay <= 0 && !flag4) {
        proj->sound_delay = num21 - num20;
        proj->sound_delay *= 2;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47676. */
    }
    if (proj->ai[0] > 10.0f && !flag4) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 460 charge dust Projectile.cs 47679");
    }
    if (flag4) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 460 laser dust Projectile.cs 47700");
    }
    if (flag5 && sim->world.my_player == proj->owner) {
        int flag6;
        if (flag3) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_075 type 460 CheckMana Projectile.cs 47726");
        }
        flag6 = 1;
        if (pl->channel && flag6 && !pl->no_items && !player_cced(pl)) {
            int flag7;
            float nx;
            float ny;
            float num35;
            int32_t num36;

            if (proj->ai[0] == 180.0f) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_075 type 460 NewProjectile 461 Projectile.cs 47728");
            }
            if (flag4) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_075 type 460 parent 461 Projectile.cs 47739");
            }
            flag7 = 0;
            if (proj->ai[0] == 1.0f)
                flag7 = 1;
            if (proj->ai[0] <= 50.0f && fmodf(proj->ai[0], 10.0f) == 0.0f)
                flag7 = 1;
            if (proj->ai[0] >= 80.0f && proj->ai[0] < 180.0f
                && fmodf(proj->ai[0], 30.0f) == 0.0f)
                flag7 = 1;
            if (flag7) {
                /* Projectile.cs 47757-47768. */
                vec2_normalize(proj->velocity.x, proj->velocity.y, &nx, &ny);
                nx *= 10.0f;
                ny *= 10.0f;
                if (vec2_has_nans(nx, ny)) {
                    nx = 0.0f;
                    ny = -1.0f;
                }
                num35 = 0.7f + (float)num20 * 0.3f;
                if (num35 < 1.0f)
                    num36 = proj->damage;
                else
                    num36 = tr_f32_to_i32((float)proj->damage * 2.5f);
                rc = spawn_orb_459(sim, proj, center_x(proj), center_y(proj),
                                   nx, ny, num36, num35);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int ai_075_type_615(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, float *num)
{
    int32_t num51;
    int32_t num52;
    int32_t num53;
    int flag11;
    int32_t frames;
    int rc;

    /* Projectile.cs 48060-48154. */
    *num = 0.0f;
    if (proj->sprite_direction == -1)
        *num = k_pi();
    proj->ai[0] += 1.0f;
    num51 = 0;
    if (proj->ai[0] >= 40.0f)
        num51++;
    if (proj->ai[0] >= 80.0f)
        num51++;
    if (proj->ai[0] >= 120.0f)
        num51++;
    num52 = 5;
    num53 = 0;
    proj->ai[1] -= 1.0f;
    flag11 = 0;
    if (proj->ai[1] <= 0.0f) {
        proj->ai[1] = (float)(num52 - num53 * num51);
        flag11 = 1;
        /* num54 Flairon bubble shot is only on the fire path. */
    }
    proj->frame_counter += 1 + num51;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->type < 0 || proj->type >= 1022)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_075 type 615 projFrames Projectile.cs 48092");
        frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }
    if (proj->sound_delay <= 0) {
        proj->sound_delay = num52 - num53 * num51;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 48099. */
    }
    if (flag11 && sim->world.my_player == proj->owner) {
        if (!pl->channel || pl->no_items || player_cced(pl)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_075 type 615 HasAmmo Projectile.cs 48103");
        }
    }
    return TR_TICK_OK;
}

static int ai_075_bind(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       tr_tick_player_t *pl, float num, int32_t num2, float num3)
{
    tr_tick_vec2_t mc;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t held;
    int rc;
    int32_t idx;
    tr_tick_vec2_t vector38;
    float dirf;

    /* Projectile.cs 48460-48509. */
    mc = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mc, 0, 0, &held);
    if (rc != TR_TICK_OK)
        return rc;
    proj->position.x = held.x - (float)proj->width * 0.5f;
    proj->position.y = held.y - (float)proj->height * 0.5f;
    proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y) + num;
    proj->sprite_direction = proj->direction;
    proj->time_left = 2;
    rc = change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    set_dummy_item_time(pl, num2);
    dirf = (float)proj->direction;
    pl->item_rotation = wrap_angle(
        (float)atan2((double)(proj->velocity.y * dirf),
                     (double)(proj->velocity.x * dirf))
        + num3);
    if (proj->type == 460 || proj->type == 611) {
        if (pl->body_frame.y < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_075 OffsetsPlayerOnhand frame Projectile.cs 48469");
        idx = pl->body_frame.y / 56;
        if (idx < 0 || idx >= 20)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_075 OffsetsPlayerOnhand idx Projectile.cs 48469");
        vector38 = sim->world.offsets_player_onhand[idx];
        vector38.x *= 2.0f;
        vector38.y *= 2.0f;
        if (pl->direction != 1)
            vector38.x = (float)pl->body_frame.w - vector38.x;
        if (pl->grav_dir != 1.0f)
            vector38.y = (float)pl->body_frame.h - vector38.y;
        vector38.x -= (float)(pl->body_frame.w - pl->width) / 2.0f;
        vector38.y -= (float)(pl->body_frame.h - 42) / 2.0f;
        pos.x = mc.x - 20.0f / 2.0f + vector38.x;
        pos.y = mc.y - 42.0f / 2.0f + vector38.y;
        rc = rotated_relative_point(sim, pl, pos, 0, 0, &held);
        if (rc != TR_TICK_OK)
            return rc;
        set_center(proj, held.x - proj->velocity.x, held.y - proj->velocity.y);
    }
    if (proj->type == 615)
        proj->position.y += pl->grav_dir * 2.0f;
    if (proj->type == 714)
        proj->position.y += pl->grav_dir * 2.0f;
    if (proj->type == 611 && proj->alpha == 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 611 dust Projectile.cs 48486");
    }
    if (proj->type == 927)
        pl->item_animation = num2 - tr_f32_to_i32(proj->ai[0]);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_075(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    float num;
    int32_t num2;
    float num3;
    int rc;
    tr_tick_vec2_t mc;
    tr_tick_vec2_t vector;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_075 has no sim");
    if (!tr_projectile_style75_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type=%d Projectile.cs 47434",
                                (int)proj->type);
    }
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_075 owner=%d Projectile.cs 47436", (int)owner);
    pl = &sim->players[owner];
    num = k_pi() / 2.0f;
    num2 = 2;
    num3 = 0.0f;
    mc = mounted_center(pl);
    /* Default addGfxOffY true. Projectile.cs 47438. Unused on fixture paths
     * that skip mouse aim, but computed in source order. */
    rc = rotated_relative_point(sim, pl, mc, 0, 1, &vector);
    if (rc != TR_TICK_OK)
        return rc;
    (void)vector;

    if (proj->type == 439) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 439 Projectile.cs 47441");
    }
    if (proj->type == 445) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 445 Projectile.cs 47524");
    }
    if (proj->type == 460) {
        rc = ai_075_type_460(sim, proj, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 633) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 633 Projectile.cs 47778");
    }
    if (proj->type == 595) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 595 Projectile.cs 47864");
    }
    if (proj->type == 735) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 735 Projectile.cs 47909");
    }
    if (proj->type == 927) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 927 Projectile.cs 47954");
    }
    if (proj->type == 600) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 600 Projectile.cs 47995");
    }
    if (proj->type == 611) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 611 Projectile.cs 48029");
    }
    if (proj->type == 615) {
        rc = ai_075_type_615(sim, proj, pl, &num);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 714) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 714 Projectile.cs 48156");
    }
    if (proj->type == 630) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 630 Projectile.cs 48299");
    }
    if (proj->type == 705) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_075 type 705 Projectile.cs 48378");
    }

    return ai_075_bind(sim, proj, pl, num, num2, num3);
}
