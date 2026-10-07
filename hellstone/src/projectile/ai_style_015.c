/* Exact port of Projectile.VanillaAI aiStyle 15 (ProjAIStyleID.Flail).
 * Oracle: Projectile.cs 18854-18856 dispatch, AI_015_Flails 30990-31318,
 * AI_015_HandleMovementCollision 30925-30981, AI_015_Flails_Dust 31522-31581.
 * Census ai_styles.json projectile style=15.
 *
 * Supported types: 25 Ball O' Hurt, 26 Blue Moon, 35 Sunfury, 63 Dao of Pow,
 * 154 Flower Pow, 247 Flairon, 757 Solar Eruption, 947/948 Cool Whip.
 * Other flail types fail closed. Dust.NewDust is screen-culled before RNG;
 * Main.rand draws that sit before NewDust still run. SoundEngine is skipped
 * under Main.dedServ. Channeling spin, Solar Eruption spawn, Flairon bubble
 * spawn, and the swing-out tile-impact explosion stay fail-closed until a
 * fixture reaches them.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style15_types[] = {
    25, 26, 35, 63, 154, 247, 757, 947, 948
};

/* (float)Math.PI and (float)(Math.PI * 2.0). MathHelper.cs 45, 60. */
static const float k_pi = 3.14159274f;
static const float k_two_pi = 6.28318548f;

int tr_projectile_style15_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style15_types) / sizeof(k_style15_types[0]); i++) {
        if (k_style15_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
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
    /* FNA Vector2.Normalize. Vector2.cs 712-716. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static void vec2_move_towards(float cx, float cy, float tx, float ty,
                              float max_move, float *ox, float *oy)
{
    /* Utils.MoveTowards. Utils.cs 1022-1029. */
    float dx = tx - cx;
    float dy = ty - cy;
    if (vec2_len(dx, dy) < max_move) {
        *ox = tx;
        *oy = ty;
        return;
    }
    vec2_safe_normalize(dx, dy, 0.0f, 0.0f, &dx, &dy);
    *ox = cx + dx * max_move;
    *oy = cy + dy * max_move;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float proj_center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float mounted_center_x(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter
     * is 0 without a mount or portable stool. */
    return pl->position.x + (float)(pl->width / 2);
}

static float mounted_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + 21.0f;
}

static int player_cced(const tr_tick_player_t *pl)
{
    /* Player.CCed. Player.cs 2321-2327. */
    if (!pl->frozen && !pl->webbed && !pl->custom_c_ced)
        return pl->stoned ? 1 : 0;
    return 1;
}

static void set_proj_center(tr_tick_projectile_t *proj, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static void change_dir(tr_tick_player_t *pl, int32_t dir)
{
    /* Player.ChangeDir. Player.cs 35069-35101. Pulley arm is fail-closed
     * by the caller if pulley is set. */
    if (dir == pl->direction)
        return;
    pl->direction = dir;
    /* TML 1.4.5 forward-port. Player.cs 35098-35101. 0 * -1 is -0. */
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    pl->item_location.x = mounted_center_x(pl)
        + (mounted_center_x(pl) - pl->item_location.x);
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3100. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static void reset_local_npc_hit_immunity(tr_tick_projectile_t *proj)
{
    /* Projectile.ResetLocalNPCHitImmunity. Projectile.cs 30983-30988. */
    int i;
    for (i = 0; i < 200; i++)
        proj->local_npc_immunity[i] = 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_nogravity_scale_vel(tr_tick_sim_t *sim, float scale)
{
    tr_ck_value_t *slot = NULL;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= scale;
    v->u.vec2.y *= scale;
    return TR_TICK_OK;
}

static int flails_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       int do_fast_throw_dust)
{
    int rc;

    /* AI_015_Flails_Dust. Projectile.cs 31522-31581. */
    if (proj->type == 25) {
        int32_t max_value = 15;
        if (do_fast_throw_dust)
            max_value = 1;
        if (tr_rng_next_max(&sim->main_rand, max_value, 31529u) == 0) {
            if (dust_on_screen(sim, proj->position)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_015 Dust.NewDust on-screen Projectile.cs 31530");
            }
            /* Culled NewDust returns 6000 with no extra field writes. */
        }
        return TR_TICK_OK;
    }
    if (proj->type == 757) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 Dust type=757 Projectile.cs 31532");
    }
    if (proj->type == 26) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 Dust.NewDust on-screen Projectile.cs 31558");
        }
        /* Projectile.cs 31558-31561. Dummy slot then noGravity and /= 2. */
        rc = dust_dummy_nogravity_scale_vel(sim, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (proj->type == 948 && !proj->wet) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 Dust.NewDust on-screen Projectile.cs 31564");
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 Dust type=948 Projectile.cs 31564");
    }
    if (proj->type == 35) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 Dust.NewDust on-screen Projectile.cs 31571");
        }
        rc = dust_dummy_nogravity_scale_vel(sim, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (proj->type == 154) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 Dust.NewDust on-screen Projectile.cs 31577");
        }
        rc = dust_dummy_nogravity_scale_vel(sim, 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int flails_type247_extras(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                 tr_tick_player_t *pl, int *flag)
{
    float num20;
    int32_t i;

    /* Projectile.cs 31263-31297. */
    *flag = 0;
    num20 = (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.01f;
    proj->rotation += (proj->velocity.x > 0.0f) ? num20 : (0.0f - num20);
    if (proj->ai[0] == 0.0f)
        proj->rotation += k_two_pi / 15.0f * (float)pl->direction;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 20.0f) {
        proj->local_ai[0] = 17.0f;
        for (i = 0; i < 200; i++) {
            if (i >= sim->npc_count)
                break;
            if (!sim->npcs[i].active)
                continue;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 type=247 NPC chase Projectile.cs 31278");
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_015(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float mcx;
    float mcy;
    float pcx;
    float pcy;
    int do_fast_throw_dust = 0;
    int flag = 1;
    int flag2 = 0;
    int32_t num = 10;
    float num2 = 24.0f;
    float num3 = 800.0f;
    float num4 = 3.0f;
    float num5 = 16.0f;
    float num6 = 6.0f;
    float num7 = 48.0f;
    float num8 = 1.0f;
    float num9 = 14.0f;
    int32_t num11 = 10;
    int32_t num12 = 15;
    int32_t num13 = 10;
    float num15;
    int32_t ai0;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 15 has no sim");
    if (!tr_projectile_style15_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 15 type=%d Projectile.cs 30990",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 15 owner=%d Projectile.cs 30992",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    pcx = player_center_x(pl);
    pcy = player_center_y(pl);
    /* Projectile.cs 30993-30996. */
    if (!pl->active || pl->dead || pl->no_items || player_cced(pl)
        || vec2_dist(proj_center_x(proj), proj_center_y(proj), pcx, pcy) > 900.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 30998-31001. */
    if (sim->world.my_player == proj->owner && sim->world.map_fullscreen) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 31003-31006. */
    if (proj->type == 948 && proj->wet && !proj->lava_wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 type=948 wet convert Projectile.cs 31003");
    }

    mcx = mounted_center_x(pl);
    mcy = mounted_center_y(pl);

    /* Projectile.cs 31026-31077. Per-type range and speed. */
    switch (proj->type) {
    case 947:
    case 948:
        num = 13;
        num2 = 12.0f;
        num5 = 8.0f;
        num7 = 13.0f;
        break;
    case 25:
        num = 15;
        num2 = 14.0f;
        num5 = 10.0f;
        num7 = 15.0f;
        break;
    case 154:
        num = 15;
        num2 = 15.0f;
        num5 = 11.0f;
        num7 = 16.0f;
        break;
    case 26:
        num = 15;
        num2 = 16.0f;
        num5 = 12.0f;
        num7 = 16.0f;
        break;
    case 35:
        num = 15;
        num2 = 17.0f;
        num5 = 14.0f;
        num7 = 18.0f;
        break;
    case 63:
        num = 13;
        num2 = 21.0f;
        num5 = 20.0f;
        num7 = 24.0f;
        num12 = 12;
        break;
    case 757:
        num = 13;
        num2 = 22.0f;
        num5 = 22.0f;
        num7 = 26.0f;
        num12 = 12;
        break;
    case 247:
        num = 13;
        num2 = 23.0f;
        num12 = 12;
        break;
    default:
        break;
    }

    /* ProjectileLoader.FlailStats is a no-op without mods. Projectile.cs 31080. */

    /* Projectile.cs 31086: 1f / player.inverseMeleeSpeed. */
    num15 = 1.0f / tr_player_inverse_melee_speed(sim, pl);
    num2 *= num15;
    num8 *= num15;
    num9 *= num15;
    num4 *= num15;
    num5 *= num15;
    num6 *= num15;
    num7 *= num15;
    (void)num6;
    (void)num7;
    (void)num8;
    (void)num9;
    (void)num12;

    /* Projectile.cs 31096. */
    proj->local_npc_hit_cooldown = num11;

    if (pl->pulley) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 ChangeDir pulley Projectile.cs 35075");
    }

    ai0 = tr_f32_to_i32(proj->ai[0]);
    switch (ai0) {
    case 0: {
        float origin_x;
        float origin_y;
        float mouse_x;
        float mouse_y;
        float dir_x;
        float dir_y;
        int32_t new_dir;

        /* Projectile.cs 31098-31127. */
        flag2 = 1;
        if (proj->owner != sim->world.my_player) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 case 0 remote owner Projectile.cs 31100");
        }
        if (pl->channel) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 case 0 channel spin Projectile.cs 31117");
        }

        origin_x = mcx;
        origin_y = mcy;
        mouse_x = (float)sim->world.mouse_x + sim->world.screen_position.x;
        mouse_y = (float)sim->world.mouse_y + sim->world.screen_position.y;
        if (pl->grav_dir == -1.0f) {
            mouse_y = sim->world.screen_position.y
                + (float)sim->world.screen_height - (float)sim->world.mouse_y;
        }
        /* origin.DirectionTo(mouseWorld).SafeNormalize(UnitX * direction). */
        vec2_normalize(mouse_x - origin_x, mouse_y - origin_y, &dir_x, &dir_y);
        vec2_safe_normalize(dir_x, dir_y, (float)pl->direction, 0.0f,
                            &dir_x, &dir_y);
        new_dir = (dir_x > 0.0f) ? 1 : -1;
        change_dir(pl, new_dir);
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
        proj->velocity.x = dir_x * num2 + pl->velocity.x;
        proj->velocity.y = dir_y * num2 + pl->velocity.y;
        set_proj_center(proj, mcx, mcy);
        proj->net_update = 1;
        reset_local_npc_hit_immunity(proj);
        proj->local_npc_hit_cooldown = num13;
        break;
    }
    case 1: {
        int flag3;

        /* Projectile.cs 31128-31154. */
        do_fast_throw_dust = 1;
        flag3 = proj->ai[1] >= (float)num;
        proj->ai[1] += 1.0f;
        flag3 = flag3
            || (vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy)
                >= num3);
        if (pl->control_use_item) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 case 1 controlUseItem Projectile.cs 31132");
        }
        if (flag3) {
            if (proj->owner == sim->world.my_player && proj->type == 757) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_015 type=757 NewProjectile Projectile.cs 31148");
            }
            proj->ai[0] = 2.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
            proj->velocity.x *= 0.3f;
            proj->velocity.y *= 0.3f;
        }
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        proj->local_npc_hit_cooldown = num13;
        break;
    }
    case 2: {
        float dist;
        float dir_x;
        float dir_y;
        float vx;
        float vy;

        /* Projectile.cs 31156-31175. */
        dist = vec2_dist(proj_center_x(proj), proj_center_y(proj), mcx, mcy);
        /* DirectionTo then SafeNormalize re-normalizes. Projectile.cs 31157. */
        vec2_normalize(mcx - proj_center_x(proj), mcy - proj_center_y(proj),
                       &dir_x, &dir_y);
        vec2_safe_normalize(dir_x, dir_y, 0.0f, 0.0f, &dir_x, &dir_y);
        if (dist <= num5) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (pl->control_use_item) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 case 2 controlUseItem Projectile.cs 31163");
        }
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
        vec2_move_towards(proj->velocity.x, proj->velocity.y,
                          dir_x * num5, dir_y * num5, num4, &vx, &vy);
        proj->velocity.x = vx;
        proj->velocity.y = vy;
        change_dir(pl, (pcx < proj_center_x(proj)) ? 1 : -1);
        break;
    }
    case 3:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 case 3 Projectile.cs 31177");
    case 4:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 case 4 Projectile.cs 31216");
    case 5:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 case 5 Projectile.cs 31236");
    case 6:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 case 6 Projectile.cs 31249");
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 ai[0]=%d Projectile.cs 31097",
                                (int)ai0);
    }

    if (proj->type == 247) {
        rc = flails_type247_extras(sim, proj, pl, &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 31299-31316. */
    proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = proj->direction;
    proj->owner_hit_check = flag2 ? 1 : 0;
    if (flag) {
        if (vec2_len(proj->velocity.x, proj->velocity.y) > 1.0f)
            proj->rotation = vec2_to_rotation(proj->velocity.x, proj->velocity.y)
                + proj->velocity.x * 0.1f;
        else
            proj->rotation += proj->velocity.x * 0.1f;
    }

    proj->time_left = 2;
    pl->held_proj = proj->who_am_i;
    set_dummy_item_time(pl, 2);
    {
        float from_x;
        float from_y;
        vec2_normalize(proj_center_x(proj) - mcx, proj_center_y(proj) - mcy,
                       &from_x, &from_y);
        pl->item_rotation = vec2_to_rotation(from_x, from_y);
        if (proj_center_x(proj) < mcx)
            pl->item_rotation += k_pi;
        pl->item_rotation = wrap_angle(pl->item_rotation);
    }
    return flails_dust(sim, proj, do_fast_throw_dust);
}

int tr_projectile_ai_style_015_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int32_t num2 = 0;
    tr_tick_vec2_t vector;
    float num3 = 0.2f;
    int i;
    int rc;
    tr_tick_vec2_t saved;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 15 collide has no sim");
    if (!tr_projectile_style15_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 15 type=%d Projectile.cs 14919",
                                (int)proj->type);
    }

    /* AI_015_HandleMovementCollision. Projectile.cs 30925-30981. */
    vector = proj->velocity;
    if (proj->ai[0] == 1.0f || proj->ai[0] == 5.0f)
        num3 = 0.4f;
    if (proj->ai[0] == 6.0f)
        num3 = 0.0f;

    if (last.x != proj->velocity.x) {
        if (fabsf(last.x) > 4.0f)
            num2 = 1;
        proj->velocity.x = (0.0f - last.x) * num3;
        proj->local_ai[0] += 1.0f;
    }
    if (last.y != proj->velocity.y) {
        if (fabsf(last.y) > 4.0f)
            num2 = 1;
        proj->velocity.y = (0.0f - last.y) * num3;
        proj->local_ai[0] += 1.0f;
    }

    if (proj->ai[0] == 1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 swing-out tile impact Projectile.cs 30953");
    }

    if (num2 > 0) {
        proj->net_update = 1;
        saved = proj->velocity;
        proj->velocity = vector;
        for (i = 0; i < num2; i++) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity = saved;
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 30971. */
    }

    if (proj->ai[0] != 3.0f && proj->ai[0] != 0.0f && proj->ai[0] != 5.0f
        && proj->ai[0] != 6.0f && proj->local_ai[0] >= 10.0f) {
        proj->ai[0] = 4.0f;
        proj->net_update = 1;
    }

    if (proj->wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 wetVelocity bounce Projectile.cs 30979");
    }
    return TR_TICK_OK;
}
