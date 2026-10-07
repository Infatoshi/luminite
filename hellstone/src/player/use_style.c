/* Client-side item use style (oracle strip 0083: Main.dedServ false).
 * Oracle: Item.GetDrawHitbox Item.cs 50396, Player.ItemCheck_ApplyUseStyle_Inner
 * Player.cs 41822-42420, GetFrontHandPosition 41758, SetCompositeArm* 3026,
 * MountedCenter 2304. Every branch returns early under Main.dedServ, so the
 * dedicated-server tapes never reach this file. Unported styles fail closed.
 */

#include "terraria/player/player.h"

#include "terraria/tables/item_sets.h"
#include "terraria/tables/item_sizes.h"

#include <math.h>

enum {
    ARM_FULL = 0,
    ARM_NONE = 1,
    ARM_QUARTER = 2,
    ARM_THREE_QUARTERS = 3
};

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static int unimp(tr_tick_sim_t *sim, const char *what, int line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED ApplyUseStyle %s Player.cs:%d", what, line);
}

int tr_item_get_draw_hitbox(tr_tick_sim_t *sim, int32_t type, int32_t *w, int32_t *h)
{
    int32_t tw;
    int32_t th;

    /* Item.GetDrawHitbox Item.cs 50396. Rectangle.Empty under dedServ. */
    *w = 0;
    *h = 0;
    if (sim->world.ded_serv)
        return TR_TICK_OK;
    if (!tr_item_texture_size(type, &tw, &th))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetDrawHitbox no texture item %d Item.cs:50401",
                                (int)type);
    /* Utils.Frame Utils.cs 810: Width / horizontal, Height / vertical. */
    if (tr_item_sets_is_food(type)) {
        *w = tw;
        *h = th / 3;
        return TR_TICK_OK;
    }
    switch (type) {
    case 75:
        *w = tw;
        *h = th / 8;
        return TR_TICK_OK;
    case 520: case 521: case 547: case 548: case 549: case 575:
    case 3453: case 3454: case 3455: case 3580: case 3581:
    case 4068: case 4069: case 4070:
        *w = tw;
        *h = th / 4;
        return TR_TICK_OK;
    default:
        /* Main.itemAnimations is null for every other vanilla type
         * (Main.cs 3325-3363 registers only the types above and food). */
        *w = tw;
        *h = th;
        return TR_TICK_OK;
    }
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *p, float mount_offset)
{
    tr_tick_vec2_t c;

    /* Player.MountedCenter Player.cs 2304. */
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + 21.0f + mount_offset;
    return c;
}

static void set_arm(tr_tick_composite_arm_data_t *arm, const tr_tick_player_t *p,
                    int32_t stretch, float rotation)
{
    /* SetCompositeArmFront/Back Player.cs 3026-3040. */
    if (p->grav_dir == -1.0f)
        rotation = 0.0f - rotation;
    arm->enabled = 1;
    arm->stretch = stretch;
    arm->rotation = rotation;
}

static void rotated_by(float vx, float vy, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy Utils.cs 966, center zero. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    *ox = 0.0f + (vx * c - vy * s);
    *oy = 0.0f + (vx * s + vy * c);
}

static tr_tick_vec2_t front_hand_position(const tr_tick_player_t *p, float mount_offset,
                                          int32_t stretch, float rotation)
{
    /* Player.GetFrontHandPosition Player.cs 41758. */
    float num = rotation + pi_f() / 2.0f;
    float vx = (float)cos((double)num);
    float vy = (float)sin((double)num);
    float m;
    float ax;
    float ay;
    tr_tick_vec2_t c;

    switch (stretch) {
    case ARM_FULL: m = 10.0f; break;
    case ARM_NONE: m = 4.0f; break;
    case ARM_QUARTER: m = 6.0f; break;
    default: m = 8.0f; break;
    }
    vx *= m;
    vy *= m;
    if (p->direction == -1) {
        vx += 4.0f;
        vy += -2.0f;
        rotated_by(0.0f, -3.0f, (double)(rotation + pi_f() / 2.0f), &ax, &ay);
    } else {
        vx += -4.0f;
        vy += -2.0f;
        rotated_by(0.0f, 3.0f, (double)(rotation + pi_f() / 2.0f), &ax, &ay);
    }
    vx += ax;
    vy += ay;
    c = mounted_center(p, mount_offset);
    c.x += vx;
    c.y += vy;
    return c;
}

static void flip_for_gravity(tr_tick_player_t *p)
{
    /* FlipItemLocationAndRotationForGravity Player.cs 42416. */
    if (p->grav_dir == -1.0f) {
        p->item_rotation = 0.0f - p->item_rotation;
        p->item_location.y = p->position.y + (float)p->height
            + (p->position.y - p->item_location.y);
    }
}

static float lerp_f(float a, float b, float t)
{
    /* MathHelper.Lerp. */
    return a + (b - a) * t;
}

static float lerp_value_clamped(float from, float to, float t)
{
    /* Utils.GetLerpValue Utils.cs 198, clamped, from < to. */
    if (t < from)
        return 0.0f;
    if (t > to)
        return 1.0f;
    return (t - from) / (to - from);
}

static int32_t stretch_by_quarters(float v)
{
    int32_t s = ARM_FULL;

    if (v > 0.25f && v <= 0.5f)
        s = ARM_THREE_QUARTERS;
    if (v > 0.5f && v <= 0.75f)
        s = ARM_QUARTER;
    if (v > 0.75f && v <= 1.25f)
        s = ARM_NONE;
    if (v > 1.25f && v <= 1.5f)
        s = ARM_QUARTER;
    if (v > 1.5f && v <= 1.75f)
        s = ARM_THREE_QUARTERS;
    if (v > 1.75f && v <= 2.0f)
        s = ARM_FULL;
    return s;
}

static int32_t stretch_px(int32_t s)
{
    switch (s) {
    case ARM_THREE_QUARTERS: return 6;
    case ARM_QUARTER: return 4;
    case ARM_NONE: return 2;
    default: return 8;
    }
}

static int is_2330_group(int32_t type)
{
    return type == 2330 || type == 2320 || type == 2341;
}

static void style_1(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *it,
                    int32_t fw, int32_t fh, float mount_offset)
{
    float dir = (float)p->direction;
    float px = p->position.x + (float)p->width * 0.5f;
    float num;
    float zx = 0.0f;
    float zy = 0.0f;
    int claw = it->type > -1 && it->type < 5546 && sim->world.item_claw[it->type];

    if (claw) {
        /* Player.cs 41828-41848. */
        if ((double)p->item_animation < (double)p->item_animation_max * 0.333) {
            p->item_location.x = px + ((float)fw * 0.5f - 10.0f) * dir;
            p->item_location.y = p->position.y + 26.0f + mount_offset;
        } else if ((double)p->item_animation < (double)p->item_animation_max * 0.666) {
            p->item_location.x = px + ((float)fw * 0.5f - 8.0f) * dir;
            p->item_location.y = p->position.y + 24.0f + mount_offset;
        } else {
            p->item_location.x = px - ((float)fw * 0.5f - 6.0f) * dir;
            p->item_location.y = p->position.y + 20.0f + mount_offset;
        }
    } else {
        /* Player.cs 41850-41958. */
        if ((double)p->item_animation < (double)p->item_animation_max * 0.333) {
            num = 10.0f;
            if (fw > 32) num = 14.0f;
            if (fw >= 52) num = 24.0f;
            if (fw >= 64) num = 28.0f;
            if (fw >= 92) num = 38.0f;
            if (is_2330_group(it->type)) num += 8.0f;
            if (it->type == 671) num += 12.0f;
            p->item_location.x = px + ((float)fw * 0.5f - num) * dir;
            p->item_location.y = p->position.y + 24.0f + mount_offset;
            zx = -4.0f;
            zy = 1.0f;
        } else if ((double)p->item_animation < (double)p->item_animation_max * 0.666) {
            num = 10.0f;
            if (fw > 32) num = 18.0f;
            if (fw >= 52) num = 24.0f;
            if (fw >= 64) num = 28.0f;
            if (fw >= 92) num = 38.0f;
            if (is_2330_group(it->type)) num += 4.0f;
            if (it->type == 671) num += 6.0f;
            p->item_location.x = px + ((float)fw * 0.5f - num) * dir;
            num = 10.0f;
            if (fh > 32) num = 8.0f;
            if (fh > 52) num = 12.0f;
            if (fh > 64) num = 14.0f;
            if (is_2330_group(it->type)) num += 4.0f;
            if (it->type == 671) num += 10.0f;
            p->item_location.y = p->position.y + num + mount_offset;
            zx = -6.0f;
            zy = -4.0f;
        } else {
            num = 6.0f;
            if (fw > 32) num = 14.0f;
            if (fw >= 48) num = 18.0f;
            if (fw >= 52) num = 24.0f;
            if (fw >= 64) num = 28.0f;
            if (fw >= 92) num = 38.0f;
            if (is_2330_group(it->type)) num += 4.0f;
            if (it->type == 671) num += 8.0f;
            p->item_location.x = px - ((float)fw * 0.5f - num) * dir;
            num = 10.0f;
            if (fh > 32) num = 10.0f;
            if (fh > 52) num = 12.0f;
            if (fh > 64) num = 14.0f;
            if (is_2330_group(it->type)) num += 4.0f;
            if (it->type == 671) num += 8.0f;
            p->item_location.y = p->position.y + num + mount_offset;
            zx = 4.0f;
            zy = -2.0f;
        }
        /* itemLocation += zero * Directions Player.cs 41959. */
        if (it->type > -1 && tr_item_sets_uses_better_melee_item_location(it->type)) {
            p->item_location.x += zx * dir;
            p->item_location.y += zy * p->grav_dir;
        }
    }
    p->item_rotation = ((float)p->item_animation / (float)p->item_animation_max - 0.5f)
        * (float)(-p->direction) * 3.5f - dir * 0.3f;
    flip_for_gravity(p);
}

static void style_6_7_location(tr_tick_player_t *p, int32_t fw, float mount_offset,
                               int near)
{
    float dir = (float)p->direction;
    float px = p->position.x + (float)p->width * 0.5f;

    if (near) {
        p->item_location.x = px + ((float)fw * 0.5f - 9.0f - p->item_rotation * 12.0f * dir) * dir;
        p->item_location.y = p->position.y + 38.0f + p->item_rotation * dir * 4.0f + mount_offset;
    } else {
        p->item_location.x = px + ((float)fw * 0.5f - 9.0f - p->item_rotation * 16.0f * dir) * dir;
        p->item_location.y = p->position.y + 38.0f + p->item_rotation * dir + mount_offset;
    }
}

int tr_player_apply_use_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it, int32_t fw, int32_t fh,
                              float mount_offset)
{
    float dir = (float)p->direction;
    float anim = (float)p->item_animation / (float)p->item_animation_max;

    /* ItemCheck_ApplyUseStyle_Inner Player.cs 41822. */
    if (sim->world.ded_serv)
        return TR_TICK_OK;
    switch (it->use_style) {
    case 1:
        style_1(sim, p, it, fw, fh, mount_offset);
        return TR_TICK_OK;
    case 7:
        /* Player.cs 41975. */
        p->item_rotation = anim * dir * 2.0f + -1.4f * dir;
        style_6_7_location(p, fw, mount_offset,
                           (double)p->item_animation < (double)p->item_animation_max * 0.5);
        flip_for_gravity(p);
        return TR_TICK_OK;
    case 9: {
        /* Player.cs 41990. The first two itemLocation writes are overwritten. */
        float t = lerp_value_clamped(0.0f, 0.7f, 1.0f - anim);
        float num10 = pi_f() * 2.0f / 5.0f;
        float num11 = (0.0f - num10) * 0.5f + (1.0f - t) * num10;
        float num12;
        float k;
        tr_tick_vec2_t mc = mounted_center(p, mount_offset);

        p->item_rotation = t * (float)(-p->direction) * 2.0f + 0.7f * dir;
        num11 += pi_f() / 10.0f;
        num12 = num11 - pi_f() / 2.0f;
        if (p->direction == -1)
            num12 = 0.0f - num12;
        set_arm(&p->composite_front_arm, p, ARM_FULL, num12);
        p->item_location = front_hand_position(p, mount_offset, ARM_FULL, num12);
        p->item_location.x -= mc.x;
        p->item_location.y -= mc.y;
        k = lerp_f(1.5f, 1.2f, t);
        p->item_location.x *= k;
        p->item_location.y *= k;
        p->item_location.x += mc.x;
        p->item_location.y += mc.y;
        p->item_location.x += dir * lerp_f(8.0f, 2.0f, t);
        flip_for_gravity(p);
        return TR_TICK_OK;
    }
    case 6: {
        /* Player.cs 42021. */
        float num13 = (1.0f - anim) * 6.0f;
        if (num13 > 1.0f)
            num13 = 1.0f;
        p->item_rotation = (1.0f - num13) * dir * 2.0f - 1.4f * dir;
        style_6_7_location(p, fw, mount_offset, num13 >= 0.5f);
        flip_for_gravity(p);
        return TR_TICK_OK;
    }
    case 2: {
        /* Player.cs 42040. The RotatedBy itemLocation is overwritten below. */
        float num14 = 1.0f - anim;
        int32_t s = ARM_FULL;
        tr_tick_vec2_t mc = mounted_center(p, mount_offset);

        if (num14 > 0.25f && num14 <= 0.5f)
            s = ARM_THREE_QUARTERS;
        if (num14 > 0.5f && num14 <= 0.75f)
            s = ARM_QUARTER;
        if (num14 > 0.75f && num14 <= 1.0f)
            s = ARM_NONE;
        set_arm(&p->composite_front_arm, p, s, -pi_f() / 2.0f * dir);
        set_arm(&p->composite_back_arm, p, s, -pi_f() / 2.0f * dir);
        p->item_location.x = mc.x + (float)((stretch_px(s) + 10 - fw / 2) * p->direction);
        p->item_location.y = mc.y + (float)(fh / 2 - 4);
        flip_for_gravity(p);
        return TR_TICK_OK;
    }
    case 11: {
        /* Player.cs 42079. */
        float num16 = (1.0f - anim) * 2.0f;
        int32_t s = stretch_by_quarters(num16);
        tr_tick_vec2_t mc = mounted_center(p, mount_offset);

        set_arm(&p->composite_front_arm, p, s, -pi_f() / 4.0f * dir);
        set_arm(&p->composite_back_arm, p, ARM_FULL, -pi_f() / 16.0f);
        p->item_location.x = mc.x + (float)((stretch_px(s) + 22 - fw / 2) * p->direction);
        p->item_location.y = mc.y + (float)(fh / 2 - 8);
        flip_for_gravity(p);
        return TR_TICK_OK;
    }
    case 3:
        /* Player.cs 42120. */
        if ((double)p->item_animation > (double)p->item_animation_max * 0.666) {
            p->item_location.x = -1000.0f;
            p->item_location.y = -1000.0f;
            p->item_rotation = -1.3f * dir;
        } else {
            float num18;
            p->item_location.x = p->position.x + (float)p->width * 0.5f
                + ((float)fw * 0.5f - 4.0f) * dir;
            p->item_location.y = p->position.y + 24.0f + mount_offset;
            num18 = anim * (float)fw * dir * tr_player_adjusted_item_scale(p, it) * 1.2f
                - (float)(10 * p->direction);
            if (num18 > -4.0f && p->direction == -1)
                num18 = -8.0f;
            if (num18 < 4.0f && p->direction == 1)
                num18 = 8.0f;
            p->item_location.x -= num18;
            p->item_rotation = 0.8f * dir;
            if (it->type == 946 || it->type == 4707)
                p->item_location.x -= (float)(6 * p->direction);
        }
        flip_for_gravity(p);
        return TR_TICK_OK;
    case 4: {
        /* Player.cs 42144. */
        int32_t num19 = 0;
        int32_t num20 = 0;
        if (it->type == 3601)
            num19 = 10;
        if (it->type == 5114) {
            num19 = 10;
            num20 = -2;
        }
        if (it->type == 5120)
            num19 = 10;
        p->item_rotation = 0.0f;
        p->item_location.x = p->position.x + (float)p->width * 0.5f
            + ((float)fw * 0.5f - 9.0f - p->item_rotation * 14.0f * dir - 4.0f
               - (float)num19) * dir;
        p->item_location.y = p->position.y + (float)fh * 0.5f + 4.0f + mount_offset
            + (float)num20;
        flip_for_gravity(p);
        return TR_TICK_OK;
    }
    case 5:
        /* Player.cs 42166. No gravity flip in this arm. */
        if (it->type == 3779)
            return unimp(sim, "useStyle 5 type 3779", 42167);
        if (it->type == 4262)
            return unimp(sim, "useStyle 5 type 4262 gore", 42172);
        if (it->type == 5065)
            return unimp(sim, "useStyle 5 type 5065 dust", 42210);
        if (it->type > -1 && it->type < 5546 && sim->world.item_staff[it->type]) {
            float num22 = it->type == 3476 ? 14.0f : 6.0f;
            tr_tick_vec2_t mc = mounted_center(p, mount_offset);
            float rx = (float)cos((double)p->item_rotation) * num22 * dir;
            float ry = (float)sin((double)p->item_rotation) * num22 * dir;
            p->item_location = mc;
            p->item_location.x += (float)(int32_t)rx;
            p->item_location.y += (float)(int32_t)ry;
        } else {
            tr_tick_vec2_t mc = mounted_center(p, mount_offset);
            p->item_location.x = p->position.x + (float)p->width * 0.5f
                - (float)(p->direction * 2);
            p->item_location.y = mc.y - (float)fh * 0.5f;
        }
        return TR_TICK_OK;
    case 13: {
        /* Player.cs 42236. */
        int32_t use_animation = p->item_animation_max;
        float num24;
        int32_t s = ARM_QUARTER;
        if (p->item_time_max != 0)
            use_animation = p->item_time_max;
        if (use_animation == 0)
            use_animation = it->use_animation;
        if (use_animation == 0)
            return unimp(sim, "useStyle 13 zero useAnimation", 42245);
        num24 = 1.0f - (float)(p->item_animation % use_animation) / (float)use_animation;
        if (num24 > 0.33f && num24 <= 0.66f)
            s = ARM_THREE_QUARTERS;
        if (num24 > 0.66f && num24 <= 1.0f)
            s = ARM_FULL;
        set_arm(&p->composite_front_arm, p, s,
                p->item_rotation * p->grav_dir - pi_f() / 2.0f * dir);
        return TR_TICK_OK;
    }
    case 8:
        return unimp(sim, "useStyle 8 golf", 42255);
    case 12:
        return unimp(sim, "useStyle 12 guitar", 42340);
    case 14:
        return unimp(sim, "useStyle 14 lamp", 42405);
    default:
        /* useStyle 0 / 10 have no arm: nothing is written. */
        if (it->use_style == 0 || it->use_style == 10)
            return TR_TICK_OK;
        return unimp(sim, "useStyle", 41827);
    }
}
