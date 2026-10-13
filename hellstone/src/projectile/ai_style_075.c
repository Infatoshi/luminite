/* Exact port of Projectile.AI_075 (held projectiles).
 * Oracle: Projectile.cs 23365-23366 dispatch, body 47434-48510.
 * Census types: 439, 445, 460, 595, 600, 611, 615, 630, 633, 705, 714, 735, 927.
 *
 * Dust.NewDust screen-culls before its own RNG (Dust.cs 161-165, netMode 0);
 * caller writes still land on Main.dust[6000]. customData is schema-skipped.
 * SoundEngine.PlaySound and Lighting.AddLight / PlotTileLine CastLightOpen
 * are presentation under TerraRL_Headless. Nested fire/PickAmmo/QuickMana
 * arms a fixture does not reach stay fail-closed.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rotate.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const int32_t k_style75_types[] = {
    439, 445, 460, 595, 600, 611, 615, 630, 633, 705, 714, 735, 927
};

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

static tr_tick_vec2_t to_rotation_vec2(float ang)
{
    /* Utils.ToRotationVector2. Utils.cs 447. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)ang);
    v.y = (float)sin((double)ang);
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Vector2.RotatedBy. FNA Vector2.cs / Utils.cs. */
    float c;
    float s;
    tr_tick_vec2_t o;

    c = (float)cos(radians);
    s = (float)sin(radians);
    o.x = v.x * c - v.y * s;
    o.y = v.x * s + v.y * c;
    return o;
}

static int vec2_has_nans(float x, float y)
{
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static float vec_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize static. Multiplies by 1/Length. Vector2.cs 191. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static void vec_normalize_inplace(float *x, float *y)
{
    /* FNA Vector2.Normalize instance. Vector2.cs 198. */
    float val = 1.0f / vec_len(*x, *y);
    *x *= val;
    *y *= val;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp / MathHelper.Lerp. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float lerp_f(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-218. */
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

static tr_tick_vec2_t vec_safe_normalize(float x, float y, float defx, float defy)
{
    tr_tick_vec2_t o;
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        o.x = defx;
        o.y = defy;
        return o;
    }
    vec2_normalize(x, y, &o.x, &o.y);
    return o;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection. Utils.cs 755. */
    return rng_next_float(sim, site) * 2.0f - 1.0f;
}

static int32_t round_even_to_i32(double x)
{
    /* Math.Round(double) MidpointRounding.ToEven. Main.cs 41248. */
    double fl;
    double frac;
    int32_t n;

    if (x < 0.0)
        return -round_even_to_i32(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    if ((n & 1) == 0)
        return n;
    return n + 1;
}

static uint8_t clamp_u8_from_i32(int32_t v)
{
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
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

static void hsl_to_rgb(float hue, float sat, float lum, uint8_t a,
                       uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *oa)
{
    /* Main.hslToRgb. Main.cs 41242-41267. */
    double num;
    double num2;
    double t;
    double c;
    double c2;
    double num3;

    *oa = a;
    if (sat == 0.0f) {
        *r = clamp_u8_from_i32(round_even_to_i32((double)lum * 255.0));
        *g = *r;
        *b = *r;
        return;
    }
    num = (double)hue;
    if (!((double)lum < 0.5))
        num2 = (double)(lum + sat - lum * sat);
    else
        num2 = (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    c = num + 1.0 / 3.0;
    c2 = num;
    num3 = num - 1.0 / 3.0;
    c = hue2rgb(c, t, num2);
    c2 = hue2rgb(c2, t, num2);
    num3 = hue2rgb(num3, t, num2);
    *r = clamp_u8_from_i32(round_even_to_i32(c * 255.0));
    *g = clamp_u8_from_i32(round_even_to_i32(c2 * 255.0));
    *b = clamp_u8_from_i32(round_even_to_i32(num3 * 255.0));
}

static float height_offset_hitbox_center(const tr_tick_player_t *pl)
{
    /* Player.HeightOffsetHitboxCenter. Player.cs 2239-2248. */
    if (pl->mount.active)
        return (float)tr_mount_player_offset_hitbox(pl);
    if (pl->portable_stool_info.is_in_use)
        return (float)(pl->portable_stool_info.height_boost
                       - pl->portable_stool_info.visual_y_offset);
    return 0.0f;
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f + height_offset_hitbox_center(pl);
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
    float dirx;
    float diry;

    /* Player.RotatedRelativePoint. Player.cs 2941-2964. */
    num = reverse ? (0.0f - pl->full_rotation) : pl->full_rotation;
    if (pl->sleeping.is_sleeping)
        num = 0.0f;
    vector.x = pl->position.x + (float)(pl->width / 2);
    vector.y = pl->position.y + (float)pl->height + pl->gfx_off_y;
    num2 = tr_mount_player_offset(pl) / 2 + 4;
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
    dirx = (float)pl->direction;
    diry = pl->grav_dir;
    if (pl->sleeping.is_sleeping) {
        /* PlayerSleepingHelper.GetSleepingOffsetInfo. PlayerSleepingHelper.cs 27-33. */
        out->x += pl->sleeping.visual_offset_of_bed_base.x * dirx;
        out->y += pl->sleeping.visual_offset_of_bed_base.y * diry
            + (float)pl->sleeping.sleeping_index * pl->grav_dir * -4.0f;
    }
    if (pl->sitting.is_sitting) {
        /* PlayerSittingHelper.GetSittingOffsetInfo. PlayerSittingHelper.cs 16-27. */
        float seat;
        float ox;
        float oy;

        ox = (float)(pl->sitting.sitting_index * pl->direction * 8);
        oy = (float)pl->sitting.sitting_index * pl->grav_dir * -4.0f;
        seat = -4.0f;
        seat += (float)tr_f32_to_i32(pl->sitting.offset_for_seat.y);
        ox += pl->sitting.offset_for_seat.x * dirx;
        oy += pl->sitting.offset_for_seat.y * diry;
        out->x += ox;
        out->y += oy + seat;
    }
    (void)sim;
    return TR_TICK_OK;
}

static void fill_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    tr_tick_vec2_t mc;
    int32_t num;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (!pl->pulley || pl->pulley_dir != 2) {
        pl->direction = dir;
    } else {
        if (pl->pulley_dir == 2 && dir == pl->direction)
            return TR_TICK_OK;
        num = (int32_t)(pl->position.x + (float)(pl->width / 2)) / 16 * 16
            + 8 - pl->width / 2;
        if (!sim->ck)
            return TR_TICK_OK;
        fill_collision_ctx(sim, &ctx);
        pos.x = (float)num;
        pos.y = pl->position.y;
        if (!tr_collision_solid_collision(&ctx, pos, pl->width, pl->height)) {
            if (pl->who_am_i == sim->world.my_player)
                sim->world.camera_x = sim->world.camera_x + pl->position.x
                    - (float)num;
            pl->pulley_dir = 1;
            pl->position.x = (float)num;
            pl->direction = dir;
        } else {
            return TR_TICK_OK;
        }
    }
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

static int held_item(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                     const tr_tick_item_t **out)
{
    *out = NULL;
    if (pl->selected_item < 0 || pl->selected_item >= 59)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_075 selectedItem=%d Projectile.cs 47436",
                                (int)pl->selected_item);
    *out = &pl->inventory[pl->selected_item];
    return TR_TICK_OK;
}

static int32_t get_mana_cost(const tr_tick_player_t *pl, const tr_tick_item_t *it)
{
    /* Player.GetManaCost Player.TML.cs 533. */
    float reduce;
    float mult;
    int32_t mana;

    reduce = pl->mana_cost;
    mult = 1.0f;
    if (pl->space_gun && tr_item_sets_is_space_gun(it->type))
        mult = 0.0f;
    if (it->type == 3006 && pl->alt_function_use == 2)
        mult = 2.0f;
    mana = tr_f32_to_i32((float)it->mana * reduce * mult);
    if (mana < 0)
        mana = 0;
    return mana;
}

static int check_mana(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                      const tr_tick_item_t *it, int pay, int *out)
{
    /* Player.CheckMana(item, pay: true). Player.TML.cs 559-589. */
    int32_t amount;

    *out = 0;
    amount = get_mana_cost(pl, it);
    if (pl->stat_mana >= amount) {
        if (pay)
            pl->stat_mana -= amount;
        *out = 1;
        return TR_TICK_OK;
    }
    if (pl->stat_mana < amount && pl->mana_flower)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CheckMana QuickMana Player.TML.cs 577");
    return TR_TICK_OK;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

/* Slot of the last new_dust_real call (6000 when culled). */
/* Per-call scratch, not sim state: written before every read in the same call
 * (docs/mutable-statics.tsv review, npc-combat lane). */
static int32_t s_ai075_ds = 6000;

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    /* Main.dust[the slot new_dust_real just returned]. */
    *out = tr_npc_dust_obj(sim, s_ai075_ds);
    if (!*out)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing Dust.cs 165",
                                (int)s_ai075_ds);
    return TR_TICK_OK;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1 : 0;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = v.x;
    f->u.vec2.y = v.y;
    return 0;
}

static int dust_mul_vel(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x *= s;
    f->u.vec2.y *= s;
    return 0;
}

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += ax;
    f->u.vec2.y += ay;
    return 0;
}

static int dust_add_pos(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *f = ck_obj_field(slot, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += ax;
    f->u.vec2.y += ay;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                          uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(slot, "color");
    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static int new_dust_real(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t w, int32_t h,
                         int32_t type, float sx, float sy, int32_t alpha, float scale)
{
    /* Dust.NewDust(pos, w, h, type, sx, sy, alpha, default / Transparent,
     * scale). Every AI_075 site passes a zero colour. */
    s_ai075_ds = 6000;
    return tr_npc_dust_new(sim, pos.x, pos.y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale,
                           &s_ai075_ds);
}

static tr_tick_vec2_t mouse_world(const tr_tick_sim_t *sim, const tr_tick_player_t *pl)
{
    /* Main.MouseWorld. Main.cs 2703-2709. */
    tr_tick_vec2_t r;
    r.x = sim->world.screen_position.x + (float)sim->world.mouse_x;
    r.y = sim->world.screen_position.y + (float)sim->world.mouse_y;
    if (pl->grav_dir == -1.0f)
        r.y = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y;
    return r;
}

static tr_tick_vec2_t mouse_delta(const tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t origin)
{
    /* Main.screenPosition + (mouseX, mouseY) - origin, gravDir flip.
     * Projectile.cs 47657-47659. */
    tr_tick_vec2_t v;
    v.x = sim->world.screen_position.x + (float)sim->world.mouse_x - origin.x;
    v.y = sim->world.screen_position.y + (float)sim->world.mouse_y - origin.y;
    if (pl->grav_dir == -1.0f)
        v.y = (float)(sim->world.screen_height - sim->world.mouse_y)
            + sim->world.screen_position.y - origin.y;
    return v;
}

static int apply_mouse_velocity(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                tr_tick_projectile_t *proj, tr_tick_vec2_t origin,
                                float speed)
{
    tr_tick_vec2_t value;
    float nx;
    float ny;

    value = mouse_delta(sim, pl, origin);
    vec2_normalize(value.x, value.y, &nx, &ny);
    if (vec2_has_nans(nx, ny)) {
        nx = 0.0f;
        ny = -1.0f;
    }
    nx *= speed;
    ny *= speed;
    if (nx != proj->velocity.x || ny != proj->velocity.y)
        proj->net_update = 1;
    proj->velocity.x = nx;
    proj->velocity.y = ny;
    return TR_TICK_OK;
}

static int spawn_from_parent(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             float x, float y, float vx, float vy, int32_t type,
                             int32_t damage, float ai0, float ai1, int32_t *slot_out)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;
    tr_tick_player_t *pl;
    int32_t owner;

    /* Projectile.cs 47757-47768 / 47728 / 48022. GetProjectileSource_FromThis
     * is EntitySource_Parent. ApplyStatsFromSource stacks parent crit. */
    rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, proj->knock_back,
                           proj->owner, ai0, ai1, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_075 NewProjectile %d slot Projectile.cs 47768",
                                (int)type);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    /* Projectile.TML.cs 155-156: OriginalCritChance / OriginalArmorPenetration
     * stack too. */
    sim->proj_original_crit[slot] += sim->proj_original_crit[proj - sim->projectiles];
    sim->proj_original_armor_pen[slot] += sim->proj_original_armor_pen[proj - sim->projectiles];
    child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
    owner = proj->owner;
    if (owner == sim->world.my_player && owner >= 0
        && owner < TR_TICK_SIM_PLAYER_CAP) {
        /* Player.TryUpdateChannel. Player.cs 43335-43337. */
        pl = &sim->players[owner];
        if (pl->channel_shot_cache.projectile_type_expected == child->type)
            pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
    }
    if (slot_out)
        *slot_out = slot;
    return TR_TICK_OK;
}

static int spawn_orb_459(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float x, float y, float vx, float vy, int32_t damage,
                         float ai1)
{
    return spawn_from_parent(sim, proj, x, y, vx, vy, 459, damage, 0.0f, ai1,
                             NULL);
}

static int ai_075_type_439(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector)
{
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int flag;
    int rc;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 47441-47522. */
    proj->ai[0] += 1.0f;
    num4 = 0;
    if (proj->ai[0] >= 40.0f)
        num4++;
    if (proj->ai[0] >= 80.0f)
        num4++;
    if (proj->ai[0] >= 120.0f)
        num4++;
    num5 = 24;
    num6 = 6;
    proj->ai[1] += 1.0f;
    flag = 0;
    if (proj->ai[1] >= (float)(num5 - num6 * num4)) {
        proj->ai[1] = 0.0f;
        flag = 1;
    }
    proj->frame_counter += 1 + num4;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= 6)
            proj->frame = 0;
    }
    if (proj->sound_delay <= 0) {
        proj->sound_delay = num5 - num6 * num4;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47473. */
    }
    if (proj->ai[1] == 1.0f && proj->ai[0] != 1.0f) {
        tr_tick_vec2_t spinning;
        tr_tick_vec2_t vector2;
        tr_tick_vec2_t dpos;
        int i;

        spinning.x = 24.0f;
        spinning.y = 0.0f;
        spinning = vec_rotated_by(spinning, (double)(proj->rotation - k_pi() / 2.0f));
        vector2.x = center_x(proj) + spinning.x;
        vector2.y = center_y(proj) + spinning.y;
        for (i = 0; i < 2; i++) {
            dpos.x = vector2.x - 8.0f;
            dpos.y = vector2.y - 8.0f;
            rc = new_dust_real(sim, dpos, 16, 16, 135, proj->velocity.x / 2.0f,
                               proj->velocity.y / 2.0f, 100, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            {
                tr_ck_value_t *slot;
                rc = dust_dummy_slot(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (dust_mul_vel(slot, 0.66f) != 0
                    || dust_set_bool(slot, "noGravity", 1) != 0
                    || dust_set_f32(slot, "scale", 1.4f) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000] type 439 Projectile.cs 47481");
                rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (flag && sim->world.my_player == proj->owner) {
        int ok = 0;
        rc = held_item(sim, pl, &it);
        if (rc != TR_TICK_OK)
            return rc;
        if (pl->channel) {
            rc = check_mana(sim, pl, it, 1, &ok);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (pl->channel && ok && !pl->no_items && !player_cced(pl)) {
            /* Projectile.cs 47498-47518: aim at the mouse, then two 440
             * lasers from Center + (Next(-7, 8), Next(-7, 8)). */
            int32_t j;

            rc = apply_mouse_velocity(sim, pl, proj, vector, it->shoot_speed * proj->scale);
            if (rc != TR_TICK_OK)
                return rc;
            for (j = 0; j < 2; j++) {
                float ox = (float)tr_rng_next_range(&sim->main_rand, -7, 8, 47511u);
                float oy = (float)tr_rng_next_range(&sim->main_rand, -7, 8, 47511u);
                float nx, ny;
                tr_tick_vec2_t sp;
                double ang;

                vec2_normalize(proj->velocity.x, proj->velocity.y, &nx, &ny);
                sp.x = nx * 14.0f;
                sp.y = ny * 14.0f;
                ang = tr_rng_next_double(&sim->main_rand, 47513u) * 0.19634954631328583
                      - 0.09817477315664291;
                sp = tr_rotated_by(sp.x, sp.y, ang);
                if (vec2_has_nans(sp.x, sp.y)) {
                    sp.x = 0.0f;
                    sp.y = -1.0f;
                }
                rc = spawn_from_parent(sim, proj, center_x(proj) + ox, center_y(proj) + oy, sp.x,
                                       sp.y, 440, proj->damage, 0.0f, 0.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int ai_075_type_445(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector)
{
    int rc;

    /* Projectile.cs 47524-47622. */
    if (proj->sound_delay <= 0) {
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47526. */
        proj->sound_delay = 23;
    }
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 60.0f)
        proj->local_ai[0] = 0.0f;
    {
        /* Laser drill beam lights. Projectile.cs 47534-47551. */
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float ddx = vector.x - cx, ddy = vector.y - cy;
        float dist = (float)sqrt((double)(ddx * ddx + ddy * ddy));

        if (dist >= 5.0f) {
            float num12 = proj->local_ai[0] / 60.0f;
            float t, v5[3];
            static const float a3[3] = { 0.0f, 1.0f, 0.7f }, b3[3] = { 0.0f, 0.7f, 1.0f };
            int k;

            if (num12 > 0.5f)
                num12 = 1.0f - num12;
            t = 1.0f - num12 * 2.0f;
            for (k = 0; k < 3; k++)
                v5[k] = (a3[k] + (b3[k] - a3[k]) * t) * 0.5f;
            if (dist >= 30.0f) {
                float v6x = cx - vector.x, v6y = cy - vector.y;
                float d2;

                vec_normalize_inplace(&v6x, &v6y);
                d2 = (float)sqrt((double)(ddx * ddx + ddy * ddy)) - 30.0f;
                v6x *= d2;
                v6y *= d2;
                rc = tr_cast_light_line(sim, cx - v6x, cy - v6y, cx, cy, 8.0f, v5[0] * 0.8f,
                                        v5[1] * 0.8f, v5[2] * 0.8f, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = tr_light_add(sim, (int32_t)cx / 16, (int32_t)cy / 16, v5[0], v5[1], v5[2]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sim->world.my_player == proj->owner) {
        if (proj->local_ai[1] > 0.0f)
            proj->local_ai[1] -= 1.0f;
        if (!pl->channel || pl->no_items || player_cced(pl)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->local_ai[1] == 0.0f) {
            /* Laser Drill aim. Projectile.cs 47560-47617. */
            tr_tick_vec2_t v4 = mouse_delta(sim, pl, vector);
            const tr_world_t *w = &sim->ck->world;
            int32_t ttx = sim->world.player_tile_target_x, tty = sim->world.player_tile_target_y;
            int32_t tb, num14, num15, num16, num17, num18 = 12;
            int flag2 = 0;
            float len;

            if (ttx >= 0 && tty >= 0 && ttx < w->width && tty < w->height && w->state
                && (w->state[tr_tile_id(w, ttx, tty)].bits & TR_STATE_ACTIVE) != 0) {
                v4.x = (float)ttx * 16.0f + 8.0f - vector.x;
                v4.y = (float)tty * 16.0f + 8.0f - vector.y;
                proj->local_ai[1] = 2.0f;
            }
            v4.x = v4.x + (proj->velocity.x - v4.x) * 0.7f;
            v4.y = v4.y + (proj->velocity.y - v4.y) * 0.7f;
            if (isnan(v4.x) || isnan(v4.y)) {
                v4.x = -0.0f;
                v4.y = -1.0f;
            }
            len = (float)sqrt((double)(v4.x * v4.x + v4.y * v4.y));
            if (len < 30.0f) {
                float inv = 1.0f / len;

                v4.x = v4.x * inv * 30.0f;
                v4.y = v4.y * inv * 30.0f;
            }
            if (pl->selected_item < 0 || pl->selected_item >= 59)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_075 445 selectedItem Projectile.cs 47580");
            tb = pl->inventory[pl->selected_item].tile_boost;
            num14 = -sim->world.player_tile_range_x - tb + 1;
            num15 = sim->world.player_tile_range_x + tb - 1;
            num16 = -sim->world.player_tile_range_y - tb;
            num17 = sim->world.player_tile_range_y + tb - 1;
            if (v4.x < (float)(num14 * 16 - num18))
                flag2 = 1;
            if (v4.y < (float)(num16 * 16 - num18))
                flag2 = 1;
            if (v4.x > (float)(num15 * 16 + num18))
                flag2 = 1;
            if (v4.y > (float)(num17 * 16 + num18))
                flag2 = 1;
            if (flag2) {
                float inv = 1.0f / (float)sqrt((double)(v4.x * v4.x + v4.y * v4.y));
                float v8x = v4.x * inv, v8y = v4.y * inv, num19 = -1.0f;

                if (v8x < 0.0f && ((float)(num14 * 16 - num18) / v8x < num19 || num19 == -1.0f))
                    num19 = (float)(num14 * 16 - num18) / v8x;
                if (v8x > 0.0f && ((float)(num15 * 16 + num18) / v8x < num19 || num19 == -1.0f))
                    num19 = (float)(num15 * 16 + num18) / v8x;
                if (v8y < 0.0f && ((float)(num16 * 16 - num18) / v8y < num19 || num19 == -1.0f))
                    num19 = (float)(num16 * 16 - num18) / v8y;
                if (v8y > 0.0f && ((float)(num17 * 16 + num18) / v8y < num19 || num19 == -1.0f))
                    num19 = (float)(num17 * 16 + num18) / v8y;
                v4.x = v8x * num19;
                v4.y = v8y * num19;
            }
            if (v4.x != proj->velocity.x || v4.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity = v4;
        }
    }
    return TR_TICK_OK;
}

static int type_460_charge_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                int32_t num20)
{
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t vector11;
    int k;
    int rc;

    /* Projectile.cs 47679-47698. NextDouble before NewDust. */
    spinning.x = 18.0f;
    spinning.y = 0.0f;
    spinning = vec_rotated_by(spinning, (double)(proj->rotation - k_pi() / 2.0f));
    vector11.x = center_x(proj) + spinning.x;
    vector11.y = center_y(proj) + spinning.y;
    for (k = 0; k < num20 + 1; k++) {
        float num24;
        float nd;
        tr_tick_vec2_t rot;
        tr_tick_vec2_t vector12;
        tr_tick_vec2_t dpos;
        tr_tick_vec2_t nrm;
        tr_tick_vec2_t vel;
        tr_ck_value_t *slot;

        num24 = 0.4f;
        if (k % 2 == 1)
            num24 = 0.65f;
        nd = (float)tr_rng_next_double(&sim->main_rand, 47691u);
        rot = to_rotation_vec2(nd * k_twopi());
        vector12.x = vector11.x + rot.x * (12.0f - (float)(num20 * 2));
        vector12.y = vector11.y + rot.y * (12.0f - (float)(num20 * 2));
        dpos.x = vector12.x - 8.0f;
        dpos.y = vector12.y - 8.0f;
        rc = new_dust_real(sim, dpos, 16, 16, 226, proj->velocity.x / 2.0f,
                           proj->velocity.y / 2.0f, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nrm = vec_safe_normalize(vector11.x - vector12.x, vector11.y - vector12.y,
                                 0.0f, 0.0f);
        /* Normalize * 1.5f * (10f - num20 * 2f) / 10f. Projectile.cs 47693. */
        vel.x = nrm.x * 1.5f;
        vel.y = nrm.y * 1.5f;
        vel.x *= (10.0f - (float)num20 * 2.0f);
        vel.y *= (10.0f - (float)num20 * 2.0f);
        /* FNA Vector2 / float multiplies by 1 / divider. */
        vel.x *= 1.0f / 10.0f;
        vel.y *= 1.0f / 10.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0
            || dust_set_bool(slot, "noGravity", 1) != 0
            || dust_set_f32(slot, "scale", num24) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] type 460 charge Projectile.cs 47693");
        rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
        if (rc != TR_TICK_OK)
            return rc;
        /* customData is schema-skipped. Projectile.cs 47696. */
    }
    return TR_TICK_OK;
}

static int type_460_laser_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t vector13;
    int l;
    int rc;

    /* Projectile.cs 47700-47721. NextFloatDirection before NewDust. */
    spinning.x = 14.0f;
    spinning.y = 0.0f;
    spinning = vec_rotated_by(spinning, (double)(proj->rotation - k_pi() / 2.0f));
    vector13.x = center_x(proj) + spinning.x;
    vector13.y = center_y(proj) + spinning.y;
    for (l = 0; l < 2; l++) {
        float num27;
        float num28;
        tr_tick_vec2_t rot;
        tr_tick_vec2_t vector14;
        tr_tick_vec2_t dpos;
        tr_tick_vec2_t nrm;
        tr_tick_vec2_t vel;
        tr_ck_value_t *slot;
        float lerp;

        num27 = 0.35f;
        if (l % 2 == 1)
            num27 = 0.45f;
        num28 = rng_next_float_direction(sim, 47712u);
        rot = to_rotation_vec2(proj->rotation + num28 * (k_pi() / 4.0f) * 0.8f
                               - k_pi() / 2.0f);
        vector14.x = vector13.x + rot.x * 6.0f;
        vector14.y = vector13.y + rot.y * 6.0f;
        dpos.x = vector14.x - 12.0f;
        dpos.y = vector14.y - 12.0f;
        rc = new_dust_real(sim, dpos, 24, 24, 226, proj->velocity.x / 2.0f,
                           proj->velocity.y / 2.0f, 0, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nrm = vec_safe_normalize(vector14.x - vector13.x, vector14.y - vector13.y,
                                 0.0f, 0.0f);
        lerp = lerp_f(1.5f, 9.0f,
                      get_lerp_value(1.0f, 0.0f, fabsf(num28), 1));
        vel.x = nrm.x * lerp;
        vel.y = nrm.y * lerp;
        if (dust_set_vec2(slot, "velocity", vel) != 0
            || dust_set_bool(slot, "noGravity", 1) != 0
            || dust_set_f32(slot, "scale", num27) != 0
            || dust_set_f32(slot, "fadeIn", 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] type 460 laser Projectile.cs 47716");
        /* customData is schema-skipped. Projectile.cs 47719. */
        rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int ai_075_type_460(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector)
{
    int32_t num20;
    int32_t num21;
    int flag3;
    int flag4;
    int flag5;
    int rc;
    const tr_tick_item_t *it = NULL;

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
        if (!flag4)
            proj->ai[1] = 0.0f;
        flag5 = 1;
        rc = held_item(sim, pl, &it);
        if (rc != TR_TICK_OK)
            return rc;
        rc = apply_mouse_velocity(sim, pl, proj, vector,
                                  it->shoot_speed * proj->scale);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->sound_delay <= 0 && !flag4) {
        proj->sound_delay = num21 - num20;
        proj->sound_delay *= 2;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47676. */
    }
    if (proj->ai[0] > 10.0f && !flag4) {
        rc = type_460_charge_dust(sim, proj, num20);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag4) {
        rc = type_460_laser_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag5 && sim->world.my_player == proj->owner) {
        int flag6;
        if (flag3) {
            int ok = 0;
            rc = held_item(sim, pl, &it);
            if (rc != TR_TICK_OK)
                return rc;
            rc = check_mana(sim, pl, it, 1, &ok);
            if (rc != TR_TICK_OK)
                return rc;
            flag6 = ok;
        } else {
            flag6 = 1;
        }
        if (pl->channel && flag6 && !pl->no_items && !player_cced(pl)) {
            int flag7;
            float nx;
            float ny;
            float num35;
            int32_t num36;

            if (proj->ai[0] == 180.0f) {
                int32_t slot;
                float cx;
                float cy;
                int32_t num31;

                cx = center_x(proj);
                cy = center_y(proj);
                vec2_normalize(proj->velocity.x, proj->velocity.y, &nx, &ny);
                if (vec2_has_nans(nx, ny)) {
                    nx = 0.0f;
                    ny = -1.0f;
                }
                num31 = tr_f32_to_i32((float)proj->damage * 1.5f);
                rc = spawn_from_parent(sim, proj, cx, cy, nx, ny, 461, num31,
                                       0.0f, (float)proj->who_am_i, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->ai[1] = (float)slot;
                proj->net_update = 1;
            } else if (flag4) {
                int32_t idx;
                tr_tick_projectile_t *child;

                idx = tr_f32_to_i32(proj->ai[1]);
                if (idx < 0 || idx >= TR_TICK_SIM_PROJECTILE_CAP)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_075 type 460 parent 461 idx Projectile.cs 47739");
                child = &sim->projectiles[idx];
                if (!child->active || child->type != 461) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                    return TR_TICK_OK;
                }
            } else {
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
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int ai_075_type_633(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector)
{
    float num37;
    int flag8;
    int32_t num38;
    int flag9;
    int32_t num40;
    int rc;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 47778-47862. */
    num37 = 30.0f;
    if (proj->ai[0] > 90.0f)
        num37 = 15.0f;
    if (proj->ai[0] > 120.0f)
        num37 = 5.0f;
    rc = held_item(sim, pl, &it);
    if (rc != TR_TICK_OK)
        return rc;
    /* GetTotalDamage(Magic).ApplyTo. Projectile.cs 47789. */
    proj->damage = tr_f32_to_i32(tr_player_total_damage_apply(sim, pl, 5, (float)it->damage));
    proj->ai[0] += 1.0f;
    proj->ai[1] += 1.0f;
    flag8 = 0;
    if (fmodf(proj->ai[0], num37) == 0.0f)
        flag8 = 1;
    num38 = 10;
    flag9 = 0;
    if (fmodf(proj->ai[0], num37) == 0.0f)
        flag9 = 1;
    if (proj->ai[1] >= 1.0f) {
        proj->ai[1] = 0.0f;
        flag9 = 1;
        if (sim->world.my_player == proj->owner) {
            float num39;
            tr_tick_vec2_t value6;
            tr_tick_vec2_t value7;
            tr_tick_vec2_t nvel;
            float nx;
            float ny;

            num39 = it->shoot_speed * proj->scale;
            value6 = mouse_delta(sim, pl, vector);
            vec2_normalize(value6.x, value6.y, &nx, &ny);
            if (vec2_has_nans(nx, ny)) {
                nx = 0.0f;
                ny = -1.0f;
            }
            value7.x = nx;
            value7.y = ny;
            vec2_normalize(proj->velocity.x, proj->velocity.y, &nvel.x, &nvel.y);
            value7 = vec_lerp(value7, nvel, 0.92f);
            vec2_normalize(value7.x, value7.y, &nx, &ny);
            nx *= num39;
            ny *= num39;
            if (nx != proj->velocity.x || ny != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity.x = nx;
            proj->velocity.y = ny;
        }
    }
    proj->frame_counter++;
    num40 = (proj->ai[0] < 120.0f) ? 4 : 1;
    if (proj->frame_counter >= num40) {
        proj->frame_counter = 0;
        if (++proj->frame >= 5)
            proj->frame = 0;
    }
    if (proj->sound_delay <= 0) {
        proj->sound_delay = num38;
        proj->sound_delay *= 2;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47837. */
    }
    if (flag9 && sim->world.my_player == proj->owner) {
        int flag10;
        if (flag8) {
            int ok = 0;
            rc = check_mana(sim, pl, it, 1, &ok);
            if (rc != TR_TICK_OK)
                return rc;
            flag10 = ok;
        } else {
            flag10 = 1;
        }
        if (pl->channel && flag10 && !pl->no_items && !player_cced(pl)) {
            if (proj->ai[0] == 1.0f) {
                /* Last Prism beams. Projectile.cs 47845-47856. */
                float cx = proj->position.x + (float)(proj->width / 2);
                float cy = proj->position.y + (float)(proj->height / 2);
                float nx = proj->velocity.x, ny = proj->velocity.y;
                float inv = 1.0f / sqrtf(nx * nx + ny * ny);
                int32_t pk = (int32_t)(proj - sim->projectiles), m;

                nx *= inv;
                ny *= inv;
                if (nx != nx || ny != ny) {
                    nx = -0.0f;
                    ny = -1.0f;
                }
                for (m = 0; m < 6; m++) {
                    int32_t ps = -1;

                    rc = tr_projectile_new(sim, cx, cy, nx, ny, 632, proj->damage,
                                           proj->knock_back, proj->owner, (float)m, (float)pk,
                                           0.0f, &ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                        sim->projectiles[ps].crit += proj->crit;
                        sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                        sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                        sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
                    }
                }
                proj->net_update = 1;
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int melee_hold_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t dust_type, uint32_t next_site, uint32_t dust_site)
{
    tr_tick_vec2_t vector20;
    tr_tick_vec2_t dpos;
    int rc;
    tr_ck_value_t *slot;

    /* Projectile.cs 47900-47906 / 47945-47951. Next(3) always. */
    vector20.x = center_x(proj) + proj->velocity.x * 3.0f;
    vector20.y = center_y(proj) + proj->velocity.y * 3.0f;
    /* Lighting.AddLight skipped under TerraRL_Headless. */
    if (tr_rng_next_max(&sim->main_rand, 3, next_site) != 0)
        return TR_TICK_OK;
    dpos.x = vector20.x - (float)proj->width / 2.0f;
    dpos.y = vector20.y - (float)proj->height / 2.0f;
    rc = new_dust_real(sim, dpos, proj->width, proj->height, dust_type, proj->velocity.x,
                       proj->velocity.y, 100, 2.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_bool(slot, "noGravity", 1) != 0
        || dust_add_pos(slot, -proj->velocity.x, -proj->velocity.y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] melee hold Projectile.cs %u", dust_site);
    rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int ai_075_melee_hold(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             tr_tick_player_t *pl, tr_tick_vec2_t vector,
                             float *num, int32_t dust_type, uint32_t next_site,
                             uint32_t dust_site)
{
    int rc;
    const tr_tick_item_t *it = NULL;
    float num42;
    tr_tick_vec2_t vec;

    /* Projectile.cs 47864-47907 / 47909-47952. */
    *num = 0.0f;
    if (proj->sprite_direction == -1)
        *num = k_pi();
    if (proj->type < 0 || proj->type >= 1022)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_075 melee hold projFrames Projectile.cs 47869");
    if (++proj->frame >= sim->world.proj_frames[proj->type])
        proj->frame = 0;
    proj->sound_delay--;
    if (proj->sound_delay <= 0) {
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47874. */
        proj->sound_delay = 12;
    }
    if (sim->world.my_player == proj->owner) {
        if (pl->channel && !pl->no_items && !player_cced(pl)) {
            rc = held_item(sim, pl, &it);
            if (rc != TR_TICK_OK)
                return rc;
            num42 = 1.0f;
            if (it->shoot == proj->type)
                num42 = it->shoot_speed * proj->scale;
            vec = mouse_world(sim, pl);
            vec.x -= vector.x;
            vec.y -= vector.y;
            vec_normalize_inplace(&vec.x, &vec.y);
            if (vec2_has_nans(vec.x, vec.y)) {
                vec.x = 1.0f * (float)pl->direction;
                vec.y = 0.0f;
            }
            vec.x *= num42;
            vec.y *= num42;
            if (vec.x != proj->velocity.x || vec.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity = vec;
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Lighting.AddLight(Center + velocity * 3, 0.8, 0.8, 0.8).
     * Projectile.cs 47900-47901, 47945-47946. */
    rc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2) + proj->velocity.x * 3.0f,
                          proj->position.y + (float)(proj->height / 2) + proj->velocity.y * 3.0f,
                          0.8f, 0.8f, 0.8f);
    if (rc != TR_TICK_OK)
        return rc;
    return melee_hold_dust(sim, proj, dust_type, next_site, dust_site);
}

static int ai_075_type_927(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector,
                           float *num, int32_t *num2, float *num3)
{
    int rc;
    const tr_tick_item_t *it = NULL;
    float num46;
    tr_tick_vec2_t vec3;

    /* Projectile.cs 47954-47993. PlotTileLine is lighting. */
    *num = 0.0f;
    proj->scale = proj->ai[1];
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 8.0f)
        proj->ai[0] = 0.0f;
    *num2 = 9;
    *num3 = rng_next_float_direction(sim, 47962u) * k_twopi() * 0.05f;
    proj->sound_delay--;
    if (proj->sound_delay <= 0) {
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 47965. */
        proj->sound_delay = 6;
    }
    if (sim->world.my_player == proj->owner) {
        if (pl->channel && !pl->no_items && !player_cced(pl)) {
            rc = held_item(sim, pl, &it);
            if (rc != TR_TICK_OK)
                return rc;
            num46 = 1.0f;
            if (it->shoot == proj->type)
                num46 = it->shoot_speed;
            vec3 = mouse_world(sim, pl);
            vec3.x -= vector.x;
            vec3.y -= vector.y;
            vec_normalize_inplace(&vec3.x, &vec3.y);
            if (vec2_has_nans(vec3.x, vec3.y)) {
                vec3.x = 1.0f * (float)pl->direction;
                vec3.y = 0.0f;
            }
            vec3.x *= num46;
            vec3.y *= num46;
            if (vec3.x != proj->velocity.x || vec3.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity = vec3;
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int ai_075_type_600(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, tr_tick_vec2_t vector)
{
    int rc;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 47995-48027. */
    proj->ai[0] += 1.0f;
    if (sim->world.my_player == proj->owner && proj->ai[0] == 1.0f) {
        float nx;
        float ny;
        float num49;
        tr_tick_vec2_t vector24;

        rc = held_item(sim, pl, &it);
        if (rc != TR_TICK_OK)
            return rc;
        rc = apply_mouse_velocity(sim, pl, proj, vector,
                                  it->shoot_speed * proj->scale);
        if (rc != TR_TICK_OK)
            return rc;
        num49 = 3.0f;
        vec2_normalize(proj->velocity.x, proj->velocity.y, &nx, &ny);
        nx *= num49;
        ny *= num49;
        if (vec2_has_nans(nx, ny)) {
            nx = 0.0f;
            ny = -1.0f;
        }
        vector24.x = nx;
        vector24.y = ny;
        rc = spawn_from_parent(sim, proj, center_x(proj), center_y(proj),
                               vector24.x, vector24.y, 601, proj->damage,
                               proj->ai[1], 0.0f, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] >= 30.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int ai_075_type_611(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num50;
    tr_tick_vec2_t spinning;
    int rc;

    /* Projectile.cs 48029-48058. PlaySound skipped under Main.dedServ. */
    if (proj->local_ai[1] > 0.0f)
        proj->local_ai[1] -= 1.0f;
    proj->alpha -= 42;
    if (proj->alpha < 0)
        proj->alpha = 0;
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = to_rotation(proj->velocity.x, proj->velocity.y);
    num50 = (to_rotation_vec2(proj->local_ai[0]).x >= 0.0f) ? 1.0f : -1.0f;
    if (proj->ai[1] <= 0.0f)
        num50 *= -1.0f;
    spinning = to_rotation_vec2(num50 * (proj->ai[0] / 30.0f * k_twopi()
                                         - k_pi() / 2.0f));
    spinning.y *= (float)sin((double)proj->ai[1]);
    if (proj->ai[1] <= 0.0f)
        spinning.y *= -1.0f;
    spinning = vec_rotated_by(spinning, (double)proj->local_ai[0]);
    proj->ai[0] += 1.0f;
    if (proj->ai[0] < 30.0f) {
        proj->velocity.x += 48.0f * spinning.x;
        proj->velocity.y += 48.0f * spinning.y;
    } else {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t norm_or_up(float x, float y)
{
    /* Vector2.Normalize; NaN -> -Vector2.UnitY. */
    tr_tick_vec2_t v;

    vec2_normalize(x, y, &v.x, &v.y);
    if (vec2_has_nans(v.x, v.y)) {
        v.x = 0.0f;
        v.y = -1.0f;
    }
    return v;
}

static tr_tick_vec2_t aim_at_mouse(const tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                   tr_tick_vec2_t origin, float speed)
{
    /* Normalize(screenPosition + mouse - origin) (gravDir flip), NaN -> -UnitY, * speed. */
    tr_tick_vec2_t d = mouse_delta(sim, pl, origin);
    tr_tick_vec2_t v = norm_or_up(d.x, d.y);

    v.x *= speed;
    v.y *= speed;
    return v;
}

static int fire_with_ammo(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                          const tr_tick_player_t *pl, const tr_tick_item_t *it, float x, float y,
                          float vx, float vy, int32_t type, int32_t damage, float kb, float ai0,
                          float ai1, int32_t *slot_out)
{
    /* NewProjectile(GetProjectileSource_Item_WithPotentialAmmo(HeldItem, ammo), ...). */
    int32_t ps = 1000;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, kb, proj->owner, ai0, ai1, 0.0f,
                               &ps);

    if (rc != TR_TICK_OK)
        return rc;
    if (ps < 0 || ps >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_075 NewProjectile slot %d", (int)ps);
    rc = tr_player_apply_item_stats(sim, pl, &sim->projectiles[ps], it);
    if (slot_out)
        *slot_out = ps;
    return rc;
}

static int start_pick(tr_tick_sim_t *sim, tr_tick_player_t *pl, const tr_tick_item_t *it,
                      int32_t *proj_to_shoot, float *speed, int *can_shoot, int32_t *damage,
                      float *kb)
{
    /* Player.PickAmmo then GetWeaponKnockback (Player.cs 43657): Math.Max(0,
     * GetTotalKnockback(item.DamageType).ApplyTo(kb)). */
    int32_t used = 0;
    int rc = tr_player_pick_ammo(sim, pl, it, proj_to_shoot, speed, can_shoot, damage, kb,
                                 &used);
    int32_t dc = it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0;

    *kb = tr_player_total_knockback_apply(sim, pl, dc, *kb);
    if (*kb < 0.0f)
        *kb = 0.0f;
    return rc;
}

static int ai_075_type_615(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, float *num, tr_tick_vec2_t vector)
{
    int32_t num51;
    int32_t num52;
    int32_t num53;
    int32_t num54 = -1;
    int flag11;
    int32_t frames;
    int rc;
    int can_shoot;
    const tr_tick_item_t *it = NULL;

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
        if ((int32_t)proj->ai[0] / (num52 - num53 * num51) % 7 == 0)
            num54 = 0;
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
            rc = held_item(sim, pl, &it);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_player_item_has_ammo(sim, pl, it, 1, &can_shoot);
            if (rc != TR_TICK_OK)
                return rc;
            if (!can_shoot) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                /* Projectile.cs 48102-48148. */
                int32_t pts = 14, dmg = tr_player_weapon_damage_of(sim, pl, it);
                float spd = 14.0f, kb = it->knock_back;
                tr_tick_vec2_t sp6, sp7;
                int i;

                rc = start_pick(sim, pl, it, &pts, &spd, &can_shoot, &dmg, &kb);
                if (rc != TR_TICK_OK)
                    return rc;
                sp6 = aim_at_mouse(sim, pl, vector, it->shoot_speed * proj->scale);
                sp6 = vec_rotated_by(sp6, tr_rng_next_double(&sim->main_rand, 48124u)
                                              * 0.13089969754219055 - 0.06544984877109528);
                if (sp6.x != proj->velocity.x || sp6.y != proj->velocity.y)
                    proj->net_update = 1;
                proj->velocity = sp6;
                for (i = 0; i < 1; i++) {
                    tr_tick_vec2_t n = norm_or_up(proj->velocity.x, proj->velocity.y);

                    vec2_normalize(proj->velocity.x, proj->velocity.y, &n.x, &n.y);
                    sp7.x = n.x * spd;
                    sp7.y = n.y * spd;
                    sp7 = vec_rotated_by(sp7, tr_rng_next_double(&sim->main_rand, 48131u)
                                                  * 0.19634954631328583 - 0.09817477315664291);
                    if (vec2_has_nans(sp7.x, sp7.y)) {
                        sp7.x = 0.0f;
                        sp7.y = -1.0f;
                    }
                    rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, sp7.x, sp7.y, pts,
                                        dmg, kb, 0.0f, 0.0f, NULL);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (num54 == 0) {
                    tr_tick_vec2_t n, sp8;

                    vec2_normalize(proj->velocity.x, proj->velocity.y, &n.x, &n.y);
                    sp8.x = n.x * 8.0f;
                    sp8.y = n.y * 8.0f;
                    sp8 = vec_rotated_by(sp8, tr_rng_next_double(&sim->main_rand, 48142u)
                                                  * 0.39269909262657166 - 0.19634954631328583);
                    if (vec2_has_nans(sp8.x, sp8.y)) {
                        sp8.x = 0.0f;
                        sp8.y = -1.0f;
                    }
                    rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, sp8.x, sp8.y, 616,
                                        dmg + 20, kb * 1.25f, 0.0f, 0.0f, NULL);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int type_714_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         tr_tick_vec2_t center3, tr_tick_vec2_t v)
{
    tr_tick_vec2_t vector28;
    tr_tick_vec2_t vector29;
    tr_tick_vec2_t rot;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
    float hue;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t dvel;
    tr_tick_vec2_t zero;

    /* Projectile.cs 48251-48296. NewDustPerfect then dummy writes. */
    rot = to_rotation_vec2(to_rotation(proj->velocity.x, proj->velocity.y));
    vector28.x = center_x(proj) + rot.x * 40.0f;
    vector28.y = center_y(proj) + rot.y * 40.0f;
    rot = to_rotation_vec2(to_rotation(v.x, v.y));
    vector29.x = center3.x + rot.x * 40.0f;
    vector29.y = center3.y + rot.y * 40.0f;
    hue = fmodf(proj->ai[0] / 90.0f, 1.0f);
    if (hue < 0.0f)
        hue += 1.0f;
    hsl_to_rgb(hue, 1.0f, 0.5f, 120, &r, &g, &b, &a);
    zero.x = 0.0f;
    zero.y = 0.0f;
    rc = new_dust_real(sim, vector28, 0, 0, 267, 0.0f, 0.0f, 0, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_vec2(slot, "position", vector28) != 0
        || dust_set_vec2(slot, "velocity", zero) != 0
        || dust_set_color(slot, r, g, b, a) != 0
        || dust_set_f32(slot, "scale", 0.6f) != 0
        || dust_set_f32(slot, "fadeIn", 0.9f) != 0
        || dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] type 714 a Projectile.cs 48256");
    rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
    if (rc != TR_TICK_OK)
        return rc;
    rc = new_dust_real(sim, vector28, 0, 0, 267, 0.0f, 0.0f, 0, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    dvel = vec_rotated_by(proj->velocity, 2.094395160675049);
    /* FNA Vector2 / float multiplies by 1 / divider. */
    dvel.x = -dvel.x * (1.0f / 10.0f);
    dvel.y = -dvel.y * (1.0f / 10.0f);
    if (dust_set_vec2(slot, "position", vector28) != 0
        || dust_set_vec2(slot, "velocity", dvel) != 0
        || dust_set_color(slot, r, g, b, a) != 0
        || dust_set_f32(slot, "scale", 0.6f) != 0
        || dust_set_f32(slot, "fadeIn", 0.7f) != 0
        || dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] type 714 b Projectile.cs 48261");
    rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
    if (rc != TR_TICK_OK)
        return rc;
    rc = new_dust_real(sim, vector28, 0, 0, 267, 0.0f, 0.0f, 0, 1.0f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    dvel = vec_rotated_by(proj->velocity, -2.094395160675049);
    /* FNA Vector2 / float multiplies by 1 / divider. */
    dvel.x = -dvel.x * (1.0f / 10.0f);
    dvel.y = -dvel.y * (1.0f / 10.0f);
    if (dust_set_vec2(slot, "position", vector28) != 0
        || dust_set_vec2(slot, "velocity", dvel) != 0
        || dust_set_color(slot, r, g, b, a) != 0
        || dust_set_f32(slot, "scale", 0.6f) != 0
        || dust_set_f32(slot, "fadeIn", 0.7f) != 0
        || dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] type 714 c Projectile.cs 48267");
    rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (vector28.x != vector29.x || vector28.y != vector29.y) {
        /* Projectile.cs 48273-48295: three dusts at Lerp(v28, v29, 0.8 / 0.5
         * / 0.2), velocity = SafeNormalize(v28 - v29) * 2 * -1. */
        static const float k_t[3] = { 0.8f, 0.5f, 0.2f };
        float nx = vector28.x - vector29.x, ny = vector28.y - vector29.y;
        float inv = 1.0f / (float)sqrt((double)(nx * nx + ny * ny));
        int q;

        nx *= inv;
        ny *= inv;
        for (q = 0; q < 3; q++) {
            tr_tick_vec2_t lp;

            lp.x = vector28.x + (vector29.x - vector28.x) * k_t[q];
            lp.y = vector28.y + (vector29.y - vector28.y) * k_t[q];
            rc = new_dust_real(sim, lp, 0, 0, 267, 0.0f, 0.0f, 0, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_slot(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            dvel.x = nx * 2.0f * -1.0f;
            dvel.y = ny * 2.0f * -1.0f;
            if (dust_set_vec2(slot, "position", lp) != 0
                || dust_set_vec2(slot, "velocity", dvel) != 0
                || dust_set_color(slot, r, g, b, a) != 0
                || dust_set_f32(slot, "scale", 0.6f) != 0
                || dust_set_f32(slot, "fadeIn", 0.9f) != 0
                || dust_set_bool(slot, "noGravity", 1) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000] type 714 lerp Projectile.cs 48276");
            rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int ai_075_type_714(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, float *num, tr_tick_vec2_t vector)
{
    int32_t num57;
    int32_t num58;
    int32_t num59;
    int32_t num60 = -1;
    int flag12;
    int32_t frames;
    int rc;
    tr_tick_vec2_t center3;
    tr_tick_vec2_t v;
    int can_shoot;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 48156-48297. */
    *num = 0.0f;
    if (proj->sprite_direction == -1)
        *num = k_pi();
    proj->ai[0] += 1.0f;
    num57 = 0;
    num58 = 8;
    num59 = 0;
    proj->ai[1] -= 1.0f;
    flag12 = 0;
    if (proj->ai[1] <= 0.0f) {
        int32_t num61;

        proj->ai[1] = (float)(num58 - num59 * num57);
        flag12 = 1;
        num61 = (int32_t)proj->ai[0] / (num58 - num59 * num57);
        num60 = num61 % 7;
    }
    center3.x = center_x(proj);
    center3.y = center_y(proj);
    v = proj->velocity;
    proj->frame_counter += 1 + num57;
    if (proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->type < 0 || proj->type >= 1022)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_075 type 714 projFrames Projectile.cs 48186");
        frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }
    if (proj->sound_delay <= 0 && pl->control_use_item) {
        proj->sound_delay = num58 - num59 * num57;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 48193. */
    }
    if (flag12 && sim->world.my_player == proj->owner) {
        rc = held_item(sim, pl, &it);
        if (rc != TR_TICK_OK)
            return rc;
        can_shoot = 0;
        if (pl->channel && !pl->no_items && !player_cced(pl)) {
            rc = tr_player_item_has_ammo(sim, pl, it, 1, &can_shoot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (can_shoot) {
            /* Projectile.cs 48197-48246. */
            int32_t pts = 134, dmg = tr_player_weapon_damage_of(sim, pl, it);
            float spd = 8.0f, kb = it->knock_back;
            tr_tick_vec2_t sp9, sp10, n;

            if (num60 == 3)
                spd += 1.0f;
            rc = start_pick(sim, pl, it, &pts, &spd, &can_shoot, &dmg, &kb);
            if (rc != TR_TICK_OK)
                return rc;
            sp9 = aim_at_mouse(sim, pl, vector, it->shoot_speed * proj->scale);
            sp9 = vec_rotated_by(sp9, (tr_rng_next_double(&sim->main_rand, 48219u)
                                       * 0.13089969754219055 - 0.06544984877109528) * 0.5);
            if (sp9.x != proj->velocity.x || sp9.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity = sp9;
            vec2_normalize(proj->velocity.x, proj->velocity.y, &n.x, &n.y);
            sp10.x = n.x * spd;
            sp10.y = n.y * spd;
            sp10 = vec_rotated_by(sp10, tr_rng_next_double(&sim->main_rand, 48226u)
                                            * 0.19634954631328583 - 0.09817477315664291);
            if (vec2_has_nans(sp10.x, sp10.y)) {
                sp10.x = 0.0f;
                sp10.y = -1.0f;
            }
            rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, sp10.x, sp10.y, pts, dmg,
                                kb, (float)num60, 0.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
            if (num60 == 5) {
                float num64;

                for (num64 = -1.0f; num64 <= 1.0f; num64 += 2.0f) {
                    tr_tick_vec2_t v27 = vec_rotated_by(
                        sp10, (double)((float)3.14159265358979323846 * 2.0f * num64 * 1.0f / 80.0f));

                    if (vec2_has_nans(sp10.x, sp10.y)) {
                        v27.x = 0.0f;
                        v27.y = -1.0f;
                    }
                    rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, v27.x, v27.y, pts,
                                        dmg, kb, (float)num60, 0.0f, NULL);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            if (num60 == 4) {
                rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, sp10.x, sp10.y, pts,
                                    dmg, kb, (float)num60, 1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return type_714_dust(sim, proj, center3, v);
}

static int ai_075_type_630(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, float *num, tr_tick_vec2_t vector)
{
    int32_t num67;
    int32_t num68;
    int32_t num69;
    int flag13;
    int can_shoot;
    int rc;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 48299-48376. */
    *num = 0.0f;
    if (proj->sprite_direction == -1)
        *num = k_pi();
    proj->ai[0] += 1.0f;
    num67 = 0;
    if (proj->ai[0] >= 40.0f)
        num67++;
    if (proj->ai[0] >= 80.0f)
        num67++;
    if (proj->ai[0] >= 120.0f)
        num67++;
    num68 = 24;
    num69 = 2;
    proj->ai[1] -= 1.0f;
    flag13 = 0;
    if (proj->ai[1] <= 0.0f) {
        proj->ai[1] = (float)(num68 - num69 * num67);
        flag13 = 1;
    }
    rc = held_item(sim, pl, &it);
    if (rc != TR_TICK_OK)
        return rc;
    can_shoot = 0;
    if (pl->channel && !pl->no_items && !player_cced(pl)) {
        rc = tr_player_item_has_ammo(sim, pl, it, 1, &can_shoot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;
    if (proj->sound_delay <= 0 && can_shoot) {
        proj->sound_delay = num68 - num69 * num67;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 48332. */
        proj->local_ai[0] = 12.0f;
    }
    pl->phantasm_time = 2;
    if (flag13 && sim->world.my_player == proj->owner) {
        if (can_shoot) {
            /* Projectile.cs 48339-48370. */
            int32_t pts = 14, dmg = tr_player_weapon_damage_of(sim, pl, it);
            float spd = 14.0f, kb = it->knock_back;
            tr_tick_vec2_t v31;
            int i;

            rc = start_pick(sim, pl, it, &pts, &spd, &can_shoot, &dmg, &kb);
            if (rc != TR_TICK_OK)
                return rc;
            v31 = aim_at_mouse(sim, pl, vector, it->shoot_speed * proj->scale);
            if (v31.x != proj->velocity.x || v31.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity.x = v31.x * 0.55f;
            proj->velocity.y = v31.y * 0.55f;
            for (i = 0; i < 4; i++) {
                tr_tick_vec2_t n, v32;
                float k, rx, ry;
                int32_t slot = -1;

                vec2_normalize(proj->velocity.x, proj->velocity.y, &n.x, &n.y);
                k = 0.6f + (float)tr_rng_next_double(&sim->main_rand, 48361u) * 0.8f;
                v32.x = n.x * spd * k;
                v32.y = n.y * spd * k;
                if (vec2_has_nans(v32.x, v32.y)) {
                    v32.x = 0.0f;
                    v32.y = -1.0f;
                }
                /* Utils.RandomVector2(rand, -15, 15). */
                rx = 30.0f * (float)tr_rng_next_double(&sim->main_rand, 48365u) + -15.0f;
                ry = 30.0f * (float)tr_rng_next_double(&sim->main_rand, 48365u) + -15.0f;
                rc = fire_with_ammo(sim, proj, pl, it, vector.x + rx, vector.y + ry, v32.x, v32.y,
                                    pts, dmg, kb, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->projectiles[slot].no_drop_item = 1;
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int ai_075_type_705(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           tr_tick_player_t *pl, float *num, tr_tick_vec2_t vector)
{
    int32_t item_animation_max;
    int flag14;
    int can_shoot;
    int rc;
    const tr_tick_item_t *it = NULL;

    /* Projectile.cs 48378-48457. */
    *num = 0.0f;
    if (proj->sprite_direction == -1)
        *num = k_pi();
    proj->ai[0] += 1.0f;
    item_animation_max = pl->item_animation_max;
    proj->ai[1] -= 1.0f;
    flag14 = 0;
    if (proj->ai[1] <= 0.0f) {
        proj->ai[1] = (float)item_animation_max;
        flag14 = 1;
    }
    rc = held_item(sim, pl, &it);
    if (rc != TR_TICK_OK)
        return rc;
    can_shoot = 0;
    if (pl->channel && !pl->no_items && !player_cced(pl)) {
        rc = tr_player_item_has_ammo(sim, pl, it, 1, &can_shoot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[0] > 0.0f)
        proj->local_ai[0] -= 1.0f;
    if (proj->sound_delay <= 0 && can_shoot) {
        proj->sound_delay = item_animation_max;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 48399. */
        proj->local_ai[0] = 12.0f;
    }
    if (flag14 && sim->world.my_player == proj->owner) {
        if (can_shoot) {
            /* Projectile.cs 48403-48452. */
            int32_t pts = 14, dmg = tr_player_weapon_damage_of(sim, pl, it), num73 = 2;
            float spd = 12.0f, kb = it->knock_back, num74 = 1.5f;
            tr_tick_vec2_t v35;
            int i;

            rc = start_pick(sim, pl, it, &pts, &spd, &can_shoot, &dmg, &kb);
            if (rc != TR_TICK_OK)
                return rc;
            if (pts == 1)
                pts = 2;
            if (++pl->phantom_phoneix_counter >= 3) {
                pl->phantom_phoneix_counter = 0;
                num73 = 1;
                dmg *= 2;
                num74 = 0.0f;
                proj->ai[1] *= 1.5f;
                pts = 706;
                spd = 16.0f;
            }
            v35 = aim_at_mouse(sim, pl, vector, it->shoot_speed * proj->scale);
            if (v35.x != proj->velocity.x || v35.y != proj->velocity.y)
                proj->net_update = 1;
            proj->velocity.x = v35.x * 0.55f;
            proj->velocity.y = v35.y * 0.55f;
            for (i = 0; i < num73; i++) {
                tr_tick_vec2_t n, v36;
                int32_t slot = -1;

                vec2_normalize(proj->velocity.x, proj->velocity.y, &n.x, &n.y);
                v36.x = n.x * spd;
                v36.y = n.y * spd;
                /* NextVector2Square(-num74, num74): ((max - min) * NextFloat + min) x2. */
                v36.x += (num74 - (0.0f - num74)) * (float)tr_rng_next_double(&sim->main_rand, 48441u)
                    + (0.0f - num74);
                v36.y += (num74 - (0.0f - num74)) * (float)tr_rng_next_double(&sim->main_rand, 48441u)
                    + (0.0f - num74);
                if (vec2_has_nans(v36.x, v36.y)) {
                    v36.x = 0.0f;
                    v36.y = -1.0f;
                }
                rc = fire_with_ammo(sim, proj, pl, it, vector.x, vector.y, v36.x, v36.y, pts, dmg,
                                    kb, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->projectiles[slot].no_drop_item = 1;
            }
        } else {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int type_611_bind_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num78;
    int rc;
    tr_tick_vec2_t dpos;
    tr_tick_vec2_t add;
    tr_ck_value_t *slot;
    float num79;
    int32_t num80;

    /* Projectile.cs 48486-48505. */
    add = to_rotation_vec2(proj->local_ai[0]);
    for (num78 = 0; num78 < 2; num78++) {
        dpos.x = proj->position.x + proj->velocity.x * 2.0f;
        dpos.y = proj->position.y + proj->velocity.y * 2.0f;
        rc = new_dust_real(sim, dpos, proj->width, proj->height, 6, 0.0f, 0.0f, 100, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noGravity", 1) != 0
            || dust_mul_vel(slot, 2.0f) != 0
            || dust_add_vel(slot, add.x, add.y) != 0
            || dust_set_f32(slot, "fadeIn", 1.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] type 611 a Projectile.cs 48488");
        rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    num79 = 18.0f;
    for (num80 = 0; (float)num80 < num79; num80++) {
        if (tr_rng_next_max(&sim->main_rand, 4, 48497u) != 0)
            continue;
        dpos.x = proj->position.x + proj->velocity.x
            + proj->velocity.x * ((float)num80 / num79);
        dpos.y = proj->position.y + proj->velocity.y
            + proj->velocity.y * ((float)num80 / num79);
        rc = new_dust_real(sim, dpos, proj->width, proj->height, 6, 0.0f, 0.0f, 100, 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noGravity", 1) != 0
            || dust_set_f32(slot, "fadeIn", 0.5f) != 0
            || dust_add_vel(slot, add.x, add.y) != 0
            || dust_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] type 611 b Projectile.cs 48499");
        rc = tr_world_dust_typed_sync_slot(sim, s_ai075_ds);
        if (rc != TR_TICK_OK)
            return rc;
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
        /* MountedCenter is re-read after ChangeDir. Projectile.cs 48477. */
        mc = mounted_center(pl);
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
        rc = type_611_bind_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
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
    rc = rotated_relative_point(sim, pl, mc, 0, 1, &vector);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->type == 439) {
        rc = ai_075_type_439(sim, proj, pl, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 445) {
        rc = ai_075_type_445(sim, proj, pl, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 460) {
        rc = ai_075_type_460(sim, proj, pl, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 633) {
        rc = ai_075_type_633(sim, proj, pl, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 595) {
        rc = ai_075_melee_hold(sim, proj, pl, vector, &num, 63, 47902u, 47903u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 735) {
        rc = ai_075_melee_hold(sim, proj, pl, vector, &num, 302, 47947u, 47948u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 927) {
        float lcx, lcy, nx = 0.0f, ny = 0.0f;

        rc = ai_075_type_927(sim, proj, pl, vector, &num, &num2, &num3);
        if (rc != TR_TICK_OK)
            return rc;
        /* v3_1 = (0.5, 0.5, 0.5), PlotTileLine(Center - velocity, Center +
         * velocity.SafeNormalize(Zero) * 80, 16, CastLightOpen).
         * Projectile.cs 47991-47992. */
        lcx = proj->position.x + (float)(proj->width / 2);
        lcy = proj->position.y + (float)(proj->height / 2);
        if (!(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
            && !vec2_has_nans(proj->velocity.x, proj->velocity.y)) {
            nx = proj->velocity.x;
            ny = proj->velocity.y;
            vec_normalize_inplace(&nx, &ny);
        }
        rc = tr_cast_light_line(sim, lcx - proj->velocity.x, lcy - proj->velocity.y,
                                lcx + nx * 80.0f, lcy + ny * 80.0f, 16.0f, 0.5f, 0.5f, 0.5f, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 600) {
        rc = ai_075_type_600(sim, proj, pl, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 611) {
        rc = ai_075_type_611(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 615) {
        rc = ai_075_type_615(sim, proj, pl, &num, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 714) {
        rc = ai_075_type_714(sim, proj, pl, &num, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 630) {
        rc = ai_075_type_630(sim, proj, pl, &num, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 705) {
        rc = ai_075_type_705(sim, proj, pl, &num, vector);
        if (rc != TR_TICK_OK)
            return rc;
    }

    return ai_075_bind(sim, proj, pl, num, num2, num3);
}

/* Shared held-projectile helpers for other AI styles (AI_140). */
int tr_projectile_held_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl, tr_tick_vec2_t *out)
{
    /* player.RotatedRelativePoint(player.MountedCenter): addGfxOffY
     * defaults to true. Player.cs 2941. */
    return rotated_relative_point(sim, pl, mounted_center(pl), 0, 1, out);
}

float tr_projectile_wrap_angle(float angle)
{
    return wrap_angle(angle);
}

tr_tick_vec2_t tr_projectile_mouse_world(const tr_tick_sim_t *sim, const tr_tick_player_t *pl)
{
    return mouse_world(sim, pl);
}
