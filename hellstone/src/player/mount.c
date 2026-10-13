/* Mount.UpdateEffects / UpdateFrame / SetMount / Dismount / CheckMountBuff
 * / DoSpawnDust and Player.Update mount run-speed, drill, landing, and
 * jump-height arms. Mount.Initialize table (types 0-53) lives in
 * mount_data.inc. Player.AddBuff is tr_player_add_buff in debuffs.c.
 *
 * Isolated type-B phases: player.UpdateEffects, player.UpdateFrame,
 * player.MountRunSpeeds, player.CheckMountBuff, player.UpdateJumpHeight,
 * player.JumpMovement. Full Player.Update still returns at UpdateBiomes
 * (Player.cs:14188). Dust.NewDust screen-culls / netMode 2 before RNG
 * (Dust.cs:158-165); post-NewDust dummy writes still draw Main.rand
 * (Mount.cs:4854). Gore.NewGore runs at netMode 0 (Gore.cs:1092).
 * Nested arms a fixture does not reach stay fail-closed.
 *
 * Overlap: player-update-jump-height owns the unmounted UpdateJumpHeight /
 * JumpMovement bodies; this file implements the mount.Active arms.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"

#include "terraria/collision_tile.h"
#include "terraria/tile_collision.h"
#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/world/tile_dust.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_MOUNT_COUNT = 54,
    TR_DUST_DUMMY = 6000,
    TR_GORE_CAP = 600,
    TR_EXTRA_JUMP_FLIPPER = 0,
    TR_EXTRA_JUMP_BASILISK = 1,
    TR_EXTRA_JUMP_GOAT = 2,
    TR_EXTRA_JUMP_SANTANK = 3,
    TR_EXTRA_JUMP_UNICORN = 4
};

typedef struct {
    int32_t spawn_dust;
    int spawn_dust_no_gravity;
    int32_t buff;
    int32_t extra_buff;
    int32_t height_boost;
    int32_t flight_time_max;
    float fall_damage;
    float run_speed;
    float dash_speed;
    float acceleration;
    int32_t jump_height;
    float jump_speed;
    float swim_speed;
    int constant_jump;
    int32_t fatigue_max;
    int32_t ability_charge_max;
    int32_t ability_cooldown;
    int32_t ability_duration;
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
    int32_t dashing_frame_start;
    int32_t dashing_frame_count;
    int32_t dashing_frame_delay;
    int minecart;
    int minecart_directional;
    int uses_hover;
    int block_extra_jumps;
    int emits_light;
    int32_t x_offset;
    int32_t y_offset;
    int32_t player_head_offset;
    int32_t body_frame;
    int32_t total_frames;
    float light_r;
    float light_g;
    float light_b;
} tr_mount_data_t;

#include "mount_data.inc"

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
    return type >= 0 && type < TR_MOUNT_COUNT;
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
    if (!tr_mount_supported(type))
        return NULL;
    return &k_mounts[type];
}

int32_t tr_mount_x_offset(int32_t type)
{
    /* MountData.xOffset. */
    const tr_mount_data_t *d = mount_data(type);
    return d ? d->x_offset : 0;
}

float tr_mount_ability_charge(const tr_tick_player_t *p)
{
    /* Mount.AbilityCharge Mount.cs:380: _abilityCharge / abilityChargeMax. */
    const tr_mount_data_t *d = mount_data(p->mount.type);
    if (!d)
        return 0.0f;
    return (float)p->mount.ability_charge / (float)d->ability_charge_max;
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

int32_t tr_mount_type_height_boost(int32_t type)
{
    /* Mount.GetHeightBoost Mount.cs 2170-2176. */
    const tr_mount_data_t *d = mount_data(type);
    return d ? d->height_boost : 0;
}

int32_t tr_mount_player_offset(const tr_tick_player_t *p)
{
    /* Mount.PlayerOffset Mount.cs:253. playerYOffsets from Initialize. */
    int32_t n;
    int32_t frame;

    if (!p || !p->mount.active)
        return 0;
    if (!tr_mount_supported(p->mount.type))
        return 0;
    n = k_mount_yoff_n[p->mount.type];
    frame = p->mount.frame;
    if (frame < 0 || frame >= n)
        return 0;
    return k_mount_yoff[p->mount.type][frame];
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
    return tr_ck_obj_field_fast(obj, name);
}

static void ck_set_bool(tr_ck_value_t *obj, const char *name, int b)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = b ? 1u : 0u;
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t x)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = x;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float x)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = x;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void ck_set_color(tr_ck_value_t *obj, const char *name,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static void ck_set_rect_xywh(tr_ck_value_t *obj, const char *name,
                             int32_t x, int32_t y, int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_RECT) {
        f->u.rect.x = x;
        f->u.rect.y = y;
        f->u.rect.w = w;
        f->u.rect.h = h;
    }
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

static int dust_array(tr_tick_sim_t *sim, tr_ck_value_t **arr_out)
{
    tr_ck_section_t *sec;
    int32_t i;

    *arr_out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            *arr_out = &sec->fields[i].value;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

/* Mirror a mutated tree slot into the typed tick store (dust_update.c). */
static int dust_sync(tr_tick_sim_t *sim, tr_ck_value_t *dust)
{
    tr_ck_value_t *arr;
    int rc;

    if (!dust)
        return TR_TICK_OK;
    rc = dust_array(sim, &arr);
    if (rc != TR_TICK_OK)
        return rc;
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || !arr->u.seq.items
        || dust < arr->u.seq.items
        || dust >= arr->u.seq.items + arr->n)
        return TR_TICK_OK;
    return tr_world_dust_typed_sync_slot(sim,
        (int32_t)(dust - arr->u.seq.items));
}

static int dust_add_scale(tr_tick_sim_t *sim, tr_ck_value_t *dust, float add)
{
    tr_ck_value_t *f;

    if (!dust)
        return TR_TICK_OK;
    f = ck_obj_field(dust, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 += add;
    return dust_sync(sim, dust);
}

static int dust_mul_scale(tr_tick_sim_t *sim, tr_ck_value_t *dust, float mul)
{
    tr_ck_value_t *f;

    if (!dust)
        return TR_TICK_OK;
    f = ck_obj_field(dust, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 *= mul;
    return dust_sync(sim, dust);
}

static int dust_set_nogravity(tr_tick_sim_t *sim, tr_ck_value_t *dust)
{
    ck_set_bool(dust, "noGravity", 1);
    return dust_sync(sim, dust);
}

static int dust_mul_add_vel(tr_tick_sim_t *sim, tr_ck_value_t *dust, float mul,
                            float ax, float ay)
{
    tr_ck_value_t *f;

    if (!dust)
        return TR_TICK_OK;
    f = ck_obj_field(dust, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return TR_TICK_OK;
    f->u.vec2.x = f->u.vec2.x * mul + ax;
    f->u.vec2.y = f->u.vec2.y * mul + ay;
    return dust_sync(sim, dust);
}

static int dust_add_vel(tr_tick_sim_t *sim, tr_ck_value_t *dust, float ax,
                        float ay)
{
    tr_ck_value_t *f;

    if (!dust)
        return TR_TICK_OK;
    f = ck_obj_field(dust, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return TR_TICK_OK;
    f->u.vec2.x += ax;
    f->u.vec2.y += ay;
    return dust_sync(sim, dust);
}

static int dust_mul_vel(tr_tick_sim_t *sim, tr_ck_value_t *dust, float mul)
{
    return dust_mul_add_vel(sim, dust, mul, 0.0f, 0.0f);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat Utils.cs:754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int extra_jump_enable(tr_tick_player_t *p, int idx, int set_available)
{
    /* ExtraJumpState.Enable ExtraJumpState.cs:54. accFlipper also sets
     * Available Player.cs:1856. */
    if (idx < 0 || idx >= 10)
        return TR_TICK_ERR_STATE;
    p->extra_jumps[idx].enabled = 1;
    if (set_available)
        p->extra_jumps[idx].available = 1;
    return TR_TICK_OK;
}

/* WorldGen.InAPlaceWithWind(position, width, height) WorldGen.cs
 * 65117-65149. -1 when the box leaves the tile array (C# would throw). */
static int place_with_wind(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t x0 = (int32_t)(p->position.x / 16.0f);
    int32_t y0 = (int32_t)(p->position.y / 16.0f);
    int32_t x1 = (int32_t)((p->position.x + (float)p->width) / 16.0f);
    int32_t y1 = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    int32_t i, j;
    int blows = (double)y0 < sim->world.world_surface;

    if (sim->world.remix_world)
        blows = !blows;
    if (!blows)
        return 0;
    for (i = x0; i <= x1; i++) {
        for (j = y0; j <= y1; j++) {
            size_t id;
            if (i < 0 || j < 0 || i >= w->width || j >= w->height)
                return -1;
            id = tr_tile_id(w, i, j);
            if (w->liquid[id].amount > 0
                || (w->wall_type[id] > 0 && !tr_wall_sets_allows_wind(w->wall_type[id])))
                return 0;
        }
    }
    return 1;
}

/* Player.MountFishronSpecial Player.cs:2834. -1 as place_with_wind. */
static int mount_fishron_special(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    if (p->stat_life >= p->stat_life_max2 / 2
        && (!p->wet || p->lava_wet || p->honey_wet)
        && !p->dripping
        && !(p->mount_fishron_special_counter > 0.0f)) {
        if (sim->world.raining)
            return place_with_wind(sim, p);
        return 0;
    }
    return 1;
}

static int on_track(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Minecart.OnTrack Minecart.cs:1085. _trackMagnetOffset (25,26). */
    float vx;
    float vy;
    int32_t tx;
    int32_t ty;
    const tr_world_t *w;
    size_t id;

    vx = p->position.x + (float)(p->width / 2);
    vy = p->position.y + (float)(p->height / 2) + 26.0f;
    tx = tr_f32_to_i32(vx / 16.0f);
    ty = tr_f32_to_i32(vy / 16.0f);
    if (!sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!w->tile_type || tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
        return 0;
    id = tr_tile_id(w, tx, ty);
    return w->tile_type[id] == 314;
}

static void fill_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    ctx->up = sim->world.collision_up ? 1 : 0;
    ctx->down = sim->world.collision_down ? 1 : 0;
    ctx->stair = sim->world.collision_stair ? 1 : 0;
    ctx->stair_fall = sim->world.collision_stair_fall ? 1 : 0;
    ctx->sloping = sim->world.collision_sloping ? 1 : 0;
    ctx->honey = sim->world.collision_honey ? 1 : 0;
    ctx->shimmer = sim->world.collision_shimmer ? 1 : 0;
}

static void store_collision_ctx(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1 : 0;
    sim->world.collision_down = ctx->down ? 1 : 0;
    sim->world.collision_stair = ctx->stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx->sloping ? 1 : 0;
    sim->world.collision_honey = ctx->honey ? 1 : 0;
    sim->world.collision_shimmer = ctx->shimmer ? 1 : 0;
}

int tr_mount_can_mount(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                       int32_t type, int *out)
{
    const tr_mount_data_t *d;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num;

    /* Mount.CanMount Mount.cs:4893 = Player.CanFitSpace heightBoost
     * Player.cs:4254. gravDir default 1. */
    if (!out)
        return TR_TICK_ERR_ARG;
    *out = 0;
    if (!sim || !p)
        return TR_TICK_ERR_ARG;
    if (!tr_mount_supported(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanMount type %d Mount.cs:4893",
                                (int)type);
    d = mount_data(type);
    if (!d)
        return TR_TICK_ERR_STATE;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "world tiles missing CanFitSpace Player.cs:4257");
    num = 42 + d->height_boost;
    pos.x = p->position.x + p->velocity.x;
    pos.y = p->position.y + (float)(p->height - num) + p->velocity.y;
    fill_collision_ctx(sim, &ctx);
    *out = tr_collision_is_clear_spot_test(&ctx, pos, 16.0f, p->width, num,
                                           1, 1, 1, 1, 0);
    store_collision_ctx(sim, &ctx);
    return TR_TICK_OK;
}

static int new_dust(tr_tick_sim_t *sim, float px, float py, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                    float scale, tr_ck_value_t **dust_out, int32_t *idx_out)
{
    /* Dust.NewDust Dust.cs:144-275. */
    tr_ck_value_t *arr = NULL;
    tr_ck_value_t *dust;
    int32_t i;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t result;
    int32_t max_draw;
    int rc;

    if (dust_out)
        *dust_out = NULL;
    if (idx_out)
        *idx_out = 6000;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!dust_on_screen(sim, px, py)) {
        rc = dust_dummy_slot(sim, &dust);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_out)
            *dust_out = dust;
        return TR_TICK_OK;
    }
    rc = dust_array(sim, &arr);
    if (rc != TR_TICK_OK)
        return rc;
    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing Dust.cs:165");
    max_draw = sim->world.max_dust_to_draw;
    if (max_draw <= 0)
        max_draw = 6000;
    result = 6000;
    for (i = 0; i < arr->n && i < 6000; i++) {
        tr_ck_value_t *active;

        dust = &arr->u.seq.items[i];
        if (dust->kind != TR_CK_KIND_OBJECT)
            continue;
        active = ck_obj_field(dust, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && active->b)
            continue;
        if ((double)i > (double)max_draw * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, 174u) != 0)
                return TR_TICK_OK;
        } else if ((double)i > (double)max_draw * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, 178u) != 0)
                return TR_TICK_OK;
        } else if ((double)i > (double)max_draw * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, 182u) == 0)
                return TR_TICK_OK;
        } else if ((double)i > (double)max_draw * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, 186u) == 0)
                return TR_TICK_OK;
        } else if ((double)i > (double)max_draw * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, 190u) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        num2 = width;
        num3 = height;
        if (num2 < 5)
            num2 = 5;
        if (num3 < 5)
            num3 = 5;
        result = i;
        ck_set_f32(dust, "fadeIn", 0.0f);
        ck_set_bool(dust, "active", 1);
        ck_set_i32(dust, "type", type);
        ck_set_bool(dust, "noGravity", 0);
        ck_set_color(dust, "color", cr, cg, cb, ca);
        ck_set_i32(dust, "alpha", alpha);
        /* Dust.cs:212-215 sequential field writes; C arg order is unspecified. */
        {
            int32_t fx = tr_rng_next_max(&sim->main_rand, num2 - 4, 212u);
            int32_t fy = tr_rng_next_max(&sim->main_rand, num3 - 4, 213u);
            float vx;
            float vy;
            float sc;

            ck_set_vec2(dust, "position", px + (float)fx + 4.0f, py + (float)fy + 4.0f);
            vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 214u) * 0.1f + speed_x;
            vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 215u) * 0.1f + speed_y;
            ck_set_vec2(dust, "velocity", vx, vy);
            fy = 10 * tr_rng_next_max(&sim->main_rand, 3, 217u);
            fx = 10 * type;
            num4 = type;
            while (num4 >= 100) {
                num4 -= 100;
                fx -= 1000;
                fy += 30;
            }
            ck_set_rect_xywh(dust, "frame", fx, fy, 8, 8);
            ck_set_bool(dust, "noLightEmittence", 0);
            ck_set_f32(dust, "rotation", 0.0f);
            sc = 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 231u) * 0.01f;
            sc *= scale;
            ck_set_f32(dust, "scale", sc);
        }
        ck_set_bool(dust, "noLight", 0);
        ck_set_bool(dust, "firstFrame", 1);
        ck_set_i32(dust, "dustIndex", i);
        if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
            || type == 242 || type == 75 || type == 169 || type == 29
            || (type >= 59 && type <= 65) || type == 158 || type == 293
            || type == 294 || type == 295 || type == 296 || type == 297
            || type == 298 || type == 302 || type == 307 || type == 310) {
            tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
            float vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, 237u) * 0.1f;
            float vx = vel && vel->kind == TR_CK_KIND_VEC2 ? vel->u.vec2.x * 0.3f : 0.0f;

            ck_set_vec2(dust, "velocity", vx, vy);
            TR_TRY(dust_mul_scale(sim, dust, 0.7f));
        }
        if (type == 127 || type == 187) {
            TR_TRY(dust_mul_vel(sim, dust, 0.3f));
            TR_TRY(dust_mul_scale(sim, dust, 0.7f));
        }
        if (type == 308) {
            TR_TRY(dust_mul_vel(sim, dust, 0.5f));
            TR_TRY(dust_add_vel(sim, dust, 0.0f, 1.0f));
        }
        if (type == 33 || type == 52 || type == 266 || type == 98 || type == 99
            || type == 100 || type == 101 || type == 102 || type == 103
            || type == 104 || type == 105) {
            ck_set_i32(dust, "alpha", 170);
            TR_TRY(dust_mul_vel(sim, dust, 0.5f));
            TR_TRY(dust_add_vel(sim, dust, 0.0f, 1.0f));
        }
        if (type == 41)
            ck_set_vec2(dust, "velocity", 0.0f, 0.0f);
        if (type == 80)
            ck_set_i32(dust, "alpha", 50);
        if (type == 34 || type == 35 || type == 152) {
            TR_TRY(dust_mul_vel(sim, dust, 0.1f));
            {
                tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

                if (vel && vel->kind == TR_CK_KIND_VEC2)
                    vel->u.vec2.y = -0.5f;
            }
            if (type == 34) {
                /* Collision.WetCollision(position - 8y, 4, 4) Dust.cs:268;
                 * the dust deactivates when it is not in liquid. */
                tr_ck_value_t *pos = ck_obj_field(dust, "position");
                tr_vec2_t wpos;
                if (!pos || pos->kind != TR_CK_KIND_VEC2)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "dust position missing Dust.cs:268");
                wpos.x = pos->u.vec2.x;
                wpos.y = pos->u.vec2.y - 8.0f;
                if (!tr_tick_wet_collision(sim, wpos, 4, 4))
                    ck_set_bool(dust, "active", 0);
            }
        }
        if (dust_out)
            *dust_out = dust;
        if (idx_out)
            *idx_out = result;
        /* The tree pool is still the live copy; mirror the filled slot
         * into sim->dust[] for the typed readers and the store write-back. */
        rc = tr_world_dust_typed_sync_slot(sim, result);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    rc = dust_dummy_slot(sim, &dust);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_out)
        *dust_out = dust;
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    /* Gore.NewGore Gore.cs:1092-1151. netMode 2 returns 600; identity is 0. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr = NULL;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    if (out_slot)
        *out_slot = 600;
    if (tr_tick_cosmetic_server(sim))
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.gore") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Gore.cs:1111");
    num = 600;
    for (i = 0; i < arr->n && i < TR_GORE_CAP; i++) {
        tr_ck_value_t *active;

        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        {
            tr_ck_value_t *f;

            f = ck_obj_field(frame, "ColumnCount");
            if (f && f->kind == TR_CK_KIND_U8)
                f->u8v = 1;
            f = ck_obj_field(frame, "RowCount");
            if (f && f->kind == TR_CK_KIND_U8)
                f->u8v = 1;
            f = ck_obj_field(frame, "_currentColumn");
            if (f && f->kind == TR_CK_KIND_U8)
                f->u8v = 0;
            f = ck_obj_field(frame, "_currentRow");
            if (f && f->kind == TR_CK_KIND_U8)
                f->u8v = 0;
        }
    }
    ck_set_i32(obj, "frameCounter", 0);
    {
        tr_ck_value_t *f = ck_obj_field(obj, "frameCounter");

        if (f && f->kind == TR_CK_KIND_U8)
            f->u8v = 0;
    }
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (type == 61 || type == 62 || type == 63 || type == 11 || type == 12
        || type == 13)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int gore_set_vel_rot(tr_tick_sim_t *sim, int32_t slot, float mul)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr = NULL;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    double ang;
    int32_t i;

    if (slot == 600)
        return TR_TICK_OK;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.gore") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || slot < 0 || slot >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore slot %d Gore.cs:4834", (int)slot);
    obj = &arr->u.seq.items[slot];
    ck_set_i32(obj, "alpha", 100);
    ang = tr_rng_next_double(&sim->main_rand, 4834u) * 6.2831854820251465;
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore[%d].velocity Gore.cs:4834", (int)slot);
    /* Vector2.Transform((1, 0), Matrix.CreateRotationZ((float)a)): FNA's
     * CreateRotationZ takes (float)Math.Cos / Math.Sin of the float angle. */
    vel->u.vec2.x = (float)cos((double)(float)ang) * mul;
    vel->u.vec2.y = (float)sin((double)(float)ang) * mul;
    return TR_TICK_OK;
}

static void player_del_buff(tr_tick_player_t *p, int32_t b)
{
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

static int do_spawn_dust(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         const tr_mount_data_t *d, int32_t type, int is_dismount)
{
    int32_t j;
    int rc;
    tr_ck_value_t *dust = NULL;
    float dust_x;
    float dust_y;
    uint8_t cr = 0, cg = 0, cb = 0, ca = 0;
    int32_t slot;

    /* Mount.DoSpawnDust Mount.cs:4797. netMode 2 returns before RNG;
     * identity netMode is 0. */
    (void)is_dismount;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    dust_x = p->position.x - 20.0f;
    dust_y = p->position.y;

    if (type == 52) {
        /* Mount.cs:4802. */
        for (j = 0; j < 100; j++) {
            int32_t idx;

            rc = new_dust(sim, dust_x, dust_y, p->width + 40, p->height, 267,
                          0.0f, 0.0f, 60, 130, 60, 255, 70, 1.0f, &dust, &idx);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(dust_add_scale(sim, dust, (float)tr_rng_next_range(&sim->main_rand, -10, 21, 4807u)
                           * 0.01f));
            TR_TRY(dust_set_nogravity(sim, dust));
            TR_TRY(dust_add_vel(sim, dust, p->velocity.x * 0.8f, p->velocity.y * 0.8f));
            TR_TRY(dust_mul_vel(sim, dust, rng_next_float(sim, 4810u)));
            {
                tr_ck_value_t *vel = dust ? ck_obj_field(dust, "velocity") : NULL;
                float nd = rng_next_float(sim, 4811u) * 2.0f - 1.0f;

                if (vel && vel->kind == TR_CK_KIND_VEC2)
                    vel->u.vec2.y += 2.0f * nd;
            }
            ck_set_bool(dust, "noLight", 1);
            TR_TRY(dust_sync(sim, dust));
            if (tr_rng_next_max(&sim->main_rand, 3, 4812u) == 0) {
                /* Dust.CloneDust then color/scale/alpha. Mount.cs 4812-4817. */
                int32_t c2 = 6000;
                rc = tr_npc_dust_clone(sim, idx, &c2);
                if (rc != TR_TICK_OK)
                    return rc;
                TR_TRY(tr_npc_dust_set_color(sim, c2, "color", 255, 255, 255, 255));
                TR_TRY(tr_npc_dust_scale_mul(sim, c2, 0.5f));
                TR_TRY(tr_npc_dust_set_i32(sim, c2, "alpha", 0));
            }
        }
        return TR_TICK_OK;
    }

    if (type == 23) {
        cr = 255;
        cg = 255;
        cb = 0;
        ca = 255;
    }

    for (j = 0; j < 100; j++) {
        if (tr_mount_is_cart(type)) {
            if (j % 10 == 0) {
                int32_t gtype;

                gtype = tr_rng_next_range(&sim->main_rand, 61, 64, 4830u);
                rc = gore_new(sim, dust_x, dust_y, 0.0f, 0.0f, gtype, 1.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = gore_set_vel_rot(sim, slot, 1.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            continue;
        }

        {
            int32_t type2 = d->spawn_dust;
            float scale = 1.0f;
            int32_t alpha = 0;
            int32_t idx;

            if (type == 40 || type == 41 || type == 42) {
                type2 = (tr_rng_next_max(&sim->main_rand, 2, 4843u) != 0) ? 16 : 31;
                scale = 0.9f;
                alpha = 50;
                if (type == 42)
                    type2 = 31;
                if (type == 41)
                    type2 = 16;
            }
            rc = new_dust(sim, dust_x, dust_y, p->width + 40, p->height, type2,
                          0.0f, 0.0f, alpha, cr, cg, cb, ca, scale, &dust, &idx);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(dust_add_scale(sim, dust, (float)tr_rng_next_range(&sim->main_rand, -10, 21, 4854u)
                           * 0.01f));
            if (d->spawn_dust_no_gravity) {
                TR_TRY(dust_set_nogravity(sim, dust));
            } else if (tr_rng_next_max(&sim->main_rand, 2, 4858u) == 0) {
                TR_TRY(dust_mul_scale(sim, dust, 1.3f));
                TR_TRY(dust_set_nogravity(sim, dust));
            } else {
                TR_TRY(dust_mul_add_vel(sim, dust, 0.5f, 0.0f, 0.0f));
            }
            TR_TRY(dust_add_vel(sim, dust, p->velocity.x * 0.8f, p->velocity.y * 0.8f));
            if (type == 40 || type == 41 || type == 42)
                TR_TRY(dust_mul_vel(sim, dust, rng_next_float(sim, 4868u)));
        }
    }

    if (type == 40 || type == 41 || type == 42) {
        for (j = 0; j < 5; j++) {
            int32_t type3;

            type3 = tr_rng_next_range(&sim->main_rand, 61, 64, 4873u);
            if (type == 41 || (type == 40 && tr_rng_next_max(&sim->main_rand, 2, 4874u) == 0))
                type3 = tr_rng_next_range(&sim->main_rand, 11, 14, 4875u);
            rc = gore_new(sim, p->position.x + (float)(p->direction * 8),
                          p->position.y + 20.0f, 0.0f, 0.0f, type3, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_set_vel_rot(sim, slot, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (type == 23) {
        for (j = 0; j < 4; j++) {
            int32_t type4;

            type4 = tr_rng_next_range(&sim->main_rand, 61, 64, 4885u);
            rc = gore_new(sim, dust_x, dust_y, 0.0f, 0.0f, type4, 1.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = gore_set_vel_rot(sim, slot, 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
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

static tr_ck_value_t k_md_fields[TR_MOUNT_COUNT][61];
static tr_ck_value_t k_md_light[TR_MOUNT_COUNT][3];
static tr_ck_value_t k_md_yoff_items[TR_MOUNT_COUNT][TR_MOUNT_YOFF_MAX];
static int32_t k_md_yoff_len[TR_MOUNT_COUNT];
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

    if (k_md_inited)
        return;
    k_md_inited = 1;
    memset(&k_md_deleg, 0, sizeof(k_md_deleg));
    k_md_deleg.kind = TR_CK_KIND_OBJECT;
    k_md_deleg.n = 0;
    k_md_deleg.u.object.type_name = k_deleg_type;
    k_md_deleg.u.object.type_len = (int32_t)(sizeof(k_deleg_type) - 1);
    for (t = 0; t < TR_MOUNT_COUNT; t++) {
        const tr_mount_data_t *d = &k_mounts[t];
        tr_ck_value_t *f = k_md_fields[t];
        int32_t n = k_mount_yoff_n[t];

        k_md_yoff_len[t] = n;
        for (i = 0; i < n && i < TR_MOUNT_YOFF_MAX; i++)
            ck_i32(&k_md_yoff_items[t][i], k_mount_yoff[t][i]);
        ck_f32(&k_md_light[t][0], d->light_r);
        ck_f32(&k_md_light[t][1], d->light_g);
        ck_f32(&k_md_light[t][2], d->light_b);
        memset(f, 0, sizeof(k_md_fields[t]));
        ck_bool(&f[0], d->minecart);
        ck_bool(&f[1], d->minecart_directional);
        ck_f32(&f[2], 0.1f);
        ck_f32(&f[3], 20.0f);
        ck_i32(&f[4], 15);
        ck_f32(&f[5], 5.15f);
        ck_f32(&f[6], 20.0f);
        ck_i32(&f[7], d->ability_charge_max);
        ck_i32(&f[8], d->ability_cooldown);
        ck_i32(&f[9], d->ability_duration);
        ck_f32(&f[10], d->acceleration);
        ck_bool(&f[11], d->block_extra_jumps);
        ck_i32(&f[12], d->body_frame);
        ck_i32(&f[13], d->buff);
        ck_bool(&f[14], d->constant_jump);
        ck_f32(&f[15], d->dash_speed);
        ck_i32(&f[16], d->dashing_frame_count);
        ck_i32(&f[17], d->dashing_frame_delay);
        ck_i32(&f[18], d->dashing_frame_start);
        f[19] = k_md_deleg;
        ck_bool(&f[20], d->emits_light);
        ck_i32(&f[21], d->extra_buff);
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
        ck_i32(&f[39], d->player_head_offset);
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
        ck_f32(&f[54], d->swim_speed);
        ck_i32(&f[55], 0);
        ck_i32(&f[56], 0);
        ck_i32(&f[57], d->total_frames);
        ck_bool(&f[58], d->uses_hover);
        ck_i32(&f[59], d->x_offset);
        ck_i32(&f[60], d->y_offset);
    }
}

static tr_ck_value_t *find_mount_field(tr_tick_sim_t *sim, int32_t who,
                                       const char *name)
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
    return ck_obj_field(mount, name);
}

static void install_mount_data(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type)
{
    tr_ck_value_t *dst;

    init_mount_data_templates();
    if (!tr_mount_supported(type))
        return;
    dst = find_mount_field(sim, p->who_am_i, "_data");
    if (!dst)
        return;
    memset(dst, 0, sizeof(*dst));
    dst->kind = TR_CK_KIND_OBJECT;
    dst->n = 61;
    dst->u.object.type_name = k_md_type;
    dst->u.object.type_len = (int32_t)(sizeof(k_md_type) - 1);
    dst->u.object.names = k_md_names;
    dst->u.object.fields = k_md_fields[type];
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
    int cart;

    /* Mount.Dismount Mount.cs:4679. */
    if (!p->mount.active)
        return TR_TICK_OK;
    if (!tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Dismount type %d Mount.cs:4679",
                                (int)p->mount.type);
    d = mount_data(p->mount.type);
    cart = tr_mount_is_cart(p->mount.type);
    type = p->mount.type;
    p->mount.active = 0;
    player_clear_buff(p, d->buff);
    if (cart) {
        player_clear_buff(p, d->extra_buff);
        p->cart_flip = 0;
        p->last_boost.x = 0.0f;
        p->last_boost.y = 0.0f;
    }
    p->full_rotation = 0.0f;
    p->full_rotation_origin.x = 0.0f;
    p->full_rotation_origin.y = 0.0f;
    /* Dismount nulls _mountSpecificData (Mount.cs ~4730). */
    sim->mount_specific_flag[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->mount_drill[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)].has = 0;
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
        if (tr_mount_is_cart(p->mount.type)) {
            player_clear_buff(p, old->extra_buff);
            p->cart_flip = 0;
            p->last_boost.x = 0.0f;
            p->last_boost.y = 0.0f;
        }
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
    if (tr_mount_is_cart(type) && !face_left && !d->minecart_directional) {
        rc = tr_player_add_buff(sim, p, d->extra_buff, 3600, 1);
        if (rc != TR_TICK_OK)
            return rc;
        p->mount.flip_draw = 1;
    } else {
        rc = tr_player_add_buff(sim, p, d->buff, 3600, 1);
        if (rc != TR_TICK_OK)
            return rc;
        p->mount.flip_draw = 0;
    }
    if (type == 44) {
        p->velocity.x *= 0.2f;
        p->velocity.y *= 0.2f;
        p->dash = 0;
        p->dash_type = 0;
        p->dash_delay = 0;
        p->dash_time = 0;
    }
    if (type == 9 && p->mount.ability_cooldown < 20)
        p->mount.ability_cooldown = 20;
    if (type == 46 && p->mount.ability_cooldown < 40)
        p->mount.ability_cooldown = 40;
    p->position.y += (float)p->height;
    for (i = 0; i < 3; i++)
        p->shadow_pos[i].y += (float)p->height;
    p->height = 42 + d->height_boost;
    p->position.y -= (float)p->height;
    for (i = 0; i < 3; i++)
        p->shadow_pos[i].y -= (float)p->height;
    p->available_advanced_shadows_count = 0;
    if (type == 7 || type == 8) {
        p->full_rotation_origin.x = (float)(p->width / 2);
        p->full_rotation_origin.y = (float)(p->height / 2);
    }
    sim->mount_specific_flag[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->mount_drill[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)].has = 0;
    if (type == 8 && p->who_am_i >= 0 && p->who_am_i < TR_TICK_SIM_PLAYER_CAP) {
        /* new DrillMountData() Mount.cs:4779 / 42-48. */
        int32_t k;
        memset(&sim->mount_drill[p->who_am_i], 0, sizeof(sim->mount_drill[0]));
        sim->mount_drill[p->who_am_i].has = 1;
        for (k = 0; k < 8; k++) {
            sim->mount_drill[p->who_am_i].beams[k].x = -1;
            sim->mount_drill[p->who_am_i].beams[k].y = -1;
        }
    }
    /* type 35: new ExtraFrameMountData() (Mount.cs 4782); only Mount.Draw
     * reads it (Mount.cs 4485-4510), so nothing in the sim carries it. */
    return do_spawn_dust(sim, p, d, type, 0);
}

int tr_mount_check_buff(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int32_t i;
    int rc;
    int cart;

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
    cart = tr_mount_is_cart(p->mount.type);
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == d->buff || (cart && p->buff_type[i] == d->extra_buff))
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

static int update_drill(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Mount.UpdateDrill Mount.cs:2329 (beam cooldowns and diode). */
    int32_t i;
    int32_t w = p->who_am_i;

    if (w < 0 || w >= TR_TICK_SIM_PLAYER_CAP || !sim->mount_drill[w].has)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateDrill _mountSpecificData null Mount.cs:2331");
    for (i = 0; i < 8; i++) {
        if (sim->mount_drill[w].beams[i].cooldown > 1) {
            sim->mount_drill[w].beams[i].cooldown--;
        } else if (sim->mount_drill[w].beams[i].cooldown == 1) {
            sim->mount_drill[w].beams[i].cooldown = 0;
            sim->mount_drill[w].beams[i].x = -1;
            sim->mount_drill[w].beams[i].y = -1;
        }
    }
    sim->mount_drill[w].diode_rotation = sim->mount_drill[w].diode_rotation * 0.85f
        + 0.15f * sim->mount_drill[w].diode_rotation_target;
    if (sim->mount_drill[w].beam_cooldown > 0)
        sim->mount_drill[w].beam_cooldown--;
    return TR_TICK_OK;
}

static tr_tick_vec2_t v2_rot(tr_tick_vec2_t v, double rad)
{
    /* Utils.RotatedBy around Vector2.Zero. Utils.cs 966-974. */
    float c = (float)cos(rad);
    float sn = (float)sin(rad);
    tr_tick_vec2_t o;
    o.x = v.x * c - v.y * sn;
    o.y = v.x * sn + v.y * c;
    return o;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos) Player.cs 2941-2964. */
    float num = p->full_rotation;
    tr_tick_vec2_t vb;
    tr_tick_vec2_t v2;
    tr_tick_vec2_t d;
    float dirx;
    float diry;
    int32_t num2;
    if (p->sleeping.is_sleeping)
        num = 0.0f;
    vb.x = p->position.x + (float)(p->width / 2);
    vb.y = p->position.y + (float)p->height + p->gfx_off_y;
    num2 = tr_mount_player_offset(p) / 2 + 4;
    d.x = 0.0f;
    d.y = (float)num2;
    d = v2_rot(d, (double)num);
    v2.x = 0.0f + d.x;
    v2.y = (float)(-num2) + d.y;
    pos.y += p->gfx_off_y;
    d.x = pos.x - vb.x;
    d.y = pos.y - vb.y;
    d = v2_rot(d, (double)num);
    out->x = vb.x + d.x + v2.x;
    out->y = vb.y + d.y + v2.y;
    dirx = (float)p->direction;
    diry = p->grav_dir;
    if (p->sleeping.is_sleeping) {
        /* GetSleepingOffsetInfo PlayerSleepingHelper.cs 27-33. */
        out->x += p->sleeping.visual_offset_of_bed_base.x * dirx;
        out->y += p->sleeping.visual_offset_of_bed_base.y * diry
            + (float)p->sleeping.sleeping_index * p->grav_dir * -4.0f;
    }
    if (p->sitting.is_sitting) {
        /* GetSittingOffsetInfo PlayerSittingHelper.cs 16-28. */
        float seat = -4.0f + (float)(int32_t)p->sitting.offset_for_seat.y;
        out->x += (float)(p->sitting.sitting_index * p->direction * 8)
            + p->sitting.offset_for_seat.x * dirx;
        out->y += (float)p->sitting.sitting_index * p->grav_dir * -4.0f
            + p->sitting.offset_for_seat.y * p->grav_dir + seat;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t v2_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize (FNA). */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

static float witch_broom_trinket_rotation(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Mount.GetWitchBroomTrinketRotation Mount.cs:2755-2767. */
    const float pi = 3.14159274f;
    float num = p->velocity.x / 10.0f;
    float num2;
    float num3 = 0.5f;
    float wind = sim->world.wind_speed_current;
    int32_t tx;
    int32_t ty;
    int blows;
    if (num < -1.0f) num = -1.0f;
    if (num > 1.0f) num = 1.0f;
    tx = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) >> 4;
    ty = tr_f32_to_i32(p->position.y + (float)(p->height / 2)) >> 4;
    /* WorldGen.InAPlaceWithWind(x, y, 1, 1) WorldGen.cs:65133. */
    blows = (double)ty < sim->world.world_surface;
    if (sim->world.remix_world)
        blows = !blows;
    if (blows) {
        const tr_world_t *w = &sim->ck->world;
        if (tx >= 0 && ty >= 0 && tx < w->width && ty < w->height) {
            size_t id = tr_tile_id(w, tx, ty);
            if (!(w->liquid[id].amount > 0
                  || (w->wall_type[id] > 0 && !tr_wall_sets_allows_wind(w->wall_type[id]))))
                num3 = 1.0f;
        }
    }
    num2 = (float)sin((double)((float)p->misc_counter / 300.0f * (pi * 2.0f) * 3.0f))
        * (pi / 4.0f) * fabsf(wind) * 0.5f + pi / 4.0f * (0.0f - wind) * 0.5f;
    num2 *= num3;
    return num * (float)sin((double)((float)p->misc_counter / 150.0f * (pi * 2.0f) * 3.0f))
        * (pi / 4.0f) * 0.5f + num * (pi / 4.0f) * 0.5f + num2;
}

static int broom_new_dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t *ds)
{
    /* Dust.NewDustPerfect(pos, 43, Vector2.Zero, 254, (255,255,0,255), 0.3f)
     * Dust.cs:98-105. */
    int rc;
    *ds = 6000;
    rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 43, 0.0f, 0.0f, 254, 255, 255, 0, 255, 0.3f, ds);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_vec2(sim, *ds, "position", pos.x, pos.y));
    TR_TRY(tr_npc_dust_set_vec2(sim, *ds, "velocity", 0.0f, 0.0f));
    return TR_TICK_OK;
}

static int gem_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dust_type);

static tr_tick_vec2_t next_vec2_square(tr_tick_sim_t *sim, float sx, float sy, uint32_t site)
{
    /* Utils.NextVector2Square(-1, 1) Utils.cs 760, then * (sx, sy). */
    tr_tick_vec2_t v;
    v.x = 2.0f * (float)tr_rng_next_double(&sim->main_rand, site) + -1.0f;
    v.y = 2.0f * (float)tr_rng_next_double(&sim->main_rand, site) + -1.0f;
    v.x *= sx;
    v.y *= sy;
    return v;
}

static tr_tick_vec2_t next_vec2_circular(tr_tick_sim_t *sim, float hw, float hh, uint32_t site)
{
    /* Utils.NextVector2Circular Utils.cs 763: NextVector2Unit (0 + 2pi *
     * NextFloat).ToRotationVector2() * (hw, hh) * NextFloat. */
    tr_tick_vec2_t v;
    float a = 0.0f + 6.28318548f * rng_next_float(sim, site);
    float m;
    v.x = (float)cos((double)a) * hw;
    v.y = (float)sin((double)a) * hh;
    m = rng_next_float(sim, site);
    v.x *= m;
    v.y *= m;
    return v;
}

static int cart_dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t type, int32_t *ds)
{
    /* Dust.NewDustPerfect(pos, type) Dust.cs 98-105 (alpha 0, default color,
     * scale 1, no velocity). */
    int rc;
    *ds = 6000;
    rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, ds);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_set_vec2(sim, *ds, "position", pos.x, pos.y);
}

static int cart_trail_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t ds, float scale,
                           float vel_mul, float speed)
{
    /* The shared tail of DoExhaust / DoConfetti: noGravity, fadeIn 0.6,
     * scale, velocity *= vel_mul, and the slow-cart kick. */
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.6f));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", scale));
    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, vel_mul, vel_mul));
    if (speed < 1.0f)
        TR_TRY(tr_npc_dust_add_velocity(sim, ds, -0.5f * (float)p->direction, 0.0f));
    return TR_TICK_OK;
}

static int steam_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dust_type)
{
    /* Mount.DoSteamMinecartEffect Mount.cs 3562-3577. */
    float num = fabsf(p->velocity.x);
    tr_tick_vec2_t v;
    tr_tick_vec2_t pos;
    int32_t ds;
    float vx;
    float vy;

    if (num < 1.0f || (num < 6.0f && p->mount.frame != 0))
        return TR_TICK_OK;
    v = next_vec2_square(sim, 3.0f, 3.0f, 3566u);
    pos.x = p->position.x + (float)(p->width / 2) + -10.0f * (float)p->direction + v.x;
    pos.y = p->position.y + (float)(p->height / 2) + -4.0f * p->grav_dir + v.y;
    TR_TRY(rotated_relative_point(sim, p, pos, &pos));
    TR_TRY(cart_dust_perfect(sim, pos, dust_type, &ds));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.6f));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 1.8f));
    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f));
    TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
    return tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 2.0f);
}

static int exhaust_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dust_type)
{
    /* Mount.DoExhaustMinecartEffect Mount.cs 3579-3609. */
    float num = (float)sqrt((double)(p->velocity.x * p->velocity.x
                                     + p->velocity.y * p->velocity.y));
    int32_t num2;

    if (num < 1.0f && tr_rng_next_max(&sim->main_rand, 4, 3583u) != 0)
        return TR_TICK_OK;
    num2 = 1 + (int32_t)num / 6;
    while (num2 > 0) {
        tr_tick_vec2_t v;
        tr_tick_vec2_t v2;
        tr_tick_vec2_t pos;
        int32_t ds;

        num2--;
        v = next_vec2_square(sim, 3.0f, 3.0f, 3589u);
        v2.x = -18.0f * (float)p->direction;
        v2.y = 20.0f * p->grav_dir;
        if (num > 6.0f)
            v2.x += (float)(4 * p->direction);
        if (num2 > 0) {
            v2.x += p->velocity.x * (float)(num2 / 3);
            v2.y += p->velocity.y * (float)(num2 / 3);
        }
        pos.x = p->position.x + (float)(p->width / 2) + v2.x + v.x;
        pos.y = p->position.y + (float)(p->height / 2) + v2.y + v.y;
        TR_TRY(rotated_relative_point(sim, p, pos, &pos));
        TR_TRY(cart_dust_perfect(sim, pos, dust_type, &ds));
        TR_TRY(cart_trail_dust(sim, p, ds, 1.2f, 0.2f, num));
    }
    return TR_TICK_OK;
}

static int confetti_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Mount.DoConfettiMinecartEffect Mount.cs 3611-3639. */
    float num = (float)sqrt((double)(p->velocity.x * p->velocity.x
                                     + p->velocity.y * p->velocity.y));
    int32_t num2;

    if ((num < 1.0f && tr_rng_next_max(&sim->main_rand, 6, 3614u) != 0)
        || (num < 3.0f && tr_rng_next_max(&sim->main_rand, 3, 3614u) != 0))
        return TR_TICK_OK;
    num2 = 1 + (int32_t)num / 6;
    while (num2 > 0) {
        tr_tick_vec2_t v;
        tr_tick_vec2_t v2;
        tr_tick_vec2_t pos;
        int32_t ds;
        int32_t type;
        float num3;

        num2--;
        num3 = rng_next_float(sim, 3620u) * 2.0f;
        v = next_vec2_square(sim, 3.0f, 8.0f, 3621u);
        v2.x = -18.0f * (float)p->direction;
        v2.y = 4.0f * p->grav_dir;
        v2.x += num * (float)p->direction * 0.5f + (float)(p->direction * num2) * num3;
        if (num2 > 0) {
            v2.x += p->velocity.x * (float)(num2 / 3);
            v2.y += p->velocity.y * (float)(num2 / 3);
        }
        pos.x = p->position.x + (float)(p->width / 2) + v2.x + v.x;
        pos.y = p->position.y + (float)(p->height / 2) + v2.y + v.y;
        TR_TRY(rotated_relative_point(sim, p, pos, &pos));
        type = 139 + tr_rng_next_max(&sim->main_rand, 4, 3628u);
        TR_TRY(cart_dust_perfect(sim, pos, type, &ds));
        TR_TRY(cart_trail_dust(sim, p, ds, 0.5f + num3 / 2.0f, 0.2f, num));
    }
    return TR_TICK_OK;
}

static int hell_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Mount.UpdateEffects case 22 Mount.cs 3879-3907. */
    tr_tick_vec2_t vec;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t pos2;
    tr_tick_vec2_t value;
    tr_tick_vec2_t v2;
    tr_tick_vec2_t v3;
    float cx = p->position.x + (float)(p->width / 2);
    float cy = p->position.y + (float)(p->height / 2);
    float num2;
    float num3;

    p->lava_max += 420;
    vec.x = cx + 20.0f * (float)p->direction;
    vec.y = cy + 10.0f * p->grav_dir;
    pos.x = vec.x + p->velocity.x;
    pos.y = vec.y + p->velocity.y;
    pos2.x = vec.x + -1.0f * (float)p->direction;
    pos2.y = vec.y + -0.5f * p->grav_dir;
    TR_TRY(rotated_relative_point(sim, p, vec, &vec));
    TR_TRY(rotated_relative_point(sim, p, pos, &pos));
    TR_TRY(rotated_relative_point(sim, p, pos2, &pos2));
    value.x = p->shadow_pos[2].x - p->position.x + vec.x;
    value.y = p->shadow_pos[2].y - p->position.y + vec.y;
    v2.x = pos.x - vec.x;
    v2.y = pos.y - vec.y;
    vec.x += v2.x;
    vec.y += v2.y;
    value.x += v2.x;
    value.y += v2.y;
    v3.x = pos.x - pos2.x;
    v3.y = pos.y - pos2.y;
    num2 = (float)sqrt((double)(p->velocity.x * p->velocity.x
                                + p->velocity.y * p->velocity.y)) / 5.0f;
    if (num2 < 0.0f)
        num2 = 0.0f;
    if (num2 > 1.0f)
        num2 = 1.0f;
    for (num3 = 0.0f; num3 <= 1.0f; num3 += 0.1f) {
        tr_tick_vec2_t at;
        tr_tick_vec2_t vel;
        int32_t ds;
        float vx;
        float vy;

        if (rng_next_float(sim, 3891u) < num2)
            continue;
        at.x = value.x + (vec.x - value.x) * num3;
        at.y = value.y + (vec.y - value.y) * num3;
        vel = next_vec2_circular(sim, 0.5f, 0.5f, 3892u);
        vel.x *= num2;
        vel.y *= num2;
        TR_TRY(cart_dust_perfect(sim, at, 65, &ds));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.6f));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f));
        TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
        vx *= -1.0f;
        vy *= -1.0f;
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        vx -= v3.x;
        vy -= v3.y;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
        if (tr_rng_next_max(&sim->main_rand, 10, 3901u) == 0) {
            tr_tick_vec2_t v4;
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f));
            v4 = next_vec2_circular(sim, 3.0f, 3.0f, 3903u);
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", v4.x * num2, v4.y * num2));
        }
    }
    return TR_TICK_OK;
}

static int mech_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_mount_data_t *d)
{
    /* Mount.UpdateEffects case 11 Mount.cs 3824-3877. */
    const float qpi = 3.14159274f / 4.0f;
    int32_t num5 = p->velocity.x > 0.0f ? 1 : (p->velocity.x < 0.0f ? -1 : 0);
    float fr = p->full_rotation;
    float num6;
    tr_tick_vec2_t v5;
    tr_tick_vec2_t v6;
    tr_tick_vec2_t v7;
    tr_tick_vec2_t v8;
    float dist;
    int32_t sfr = fr > 0.0f ? 1 : (fr < 0.0f ? -1 : 0);

    (void)d;
    if (num5 == 0)
        num5 = p->direction;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    {
        /* vector4 = (0.4, 0.12, 0.15) * (1 + |velocity.X| / RunSpeed * 2.5)
         * at Center, Top, Bottom, Left, Right. Mount.cs 3825-3839. */
        int ok = 1;
        float rs = tr_mount_run_speed(p, &ok);
        float num4 = 1.0f + fabsf(p->velocity.x) / rs * 2.5f;
        float lr = 0.4f * num4, lg = 0.12f * num4, lb = 0.15f * num4;
        float cx = p->position.x + (float)(p->width / 2), cy = p->position.y + (float)(p->height / 2);
        if (!ok)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Mount.RunSpeed type %d Mount.cs:3826",
                                    (int)p->mount.type);
        TR_TRY(tr_light_add_pos(sim, cx, cy, lr, lg, lb));
        TR_TRY(tr_light_add_pos(sim, cx, p->position.y, lr, lg, lb));
        TR_TRY(tr_light_add_pos(sim, cx, p->position.y + (float)p->height, lr, lg, lb));
        TR_TRY(tr_light_add_pos(sim, p->position.x, cy, lr, lg, lb));
        TR_TRY(tr_light_add_pos(sim, p->position.x + (float)p->width, cy, lr, lg, lb));
    }
    num6 = -24.0f;
    if (p->direction != num5)
        num6 = -22.0f;
    if (num5 == -1)
        num6 += 1.0f;
    v5.x = num6 * (float)num5;
    v5.y = -19.0f;
    v5 = v2_rot(v5, (double)fr);
    v6.x = 0.0f + (-8.0f - 0.0f) * (fr / qpi);
    v6.y = 0.0f + (2.0f - 0.0f) * fabsf(fr / qpi);
    v6 = v2_rot(v6, (double)fr);
    if (num5 == sfr) {
        float m = 1.0f + (0.6f - 1.0f) * fabsf(fr / qpi);
        v6.x *= m;
        v6.y *= m;
    }
    v7.x = p->position.x + (float)(p->width / 2) + v5.x + v6.x;
    v7.y = p->position.y + (float)p->height + v5.y + v6.y;
    v8.x = p->old_position.x + (float)p->width * 0.5f + v5.x + v6.x;
    v8.y = p->old_position.y + (float)p->height * 1.0f + v5.y + v6.y;
    dist = (float)sqrt((double)((v7.x - v8.x) * (v7.x - v8.x) + (v7.y - v8.y) * (v7.y - v8.y)));
    if (dist > 3.0f) {
        int32_t num7 = (int32_t)dist / 3;
        float num8;
        if (fmodf(dist, 3.0f) != 0.0f)
            num7++;
        for (num8 = 1.0f; num8 <= (float)num7; num8 += 1.0f) {
            int32_t ds;
            float t = num8 / (float)num7;
            TR_TRY(tr_npc_dust_new(sim, p->position.x + (float)(p->width / 2),
                                   p->position.y + (float)(p->height / 2), 0, 0, 182, 0.0f,
                                   0.0f, 0, 0, 0, 0, 0, 1.0f, &ds));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", v8.x + (v7.x - v8.x) * t,
                                        v8.y + (v7.y - v8.y) * t));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
            tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
        }
    } else {
        int32_t ds;
        TR_TRY(tr_npc_dust_new(sim, p->position.x + (float)(p->width / 2),
                               p->position.y + (float)(p->height / 2), 0, 0, 182, 0.0f, 0.0f, 0,
                               0, 0, 0, 0, 1.0f, &ds));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", v7.x, v7.y));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
        tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
    }
    return TR_TICK_OK;
}

static int gem_minecart_effect(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dust_type)
{
    /* Mount.DoGemMinecartEffect Mount.cs 3546-3560. */
    tr_tick_vec2_t v;
    tr_tick_vec2_t pos;
    int32_t ds;

    if (tr_rng_next_max(&sim->main_rand, 10, 3548u) != 0)
        return TR_TICK_OK;
    v = next_vec2_square(sim, 22.0f, 10.0f, 3549u);
    pos.x = p->position.x + (float)(p->width / 2) + 0.0f * (float)p->direction + v.x;
    pos.y = p->position.y + (float)(p->height / 2) + 10.0f * p->grav_dir + v.y;
    TR_TRY(rotated_relative_point(sim, p, pos, &pos));
    TR_TRY(cart_dust_perfect(sim, pos, dust_type, &ds));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.6f));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.4f));
    return tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
}

static int witch_broom_effects(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Mount.UpdateEffects case 23. Mount.cs 3655-3691. */
    const float pi = 3.14159274f;
    tr_tick_vec2_t c;
    tr_tick_vec2_t pos3;
    tr_tick_vec2_t v11;
    tr_tick_vec2_t pos4;
    tr_tick_vec2_t pos5;
    tr_tick_vec2_t rv;
    float rot;
    float num13;
    float num14;
    float num15;
    int rc;

    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    rot = witch_broom_trinket_rotation(sim, p) + pi / 2.0f;
    rv.x = (float)cos((double)rot);
    rv.y = (float)sin((double)rot);
    pos3.x = c.x + (float)(29 * p->direction) + rv.x * 11.0f;
    pos3.y = c.y + -4.0f + rv.y * 11.0f;
    rc = rotated_relative_point(sim, p, pos3, &v11);
    if (rc != TR_TICK_OK)
        return rc;
    /* Lighting.AddLight(vector11, (1, 0.75, 0.5) * 0.85). Mount.cs 3657-3659. */
    rc = tr_light_add_pos(sim, v11.x, v11.y, 1.0f * 0.85f, 0.75f * 0.85f, 0.5f * 0.85f);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 45, 3660u) == 0) {
        /* Utils.NextVector2Circular(4, 4). */
        float ang = pi * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 3661u);
        float mag = (float)tr_rng_next_double(&sim->main_rand, 3661u);
        tr_tick_vec2_t v12;
        tr_tick_vec2_t pp;
        int32_t ds;
        v12.x = (float)cos((double)ang) * 4.0f * mag;
        v12.y = (float)sin((double)ang) * 4.0f * mag;
        pp.x = v11.x + v12.x;
        pp.y = v11.y + v12.y;
        rc = broom_new_dust_perfect(sim, pp, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (v12.x != 0.0f || v12.y != 0.0f) {
            tr_tick_vec2_t dd;
            dd.x = pp.x - v11.x;
            dd.y = pp.y - v11.y;
            dd = v2_normalize(dd);
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dd.x * 0.2f, dd.y * 0.2f));
        }
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.3f));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
        if (ds != 6000)
            tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
    }
    num13 = 0.1f;
    num13 += (float)sqrt((double)(p->velocity.x * p->velocity.x + p->velocity.y * p->velocity.y))
        / 30.0f;
    pos4.x = c.x + (18.0f - 20.0f * (float)tr_rng_next_double(&sim->main_rand, 3674u)
                    * (float)p->direction);
    pos4.y = c.y + 12.0f;
    pos5.x = c.x + (float)(52 * p->direction);
    pos5.y = c.y + -6.0f;
    rc = rotated_relative_point(sim, p, pos4, &pos4);
    if (rc == TR_TICK_OK)
        rc = rotated_relative_point(sim, p, pos5, &pos5);
    if (rc != TR_TICK_OK)
        return rc;
    if (!((float)tr_rng_next_double(&sim->main_rand, 3678u) <= num13))
        return TR_TICK_OK;
    num14 = (float)tr_rng_next_double(&sim->main_rand, 3681u);
    for (num15 = 0.0f; num15 < 1.0f; num15 += 0.125f) {
        if (tr_rng_next_max(&sim->main_rand, 15, 3683u) == 0) {
            float a = pi * 2.0f * num15 + num14;
            tr_tick_vec2_t sp;
            tr_tick_vec2_t pp;
            tr_tick_vec2_t dd;
            int32_t ds;
            sp.x = (float)cos((double)a) * 0.5f * 4.0f;
            sp.y = (float)sin((double)a) * 1.0f * 4.0f;
            sp = v2_rot(sp, (double)p->full_rotation);
            pp.x = pos4.x + sp.x;
            pp.y = pos4.y + sp.y;
            rc = broom_new_dust_perfect(sim, pp, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            {
                float px = pp.x;
                float py = pp.y;
                TR_TRY(tr_npc_dust_get_vec2(sim, ds, "position", &px, &py));
                dd.x = px - pos5.x;
                dd.y = py - pos5.y;
            }
            dd = v2_normalize(dd);
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", sp.x * 0.025f + dd.x * 0.5f,
                                       sp.y * 0.025f + dd.y * 0.5f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.3f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
        }
    }
    return TR_TICK_OK;
}


static float mc_wrap_angle(float angle)
{
    /* MathHelper.WrapAngle FNA MathHelper.cs 314-329. */
    const float pi = 3.14159274f, two_pi = 6.28318548f;
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static tr_tick_vec2_t minecart_mech_point(const tr_tick_player_t *p, int32_t off_x, int32_t off_y)
{
    /* Mount.GetMinecartMechPoint Mount.cs 3981-4001. */
    const float q = 3.14159274f / 4.0f;
    int32_t num = p->velocity.x > 0.0f ? 1 : (p->velocity.x < 0.0f ? -1 : 0);
    float num2 = (float)off_x;
    int32_t num3 = off_x > 0 ? 1 : (off_x < 0 ? -1 : 0);
    tr_tick_vec2_t v, v2, out;
    int32_t sr;
    if (num == 0)
        num = p->direction;
    if (p->direction != num)
        num2 -= (float)num3;
    if (num == -1)
        num2 -= (float)num3;
    v.x = num2 * (float)num;
    v.y = (float)off_y;
    v = v2_rot(v, (double)p->full_rotation);
    v2.x = 0.0f + (-8.0f - 0.0f) * (p->full_rotation / q);
    v2.y = 0.0f + (2.0f - 0.0f) * fabsf(p->full_rotation / q);
    v2 = v2_rot(v2, (double)p->full_rotation);
    sr = p->full_rotation > 0.0f ? 1 : (p->full_rotation < 0.0f ? -1 : 0);
    if (num == sr) {
        float k = 1.0f + (0.6f - 1.0f) * fabsf(p->full_rotation / q);
        v2.x *= k;
        v2.y *= k;
    }
    out.x = p->position.x + (float)(p->width / 2) + v.x + v2.x;
    out.y = p->position.y + (float)p->height + v.y + v2.y;
    return out;
}

/* Mount.CastSuperCartLaser Mount.cs 3950-3968. */
static int cast_super_cart_laser(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t num = p->velocity.x > 0.0f ? 1 : (p->velocity.x < 0.0f ? -1 : 0);
    tr_tick_vec2_t pt;
    tr_collision_query_t cq;
    int32_t i;

    if (num == 0)
        num = p->direction;
    if (p->who_am_i != sim->world.my_player || p->velocity.x == 0.0f)
        return TR_TICK_OK;
    pt = minecart_mech_point(p, 20, -19);
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
        tr_tick_npc_t *n = &sim->npcs[i];
        float ncx, ncy, dx, dy, ang, want;
        if (!n->active || n->immune[p->who_am_i] > 0 || n->dont_take_damage)
            continue;
        ncx = n->position.x + (float)(n->width / 2);
        ncy = n->position.y + (float)(n->height / 2);
        dx = ncx - pt.x;
        dy = ncy - pt.y;
        if (!((float)sqrt((double)(dx * dx + dy * dy)) < 300.0f))
            continue;
        /* NPC.CanBeChasedBy NPC.cs 73489-73494. */
        if (!n->chaseable || n->life_max <= 5 || n->friendly || n->immortal)
            continue;
        if (!tr_collision_can_hit_line(&cq, n->position.x, n->position.y, n->width, n->height,
                                       pt.x, pt.y, 0, 0))
            continue;
        ang = (float)atan2((double)(ncy - pt.y), (double)(ncx - pt.x));
        want = (p->full_rotation + (float)num == -1.0f) ? 3.14159274f : 0.0f;
        if (!(fabsf(mc_wrap_angle(mc_wrap_angle(ang) - mc_wrap_angle(want))) < 3.14159274f / 4.0f))
            continue;
        {
            float rx, ry, vx, vy;
            int32_t slot;
            int rc;
            tr_tick_projectile_t *pr;
            pt = minecart_mech_point(p, -20, -39);
            rx = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 1422u) + 0.0f;
            ry = 1.0f * (float)tr_rng_next_double(&sim->main_rand, 1422u) + 0.0f;
            vx = n->position.x + (float)n->width * rx - pt.x;
            vy = n->position.y + (float)n->height * ry - pt.y;
            rc = tr_projectile_new(sim, pt.x, pt.y, vx, vy, 591, 0, 0.0f, p->who_am_i,
                                   (float)p->who_am_i, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_apply_player_source_stats(sim, slot, p);
            pr = &sim->projectiles[slot];
            pr->position.x = ncx - (float)(pr->width / 2);
            pr->position.y = ncy - (float)(pr->height / 2);
            pr->damage = 60;
            rc = tr_projectile_damage(sim, pr);
            if (rc != TR_TICK_OK)
                return rc;
            pr->damage = 0;
            pr->position.x = pt.x - (float)(pr->width / 2);
            pr->position.y = pt.y - (float)(pr->height / 2);
        }
    }
    return TR_TICK_OK;
}

static float mount_rs(const tr_tick_player_t *p);

int tr_mount_update_effects(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    const tr_mount_data_t *d;
    int rc;
    int32_t i;

    /* Mount.UpdateEffects Mount.cs:3641. */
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
    p->mount.should_super_cart = (tr_mount_is_cart(p->mount.type)
                                  && p->unlocked_super_cart
                                  && p->enabled_super_cart) ? 1 : 0;
    if (p->mount.should_super_cart) {
        /* Mount.cs 3648-3652. */
        float num;
        rc = cast_super_cart_laser(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        num = 1.0f + fabsf(p->velocity.x) / mount_rs(p) * 2.5f;
        tr_player_defense_add(sim, p, (int32_t)(2.0f * num));
    }

    switch (p->mount.type) {
    case 23:
        rc = witch_broom_effects(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 25:
        return gem_minecart_effect(sim, p, 86);
    case 26:
        return gem_minecart_effect(sim, p, 87);
    case 27:
        return gem_minecart_effect(sim, p, 88);
    case 28:
        return gem_minecart_effect(sim, p, 89);
    case 29:
        return gem_minecart_effect(sim, p, 90);
    case 30:
        return gem_minecart_effect(sim, p, 91);
    case 31:
        return gem_minecart_effect(sim, p, 262);
    case 9:
    case 46: {
        /* Mount.cs 3717-3772: aim at the nearest chaseable NPC in front. */
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        float tx = cx, ty = cy;
        int flag = 0;
        float num9 = 1500.0f;
        const float num10 = 850.0f;
        tr_collision_query_t cq;

        if (p->mount.type == 46)
            extra_jump_enable(p, TR_EXTRA_JUMP_SANTANK, 0);
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            float ncx, ncy, vx, vy, num11, dtx, dty;
            /* NPC.CanBeChasedBy NPC.cs 73489-73494. */
            if (!n->active || !n->chaseable || n->life_max <= 5 || n->dont_take_damage
                || n->friendly || n->immortal)
                continue;
            ncx = n->position.x + (float)(n->width / 2);
            ncy = n->position.y + (float)(n->height / 2);
            vx = ncx - cx;
            vy = ncy - cy;
            num11 = (float)sqrt((double)(vx * vx + vy * vy));
            dtx = tx - cx;
            dty = ty - cy;
            if (num11 < num10
                && (((float)sqrt((double)(dtx * dtx + dty * dty)) > num11 && num11 < num9) || !flag)) {
                int flag2 = 1;
                float num12 = fabsf((float)atan2((double)vy, (double)vx));
                if (p->direction == 1 && (double)num12 > 1.047197594907988)
                    flag2 = 0;
                else if (p->direction == -1 && (double)num12 < 2.0943951461045853)
                    flag2 = 0;
                if (tr_collision_can_hit_line(&cq, cx, cy, 0, 0, n->position.x, n->position.y,
                                              n->width, n->height) && flag2) {
                    num9 = num11;
                    tx = ncx;
                    ty = ncy;
                    flag = 1;
                }
            }
        }
        if (flag) {
            int flag3 = p->mount.ability_cooldown == 0;
            int rc2;
            if (p->mount.type == 46)
                flag3 = p->mount.ability_cooldown % 10 == 0;
            if (flag3 && p->who_am_i == sim->world.my_player) {
                rc2 = tr_mount_aim_ability(sim, p, tx, ty);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (p->mount.ability_cooldown == 0) {
                    rc2 = tr_mount_stop_ability_charge(sim, p);
                    if (rc2 != TR_TICK_OK)
                        return rc2;
                }
                rc2 = tr_mount_use_ability(sim, p, tx, ty, 0);
                if (rc2 != TR_TICK_OK)
                    return rc2;
            } else {
                rc2 = tr_mount_aim_ability(sim, p, tx, ty);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                p->mount.ability_charging = 1;
            }
            break;
        }
        p->mount.ability_charging = 0;
        if (p->mount.aiming) {
            p->mount.aiming = 0;
            if (p->mount.type != 46)
                p->mount.frame_extra = 0;
            p->mount.flip_draw = 0;
        }
        break;
    }
    case 10:
        extra_jump_enable(p, TR_EXTRA_JUMP_UNICORN, 0);
        if (fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 2.0f)
            p->no_knockback = 1;
        if (p->item_animation > 0 && p->inventory[p->selected_item].type == 1260) {
            /* AchievementsHelper.HandleSpecialEvent(this, 5) Mount.cs:3778
             * completes the RAINBOWS_AND_UNICORNS condition
             * (AchievementsHelper.cs:245); no sim state. */
        }
        break;
    case 47:
        extra_jump_enable(p, TR_EXTRA_JUMP_GOAT, 0);
        if (fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 2.0f)
            p->no_knockback = 1;
        break;
    case 14:
        extra_jump_enable(p, TR_EXTRA_JUMP_BASILISK, 0);
        if (fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 2.0f)
            p->no_knockback = 1;
        break;
    case 40:
    case 41:
    case 42:
        if (fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 2.0f)
            p->no_knockback = 1;
        break;
    case 12: {
        /* Mount.cs 3797-3819. Lighting.AddLight is the light map's. */
        int fs = mount_fishron_special(sim, p);
        if (fs < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED InAPlaceWithWind off the map WorldGen.cs:65141");
        if (fs) {
            /* Colors.CurrentLiquidColor.ToVector3() * 0.4 at the tile ahead,
             * or beside the player when that tile is solid. Mount.cs 3798-3805. */
            static const uint8_t liq[11][3] = {
                { 9, 61, 191 }, { 253, 32, 3 }, { 59, 29, 131 }, { 7, 145, 142 },
                { 171, 11, 209 }, { 9, 137, 191 }, { 168, 106, 32 }, { 36, 60, 148 },
                { 65, 59, 101 }, { 200, 0, 0 }, { 177, 54, 79 }
            };
            int32_t cr = 0, cg = 0, cb = 0, k, first = 1, tx, ty;
            float cx = p->position.x + (float)(p->width / 2), cy = p->position.y + (float)(p->height / 2);
            float lr, lg, lb;
            int lrc;
            for (k = 0; k < 11; k++) {
                float a = sim->world.liquid_alpha[k];
                if (!(a > 0.0f))
                    continue;
                if (first) {
                    first = 0;
                    cr = liq[k][0];
                    cg = liq[k][1];
                    cb = liq[k][2];
                } else {
                    /* Color.Lerp: amount clamped, (int)MathHelper.Lerp. */
                    float t = a > 1.0f ? 1.0f : a;
                    cr = (int32_t)((float)cr + ((float)liq[k][0] - (float)cr) * t);
                    cg = (int32_t)((float)cg + ((float)liq[k][1] - (float)cg) * t);
                    cb = (int32_t)((float)cb + ((float)liq[k][2] - (float)cb) * t);
                }
            }
            lr = (float)cr / 255.0f * 0.4f;
            lg = (float)cg / 255.0f * 0.4f;
            lb = (float)cb / 255.0f * 0.4f;
            tx = (int32_t)((cx + 1.0f * (float)p->direction * 20.0f + p->velocity.x * 10.0f) / 16.0f);
            ty = (int32_t)((cy + 0.0f * (float)p->direction * 20.0f + p->velocity.y * 10.0f) / 16.0f);
            /* Mount.cs 3802-3805. */
            if (!tr_player_worldgen_solid_tile(sim, tx, ty))
                lrc = tr_light_add(sim, tx, ty, lr, lg, lb);
            else
                lrc = tr_light_add_pos(sim, cx + 1.0f * (float)p->direction * 20.0f, cy + 0.0f * (float)p->direction * 20.0f, lr, lg, lb);
            if (lrc != TR_TICK_OK)
                return lrc;
            /* Player.cs:3802 allDamage = GetDamage(Generic). */
            tr_player_damage_add(sim, p, 1, 0.15f);
        }
        if (p->stat_life <= p->stat_life_max2 / 2)
            p->mount_fishron_special_counter = 60.0f;
        if (p->wet)
            p->mount_fishron_special_counter = 420.0f;
        else if (sim->world.raining) {
            int wnd = place_with_wind(sim, p);
            if (wnd < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED InAPlaceWithWind off the map WorldGen.cs:65141");
            if (wnd)
                p->mount_fishron_special_counter = 420.0f;
        }
        break;
    }
    case 8:
        if (p->owned_projectile_counts[453] < 1)
            p->mount.ability_active = 0;
        break;
    case 11:
        return mech_minecart_effect(sim, p, d);
    case 22:
        return hell_minecart_effect(sim, p);
    case 16:
        p->ignore_water = 1;
        break;
    case 24: {
        /* v3_1 = (0.1, 0.3, 1) * 0.4; CastLightOpen from MountedCenter along
         * velocity * 6 (width 40), then Left..Right (width 40).
         * Mount.cs 3916-3918. */
        float mcx, mcy;
        float cy = p->position.y + (float)(p->height / 2);
        TR_TRY(tr_player_mounted_center(sim, p, &mcx, &mcy));
        TR_TRY(tr_cast_light_line(sim, mcx, mcy, mcx + p->velocity.x * 6.0f,
                                  mcy + p->velocity.y * 6.0f, 40.0f, 0.1f * 0.4f, 0.3f * 0.4f,
                                  1.0f * 0.4f, 1));
        TR_TRY(tr_cast_light_line(sim, p->position.x, cy, p->position.x + (float)p->width, cy,
                                  40.0f, 0.1f * 0.4f, 0.3f * 0.4f, 1.0f * 0.4f, 1));
        break;
    }
    case 36:
        return steam_minecart_effect(sim, p, 303);
    case 32:
        return exhaust_minecart_effect(sim, p, 31);
    case 34:
        return confetti_minecart_effect(sim, p);
    case 37:
        p->can_float_in_water = 1;
        extra_jump_enable(p, TR_EXTRA_JUMP_FLIPPER, 1);
        break;
    default:
        break;
    }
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

static int can_hover(const tr_tick_player_t *p, const tr_mount_data_t *d)
{
    /* Mount.CanHover Mount.cs:2240. */
    if (!p->mount.active || !d->uses_hover)
        return 0;
    if (p->mount.type == 49)
        return p->mount.frame_state == 4;
    return 1;
}

static int golf_wheel_dust(tr_tick_sim_t *sim, tr_tick_player_t *p, float lx, float ly)
{
    /* Mount.EmitGolfCartWheelDust Mount.cs 3519-3543. */
    const tr_world_t *w = &sim->ck->world;
    int32_t tx;
    int32_t ty;
    int32_t num;
    int32_t i;
    size_t id;
    int32_t t;

    if (tr_rng_next_max(&sim->main_rand, 5, 3521u) != 0)
        return TR_TICK_OK;
    tx = tr_f32_to_i32(lx / 16.0f);
    ty = tr_f32_to_i32((ly + p->grav_dir * 2.0f) / 16.0f);
    if (!(tx >= 10 && ty >= 10 && tx <= sim->world.max_tiles_x - 1 - 10
          && ty <= sim->world.max_tiles_y - 1 - 10))
        return TR_TICK_OK;
    if (!tr_player_worldgen_solid_tile(sim, tx, ty))
        return TR_TICK_OK;
    id = tr_tile_id(w, tx, ty);
    t = (int32_t)w->tile_type[id];
    num = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1);
    if (num > 1)
        num = 1;
    for (i = 0; i < num; i++) {
        int32_t ds = 6000;
        float vx;
        float vy;
        int rc = tr_world_make_tile_dust_slot(sim, tx, ty, t, w->state[id].frame_x,
                                              w->state[id].frame_y,
                                              (int32_t)w->liquid[id].amount, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.2f + (float)(-p->direction),
                                   vy * 0.2f + (0.0f - p->grav_dir) * 1.0f));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", lx, ly));
        TR_TRY(tr_npc_dust_scale_mul(sim, ds, 0.8f));
        {
            tr_ck_value_t *o = tr_npc_dust_obj(sim, ds);
            tr_ck_value_t *f = o ? tr_ck_obj_field_fast(o, "fadeIn") : NULL;
            if (f && f->kind == TR_CK_KIND_F32) {
                f->u.f32 *= 0.8f;
                /* The tree pool is still the live copy; mirror the slot into
                 * sim->dust[] for the typed readers landing later. */
                TR_TRY(tr_world_dust_typed_sync_slot(sim, ds));
            }
        }
    }
    return TR_TICK_OK;
}

typedef struct {
    float v2x, v2y, f1;
    int rc;
} golf_light_ctx_t;

static int golf_light_plot(tr_tick_sim_t *sim, void *vctx, int32_t x, int32_t y)
{
    /* DelegateMethods.CastLightOpen_StopForSolids_ScaleWithDistance
     * DelegateMethods.cs 550-567 with v3_1 = (0.7, 0.7, 0.7). */
    golf_light_ctx_t *c = (golf_light_ctx_t *)vctx;
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint32_t bits;
    int32_t t;

    if (x < 0 || x >= sim->world.max_tiles_x || y < 0 || y >= sim->world.max_tiles_y)
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    t = (int32_t)w->tile_type[id];
    if ((bits & TR_STATE_ACTIVE) == 0 || (bits & TR_STATE_ACTUATED) != 0
        || (t < 699 && sim->world.tile_solid_top[t]) || !(t < 699 && sim->world.tile_solid[t])) {
        float dx = c->v2x - (float)x, dy = c->v2y - (float)y;
        float num = (float)sqrt((double)(dx * dx + dy * dy));
        float m = 0.65f + (1.0f - 0.65f) * (num / c->f1);
        c->rc = tr_light_add(sim, x, y, 0.7f * m, 0.7f * m, 0.7f * m);
        return c->rc == TR_TICK_OK ? 1 : -1;
    }
    return 0;
}

static int golf_cart_light(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Mount.EmitGolfCartlight(Bottom + (direction * 40, -20), direction).
     * Mount.cs 3481, 3499-3515. */
    float wx = p->position.x + (float)(p->width / 2) + (float)(p->direction * 40);
    float wy = p->position.y + (float)p->height + -20.0f;
    float num = p->direction == -1 ? 3.14159274f : 0.0f;
    const float num2 = 3.14159274f / 32.0f;
    const int32_t num3 = 5;
    const float num4 = 200.0f;
    golf_light_ctx_t c;
    float num5;

    c.v2x = (float)(int32_t)(wx / 16.0f);
    c.v2y = (float)(int32_t)(wy / 16.0f);
    c.f1 = num4 / 16.0f;
    for (num5 = 0.0f; num5 < (float)num3; num5 += 1.0f) {
        float a = num + num2 * (num5 - (float)(num3 / 2));
        float vx = (float)cos((double)a), vy = (float)sin((double)a);
        int pr;
        c.rc = TR_TICK_OK;
        pr = tr_plot_tile_line(sim, (double)wx, (double)wy, (double)(wx + vx * num4),
                               (double)(wy + vy * num4), 8.0, golf_light_plot, &c);
        if (pr < 0)
            return c.rc;
    }
    return TR_TICK_OK;
}

static int golf_cart_frame(tr_tick_sim_t *sim, tr_tick_player_t *p, int state)
{
    /* Mount.UpdateFrame_GolfCart Mount.cs:3442. Wheel dust is skipped for
     * state 0/2/3/4. */
    if (state != 2) {
        if (p->mount.frame_extra_counter != 0.0f || p->mount.frame_extra != 0) {
            if (p->mount.frame_extra_counter == -1.0f) {
                p->mount.frame_extra_counter = 0.0f;
                p->mount.frame_extra = 1;
            }
            p->mount.frame_extra_counter += 1.0f;
            if (p->mount.frame_extra_counter >= 6.0f) {
                p->mount.frame_extra_counter = 0.0f;
                if (p->mount.frame_extra > 0)
                    p->mount.frame_extra--;
            }
        } else {
            p->mount.frame_extra = 0;
            p->mount.frame_extra_counter = 0.0f;
        }
    } else if (p->velocity.y >= 0.0f) {
        if (p->mount.frame_extra < 1)
            p->mount.frame_extra = 1;
        if (p->mount.frame_extra == 2) {
            p->mount.frame_extra_counter = -1.0f;
        } else {
            p->mount.frame_extra_counter += 1.0f;
            if (p->mount.frame_extra_counter >= 6.0f) {
                p->mount.frame_extra_counter = 0.0f;
                if (p->mount.frame_extra < 2)
                    p->mount.frame_extra++;
            }
        }
    }
    if (state != 2 && state != 0 && state != 3 && state != 4) {
        float bx = p->position.x + (float)(p->width / 2);
        float by = p->position.y + (float)p->height;
        int rc = golf_wheel_dust(sim, p, bx + (float)(p->direction * -20), by);
        if (rc != TR_TICK_OK)
            return rc;
        rc = golf_wheel_dust(sim, p, bx + (float)(p->direction * 20), by);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return golf_cart_light(sim, p);
}

static float get_tile_rotation(const tr_tick_sim_t *sim, float px, float py)
{
    /* Collision.GetTileRotation Collision.cs:2715-2779. */
    const tr_world_t *w = &sim->ck->world;
    const float pi = 3.14159274f;
    float num = fmodf(py, 16.0f);
    int32_t x = tr_f32_to_i32(px / 16.0f);
    int32_t y = tr_f32_to_i32(py / 16.0f);
    int flag = 0;
    int32_t k;

    for (k = 2; k >= 0; k--) {
        if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
            size_t id = tr_tile_id(w, x, y);
            uint32_t bits = w->state[id].bits;
            int32_t t = (int32_t)w->tile_type[id];
            if (bits & TR_STATE_ACTIVE) {
                if (t < 699 && sim->world.tile_solid[t]) {
                    int32_t sl = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
                    int32_t num5 = (bits & TR_STATE_HALF_BLOCK) ? 1 : (sl > 0 ? sl + 1 : 0);
                    int32_t num6;
                    if (!tr_tile_sets_platforms(t)) {
                        if (num5 == 2)
                            return pi / 4.0f;
                        if (num5 == 3)
                            return 0.0f - pi / 4.0f;
                        return 0.0f;
                    }
                    num6 = w->state[id].frame_x / 18;
                    if (((num6 >= 0 && num6 <= 7) || (num6 >= 12 && num6 <= 16))
                        && (num == 0.0f || flag))
                        return 0.0f;
                    switch (num6) {
                    case 8: case 19: case 21: case 23:
                        return 0.0f - pi / 4.0f;
                    case 10: case 20: case 22: case 24:
                        return pi / 4.0f;
                    case 25: case 26:
                        if (!flag) {
                            if (num5 == 2)
                                return pi / 4.0f;
                            if (num5 == 3)
                                return 0.0f - pi / 4.0f;
                            break;
                        }
                        return 0.0f;
                    default:
                        break;
                    }
                } else if (t < 699 && sim->world.tile_solid_top[t] && w->state[id].frame_y == 0
                           && flag) {
                    return 0.0f;
                }
            }
        }
        y++;
        flag = 1;
    }
    return 0.0f;
}

/* The 20-dust burst mounts 44 and 45 throw when they reach speed
 * (Mount.cs 2992-3010, 3046-3064). Shaders are presentation. */
/* Mount.RunSpeed (Mount.cs 285-311) where UpdateFrame reads it. The super
 * cart arm is not ported: tr_mount_run_speed reports it and UpdateEffects
 * fails closed on CastSuperCartLaser before a super cart frames. */

/* The RNG and dust of ParticleOrchestrator.Spawn_WallOfFleshGoatMountFlames
 * (one_in 8, ParticleOrchestrator.cs 1474-1511) and Spawn_FlameWaders
 * (one_in 16, 1434-1470); the flame particles are drawing state. */
int tr_particle_flames(tr_tick_sim_t *sim, float px, float py, int32_t one_in)
{
    int32_t i;

    /* SpawnParticlesDirect is skipped on a dedicated server
     * (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    for (i = -1; i <= 1; i++) {
        float vxp = px + (float)i * 5.3333335f;
        (void)tr_rng_next_max(&sim->main_rand, 3, 1476u);
        (void)tr_rng_next_double(&sim->main_rand, 1486u);
        if (tr_rng_next_max(&sim->main_rand, one_in, 1495u) == 0) {
            int32_t ds;
            int rc = tr_npc_dust_new(sim, vxp, py, 4, 4, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 2, 1497u) == 0) {
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.15f));
            } else {
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.6f));
            }
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.6f, 0.6f));
            TR_TRY(tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.2f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_add_position(sim, ds, 0.0f, -4.0f));
        }
    }
    return TR_TICK_OK;
}

static float mount_rs(const tr_tick_player_t *p)
{
    int ok = 0;
    return tr_mount_run_speed(p, &ok);
}

static int speed_burst(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                       const tr_mount_data_t *d, int32_t dtype)
{
    float cx = p->position.x + (float)(p->width / 2) + (float)(p->width * p->direction);
    float cy = p->position.y + (float)(p->height / 2);
    float num17 = 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 2995u);
    float k;
    float sg = (p->velocity.x != 0.0f || p->velocity.y != 0.0f) ? 1.0f : 0.0f;

    for (k = 0.0f; k < 20.0f; k += 1.0f) {
        int32_t ds;
        float ang = k * 6.2831855f / 20.0f + num17;
        float c = (float)cos((double)ang);
        float sn = (float)sin((double)ang);
        float vx = (0.0f * c - 1.0f * sn) * 0.8f;
        float vy = (0.0f * sn + 1.0f * c) * 0.8f;
        float dvx, dvy;
        int rc = tr_npc_dust_new(sim, cx, cy, 0, 0, dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", cx + vx * 40.0f, cy + vy * 30.0f));
        dvx = vx + (mount_rs(p) - sg);
        dvy = vy + 0.0f;
        if (p->velocity.x > 0.0f)
            dvx *= -1.0f;
        if (tr_rng_next_max(&sim->main_rand, 2, 3003u) == 0) {
            dvx *= 0.5f;
            dvy *= 0.5f;
        }
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                  1.5f + (float)tr_rng_next_double(&sim->main_rand, 3007u) * 0.8f));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f));
    }
    return TR_TICK_OK;
}

/* WorldGen.PlatformProperTopFrame WorldGen.cs 51959-51970
 * (TileObjectData.PlatformFrameWidth 18). */
static int platform_proper_top_frame(int16_t frame_x)
{
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int update_frame_body(tr_tick_sim_t *sim, tr_tick_player_t *p, int state)
{
    const tr_mount_data_t *d;
    float num26;

    /* Mount.UpdateFrame Mount.cs:2771. */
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
    if (d->emits_light) {
        /* Mount.cs 2784-2788: Center.ToTileCoordinates(). */
        int lrc = tr_light_add(sim, (int32_t)((p->position.x + (float)(p->width / 2)) / 16.0f),
                               (int32_t)((p->position.y + (float)(p->height / 2)) / 16.0f),
                               d->light_r, d->light_g, d->light_b);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    switch (p->mount.type) {
    case 52:
        if (state == 4)
            state = 2;
        break;
    case 17:
        {
            int grc = golf_cart_frame(sim, p, state);
            if (grc != TR_TICK_OK)
                return grc;
        }
        break;
    case 5:
        if (state != 2) {
            p->mount.frame_extra = 0;
            p->mount.frame_extra_counter = 0.0f;
        }
        break;
    case 7:
        state = 2;
        break;
    case 49:
        if (state != 4 && p->wet)
            p->mount.frame_state = (state = 4);
        {
            float num5 = p->velocity.y * 0.05f;

            if (p->direction < 0)
                num5 *= -1.0f;
            p->full_rotation = num5;
            p->full_rotation_origin.x = (float)(p->width / 2);
            p->full_rotation_origin.y = (float)(p->height / 2);
        }
        break;
    case 43:
        if (p->velocity.y == 0.0f)
            p->is_performing_pogostick_tricks = 0;
        if (p->is_performing_pogostick_tricks) {
            /* Mount.cs 2823-2824. */
            p->full_rotation += (float)p->direction * (3.14159274f * 2.0f) / 30.0f;
            p->full_rotation_origin.x = (float)(p->width / 2);
            p->full_rotation_origin.y = (float)p->height * 0.8f;
            break;
        }
        {
            float lim = mount_rs(p) - 0.2f;
            float t = 0.0f;

            if (lim > 0.0f) {
                t = fabsf(p->velocity.x) / lim;
                if (t < 0.0f)
                    t = 0.0f;
                if (t > 1.0f)
                    t = 1.0f;
            }
            p->full_rotation = (p->velocity.x > 0.0f ? 1.0f
                                : (p->velocity.x < 0.0f ? -1.0f : 0.0f)) * t * 0.4f;
        }
        p->full_rotation_origin.x = (float)(p->width / 2);
        p->full_rotation_origin.y = (float)p->height * 0.8f;
        break;
    case 9:
        if (!p->mount.aiming) {
            p->mount.frame_extra_counter += 1.0f;
            if (p->mount.frame_extra_counter >= 12.0f) {
                p->mount.frame_extra_counter = 0.0f;
                p->mount.frame_extra++;
                if (p->mount.frame_extra >= 6)
                    p->mount.frame_extra = 0;
            }
        }
        break;
    case 46:
        /* Mount.cs 2840-2872. */
        if (state != 0)
            state = 1;
        if (!p->mount.aiming) {
            if (state == 0) {
                p->mount.frame_extra = 12;
                p->mount.frame_extra_counter = 0.0f;
                break;
            }
            if (p->mount.frame_extra < 12)
                p->mount.frame_extra = 12;
            p->mount.frame_extra_counter += fabsf(p->velocity.x);
            if (p->mount.frame_extra_counter >= 8.0f) {
                p->mount.frame_extra_counter = 0.0f;
                p->mount.frame_extra++;
                if (p->mount.frame_extra >= 24)
                    p->mount.frame_extra = 12;
            }
        } else {
            if (p->mount.frame_extra < 24)
                p->mount.frame_extra = 24;
            p->mount.frame_extra_counter += 1.0f;
            if (p->mount.frame_extra_counter >= 3.0f) {
                p->mount.frame_extra_counter = 0.0f;
                p->mount.frame_extra++;
                if (p->mount.frame_extra >= 27)
                    p->mount.frame_extra = 24;
            }
        }
        break;
    case 8:
        if (state == 0 || state == 1) {
            /* Mount.cs 2873-2911: tilt to the ground under the drill. */
            const float pi = 3.14159274f;
            float px = p->position.x;
            float py = p->position.y + (float)p->height;
            int32_t num6 = tr_f32_to_i32(px / 16.0f);
            float num7 = 0.0f;
            float num8 = (float)p->width;
            float num10;
            float num11 = 0.0f;
            float num12 = pi / 20.0f;
            while (num8 > 0.0f) {
                float num9 = (float)((num6 + 1) * 16) - px;
                if (num9 > num8)
                    num9 = num8;
                num7 += get_tile_rotation(sim, px, py) * num9;
                num8 -= num9;
                px += num9;
                num6++;
            }
            num10 = num7 / (float)p->width - p->full_rotation;
            if (num10 < 0.0f)
                num11 = !(num10 > 0.0f - num12) ? 0.0f - num12 : num10;
            else if (num10 > 0.0f)
                num11 = !(num10 < num12) ? num12 : num10;
            if (num11 != 0.0f) {
                p->full_rotation += num11;
                if (p->full_rotation > pi / 4.0f)
                    p->full_rotation = pi / 4.0f;
                if (p->full_rotation < 0.0f - pi / 4.0f)
                    p->full_rotation = 0.0f - pi / 4.0f;
            }
        }
        break;
    case 14: {
        /* Basilisk charge and dust. Mount.cs 3124-3174. */
        int ok = 1;
        float rs = tr_mount_run_speed(p, &ok);
        int fast = fabsf(p->velocity.x) > rs / 2.0f;
        float num2 = p->velocity.x > 0.0f ? 1.0f : (p->velocity.x < 0.0f ? -1.0f : 0.0f);
        const float num3 = 12.0f;
        const float num4 = 40.0f;
        int32_t i;
        int32_t j;
        int32_t n;
        int rc;
        if (!fast) {
            p->basilisk_charge = 0.0f;
        } else {
            p->basilisk_charge += 1.0f / 180.0f;
            if (p->basilisk_charge < 0.0f)
                p->basilisk_charge = 0.0f;
            if (p->basilisk_charge > 1.0f)
                p->basilisk_charge = 1.0f;
        }
        if ((double)p->position.y > sim->world.world_surface * 16.0 + 160.0) {
            /* Mount.cs 3134-3135. */
            rc = tr_light_add_pos(sim, p->position.x + (float)(p->width / 2), p->position.y + (float)(p->height / 2), 0.5f, 0.1f, 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (fast && p->velocity.y == 0.0f) {
            for (i = 0; i < 2; i++) {
                int32_t ds = 6000;
                float r1;
                rc = tr_npc_dust_new(sim, p->position.x, p->position.y + (float)p->height,
                                     p->width, 6, 31, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                r1 = (float)tr_rng_next_double(&sim->main_rand, 3140u);
                TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", p->velocity.x * 0.15f, r1 * -2.0f));
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                          0.5f + (float)tr_rng_next_double(&sim->main_rand, 3142u) * 0.8f));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                          0.5f + (float)tr_rng_next_double(&sim->main_rand, 3143u) * 1.0f));
            }
            if (p->c_mount == 0) {
                p->position.x += num2 * 24.0f;
                rc = tr_player_floor_visuals(sim, p, 1);
                p->position.x -= num2 * 24.0f;
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (num2 != (float)p->direction)
            break;
        n = (int32_t)(3.0f * p->basilisk_charge);
        for (j = 0; j < n; j++) {
            int32_t ds = 6000;
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            float vx0 = cx + num2 * num4;
            float vy0 = cy + num3;
            float dx;
            float dy;
            float len;
            float vx;
            float vy;
            float f;
            float pl_len;
            rc = tr_npc_dust_new(sim, p->position.x, p->position.y + (float)p->height,
                                 p->width, 6, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dx = cx + num2 * (num4 - 2.0f);
            dy = cy + (num3 - 6.0f + (float)tr_rng_next_double(&sim->main_rand, 3159u) * 12.0f);
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", dx, dy));
            vx = dx - vx0;
            vy = dy - vy0;
            /* SafeNormalize(Vector2.Zero). */
            if ((vx == 0.0f && vy == 0.0f) || isnan(vx) || isnan(vy)) {
                vx = 0.0f;
                vy = 0.0f;
            } else {
                float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                vx *= inv;
                vy *= inv;
            }
            f = 3.5f + (float)tr_rng_next_double(&sim->main_rand, 3160u) * 0.5f;
            vx *= f;
            vy *= f;
            if (vy < 0.0f)
                vy *= 1.0f + 2.0f * (float)tr_rng_next_double(&sim->main_rand, 3162u);
            vx += p->velocity.x * 0.55f;
            vy += p->velocity.y * 0.55f;
            pl_len = (float)sqrt((double)(p->velocity.x * p->velocity.x
                                          + p->velocity.y * p->velocity.y));
            len = pl_len / rs;
            vx *= len;
            vy *= len;
            vx *= p->basilisk_charge;
            vy *= p->basilisk_charge;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                      0.5f + (float)tr_rng_next_double(&sim->main_rand, 3169u) * 0.8f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                      0.5f + (float)tr_rng_next_double(&sim->main_rand, 3170u) * 1.0f));
        }
        break;
    }
    case 10:
    case 40:
    case 41:
    case 42:
    case 47: {
        int flag5 = fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 2.0f;
        int32_t mt = p->mount.type;

        /* Mount.cs 2914-2976. Dust shaders are presentation. */
        if (state == 1) {
            int flag6 = 0;
            if (flag5) {
                state = 5;
                if (p->mount.frame_extra < 6)
                    flag6 = 1;
                p->mount.frame_extra++;
            } else {
                p->mount.frame_extra = 0;
            }
            if ((mt == 10 || mt == 47) && flag6) {
                int32_t dtype = 6;
                float cx, cy, num22, num23;
                if (mt == 10) {
                    static const int32_t k_sel[3] = { 176, 177, 179 };
                    dtype = k_sel[tr_rng_next_max(&sim->main_rand, 3, 2932u)];
                }
                cx = p->position.x + (float)(p->width / 2) + (float)(p->width * p->direction);
                cy = p->position.y + (float)(p->height / 2);
                num22 = 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 2936u);
                for (num23 = 0.0f; num23 < 14.0f; num23 += 1.0f) {
                    int32_t ds;
                    float ang = num23 * 6.2831855f / 14.0f + num22;
                    float c = (float)cos((double)ang);
                    float sn = (float)sin((double)ang);
                    /* Vector2.UnitY.RotatedBy(ang). */
                    float vx = 0.0f * c - 1.0f * sn;
                    float vy = 0.0f * sn + 1.0f * c;
                    int32_t sg = p->velocity.x > 0.0f ? 1 : (p->velocity.x < 0.0f ? -1 : 0);
                    int rc = tr_npc_dust_new(sim, cx, cy, 0, 0, dtype, 0.0f, 0.0f, 0,
                                             0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    vx *= 0.2f * (float)p->mount.frame_extra;
                    vy *= 0.2f * (float)p->mount.frame_extra;
                    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", cx + vx * 40.0f,
                                                cy + vy * 30.0f));
                    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity",
                                                vx + (mount_rs(p)
                                                      - (float)(sg * p->mount.frame_extra * 2)),
                                                vy + 0.0f));
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                    if (mt == 47)
                        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
                    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                              1.0f + (float)tr_rng_next_double(&sim->main_rand, 2949u) * 0.8f));
                    TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                              (float)tr_rng_next_double(&sim->main_rand, 2950u) * 2.0f));
                }
            }
        }
        if (mt == 10 && flag5) {
            static const int32_t k_sel[3] = { 176, 177, 179 };
            int32_t ds;
            int32_t dtype = k_sel[tr_rng_next_max(&sim->main_rand, 3, 2958u)];
            int rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height,
                                     dtype, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                      0.5f + (float)tr_rng_next_double(&sim->main_rand, 2961u) * 0.8f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                      1.0f + (float)tr_rng_next_double(&sim->main_rand, 2962u) * 2.0f));
        }
        if (mt == 47 && flag5 && p->velocity.y == 0.0f) {
            /* Mount.cs 2966-2973, then ParticleOrchestrator
             * Spawn_WallOfFleshGoatMountFlames (netMode 0 spawns it,
             * ParticleOrchestrator.cs 1474-1511): the flame particles are
             * drawing state; their RNG and dust are not. */
            const tr_world_t *w = &sim->ck->world;
            int32_t num24 = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
            int32_t num25 = tr_f32_to_i32(p->position.y + (float)p->height - 1.0f) / 16;
            int32_t ty = num25 + 1;
            int ok = 0;
            if (num24 >= 0 && ty >= 0 && num24 < w->width && ty < w->height) {
                size_t id = tr_tile_id(w, num24, ty);
                uint32_t bits = w->state[id].bits;
                int32_t t = (int32_t)w->tile_type[id];
                if ((bits & TR_STATE_ACTIVE) && w->liquid[id].amount == 0 && t < 699
                    && (sim->world.tile_solid[t] || sim->world.tile_solid_top[t])) {
                    int32_t sl = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
                    if (sl == 1 || sl == 2) {
                        /* WorldGen.SolidTileAllowBottomSlope WorldGen.cs:51975:
                         * a top-sloped tile still anchors when it is a
                         * platform with a proper top frame (PlatformFrameWidth
                         * 18, PlatformProperTopFrame WorldGen.cs:51959). */
                        if (tr_tile_sets_platforms(t)
                            && platform_proper_top_frame(w->state[id].frame_x)
                            && !(bits & TR_STATE_ACTUATED))
                            ok = 1;
                    } else if (!(bits & TR_STATE_HALF_BLOCK) && !(bits & TR_STATE_ACTUATED)) {
                        ok = 1;
                    }
                }
            } else {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED goat flames tile off the map Mount.cs:2969");
            }
            if (ok) {
                float px = (float)(num24 * 16 + 8);
                float py = (float)(num25 * 16 + 16);
                int rc2;
                rc2 = tr_particle_flames(sim, px, py, 8);
                if (rc2 != TR_TICK_OK)
                    return rc2;
            }
        }
        break;
    }
    case 44: {
        /* Mount.cs 2980-3033. */
        int8_t *msd = &sim->mount_specific_flag[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        int flag3 = fabsf(p->velocity.x) > tr_mount_dash_speed(p) - mount_rs(p) / 4.0f;
        int32_t num19;
        state = 1;
        if (*msd && !flag3) {
            *msd = 0;
        } else if (!*msd && flag3) {
            *msd = 1;
            TR_TRY(speed_burst(sim, p, d, 228));
        }
        num19 = (int32_t)mount_rs(p) - (int32_t)fabsf(p->velocity.x);
        if (num19 <= 0)
            num19 = 1;
        if (tr_rng_next_max(&sim->main_rand, num19, 3017u) == 0) {
            int32_t num20 = 22;
            int32_t num21 = p->width / 2 + 10;
            float bx = p->position.x + (float)(p->width / 2) - (float)num21;
            float by = p->position.y + (float)p->height - (float)(num20 - 6);
            int32_t ds;
            int rc = tr_npc_dust_new(sim, bx, by, num21 * 2, num20, 228, 0.0f, 0.0f, 0,
                                     0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                      0.25f + (float)tr_rng_next_double(&sim->main_rand, 3028u) * 0.8f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                      0.5f + (float)tr_rng_next_double(&sim->main_rand, 3029u) * 2.0f));
        }
        break;
    }
    case 45: {
        /* Mount.cs 3035-3091. */
        int8_t *msd = &sim->mount_specific_flag[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        int flag = fabsf(p->velocity.x) > tr_mount_dash_speed(p) * 0.9f;
        if (*msd && !flag) {
            *msd = 0;
        } else if (!*msd && flag) {
            *msd = 1;
            TR_TRY(speed_burst(sim, p, d, 6));
        }
        if (flag) {
            static const int32_t k_sel[3] = { 6, 6, 31 };
            int32_t num15 = k_sel[tr_rng_next_max(&sim->main_rand, 3, 3067u)];
            int32_t num16 = 6;
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            int32_t ds;
            int rc = tr_npc_dust_new(sim, cx - (float)num16, cy - (float)(num16 - 12),
                                     num16 * 2, num16 * 2, num15, 0.0f, 0.0f, 0,
                                     0, 0, 0, 0, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", p->velocity.x * 0.1f,
                                        p->velocity.y * 0.1f));
            if (tr_rng_next_max(&sim->main_rand, 2, 3076u) == 0)
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                      0.7f + (float)tr_rng_next_double(&sim->main_rand, 3079u) * 0.8f));
            if (tr_rng_next_max(&sim->main_rand, 3, 3080u) == 0)
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.1f));
            if (num15 == 31) {
                TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                TR_TRY(tr_npc_dust_scale_mul(sim, ds, 1.5f));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.2f));
            }
        }
        break;
    }
    case 48:
        state = 1;
        break;
    case 39:
        /* Mount.cs 3095-3103. */
        p->mount.frame_extra_counter += 1.0f;
        if (p->mount.frame_extra_counter > 6.0f) {
            p->mount.frame_extra_counter = 0.0f;
            p->mount.frame_extra++;
            if (p->mount.frame_extra > 5)
                p->mount.frame_extra = 0;
        }
        break;
    case 50:
        /* Mount.cs 3104-3121. Flight() spends a fly tick. */
        if (p->velocity.y == 0.0f) {
            p->mount.frame_extra_counter = 0.0f;
            p->mount.frame_extra = 3;
            break;
        }
        p->mount.frame_extra_counter += 1.0f;
        if (p->mount.fly_time > 0) {
            p->mount.fly_time--;
            p->mount.frame_extra_counter += 1.0f;
        }
        if (p->mount.frame_extra_counter > 7.0f) {
            p->mount.frame_extra_counter = 0.0f;
            p->mount.frame_extra++;
            if (p->mount.frame_extra > 3)
                p->mount.frame_extra = 0;
        }
        break;
    default:
        break;
    }

    switch (state) {
    case 0:
        /* Mount.UpdateFrame state 0: Mount.cs 3180-3247. */
        if (d->idle_frame_count != 0) {
            if (p->mount.type == 5) {
                if (p->mount.fatigue != 0.0f) {
                    if (p->mount.idle_time == 0)
                        p->mount.idle_time_next = p->mount.idle_time + 1;
                } else {
                    p->mount.idle_time = 0;
                    p->mount.idle_time_next = 2;
                }
            } else if (p->mount.idle_time == 0) {
                p->mount.idle_time_next = tr_rng_next_range(&sim->main_rand, 900, 1500, 3193u);
                if (p->mount.type == 17)
                    p->mount.idle_time_next = tr_rng_next_range(&sim->main_rand, 120, 300, 3195u);
            }
            p->mount.idle_time++;
        }
        p->mount.frame_counter += 1.0f;
        if (d->idle_frame_count != 0
            && p->mount.idle_time >= p->mount.idle_time_next) {
            int32_t num30;
            float num29;

            num29 = (float)d->idle_frame_delay;
            if (p->mount.type == 5 && d->fatigue_max != 0)
                num29 *= 2.0f - 1.0f * p->mount.fatigue / (float)d->fatigue_max;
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
            if (p->mount.type == 5)
                p->mount.frame_extra = p->mount.frame;
            if (p->mount.type == 17) {
                p->mount.frame_extra = p->mount.frame;
                p->mount.frame = 0;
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
        /* Mount.UpdateFrame state 1: Mount.cs 3248-3296. */
        switch (p->mount.type) {
        case 9:
        case 46:
            num26 = p->mount.flip_draw ? -fabsf(p->velocity.x) : fabsf(p->velocity.x);
            break;
        case 44:
            num26 = fmaxf(1.0f, fabsf(p->velocity.x) * 0.25f);
            break;
        case 48: {
            float vx = p->velocity.x;
            float vy = p->velocity.y;

            num26 = fmaxf(0.5f, sqrtf(vx * vx + vy * vy) * 0.125f);
            break;
        }
        case 6:
        case 13:
            num26 = p->mount.flip_draw ? p->velocity.x : -p->velocity.x;
            break;
        case 50:
            num26 = fabsf(p->velocity.x) * 0.5f;
            break;
        default:
            num26 = fabsf(p->velocity.x);
            break;
        }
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
        /* Mount.UpdateFrame state 3: Mount.cs 3297-3305. */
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
        /* Mount.UpdateFrame state 2: Mount.cs 3306-3348. */
        p->mount.frame_counter += 1.0f;
        if (p->mount.frame_counter > (float)d->in_air_frame_delay) {
            p->mount.frame_counter -= (float)d->in_air_frame_delay;
            p->mount.frame++;
        }
        if (p->mount.frame < d->in_air_frame_start
            || p->mount.frame >= d->in_air_frame_start + d->in_air_frame_count)
            p->mount.frame = d->in_air_frame_start;
        if (p->mount.type == 4) {
            if (p->velocity.y < 0.0f)
                p->mount.frame = 3;
            else
                p->mount.frame = 6;
        } else if (p->mount.type == 52) {
            if (p->velocity.y < 0.0f)
                p->mount.frame = d->in_air_frame_start;
            if (p->mount.frame == d->in_air_frame_start + d->in_air_frame_count - 1)
                p->mount.frame_counter = 0.0f;
        } else if (p->mount.type == 5) {
            float num27 = (d->fatigue_max != 0)
                ? (p->mount.fatigue / (float)d->fatigue_max) : 0.0f;

            p->mount.frame_extra_counter += 6.0f - 4.0f * num27;
            if (p->mount.frame_extra_counter > (float)d->flying_frame_delay) {
                p->mount.frame_extra++;
                p->mount.frame_extra_counter -= (float)d->flying_frame_delay;
            }
            if (p->mount.frame_extra < d->flying_frame_start
                || p->mount.frame_extra >= d->flying_frame_start + d->flying_frame_count)
                p->mount.frame_extra = d->flying_frame_start;
        } else if (p->mount.type == 23) {
            float num28;
            float vx = p->velocity.x;
            float vy = p->velocity.y;

            num28 = sqrtf(vx * vx + vy * vy);
            if (num28 < 1.0f) {
                p->mount.frame = 0;
                p->mount.frame_counter = 0.0f;
            } else if (num28 > 5.0f) {
                p->mount.frame_counter += 1.0f;
            }
        }
        return TR_TICK_OK;
    case 4: {
        /* Mount.UpdateFrame state 4: Mount.cs 3349-3364. */
        int32_t num31;

        num31 = (int32_t)((fabsf(p->velocity.x) + fabsf(p->velocity.y)) / 2.0f);
        p->mount.frame_counter += (float)num31;
        if (p->mount.frame_counter > (float)d->swim_frame_delay) {
            p->mount.frame_counter -= (float)d->swim_frame_delay;
            p->mount.frame++;
        }
        if (p->mount.frame < d->swim_frame_start
            || p->mount.frame >= d->swim_frame_start + d->swim_frame_count)
            p->mount.frame = d->swim_frame_start;
        if (p->mount.type == 37 && p->velocity.x == 0.0f)
            p->mount.frame = 4;
        return TR_TICK_OK;
    }
    case 5: {
        /* Mount.cs 3365-3404. */
        switch (p->mount.type) {
        case 9:
            num26 = !p->mount.flip_draw ? fabsf(p->velocity.x) : tr_zero_minus_abs_f(p->velocity.x);
            break;
        case 6:
        case 13:
            num26 = p->mount.flip_draw ? p->velocity.x : 0.0f - p->velocity.x;
            break;
        default:
            num26 = fabsf(p->velocity.x);
            break;
        }
        p->mount.frame_counter += num26;
        if (num26 >= 0.0f) {
            if (p->mount.frame_counter > (float)d->dashing_frame_delay) {
                p->mount.frame_counter -= (float)d->dashing_frame_delay;
                p->mount.frame++;
            }
            if (p->mount.frame < d->dashing_frame_start
                || p->mount.frame >= d->dashing_frame_start + d->dashing_frame_count)
                p->mount.frame = d->dashing_frame_start;
        } else {
            if (p->mount.frame_counter < 0.0f) {
                p->mount.frame_counter += (float)d->dashing_frame_delay;
                p->mount.frame--;
            }
            if (p->mount.frame < d->dashing_frame_start
                || p->mount.frame >= d->dashing_frame_start + d->dashing_frame_count)
                p->mount.frame = d->dashing_frame_start + d->dashing_frame_count - 1;
        }
        return TR_TICK_OK;
    }
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateFrame state %d Mount.cs:3179",
                                state);
    }
}

static int try_beginning_flight(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_mount_data_t *d, int state)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t hit;
    int hover_ignore;

    /* Mount.TryBeginningFlight Mount.cs:3407. */
    if (p->mount.frame_state == state || (state != 2 && state != 3)
        || !can_hover(p, d) || p->control_up || p->control_down || p->control_jump)
        return TR_TICK_OK;
    fill_collision_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y - 0.001f;
    vel.x = 0.0f;
    vel.y = 1.0f * p->grav_dir;
    hit = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 0, 0,
                                      tr_f32_to_i32(p->grav_dir));
    store_collision_ctx(sim, &ctx);
    if (hit.y == 0.0f)
        return TR_TICK_OK;
    hover_ignore = (p->mount.type == 7 || p->mount.type == 8 || p->mount.type == 12
                    || p->mount.type == 23 || p->mount.type == 44
                    || p->mount.type == 49);
    if (hover_ignore) {
        p->position.y += -0.001f;
        return TR_TICK_OK;
    }
    {
        float num = p->gravity * p->grav_dir;

        p->position.y -= p->velocity.y;
        p->velocity.y -= num;
    }
    return TR_TICK_OK;
}

static int try_landing(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t hit;

    /* Mount.TryLanding Mount.cs:3433. */
    if (!((p->mount.frame_state == 3 || p->mount.frame_state == 2)
          && !p->control_up && !p->control_down && !p->control_jump))
        return TR_TICK_OK;
    fill_collision_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = 0.0f;
    vel.y = 1.0f * p->grav_dir * 4.0f;
    hit = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 0, 0,
                                      tr_f32_to_i32(p->grav_dir));
    store_collision_ctx(sim, &ctx);
    if (hit.y == 0.0f)
        return update_frame_body(sim, p, intended_grounded_frame(p));
    return TR_TICK_OK;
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
            rc = try_beginning_flight(sim, p, d, 3);
            if (rc != TR_TICK_OK)
                return rc;
            rc = update_frame_body(sim, p, 3);
            if (rc != TR_TICK_OK)
                return rc;
            return try_landing(sim, p);
        }
        if (p->wet)
            return update_frame_body(sim, p, 4);
        rc = try_beginning_flight(sim, p, d, 2);
        if (rc != TR_TICK_OK)
            return rc;
        rc = update_frame_body(sim, p, 2);
        if (rc != TR_TICK_OK)
            return rc;
        return try_landing(sim, p);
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
    {
        /* mount.RunSpeed / DashSpeed / Acceleration (Mount.cs 285-330). */
        int ok = 1;
        float rs = tr_mount_run_speed(p, &ok);
        if (!ok)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED MountRunSpeeds super cart Mount.cs:307");
        p->max_run_speed = rs;
    }
    p->acc_run_speed = tr_mount_dash_speed(p);
    p->run_acceleration = tr_mount_acceleration(p);
    if (p->mount.type == 12 && mount_fishron_special(sim, p) < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED InAPlaceWithWind off the map WorldGen.cs:65141");
    if (p->mount.type == 12 && !mount_fishron_special(sim, p)) {
        p->run_acceleration /= 2.0f;
        p->max_run_speed /= 2.0f;
    }
    ability_recovery(p, d);
    if (tr_mount_is_cart(p->mount.type) && p->velocity.y == 0.0f) {
        if (!on_track(sim, p)) {
            p->full_rotation = 0.0f;
            p->on_wrong_ground = 1;
            p->run_slowdown = 0.2f;
            if ((p->control_left && p->release_left)
                || (p->control_right && p->release_right)) {
                rc = tr_mount_dismount(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            p->run_slowdown = p->run_acceleration;
            p->on_wrong_ground = 0;
        }
    }
    if (p->mount.type == 8)
        return update_drill(sim, p);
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
    else if (p->mount.type == 4 || p->mount.type == 49) {
        if (p->mount.frame_state == 4)
            num += 5;
    }
    if (p->mount.should_super_cart)
        num = 15;
    return num;
}

static float mount_jump_speed(const tr_tick_player_t *p, const tr_mount_data_t *d)
{
    float num;

    /* Mount.JumpSpeed Mount.cs:2205. */
    num = d->jump_speed;
    if (p->mount.type == 0 || p->mount.type == 1)
        num += fabsf(p->velocity.x) / 7.0f;
    else if (p->mount.type == 4 || p->mount.type == 49) {
        if (p->mount.frame_state == 4)
            num += 2.5f;
    }
    if (p->mount.should_super_cart)
        num = 5.15f;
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

/* Mount property getters for the composed Player.Update
 * (player_update_full.c). Mount.cs:241-390, 2229-2250. */
int tr_mount_can_fly(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d;
    if (!p->mount.active)
        return 0;
    d = mount_data(p->mount.type);
    if (!d || d->flight_time_max == 0)
        return 0;
    return p->mount.type != 48;
}

int tr_mount_can_hover(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    return d ? can_hover(p, d) : 0;
}

float tr_mount_fall_damage(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    return d ? d->fall_damage : 0.0f;
}

int tr_mount_block_extra_jumps(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    return d ? d->block_extra_jumps : 0;
}

int32_t tr_mount_body_frame(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    return d ? d->body_frame : 0;
}

/* Mount.RunSpeed Mount.cs:285. Returns 0 and sets *ok = 0 for the
 * super-cart arm. */
float tr_mount_run_speed(const tr_tick_player_t *p, int *ok)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    int32_t t = p->mount.type;
    int32_t fs = p->mount.frame_state;
    *ok = d != NULL;
    if (!d)
        return 0.0f;
    if (t == 4 && fs == 4)
        return d->swim_speed;
    if ((t == 12 || t == 44 || t == 49) && fs == 4)
        return d->swim_speed;
    if (t == 12 && fs == 2)
        return d->run_speed + 13.5f;
    if (t == 44 && fs == 2)
        return d->run_speed + 4.0f;
    if (t == 5 && fs == 2)
        return d->run_speed + 4.0f * (1.0f - p->mount.fatigue / p->mount.fatigue_max);
    if (t == 50 && fs == 2)
        return d->run_speed + 2.0f;
    if (p->mount.should_super_cart)
        return 20.0f; /* MountData.MinecartUpgradeRunSpeed Mount.cs:165 */
    return d->run_speed;
}

/* Mount.AllowDirectionChange Mount.cs:382-390. */
int tr_mount_allow_direction_change(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    if (p->mount.type == 9 && d)
        return p->mount.ability_cooldown < d->ability_cooldown / 2;
    return 1;
}

/* Mount.DashSpeed / Acceleration Mount.cs:314-330; the super cart uses
 * MinecartUpgradeDashSpeed 20 / MinecartUpgradeAcceleration 0.1
 * (Mount.cs 167-171). */
float tr_mount_dash_speed(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    if (d && p->mount.should_super_cart)
        return 20.0f;
    return d ? d->dash_speed : 0.0f;
}

float tr_mount_acceleration(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d = mount_data(p->mount.type);
    if (d && p->mount.should_super_cart)
        return 0.1f;
    return d ? d->acceleration : 0.0f;
}

int32_t tr_mount_flight_time_max(const tr_tick_player_t *p)
{
    const tr_mount_data_t *d;
    if (!p->mount.active)
        return 0;
    d = mount_data(p->mount.type);
    return d ? d->flight_time_max : 0;
}

int tr_mount_hover(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Mount.Hover Mount.cs 2599-2745. Lighting.AddLight is presentation. */
    const tr_mount_data_t *d = mount_data(p->mount.type);
    int32_t t = p->mount.type;
    int flag;
    int flag2;

    if (!d)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Mount.Hover type %d Mount.cs:2599", (int)t);
    if (t == 8 && (p->who_am_i < 0 || p->who_am_i >= TR_TICK_SIM_PLAYER_CAP
                   || !sim->mount_drill[p->who_am_i].has))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Mount.Hover drill data null Mount.cs:2722");
    flag = t == 7 || t == 8 || t == 12 || t == 23 || t == 44 || t == 49;
    flag2 = p->mount.frame_state == 2 || p->mount.frame_state == 4;
    if (t == 49)
        flag2 = p->mount.frame_state == 4;
    if (flag2) {
        int flag3 = 1;
        float num = 1.0f;
        float num2 = p->gravity / 0.4f;
        float num3;
        int flag4 = t != 48;
        float num4;
        float num5;
        int flag5 = 0;
        float num6;

        if (p->slow_fall)
            num2 /= 3.0f;
        if (num2 < 0.25f)
            num2 = 0.25f;
        if (!flag) {
            if (p->mount.fly_time > 0)
                p->mount.fly_time--;
            else if (p->mount.fatigue < p->mount.fatigue_max)
                p->mount.fatigue += num2;
            else
                flag3 = 0;
        }
        if (t == 12 && mount_fishron_special(sim, p) < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED InAPlaceWithWind off the map WorldGen.cs:65141");
        if (t == 12 && !mount_fishron_special(sim, p))
            num = 0.5f;
        num3 = p->mount.fatigue / p->mount.fatigue_max;
        if (flag)
            num3 = 0.0f;
        num4 = 4.0f * num3;
        num5 = 4.0f * num3;
        if (t == 48) {
            num4 = 0.0f;
            num5 = 0.0f;
            if (!flag3)
                flag5 = 1;
            if (p->control_down)
                num5 = 8.0f;
        }
        if (num4 == 0.0f)
            num4 = -0.001f;
        if (num5 == 0.0f)
            num5 = -0.001f;
        num6 = p->velocity.y;
        if (flag4 && (p->control_up || p->control_jump) && flag3) {
            num4 = -2.0f - 6.0f * (1.0f - num3);
            if (t == 48)
                num4 /= 3.0f;
            num6 -= d->acceleration * num;
        } else if (p->control_down) {
            num6 += d->acceleration * num;
            num5 = 8.0f;
        } else if (flag5) {
            num6 += p->gravity * p->grav_dir;
            num5 = 4.0f;
        }
        if (num6 < num4)
            num6 = !(num4 - num6 < d->acceleration) ? num6 + d->acceleration * num : num4;
        else if (num6 > num5)
            num6 = !(num6 - num5 < d->acceleration) ? num6 - d->acceleration * num : num5;
        p->velocity.y = num6;
        if (num4 == -0.001f && num5 == -0.001f && num6 == -0.001f)
            p->position.y -= -0.001f;
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    } else if (!flag) {
        p->velocity.y += p->gravity * p->grav_dir;
    } else if (p->velocity.y == 0.0f) {
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;
        tr_vec2_t vel;
        tr_vec2_t out;
        pos.x = p->position.x;
        pos.y = p->position.y;
        vel.x = 0.0f;
        vel.y = p->grav_dir * 1.0f;
        fill_collision_ctx(sim, &ctx);
        out = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height, 0, 0,
                                          (int32_t)p->grav_dir);
        store_collision_ctx(sim, &ctx);
        if (out.y != 0.0f || p->control_down)
            p->velocity.y = 0.001f;
    } else if (p->velocity.y == -0.001f) {
        p->velocity.y -= -0.001f;
    }

    if (t == 7) {
        float num8 = p->velocity.x / d->dash_speed;
        if ((double)num8 > 0.95)
            num8 = 0.95f;
        if ((double)num8 < -0.95)
            num8 = -0.95f;
        p->full_rotation = 3.14159274f / 4.0f * num8 / 2.0f;
    } else if (t == 8) {
        /* Mount.cs 2712-2730. */
        float num10 = p->velocity.x / d->dash_speed;
        float orr;
        if ((double)num10 > 0.95)
            num10 = 0.95f;
        if ((double)num10 < -0.95)
            num10 = -0.95f;
        p->full_rotation = 3.14159274f / 4.0f * num10 / 2.0f;
        orr = sim->mount_drill[p->who_am_i].outer_ring_rotation;
        orr += p->velocity.x / 80.0f;
        if (orr > 3.14159274f)
            orr -= 3.14159274f * 2.0f;
        else if (orr < -3.14159274f)
            orr += 3.14159274f * 2.0f;
        sim->mount_drill[p->who_am_i].outer_ring_rotation = orr;
    } else if (t == 23) {
        float v = (0.0f - p->velocity.y) / d->dash_speed;
        float v2 = p->velocity.x / d->dash_speed;
        float num11;
        float num12;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        if (v2 > 1.0f) v2 = 1.0f;
        if (v2 < -1.0f) v2 = -1.0f;
        num11 = -3.14159274f / 16.0f * v * (float)p->direction;
        num12 = 3.14159274f / 16.0f * v2;
        p->full_rotation = num11 + num12;
        p->full_rotation_origin.x = (float)(p->width / 2);
        p->full_rotation_origin.y = (float)p->height;
    }
    return TR_TICK_OK;
}

/* ---- Mount.UseDrill (Mount.cs 2348-2449) -------------------------------- */

typedef struct {
    tr_tick_sim_t *sim;
    int32_t w;
    int purpose;
    int32_t tx;
    int32_t ty;
    int err;
} drill_cursor_t;

/* The callback of DrillSmartCursor_Blocks / _Walls (Mount.cs 2464-2475,
 * 2495-2507): 1 keeps walking (the tile is no target), 0 stops on a target,
 * negative is an error. */
static int drill_plot(drill_cursor_t *c, int32_t x, int32_t y)
{
    tr_tick_sim_t *sim = c->sim;
    const tr_world_t *w = &sim->ck->world;
    int32_t i;
    size_t id;

    c->tx = x;
    c->ty = y;
    for (i = 0; i < 8; i++)
        if (sim->mount_drill[c->w].beams[i].x == x && sim->mount_drill[c->w].beams[i].y == y
            && sim->mount_drill[c->w].beams[i].last_purpose == c->purpose)
            return 1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
        c->err = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                  "UNIMPLEMENTED drill cursor off the map Mount.cs:2474");
        return -1;
    }
    id = tr_tile_id(w, x, y);
    if (c->purpose == 0) {
        int ok = 0;
        int rc = tr_player_can_kill_tile(sim, x, y, &ok);
        if (rc != TR_TICK_OK) {
            c->err = rc;
            return -1;
        }
        if (!ok)
            return 1;
        if ((w->state[id].bits & TR_STATE_ACTUATED) || !(w->state[id].bits & TR_STATE_ACTIVE))
            return 1;
        return 0;
    }
    if (w->wall_type[id] <= 0 || !tr_player_can_smash_wall(sim, x, y))
        return 1;
    return 0;
}

/* Utils.PlotLine Utils.cs 1260-1303. */
static int drill_plot_line(drill_cursor_t *c, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                           int jump)
{
    int flag;
    int32_t num, num2, num3, num4, num5, num6, i, t;
    int r;

    if (x0 == x1 && y0 == y1)
        return drill_plot(c, x0, y0);
    flag = abs(y1 - y0) > abs(x1 - x0);
    if (flag) {
        t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
    }
    num = abs(x1 - x0);
    num2 = abs(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = x0 < x1 ? 1 : -1;
    num6 = y0 < y1 ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        r = flag ? drill_plot(c, num4, i) : drill_plot(c, i, num4);
        if (r <= 0)
            return r;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            r = flag ? drill_plot(c, num4, i) : drill_plot(c, i, num4);
            if (r <= 0)
                return r;
        }
        num3 += num;
    }
    return 1;
}

static int32_t tile_coord_d(double v)
{
    /* Vector2D.ToTileCoordinates: (int)v >> 4. */
    return (int32_t)v >> 4;
}

/* Utils.PlotTileLine(Vector2, Vector2, float) Utils.cs 1332-1347. */
static int drill_plot_tile_line(drill_cursor_t *c, float sxf, float syf, float exf, float eyf,
                                float widthf)
{
    double sx = sxf, sy = syf, ex = exf, ey = eyf;
    double num = (double)widthf / 2.0;
    double dx = ex - sx, dy = ey - sy;
    double len = sqrt(dx * dx + dy * dy);
    double inv = 1.0 / len;
    double ux = dx * inv, uy = dy * inv;
    double px = (0.0 - uy) * num, py = ux * num;
    int32_t p0x = tile_coord_d(sx - px), p0y = tile_coord_d(sy - py);
    int32_t p1x = tile_coord_d(sx + px), p1y = tile_coord_d(sy + py);
    int32_t p2x = tile_coord_d(sx), p2y = tile_coord_d(sy);
    int32_t p3x = tile_coord_d(ex), p3y = tile_coord_d(ey);
    int32_t minx = p0x - p2x, miny = p0y - p2y, maxx = p1x - p2x, maxy = p1y - p2y;
    int flag;
    int32_t n, n2, n3, n4, n5, n6, i, t, x0 = p2x, y0 = p2y, x1 = p3x, y1 = p3y;
    int r;

    if (len != len || !(len > 0.0)) {
        c->err = tr_tick_sim_fail(c->sim, TR_TICK_ERR_UNIMPLEMENTED,
                                  "UNIMPLEMENTED drill PlotTileLine zero length Utils.cs:1338");
        return -1;
    }
    /* The outer PlotLine (jump defaults to true) over the centre line; each
     * point plots the cross segment with jump false. */
    if (x0 == x1 && y0 == y1)
        return drill_plot_line(c, x0 + minx, y0 + miny, x0 + maxx, y0 + maxy, 0);
    flag = abs(y1 - y0) > abs(x1 - x0);
    if (flag) {
        t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
    }
    n = abs(x1 - x0);
    n2 = abs(y1 - y0);
    n3 = n / 2;
    n4 = y0;
    n5 = x0 < x1 ? 1 : -1;
    n6 = y0 < y1 ? 1 : -1;
    for (i = x0; i != x1; i += n5) {
        int32_t qx = flag ? n4 : i, qy = flag ? i : n4;
        r = drill_plot_line(c, qx + minx, qy + miny, qx + maxx, qy + maxy, 0);
        if (r <= 0)
            return r;
        n3 -= n2;
        if (n3 >= 0)
            continue;
        n4 += n6;
        n3 += n;
    }
    return 1;
}

/* DrillSmartCursor_Blocks / _Walls Mount.cs 2451-2511: *found 1 with the
 * target in c->tx/ty, 0 for Point16.NegativeOne. */
static int drill_smart_cursor(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t w,
                              int purpose, int *found, int32_t *tx, int32_t *ty)
{
    drill_cursor_t c;
    float mx = sim->world.screen_position.x + (float)sim->world.mouse_x;
    float my = sim->world.screen_position.y + (float)sim->world.mouse_y;
    float cx = p->position.x + (float)(p->width / 2);
    float cy = p->position.y + (float)(p->height / 2);
    float vx = mx - cx, vy = my - cy;
    float num = (float)sqrt((double)(vx * vx + vy * vy));
    float inv;
    int r;

    if (p->who_am_i != sim->world.my_player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED drill crosshairPosition remote Mount.cs:2453");
    if (num > 224.0f)
        num = 224.0f;
    num += 32.0f;
    if (purpose == 1)
        num += 16.0f;
    /* Vector2.Normalize (FNA): multiply by 1 / sqrt. */
    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
    vx *= inv;
    vy *= inv;
    c.sim = sim;
    c.w = w;
    c.purpose = purpose;
    c.tx = -1;
    c.ty = -1;
    c.err = TR_TICK_OK;
    r = drill_plot_tile_line(&c, cx, cy, cx + vx * num, cy + vy * num,
                             purpose == 0 ? 65.6f : 97.6f);
    if (r < 0)
        return c.err != TR_TICK_OK ? c.err : TR_TICK_ERR_STATE;
    *found = r == 0;
    *tx = c.tx;
    *ty = c.ty;
    return TR_TICK_OK;
}

int tr_mount_use_drill(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t w = p->who_am_i;
    int purpose;
    int flag;

    if (p->mount.type != 8 || !p->mount.ability_active)
        return TR_TICK_OK;
    if (w < 0 || w >= TR_TICK_SIM_PLAYER_CAP || !sim->mount_drill[w].has)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseDrill _mountSpecificData null Mount.cs:2353");
    flag = w == sim->world.my_player;
    for (purpose = 0; purpose < 2; purpose++) {
        int32_t i;
        if (purpose == 0 ? !p->control_use_item : !p->control_use_tile)
            continue;
        for (i = 0; i < 2; i++) { /* amountOfBeamsAtOnce Mount.cs:198 */
            int32_t j;
            if (sim->mount_drill[w].beam_cooldown != 0)
                break;
            for (j = 0; j < 8; j++) {
                int found = 0;
                int32_t tx = -1, ty = -1, k;
                float vxp, vyp, num;
                int rc;
                if (sim->mount_drill[w].beams[j].cooldown != 0)
                    continue;
                rc = drill_smart_cursor(sim, p, w, purpose, &found, &tx, &ty);
                if (rc != TR_TICK_OK)
                    return rc;
                if (!found)
                    continue;
                sim->mount_drill[w].beams[j].x = (int16_t)tx;
                sim->mount_drill[w].beams[j].y = (int16_t)ty;
                if (flag) {
                    if (purpose == 0) {
                        const tr_world_t *wd = &sim->ck->world;
                        int ok = 1;
                        if (tx >= 0 && ty >= 0 && tx < wd->width && ty < wd->height
                            && wd->tile_type[tr_tile_id(wd, tx, ty)] == 26
                            && !sim->world.hard_mode) {
                            /* mountedPlayer.Hurt(PlayerDeathReason.ByOther(4),
                             * statLife / 2, -direction) Mount.cs:2374;
                             * cooldownCounter -1 / dodgeable true are the C#
                             * defaults, ByOther(4) is death-text only. */
                            ok = 0;
                            rc = tr_player_hurt(sim, p, p->stat_life / 2,
                                                -p->direction, -1, 1, NULL);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                        if (p->no_building)
                            ok = 0;
                        if (ok) {
                            rc = tr_player_pick_tile(sim, p, tx, ty, 210); /* drillPickPower */
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    } else if (!p->no_building) {
                        rc = tr_player_pick_wall(sim, tx, ty, 210);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                vxp = (float)((tx << 4)) + 8.0f;
                vyp = (float)((ty << 4)) + 8.0f;
                num = (float)atan2((double)(vyp - (p->position.y + (float)(p->height / 2))),
                                   (double)(vxp - (p->position.x + (float)(p->width / 2))));
                for (k = 0; k < 2; k++) {
                    int32_t ds;
                    float sgn = tr_rng_next_max(&sim->main_rand, 2, 2387u) == 1 ? -1.0f : 1.0f;
                    float num2 = num + sgn * 1.5707964f;
                    float num3 = (float)tr_rng_next_double(&sim->main_rand, 2388u) * 2.0f + 2.0f;
                    float dvx = (float)cos((double)num2) * num3;
                    float dvy = (float)sin((double)num2) * num3;
                    rc = tr_npc_dust_new(sim, vxp, vyp, 0, 0, 230, dvx, dvy, 0, 0, 0, 0, 0,
                                         1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                    tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
                }
                if (purpose == 0 && flag) {
                    rc = tr_tick_smooth_slope(sim, tx, ty, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                sim->mount_drill[w].beams[j].cooldown = 1; /* drillPickTime */
                sim->mount_drill[w].beams[j].last_purpose = purpose;
                break;
            }
        }
    }
    return TR_TICK_OK;
}
