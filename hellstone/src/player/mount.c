/* Mount.UpdateEffects / UpdateFrame / SetMount / Dismount / CheckMountBuff
 * and the Player.Update mount run-speed and jump arms for Rudolph (type 0,
 * buff 90), Bunny (type 1, buff 128), and Slime (type 3, buff 130).
 *
 * Isolated type-B phases: player.UpdateEffects, player.UpdateFrame,
 * player.MountRunSpeeds, player.CheckMountBuff, player.UpdateJumpHeight,
 * player.JumpMovement. Full Player.Update still returns at UpdateBiomes
 * (Player.cs:14188). Dust.NewDust screen-culls / netMode 2 before RNG
 * (Dust.cs:158-165); post-NewDust dummy writes still draw Main.rand
 * (Mount.cs:4854). Other mount types stay fail-closed.
 *
 * Overlap: player-update-jump-height owns the unmounted UpdateJumpHeight /
 * JumpMovement bodies; this file implements the mount.Active arms.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_MOUNT_COUNT = 54,
    TR_MOUNT_RUDOLPH = 0,
    TR_MOUNT_BUNNY = 1,
    TR_MOUNT_SLIME = 3
};

typedef struct {
    int32_t spawn_dust;
    int spawn_dust_no_gravity;
    int32_t buff;
    int32_t height_boost;
    int32_t flight_time_max;
    float fall_damage;
    float run_speed;
    float dash_speed;
    float acceleration;
    int32_t jump_height;
    float jump_speed;
    int constant_jump;
    int32_t fatigue_max;
    int32_t ability_charge_max;
    int32_t standing_frame_start;
    int32_t standing_frame_count;
    int32_t standing_frame_delay;
    int32_t running_frame_start;
    int32_t running_frame_count;
    int32_t running_frame_delay;
    int32_t flying_frame_start;
    int32_t flying_frame_count;
    int32_t flying_frame_delay;
    int32_t in_air_frame_start;
    int32_t in_air_frame_count;
    int32_t in_air_frame_delay;
    int32_t idle_frame_start;
    int32_t idle_frame_count;
    int32_t idle_frame_delay;
    int idle_frame_loop;
    int32_t swim_frame_start;
    int32_t swim_frame_count;
    int32_t swim_frame_delay;
} tr_mount_data_t;

static const tr_mount_data_t k_rudolph = {
    /* Mount.Initialize mounts[0] Mount.cs:432. Rudolph, buff 90. */
    57, 0, 90, 20, 160, 0.0f, 5.5f, 12.0f, 0.09f, 17, 5.31f, 0, 0, 0,
    0, 1, 12,
    6, 6, 12,
    6, 6, 6,
    1, 1, 12,
    2, 4, 30, 1,
    1, 1, 12
};

static const tr_mount_data_t k_bunny = {
    /* Mount.Initialize mounts[1] Mount.cs:538. Bunny, buff 128. */
    15, 0, 128, 20, 0, 0.8f, 4.0f, 7.8f, 0.13f, 15, 5.01f, 0, 0, 0,
    0, 1, 12,
    0, 7, 12,
    1, 6, 6,
    5, 1, 12,
    0, 0, 0, 0,
    5, 1, 12
};

static const tr_mount_data_t k_slime = {
    /* Mount.Initialize mounts[3] Mount.cs:593. Slime, buff 130. */
    56, 0, 130, 20, 0, 0.5f, 4.0f, 4.0f, 0.18f, 12, 8.25f, 1, 0, 0,
    0, 1, 12,
    0, 4, 12,
    0, 0, 0,
    1, 1, 12,
    0, 0, 0, 0,
    0, 0, 0
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

int tr_mount_supported(int32_t type)
{
    return type == TR_MOUNT_RUDOLPH || type == TR_MOUNT_BUNNY
        || type == TR_MOUNT_SLIME;
}

int tr_mount_is_cart(int32_t type)
{
    /* MountID.Sets.Cart MountID.cs:18. */
    switch (type) {
    case 6:
    case 11:
    case 13:
    case 15:
    case 16:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
    case 30:
    case 31:
    case 32:
    case 33:
    case 34:
    case 35:
    case 36:
    case 38:
    case 39:
    case 51:
    case 53:
        return 1;
    default:
        return 0;
    }
}

static const tr_mount_data_t *mount_data(int32_t type)
{
    if (type == TR_MOUNT_RUDOLPH)
        return &k_rudolph;
    if (type == TR_MOUNT_BUNNY)
        return &k_bunny;
    if (type == TR_MOUNT_SLIME)
        return &k_slime;
    return NULL;
}

int32_t tr_mount_height_boost(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d;

    /* Player.HeightOffsetBoost Player.cs:2260 / Mount.HeightBoost Mount.cs:283. */
    if (!p || !p->mount.active)
        return 0;
    d = mount_data(p->mount.type);
    if (!d)
        return 0;
    return d->height_boost;
}

int32_t tr_mount_player_offset(const tr_tick_player_t *p)
{
    /* Mount.PlayerOffset Mount.cs:253. playerYOffsets from Initialize. */
    static const int32_t k_rudolph_yoff[12] = {
        30, 32, 30, 30, 30, 30, 30, 30, 30, 30, 30, 32
    };
    static const int32_t k_bunny_yoff[7] = { 14, 14, 16, 18, 22, 22, 14 };
    static const int32_t k_slime_yoff[4] = { 20, 22, 20, 18 };
    const int32_t *arr;
    int32_t n;
    int32_t frame;

    if (!p || !p->mount.active)
        return 0;
    if (p->mount.type == TR_MOUNT_RUDOLPH) {
        arr = k_rudolph_yoff;
        n = 12;
    } else if (p->mount.type == TR_MOUNT_BUNNY) {
        arr = k_bunny_yoff;
        n = 7;
    } else if (p->mount.type == TR_MOUNT_SLIME) {
        arr = k_slime_yoff;
        n = 4;
    } else {
        return 0;
    }
    frame = p->mount.frame;
    if (frame < 0 || frame >= n)
        return 0;
    return arr[frame];
}

int32_t tr_mount_player_offset_hitbox(const tr_tick_player_t *p)
{
    /* Mount.PlayerOffsetHitbox Mount.cs:265. */
    if (!p || !p->mount.active)
        return 0;
    if (!tr_mount_supported(p->mount.type))
        return 0;
    return -tr_mount_player_offset(p) + tr_mount_height_boost(p);
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs:161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t px;
    int32_t py;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    px = tr_f32_to_i32(x);
    py = tr_f32_to_i32(y);
    return px < rx + rw && rx < px + 10 && py < ry + rh && ry < py + 10;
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs:165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_add_scale(tr_ck_value_t *dust, float add)
{
    tr_ck_value_t *f;

    if (!dust)
        return;
    f = ck_obj_field(dust, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 += add;
}

static void dust_mul_scale(tr_ck_value_t *dust, float mul)
{
    tr_ck_value_t *f;

    if (!dust)
        return;
    f = ck_obj_field(dust, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 *= mul;
}

static void dust_set_nogravity(tr_ck_value_t *dust)
{
    tr_ck_value_t *f;

    if (!dust)
        return;
    f = ck_obj_field(dust, "noGravity");
    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = 1;
}

static void dust_mul_add_vel(tr_ck_value_t *dust, float mul, float ax, float ay)
{
    tr_ck_value_t *f;

    if (!dust)
        return;
    f = ck_obj_field(dust, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return;
    f->u.vec2.x = f->u.vec2.x * mul + ax;
    f->u.vec2.y = f->u.vec2.y * mul + ay;
}

static void dust_add_vel(tr_ck_value_t *dust, float ax, float ay)
{
    tr_ck_value_t *f;

    if (!dust)
        return;
    f = ck_obj_field(dust, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return;
    f->u.vec2.x += ax;
    f->u.vec2.y += ay;
}

static void player_del_buff(tr_tick_player_t *p, int32_t b)
{
    /* Player.DelBuff is owned by debuffs.c. */
    tr_player_del_buff(p, b);
}

static void player_clear_buff(tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    /* Player.ClearBuff Player.cs:3873. */
    if (type == 0)
        return;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == type)
            player_del_buff(p, i);
    }
}

static int player_try_add_buff(tr_tick_player_t *p, int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t j;
    int row;

    /* Player.AddBuff_ActuallyTryToAddTheBuff Player.cs:3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            row = tr_buff_find(p->buff_type[i]);
            if (row < 0 || !tr_buff_main_debuff(row)) {
                num2 = i;
                break;
            }
        }
        if (num2 == -1)
            return 0;
        for (j = num2; j < TR_PLAYER_MAX_BUFFS; j++) {
            if (p->buff_type[j] == 0) {
                num = j;
                break;
            }
        }
        if (num == -1)
            player_del_buff(p, num2);
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
    return 1;
}

static int player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           int32_t type, int32_t time_to_add)
{
    int32_t i;
    int row;

    /* Player.AddBuff quiet=true Player.cs:3711. Mount.SetMount uses 3600. */
    if (type < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff type %d Player.cs:3713",
                                (int)type);
    if (type < (int32_t)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0]))
        && p->buff_immune[type])
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff IsFedState Player.cs:3717");
    if (tr_buff_sets_longer_expert_debuff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff LongerExpertDebuff Player.cs:3831");
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == 94)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff mana sickness Player.cs:3809");
        if (p->buff_time[i] < time_to_add)
            p->buff_time[i] = time_to_add;
        return TR_TICK_OK;
    }
    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff pet replace Player.cs:3783");
    if (tr_buff_main_melee_buff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff melee replace Player.cs:3770");
    (void)player_try_add_buff(p, type, time_to_add);
    return TR_TICK_OK;
}

static int do_spawn_dust(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         const tr_mount_data_t *d, int32_t type, int is_dismount)
{
    int32_t j;
    int rc;
    tr_ck_value_t *dust = NULL;
    float dust_x;
    float dust_y;

    /* Mount.DoSpawnDust Mount.cs:4797. netMode 2 returns before RNG;
     * identity netMode is 0. */
    (void)is_dismount;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (type == 52)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DoSpawnDust type 52 Mount.cs:4802");
    if (tr_mount_is_cart(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DoSpawnDust Cart gore Mount.cs:4827");
    if (type == 40 || type == 41 || type == 42)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DoSpawnDust horse Mount.cs:4842");
    if (type == 23)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DoSpawnDust type 23 Mount.cs:4824");

    dust_x = p->position.x - 20.0f;
    dust_y = p->position.y;
    if (dust_on_screen(sim, dust_x, dust_y))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DoSpawnDust NewDust on-screen Mount.cs:4853");
    rc = dust_dummy_slot(sim, &dust);
    if (rc != TR_TICK_OK)
        return rc;

    for (j = 0; j < 100; j++) {
        /* Culled NewDust returns 6000; caller still writes dummy scale /
         * gravity / velocity. Mount.cs:4853-4866. */
        dust_add_scale(dust, (float)tr_rng_next_range(&sim->main_rand, -10, 21, 4854u)
                       * 0.01f);
        if (d->spawn_dust_no_gravity) {
            dust_set_nogravity(dust);
        } else if (tr_rng_next_max(&sim->main_rand, 2, 4858u) == 0) {
            dust_mul_scale(dust, 1.3f);
            dust_set_nogravity(dust);
        } else {
            dust_mul_add_vel(dust, 0.5f, 0.0f, 0.0f);
        }
        dust_add_vel(dust, p->velocity.x * 0.8f, p->velocity.y * 0.8f);
    }
    return TR_TICK_OK;
}

static const char *k_md_names[61] = {
    "Minecart", "MinecartDirectional", "MinecartUpgradeAcceleration",
    "MinecartUpgradeDashSpeed", "MinecartUpgradeJumpHeight",
    "MinecartUpgradeJumpSpeed", "MinecartUpgradeRunSpeed",
    "abilityChargeMax", "abilityCooldown", "abilityDuration",
    "acceleration", "blockExtraJumps", "bodyFrame", "buff", "constantJump",
    "dashSpeed", "dashingFrameCount", "dashingFrameDelay", "dashingFrameStart",
    "delegations", "emitsLight", "extraBuff", "fallDamage", "fatigueMax",
    "flightTimeMax", "flyingFrameCount", "flyingFrameDelay", "flyingFrameStart",
    "heightBoost", "idleFrameCount", "idleFrameDelay", "idleFrameLoop",
    "idleFrameStart", "inAirFrameCount", "inAirFrameDelay", "inAirFrameStart",
    "jumpHeight", "jumpSpeed", "lightColor", "playerHeadOffset", "playerXOffset",
    "playerYOffsets", "runSpeed", "runningFrameCount", "runningFrameDelay",
    "runningFrameStart", "spawnDust", "spawnDustNoGravity", "standingFrameCount",
    "standingFrameDelay", "standingFrameStart", "swimFrameCount",
    "swimFrameDelay", "swimFrameStart", "swimSpeed", "textureHeight",
    "textureWidth", "totalFrames", "usesHover", "xOffset", "yOffset"
};

static const char k_md_type[] = "Terraria.Mount+MountData";
static const char k_deleg_type[] = "Terraria.Mount+MountDelegatesData";
static const char k_vec3_type[] = "Microsoft.Xna.Framework.Vector3";
static const char k_i32arr_type[] =
    "System.Int32[], System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e";
static const char *k_vec3_names[3] = { "X", "Y", "Z" };

static tr_ck_value_t k_md_fields[3][61];
static tr_ck_value_t k_md_light[3][3];
static tr_ck_value_t k_md_yoff_items[3][12];
static int32_t k_md_yoff_len[3];
static tr_ck_value_t k_md_deleg;
static int k_md_inited;

static void ck_bool(tr_ck_value_t *v, int b)
{
    memset(v, 0, sizeof(*v));
    v->kind = TR_CK_KIND_BOOL;
    v->b = b ? 1u : 0u;
}

static void ck_i32(tr_ck_value_t *v, int32_t x)
{
    memset(v, 0, sizeof(*v));
    v->kind = TR_CK_KIND_I32;
    v->u.i32 = x;
}

static void ck_f32(tr_ck_value_t *v, float x)
{
    memset(v, 0, sizeof(*v));
    v->kind = TR_CK_KIND_F32;
    v->u.f32 = x;
}

static void init_mount_data_templates(void)
{
    int t;
    int i;
    const int32_t *yoff[3];
    int32_t yoff_n[3];
    static const int32_t y_rudolph[12] = {
        30, 32, 30, 30, 30, 30, 30, 30, 30, 30, 30, 32
    };
    static const int32_t y_bunny[7] = { 14, 14, 16, 18, 22, 22, 14 };
    static const int32_t y_slime[4] = { 20, 22, 20, 18 };
    const tr_mount_data_t *ds[3];

    if (k_md_inited)
        return;
    k_md_inited = 1;
    memset(&k_md_deleg, 0, sizeof(k_md_deleg));
    k_md_deleg.kind = TR_CK_KIND_OBJECT;
    k_md_deleg.n = 0;
    k_md_deleg.u.object.type_name = k_deleg_type;
    k_md_deleg.u.object.type_len = (int32_t)(sizeof(k_deleg_type) - 1);
    ds[0] = &k_rudolph;
    ds[1] = &k_bunny;
    ds[2] = &k_slime;
    yoff[0] = y_rudolph;
    yoff[1] = y_bunny;
    yoff[2] = y_slime;
    yoff_n[0] = 12;
    yoff_n[1] = 7;
    yoff_n[2] = 4;
    for (t = 0; t < 3; t++) {
        const tr_mount_data_t *d = ds[t];
        tr_ck_value_t *f = k_md_fields[t];
        int32_t n = yoff_n[t];

        k_md_yoff_len[t] = n;
        for (i = 0; i < n; i++)
            ck_i32(&k_md_yoff_items[t][i], yoff[t][i]);
        for (i = 0; i < 3; i++)
            ck_f32(&k_md_light[t][i], 1.0f);
        memset(f, 0, sizeof(k_md_fields[t]));
        ck_bool(&f[0], 0);
        ck_bool(&f[1], 0);
        ck_f32(&f[2], 0.1f);
        ck_f32(&f[3], 20.0f);
        ck_i32(&f[4], 15);
        ck_f32(&f[5], 5.15f);
        ck_f32(&f[6], 20.0f);
        ck_i32(&f[7], d->ability_charge_max);
        ck_i32(&f[8], 0);
        ck_i32(&f[9], 0);
        ck_f32(&f[10], d->acceleration);
        ck_bool(&f[11], 0);
        ck_i32(&f[12], 3);
        ck_i32(&f[13], d->buff);
        ck_bool(&f[14], d->constant_jump);
        ck_f32(&f[15], d->dash_speed);
        ck_i32(&f[16], 0);
        ck_i32(&f[17], 0);
        ck_i32(&f[18], 0);
        f[19] = k_md_deleg;
        ck_bool(&f[20], 0);
        ck_i32(&f[21], 0);
        ck_f32(&f[22], d->fall_damage);
        ck_i32(&f[23], d->fatigue_max);
        ck_i32(&f[24], d->flight_time_max);
        ck_i32(&f[25], d->flying_frame_count);
        ck_i32(&f[26], d->flying_frame_delay);
        ck_i32(&f[27], d->flying_frame_start);
        ck_i32(&f[28], d->height_boost);
        ck_i32(&f[29], d->idle_frame_count);
        ck_i32(&f[30], d->idle_frame_delay);
        ck_bool(&f[31], d->idle_frame_loop);
        ck_i32(&f[32], d->idle_frame_start);
        ck_i32(&f[33], d->in_air_frame_count);
        ck_i32(&f[34], d->in_air_frame_delay);
        ck_i32(&f[35], d->in_air_frame_start);
        ck_i32(&f[36], d->jump_height);
        ck_f32(&f[37], d->jump_speed);
        memset(&f[38], 0, sizeof(f[38]));
        f[38].kind = TR_CK_KIND_OBJECT;
        f[38].n = 3;
        f[38].u.object.type_name = k_vec3_type;
        f[38].u.object.type_len = (int32_t)(sizeof(k_vec3_type) - 1);
        f[38].u.object.names = k_vec3_names;
        f[38].u.object.fields = k_md_light[t];
        ck_i32(&f[39], 22);
        ck_i32(&f[40], 0);
        memset(&f[41], 0, sizeof(f[41]));
        f[41].kind = TR_CK_KIND_ARRAY;
        f[41].n = n;
        f[41].u.seq.type_name = k_i32arr_type;
        f[41].u.seq.type_len = (int32_t)(sizeof(k_i32arr_type) - 1);
        f[41].u.seq.rank = 1;
        f[41].u.seq.lengths = &k_md_yoff_len[t];
        f[41].u.seq.items = k_md_yoff_items[t];
        ck_f32(&f[42], d->run_speed);
        ck_i32(&f[43], d->running_frame_count);
        ck_i32(&f[44], d->running_frame_delay);
        ck_i32(&f[45], d->running_frame_start);
        ck_i32(&f[46], d->spawn_dust);
        ck_bool(&f[47], d->spawn_dust_no_gravity);
        ck_i32(&f[48], d->standing_frame_count);
        ck_i32(&f[49], d->standing_frame_delay);
        ck_i32(&f[50], d->standing_frame_start);
        ck_i32(&f[51], d->swim_frame_count);
        ck_i32(&f[52], d->swim_frame_delay);
        ck_i32(&f[53], d->swim_frame_start);
        ck_f32(&f[54], 0.0f);
        ck_i32(&f[55], 0);
        ck_i32(&f[56], 0);
        ck_i32(&f[57], d == &k_rudolph ? 12 : (d == &k_bunny ? 7 : 4));
        ck_bool(&f[58], 0);
        ck_i32(&f[59], d == &k_rudolph ? 13 : 1);
        ck_i32(&f[60], d == &k_rudolph ? -7 : (d == &k_bunny ? 4 : 11));
    }
}

static int md_index_for_type(int32_t type)
{
    if (type == TR_MOUNT_RUDOLPH)
        return 0;
    if (type == TR_MOUNT_BUNNY)
        return 1;
    if (type == TR_MOUNT_SLIME)
        return 2;
    return -1;
}

static tr_ck_value_t *find_mount_data_field(tr_tick_sim_t *sim, int32_t who)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *players = NULL;
    tr_ck_value_t *pobj;
    tr_ck_value_t *mount;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.player") == 0) {
            players = &sec->fields[i].value;
            break;
        }
    }
    if (!players || players->kind != TR_CK_KIND_ARRAY || who < 0 || who >= players->n)
        return NULL;
    pobj = &players->u.seq.items[who];
    mount = ck_obj_field(pobj, "mount");
    if (!mount)
        return NULL;
    return ck_obj_field(mount, "_data");
}

static void install_mount_data(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type)
{
    tr_ck_value_t *dst;
    int idx;

    init_mount_data_templates();
    idx = md_index_for_type(type);
    if (idx < 0)
        return;
    dst = find_mount_data_field(sim, p->who_am_i);
    if (!dst)
        return;
    if (dst->kind == TR_CK_KIND_OBJECT)
        return;
    memset(dst, 0, sizeof(*dst));
    dst->kind = TR_CK_KIND_OBJECT;
    dst->n = 61;
    dst->u.object.type_name = k_md_type;
    dst->u.object.type_len = (int32_t)(sizeof(k_md_type) - 1);
    dst->u.object.names = k_md_names;
    dst->u.object.fields = k_md_fields[idx];
}

static void mount_reset(tr_tick_player_t *p)
{
    /* Mount.Reset Mount.cs:408. */
    p->mount.active = 0;
    p->mount.type = -1;
    p->mount.flip_draw = 0;
    p->mount.frame = 0;
    p->mount.frame_counter = 0.0f;
    p->mount.frame_extra = 0;
    p->mount.frame_extra_counter = 0.0f;
    p->mount.frame_state = 0;
    p->mount.fly_time = 0;
    p->mount.idle_time = 0;
    p->mount.idle_time_next = -1;
    p->mount.fatigue_max = 0.0f;
    p->mount.ability_charging = 0;
    p->mount.ability_charge = 0;
    p->mount.aiming = 0;
    p->mount.should_super_cart = 0;
}

int tr_mount_dismount(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    const tr_mount_data_t *d;
    int32_t type;
    int rc;

    /* Mount.Dismount Mount.cs:4679. */
    if (!p->mount.active)
        return TR_TICK_OK;
    if (tr_mount_is_cart(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dismount Cart Mount.cs:4691");
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dismount type %d Mount.cs:4679",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    type = p->mount.type;
    p->mount.active = 0;
    player_clear_buff(p, d->buff);
    p->full_rotation = 0.0f;
    p->full_rotation_origin.x = 0.0f;
    p->full_rotation_origin.y = 0.0f;
    rc = do_spawn_dust(sim, p, d, type, 1);
    if (rc != TR_TICK_OK)
        return rc;
    mount_reset(p);
    p->position.y += (float)p->height;
    p->height = 42;
    p->position.y -= (float)p->height;
    return TR_TICK_OK;
}

int tr_mount_set(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type, int face_left)
{
    const tr_mount_data_t *d;
    int32_t i;
    int rc;

    /* Mount.SetMount Mount.cs:4715. */
    (void)face_left;
    if (p->mount.type == type || type <= -1 || type >= TR_MOUNT_COUNT)
        return TR_TICK_OK;
    if (type == 5 && p->wet)
        return TR_TICK_OK;
    if (!tr_mount_supported(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SetMount type %d Mount.cs:4715",
                                (int)type);
    d = mount_data(type);
    if (p->mount.active) {
        const tr_mount_data_t *old;

        if (!tr_mount_supported(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED SetMount switch from type %d Mount.cs:4720",
                                    (int)p->mount.type);
        old = mount_data(p->mount.type);
        player_clear_buff(p, old->buff);
        if (tr_mount_is_cart(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED SetMount Cart switch Mount.cs:4722");
        p->full_rotation = 0.0f;
        p->full_rotation_origin.x = 0.0f;
        p->full_rotation_origin.y = 0.0f;
    } else {
        p->mount.active = 1;
    }
    p->mount.fly_time = 0;
    p->mount.type = type;
    p->mount.fatigue_max = (float)d->fatigue_max;
    install_mount_data(sim, p, type);
    if (tr_mount_is_cart(type) && !face_left)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SetMount Cart extraBuff Mount.cs:4740");
    rc = player_add_buff(sim, p, d->buff, 3600);
    if (rc != TR_TICK_OK)
        return rc;
    p->mount.flip_draw = 0;
    p->position.y += (float)p->height;
    for (i = 0; i < 3; i++)
        p->shadow_pos[i].y += (float)p->height;
    p->height = 42 + d->height_boost;
    p->position.y -= (float)p->height;
    for (i = 0; i < 3; i++)
        p->shadow_pos[i].y -= (float)p->height;
    p->available_advanced_shadows_count = 0;
    if (type == 7 || type == 8)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SetMount type %d rotation Mount.cs:4775",
                                (int)type);
    return do_spawn_dust(sim, p, d, type, 0);
}

int tr_mount_check_buff(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int32_t i;
    int rc;

    /* Mount.CheckMountBuff Mount.cs:4010. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->mount.type == -1)
        return TR_TICK_OK;
    if (!tr_mount_supported(p->mount.type)) {
        if (!p->mount.active)
            return TR_TICK_OK;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckMountBuff type %d Mount.cs:4010",
                                (int)p->mount.type);
    }
    d = mount_data(p->mount.type);
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == d->buff)
            return TR_TICK_OK;
    }
    return tr_mount_dismount(sim, p);
}

static void ability_recovery(tr_tick_player_t *p, const tr_mount_data_t *d)
{
    /* Mount.AbilityRecovery Mount.cs:2295. */
    if (p->mount.ability_charging) {
        if (p->mount.ability_charge < d->ability_charge_max)
            p->mount.ability_charge++;
    } else if (p->mount.ability_charge > 0) {
        p->mount.ability_charge--;
    }
    if (p->mount.ability_cooldown > 0)
        p->mount.ability_cooldown--;
    if (p->mount.ability_duration > 0)
        p->mount.ability_duration--;
}

int tr_mount_update_effects(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int rc;

    /* Mount.UpdateEffects Mount.cs:3641. Player.UpdateEffects harness
     * calls this even when inactive. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->mount.active) {
        p->auto_jump = 0;
        p->mount.should_super_cart = 0;
        return TR_TICK_OK;
    }
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateEffects type %d Mount.cs:3654",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    p->auto_jump = d->constant_jump ? 1 : 0;
    p->mount.should_super_cart = 0;
    /* types 0/1/3 have no switch arm. MountLoader.UpdateEffects is empty. */
    return TR_TICK_OK;
}

static int intended_grounded_frame(const tr_tick_player_t *p)
{
    /* Mount.GetIntendedGroundedFrame Mount.cs:3425. */
    if (p->velocity.x == 0.0f
        || ((p->slippy || p->slippy2 || p->wind_pushed)
            && !p->control_left && !p->control_right))
        return 0;
    return 1;
}

static int update_frame_body(tr_tick_sim_t *sim, tr_tick_player_t *p, int state)
{
    const tr_mount_data_t *d;
    float num26;

    /* Mount.UpdateFrame Mount.cs:2771. MountLoader.UpdateFrame is true. */
    d = mount_data(p->mount.type);
    if (!d)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateFrame type %d Mount.cs:2771",
                                (int)p->mount.type);
    if (p->mount.frame_state != state) {
        p->mount.frame_state = state;
        if (p->mount.type != 48 || (state != 1 && state != 2))
            p->mount.frame_counter = 0.0f;
    }
    if (state != 0)
        p->mount.idle_time = 0;

    switch (state) {
    case 0:
        if (d->idle_frame_count != 0) {
            if (p->mount.idle_time == 0)
                p->mount.idle_time_next = tr_rng_next_range(&sim->main_rand, 900, 1500, 3193u);
            p->mount.idle_time++;
        }
        p->mount.frame_counter += 1.0f;
        if (d->idle_frame_count != 0
            && p->mount.idle_time >= p->mount.idle_time_next) {
            int32_t num30;
            float num29;

            num29 = (float)d->idle_frame_delay;
            num30 = (int32_t)((float)(p->mount.idle_time - p->mount.idle_time_next)
                              / num29);
            if (num30 >= d->idle_frame_count) {
                if (d->idle_frame_loop) {
                    p->mount.idle_time = p->mount.idle_time_next;
                    p->mount.frame = d->idle_frame_start;
                } else {
                    p->mount.frame_counter = 0.0f;
                    p->mount.frame = d->standing_frame_start;
                    p->mount.idle_time = 0;
                }
            } else {
                p->mount.frame = d->idle_frame_start + num30;
                if (d->idle_frame_loop) {
                    if (p->mount.frame < d->idle_frame_start
                        || p->mount.frame >= d->idle_frame_start + d->idle_frame_count)
                        p->mount.frame = d->idle_frame_start;
                } else if (p->mount.frame < d->standing_frame_start
                           || p->mount.frame >= d->standing_frame_start
                               + d->standing_frame_count) {
                    p->mount.frame = d->standing_frame_start;
                }
            }
        } else {
            if (p->mount.frame_counter > (float)d->standing_frame_delay) {
                p->mount.frame_counter -= (float)d->standing_frame_delay;
                p->mount.frame++;
            }
            if (p->mount.frame < d->standing_frame_start
                || p->mount.frame >= d->standing_frame_start + d->standing_frame_count)
                p->mount.frame = d->standing_frame_start;
        }
        return TR_TICK_OK;
    case 1:
        num26 = fabsf(p->velocity.x);
        p->mount.frame_counter += num26;
        if (num26 >= 0.0f) {
            if (p->mount.frame_counter > (float)d->running_frame_delay) {
                p->mount.frame_counter -= (float)d->running_frame_delay;
                p->mount.frame++;
            }
            if (p->mount.frame < d->running_frame_start
                || p->mount.frame >= d->running_frame_start + d->running_frame_count)
                p->mount.frame = d->running_frame_start;
        } else {
            if (p->mount.frame_counter < 0.0f) {
                p->mount.frame_counter += (float)d->running_frame_delay;
                p->mount.frame--;
            }
            if (p->mount.frame < d->running_frame_start
                || p->mount.frame >= d->running_frame_start + d->running_frame_count)
                p->mount.frame = d->running_frame_start + d->running_frame_count - 1;
        }
        return TR_TICK_OK;
    case 3:
        p->mount.frame_counter += 1.0f;
        if (p->mount.frame_counter > (float)d->flying_frame_delay) {
            p->mount.frame_counter -= (float)d->flying_frame_delay;
            p->mount.frame++;
        }
        if (p->mount.frame < d->flying_frame_start
            || p->mount.frame >= d->flying_frame_start + d->flying_frame_count)
            p->mount.frame = d->flying_frame_start;
        return TR_TICK_OK;
    case 2:
        p->mount.frame_counter += 1.0f;
        if (p->mount.frame_counter > (float)d->in_air_frame_delay) {
            p->mount.frame_counter -= (float)d->in_air_frame_delay;
            p->mount.frame++;
        }
        if (p->mount.frame < d->in_air_frame_start
            || p->mount.frame >= d->in_air_frame_start + d->in_air_frame_count)
            p->mount.frame = d->in_air_frame_start;
        return TR_TICK_OK;
    case 4:
        if (d->swim_frame_count == 0 && d->swim_frame_delay == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateFrame swim type %d Mount.cs:3348",
                                    (int)p->mount.type);
        p->mount.frame_counter += 1.0f;
        if (p->mount.frame_counter > (float)d->swim_frame_delay) {
            p->mount.frame_counter -= (float)d->swim_frame_delay;
            p->mount.frame++;
        }
        if (p->mount.frame < d->swim_frame_start
            || p->mount.frame >= d->swim_frame_start + d->swim_frame_count)
            p->mount.frame = d->swim_frame_start;
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateFrame state %d Mount.cs:3179",
                                state);
    }
}

static int can_hover(const tr_tick_player_t *p, const tr_mount_data_t *d)
{
    /* Mount.CanHover Mount.cs:2240. usesHover is false for 0/1/3. */
    (void)p;
    (void)d;
    return 0;
}

int tr_mount_update_frame(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int rc;
    int state;

    /* Isolated PlayerFrame mount arm Player.cs:29886 without type-0 dust. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->mount.active)
        return TR_TICK_OK;
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateFrame type %d Player.cs:29886",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    if (p->velocity.y != 0.0f) {
        if (p->mount.fly_time > 0 && p->jump == 0 && p->control_jump
            && !can_hover(p, d)) {
            /* TryBeginningFlight no-ops when !CanHover Mount.cs:3409. */
            rc = update_frame_body(sim, p, 3);
            if (rc != TR_TICK_OK)
                return rc;
            if (p->mount.frame_state == 3 || p->mount.frame_state == 2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED TryLanding Player.cs:29928");
            return TR_TICK_OK;
        }
        if (p->wet)
            return update_frame_body(sim, p, 4);
        rc = update_frame_body(sim, p, 2);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->mount.frame_state == 3 || p->mount.frame_state == 2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED TryLanding Player.cs:29936");
        return TR_TICK_OK;
    }
    state = intended_grounded_frame(p);
    return update_frame_body(sim, p, state);
}

int tr_mount_run_speeds(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int rc;

    /* Player.Update mount run-speed block Player.cs:22209. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!p->mount.active)
        return TR_TICK_OK;
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MountRunSpeeds type %d Player.cs:22209",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    p->rocket_boots = 0;
    p->vanity_rocket_boots = 0;
    p->wings = 0;
    p->wings_logic = 0;
    p->max_run_speed = d->run_speed;
    p->acc_run_speed = d->dash_speed;
    p->run_acceleration = d->acceleration;
    if (p->mount.type == 12)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MountFishron run speed Player.cs:22217");
    ability_recovery(p, d);
    if (tr_mount_is_cart(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MountRunSpeeds Cart Player.cs:22223");
    if (p->mount.type == 8)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateDrill Player.cs:22238");
    return TR_TICK_OK;
}

static int32_t mount_jump_height(const tr_tick_player_t *p, const tr_mount_data_t *d)
{
    int32_t num;

    /* Mount.JumpHeight Mount.cs:2179. */
    num = d->jump_height;
    if (p->mount.type == 0)
        num += (int32_t)(fabsf(p->velocity.x) / 4.0f);
    else if (p->mount.type == 1)
        num += (int32_t)(fabsf(p->velocity.x) / 2.5f);
    return num;
}

static float mount_jump_speed(const tr_tick_player_t *p, const tr_mount_data_t *d)
{
    float num;

    /* Mount.JumpSpeed Mount.cs:2205. */
    num = d->jump_speed;
    if (p->mount.type == 0 || p->mount.type == 1)
        num += fabsf(p->velocity.x) / 7.0f;
    return num;
}

int tr_mount_try_apply_jump_height(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int *applied)
{
    const tr_mount_data_t *d;

    /* Player.UpdateJumpHeight mount arm Player.cs:16543. */
    if (!applied)
        return TR_TICK_ERR_ARG;
    *applied = 0;
    if (!p->mount.active)
        return TR_TICK_OK;
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED mount.Active UpdateJumpHeight type %d Player.cs:16543",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    sim->world.player_jump_height = mount_jump_height(p, d);
    sim->world.player_jump_speed = mount_jump_speed(p, d);
    *applied = 1;
    return TR_TICK_OK;
}
